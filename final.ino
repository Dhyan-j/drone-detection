
#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>
#include <TM1637Display.h>

// ===========================
// WIFI CREDENTIALS
// ===========================

const char* ssid = "realme GT 5G";
const char* password = "dhyanj@1755";

// ===========================
// EXISTING GPIO CONNECTIONS
// DO NOT CHANGE THESE PINS
// ===========================

#define TRIG_PIN 18
#define ECHO_PIN 19
#define IR_PIN 27
#define SERVO_PIN 13

// ===========================
// TM1637 DISPLAY PINS
// NEW CONNECTIONS
// ===========================

#define CLK_PIN 25
#define DIO_PIN 26

TM1637Display display(CLK_PIN, DIO_PIN);

// ===========================
// SERVER AND SERVO
// ===========================

WebServer server(80);
Servo trackingServo;

// ===========================
// SENSOR VARIABLES
// ===========================

float distance = -1;
bool irDetected = false;
bool cameraDetected = false;

int servoAngle = 0;

unsigned long lastSensorRead = 0;
unsigned long lastTrackUpdate = 0;

// Tracking settings
const int TRACK_DEADBAND = 25;
const int TRACK_DIRECTION = 1;

// ===========================
// ULTRASONIC DISTANCE
// ===========================

float getDistance() {

  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);

  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);

  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duration == 0) {
    return -1;
  }

  return duration * 0.0343 / 2.0;
}

// ===========================
// UPDATE TM1637 DISPLAY
// ===========================

void updateDisplay() {

  if (distance < 0) {

    // Display ---- when no reading
    uint8_t dash[] = {
      0x40, 0x40, 0x40, 0x40
    };

    display.setSegments(dash);

  }
  else {

    int cm = round(distance);

    cm = constrain(cm, 0, 9999);

    // Display distance in centimetres
    display.showNumberDec(cm, false);
  }
}

// ===========================
// SERVO CONTROL
// ===========================

void moveServo(int angle) {

  servoAngle = constrain(angle, 0, 180);

  trackingServo.write(servoAngle);
}

// ===========================
// WEBSITE
// ===========================

void handleRoot() {

  String page = R"rawliteral(
<!DOCTYPE html>
<html>

<head>

<meta name="viewport"
content="width=device-width, initial-scale=1">

<title>Object Monitoring System</title>

<style>

body {
  background: #101827;
  color: white;
  font-family: Arial;
  text-align: center;
  padding: 15px;
}

.card {
  background: #1e293b;
  padding: 20px;
  margin: 15px auto;
  border-radius: 12px;
  max-width: 420px;
}

.value {
  font-size: 25px;
  font-weight: bold;
  color: #38bdf8;
}

button {
  padding: 12px 20px;
  margin: 6px;
  border: 0;
  border-radius: 8px;
  background: #2563eb;
  color: white;
  font-size: 16px;
}

</style>

</head>

<body>

<h1>Object Monitoring System</h1>

<div class="card">

<h2>Camera Detection</h2>

<div id="camera" class="value">
Loading...
</div>

</div>

<div class="card">

<h2>Ultrasonic Sensor</h2>

<div id="distance" class="value">
--
</div>

</div>

<div class="card">

<h2>IR Sensor</h2>

<div id="ir" class="value">
--
</div>

</div>

<div class="card">

<h2>Servo Control</h2>

<div id="angle" class="value">
0°
</div>

<button onclick="setServo(0)">0°</button>

<button onclick="setServo(90)">90°</button>

<button onclick="setServo(180)">180°</button>

</div>

<script>

async function updateStatus() {

  try {

    const response = await fetch('/status');

    const data = await response.json();

    document.getElementById('camera').innerText =
      data.camera ? 'OBJECT DETECTED' : 'NO OBJECT';

    document.getElementById('camera').style.color =
      data.camera ? '#22c55e' : '#f87171';

    document.getElementById('distance').innerText =
      data.distance < 0 ? 'No reading' :
      data.distance.toFixed(1) + ' cm';

    document.getElementById('ir').innerText =
      data.ir ? 'OBJECT DETECTED' : 'NO OBJECT';

    document.getElementById('angle').innerText =
      data.angle + '°';

  }

  catch(error) {

    console.log('ESP32 connection error');

  }

}

async function setServo(angle) {

  await fetch('/servo?angle=' + angle);

  updateStatus();

}

setInterval(updateStatus, 500);

updateStatus();

</script>

</body>
</html>
)rawliteral";

  server.send(200, "text/html", page);
}

// ===========================
// SENSOR STATUS
// ===========================

void handleStatus() {

  String json = "{";

  json += "\"camera\":";
  json += cameraDetected ? "true" : "false";

  json += ",\"ir\":";
  json += irDetected ? "true" : "false";

  json += ",\"distance\":";
  json += String(distance, 1);

  json += ",\"angle\":";
  json += String(servoAngle);

  json += "}";

  server.send(200, "application/json", json);
}

// ===========================
// CAMERA DETECTION
// ===========================

void handleDetection() {

  if (!server.hasArg("value")) {

    server.send(400, "text/plain", "Missing value");

    return;
  }

  bool newDetection =
    server.arg("value").toInt() == 1;

  cameraDetected = newDetection;

  if (cameraDetected) {

    Serial.println("CAMERA: OBJECT DETECTED");

  }
  else {

    Serial.println("CAMERA: OBJECT NOT DETECTED");

  }

  server.send(200, "text/plain", "OK");
}

// ===========================
// MANUAL SERVO CONTROL
// ===========================

void handleServo() {

  if (!server.hasArg("angle")) {

    server.send(400, "text/plain", "Missing angle");

    return;
  }

  int angle = server.arg("angle").toInt();

  if (angle < 0 || angle > 180) {

    server.send(400, "text/plain", "Invalid angle");

    return;
  }

  moveServo(angle);

  server.send(200, "text/plain", "Servo updated");
}

// ===========================
// AUTOMATIC OBJECT TRACKING
// RECEIVES DATA FROM PC
// ===========================

void handleTracking() {

  if (!server.hasArg("x") ||
      !server.hasArg("width") ||
      !server.hasArg("detected")) {

    server.send(400, "text/plain", "Missing tracking data");

    return;
  }

  bool detected =
    server.arg("detected").toInt() == 1;

  cameraDetected = detected;

  if (!detected) {

    server.send(200, "text/plain", "No object");

    return;
  }

  int objectX = server.arg("x").toInt();

  int frameWidth = server.arg("width").toInt();

  if (frameWidth <= 0 ||
      objectX < 0 ||
      objectX >= frameWidth) {

    server.send(400, "text/plain", "Invalid coordinates");

    return;
  }

  int frameCenter = frameWidth / 2;

  int error = objectX - frameCenter;

  // Object is approximately centred
  if (abs(error) <= TRACK_DEADBAND) {

    server.send(200, "text/plain", "Object centered");

    return;
  }

  if (millis() - lastTrackUpdate >= 50) {

    lastTrackUpdate = millis();

    int movement = error / 40;

    if (movement == 0) {
      movement = (error > 0) ? 1 : -1;
    }

    movement = constrain(movement, -5, 5);

    moveServo(
      servoAngle + (TRACK_DIRECTION * movement)
    );

    Serial.print("Object X: ");
    Serial.print(objectX);

    Serial.print(" | Error: ");
    Serial.print(error);

    Serial.print(" | Servo: ");
    Serial.println(servoAngle);

  }

  server.send(200, "text/plain", "Tracking");
}

// ===========================
// SETUP
// ===========================

void setup() {

  Serial.begin(115200);

  // Ultrasonic sensor
  pinMode(TRIG_PIN, OUTPUT);

  pinMode(ECHO_PIN, INPUT);

  // IR sensor
  pinMode(IR_PIN, INPUT);

  // TM1637 display
  display.setBrightness(7);

  display.clear();

  // Servo
  trackingServo.setPeriodHertz(50);

  trackingServo.attach(SERVO_PIN, 500, 2400);

  moveServo(0);

  // WiFi
  WiFi.begin(ssid, password);

  Serial.print("Connecting to WiFi");

  while (WiFi.status() != WL_CONNECTED) {

    delay(500);

    Serial.print(".");

  }

  Serial.println("\nWiFi connected!");

  Serial.print("Main ESP32 IP: ");

  Serial.println(WiFi.localIP());

  // Website endpoints
  server.on("/", handleRoot);

  server.on("/status", handleStatus);

  server.on("/detect", handleDetection);

  server.on("/servo", handleServo);

  server.on("/track", handleTracking);

  server.begin();

  Serial.println("Monitoring website started!");

  Serial.println("TM1637 display initialized!");

}

// ===========================
// MAIN LOOP
// ===========================

void loop() {

  server.handleClient();

  if (millis() - lastSensorRead >= 200) {

    lastSensorRead = millis();

    // Read ultrasonic sensor
    distance = getDistance();

    // Update 4-digit display
    updateDisplay();

    // Read IR sensor
    // Assumes LOW means detection
    irDetected = digitalRead(IR_PIN) == LOW;

  }

}

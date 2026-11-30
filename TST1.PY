
import cv2
import requests
from ultralytics import YOLO

# Load YOLO model
print("Loading YOLO model...")
model = YOLO("yolov8n.pt")

# ESP32-CAM video stream
stream_url = "http://10.222.217.11:81/stream"

# MAIN ESP32 IP ADDRESS
# Replace this with the IP printed in its Serial Monitor
MAIN_ESP32_IP = "10.222.217.149"

tracking_url = f"http://{MAIN_ESP32_IP}/track"

session = requests.Session()

cap = cv2.VideoCapture(stream_url)

if not cap.isOpened():
    print("Cannot connect to ESP32-CAM")
    exit()

print("YOLO object detection started!")

while True:

    ret, frame = cap.read()

    if not ret:
        print("Frame not received")
        break

    height, width = frame.shape[:2]

    # Run YOLO
    results = model(frame, conf=0.4, verbose=False)

    boxes = results[0].boxes

    # Select highest-confidence detection
    if boxes is not None and len(boxes) > 0:

        best_index = int(boxes.conf.argmax())

        box = boxes[best_index]

        x1, y1, x2, y2 = map(
            int, box.xyxy[0].tolist()
        )

        confidence = float(box.conf[0])

        class_id = int(box.cls[0])
        object_name = model.names[class_id]

        # Calculate object centre
        center_x = (x1 + x2) // 2
        center_y = (y1 + y2) // 2

        print(
            f"Detected: {object_name} | "
            f"Confidence: {confidence:.2f} | "
            f"X: {center_x}"
        )

        # Draw tracking centre
        annotated_frame = results[0].plot()

        cv2.circle(
            annotated_frame,
            (center_x, center_y),
            6,
            (0, 0, 255),
            -1
        )

        # Send coordinates to main ESP32
        try:
            session.get(
                tracking_url,
                params={
                    "x": center_x,
                    "width": width,
                    "detected": 1
                },
                timeout=0.3
            )

        except requests.RequestException:
            print("Main ESP32 connection error")

    else:

        annotated_frame = frame.copy()

        # Inform ESP32 that object is lost
        try:
            session.get(
                tracking_url,
                params={
                    "x": 0,
                    "width": width,
                    "detected": 0
                },
                timeout=0.3
            )

        except requests.RequestException:
            print("Main ESP32 connection error")

    cv2.imshow(
        "ESP32-CAM - YOLO Object Tracking",
        annotated_frame
    )

    if cv2.waitKey(1) & 0xFF == ord('q'):
        break

cap.release()
session.close()
cv2.destroyAllWindows()

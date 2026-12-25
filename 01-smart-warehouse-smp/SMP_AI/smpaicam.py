# -*- coding: utf-8 -*-
"""
โปรเจกต์: Smart Warehouse System (SMP Project) - AI Vision Computer Core
ไฟล์: smpaicam.py (บล็อกที่ 1: ระบบจัดการเครือข่าย และแฟลกสัญญาณดักฟังคำสั่งจาก Keypad/LINE)
เวอร์ชัน: v2.5.0-MQTT-Listener-Enabled (รองรับระบบสั่ง Snapshot โหมด 7)
"""

import os
import json
import time
from datetime import datetime
import winsound
import cv2
import paho.mqtt.client as mqtt
import requests
import numpy as np
from ultralytics import YOLO

# ================= [ โซนรหัสผ่านความปลอดภัยแชร์ร่วมกันในระบบ ] =================
DISCORD_WEBHOOK_URL = os.getenv("DISCORD_WEBHOOK_URL", "YOUR_DISCORD_WEBHOOK_URL_HERE")
IMGBB_API_KEY = os.getenv("IMGBB_API_KEY", "YOUR_IMGBB_API_KEY_HERE")
LINE_ACCESS_TOKEN = os.getenv("LINE_CHANNEL_ACCESS_TOKEN", "YOUR_LINE_CHANNEL_ACCESS_TOKEN_HERE")

# ================= [ ตั้งค่าเครือข่าย MQTT Broker & Global Flags ] =================
MQTT_BROKER = "broker.hivemq.com"
MQTT_PORT = 1883
MQTT_STATUS_TOPIC = "SMP_status"
MQTT_COMMAND_TOPIC = "SMP_bot_commands"

# แฟลกสัญญาณอัจฉริยะสำหรับบังคับถ่ายภาพทันทีเมื่อได้รับคำสั่งจากหน้าจอ TFT โหมด 7 หรือ LINE
force_capture_now = False


def on_connect(client, userdata, flags, rc, properties=None):
    """Callback เมื่อกล้อง AI เชื่อมเน็ตเวิร์กเข้ากับโบรคเกอร์ส่วนกลางสำเร็จ"""
    print(f"📡 [AI CAMERA MQTT] เชื่อมต่อกับโบรคเกอร์คลาวด์สำเร็จด้วยรหัส: {rc}")
    # สั่งเปิดหูดักฟังทอปปิกคำสั่งควบคุมคลังสินค้า เพื่อรอรับคำสั่งสแนปชอตจากท่านประธาน
    client.subscribe(MQTT_COMMAND_TOPIC, qos=1)
    print(f"📥 [AI CAMERA MQTT] เปิดระบบ Subscribe ทอปปิก '{MQTT_COMMAND_TOPIC}' สแตนด์บายเรียบร้อย!")


def on_message(client, userdata, msg):
    """ฟังก์ชันแกะชุดคำสั่งยิงตรงมาจาก LINE / Node-RED หรือหน้าบอร์ดหลัก (User Override)"""
    global force_capture_now
    try:
        payload_str = msg.payload.decode('utf-8')
        cmd_data = json.loads(payload_str)

        # คัดกรองแพ็กเกจคำสั่งตรวจสอบว่ายิงมาบังคับระบบกล้อง (target: camera) หรือไม่
        if cmd_data.get("target") == "camera":
            command = cmd_data.get("command")

            # ดักจับคำสั่งวิกฤตสั่ง Snapshot รูปภาพสด ณ เวลานั้นส่งเข้าไลน์ (โหมด 7 จากบอร์ดหลัก)
            if command == "capture_now":
                print("📸 [AI CAMERA OVERRIDE] ได้รับคำสั่งยิง Snapshot ด่วนจากท่านประธาน! ทริกเกอร์แฟลกระบบ")
                force_capture_now = True

    except Exception as e:
        print(f"⚠️ [MQTT MESSAGE ERROR] แกะโครงสร้างชุดคำสั่งล้มเหลว: {e}")


# สตาร์ทอินสแตนซ์โมดูลเครือข่ายกล้อง AI ตามโครงสร้างมาตรฐานยุคใหม่ V2
mqtt_client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
mqtt_client.on_connect = on_connect
mqtt_client.on_message = on_message

try:
    mqtt_client.connect(MQTT_BROKER, MQTT_PORT, 60)
    mqtt_client.loop_start()
except Exception as net_err:
    print(f"❌ [MQTT CRITICAL ERROR] กลกล้องไม่สามารถเข้าถึงโครงสร้างเครือข่ายได้: {net_err}")

# โหลดสมองกลปัญญาประดิษฐ์สแกนวัตถุคลังสินค้าอัจฉริยะ (YOLOv8 Nano Core)
model = YOLO("yolov8n.pt")

output_dir = "warehouse_logs"
if not os.path.exists(output_dir):
    os.makedirs(output_dir)

# ==================== [ MJPEG LIVE HTTP STREAMING SERVER (Port 5001) ] ====================
import threading
from http.server import HTTPServer, BaseHTTPRequestHandler
from socketserver import ThreadingMixIn

latest_jpeg_bytes = None
jpeg_lock = threading.Lock()

class ThreadedHTTPServer(ThreadingMixIn, HTTPServer):
    daemon_threads = True
    allow_reuse_address = True

class CamStreamHandler(BaseHTTPRequestHandler):
    def log_message(self, format, *args):
        pass  # suppress request log spam

    def do_OPTIONS(self):
        self.send_response(200)
        self.send_header('Access-Control-Allow-Origin', '*')
        self.send_header('Access-Control-Allow-Methods', 'GET, OPTIONS')
        self.send_header('Access-Control-Allow-Headers', '*')
        self.end_headers()

    def do_GET(self):
        global latest_jpeg_bytes
        req_path = self.path.split('?')[0].rstrip('/')
        if req_path in ['/video_feed', '/video', '/stream.mjpg']:
            self.send_response(200)
            self.send_header('Content-Type', 'multipart/x-mixed-replace; boundary=frame')
            self.send_header('Cache-Control', 'no-cache, private')
            self.send_header('Pragma', 'no-cache')
            self.send_header('Access-Control-Allow-Origin', '*')
            self.end_headers()
            while True:
                with jpeg_lock:
                    frame_data = latest_jpeg_bytes
                if frame_data is None:
                    for p in [f"{output_dir}/live_stream.jpg", "warehouse_logs/live_stream.jpg", "../SMP_AI/warehouse_logs/live_stream.jpg"]:
                        if os.path.exists(p):
                            try:
                                with open(p, "rb") as f:
                                    frame_data = f.read()
                                break
                            except Exception:
                                pass
                if frame_data is not None:
                    try:
                        self.wfile.write(b'--frame\r\n')
                        self.wfile.write(b'Content-Type: image/jpeg\r\n')
                        self.wfile.write(f'Content-Length: {len(frame_data)}\r\n\r\n'.encode('utf-8'))
                        self.wfile.write(frame_data)
                        self.wfile.write(b'\r\n')
                    except Exception:
                        break
                time.sleep(0.04)
        elif req_path in ['/live_stream.jpg', '/snapshot.jpg']:
            with jpeg_lock:
                frame_data = latest_jpeg_bytes
            if frame_data is None:
                for p in [f"{output_dir}/live_stream.jpg", "warehouse_logs/live_stream.jpg", "../SMP_AI/warehouse_logs/live_stream.jpg"]:
                    if os.path.exists(p):
                        try:
                            with open(p, "rb") as f:
                                frame_data = f.read()
                            break
                        except Exception:
                            pass
            if frame_data is not None:
                self.send_response(200)
                self.send_header('Content-Type', 'image/jpeg')
                self.send_header('Content-Length', str(len(frame_data)))
                self.send_header('Cache-Control', 'no-cache, no-store, must-revalidate')
                self.send_header('Access-Control-Allow-Origin', '*')
                self.end_headers()
                try:
                    self.wfile.write(frame_data)
                except Exception:
                    pass
        elif req_path in ['/health', '/status', '/ping']:
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Access-Control-Allow-Origin', '*')
            self.send_header('Cache-Control', 'no-cache, no-store, must-revalidate')
            self.end_headers()
            with jpeg_lock:
                has_frame = (latest_jpeg_bytes is not None)
            resp = json.dumps({"status": "ok", "stream": "live", "has_frame": has_frame})
            self.wfile.write(resp.encode('utf-8'))
        else:
            self.send_response(200)
            self.send_header('Content-Type', 'text/html')
            self.send_header('Access-Control-Allow-Origin', '*')
            self.end_headers()
            self.wfile.write(b'<html><body style="margin:0;background:#000;"><img src="/video_feed" style="width:100%"/></body></html>')

def start_stream_server():
    try:
        server = ThreadedHTTPServer(('0.0.0.0', 5001), CamStreamHandler)
        print("🌐 [AI STREAM SERVER] MJPEG Live Video Stream active at http://127.0.0.1:5001/video_feed")
        server.serve_forever()
    except Exception as e:
        print(f"⚠️ [AI STREAM SERVER] Error starting stream server: {e}")

threading.Thread(target=start_stream_server, daemon=True).start()

# ==================== [ บล็อกที่ 2: START ] ====================

# เริ่มต้นระบบดึงภาพวิดีโอจาก IP Camera (แก้ไข URL ให้ตรงกับกล้องของคุณ)
camera_url = os.getenv("CAMERA_URL", "http://YOUR_CAMERA_IP:8080/video")  # [cite: 19]
cap = cv2.VideoCapture(camera_url)  # [cite: 19]

# แผงนาฬิกาและตัวแปรบริหารหน่วยความจำระบบเวลา
last_saved_time = 0  # [cite: 19]
prev_frame_time = 0  # [cite: 19]
new_frame_time = 0  # [cite: 19]
cooldown_seconds = 15  # [cite: 19]
last_stock_print_time = 0  # [cite: 19]

print("📸 [AI VISION ACTIVE] เอนจิ้นสแกนคลังสินค้ากำลังทำงาน... (กด 'q' ที่หน้าต่างภาพเพื่อปิดโปรแกรม)")  # [cite: 19]

while True:
    if not cap.isOpened():
        print(f"⚠️ [AI CAMERA] กำลังรอสัญญาณกล้องที่ {camera_url}...")
        time.sleep(2)
        cap.open(camera_url)
        continue

    success, frame = cap.read()  # [cite: 19]
    if not success:
        print("⚠️ [AI CAMERA ERROR] ไม่สามารถดึงสัญญาณภาพจากกล้องวงจรปิดได้! กำลังลองใหม่...")  # [cite: 19]
        time.sleep(2)
        cap.release()
        cap.open(camera_url)
        continue

    # 1. คำนวณค่าความเร็วเฟรมเรตและป้องกันข้อผิดพลาด ZeroDivisionError
    new_frame_time = time.time()  # [cite: 19]
    time_diff = new_frame_time - prev_frame_time  # [cite: 19]
    fps = 1 / time_diff if time_diff > 0 else 30  # [cite: 19]
    prev_frame_time = new_frame_time  # [cite: 19]
    fps_text = f"FPS: {int(fps)}"  # [cite: 19]

    # เซฟเฟรมปัจจุบันเป็นภาพนิ่งสดลงคลังล็อกแชร์ เพื่อให้คอร์เบื้องหลัง (SMP_bot.py) ดึงไปประยุกต์ใช้งาน
    cv2.imwrite(f"{output_dir}/live_stream.jpg", frame)  # [cite: 19]

    # 2. ป้อนภาพเข้าสู่โครงข่ายประสาทเทียม YOLOv8 ประมวลผลแบบ Stream
    results = model(frame, stream=True)  # [cite: 19]
    counts = {"bottle": 0}  # [cite: 19]
    person_detected = False  # [cite: 19]

    for r in results:
        boxes = r.boxes  # [cite: 19]
        for box in boxes:
            cls = int(box.cls[0])  # [cite: 19]
            class_name = model.names[cls]  # [cite: 19]
            conf = float(box.conf[0])  # [cite: 19]

            # คัดกรองระดับความแม่นยำ (ขวดน้ำและวัตถุอื่น > 40% | มนุษย์ > 65% เพื่อลด False Alarm)
            is_valid_object = (class_name != "person" and conf > 0.4) or (
                        class_name == "person" and conf > 0.65)  # [cite: 19]
            if is_valid_object:
                counts[class_name] = counts.get(class_name, 0) + 1  # [cite: 19]
                x1, y1, x2, y2 = map(int, box.xyxy[0])  # [cite: 19]

                # แยกแยะสีขอบเขต: สีแดงสำหรับผู้บุกรุก | สีเขียวสำหรับสินค้า/ขวดน้ำ
                if class_name == "person":
                    person_detected = True  # [cite: 19]
                    box_color = (0, 0, 255)  # [cite: 19]
                else:
                    box_color = (0, 255, 0)  # [cite: 19]

                cv2.rectangle(frame, (x1, y1), (x2, y2), box_color, 2)  # [cite: 19]
                label_text = f"{class_name.upper()} {conf * 100:.1f}%"  # [cite: 19]
                cv2.putText(frame, label_text, (x1, y1 - 8), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (255, 255, 255),
                            2)  # [cite: 19]

    # หน่วงเวลารายงานยอดขวดน้ำออกหน้า Console ทุกๆ 5 วินาทีไม่ให้สแปมรกหน้าจอ
    if new_frame_time - last_stock_print_time > 5:
        print(
            f"📦 [AI TELEMETRY] ยอดขวดน้ำคงคลัง: {counts.get('bottle', 0)} | เวลา: {datetime.now().strftime('%H:%M:%S')}")  # [cite: 19]
        last_stock_print_time = new_frame_time  # [cite: 19]

    # บันทึกยอดนับลงฐานข้อมูลจำลอง stock.json ให้ระบบภายนอกดึงไปใช้อ้างอิง
    try:
        with open(f"{output_dir}/stock.json", 'w') as f:  # [cite: 19]
            json.dump(counts, f)  # [cite: 19]
    except Exception as e:
        print(f"⚠️ Error writing to stock.json: {e}")  # [cite: 19]

    # 3. ม้วนแพ็กเกจส่งสถานะอัปเดตสต็อกและสัญญาณเตือนภัยขึ้นระบบ MQTT Broker
    payload = {
        "timestamp": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),  # [cite: 19]
        "person_alert": person_detected,  # [cite: 19]
        "stock": counts  # [cite: 19]
    }
    mqtt_client.publish(MQTT_STATUS_TOPIC, json.dumps(payload))  # [cite: 19]

    # 4. วาดและตกแต่งหน้าต่างแสดงผลอัจฉริยะ (Graphic Interface Layout)
    cv2.namedWindow("Smart Warehouse AI System", cv2.WINDOW_NORMAL)  # [cite: 19]
    cv2.resizeWindow("Smart Warehouse AI System", 1024, 576)  # [cite: 19]

    font = cv2.FONT_HERSHEY_SIMPLEX  # [cite: 19]
    y_offset = 30  # [cite: 19]

    # พ่นค่าสเตตัส FPS และ ความปลอดภัยหลักลงแผงมอนิเตอร์
    cv2.rectangle(frame, (10, y_offset - 20), (200, y_offset + 10), (0, 0, 0), -1)  # [cite: 19]
    cv2.putText(frame, fps_text, (15, y_offset), font, 0.7, (255, 255, 255), 2, cv2.LINE_AA)  # [cite: 19]
    y_offset += 30  # [cite: 19]

    intrusion_status_text = f"Security: {'INTRUSION ALERT' if person_detected else 'Clear'}"  # [cite: 19]
    status_color = (0, 0, 255) if person_detected else (0, 255, 0)  # [cite: 19]
    text_size, _ = cv2.getTextSize(intrusion_status_text, font, 0.7, 2)  # [cite: 19]
    cv2.rectangle(frame, (10, y_offset - 20), (10 + text_size[0] + 10, y_offset + 10), (0, 0, 0), -1)  # [cite: 19]
    cv2.putText(frame, intrusion_status_text, (15, y_offset), font, 0.7, status_color, 2, cv2.LINE_AA)  # [cite: 19]
    y_offset += 30  # [cite: 19]

    # แสดงรายการและจำนวนวัตถุที่ตรวจจับได้จริงทั้งหมด ณ เฟรมปัจจุบัน
    cv2.putText(frame, "Detected Objects:", (15, y_offset), font, 0.7, (255, 255, 255), 2, cv2.LINE_AA)  # [cite: 19]
    y_offset += 30  # [cite: 19]
    for obj_name, count in counts.items():
        obj_text = f" - {obj_name.capitalize()}: {count}"  # [cite: 19]
        text_size, _ = cv2.getTextSize(obj_text, font, 0.7, 2)  # [cite: 19]
        cv2.rectangle(frame, (10, y_offset - 20), (10 + text_size[0] + 10, y_offset + 10), (0, 0, 0), -1)  # [cite: 19]
        cv2.putText(frame, obj_text, (15, y_offset), font, 0.7, (255, 255, 255), 2, cv2.LINE_AA)  # [cite: 19]
        y_offset += 30  # [cite: 19]

    cv2.imshow("Smart Warehouse AI System", frame)  # [cite: 19]

    # อัปเดตบัฟเฟอร์เฟรมภาพสดเข้าสู่ระบบ HTTP MJPEG Streaming Server (Port 5001)
    try:
        _, stream_buf = cv2.imencode('.jpg', frame, [int(cv2.IMWRITE_JPEG_QUALITY), 80])
        with jpeg_lock:
            latest_jpeg_bytes = stream_buf.tobytes()
    except Exception:
        pass

    if cv2.waitKey(1) & 0xFF == ord('q'):  # [cite: 19]
        break

    # 🚨 5. กลไกประมวลผลการส่งหลักฐานภาพถ่าย (ทริกเกอร์อัตโนมัติเมื่อเจอโจร หรือ ทริกเกอร์แบบแมนนวลจากโหมด 7/LINE)
    if person_detected or force_capture_now:  # [cite: 14, 19]
        current_time = time.time()  # [cite: 19]

        # เงื่อนไขยอมให้ส่ง: ต้องพ้นช่วงเวลา Cooldown 5 นาที (300 วินาที) สำหรับเจอโจรเพื่อกันสแปม | หรือต้องเป็นคำสั่งกดถ่ายด้วยมือ (สิทธิ์สูงสุด)
        current_cooldown = 300 if (person_detected and not force_capture_now) else 15
        if (current_time - last_saved_time > current_cooldown) or force_capture_now:  # [cite: 14, 19]
            print(f"🚨 [AI BROADCAST SYSTEM] ทริกเกอร์ระบบจัดส่งหลักฐานเข้า Discord และ LINE OA...")  # [cite: 19]
            winsound.Beep(2000, 300)  # [cite: 19]

            # บันทึกภาพนิ่งลงหน่วยความจำ
            stamp = datetime.now().strftime("%Y%m%d_%H%M%S")  # [cite: 19]
            filename = f"{output_dir}/intruder_{stamp}.jpg"  # [cite: 19]
            cv2.imwrite(filename, frame)  # [cite: 19]

            # แปลงไฟล์ภาพถ่ายเป็น 160x120 RGB565 และส่งเข้าบอร์ดหลัก Node 1 ทาง MQTT
            try:
                resized_frame = cv2.resize(frame, (160, 120))
                rgb_frame = cv2.cvtColor(resized_frame, cv2.COLOR_BGR2RGB)
                r = (rgb_frame[:, :, 0] >> 3).astype('uint16')
                g = (rgb_frame[:, :, 1] >> 2).astype('uint16')
                b = (rgb_frame[:, :, 2] >> 3).astype('uint16')
                rgb565 = (r << 11) | (g << 5) | b
                img565_bytes = rgb565.byteswap().tobytes()
                mqtt_client.publish("SMP_tft_image", img565_bytes, qos=0)
                mqtt_client.publish(MQTT_COMMAND_TOPIC, json.dumps({"command": "snapshot_done", "target": "Node1"}))
                print("📤 [TFT IMAGE] ส่งข้อมูลภาพสด 160x120 RGB565 ไปยังหน้าจอ Node 1 สำเร็จ!")
            except Exception as tft_err:
                print(f"⚠️ ไม่สามารถแปลงหรือจัดส่งรูปภาพเข้าหน้าจอ TFT ได้: {tft_err}")

            # ส่วนส่งข้อความเนื้อหาอิงตามประเภทการทริกเกอร์ภัยพิบัติ
            log_content = f"📸 **[AI MANUAL SNAPSHOT]** สแนปชอตภาพสดคลังสินค้าส่งตรงถึงท่านประธาน" if force_capture_now else f"🚨 **[AI INTRUSION LOG]** ตรวจพบสิ่งเคลื่อนไหว/มนุษย์ บุกรุกพื้นที่หวงห้าม!"  # [cite: 14, 19]

            # ขั้นตอนที่ 1: แนบไฟล์ภาพสดวิ่งตรงเข้ากลุ่ม Discord Channel
            try:
                with open(filename, 'rb') as f:  # [cite: 19]
                    requests.post(DISCORD_WEBHOOK_URL, files={"file": f}, data={"content": log_content})  # [cite: 19]
                print("📤 [1/3] ยิงไฟล์รูปเข้า Discord Webhook สำเร็จ!")  # [cite: 19]
            except Exception as dis_err:
                print(f"⚠️ Discord Connection Link Failed: {dis_err}")  # [cite: 19]

            # ขั้นตอนที่ 2: แปลงภาพนิ่งเข้าสู่เว็บฝากรูปเพื่อดึงพาร์ทลิงก์สาธารณะ ImgBB
            public_image_url = None  # [cite: 19]
            try:
                with open(filename, 'rb') as f:  # [cite: 19]
                    res_imgbb = requests.post("https://api.imgbb.com/1/upload", data={"key": IMGBB_API_KEY},
                                              files={"image": f})  # [cite: 19]
                    public_image_url = res_imgbb.json()["data"]["url"]  # [cite: 19]
                print(f"📤 [2/3] ฝากรูปบนคลาวด์ ImgBB สำเร็จ ลิงก์รูปภาพ: {public_image_url}")  # [cite: 19]
            except Exception as img_err:
                print(f"⚠️ ImgBB Upload Server Error: {img_err}")  # [cite: 19]

            # ขั้นตอนที่ 3: บรอดแคสต์กระจายข้อความและโครงสร้างรูปภาพหลักฐานเข้าสู่ระบบ LINE OA
            if public_image_url:  # [cite: 19]
                try:
                    line_url = "https://api.line.me/v2/bot/message/broadcast"  # [cite: 19]
                    headers = {"Content-Type": "application/json",
                               "Authorization": f"Bearer {LINE_ACCESS_TOKEN}"}  # [cite: 19]

                    line_msg_text = "📷 [SNAPSHOT REPORT] รายงานการสแนปชอตภาพถ่ายสดสำเร็จครับท่านประธาน" if force_capture_now else "🚨 [AI SECURITY ALERT] ตรวจพบผู้บุกรุกโกดังสินค้าช่วงล็อกดาวน์!"  # [cite: 14, 19]

                    line_payload = {
                        "messages": [
                            {"type": "text",
                             "text": f"{line_msg_text}\n📅 วันเวลา: {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}"},
                            # [cite: 19]
                            {"type": "image", "originalContentUrl": public_image_url,
                             "previewImageUrl": public_image_url}  # [cite: 19]
                        ]
                    }
                    res_line = requests.post(line_url, headers=headers, json=line_payload)  # [cite: 19]
                    if res_line.status_code == 200:
                        print("📤 [3/3] กระจายข้อความบรอดแคสต์ภาพเข้า LINE OA ของโรงงานสำเร็จเสร็จสิ้น!")  # [cite: 19]
                    else:
                        print(f"⚠️ LINE Broadcast API Failed (Status {res_line.status_code}): {res_line.text}")
                    # ส่งสัญญาณยืนยันการทำคำสั่งภาพเสร็จสมบูรณ์กลับไปหา Node 1
                    mqtt_client.publish(MQTT_COMMAND_TOPIC, json.dumps({"command": "snapshot_done", "target": "Node1"}))
                except Exception as line_err:
                    print(f"⚠️ LINE Broadcast API Transmission Failed: {line_err}")  # [cite: 19]

            # รีเซ็ตตัวแปรจับเวลาคูลดาวน์ และปิดแฟลก Override เพื่อสแตนด์บายรอบถัดไป
            last_saved_time = current_time  # [cite: 19]
            force_capture_now = False  # [cite: 14]

# เคลียร์พื้นที่และคืนทรัพยากรหน่วยความจำพอร์ตกล้องให้ระบบคอมพิวเตอร์เมื่อปิดลูป
mqtt_client.loop_stop()  # [cite: 19]
mqtt_client.disconnect()  # [cite: 19]
cap.release()  # [cite: 19]
cv2.destroyAllWindows()  # [cite: 19]
print("❌ [SYSTEM OFFLINE] ระบบปัญญาประดิษฐ์สแกนภาพคลังสินค้าปิดตัวลงเรียบร้อย")  # [cite: 19]

# ==================== [ บล็อกที่ 2: END ] ====================
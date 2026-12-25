import os
import re
import json
import requests
import sys
import time  # สำหรับใช้วัดความสดใหม่ของเวลาไฟล์ภาพสด
import threading  # สำหรับรันงาน MQTT และ Serial ในเบื้องหลัง
from datetime import datetime
from flask import Flask, request, jsonify, abort, send_file  # เปิดมินิเซิร์ฟเวอร์รับข้อมูล

# โน้ต: เพิ่มไลบรารีสำหรับเชื่อมต่อพอร์ต USB Serial ส่งข้อมูลหาบอร์ด Arduino Uno (Node 3)
import serial

# โหลดไลบรารีสำหรับอ่านไฟล์ .env และใช้งาน Gemini API ตัวใหม่ล่าสุด
from dotenv import load_dotenv
try:
    from google import genai
except ImportError:
    genai = None

sys.stdout.reconfigure(encoding='utf-8')
sys.stderr.reconfigure(encoding='utf-8')

# โหลดไลบรารี MQTT สำหรับยิงคำสั่งกลับไปคุมบอร์ดฮาร์ดแวร์
import paho.mqtt.client as mqtt

# บอกให้ Python วิ่งไปโหลดค่าความลับจากไฟล์ apisecret.env ที่เราสร้างไว้ใน PyCharm
_script_dir = os.path.dirname(os.path.abspath(__file__))
_env_path = os.path.join(_script_dir, ".env")
if os.path.exists(_env_path):
    load_dotenv(_env_path)
else:
    load_dotenv(".env")

# ================= [ โซนกรอกคีย์ข้อมูลส่วนตัวของคุณ ] =================
IMGBB_API_KEY = os.getenv("IMGBB_API_KEY", "YOUR_IMGBB_API_KEY_HERE")
LINE_ACCESS_TOKEN = os.getenv("LINE_CHANNEL_ACCESS_TOKEN", "YOUR_LINE_CHANNEL_ACCESS_TOKEN_HERE")

# ดึงคีย์ Gemini จากไฟล์ดอทเอ็นและเปิดระบบ Client ของ AI
GEMINI_API_KEY = os.getenv('GEMINI_API_KEY')
try:
    ai_client = genai.Client(api_key=GEMINI_API_KEY) if (genai and GEMINI_API_KEY) else None
except Exception as _e:
    print(f"[WARN] Failed to initialize Gemini Client: {_e}")
    ai_client = None

output_dir = "warehouse_logs"
if not os.path.exists(output_dir):
    os.makedirs(output_dir)

# ส่วนเก็บข้อมูลสถิติคนบุกรุก สแตนด์บายรอ Node-RED มาดึงข้อมูล
intrusion_data = {
    "count": 0,
    "last_intrusion_time": "N/A",
    "status": "SAFE"
}

# ================= [ ตั้งค่า MQTT Client และหัวข้อ ] =================
MQTT_BROKER = "broker.hivemq.com"
MQTT_PORT = 1883

SMP_STATUS_TOPIC = "SMP_status"
SMP_SENSOR_LOGS_TOPIC = "SMP_sensor_logs"
SMP_BOT_COMMANDS_TOPIC = "SMP_bot_commands"
SMP_CAMERA_CONTROL_TOPIC = "SMP_camera_control"
SMP_BOARD_STATUS_TOPIC = "SMP_board_status"
SMP_BOT_TELEMETRY_TOPIC = "SMP_bot_telemetry"  # หัวข้อสำหรับบอทพ่นสถานะเซนเซอร์รวมให้ Node-RED

board_versions = {}
camera_control_state = {"enabled": True}

# Global state for sensor data and alert cooldowns
latest_telemetry_data = {}
last_humidity_alert_time = 0
last_night_intrusion_alert_time = 0
last_emergency_alert_time = 0
humidity_pump_active = False  # ตรวจจับว่าปั๊มทำงานจากระบบออโต้ความชื้นหรือไม่
warehouse_light_active = False  # ตรวจจับสถานะระบบแสงสว่างคลังสินค้า
last_stock_print_time = 0
line_notify_enabled = True
last_temp_alert_time = 0
last_soil_alert_time = 0
last_rain_alert_time = 0
last_radar_alert_time = 0

# แผงตัวแปรควบคุมระบบอัตโนมัติเฉพาะส่วน (Selective Subsystems Auto Flags)
auto_subsystems = {
    "auto_fan_temp": True,
    "auto_pump_soil": True,
    "auto_radar_servo": True,
    "auto_flame_sentinel": True,
    "auto_mq_gas_sentinel": True,
    "auto_pir_lighting": True
}

def publish_subsystems_state():
    cmd = {
        "command": "set_auto_subsystems",
        "target": "all",
        **auto_subsystems
    }
    mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd))

LDR_DARK_THRESHOLD = 200
HUMIDITY_HIGH_THRESHOLD = 75
HUMIDITY_LOW_THRESHOLD = 70
ALERT_COOLDOWN_SECONDS = 300  # Cooldown 5 นาที ป้องกันแจ้งเตือนซ้ำรกไลน์


# Helper function for sending LINE broadcast messages
def send_line_broadcast(message_text):
    global line_notify_enabled
    if not line_notify_enabled:
        print(f"🔕 [LINE MUTED] การแจ้งเตือนถูกปิดชั่วคราว (เซฟโควตา): {message_text}")
        return
    line_url = "https://api.line.me/v2/bot/message/broadcast"
    headers = {"Content-Type": "application/json", "Authorization": f"Bearer {LINE_ACCESS_TOKEN}"}
    line_payload = {"messages": [{"type": "text", "text": message_text}]}
    try:
        line_res = requests.post(line_url, headers=headers, json=line_payload, timeout=10)
        if line_res.status_code == 200:
            print(f"📤 [LINE BROADCAST] ส่งข้อความสำเร็จ: {message_text}")
        else:
            print(f"❌ [LINE BROADCAST] ส่งข้อความล้มเหลว! Status: {line_res.status_code}")
    except Exception as e:
        print(f"⚠️ LINE API ส่งไม่ผ่าน (broadcast): {e}")


# Helper function for sending LINE reply messages with try-except and logging
def reply_line(reply_token, messages):
    if isinstance(messages, str):
        messages = [{"type": "text", "text": messages}]
    elif isinstance(messages, dict) and "messages" in messages:
        messages = messages["messages"]
    line_url = "https://api.line.me/v2/bot/message/reply"
    headers = {"Content-Type": "application/json", "Authorization": f"Bearer {LINE_ACCESS_TOKEN}"}
    payload = {"replyToken": reply_token, "messages": messages}
    try:
        res = requests.post(line_url, headers=headers, json=payload, timeout=10)
        if res.status_code == 200:
            return True
        else:
            print(f"⚠️ [LINE REPLY] Failed with code {res.status_code}: {res.text}")
            return False
    except Exception as e:
        print(f"❌ [LINE REPLY EXCEPTION] {e}")
        return False


def on_connect(client, userdata, flags, rc, properties=None):
    print("[MQTT] Bot connected to Broker with code: " + str(rc))
    client.subscribe(SMP_STATUS_TOPIC, 0)
    client.subscribe(SMP_SENSOR_LOGS_TOPIC, 0)
    client.subscribe(SMP_BOT_COMMANDS_TOPIC, 0)
    client.subscribe(SMP_BOARD_STATUS_TOPIC, 0)
    client.subscribe("SMP_serial_logs", 0)
    print("[MQTT] Subscribed to all warehouse topics successfully!")


def on_message(client, userdata, msg):
    global latest_telemetry_data, last_humidity_alert_time, last_night_intrusion_alert_time, last_emergency_alert_time, humidity_pump_active, last_stock_print_time
    try:
        payload_str = msg.payload.decode('utf-8')
        topic = msg.topic

        if topic == "SMP_serial_logs":
            print(f"[ESP32 SERIAL] {payload_str}")
            current_time = time.time()
            if "EMERGENCY" in payload_str or "FACTORY LOCKOUT" in payload_str:
                if (current_time - last_emergency_alert_time) > 5:
                    if "FLAME" in payload_str or "FIRE" in payload_str:
                        send_line_broadcast("🔥 [ฉุกเฉิน: ตรวจพบเปลวไฟ!] เซนเซอร์ IR Flame ตรวจพบไฟไหม้! ระบบสั่งตัดไฟฉุกเฉิน (Factory Lockout) ทันที")
                    elif "MQ-2" in payload_str or "GAS" in payload_str:
                        send_line_broadcast("💨 [ฉุกเฉิน: แก๊สรั่วเกินเกณฑ์!] เซนเซอร์ MQ-2 ตรวจพบควัน/แก๊สเข้มข้นเกินเกณฑ์! ระบบสั่งตัดไฟฉุกเฉินทันที")
                    elif "MANUAL" in payload_str:
                        send_line_broadcast("🛑 [ฉุกเฉิน: กดปุ่ม E-STOP] มีการกดปุ่มตัดไฟฉุกเฉินด้วยมือ! ระบบตัดวงจรกำลังทั้งหมดทันที")
                    else:
                        send_line_broadcast("🚨 [เตือนภัยฉุกเฉิน] ตรวจพบการสั่งตัดการทำงานฉุกเฉิน (EMERGENCY STOP)! ระบบทำการตัดวงจรกำลังฉุกเฉินทั้งหมดทันที (Factory Lockout)")
                    last_emergency_alert_time = current_time
            elif "Factory Emergency Cleared" in payload_str:
                send_line_broadcast("✅ [ระบบ SMP] ปลดล็อกสถานะฉุกเฉินแล้ว โรงงานพร้อมปฏิบัติงาน")
            elif "SECURITY ALERT" in payload_str or "ระบบความปลอดภัย" in payload_str:
                if (current_time - last_night_intrusion_alert_time) > 30:
                    send_line_broadcast(f"🚨 [ระบบเตือนภัย] {payload_str}")
                    last_night_intrusion_alert_time = current_time
            return

        if topic == SMP_STATUS_TOPIC:
            try:
                data = json.loads(payload_str)
                if "node" in data and ("Node2" in data["node"]):
                    latest_telemetry_data = data
                    current_time = time.time()

                    print(f"\n[WIRELESS TELEMETRY - {data.get('node', 'Unknown')}]")
                    print(f"-> Temperature: {data.get('temperature', 0.0)} C")
                    print(f"-> Humidity: {data.get('humidity', 0.0)} %")
                    print(f"-> Motion Alert: {data.get('motion_alert', False)}")
                    print(f"-> Light Raw: {data.get('light_raw', 0)}")
                    print(f"-> Rain Raw: {data.get('rain_raw', 0)}")
                    print(f"-> Soil Raw: {data.get('soil_raw', 0)}")
                    print("-" * 40)

                    # 1. ลอจิกความชื้นสูงเกินเกณฑ์คลังสินค้า
                    humidity = data.get('humidity', 0.0)
                    temperature = data.get('temperature', 0.0)
                    soil_raw = data.get('soil_raw', 0)
                    rain_raw = data.get('rain_raw', 4095)
                    sys_en = bool(data.get('sys_enabled', False))
                    auto_md = bool(data.get('auto_mode', False))

                    if sys_en and auto_md and humidity > HUMIDITY_HIGH_THRESHOLD:
                        if auto_subsystems.get('auto_fan_temp', True) and not humidity_pump_active and (current_time - last_humidity_alert_time) > ALERT_COOLDOWN_SECONDS:
                            cmd_payload = {"command": "fan_on", "target": "Node2", "time": datetime.now().strftime('%H:%M:%S')}
                            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                            send_line_broadcast(
                                f"💦 [เตือนภัยสภาพแวดล้อม] ความชื้นสัมพัทธ์สูงเกินเกณฑ์ ({humidity:.1f}% > 75%)! ระบบเปิดพัดลมระบายอากาศอัตโนมัติ")
                            last_humidity_alert_time = current_time
                            humidity_pump_active = True
                    elif sys_en and auto_md and humidity <= HUMIDITY_LOW_THRESHOLD and humidity_pump_active:
                        cmd_payload = {"command": "fan_off", "target": "Node2", "time": datetime.now().strftime('%H:%M:%S')}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        send_line_broadcast(
                            f"✅ [ระบบควบคุมสภาพแวดล้อม] ความชื้นในคลังสินค้ากลับสู่ระดับปลอดภัยแล้ว ({humidity:.1f}%) ระบบปิดพัดลมระบายอากาศ")
                        humidity_pump_active = False

                    # 2. ลอจิกอุณหภูมิสูงเกินเกณฑ์
                    if sys_en and auto_md and temperature > 40.0:
                        if auto_subsystems.get('auto_fan_temp', True) and (current_time - last_temp_alert_time) > ALERT_COOLDOWN_SECONDS:
                            send_line_broadcast(f"🌡️ [เตือนภัยสภาพแวดล้อม] อุณหภูมิคลังสินค้าสูงเกินเกณฑ์ ({temperature:.1f}°C > เกณฑ์ 40°C)!")
                            last_temp_alert_time = current_time

                    # 3. ลอจิกดินแห้ง
                    if sys_en and auto_md and soil_raw > 3000:
                        if auto_subsystems.get('auto_pump_soil', True) and (current_time - last_soil_alert_time) > ALERT_COOLDOWN_SECONDS:
                            send_line_broadcast(f"🌱 [เตือนภัยสภาพแวดล้อม] ความชื้นในดินต่ำ/ดินแห้ง (ค่า ADC: {soil_raw})! ต้องการการรดน้ำ")
                            last_soil_alert_time = current_time

                    # 4. ลอจิกฝนตกหนัก
                    if sys_en and auto_md and rain_raw < 1500:
                        if (current_time - last_rain_alert_time) > ALERT_COOLDOWN_SECONDS:
                            send_line_broadcast(f"🌧️ [เตือนภัยสภาพแวดล้อม] ตรวจพบฝนตกหนัก (ค่า ADC: {rain_raw})!")
                            last_rain_alert_time = current_time

                    # 5. ลอจิกตรวจจับผู้บุกรุก/แสงไฟในคลังสินค้า (จาก motion_alert ของ Node 2)
                    motion_alert = data.get('motion_alert', False)
                    if motion_alert:
                        if (current_time - last_night_intrusion_alert_time) > 30:
                            send_line_broadcast(
                                "🚨 [PIR โหมดล็อกคลัง] ตรวจพบการเคลื่อนไหวในคลังสินค้าขณะล็อกพื้นที่! กรุณาตรวจสอบระบบด่วน!")
                            last_night_intrusion_alert_time = current_time

                    for k in auto_subsystems:
                        if k in data:
                            auto_subsystems[k] = bool(data[k])

                else:
                    if data.get("intruder_alert", False):
                        current_time = time.time()
                        if (current_time - last_radar_alert_time) > 30:
                            deg = data.get("radar_angle", 0)
                            dist = data.get("distance", 0.0)
                            send_line_broadcast(f"📡 [เรดาร์ HC-SR04] ตรวจพบวัตถุ/ผู้บุกรุกระยะประชิด ({dist:.1f} cm ที่มุม {deg}°)! กรุณากรอกรหัสปลดล็อก")
                            last_radar_alert_time = current_time
                    person_alert = data.get('person_alert', False)
                    if person_alert and "timestamp" in data:
                        print(f"[AI CAMERA] Message: Detect Intruder! (Time: {data.get('timestamp')})")
                    for k in auto_subsystems:
                        if k in data:
                            auto_subsystems[k] = bool(data[k])
            except:
                pass

        elif topic == SMP_SENSOR_LOGS_TOPIC:
            print(f"[SENSOR LOG] {payload_str}")

        elif topic == SMP_BOARD_STATUS_TOPIC:
            try:
                data = json.loads(payload_str)
                node_id = data.get('device', 'Unknown')
                version = data.get('version', 'Unknown')
                print(f"[BOARD RECON] Hardware: {node_id} | Firmware: {version} | Status: {data.get('status', 'N/A')}")
            except:
                pass

        elif topic == SMP_BOT_COMMANDS_TOPIC:
            try:
                data = json.loads(payload_str)
                command = data.get('command')
                target = data.get('target')
                print(f"[CONTROL COMMAND] Recv command: {command} for: {target}")

                if command == "set_auto_subsystems":
                    for k in auto_subsystems:
                        if k in data:
                            auto_subsystems[k] = bool(data[k])
                    print(f"[CONFIG SYNC] Updated auto_subsystems: {auto_subsystems}")

                if command == "set_line_notify":
                    line_notify_enabled = bool(data.get("enabled", True))
                    print(f"🔔 [CONFIG SYNC] line_notify_enabled set to: {line_notify_enabled}")

                if command in ["alarm_on", "security_alert"]:
                    current_time = time.time()
                    if (current_time - last_radar_alert_time) > 15:
                        send_line_broadcast("📡 [เรดาร์ HC-SR04] ตรวจพบวัตถุ/ผู้บุกรุกระยะประชิด! กรุณากรอกรหัสปลดล็อก")
                        last_radar_alert_time = current_time
                elif command in ["emergency_shutdown", "emergency_trip", "emg_trip", "emergency"]:
                    current_time = time.time()
                    if (current_time - last_emergency_alert_time) > 5:
                        reason = str(data.get("reason", "manual")).lower()
                        if reason == "flame":
                            send_line_broadcast("🔥 [ฉุกเฉิน: ตรวจพบเปลวไฟ!] เซนเซอร์ IR Flame ตรวจพบไฟไหม้! ระบบสั่งตัดไฟฉุกเฉิน (Factory Lockout) ทันที")
                        elif reason == "gas":
                            mq2 = data.get("mq2", "N/A")
                            limit = data.get("limit", 2500)
                            send_line_broadcast(f"💨 [ฉุกเฉิน: แก๊สรั่วเกินเกณฑ์!] เซนเซอร์ MQ-2 ตรวจพบควัน/แก๊สเข้มข้น (ค่า ADC: {mq2} > เกณฑ์ {limit})! ระบบสั่งตัดไฟฉุกเฉินทันที")
                        elif reason == "manual":
                            send_line_broadcast("🛑 [ฉุกเฉิน: กดปุ่ม E-STOP] มีการกดปุ่มตัดไฟฉุกเฉินด้วยมือ! ระบบตัดวงจรกำลังทั้งหมดทันที")
                        else:
                            send_line_broadcast("🚨 [เตือนภัยฉุกเฉิน] ตรวจพบการสั่งตัดการทำงานฉุกเฉิน (EMERGENCY STOP)! ระบบทำการตัดวงจรกำลังฉุกเฉินทั้งหมดทันที (Factory Lockout)")
                        last_emergency_alert_time = current_time
                elif command in ["emergency_clear", "reset_emergency"]:
                    send_line_broadcast("✅ [ระบบ SMP] ปลดล็อกสถานะฉุกเฉินแล้ว โรงงานพร้อมปฏิบัติงาน")

                if target == "camera":
                    if command == "enable":
                        camera_control_state["enabled"] = True
                        client.publish(SMP_CAMERA_CONTROL_TOPIC, json.dumps({"action": "enable_camera"}))
                    elif command == "disable":
                        camera_control_state["enabled"] = False
                        client.publish(SMP_CAMERA_CONTROL_TOPIC, json.dumps({"action": "disable_camera"}))
            except:
                pass

    except Exception as e:
        print(f"[MQTT Error] Processing incoming message failed: {e}")


mqtt_client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
mqtt_client.on_connect = on_connect
mqtt_client.on_message = on_message
try:
    mqtt_client.connect(MQTT_BROKER, MQTT_PORT, 60)
    mqtt_client.loop_start()
    print("[MQTT] Broker setup finalized.")
except Exception as e:
    print(f"[MQTT Startup Failed]: {e}")


# ================= [ ฟังก์ชันรันงานเบื้องหลัง (Background Threads) ] =================

# 1. ฟังก์ชันพ่นข้อมูลสถานะเซนเซอร์และปุ่มควบคุมส่งต่อให้ Node-RED ทุกๆ 10 วินาที
def publish_bot_telemetry():
    while True:
        if latest_telemetry_data:
            try:
                telemetry_to_publish = {
                    "timestamp": datetime.now().strftime('%Y-%m-%d %H:%M:%S'),
                    "temperature": latest_telemetry_data.get('temperature', 0.0),
                    "humidity": latest_telemetry_data.get('humidity', 0.0),
                    "motion_alert": latest_telemetry_data.get('motion_alert', False),
                    "light_raw": latest_telemetry_data.get('light_raw', 0),
                    "rain_raw": latest_telemetry_data.get('rain_raw', 0),
                    "soil_raw": latest_telemetry_data.get('soil_raw', 0),
                    "humidity_pump_active": humidity_pump_active,
                    "warehouse_light_active": warehouse_light_active,
                    "line_notify_enabled": line_notify_enabled
                }
                mqtt_client.publish(SMP_BOT_TELEMETRY_TOPIC, json.dumps(telemetry_to_publish))
            except Exception as e:
                print(f"⚠️ [MQTT PUSH Error] ส่งสถานะเทเลเมทรีล้มเหลว: {e}")
        time.sleep(10)

    # 2. ฟังก์ชันดึงยอดสต็อกขวดล่าสุดส่งออกพอร์ตสาย Hardware Serial ไปที่บอร์ด Arduino Uno (Node 3)


def send_bottle_count_to_node3():
    # 💡 ทริก: สามารถสลับชื่อพอร์ตเช่น 'COM3' หรือ 'COM4' ให้ตรงกับช่องพอร์ตเชื่อมต่อจริงในคอมพิวเตอร์ของคุณ
    serial_port = "COM3"
    try:
        ser = serial.Serial(serial_port, 115200, timeout=1)
        print(f"🔌 [SERIAL] เชื่อมต่อสายส่งพอร์ตไปยัง Arduino Uno สำเร็จที่ช่อง: {serial_port}")
    except Exception as e:
        print(f"⚠️ [SERIAL ERROR] ไม่สามารถต่อเชื่อมสาย USB ไปยังบอร์ด Arduino ({serial_port}): {e}")
        ser = None

    stock_file = f"{output_dir}/stock.json"
    while True:
        current_bottles = 0
        if os.path.exists(stock_file):
            try:
                with open(stock_file, 'r') as f:
                    stock_data = json.load(f)
                    current_bottles = stock_data.get("bottle", 0)
            except:
                pass

        # ถ้าระบบสายเชื่อมต่อทำงานปกติ ให้ส่งคำสั่ง STK:<count> เข้าบอร์ด Uno ตรงๆ
        if ser and ser.is_open:
            try:
                packet = f"STK:{current_bottles}\n"
                ser.write(packet.encode('utf-8'))
            except Exception as e:
                print(f"⚠️ [SERIAL TRANSMIT ERROR] พ่นสายส่งข้อมูลขวดล้มเหลว: {e}")
        else:
            # ลอจิกพยายามยิงเชื่อมต่อซ้ำกรณีที่สาย USB เคยหลุดพังไปก่อนหน้า
            try:
                ser = serial.Serial(serial_port, 115200, timeout=1)
            except:
                pass
        time.sleep(2)  # ให้ระบบทำการรีเฟรชข้อมูลส่งค่ายอดขวดทุกๆ 2 วินาที


# ================= [ โซนบริการระบบ Flask Server และจัดคีย์คำสั่ง LINE ] =================
app = Flask(__name__)


def make_flex_message(bottle_count, is_online=True, camera_enabled=True):
    status_text = "ปกติ (Online)" if is_online else "ออฟไลน์ (Offline)"
    status_color = "#00B512" if is_online else "#FF0000"
    camera_status_text = "เปิดใช้งาน" if camera_enabled else "ปิดใช้งาน"
    camera_status_color = "#00B512" if camera_enabled else "#FF0000"

    return {
        "type": "bubble",
        "body": {
            "type": "box",
            "layout": "vertical",
            "contents": [
                {"type": "text", "text": "📦 MC COMPUTER Warehouse", "weight": "bold", "size": "xl", "color": "#111111"},
                {
                    "type": "box", "layout": "vertical", "margin": "lg", "spacing": "sm",
                    "contents": [
                        {
                            "type": "box", "layout": "baseline", "spacing": "sm",
                            "contents": [
                                {"type": "text", "text": "สินค้าคงคลัง", "color": "#aaaaaa", "size": "sm", "flex": 4},
                                {"type": "text", "text": f"{bottle_count} ชิ้น", "wrap": True, "color": "#666666",
                                 "size": "sm", "flex": 8, "weight": "bold"}
                            ]
                        },
                        {
                            "type": "box", "layout": "baseline", "spacing": "sm",
                            "contents": [
                                {"type": "text", "text": "สถานะระบบ", "color": "#aaaaaa", "size": "sm", "flex": 4},
                                {"type": "text", "text": status_text, "wrap": True, "color": status_color,
                                 "size": "sm", "flex": 8, "weight": "bold"}
                            ]
                        },
                        {
                            "type": "box", "layout": "baseline", "spacing": "sm",
                            "contents": [
                                {"type": "text", "text": "สถานะกล้อง", "color": "#aaaaaa", "size": "sm", "flex": 4},
                                {"type": "text", "text": camera_status_text, "wrap": True, "color": camera_status_color,
                                 "size": "sm", "flex": 8, "weight": "bold"}
                            ]
                        }
                    ]
                }
            ]
        },
        "footer": {
            "type": "box", "layout": "vertical", "spacing": "sm",
            "contents": [
                {"type": "text", "text": f"อัปเดต: {datetime.now().strftime('%H:%M:%S')}", "size": "xs",
                 "color": "#aaaaaa", "align": "center"}
            ]
        }
    }


@app.route("/api/intrusion", methods=['POST'])
def receive_intrusion():
    global intrusion_data
    req_data = request.get_json()
    if req_data:
        intrusion_data["count"] = req_data.get("intrusion_count", intrusion_data["count"])
        intrusion_data["last_intrusion_time"] = datetime.now().strftime('%Y-%m-%d %H:%M:%S')
        intrusion_data["status"] = "ALERT" if req_data.get("detected", False) else "SAFE"
        return jsonify({"status": "success", "message": "Intrusion database synced"}), 200
    return jsonify({"status": "error", "message": "Invalid payload"}), 400


@app.route("/api/intrusion/stats", methods=['GET'])
def get_intrusion_stats():
    return jsonify(intrusion_data), 200


@app.route("/live_stream.jpg", methods=['GET'])
def get_live_stream_jpg():
    candidates = [
        "warehouse_logs/live_stream.jpg",
        "../SMP_AI/warehouse_logs/live_stream.jpg",
        "../prosmp/warehouse_logs/live_stream.jpg",
    ]
    for p in candidates:
        if os.path.exists(p):
            return send_file(p, mimetype='image/jpeg', max_age=0)
    return ("Camera snapshot not available", 404)


@app.route("/api/pump/toggle", methods=['POST'])
def toggle_pump():
    global humidity_pump_active
    req_data = request.get_json()
    if req_data and "state" in req_data:
        state = req_data["state"].lower()
        cmd_time = datetime.now().strftime('%H:%M:%S')
        if state == "on":
            cmd_payload = {"command": "pump_on", "target": "Node2", "time": cmd_time}
            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
            humidity_pump_active = False
            return jsonify({"status": "success", "message": "Pump command sent: ON"}), 200
        elif state == "off":
            cmd_payload = {"command": "pump_off", "target": "Node2", "time": cmd_time}
            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
            humidity_pump_active = False
            return jsonify({"status": "success", "message": "Pump command sent: OFF"}), 200
    return jsonify({"status": "error", "message": "Invalid payload"}), 400


@app.route("/api/sensors", methods=['GET'])
def get_sensors_data():
    if latest_telemetry_data:
        return jsonify(latest_telemetry_data), 200
    return jsonify({"status": "error", "message": "No sensor data available"}), 404


@app.route("/", methods=['GET', 'POST'])
@app.route("/callback", methods=['GET', 'POST'])
def callback():
    global line_notify_enabled
    if request.method == 'GET':
        return 'SMP LINE Bot Server Online', 200
    try:
        body = request.get_data(as_text=True)
        if not body:
            return 'OK'
        try:
            payload = json.loads(body)
        except Exception as json_err:
            print(f"⚠️ [LINE CALLBACK] Failed to parse JSON: {json_err}")
            return 'OK'

        events = payload.get("events", [])
        for event in events:
            user_id = event["source"].get("userId", "default_user")

            if event.get("type") == "message" and event["message"].get("type") == "text":
                user_text = event["message"]["text"].strip()
                print(f"💬 [LINE COMMAND] Received: {user_text}")
                reply_token = event["replyToken"]
                pending_image_path = f"{output_dir}/pending_img_{user_id}.jpg"

                if os.path.exists(pending_image_path):
                    # โหมดประมวลผลระบบดวงตาภาพถ่าย AI Vision ของไลน์บอท
                    try:
                        from PIL import Image
                        raw_image = Image.open(pending_image_path)
                        vision_instruction = "คุณคือตาอัจฉริยะประจำ Smart Warehouse จงวิเคราะห์และตอบคำถามจากภาพถ่ายที่ผู้ใช้ส่งมาอย่างละเอียด"
                        response = ai_client.models.generate_content(
                            model='gemini-2.5-flash',
                            contents=[raw_image, user_text],
                            config={'system_instruction': vision_instruction}
                        )
                        reply_text = response.text
                        os.remove(pending_image_path)
                    except Exception as e:
                        reply_text = "ขออภัยครับ ระบบประมวลผลภาพสายตา AI ขัดข้อง"

                    reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": reply_text}]}
                    reply_line(reply_token, reply_payload)
                else:                # ---------------- [ ชุดคำสั่งระบบออโต้เฉพาะส่วน (Selective Auto Interlocks) ] ----------------
                    txt_lower = user_text.strip().lower()
                    is_turn_on = any(kw in txt_lower for kw in ["เปิด", "enable", "start", "on"])
                    # In Thai: "ปิด" is inside "เปิด" (เ-ป-ิ-ด), so use negative lookbehind (?<!เ)ปิด
                    is_turn_off = bool(re.search(r'(?<!เ)ปิด', txt_lower)) or any(kw in txt_lower for kw in ["disable", "stop", "off", "mute"])
                    is_auto_ctx = any(kw in txt_lower for kw in ["ออโต้", "auto", "อัตโนมัติ"])

                    # Check subsystem presence
                    has_fan = any(kw in txt_lower for kw in ["พัดลม", "fan", "มอเตอร์พัดลม", "มอเตอร์ พัดลม", "อุณหภูมิ"])
                    has_pump = any(kw in txt_lower for kw in ["ปั๊ม", "ปั้ม", "pump", "ความชื้นดิน", "ความชื้นในดิน", "มอเตอร์ปั๊ม", "มอเตอร์ ปั๊ม", "มอเตอร์ปั้ม"])
                    has_servo = any(kw in txt_lower for kw in ["เซอร์โว", "servo", "เรดาร์", "radar", "hc-sr04", "hcsr04", "ultrasonic", "อัลตราโซนิค", "อัลตราโซนิก"])
                    has_flame = any(kw in txt_lower for kw in ["ไฟไหม้", "flame", "เปลวไฟ", "เฟรมเซนเซอร์", "เฟลมเซนเซอร์", "เซนเซอร์ไฟ", "เซนเซอร์เปลวไฟ"])
                    has_gas = any(kw in txt_lower for kw in ["แก๊ส", "gas", "mq", "mq2", "mq-2", "ควัน"])
                    has_pir = any(kw in txt_lower for kw in ["pir", "ไฟแสงสว่าง", "ไฟคลัง", "ส่องสว่าง", "ไฟกลางคืน", "ไฟ pir"]) or ("ไฟ" in txt_lower and not has_flame)
                    has_pair = any(kw in txt_lower for kw in ["ระบบคู่นี้", "คู่นี้", "พัดลมและปั๊ม", "พัดลมและปั้ม", "พัดลมกับปั๊ม", "พัดลมกับปั้ม"])

                    if has_pair:
                        has_fan = True
                        has_pump = True

                    # 1. ตรวจสอบสถานะระบบออโต้ทั้งหมด
                    if any(kw in txt_lower for kw in ["สถานะ ออโต้", "สถานะออโต้", "auto status", "เช็คออโต้", "ตรวจสอบออโต้", "ดูออโต้"]):
                        def state_str(k): return "🟢 เปิดทำงาน (Active)" if auto_subsystems.get(k, True) else "⚪ ปิดทำงาน (Muted)"
                        msg = (
                            "⚙️ [รายงานสถานะระบบอัตโนมัติเฉพาะส่วน (Selective Auto Interlocks)]\n"
                            f"1. 🌀 พัดลม & อุณหภูมิ: {state_str('auto_fan_temp')}\n"
                            f"2. 💧 ปั๊มน้ำ & ความชื้นดิน: {state_str('auto_pump_soil')}\n"
                            f"3. 📡 เรดาร์ & เซอร์โว: {state_str('auto_radar_servo')}\n"
                            f"4. 🔥 ตรวจจับเปลวไฟ: {state_str('auto_flame_sentinel')}\n"
                            f"5. 💨 ตรวจจับแก๊สรั่ว: {state_str('auto_mq_gas_sentinel')}\n"
                            f"6. 💡 ไฟคลังแสงสว่าง PIR: {state_str('auto_pir_lighting')}\n\n"
                            "💡 ตัวอย่างคำสั่งสั่งงานได้ทันที:\n- 'ออโต้ ปิด พัดลม' / 'ออโต้ เปิด พัดลม'\n- 'ออโต้ ปิด ปั๊ม' / 'ออโต้ เปิด ปั๊ม'\n- 'ออโต้ ปิด เซอร์โว'\n- 'เปิดโหมดออโต้แต่ปิดการทำงานของระบบคู่นี้'\n- 'เปิดออโต้ ปิดพัดลม'"
                        )
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": msg}]}
                        reply_line(reply_token, reply_payload)

                    # 2. คำสั่งผสม: เปิดโหมดออโต้แต่เลือกปิดบางระบบ
                    elif is_auto_ctx and is_turn_on and is_turn_off and any([has_fan, has_pump, has_servo, has_flame, has_gas, has_pir, has_pair]):
                        disabled_items = []
                        if has_fan:
                            auto_subsystems["auto_fan_temp"] = False
                            disabled_items.append("พัดลมระบายอากาศ & อุณหภูมิ")
                        if has_pump:
                            auto_subsystems["auto_pump_soil"] = False
                            disabled_items.append("ปั๊มน้ำ & ความชื้นดิน")
                        if has_servo:
                            auto_subsystems["auto_radar_servo"] = False
                            disabled_items.append("เรดาร์ & เซอร์โว HC-SR04")
                        if has_flame:
                            auto_subsystems["auto_flame_sentinel"] = False
                            disabled_items.append("ตรวจจับเปลวไฟ Flame")
                        if has_gas:
                            auto_subsystems["auto_mq_gas_sentinel"] = False
                            disabled_items.append("ตรวจจับแก๊ส MQ-2")
                        if has_pir:
                            auto_subsystems["auto_pir_lighting"] = False
                            disabled_items.append("ไฟคลัง PIR")

                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "auto_on", "target": "all"}))
                        publish_subsystems_state()
                        msg = f"🤖 [โหมดอัตโนมัติ] เปิดระบบ Auto-Pilot สำเร็จ โดยเลือกปิดการทำงานเฉพาะส่วน: {', '.join(disabled_items)} ตามคำสั่งเรียบร้อยครับ!"
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": msg}]}
                        reply_line(reply_token, reply_payload)

                    # 3. คำสั่งปิดการทำงานระบบย่อยเฉพาะส่วน (Selective Disabling)
                    elif is_turn_off and (is_auto_ctx or any(kw in txt_lower for kw in ["ปิดการทำงาน", "ปิดระบบ", "auto disable"])) and any([has_fan, has_pump, has_servo, has_flame, has_gas, has_pir, has_pair]):
                        disabled_items = []
                        if has_fan:
                            auto_subsystems["auto_fan_temp"] = False
                            disabled_items.append("พัดลมระบายอากาศ & อุณหภูมิ")
                        if has_pump:
                            auto_subsystems["auto_pump_soil"] = False
                            disabled_items.append("ปั๊มน้ำ & ความชื้นดิน")
                        if has_servo:
                            auto_subsystems["auto_radar_servo"] = False
                            disabled_items.append("เรดาร์ & เซอร์โว HC-SR04")
                        if has_flame:
                            auto_subsystems["auto_flame_sentinel"] = False
                            disabled_items.append("ตรวจจับเปลวไฟ Flame")
                        if has_gas:
                            auto_subsystems["auto_mq_gas_sentinel"] = False
                            disabled_items.append("ตรวจจับแก๊ส MQ-2")
                        if has_pir:
                            auto_subsystems["auto_pir_lighting"] = False
                            disabled_items.append("ไฟคลัง PIR")

                        publish_subsystems_state()
                        msg = f"🛑 [ระบบออโต้] ปิดการทำงานอัตโนมัติของ: {', '.join(disabled_items)} สำเร็จ (ระบบและเซนเซอร์อื่นยังทำงานตามปกติ)"
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": msg}]}
                        reply_line(reply_token, reply_payload)

                    # 4. คำสั่งเปิดการทำงานระบบย่อยเฉพาะส่วน (Selective Enabling)
                    elif is_turn_on and (is_auto_ctx or any(kw in txt_lower for kw in ["เปิดการทำงาน", "เปิดระบบ", "auto enable"])) and any([has_fan, has_pump, has_servo, has_flame, has_gas, has_pir, has_pair]):
                        enabled_items = []
                        if has_fan:
                            auto_subsystems["auto_fan_temp"] = True
                            enabled_items.append("พัดลมระบายอากาศ & อุณหภูมิ")
                        if has_pump:
                            auto_subsystems["auto_pump_soil"] = True
                            enabled_items.append("ปั๊มน้ำ & ความชื้นดิน")
                        if has_servo:
                            auto_subsystems["auto_radar_servo"] = True
                            enabled_items.append("เรดาร์ & เซอร์โว HC-SR04")
                        if has_flame:
                            auto_subsystems["auto_flame_sentinel"] = True
                            enabled_items.append("ตรวจจับเปลวไฟ Flame")
                        if has_gas:
                            auto_subsystems["auto_mq_gas_sentinel"] = True
                            enabled_items.append("ตรวจจับแก๊ส MQ-2")
                        if has_pir:
                            auto_subsystems["auto_pir_lighting"] = True
                            enabled_items.append("ไฟคลัง PIR")

                        publish_subsystems_state()
                        msg = f"✅ [ระบบออโต้] เปิดการทำงานอัตโนมัติของ: {', '.join(enabled_items)} สำเร็จ"
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": msg}]}
                        reply_line(reply_token, reply_payload)

                    # 5. เปิด/ปิดระบบออโต้ภาพรวม หรือปุ่ม Rich Menu [D]
                    elif is_auto_ctx and is_turn_on and not is_turn_off:
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        if not is_sys_online:
                            reply_payload = {"replyToken": reply_token, "messages": [
                                {"type": "text", "text": "⚠️ [แจ้งเตือน] ระบบหลักยังอยู่ในสถานะ Standby กรุณากดเปิดระบบ (SYSTEM ON) ก่อนเปิดโหมด Auto"}]}
                            reply_line(reply_token, reply_payload)
                        else:
                            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "auto_on", "target": "all"}))
                            reply_payload = {"replyToken": reply_token, "messages": [
                                {"type": "text", "text": "🤖 [โหมดอัตโนมัติ] เปิดระบบ Auto-Pilot สำเร็จ เซนเซอร์ควบคุมพัดลมและปั๊มน้ำอัตโนมัติ"}]}
                            reply_line(reply_token, reply_payload)

                    elif is_auto_ctx and is_turn_off:
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "auto_off", "target": "all"}))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "✋ [โหมดควบคุมด้วยมือ] ปิดระบบอัตโนมัติ สลับเข้าสู่โหมด Manual Control 100%"}]}
                        reply_line(reply_token, reply_payload)

                    # ปุ่ม Rich Menu [D] หรือพิมพ์ "โหมดออโต้" โดดๆ (Toggle)
                    elif any(kw in txt_lower for kw in ["โหมดออโต้", "auto pilot", "auto mode"]):
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        if not is_sys_online:
                            reply_payload = {"replyToken": reply_token, "messages": [
                                {"type": "text", "text": "⚠️ [แจ้งเตือน] ระบบหลักยังอยู่ในสถานะ Standby กรุณากดเปิดระบบ (SYSTEM ON) ก่อนเปิดโหมด Auto"}]}
                            reply_line(reply_token, reply_payload)
                        else:
                            cur_auto = bool(latest_telemetry_data.get('auto_mode', False))
                            if cur_auto:
                                mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "auto_off", "target": "all"}))
                                msg = "✋ [โหมดควบคุมด้วยมือ] ปิดระบบอัตโนมัติ สลับเข้าสู่โหมด Manual Control 100%"
                            else:
                                mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "auto_on", "target": "all"}))
                                msg = "🤖 [โหมดอัตโนมัติ] เปิดระบบ Auto-Pilot สำเร็จ เซนเซอร์ควบคุมพัดลมและปั๊มน้ำอัตโนมัติ"
                            reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": msg}]}
                            reply_line(reply_token, reply_payload)

                    elif "เปิดเซนเซอร์น้ำและดิน" in user_text:
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC,
                                            json.dumps({"command": "enable_soil_rain", "target": "Node2"}))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🌱 [ระบบเซนเซอร์] เปิดการทำงานเซนเซอร์วัดดินและน้ำฝนเรียบร้อยแล้ว"}]}
                        reply_line(reply_token, reply_payload)

                    elif "ปิดเซนเซอร์น้ำและดิน" in user_text:
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC,
                                            json.dumps({"command": "disable_soil_rain", "target": "Node2"}))
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text",
                                                                                  "text": "🚫 [ระบบเซนเซอร์] ปิดการทำงานเซนเซอร์วัดดินและน้ำฝนเรียบร้อยแล้ว (เซนเซอร์อื่นยังทำงานตามปกติ)"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["เปิดระบบ", "เปิดบอร์ด", "sys on", "system on"]):
                        cmd_payload = {"command": "sys_on", "target": "all", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text",
                                                                                  "text": "⚡ [ระบบ SMP] เปิดระบบหลักสำเร็จ (SYSTEM ONLINE) คลังสินค้าพร้อมปฏิบัติงาน"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ปิดระบบ", "ปิดบอร์ด", "sys off", "system off"]):
                        cmd_payload = {"command": "sys_off", "target": "all", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🛑 [ระบบ SMP] ปิดระบบหลักสำเร็จ (SYSTEM OFFLINE) ตัดการทำงานของอุปกรณ์กำลังทั้งหมดเพื่อความปลอดภัย"}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ ตรวจสอบความปลอดภัย: ปลดล็อก vs ล็อกคลังสินค้า ] ---
                    has_unlock_explicit = any(kw in txt_lower for kw in ["ปลดล็อก", "ปลดล็อค", "unlock", "เลิกล็อก", "เลิกล็อค"])
                    has_lock_kw = any(kw in txt_lower for kw in ["lock", "ล็อก", "ล็อค", "vault", "lockdown"])
                    has_warehouse_kw = any(kw in txt_lower for kw in ["คลัง", "warehouse", "warehose"])
                    is_safe_turn_off = bool(re.search(r'(?<!เ)ปิด', txt_lower)) or any(kw in txt_lower for kw in ["off", "stop", "ยกเลิก", "เลิก", "ดับ", "disable", "mute"])
                    is_safe_turn_on = any(kw in txt_lower for kw in ["เปิด", "enable", "start", "on"])

                    # 1. ปลดล็อกคลังสินค้า (Unlock)
                    if has_unlock_explicit or (is_safe_turn_off and has_lock_kw):
                        cmd_payload = {"command": "unlock_warehouse", "target": "all", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🔓 [ระบบความปลอดภัย] ปลดล็อกคลังสินค้า (Unlock Warehouse) สู่สภาวะปกติเรียบร้อยแล้ว"}]}
                        reply_line(reply_token, reply_payload)

                    # 2. ล็อกคลังสินค้า (Lockdown / Warehouse Locked)
                    elif (has_lock_kw and has_warehouse_kw) or any(kw in txt_lower for kw in ["ล็อกคลัง", "ล็อคคลัง", "lock warehouse", "lock warehose", "vault lockdown", "ล็อกคลังสินค้า", "ล็อคคลังสินค้า", "lockdown"]) or (is_safe_turn_on and has_lock_kw):
                        cmd_payload = {"command": "lock_warehouse", "target": "all", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🔒 [ระบบความปลอดภัย] ล็อกคลังสินค้าเรียบร้อย (Warehouse Locked) เปิดระบบเฝ้าระวังผู้บุกรุกและแสงไฟ 24 ชม."}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ตัดไฟฉุกเฉิน", "ฉุกเฉิน", "e-stop", "emergency stop"]):
                        cmd_payload = {"command": "emergency_shutdown", "target": "all", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🚨 [EMERGENCY TRIP] ตัดการทำงานฉุกเฉินสำเร็จ! ล็อกดาวน์ระบบและตัดไฟอุปกรณ์กำลังทั้งหมดเรียบร้อยแล้ว"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ปลดล็อกฉุกเฉิน", "รีเซ็ตฉุกเฉิน", "reset emergency"]):
                        cmd_payload = {"command": "reset_emergency", "target": "all", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "✅ [SAFETY RESET] ปลดล็อกระบบฉุกเฉินสำเร็จ รีเซ็ตสภาวะโรงงานสู่สถานะพร้อมปฏิบัติงาน"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ถ่ายรูป", "ถ่ายภาพ", "สแนปชอต", "snapshot", "ภาพสด"]):
                        cmd_payload = {"command": "capture_now", "target": "camera", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "📸 [AI CAMERA] กำลังบันทึกภาพถ่ายสดจากกล้องวงจรปิดคลังสินค้า และอัปโหลดขึ้นคลาวด์ ImgBB กรุณารอสักครู่ครับท่านประธาน..."}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ Rich Menu ปุ่ม A: สถานะระบบ (SYSTEM STATUS) ] ---
                    elif any(kw in txt_lower for kw in ["สถานะระบบ", "สถานะ", "status", "ดูจำนวน", "ถานะระบบ", "ถานะ", "system status"]):
                        current_bottles = 0
                        stock_file = f"{output_dir}/stock.json"
                        is_stock_active = False
                        if os.path.exists(stock_file):
                            file_mod_time = os.path.getmtime(stock_file)
                            if time.time() - file_mod_time <= 15:
                                is_stock_active = True
                            try:
                                with open(stock_file, 'r') as f:
                                    stock_data = json.load(f)
                                    current_bottles = stock_data.get("bottle", 0)
                            except:
                                pass

                        flex_data = make_flex_message(current_bottles, is_stock_active, camera_control_state["enabled"])
                        
                        def get_status_level(val, low, high):
                            if val > high: return "🔴 (สูง/อันตราย)"
                            if val > low: return "🟡 (เริ่มสูง/เฝ้าระวัง)"
                            return "🟢 (ปกติ)"

                        is_sys_on = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        sensor_summary = (
                            f"📊 [รายงานสถานะเซนเซอร์และระบบ SMP]\n"
                            f"🌡️ อุณหภูมิ: {latest_telemetry_data.get('temperature', 0.0)}°C {get_status_level(latest_telemetry_data.get('temperature', 0.0), 35, 40)}\n"
                            f"💧 ความชื้น: {latest_telemetry_data.get('humidity', 0.0)}% {get_status_level(latest_telemetry_data.get('humidity', 0.0), 60, 75)}\n"
                            f"🌱 ความชื้นดิน: {latest_telemetry_data.get('soil_raw', 0)} {get_status_level(latest_telemetry_data.get('soil_raw', 0), 1500, 3000)}\n"
                            f"🌧️ น้ำฝน: {latest_telemetry_data.get('rain_raw', 4095)} {'🟢 (ปกติ)' if latest_telemetry_data.get('rain_raw', 4095) > 2000 else '🔴 (ฝนตก)'}\n"
                            f"🚶 การเคลื่อนไหว: {'พบ' if latest_telemetry_data.get('motion_alert') else 'ไม่พบ'}\n"
                            f"💡 แสง: {latest_telemetry_data.get('light_raw', 0)} {'🟢 (สว่าง)' if latest_telemetry_data.get('light_raw', 0) <= 2500 else '🟡 (มืด)'}\n"
                            f"⚡ สภาวะระบบ: {'🟢 ออนไลน์ (ONLINE)' if is_sys_on else '⚪ สแตนด์บาย (STANDBY)'}\n"
                            f"🤖 โหมด Auto: {'🟢 เปิด' if latest_telemetry_data.get('auto_mode') else '⚪ ปิด'}\n"
                            f"🔒 ล็อกคลัง: {'🔴 ล็อกดาวน์' if latest_telemetry_data.get('warehouse_locked') else '🟢 ปลดล็อก'}\n"
                            f"🔔 แจ้งเตือน LINE: {'🟢 เปิด' if line_notify_enabled else '🔕 ปิดชั่วคราว (MUTED)'}"
                        )
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "flex", "altText": f"รายงานสต็อกปัจจุบัน: {current_bottles} ชิ้น", "contents": flex_data},
                            {"type": "text", "text": sensor_summary}
                        ]}
                        reply_line(reply_token, reply_payload)

                    elif "รายงานเซนเซอร์" in user_text:
                        if latest_telemetry_data:
                            def get_status_level(val, low, high):
                                if val > high: return "🔴 (สูง/อันตราย)"
                                if val > low: return "🟡 (เริ่มสูง/เฝ้าระวัง)"
                                return "🟢 (ปกติ)"

                            msg = (f"📊 รายงานสถานะเซนเซอร์แบบประเมินระดับความปลอดภัย:\n"
                                   f"🌡️ อุณหภูมิ: {latest_telemetry_data.get('temperature')}°C {get_status_level(latest_telemetry_data.get('temperature', 0), 35, 40)}\n"
                                   f"💧 ความชื้น: {latest_telemetry_data.get('humidity')}% {get_status_level(latest_telemetry_data.get('humidity', 0), 60, 75)}\n"
                                   f"🌱 ความชื้นดิน: {latest_telemetry_data.get('soil_raw')} {get_status_level(latest_telemetry_data.get('soil_raw', 0), 1500, 3000)}\n"
                                   f"🌧️ น้ำฝน: {latest_telemetry_data.get('rain_raw')} {'🟢 (ปกติ)' if latest_telemetry_data.get('rain_raw', 4095) > 2000 else '🔴 (ฝนตก)'}\n"
                                   f"🚶 การเคลื่อนไหว: {'พบ' if latest_telemetry_data.get('motion_alert') else 'ไม่พบ'}\n"
                                   f"💡 แสง: {latest_telemetry_data.get('light_raw')} {'🟢 (สว่าง)' if latest_telemetry_data.get('light_raw', 0) <= 2500 else '🟡 (มืด)'}")
                        else:
                            msg = "ไม่มีข้อมูลรายงานเซนเซอร์ในระบบคลาวด์ขณะนี้"
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": msg}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ คำสั่งเปิด/ปิดการแจ้งเตือน LINE เพื่อเซฟโควตา ] ---
                    elif any(kw in txt_lower for kw in ["เปิดแจ้งเตือนไลน์", "เปิดเตือนไลน์", "unmute line", "เปิดแจ้งเตือน"]):
                        line_notify_enabled = True
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "set_line_notify", "enabled": True, "target": "all"}))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🔔 [การแจ้งเตือน LINE] เปิดรับข้อความแจ้งเตือนอัตโนมัติแล้ว ระบบจะส่งข้อความเตือนเมื่อตรวจพบเหตุการณ์สำคัญ"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["mute line"]) or bool(re.search(r'(?<!เ)ปิดแจ้งเตือน', txt_lower)) or bool(re.search(r'(?<!เ)ปิดเตือน', txt_lower)):
                        line_notify_enabled = False
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps({"command": "set_line_notify", "enabled": False, "target": "all"}))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": "🔕 [การแจ้งเตือน LINE] ปิดการแจ้งเตือนชั่วคราวเรียบร้อยแล้ว (เซฟโควตาข้อความ LINE - สามารถเปิดใหม่ได้ทุกเมื่อ)"}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ Rich Menu ปุ่ม F: แดชบอร์ด SCADA ] ---
                    elif any(kw in txt_lower for kw in ["แดชบอร์ด scada", "scada dashboard", "แดชบอร์ด", "scada"]):
                        scada_msg = (
                            "📊 [MC COMPUTER SCADA DASHBOARD]\n"
                            "🔗 ลิงก์เข้าสู่แดชบอร์ดควบคุมโรงงาน: http://127.0.0.1:1880/dashboard/\n\n"
                            "📌 แท็บหลักบนหน้าจอ SCADA:\n"
                            "1. Overview & Interlocks (เปิด/ปิดระบบ, โหมด Auto, ล็อกคลัง, ตัดฉุกเฉิน, สลับเปิด/ปิดแจ้งเตือน LINE)\n"
                            "2. Environment & Telemetry (อุณหภูมิ, ความชื้น, แสง, ดิน, น้ำฝน, คุมปั๊ม/พัดลม)\n"
                            "3. Security & Perimeter Radar (เรดาร์ 180°, เซอร์โว Jog, เซนเซอร์แก๊ส MQ-2, เซนเซอร์เปลวไฟ)\n"
                            "4. Logistics & Conveyor (สเต็ปเปอร์สายพาน, นับสต็อกขวด)\n"
                            "5. Access Control (รหัสผ่าน & RFID RC522)\n"
                            "6. Thresholds & RGB Palette (ปรับขีดจำกัดวิกฤต & สีไฟเตือนภัย)\n"
                            "7. AI Vision Live Surveillance (กล้องตรวจจับผู้บุกรุก & นับขวด)"
                        )
                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": scada_msg}]}
                        reply_line(reply_token, reply_payload)

                                        # --- [ ตั้งค่าและปรับเกณฑ์เซนเซอร์อัตโนมัติ (Threshold Limits: Temp & Soil) ] ---
                    temp_lim_match = re.search(r'(?:ตั้ง|ปรับ|กำหนด|แก้|เปลี่ยน)?\s*(?:เกณฑ์|ลิมิต|threshold|limit)\s*(?:อุณหภูมิ|ความร้อน|พัดลม|temp(?:erature)?)\s*(?:เป็น|ที่|=|:)?\s*(\d+(?:\.\d+)?)', txt_lower)
                    if not temp_lim_match:
                        temp_lim_match = re.search(r'(?:อุณหภูมิ|ความร้อน|พัดลม|temp(?:erature)?)\s*(?:เกณฑ์|ลิมิต|threshold|limit)\s*(?:เป็น|ที่|=|:)?\s*(\d+(?:\.\d+)?)', txt_lower)

                    soil_lim_match = re.search(r'(?:ตั้ง|ปรับ|กำหนด|แก้|เปลี่ยน)?\s*(?:เกณฑ์|ลิมิต|threshold|limit)\s*(?:ดิน|ความชื้นดิน|ปั๊มน้ำ|ปั้มน้ำ|ปั๊ม|ปั้ม|soil)\s*(?:เป็น|ที่|=|:)?\s*(\d+)', txt_lower)
                    if not soil_lim_match:
                        soil_lim_match = re.search(r'(?:ดิน|ความชื้นดิน|ปั๊มน้ำ|ปั้มน้ำ|ปั๊ม|ปั้ม|soil)\s*(?:เกณฑ์|ลิมิต|threshold|limit)\s*(?:เป็น|ที่|=|:)?\s*(\d+)', txt_lower)

                    if temp_lim_match:
                        new_temp = float(temp_lim_match.group(1))
                        new_temp = max(20.0, min(60.0, new_temp))
                        cmd_payload = {"command": "set_temp_limit", "value": new_temp, "target": "all", "source": "line_bot", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": f"🌡️ [ตั้งเกณฑ์อุณหภูมิพัดลม] ปรับเกณฑ์อุณหภูมิเปิดพัดลมเป็น {new_temp:.1f}°C สำเร็จ (พัดลมจะระบายอากาศอัตโนมัติเมื่อ Temp > {new_temp:.1f}°C)"}]}
                        reply_line(reply_token, reply_payload)

                    elif soil_lim_match:
                        new_soil = int(soil_lim_match.group(1))
                        new_soil = max(500, min(4000, new_soil))
                        cmd_payload = {"command": "set_soil_limit", "value": new_soil, "target": "all", "source": "line_bot", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token, "messages": [
                            {"type": "text", "text": f"🌱 [ตั้งเกณฑ์ความชื้นดินปั๊มน้ำ] ปรับเกณฑ์ความชื้นดินเป็น {new_soil} ADC สำเร็จ (มินิปั๊มจะทำงานอัตโนมัติเมื่อค่าดินแห้ง > {new_soil} ADC)"}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ ควบคุมไฟสถานะ RGB LED (Node 1) ] ---
                    elif any(kw in txt_lower for kw in ["rgb", "ไฟสถานะ", "ไฟ rgb"]):
                        target_color = "GREEN"
                        color_th = "สีเขียว"
                        r, g, b = 0, 255, 0
                        if any(c in txt_lower for c in ["off", "ดับ"]) or bool(re.search(r"(?<!เ)ปิด", txt_lower)):
                            target_color = "OFF"
                            color_th = "ปิดไฟ (OFF)"
                            r, g, b = 0, 0, 0
                        elif any(c in txt_lower for c in ["แดง", "red"]):
                            target_color = "RED"
                            color_th = "สีแดง"
                            r, g, b = 255, 0, 0
                        elif any(c in txt_lower for c in ["น้ำเงิน", "blue"]):
                            target_color = "BLUE"
                            color_th = "สีน้ำเงิน"
                            r, g, b = 0, 0, 255
                        elif any(c in txt_lower for c in ["ฟ้า", "cyan", "ไซแอน"]):
                            target_color = "CYAN"
                            color_th = "สีฟ้าไซแอน"
                            r, g, b = 0, 255, 255
                        elif any(c in txt_lower for c in ["เหลือง", "yellow", "amber"]):
                            target_color = "YELLOW"
                            color_th = "สีเหลืองอำพัน"
                            r, g, b = 255, 191, 0
                        elif any(c in txt_lower for c in ["ชมพู", "magenta", "ม่วง"]):
                            target_color = "MAGENTA"
                            color_th = "สีชมพูมาเจนต้า"
                            r, g, b = 255, 0, 255
                        elif any(c in txt_lower for c in ["ขาว", "white"]):
                            target_color = "WHITE"
                            color_th = "สีขาว"
                            r, g, b = 255, 255, 255

                        cmd_payload = {"command": "set_rgb", "target": "Node1", "value": target_color, "r": r, "g": g, "b": b, "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        warn = "" if is_sys_online else "\n⚠️ หมายเหตุ: ขณะนี้ระบบหลักอยู่ในสถานะ Standby กรุณากด SYSTEM ON เพื่อจ่ายไฟให้อุปกรณ์"
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": f"🌈 [ไฟสถานะ RGB LED] ส่งคำสั่งปรับไฟ RGB เป็น {color_th} สำเร็จ{warn}"}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ ควบคุมสเต็ปเปอร์มอเตอร์ สายพานคลังสินค้า (Flexible Natural Parser) ] ---
                    elif any(kw in txt_lower for kw in ["สเต็ป", "สเตป", "stepper", "step", "มอเตอร์สายพาน", "สายพาน"]):
                        is_stop = any(kw in txt_lower for kw in ["หยุด", "stop", "off", "พัก", "เลิก"]) or bool(re.search(r"(?<!เ)ปิด", txt_lower))
                        is_ccw = any(kw in txt_lower for kw in ["ทวน", "ccw", "ย้อน", "ถอย", "กลับ"])
                        rpm_match = re.search(r'(\d+)\s*(?:rpm|รอบ)?', txt_lower)

                        if is_stop:
                            cmd_payload = {"command": "stepper_run", "target": "Node1", "value": "STOP", "time": datetime.now().strftime("%H:%M:%S")}
                            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": "🛑 [ระบบสายพานลำเลียง] สั่งหยุดการหมุนของสเต็ปเปอร์มอเตอร์ (Stepper Motor STOP) สำเร็จ"}]}
                            reply_line(reply_token, reply_payload)
                        else:
                            rpm_str = ""
                            if rpm_match and int(rpm_match.group(1)) > 0:
                                rpm_val = min(15, max(1, int(rpm_match.group(1))))
                                spd_payload = {"command": "stepper_speed", "target": "Node1", "value": rpm_val}
                                mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(spd_payload))
                                rpm_str = f" ที่ความเร็ว {rpm_val} RPM"

                            dir_val = "RUN_CCW" if is_ccw else "RUN_CW"
                            dir_th = "ทวนเข็มนาฬิกา (CCW)" if is_ccw else "ตามเข็มนาฬิกา (CW)"
                            cmd_payload = {"command": "stepper_run", "target": "Node1", "value": dir_val, "time": datetime.now().strftime("%H:%M:%S")}
                            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                            is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                            warn = "" if is_sys_online else "\n⚠️ หมายเหตุ: ขณะนี้ระบบหลักอยู่ในสถานะ Standby กรุณากด SYSTEM ON เพื่อจ่ายไฟให้อุปกรณ์"
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": f"⚙️ [ระบบสายพานลำเลียง] สั่งสเต็ปเปอร์มอเตอร์หมุน {dir_th}{rpm_str} สำเร็จ{warn}"}]}
                            reply_line(reply_token, reply_payload)

                    # --- [ ควบคุมไฟส่องสว่าง LED ] ---
                    elif any(kw in txt_lower for kw in ["เปิดไฟ", "เปิดหลอดไฟ", "เปิดไฟled", "เปิดไฟ led", "เปิด led", "เปิดไป led", "เปิดไปled", "led on", "ไฟ on"]) or (any(kw in txt_lower for kw in ["เปิด", "on"]) and any(kw in txt_lower for kw in ["ไฟ", "led", "หลอดไฟ"]) and not any(k in txt_lower for k in ["rgb"])):
                        cmd_payload = {"command": "led_on", "target": "Node2", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        warn = "" if is_sys_online else "\n⚠️ หมายเหตุ: ขณะนี้ระบบหลักอยู่ในสถานะ Standby กรุณากด SYSTEM ON เพื่อจ่ายไฟให้อุปกรณ์"
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": f"💡 [ระบบแสงสว่าง] ส่งคำสั่งเปิดไฟส่องสว่างคลังสินค้าสำเร็จ (LED Manual ON){warn}"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ปิดไฟ", "ปิดหลอดไฟ", "ปิดไฟled", "ปิดไฟ led", "ปิด led", "ดับไฟ", "led off", "ไฟ off", "ปิดไฟคลัง"]) or ((any(kw in txt_lower for kw in ["ดับ", "off"]) or bool(re.search(r'(?<!เ)ปิด', txt_lower))) and any(kw in txt_lower for kw in ["ไฟ", "led", "หลอดไฟ"]) and not any(k in txt_lower for k in ["rgb"])):
                        cmd_payload = {"command": "led_off", "target": "Node2", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": "🌑 [ระบบแสงสว่าง] ส่งคำสั่งปิดไฟส่องสว่างคลังสินค้าสำเร็จ (LED Manual OFF)"}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ ควบคุมปั๊มน้ำ ] ---
                    elif any(kw in txt_lower for kw in ["เปิดปั๊ม", "เปิดปั้ม", "เปิดปั๊มน้ำ", "เปิดปั้มน้ำ", "ปั๊ม on", "pump on", "รดน้ำ"]):
                        cmd_payload = {"command": "pump_on", "target": "Node2", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        warn = "" if is_sys_online else "\n⚠️ หมายเหตุ: ขณะนี้ระบบหลักอยู่ในสถานะ Standby กรุณากด SYSTEM ON เพื่อจ่ายไฟให้อุปกรณ์"
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": f"💧 [ระบบควบคุมปั๊มน้ำ] ส่งคำสั่งเปิดมินิปั๊มน้ำสำเร็จ{warn}"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ปิดปั๊ม", "ปิดปั้ม", "ปิดปั๊มน้ำ", "ปิดปั้มน้ำ", "หยุดปั๊ม", "หยุดปั้ม", "ดับปั๊ม", "ดับปั้ม", "ปั๊ม off", "pump off"]) or ((any(kw in txt_lower for kw in ["หยุด", "ดับ", "off"]) or bool(re.search(r'(?<!เ)ปิด', txt_lower))) and any(kw in txt_lower for kw in ["ปั๊ม", "ปั้ม", "pump"])):
                        cmd_payload = {"command": "pump_off", "target": "Node2",
                                       "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": "🛑 [ระบบควบคุมปั๊มน้ำ] ส่งคำสั่งปิดมินิปั๊มน้ำสำเร็จ"}]}
                        reply_line(reply_token, reply_payload)

                    # --- [ ควบคุมพัดลม ] ---
                    elif any(kw in txt_lower for kw in ["เปิดพัดลม", "พัดลม on", "fan on"]):
                        cmd_payload = {"command": "fan_on", "target": "Node2", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        warn = "" if is_sys_online else "\n⚠️ หมายเหตุ: ขณะนี้ระบบหลักอยู่ในสถานะ Standby กรุณากด SYSTEM ON เพื่อจ่ายไฟให้อุปกรณ์"
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": f"🌀 [ระบบระบายอากาศ] ส่งคำสั่งเปิดพัดลมระบายอากาศสำเร็จ{warn}"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["ปิดพัดลม", "หยุดพัดลม", "ดับพัดลม", "พัดลม off", "fan off"]) or ((any(kw in txt_lower for kw in ["หยุด", "ดับ", "off"]) or bool(re.search(r'(?<!เ)ปิด', txt_lower))) and any(kw in txt_lower for kw in ["พัดลม", "fan"])):
                        cmd_payload = {"command": "fan_off", "target": "Node2", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": "🛑 [ระบบระบายอากาศ] ส่งคำสั่งปิดพัดลมระบายอากาศสำเร็จ"}]}
                        reply_line(reply_token, reply_payload)

                    elif "คัดแยกสินค้า" in user_text:
                        cmd_payload = {"command": "sort_item", "target": "Node3",
                                       "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": "📦 [ระบบคัดแยกสินค้า] ส่งคำสั่งคัดแยกขวดน้ำลงสถานีปลายทางที่ Node 3 สำเร็จ"}]}
                        reply_line(reply_token, reply_payload)

                    elif "เปิดกล้อง" in user_text:
                        cmd_payload = {"command": "enable", "target": "camera", "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": "📹 [ระบบกล้อง AI] ส่งคำสั่งเปิดระบบกล้อง AI ตรวจจับเรียบร้อยแล้ว"}]}
                        reply_line(reply_token, reply_payload)

                    elif "ปิดกล้อง" in user_text:
                        cmd_payload = {"command": "disable", "target": "camera",
                                       "time": datetime.now().strftime("%H:%M:%S")}
                        mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                        reply_payload = {"replyToken": reply_token,
                                         "messages": [{"type": "text", "text": "💤 [ระบบกล้อง AI] ส่งคำสั่งปิดพักระบบกล้อง AI เรียบร้อยแล้ว"}]}
                        reply_line(reply_token, reply_payload)

                    elif any(kw in txt_lower for kw in ["เรดาร์", "radar", "เซอร์โว", "servo"]):
                        angle_match = re.search(r'(-?\d+)', txt_lower)
                        is_sys_online = bool(latest_telemetry_data.get('sys_enabled', False) or latest_telemetry_data.get('sys_online', False))
                        if not is_sys_online:
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": f"⚠️ [แจ้งเตือน] ไม่สามารถขยับเซอร์โวได้: ระบบหลักอยู่ในสถานะ Standby (ปิดอยู่) กรุณากดเปิดระบบ (SYSTEM ON) ก่อน"}]}
                            reply_line(reply_token, reply_payload)
                        elif angle_match:
                            angle = int(angle_match.group(1))
                            angle = min(180, max(0, angle))
                            auto_subsystems["auto_radar_servo"] = False
                            publish_subsystems_state()
                            cmd_payload = {"command": "set_radar_angle", "target": "Node1", "angle": angle, "time": datetime.now().strftime("%H:%M:%S")}
                            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": f"📡 [ระบบเรดาร์ 180°] ส่งคำสั่งปรับมุมเซอร์โวไปที่ {angle}° สำเร็จ (MANUAL HOLD)"}]}
                            reply_line(reply_token, reply_payload)
                        elif any(kw in txt_lower for kw in ["หยุด", "stop", "off"]) or bool(re.search(r'(?<!เ)ปิด', txt_lower)):
                            auto_subsystems["auto_radar_servo"] = False
                            publish_subsystems_state()
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": "🛑 [ระบบเรดาร์ 180°] สั่งหยุดการกวาดมุมของเซอร์โวมอเตอร์ (MANUAL HOLD) สำเร็จ"}]}
                            reply_line(reply_token, reply_payload)
                        elif any(kw in txt_lower for kw in ["สแกน", "กวาด", "หมุน", "auto", "ออโต้", "เปิด"]):
                            auto_subsystems["auto_radar_servo"] = True
                            publish_subsystems_state()
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": "📡 [ระบบเรดาร์ 180°] เปิดระบบเรดาร์กวาดมุมอัตโนมัติ 0°-180° (Auto Sweep Scan) สำเร็จ"}]}
                            reply_line(reply_token, reply_payload)
                        else:
                            cmd_payload = {"command": "set_radar_angle", "target": "Node1", "angle": 90, "time": datetime.now().strftime("%H:%M:%S")}
                            mqtt_client.publish(SMP_BOT_COMMANDS_TOPIC, json.dumps(cmd_payload))
                            reply_payload = {"replyToken": reply_token,
                                             "messages": [{"type": "text", "text": "📡 [ระบบเรดาร์ 180°] ปรับมุมเซอร์โวไปที่ 90° (กึ่งกลาง) สำเร็จ (พิมพ์ระบุองศาได้ เช่น 'เซอร์โว 45' หรือ 'หมุนเซอร์โว 120')"}]}
                            reply_line(reply_token, reply_payload)

                    else:
                        try:
                            prompt_instruction = "คุณคือ AI ผู้ช่วยประจำคลังสินค้า MC COMPUTER Warehouse ตอบคำถามกระชับและเป็นมิตร"
                            response = ai_client.models.generate_content(
                                model='gemini-2.5-flash',
                                contents=user_text,
                                config={'system_instruction': prompt_instruction}
                            )
                            reply_text = response.text
                        except Exception as e:
                            reply_text = "ขออภัยครับ สมองกล AI ของบอทเกิดข้อผิดพลาดชั่วคราว"

                        reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": reply_text}]}
                        reply_line(reply_token, reply_payload)

            if event.get("type") == "message" and event["message"].get("type") == "image":
                message_id = event["message"]["id"]
                reply_token = event["replyToken"]
                try:
                    img_res = requests.get(f"https://api-data.line.me/v2/bot/message/{message_id}/content",
                                           headers={"Authorization": f"Bearer {LINE_ACCESS_TOKEN}"})
                    if img_res.status_code == 200:
                        pending_image_path = f"{output_dir}/pending_img_{user_id}.jpg"
                        with open(pending_image_path, 'wb') as f:
                            f.write(img_res.content)
                        reply_text = "📸 บันทึกรูปภาพเรียบร้อยครับท่านประธาน! พิมพ์คำถามหรือคำสั่งส่งเข้ามาเพื่อเปิดตา AI วิเคราะห์ภาพได้เลยครับ"
                    else:
                        reply_text = "⚠️ ไม่สามารถดึงรูปภาพจากสารบบของ LINE ได้"
                except Exception as e:
                    reply_text = "ขออภัยครับ ระบบรับภาพชั่วคราวเกิดขัดข้อง"

                reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": reply_text}]}
                reply_line(reply_token, reply_payload["messages"])

            elif event.get("type") == "message" and event.get("message", {}).get("type") in ["file", "sticker", "audio", "video"]:
                reply_token = event.get("replyToken")
                if reply_token:
                    reply_payload = {"replyToken": reply_token, "messages": [{"type": "text", "text": "🤖 [MC Warehouse Bot] ได้รับข้อมูลเรียบร้อยครับ ขณะนี้ระบบรองรับการสั่งการผ่านข้อความตัวอักษรและรูปภาพเท่านั้นครับ"}]}
                    reply_line(reply_token, reply_payload)
    except Exception as e:
        print(f"❌ [LINE CALLBACK UNHANDLED ERROR] {e}")
    return 'OK'


# ================= [ ส่วนควบคุมเปิดรันระบบทั้งหมดหลัก (Main Entry Block) ] =================
if __name__ == "__main__":
    # 1. ปลุกระบบเธรดเบื้องหลัง ส่งถ่ายข้อมูลสถานะเซนเซอร์ไปที่ Node-RED
    telemetry_thread = threading.Thread(target=publish_bot_telemetry, daemon=True)
    telemetry_thread.start()
    print("🚀 [THREAD START] ระบบจัดการแพลตฟอร์มพ่นค่า Node-RED ทำงานแล้ว")

    # 2. ปลุกระบบเธรดเบื้องหลัง ส่งค่ายอดขวดทางตรงพอร์ต USB (Serial) ไปบอร์ด Arduino Uno (Node 3)
    serial_transmitter_thread = threading.Thread(target=send_bottle_count_to_node3, daemon=True)
    serial_transmitter_thread.start()
    print("🚀 [THREAD START] ระบบเชื่อมโยง Hardware Serial คุมสายพานคลังสินค้าทำงานแล้ว")

    # 3. สตาร์ทมินิเซิร์ฟเวอร์ Flask รับ Callback จากเว็บฮุกไลน์บอท
    print("🌍 [SERVER START] เริ่มรันเซิร์ฟเวอร์บอทออนไลน์ที่พอร์ต 5000 สแตนด์บายพร้อมรับคำสั่ง...")
    app.run(host="0.0.0.0", port=5000, debug=False, use_reloader=False)
# 01 — Smart Warehouse System (SMP)

**Author:** Supaming Prombut (`670910628`) — Silpakorn University  
**Google Drive Media & Flowchart PDF:** [View in Google Drive Portfolio](https://drive.google.com/drive/folders/174BKtkVf_Ubdo43VF4w_Hqb6aRzn5h1B?usp=sharing)

![SMP Master Flowchart](./SMP_Master_Flowchart.png)

---

## 1. System Architecture (3-Node Distributed Edge + AI Vision + SCADA)

The **Smart Warehouse System (SMP)** integrates three coordinated microcontroller nodes, a Python/YOLOv8 vision & chatbot backend, a 7-tab Node-RED SCADA web console, and a LINE Official Account interface:

| Subsystem | Hardware / Stack | Primary Responsibilities |
|---|---|---|
| **Node 1 — The Boss & Security Gateway** | `ESP32-S3 N16R8`, `ST7789` 1.69" IPS TFT, `MFRC522` RFID, 4x4 Matrix Keypad, `SG90` + `HC-SR04` Radar, `MQ-2` Gas, IR Flame, Active Buzzer, RGB LED, 4 Industrial Pushbuttons | 5-level priority TFT State Machine (`EMERGENCY > STANDBY > INTRUDER_PIN > WELCOME > MENU 0–7`), 180° perimeter radar (`<12 cm` intruder lockout), hardware E-Stop & Flame/MQ-2 Factory Lockout, NVS Flash credential storage, `MQTT` & `UART (115200 baud)` bridge |
| **Node 2 — Environment & Power Control** | `ESP32`, `DHT11`, Soil Moisture, Rain Sensor, `LDR`, `PIR` Motion, 2-Ch Relay (Water Pump & Exhaust Fan), Green-Energy LED | Always-on environmental telemetry (`MQTT` every 3s), user-override priority, auto fan/pump control, 1-minute dark-motion Green Energy lighting, Night Intrusion Lock Mode |
| **Node 3 — On-Site Display & Conveyor** | `Arduino Uno R3`, `16x2 I2C LCD`, `TM1637` 4-Digit 7-Segment, `28BYJ-48` Stepper + `ULN2003`, `DS1302` RTC | **9-level LCD priority alert engine**, real-time bottle stock display on 7-segment, CW/CCW variable-RPM stepper conveyor via `UART (115200 baud)` (`STK:`, `MSG:`, `TIM:`, `ENV:`, `ALM:`, `ALR:`, `STP:`, `SPD:`, `LCK:`, `PRS:`, `EMG:`) |
| **AI Vision Core** (`SMP_AI/smpaicam.py`) | `Python`, `YOLOv8n` (`Ultralytics`), `OpenCV`, `MQTT`, MJPEG HTTP Server (`Port 5001`) | Real-time bottle counting & person intrusion detection (`>65%` conf), `160x120 RGB565` live snapshot push to Node 1 TFT via `SMP_tft_image`, Discord/ImgBB/LINE alerts |
| **Bot & API Gateway** (`SMP_AI/SMP_bot.py`) | `Python`, `Flask` (`Port 5000`), `Gemini 2.5 Flash`, `LINE Messaging API`, `MQTT`, `pyserial` | Thai/English natural-language & selective-auto parser, LINE Flex status card, REST APIs for Node-RED, alert cooldown anti-spam |
| **SCADA Dashboard** (`flows.json`) | `Node-RED` Dashboard 2.0 (`broker.hivemq.com`) | **7 SCADA Pages:** Overview & Interlocks, Environment & Telemetry, Security & Perimeter Radar, Logistics & Conveyor, Access Control & RFID, Thresholds & RGB Palette, AI Vision Live Surveillance |

---

## 2. Key Engineering Features

- **6 Selective Auto Subsystems:** Independently mute or enable `auto_fan_temp`, `auto_pump_soil`, `auto_radar_servo`, `auto_flame_sentinel`, `auto_mq_gas_sentinel`, and `auto_pir_lighting` from Node 1 TFT Mode 1, Node-RED SCADA, or LINE Bot natural Thai commands.
- **9-Level LCD Priority Engine (Node 3):** Guarantees critical hazards (`1. Fire`, `2. Gas`, `3. Manual E-Stop`, `4. Intruder`) always preempt environmental alerts (`5. Overheat`, `6. High RH`, `7. Soil/Rain`) and normal status (`8. Standby`, `9. Normal`).
- **180° Radar & Security Lockout:** `SG90` + `HC-SR04` sweeps `0°–180°` in `30°` steps; two consecutive hits `< 12 cm` freeze the radar, trigger the buzzer, alert Node 3 & LINE, and require `MFRC522` RFID tap or Master PIN on Keypad/Node-RED to unlock.
- **Flame / MQ-2 E-Stop Interlock:** Dual-sample noise filter + hardware Factory Lockout cuts all relays/motors immediately and enforces a 10-second sensor grace period after reset.
- **Hardware Protocols & Peripherals:** **`SPI`** (`ST7789` IPS TFT, `MFRC522` RFID), **`I2C`** (`16x2` LCD), **`UART (115200 baud)`** (inter-node bridge), **`PWM`** (`SG90` radar servo), **`ADC`** (`MQ-2` analog gas & `LDR`), **`GPIO`** (4x4 keypad, relays, E-Stop interlock, stepper driver), and **`MQTT`** (telemetry & remote SCADA).

---

## 3. Repository Structure

```text
01-smart-warehouse-smp/
├── .env.example                 # Placeholder environment variables (no real secrets)
├── flows.json                   # Sanitized 7-tab Node-RED SCADA flow (broker.hivemq.com)
├── SMP_Master_Flowchart.png     # Master system flowchart
├── hardware_photos/             # Physical 3-node wiring & prototype photos (4 JPGs)
├── SMPesp32/                    # Sanitized ESP32 (Node 2), ESP32-S3 (SMPesps3/), Arduino Uno (SMPUno/) firmware
├── SMP_AI/                      # Sanitized Python YOLOv8 vision (smpaicam.py) & Flask/LINE/Gemini gateway (SMP_bot.py)
└── wokwi_diagrams/              # Wokwi circuit schematics & custom chip definitions
```

---

## 4. Hardware Prototype Photos

| Node 1 — ESP32-S3, ST7789 TFT, RFID & MQ-2 | Node 2 — ESP32 Environment & Telemetry |
|---|---|
| ![Node 1](./hardware_photos/04_Node1_TFT_RFID_MQ2_Security_Setup.jpg) | ![Node 2](./hardware_photos/05_Node2_ESP32_LCD_Telemetry_Wiring.jpg) |

| Node 3 — Arduino Uno, Stepper & Display | Actuators — Relay, Fan, Pump & DHT11 |
|---|---|
| ![Node 3](./hardware_photos/06_Node3_Arduino_Uno_Stepper_Conveyor.jpg) | ![Actuators](./hardware_photos/07_Actuators_Relay_Fan_Pump_DHT11_Wiring.jpg) |

---

## 5. Setup Notes (Sanitized Public Repo)

1. Copy `.env.example` to `.env` (or `apisecret.env` inside `SMP_AI/`) and populate your LINE, Gemini, ImgBB, and Discord credentials.
2. Replace `"YOUR_WIFI_SSID"`, `"YOUR_WIFI_PASSWORD"`, `"YOUR_OTA_PASSWORD_HERE"`, `"YOUR_PASSCODE_HERE"`, and `"YOUR_RFID_UID_HERE"` in `SMPesp32/` firmware files before flashing.
3. Import `flows.json` into Node-RED (`@flowfuse/node-red-dashboard`) connected to `broker.hivemq.com:1883`.

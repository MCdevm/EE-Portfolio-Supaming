# Wokwi Circuit Diagrams for SMP (Smart Warehouse System)
**Student:** Supaming Prombut (670910628)  
**Subject:** Introduction to Microcontrollers and Internet of Things  
**Project:** Smart Warehouse System (SMP)  

---

## 1. Overview
This folder contains complete, production-ready Wokwi `diagram.json` schematics designed for visual simulation and high-resolution SVG export for an A3 presentation poster.

All pin assignments match the firmware code (`SMPesps3.ino`, `SMPesp32.ino`, `SMPUno.ino`) and `การต่อวงจร.txt` 100%.

## 2. File Directory
- **`node1_diagram.json`**: Node 1 (ESP32-S3 DevKitC-1 The Boss & Security Gateway)
  - Components: ESP32-S3 DevKitC-1, ST7789 TFT (ILI9341 compatible), RFID-RC522, Servo SG90, Ultrasonic HC-SR04, 4-Buttons, Keypad 4x4, Buzzer, Flame Sensor, MQ-2 Gas Sensor, RGB LED, Safety Voltage Dividers (Echo, MQ2, UART), Central Breadboard.
- **`node2_diagram.json`**: Node 2 (ESP32 Dev Module Environment AutoPilot)
  - Components: ESP32 Dev Module, DHT11/22, Soil Moisture, Rain Sensor, LDR Sensor, 2-Channel Relay Module (Water Pump & Fan), PIR Motion Sensor, Green Energy LED, Central Breadboard.
- **`node3_diagram.json`**: Node 3 (Arduino Uno R3 Drive & Display)
  - Components: Arduino Uno R3, Stepper Motor 28BYJ-48 + ULN2003, LCD 1602 I2C Display, TM1637 4-Digit 7-Segment, RTC DS1302, In-line Safety Resistor Network (RX series 1k, TX divider 1k/2k), Central Breadboard.
- **`combined_diagram.json`**: Complete Master Circuit on a Single Page
  - All 3 microcontrollers interconnected with central breadboards serving as the power distribution backbone, Common Ground highway, and cross-node hardware serial UART bridge.
- **`st7789.chip.json`**: Companion pin definition for ST7789 IPS display.
- **`ds1302.chip.json`**: Companion pin definition for RTC DS1302 module.
- **`flame-sensor.chip.json`**: Companion pin definition for HW-038 flame sensor.
- **`คู่มือการใช้งาน_Wokwi_SVG.md`**: Detailed Thai user guide for importing into Wokwi and exporting vector SVG graphics for A3 poster printing.

## 3. How to Use
1. Visit [Wokwi](https://wokwi.com).
2. Select your target microcontroller template.
3. Open the `diagram.json` tab in the Wokwi editor.
4. Replace the content with the desired JSON file from this folder.
5. Export the circuit diagram as SVG using browser DevTools or an SVG Export extension for ultra-sharp A3 printing.

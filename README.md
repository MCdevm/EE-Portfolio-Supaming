# Supaming Prombut — Electrical & Embedded Engineering Portfolio

**SUPAMING PROMBUT** (นาย ศุภมิ่ง พรหมบุตร)  
**Major:** B.Eng. in Electrical Communications Engineering (Year 3, Silpakorn University)  
**Academic Standing:** `GPAX 4.00 / 4.00` (Straight A's · 97 Credits across 5 consecutive semesters)  
**Availability (Internship + Co-op Track):** `19 Apr – 8 Oct 2027 (6 Months)`  
**Location:** Rayong / Nakhon Pathom, Thailand  
**Email:** `supaming.prombut@gmail.com`  
**Google Drive Portfolio (Reports, Certificates & Media):** [Open Google Drive Portfolio](https://drive.google.com/drive/folders/174BKtkVf_Ubdo43VF4w_Hqb6aRzn5h1B?usp=sharing)

---

## Visual Engineering Highlights

| 01 · Smart Warehouse System (3-Node MCU) | 02 · LM317T DC Supply (Home-Etched PCB) | 03 · 1D/2D Sampling & Aliasing (MATLAB) |
|---|---|---|
| [![Node 1 Hardware](./01-smart-warehouse-smp/hardware_photos/04_Node1_TFT_RFID_MQ2_Security_Setup.jpg)](./01-smart-warehouse-smp/) | [![Finished PCB Load Test](./02-adjustable-dc-rectifier-pcb/figures/06_finished_enclosure_load_test_16v.jpg)](./02-adjustable-dc-rectifier-pcb/) | [![1D DFT/FFT Spectrum](./03-matlab-sampling-aliasing/figures/03_1d_dft_fft_spectrum_4cases.png)](./03-matlab-sampling-aliasing/) |
| `ESP32-S3 / ESP32 / Uno · MQTT · YOLOv8 · Node-RED` | `OrCAD/PSpice · FeCl3 PCB · 1.27–17.3V DC Measured` | `MATLAB 2024a · CTFT/DTFT/DFT · 2D-DFT Aliasing` |

---

## Technical Stack

| Domain | Verified Tools & Technologies |
|---|---|
| **Programming & Firmware** | `C / C++` (Primary — Embedded AVR/ESP32), `Python` (Computer Vision, Flask, MQTT, Automation), `Flutter` |
| **Circuit & PCB Design** | `OrCAD Capture / PSpice`, `Proteus` (v7/8), `KiCad 10 (Basic)`, `AutoCAD` (2D Basic), Home PCB Etching & Soldering |
| **Signal, Control & Vision** | `MATLAB 2024a`, `YOLOv8` (Ultralytics), `OpenCV` |
| **Industrial IoT & Embedded** | `Arduino IDE`, `SPI`, `I2C`, `UART` (`115200 baud`), `PWM`, `ADC`, `GPIO`, `Node-RED` (7-Tab SCADA Dashboard), `MQTT` (`broker.hivemq.com`), `Make.com`, `LINE OA Messaging API` |
| **Networking & Lab Instruments** | `Cisco Packet Tracer` (Multi-VLAN, 802.1Q, OSPFv2, DHCP Relay, NAT/PAT), VNA (`S11`/`S21`, Return Loss, VSWR), Digital Multimeter, Oscilloscope |
| **Development IDEs & Tools** | `VS Code`, `PyCharm`, `Git / GitHub` |

---

## Featured Engineering Projects

| # | Project | Key Engineering Highlights | Folder |
|---|---|---|---|
| **01** | **Smart Warehouse System (SMP)** | 3-node distributed architecture (`ESP32-S3` / `ESP32` / `Arduino Uno R3`) over `MQTT` + `UART (115200 baud)`, 6 selective auto subsystems, 9-level LCD priority engine, 180° `SG90/HC-SR04` radar (`<12 cm`), Flame/`MQ-2` E-Stop interlock, `RFID RC522` + Keypad NVS auth, `YOLOv8` bottle counting & intrusion capture, 7-tab `Node-RED` SCADA & `LINE Bot` alerts | [`01-smart-warehouse-smp/`](./01-smart-warehouse-smp/) |
| **02** | **Adjustable DC Power Supply — Bridge Rectifier & LM317T (Home-Etched PCB)** | `220V AC -> 12V AC -> regulated 1.3V–17V DC` (`1.27V–17.3V` measured), **`220V/12V AC` step-down transformer (50 Hz, 2W EI-core)**, `1N4007` full-wave bridge, `680µF` capacitor filter, `LM317T` linear regulator; circuit calculations, `OrCAD Capture / PSpice` schematic & simulation, ferric-chloride home PCB etching/soldering & load-regulation bench testing (`2.0%` vs theoretical; 2-person team — EasyEDA PCB layout by teammate) | [`02-adjustable-dc-rectifier-pcb/`](./02-adjustable-dc-rectifier-pcb/) |
| **03** | **1D & 2D Signal Sampling and Aliasing Analysis** | `MATLAB 2024a`, Nyquist-Shannon sampling theorem across oversampling (`600 Hz`), near-Nyquist (`110 Hz`), critical zero-crossing (`100 Hz`), and undersampling (`75 Hz`) on a `50 Hz` sine wave; `1D CTFT / DTFT / DFT / FFT` + `2D-DFT` (`fft2`, `fftshift`, log scaling) spatial frequency & RGB/grayscale aliasing with reproducible `.m` scripts | [`03-matlab-sampling-aliasing/`](./03-matlab-sampling-aliasing/) |

---

## Upcoming Q1 2027 Engineering Projects (In Progress — Scheduled Feb–Mar 2027)

*Note: Listed transparently as planned/in-progress engineering work. Schematics, measurements, and repository folders will only be published after real hardware assembly and verification are completed.*

- **Enterprise Multi-VLAN Factory Network & PoE IP-CCTV Architecture** *(Target: Early Feb 2027)* — 4-VLAN segmentation (`Office / CCTV / OT / Mgmt`), `802.1Q / RSTP / LACP / OSPFv2 / Extended ACL`, PoE power budget (`802.3af/at`), and 30-day NVR storage calculation.
- **Industrial 24V RS-485 & Ethernet Telemetry Node (2-Layer PCB)** *(Target: Early Mar 2027)* — `24V→5V/3.3V` Buck/LDO with reverse-polarity/TVS/PTC protection, `MAX485` differential RS-485 (`120Ω` + fail-safe bias), `W5500` SPI Ethernet, JLCPCB fabrication, and `Rigol` oscilloscope ripple/differential verification.

---

## Selected Engineering Labs & Training

### Selected Engineering Labs (Silpakorn University)
- **RF & Antenna Labs:** Vector Network Analyzer (`VNA`) measurements for S-Parameters (`S11`, `S21`), Return Loss, `VSWR`, impedance matching, and antenna radiation pattern characterization.
- **Enterprise Networking Labs (`Cisco Packet Tracer`):** Multi-VLAN segmentation, IEEE `802.1Q` trunking, `OSPFv2` routing, `DHCP Relay`, `NAT/PAT`, and `TCP/IP` troubleshooting.

### Training & Certificates (Department of Electrical Engineering, Silpakorn University)
- `14 Mar 2026` — GNSS Positioning & Navigation (Batch 2, 7 hrs)
- `21–22 Feb 2026` — SPICE Circuit Simulation for Electrical & Electronic Design (Batch 8)
- `26 Jun 2025` — AI Workflow Automation with Make.com (Batch 4, 6 hrs)
- `19–20 Jun 2025` — YOLO Object Detection in Images (Batch 7, 12 hrs)
- `12–13 Jun 2025` — Python GUI Development with Tkinter (Batch 4, 12 hrs)
- `2–4 Jun 2025` — Android Mobile App Development with Flutter (Batch 13, 18 hrs)
- `14 Jul 2024` — The Star English Experience Camp (EP.1)

*Full certificates & PDF reports are available in the [Google Drive Portfolio](https://drive.google.com/drive/folders/174BKtkVf_Ubdo43VF4w_Hqb6aRzn5h1B?usp=sharing).*

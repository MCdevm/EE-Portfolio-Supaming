# 02 — Adjustable DC Power Supply (Bridge Rectifier & LM317T Home-Etched PCB)

**Author:** Supaming Prombut (`670910628`) & Supattra Phimthongngam (`670910411`)  
**Course:** Analog and Digital Electronic Circuits (`631260-165`), Silpakorn University  
**Full 76-Page Engineering Report (PDF):** [View in Google Drive Portfolio](https://drive.google.com/drive/folders/174BKtkVf_Ubdo43VF4w_Hqb6aRzn5h1B?usp=sharing)

---

## Overview & Key Specifications

Collaboratively engineered (2-person team) an adjustable linear DC power supply converting `220V AC` mains into a regulated **`1.3V–17V DC`** (`1.27V–17.3V` measured) bench output (`220V AC -> 12V AC -> regulated 1.3V–17V DC`):

- **Input Stage:** **`220V/12V AC` step-down transformer (`50 Hz`, `2W` EI-core; `14.1 Vrms` no-load -> `19.94 Vpk`)** via `2-pin Terminal Block`.
- **Rectification & Filtering:** `1N4007` full-wave diode bridge rectifier (`18.18 Vdc` measured rectified peak) + **`680µF`** bulk electrolytic filter capacitor + `0.1µF` / `10µF` decoupling capacitors.
- **Voltage Regulation & Protection:** **`LM317T`** adjustable 3-terminal positive regulator mounted on an aluminum heatsink, `1N4148` protection diode, `5kΩ` potentiometer for continuous output adjustment, red LED power indicator, and integrated digital voltmeter module.
- **CAD & Fabrication:** Circuit calculations, schematic capture & simulation in **`OrCAD Capture / PSpice`**, single-sided PCB layout in `EasyEDA` (by teammate), toner transfer + manual touch-up, ferric-chloride (`FeCl3` 1:2) home PCB etching, acetone cleaning, drilling, and through-hole hand soldering.

---

## Schematic, Simulation, PCB Layout & Bench Verification

### 1. OrCAD Capture / PSpice Schematic & Simulation

![OrCAD Capture / PSpice Schematic](./figures/01_orcad_pspice_schematic.png)

| Multi-Voltage Regulated Output Sweep (`3.8V–14V`) | Stage-by-Stage Transient & Ripple Waveforms |
|---|---|
| ![PSpice Multi-Voltage Sweep](./figures/02_pspice_multi_voltage_output.png) | ![PSpice Stage Waveforms](./figures/03_pspice_stage_waveforms.png) |

### 2. Single-Sided PCB Layout & Home-Etched Hardware Fabrication

| EasyEDA Single-Sided Layout (by Teammate) | Etched Copper Side & VC830L Multimeter Check (`1.23 V` Ref) |
|---|---|
| ![EasyEDA PCB Layout](./figures/04_easyeda_pcb_layout.png) | ![Home-Etched PCB Multimeter Test](./figures/05_home_etched_pcb_multimeter_test.jpg) |

| Completed PCB Bench Check (`10.0 V` Setpoint) | Final Acrylic Enclosure & Load Test (`16.0 V` LED Load) |
| :---: | :---: |
| <img src="./figures/07_finished_pcb_10v_bench_check.jpg" width="400" alt="Finished PCB 10V Bench Check" /> | <img src="./figures/06_finished_enclosure_load_test_16v.jpg" width="400" alt="Finished Enclosure Load Test 16V" /> |

---

## Team Contribution Split (2-Person Team)

- **Supaming Prombut (`670910628`):** Circuit calculations (`1N4007` full-wave bridge rectifier, `680µF` capacitor filter, `LM317T` output & divider sizing), schematic capture and simulation in **`OrCAD Capture / PSpice`**, hardware assembly, ferric-chloride home PCB etching and through-hole soldering, and bench verification under resistive & DC motor loads with a digital multimeter.
- **Supattra Phimthongngam (`670910411`):** Single-sided PCB layout in **`EasyEDA`** and collaborative hardware fabrication support.

## Linear Regulator / Load-Regulation Bench Testing & Multimeter Verification

| Test / Parameter | Theoretical / Target | Measured Value | Error / Observation |
|---|---|---|---|
| **Output Voltage Range** | `1.25V – ~17V DC` | `1.27V – 17.3V DC` | Full adjustable span verified |
| **Setpoint Accuracy (`10.0V` Target)** | `10.00 V` (`Vref = 1.25V`, `R1 = 240Ω`, `RP = 1680Ω`) | `9.80 V` (`Vref = 1.23V`, `R1 = 230Ω`, `RP = 1600Ω`) | **`2.0%`** deviation due to component tolerance |
| **LED Load Test (`2.42V – 16.0V`)** | `10.0 V` | `9.97 V` at `7.1 mA` | Stable load regulation |
| **DC Motor Load (Micro 130)** | `1–3 V` (`0.35–0.4 A` rated) | Starts at `~2.0 V` (`3.9 mA` initial); under higher motor draw, linear stage voltage sagged as expected | Observed current-limiting & thermal drop behavior |

/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 2 (Environment & Power Control)
 * บอร์ด: ESP32 (Standard)
 * ส่วนที่ 4: ลอจิกการทำงานของระบบอัตโนมัติ (Auto Pilot Control Engine) ควบคุมพัดลม ปั๊มน้ำ และเซอร์โวแผงบังฝน
 */

// ================= [ ฟังก์ชันหลักสำหรับคำนวณและประมวลผลระบบอัตโนมัติ ] =================
void process_warehouse_automation_logic() {
  // กฎความปลอดภัยหลัก: ระบบอัตโนมัติจะทำงานเฉพาะตอนเปิดโหมดออโต้, เปิดระบบบอร์ด และไม่มีภัยพิบัติเท่านั้น[cite: 4, 6]
  if (!auto_mode || !system_enabled || fire_emergency) {
    return;
  }

  unsigned long now = millis(); //[cite: 6]

  // ---------------- [ 1. ลอจิกควบคุมพัดลมระบายอากาศอัตโนมัติ ] ----------------
  // พัดลมระบายอากาศเปิด-ปิดเองอัตโนมัติตามค่าอุณหภูมิจากเซนเซอร์ DHT11 (หากไม่มีการสั่งแมนนวลค้างไว้)
  if (!fan_manual_override) {
    if (auto_fan_temp && current_temp > threshold_temp_fan_on) {
      digitalWrite(FAN_RELAY_PIN, LOW);  // สั่งเปิดพัดลมระบายอากาศ (โมดูลรีเลย์ทำงานแบบ Active LOW)
    } else {
      // หากอุณหภูมิลดลงมาต่ำกว่าเกณฑ์ปกติ หรือปิดโหมดออโต้พัดลม ให้ปิดพัดลมระบายอากาศทันทีเพื่อประหยัดพลังงาน
      digitalWrite(FAN_RELAY_PIN, HIGH); // สั่งปิดพัดลมระบายอากาศ
    }
  }

  // ---------------- [ 2. ลอจิกควบคุมปั๊มน้ำและแผงบังฝนอัตโนมัติ ] ----------------
  if (soil_rain_sensors_enabled && auto_pump_soil && !pump_manual_override) {
    
    // ตรวจสอบค่าเซนเซอร์น้ำฝน (Analog ยิ่งฝนตกหนัก ค่ายิ่งวิ่งเข้าใกล้ 0)
    if (current_rain_raw < threshold_rain_heavy) {
      // 🌧️ สถานะฝนตกหนัก: ตัดการทำงานปั๊มน้ำรดดิน
      if (pump_is_running) {
        digitalWrite(PUMP_RELAY_PIN, HIGH); // สั่งปิดมินิปั๊มน้ำทันทีเพื่อป้องกันน้ำท่วมขัง
        pump_is_running = false;
      }
    } 
    else {
      // ☀️ สถานะปกติไม่มีฝน: ทำการประมวลผลระบบปกติ

      // ลอจิกการเปิด-ปิดปั๊มน้ำรดน้ำอัตโนมัติตามค่าความชื้นดินแบบมีระบบ Safe Guard ป้องกันมอเตอร์ไหม้
      if (!pump_is_running) {
        // เงื่อนไข: ดินแห้งวิกฤตเกินเกณฑ์ และต้องพ้นช่วงเวลา Cooldown พักรอบมอเตอร์ปั๊มน้ำแล้วเท่านั้น
        if (current_soil_raw > threshold_soil_pump_on && (now - last_soil_pump_cooldown_time > PUMP_COOLDOWN_LIMIT)) {
          digitalWrite(PUMP_RELAY_PIN, LOW); // สั่งเปิดมินิปั๊มน้ำทำงานรดน้ำทันที
          pump_is_running = true;
          last_pump_check_time = now; // ปักหมุดเวลาระบบเริ่มจ่ายน้ำ
          logToBot("[AUTO] Warehouse soil is dry! Starting automatic watering pump.");
        }
      } 
      else {
        // เงื่อนไขขณะปั๊มทำงาน: ตรวจสอบว่าเปิดจ่ายน้ำทำงานรันครบเวลาขั้นต่ำที่กำหนดแล้วหรือยัง
        if (now - last_pump_check_time > PUMP_RUNNING_INTERVAL) {
          // ทำการปิดปั๊มน้ำทันทีเมื่อครบ 30 วินาที เพื่อพักรอบและปล่อยให้น้ำซึมลงดิน
          digitalWrite(PUMP_RELAY_PIN, HIGH); // สั่งปิดมินิปั๊มน้ำ
          pump_is_running = false;
          last_soil_pump_cooldown_time = now; // ปักหมุดเวลาเริ่มนับถอยหลังช่วงพักมอเตอร์ 10 วินาที
          logToBot("[AUTO] Pump run limit (30s) reached. Stopping to let water soak in.");
        }
      }
    }
  } else if (!auto_pump_soil && pump_is_running && !pump_manual_override) {
    // หากปิดระบบออโต้ปั๊มน้ำขณะกำลังรันอยู่ ให้สั่งตัดปั๊มน้ำทันทีเพื่อความปลอดภัย
    digitalWrite(PUMP_RELAY_PIN, HIGH);
    pump_is_running = false;
  }
}

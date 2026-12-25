/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 2 (Environment & Power Control)
 * บอร์ด: ESP32 (Standard)
 * ส่วนที่ 5: ระบบประหยัดพลังงานไฟแสงสว่าง 1 นาที และลอจิกอินเตอร์ล็อกดักจับสิ่งเคลื่อนไหวช่วงเวลากลางคืน (Lock Warehouse Mode)
 */

void process_night_security_interlock() {
  static unsigned long last_night_alert_publish_time = 0;
  static bool pir_timer_active = false;

  // LDR Analog: มืด > threshold_ldr_dark (2500), สว่าง <= threshold_ldr_dark (2500)
  bool is_dark = (current_light_raw > threshold_ldr_dark);

  if (!system_enabled || fire_emergency) {
    if (pir_timer_active && digitalRead(LED_PIN) == HIGH) {
      digitalWrite(LED_PIN, LOW);
    }
    pir_timer_active = false;
    return;
  }

  // หากผู้ใช้สั่งแมนนวลเปิดไฟ LED หรือเพิ่งกดปิดไฟ LED ด้วยมือภายใน 5 วินาที ไม่ให้ระบบอัตโนมัติมาสั่งทับทันที
  if (led_manual_override || (millis() < manual_led_off_cooldown_until)) {
    return;
  }

  unsigned long now = millis();

  // ---------------- [ 1. ลอจิกระบบไฟแสงสว่างประหยัดพลังงาน 1 นาที (Green Energy) ] ----------------
  if (!warehouse_locked) {
    // ทำงานเฉพาะเมื่ออยู่ในโหมด Auto และเปิด auto_pir_lighting เท่านั้น (โหมด Manual จะไม่เปิด/ปิดไฟเองตามแสง)
    if (!auto_mode || !auto_pir_lighting) {
      if (pir_timer_active && digitalRead(LED_PIN) == HIGH) {
        digitalWrite(LED_PIN, LOW);
        pir_timer_active = false;
        last_mqtt_publish_time = 0;
      }
      return;
    }

    if (is_dark) {
      // 1.1 เงื่อนไขเปิดไฟ: ต้องมืด (is_dark) และ มีคนเดินผ่าน PIR (current_pir_status == HIGH) พร้อมกันเท่านั้น!
      // (เอามือปิดเซนเซอร์แสงอย่างเดียวจะไม่ติด ต้องมีคนเคลื่อนไหวพร้อมกัน)
      if (current_pir_status == HIGH) {
        last_motion_detected_time = now;
        pir_timer_active = true;
        if (digitalRead(LED_PIN) == LOW) {
          digitalWrite(LED_PIN, HIGH);
          last_mqtt_publish_time = 0;
          logToBot("💡 [GREEN ENERGY] ตรวจพบการเคลื่อนไหวในที่มืด: เปิดไฟ LED และเริ่มนับเวลา 1 นาที");
        }
      }
      // 1.2 ขณะที่ไฟติดด้วยตัวจับเวลา: หากไม่มีการเคลื่อนไหวครบ 1 นาที (60000 ms) ให้ดับไฟอัตโนมัติ
      else if (pir_timer_active && (now - last_motion_detected_time >= PIR_TIMEOUT_LIMIT)) {
        if (digitalRead(LED_PIN) == HIGH) {
          digitalWrite(LED_PIN, LOW);
          last_mqtt_publish_time = 0;
          logToBot("💡 [GREEN ENERGY] ไม่มีการเคลื่อนไหวครบ 1 นาที: ดับไฟ LED ประหยัดพลังงาน");
        }
        pir_timer_active = false;
      }
    } else {
      // 1.3 เมื่อห้องสว่าง (!is_dark): สั่งปิดไฟทันที
      if (pir_timer_active || digitalRead(LED_PIN) == HIGH) {
        if (digitalRead(LED_PIN) == HIGH) {
          digitalWrite(LED_PIN, LOW);
          last_mqtt_publish_time = 0;
          logToBot("☀️ [GREEN ENERGY] สภาพแสงสว่างเพียงพอ: ดับไฟ LED ประหยัดพลังงาน");
        }
        pir_timer_active = false;
      }
    }
  }
  // ---------------- [ 2. ลอจิกโหมดล็อกคลังสินค้า (Night Intrusion Security Mode) ] ----------------
  else {
    pir_timer_active = false;
    bool intruder_motion = (current_pir_status == HIGH);

    extern unsigned long intrusion_led_hold_until;
    if (intruder_motion) {
      last_motion_detected_time = now;
      intrusion_led_hold_until = now + 45000; // ล็อกเปิดไฟส่องสว่างค้างไว้ 45 วินาที
      
      // สั่งเปิดไฟ LED ส่องสว่างทันทีเพื่อให้เห็นผู้บุกรุก
      if (digitalRead(LED_PIN) == LOW) {
        digitalWrite(LED_PIN, HIGH);
        last_mqtt_publish_time = 0;
      }

      // ยิงแจ้งเตือนทุกๆ 5 วินาที
      if (last_night_alert_publish_time == 0 || (now - last_night_alert_publish_time >= 5000)) {
        last_night_alert_publish_time = now;
        
        // สั่ง Alarm ไปยัง Node 1 ให้เข้าสู่ Intruder Lockout เต็มรูปแบบ
        client.publish("SMP_bot_commands", "{\"command\":\"alarm_on\",\"target\":\"Node1\",\"reason\":\"pir_intruder\"}");

        // ส่งข้อความแจ้งเตือนขึ้นจอ LCD ของ Node 3 ทันที
        client.publish("SMP_bot_commands", "{\"command\":\"set_msg\",\"value\":\"INTRUDER ALERT\",\"target\":\"Node3\"}");

        logToBot("🚨 [ระบบความปลอดภัย] PIR ตรวจพบการเคลื่อนไหวผิดปกติในคลังสินค้าขณะล็อกพื้นที่!");
      }
    } else {
      // หากยังอยู่ในระยะ 45 วินาทีหลังตรวจพบผู้บุกรุก ให้เปิดไฟ LED ค้างไว้ต่อเนื่อง
      if (now < intrusion_led_hold_until) {
        if (digitalRead(LED_PIN) == LOW) {
          digitalWrite(LED_PIN, HIGH);
        }
      } else {
        // เมื่อพ้นระยะ 45 วินาทีและไม่มีการเคลื่อนไหวแล้ว จึงดับไฟ LED
        if (digitalRead(LED_PIN) == HIGH) {
          digitalWrite(LED_PIN, LOW);
          last_mqtt_publish_time = 0;
          logToBot("🛡️ [ระบบความปลอดภัย] พื้นที่คลังสินค้าปลอดภัย ปราศจากความเคลื่อนไหว");
        }
      }
    }
  }
}

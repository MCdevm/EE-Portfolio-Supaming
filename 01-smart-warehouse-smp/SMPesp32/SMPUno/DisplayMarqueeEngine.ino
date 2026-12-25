/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 3 (Display & On-site Actuator)
 * บอร์ด: Arduino Uno R3
 * แท็บที่ 3: ฟังก์ชัน Setup, Loop หลัก และระบบขับเคลื่อนอักษรวิ่งร่วมกับมอเตอร์ (Non-blocking Display Engine)
 */

// ประกาศเรียกใช้ฟังก์ชันข้ามแท็บ (Forward Declarations จาก Tab 2)
void checkSerialData();
void parseIncomingCommand();
void stop_stepper();

// ================= [ ฟังก์ชันสำหรับสร้างตัวอักษรวิ่งขยับทีละสเต็ปบน LCD แถวที่ 2 ] =================
void updateLCDMarquee() {
  unsigned long current_time = millis();
  
  if (current_time - last_marquee_update_time >= MARQUEE_SPEED_INTERVAL) {
    last_marquee_update_time = current_time;
    
    lcd.setCursor(0, 1); 
    
    if (marquee_start_pos >= marquee_msg.length()) {
      marquee_start_pos = 0;
    }
    
    String display_substring = marquee_msg.substring(marquee_start_pos);
    if (display_substring.length() < 16) {
      display_substring += marquee_msg.substring(0, 16 - display_substring.length());
    }
    display_substring = display_substring.substring(0, 16);
    
    lcd.print(display_substring); 
    marquee_start_pos++; 
  }
}

// ================= [ ฟังก์ชันอ่านเวลาสดจากชิป RTC DS1302 ทุกๆ 1 วินาที (Always-Ticking) ] =================
void update_rtc_time() {
  static unsigned long last_rtc_read = 0;
  if (millis() - last_rtc_read >= 1000) {
    last_rtc_read = millis();
    if (Rtc.IsDateTimeValid()) {
      RtcDateTime dt = Rtc.GetDateTime();
      char buf[6];
      snprintf(buf, sizeof(buf), "%02d:%02d", dt.Hour(), dt.Minute());
      m3_time_str = String(buf);
    }
  }
}

// ================= [ ส่วนการตั้งค่าบอร์ดและอินิทฮาร์ดแวร์แรกเริ่ม ] =================
void setup() {
  Serial.begin(115200); 
  
  Wire.begin();
  Wire.setWireTimeout(3000, true); // ป้องกันบัส I2C แฮงก์ (Timeout 3ms พร้อม Auto Reset)
  delay(100);

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("SMP System Boot ");
  lcd.setCursor(0, 1);
  lcd.print("SYSTEM OFFLINE  ");
  
  display.setBrightness(7); 
  display.showNumberDec(0);  
  
  // เปิดระบบโมดูลเวลาจริง DS1302 ตามโครงสร้างไวยากรณ์ของคอร์ Makuna
  Rtc.Begin();
  Rtc.SetIsWriteProtected(false); // ปลดล็อกสิทธิ์การบันทึกข้อมูลเวลา
  Rtc.SetIsRunning(true);         // สั่งให้ออสซิลเลเตอร์คริสตัลภายในสตาร์ททำงานทันที
  
  if (!Rtc.IsDateTimeValid()) {
    RtcDateTime compiled = RtcDateTime(__DATE__, __TIME__);
    Rtc.SetDateTime(compiled);
  }

  // ดึงเวลาเริ่มต้นจากชิป DS1302 ทันที
  if (Rtc.IsDateTimeValid()) {
    RtcDateTime dt = Rtc.GetDateTime();
    char buf[6];
    snprintf(buf, sizeof(buf), "%02d:%02d", dt.Hour(), dt.Minute());
    m3_time_str = String(buf);
  }
  
  myStepper.setSpeed(stepper_speed_rpm);
  stop_stepper(); // ตัดไฟขดลวดสเต็ปเปอร์มอเตอร์ตอนบูตระบบ
  
  delay(1500); // หน่วงเวลาให้เห็นข้อความบูต และให้ LCD เริ่มต้นเสร็จสมบูรณ์ป้องกันแถบดำ
  last_serial_watchdog_time = millis(); 

  marquee_msg = "SMP System Offline - Standby...     ";
  marquee_start_pos = 0;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("[SYSTEM STANDBY]");
  lcd.setCursor(0, 1);
  char init_time_buf[17];
  snprintf(init_time_buf, sizeof(init_time_buf), "  TIME: %-5s   ", m3_time_str.c_str());
  lcd.print(init_time_buf);
}

// ================= [ ส่วนวงลูปประมวลผลระบบแบบเรียลไทม์ (Main Void Loop) ] =================
void loop() {
  update_rtc_time(); // อ่านและอัปเดตเวลานาฬิกา RTC สดตลอดเวลา 100%
  checkSerialData();
  parseIncomingCommand();

  // ขับเคลื่อนมอเตอร์ในลูปหลักเพื่อความสมูท
  if (!is_emergency_active && is_system_online) {
    if (stepper_continuous) {
      myStepper.step(stepper_direction_cw ? 1 : -1);
    } else if (stepper_target_steps != 0) {
      if (stepper_target_steps > 0) {
        myStepper.step(1); 
        stepper_target_steps--;
      } else {
        myStepper.step(-1); 
        stepper_target_steps++;
      }
      if (stepper_target_steps == 0) {
        stop_stepper(); // ดับขดลวดทันทีเมื่อหมุนครบสเต็ปที่สั่ง
      }
    } else {
      // ตัดไฟขดลวดเมื่อหยุดอยู่นิ่ง ป้องกันมอเตอร์และ ULN2003 ร้อน
      digitalWrite(STEP_IN1, LOW);
      digitalWrite(STEP_IN2, LOW);
      digitalWrite(STEP_IN3, LOW);
      digitalWrite(STEP_IN4, LOW);
    }
  } else {
    // ตัดไฟขดลวดมอเตอร์เมื่อหยุดหรือระบบออฟไลน์เพื่อไม่ให้มอเตอร์ร้อน
    stop_stepper();
  }

  // ================= [ ระบบบริหารจัดการแสดงผลตามลำดับความสำคัญ (Priority Alert Engine) ] =================
  int current_alert_priority = 9; // ค่าเริ่มต้นคือ 9: ทำงานปกติ (Normal Operation)

  if (m3_flame_alert) {
    current_alert_priority = 1; // 1. เปลวไฟฉุกเฉิน (Flame)
  } else if (m3_gas_alert) {
    current_alert_priority = 2; // 2. แก๊สรั่ว (Gas Alert MQ-2)
  } else if (m3_manual_estop || is_emergency_active) {
    current_alert_priority = 3; // 3. กดปุ่มหยุดฉุกเฉิน (Manual E-Stop / Factory Lockout)
  } else if (m3_pir_intruder) {
    current_alert_priority = 4; // 4. ผู้บุกรุกจากเรดาร์ HC-SR04 หรือ PIR ช่วงล็อกคลัง (Intruder Alert)
  } else if (is_system_online && (m3_env_alert == 1 || m3_temp > 40.0)) {
    current_alert_priority = 5; // 5. อุณหภูมิวิกฤต (Overheat Alert)
  } else if (is_system_online && (m3_env_alert == 2 || m3_humidity > 75.0)) {
    current_alert_priority = 6; // 6. ความชื้นสูงเกินเกณฑ์ (High Humidity > 75.0 %)
  } else if (is_system_online && (m3_env_alert == 3 || m3_env_alert == 4)) {
    current_alert_priority = 7; // 7. ดินแห้ง หรือ ฝนตกหนัก (Soil Dry / Heavy Rain)
  } else if (!is_system_online) {
    current_alert_priority = 8; // 8. สแตนด์บายปิดระบบ (System Standby)
  } else {
    current_alert_priority = 9; // 9. ทำงานปกติ (Normal Operation)
  }

  static int last_rendered_priority = -1;
  static bool force_alert_render = false;
  static unsigned long last_standby_update = 0;
  static unsigned long last_normal_r0_update = 0;
  static unsigned long last_climate_render = 0;

  if (current_alert_priority != last_rendered_priority) {
    lcd.clear();
    last_rendered_priority = current_alert_priority;
    marquee_start_pos = 0;
    force_alert_render = true;
    last_standby_update = 0;
    last_normal_r0_update = 0;
    last_climate_render = 0;
  }

  static unsigned long last_alert_beep_time = 0;
  static unsigned long last_r1_toggle_time  = 0;
  static bool show_climate_r1               = true;

  switch (current_alert_priority) {
    case 1: { // 1. Flame Alert
      stop_stepper();
      if (force_alert_render) {
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        lcd.print("!FIRE DETECTED! ");
        lcd.setCursor(0, 1);
        lcd.print("FLAME EVACUATE! ");
        force_alert_render = false;
      }
      break;
    }
    case 2: { // 2. Gas Alert
      stop_stepper();
      if (force_alert_render) {
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        lcd.print("!GAS ALERT! MQ2 ");
        lcd.setCursor(0, 1);
        lcd.print("HAZARD DETECTED ");
        force_alert_render = false;
      }
      break;
    }
    case 3: { // 3. Manual E-Stop / Factory Lockout
      stop_stepper();
      if (force_alert_render) {
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        lcd.print("!EMERGENCY STOP!");
        lcd.setCursor(0, 1);
        lcd.print("FACTORY LOCKOUT ");
        force_alert_render = false;
      }
      break;
    }
    case 4: { // 4. Intruder Alert (HC-SR04 Radar / PIR Motion)
      if (force_alert_render) {
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        lcd.print("!INTRUDER ALERT!");
        lcd.setCursor(0, 1);
        lcd.print("SECURITY BREACH!");
        force_alert_render = false;
      }
      break;
    }
    case 5: { // 5. Overheat Alert
      if (force_alert_render || millis() - last_climate_render >= 1000) {
        last_climate_render = millis();
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        lcd.print("!OVERHEAT ALERT!");
        lcd.setCursor(0, 1);
        char t_buf[17];
        snprintf(t_buf, sizeof(t_buf), "T: %2dC (HIGH)   ", (int)m3_temp);
        lcd.print(t_buf);
        force_alert_render = false;
      }
      if (millis() - last_alert_beep_time >= 5000) {
        last_alert_beep_time = millis();
        Serial.println("BEEP:300");
      }
      break;
    }
    case 6: { // 6. High Humidity Alert
      if (force_alert_render || millis() - last_climate_render >= 1000) {
        last_climate_render = millis();
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        lcd.print("!HUMIDITY ALERT!");
        lcd.setCursor(0, 1);
        char h_buf[17];
        snprintf(h_buf, sizeof(h_buf), "RH: %2d%% (HIGH)  ", (int)m3_humidity);
        lcd.print(h_buf);
        force_alert_render = false;
      }
      if (millis() - last_alert_beep_time >= 5000) {
        last_alert_beep_time = millis();
        Serial.println("BEEP:300");
      }
      break;
    }
    case 7: { // 7. Soil Dry / Heavy Rain Alert
      if (force_alert_render || millis() - last_climate_render >= 1000) {
        last_climate_render = millis();
        display.showNumberDec(totalBottleCount);
        lcd.setCursor(0, 0);
        if (m3_env_alert == 3) {
          lcd.print("!SOIL DRY ALERT!");
          lcd.setCursor(0, 1);
          lcd.print("NEED WATER PUMP ");
        } else {
          lcd.print("!RAIN DETECTED! ");
          lcd.setCursor(0, 1);
          lcd.print("HEAVY RAIN ALERT");
        }
        force_alert_render = false;
      }
      break;
    }
    case 8: { // 8. System Standby
      stop_stepper();
      if (force_alert_render || millis() - last_standby_update >= 1000) {
        last_standby_update = millis();
        if (force_alert_render) {
          display.clear();
        }
        lcd.setCursor(0, 0);
        lcd.print("[SYSTEM STANDBY]");
        lcd.setCursor(0, 1);
        char sb_time_buf[17];
        snprintf(sb_time_buf, sizeof(sb_time_buf), "  TIME: %-5s   ", m3_time_str.c_str());
        lcd.print(sb_time_buf);
        force_alert_render = false;
      }
      break;
    }
    case 9: { // 9. Normal Operation
      static int last_shown_bottle = -1;
      bool bottle_changed = (totalBottleCount != last_shown_bottle);
      bool timer_1s = (millis() - last_normal_r0_update >= 1000);

      // อัปเดต 7-Segment และ LCD แถว 0 เมื่อยอดขวดเปลี่ยน หรือครบรอบ 1 วินาที หรือเปลี่ยนสเตตัส
      if (force_alert_render || bottle_changed || timer_1s) {
        last_shown_bottle = totalBottleCount;
        display.showNumberDec(totalBottleCount);

        last_normal_r0_update = millis();
        char r0_buf[17];
        snprintf(r0_buf, sizeof(r0_buf), "BTL: %-5d %5s", totalBottleCount, m3_time_str.c_str());
        lcd.setCursor(0, 0);
        lcd.print(r0_buf);
        force_alert_render = false;
      }

      // แถวที่ 1: สลับทุก 3 วินาที ระหว่างค่าสภาพแวดล้อม กับ ป้ายไฟวิ่ง Marquee
      if (millis() - last_r1_toggle_time >= 3000) {
        last_r1_toggle_time = millis();
        show_climate_r1 = !show_climate_r1;
        if (!show_climate_r1) {
          marquee_msg = "Stock: " + String(totalBottleCount) + " Water Bottles | System Ready...    ";
          marquee_start_pos = 0;
        } else {
          last_climate_render = 0; // บังคับวาด T/RH ทันทีเมื่อสลับกลับมา
        }
      }

      if (show_climate_r1) {
        if (millis() - last_climate_render >= 500) {
          last_climate_render = millis();
          char env_buf[17];
          snprintf(env_buf, sizeof(env_buf), "T:%2dC  RH:%2d%%", (int)m3_temp, (int)m3_humidity);
          lcd.setCursor(0, 1);
          lcd.print(env_buf);
        }
      } else {
        updateLCDMarquee();
      }
      break;
    }
  }
}

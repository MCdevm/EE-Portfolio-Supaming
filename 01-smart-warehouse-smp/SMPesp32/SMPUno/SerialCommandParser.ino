/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 3 (Display & On-site Actuator)
 * บอร์ด: Arduino Uno R3
 * แท็บที่ 2: ระบบรับข้อมูลและแกะรหัสคำสั่งซีเรียลลิงก์ (Serial Bridge Command Parser Engine)
 */

// ================= [ ฟังก์ชันดักรับข้อมูลจากขาพอร์ต RX แบบทีละตัวอักษร ] =================
void checkSerialData() {
  while (Serial.available() > 0) {
    char inChar = (char)Serial.read();
    
    // รีเซ็ตเวลาระบบเฝ้าระวัง Watchdog ทุกครั้งที่มีสัญญาณข้อมูลจริงวิ่งผ่านมาทางสายสัญญาณ
    last_serial_watchdog_time = millis(); 
    
    // หากเจอเครื่องหมายขึ้นบรรทัดใหม่ (\n) หมายความว่าชุดคำสั่งส่งมาครบถ้วนแล้ว
    if (inChar == '\n') {
      command_received = true;
      break;
    } 
    else {
      // จำกัดขนาดความยาวข้อความไม่เกิน 64 ตัวอักษร เพื่อเซฟหน่วยความจำ SRAM ขนาด 2KB ของ Uno ไม่ให้เอ๋อหรือเต็ม
      if (input_buffer.length() < 64) { 
        input_buffer += inChar;
      }
    }
  }
}

// ================= [ ฟังก์ชันคัดแยกและแปลความหมายคำสั่งจาก LINE / Node-RED / Keypad ] =================
void parseIncomingCommand() {
  // หากยังรับข้อความมาไม่สมบูรณ์ (ยังไม่เจอ \n) ให้ข้ามฟังก์ชันนี้ไปก่อนเพื่อไม่ให้ลูปสะดุด
  if (!command_received) return;
  
  input_buffer.trim(); // ตัดเศษช่องว่าง (Space) หัวท้ายข้อความทิ้ง
  
  // ---------------- [ 0. คำสั่งเปิด-ปิดระบบภาพรวม (System Online/Offline) ] ----------------
  if (input_buffer.startsWith("SYS:")) {
    int sys_val = input_buffer.substring(4).toInt();
    is_system_online = (sys_val == 1);
    if (!is_system_online) {
      stop_stepper();
      // ไม่สั่ง lcd.clear() ทันที เพื่อไม่ให้ลบหน้าจอเตือนภัยฉุกเฉิน โดยให้ DisplayMarqueeEngine จัดการตาม Priority
    } else {
      if (marquee_msg.startsWith("SMP System Offline")) {
        marquee_msg = "SMP Smart Warehouse System Online - Ready... ";
        marquee_start_pos = 0;
      }
    }
  }

  // ---------------- [ 1. คำสั่งอัปเดตยอดสต็อกสินค้าขวดน้ำจากกล้อง AI ] ----------------
  else if (input_buffer.startsWith("STK:")) { // แพ็กเกตตัวอย่าง "STK:15"[cite: 4, 6]
    totalBottleCount = input_buffer.substring(4).toInt(); // แกะสกัดตัวอักษรตำแหน่งที่ 4 เป็นต้นไปแปลงเป็นเลขฐานสิบ[cite: 4, 6]
  }
  
  // ---------------- [ 2. คำสั่งเปลี่ยนข้อความป้ายไฟวิ่งบน LCD บรรทัดที่ 2 ] ----------------
  else if (input_buffer.startsWith("MSG:")) { // แพ็กเกตตัวอย่าง "MSG:INTRUDER ALERT"[cite: 4, 6]
    if (is_system_online) {
      marquee_msg = input_buffer.substring(4) + "    "; // บันทึกข้อความใหม่ลงบัฟเฟอร์พร้อมเว้นวรรคท้ายข้อความ[cite: 4, 6]
      marquee_start_pos = 0; // สั่งรีเซ็ตตำแหน่งให้ข้อความเริ่มต้นวิ่งใหม่จากขวาสุดของจอ
    }
  }
  else if (input_buffer.startsWith("TIM:")) { // แพ็กเกตตัวอย่าง "TIM:12:34"
    m3_time_str = input_buffer.substring(4);
    if (m3_time_str.length() >= 5 && m3_time_str.charAt(2) == ':') {
      int h = m3_time_str.substring(0, 2).toInt();
      int m = m3_time_str.substring(3, 5).toInt();
      if (Rtc.IsDateTimeValid()) {
        RtcDateTime now = Rtc.GetDateTime();
        if (now.Hour() != h || now.Minute() != m) {
          RtcDateTime synced(now.Year(), now.Month(), now.Day(), h, m, 0);
          Rtc.SetDateTime(synced);
        }
      }
    }
  }
  
  else if (input_buffer.startsWith("ENV:")) {
    String env_str = input_buffer.substring(4);
    int comma_idx = env_str.indexOf(',');
    if (comma_idx > 0) {
      m3_temp = env_str.substring(0, comma_idx).toFloat();
      m3_humidity = env_str.substring(comma_idx + 1).toFloat();
    }
  }
  else if (input_buffer.startsWith("ALM:")) {
    String alm_type = input_buffer.substring(4);
    alm_type.trim();
    if (alm_type.equalsIgnoreCase("FIRE")) {
      m3_flame_alert = true;
      m3_gas_alert = false;
      m3_manual_estop = false;
      is_emergency_active = true;
    } else if (alm_type.equalsIgnoreCase("GAS")) {
      m3_gas_alert = true;
      m3_flame_alert = false;
      m3_manual_estop = false;
      is_emergency_active = true;
    } else if (alm_type.equalsIgnoreCase("MANUAL")) {
      m3_manual_estop = true;
      m3_flame_alert = false;
      m3_gas_alert = false;
      is_emergency_active = true;
    } else if (alm_type.equalsIgnoreCase("CLEAR")) {
      m3_flame_alert = false;
      m3_gas_alert = false;
      m3_manual_estop = false;
      is_emergency_active = false;
    }
  }
  else if (input_buffer.startsWith("ALR:")) {
    String alr_type = input_buffer.substring(4);
    alr_type.trim();
    if (alr_type.equalsIgnoreCase("OVH")) {
      m3_env_alert = 1; // Overheat
    } else if (alr_type.equalsIgnoreCase("HUM")) {
      m3_env_alert = 2; // High humidity
    } else if (alr_type.equalsIgnoreCase("SOIL")) {
      m3_env_alert = 3; // Soil dry
    } else if (alr_type.equalsIgnoreCase("RAIN")) {
      m3_env_alert = 4; // Heavy rain
    } else if (alr_type.equalsIgnoreCase("NONE") || alr_type.equalsIgnoreCase("CLEAR")) {
      m3_env_alert = 0;
    }
  }
  
  // ---------------- [ 3. คำสั่งควบคุมทิศทางและจำนวนก้าวของ Stepper Motor ] ----------------
  else if (input_buffer.startsWith("STP:")) {
    String stp_param = input_buffer.substring(4);
    stp_param.trim();
    if (stp_param.equalsIgnoreCase("RUN_CW")) {
      if (!is_emergency_active && is_system_online) {
        stepper_continuous = true;
        stepper_direction_cw = true;
      }
    }
    else if (stp_param.equalsIgnoreCase("RUN_CCW")) {
      if (!is_emergency_active && is_system_online) {
        stepper_continuous = true;
        stepper_direction_cw = false;
      }
    }
    else if (stp_param == "0" || stp_param.equalsIgnoreCase("STOP")) {
      stop_stepper();
    }
    else {
      if (!is_emergency_active && is_system_online) {
        stepper_continuous = false;
        stepper_target_steps = stp_param.toInt();
      }
    }
  }
  
  // ---------------- [ 4. คำสั่งปรับความเร็วรอบการหมุนเรียลไทม์ (RPM) ] ----------------
  else if (input_buffer.startsWith("SPD:")) {
    int rpm_val = input_buffer.substring(4).toInt();
    if (rpm_val >= 1 && rpm_val <= 15) {
      stepper_speed_rpm = rpm_val;
      myStepper.setSpeed(stepper_speed_rpm);
    }
  }
  
  // ---------------- [ 5. คำสั่งสลับสเตตัสเข้าโหมดล็อกคลังสินค้าเลิกงาน ] ----------------
  else if (input_buffer.startsWith("LCK:")) {
    int lock_val = input_buffer.substring(4).toInt();
    is_warehouse_locked = (lock_val == 1); 
  }
  
  // คำสั่งแจ้งเตือนตรวจจับผู้บุกรุก/ความปลอดภัยจาก Node 1
  else if (input_buffer.startsWith("PRS:")) {
    int prs_val = input_buffer.substring(4).toInt();
    m3_pir_intruder = (prs_val == 1);
    if (prs_val == 1) {
      marquee_msg = "!! SECURITY ALERT: INTRUSION DETECTED !!    ";
      marquee_start_pos = 0;
    } else {
      if (marquee_msg.startsWith("!! INTRUDER") || marquee_msg.startsWith("!! SECURITY") || marquee_msg.startsWith("!! WAREHOUSE")) {
        marquee_msg = is_system_online ? "SMP Smart Warehouse System Online - Ready... " : "SMP System Offline - Standby...     ";
        marquee_start_pos = 0;
      }
    }
  }

  // ---------------- [ 6. คำสั่งตัดวงจรกำลังและล็อกเอาต์ฉุกเฉินสูงสุดจาก Node 1 ] ----------------
  else if (input_buffer.startsWith("EMG:")) {
    int emg_val = input_buffer.substring(4).toInt();
    if (emg_val == 1) {
      is_emergency_active = true;
      stop_stepper();
    } else {
      is_emergency_active = false;
      m3_flame_alert = false;
      m3_gas_alert = false;
      m3_manual_estop = false;
    }
  }

  // เคลียร์พื้นที่บัฟเฟอร์และปิดแฟลกสัญญาณเพื่อให้สแตนด์บายรอรับชุดข้อความถัดไป
  input_buffer = "";
  command_received = false;
}

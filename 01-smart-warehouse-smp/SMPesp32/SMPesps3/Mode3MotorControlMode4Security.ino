/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 5: เมนูโหมด 3 (ควบคุมระบบสายพาน Stepper Motor) และโหมด 4 (ระบบจัดการรหัสผ่านและคีย์การ์ด RFID)
 */

// ตัวแปรสำหรับควบคุมโหมด 3 (Stepper Motor)
int m3_target_rpm = 10;      // ค่าความเร็วเริ่มต้น 10 RPM
bool m3_direction_cw = true; // true = ตามเข็ม (CW), false = ทวนเข็ม (CCW)
String m3_input_buffer = "";
bool m3_typing_rpm = false;    // แฟลกบอกสถานะกำลังกรอกตัวเลข RPM
bool m3_motor_running = false; // แฟลกบอกสถานะมอเตอร์กำลังหมุนต่อเนื่อง

// ตัวแปรสำหรับควบคุมโหมด 4 (Security Config)
int m4_auth_stage = 0;       // 0: รอใส่รหัสเดิม, 1: ผ่านแล้ว/รอใส่รหัสใหม่, 2: รอแตะบัตรใหม่
String m4_crypto_buffer = "";

// ================= [ เมนูโหมด 3: Stepper Motor Control UI ] =================
void render_mode3_stepper_control() {
  draw_menu_header("MODE 3: STEPPER CONVEYOR", ST77XX_BLUE);

  static int last_rendered_m3 = -1;
  if (current_menu_mode != last_rendered_m3) {
    tft.fillRect(0, 46, 320, 194, ST77XX_BLACK);
    last_rendered_m3 = current_menu_mode;
  }

  tft.setTextSize(2);
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 55);
  tft.print("Speed RPM: ");
  tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
  tft.print(m3_target_rpm);
  tft.print(" RPM  ");
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 85);
  tft.print("Direction: ");
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.print(m3_direction_cw ? "Clockwise (CW) " : "Counter-CW(CCW)");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 115);
  tft.print("Motor:     ");
  tft.setTextColor(m3_motor_running ? ST77XX_GREEN : ST77XX_RED, ST77XX_BLACK);
  tft.print(m3_motor_running ? "RUNNING... " : "STOPPED    ");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 145);
  tft.print("Type RPM:  ");
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  if (m3_typing_rpm) {
    if (m3_input_buffer.length() > 0) {
      tft.print(m3_input_buffer);
      tft.print("_     ");
    } else {
      tft.print("_       ");
    }
  } else {
    tft.print("[Press A]   ");
  }

  tft.setTextSize(1);
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.setCursor(10, 175);
  tft.print("[A] Type RPM | [D] Del | [#] Confirm");
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(10, 195);
  tft.print("[B] Toggle DIR  | [C] START / STOP  ");
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 215);
  tft.print("[*] Back to Home                    ");
}

// ลอจิกการประมวลผลคีย์แพดในโหมด 3
void handle_keypad_mode3(char key) {
  // 1. กดปุ่ม A เพื่อเข้าโหมดกรอกเลขค่าความเร็ว RPM
  if (key == 'A') {
    m3_typing_rpm = true;
    m3_input_buffer = "";
  }
  // 2. ป้อนตัวเลข 0-9 สำหรับค่า RPM
  else if (key >= '0' && key <= '9') {
    if (m3_typing_rpm || m3_input_buffer.length() > 0) {
      if (m3_input_buffer.length() < 2) { // ความเร็วปลอดภัย 1-20 RPM (ไม่เกิน 2 หลัก)
        m3_input_buffer += key;
      }
    } else {
      m3_typing_rpm = true;
      m3_input_buffer += key;
    }
  }
  // 3. ปุ่ม D ลบเลขทีละตัว (Backspace)
  else if (key == 'D') {
    if (m3_input_buffer.length() > 0) {
      m3_input_buffer.remove(m3_input_buffer.length() - 1);
    }
  }
  // 4. ปุ่ม # ยืนยันค่าความเร็ว RPM
  else if (key == '#') {
    if (m3_input_buffer.length() > 0) {
      int val = m3_input_buffer.toInt();
      if (val < 1) val = 1;
      if (val > 12) val = 12; // ขีดจำกัดความเร็วปลอดภัยสูงสุด 1-12 RPM ป้องกันโรเตอร์สูญเสียก้าว (Stall)
      m3_target_rpm = val;
      Serial.print("SPD:");
      Serial.println(m3_target_rpm);
      m3_input_buffer = "";
      m3_typing_rpm = false;
    }
  }
  // 5. ปุ่ม B สลับทิศทาง DIR (ตามเข็ม / ทวนเข็ม)
  else if (key == 'B') {
    m3_direction_cw = !m3_direction_cw;
    if (m3_motor_running) {
      if (m3_direction_cw) Serial.println("STP:RUN_CW");
      else Serial.println("STP:RUN_CCW");
    }
  }
  // 6. ปุ่ม C สั่งเริ่มหมุน และกดอีกครั้งเป็นหยุดหมุน
  else if (key == 'C') {
    m3_motor_running = !m3_motor_running;
    if (m3_motor_running) {
      Serial.print("SPD:");
      Serial.println(m3_target_rpm);
      if (m3_direction_cw) Serial.println("STP:RUN_CW");
      else Serial.println("STP:RUN_CCW");
    } else {
      Serial.println("STP:0");
    }
  }
}

// ================= [ เมนูโหมด 4: Security Configuration UI ] =================
void render_mode4_security_config() {
  draw_menu_header("MODE 4: SECURITY CONFIG", ST77XX_RED);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  
  if (m4_auth_stage == 0) {
    tft.setCursor(10, 70);
    tft.println("Enter Old Password:");
    tft.setCursor(10, 110);
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    // แปลงการแสดงผลรหัสผ่านความปลอดภัยให้ขึ้นเป็นเครื่องหมายดอกจัน (*)
    String masked_stars = "";
    for(int i=0; i<m4_crypto_buffer.length(); i++) masked_stars += "*";
    tft.println(masked_stars);
    
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
    tft.setCursor(10, 170);
    tft.println("Press [#] to Authenticate | [D] Delete");
  } 
  else if (m4_auth_stage == 1) {
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.setCursor(10, 60);
    tft.println("ACCESS UNLOCKED!");
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setCursor(10, 90);
    tft.println("Enter New Password:");
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(10, 120);
    tft.println(m4_crypto_buffer);
    
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
    tft.setCursor(10, 170);
    tft.println("Press [A] to Save | [D] Delete");
    tft.setCursor(10, 190);
    tft.println("Press [B] to Register New RFID Card");
  }
  else if (m4_auth_stage == 2) {
    tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
    tft.setCursor(10, 70);
    tft.println("RFID Learning...");
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setCursor(10, 110);
    tft.println("Scan New Card Now");
    
    // ดักฟังบอร์ดอ่านบัตร RFID หากพบเจอการแตะบัตรใหม่จะทำการบันทึกค่าลงสิทธิ์ทันที
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
      allowed_rfid_uid = "";
      for (byte i = 0; i < rfid.uid.size; i++) {
        allowed_rfid_uid += (rfid.uid.uidByte[i] < 0x10 ? " 0" : " ");
        allowed_rfid_uid += String(rfid.uid.uidByte[i], HEX);
      }
      allowed_rfid_uid.toUpperCase();
      allowed_rfid_uid = allowed_rfid_uid.substring(1);
      
      m4_auth_stage = 0; // ย้ายกลับไปโหมดล็อกความปลอดภัยเริ่มต้น
      tft.fillScreen(ST77XX_BLACK);
      tft.setCursor(10, 100);
      tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
      tft.println("RFID SAVED SUCCESS!");
      save_security_to_nvs();
      delay(1500);
      
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
    }
  }
}

// ลอจิกการประมวลผลคีย์แพดในโหมด 4
void handle_keypad_mode4(char key) {
  if (m4_auth_stage == 0) {
    if (key >= '0' && key <= '9') {
      if (m4_crypto_buffer.length() < 16) m4_crypto_buffer += key;
    }
    else if (key == 'D') { // backspace/delete
      if (m4_crypto_buffer.length() > 0) {
        m4_crypto_buffer.remove(m4_crypto_buffer.length() - 1);
      }
    }
    else if (key == '#') {
      // ตรวจสอบความถูกต้องของรหัสเดิมเพื่อผ่านเข้าสู่ด่านถัดไป
      if (strcmp(m4_crypto_buffer.c_str(), master_password) == 0) {
        m4_auth_stage = 1; // ยกระดับสิทธิ์ให้เข้าถึงหน้าแก้ข้อมูลได้
      } else {
        beep_buzzer(300);
      }
      m4_crypto_buffer = "";
    }
  }
  else if (m4_auth_stage == 1) {
    if (key >= '0' && key <= '9') {
      if (m4_crypto_buffer.length() < 16) m4_crypto_buffer += key;
    }
    else if (key == 'D') { // backspace/delete
      if (m4_crypto_buffer.length() > 0) {
        m4_crypto_buffer.remove(m4_crypto_buffer.length() - 1);
      }
    }
    else if (key == 'A') {
      if (m4_crypto_buffer.length() > 0) {
        // บันทึกทับจำค่ารหัสผ่านมาสเตอร์ตัวใหม่เข้าสู่หน่วยความจำระบบ
        strcpy(master_password, m4_crypto_buffer.c_str());
        m4_crypto_buffer = "";
        m4_auth_stage = 0; // ล็อกระบบกลับคืนสถานะปกติ
        
        tft.fillScreen(ST77XX_BLACK);
        tft.setCursor(10, 100);
        tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
        tft.println("PASSWORD CHANGED!");
        save_security_to_nvs();
        
        // Sync password change to backend via MQTT!
        client.publish("SMP_bot_commands", ("{\"command\":\"set_password\",\"value\":\"" + String(master_password) + "\",\"source\":\"Node1\"}").c_str());
        
        delay(1500);
      }
    }
    else if (key == 'B') {
      m4_crypto_buffer = "";
      m4_auth_stage = 2; // ย้ายเข้าสู่สถานะสแตนด์บายเรียนรู้คีย์การ์ดตัวใหม่
    }
  }
  tft.fillScreen(ST77XX_BLACK);
}

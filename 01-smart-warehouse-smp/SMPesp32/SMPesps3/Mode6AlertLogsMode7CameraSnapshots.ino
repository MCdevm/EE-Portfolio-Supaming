/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 7: เมนูโหมด 6 (หน้าประวัติการแจ้งเตือนและการดูรูปภาพ) และโหมด 7 (หน้าต่างสั่ง Snapshot ดึงภาพสดจากกล้อง AI)
 */

// ตัวแปรภายในสำหรับจัดการสถานะและการพรีวิวภาพถ่ายในโหมด 6 และ 7
int m6_view_image_state = 0; // 0: หน้าแสดงรายการข้อความเตือน, 1: หน้าจอแสดงภาพพรีวิวจำลองจากกล้อง AI
// m7_waiting_snapshot ย้ายไปประกาศแบบ Global ใน SMPesps3.ino แล้ว

extern bool env_pir_status;

// ================= [ เมนูโหมด 6: Alert Log & History UI ] =================
void render_mode6_alert_log() {
  if (m6_view_image_state == 0) {
    draw_menu_header("MODE 6: ALERT LOG HISTORY", ST77XX_RED);
    tft.setTextSize(1);
    
    // 1. ดึงสถานะเตือนภัยแก๊สรั่วและไฟไหม้ของโฮสต์หลักมาตรวจวิเคราะห์ (ASCII พร้อมเติมช่องว่างป้องกันตัวค้าง)
    tft.setCursor(10, 55);
    if ((millis() > 15000 && analogRead(MQ2_PIN) > cfg_mq2_gas_limit) || digitalRead(FLAME_PIN) == LOW) {
      tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
      tft.println("[!] CRITICAL: GAS/FIRE DETECTED!      ");
    } else {
      tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
      tft.println("[OK] Gas & Flame: Safe & Stable       ");
    }

    // 2. รายงานประวัติผู้บุกรุกจากกล้องปัญญาประดิษฐ์คอมพิวเตอร์ AI
    tft.setCursor(10, 80);
    if (camera_person_alert) {
      tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
      tft.println("[!] AI CAM: INTRUDER DETECTED!        ");
    } else {
      tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
      tft.println("[OK] AI Cam Security: Zone Secured    ");
    }

    // 3. ตรวจสอบสถานะ PIR Motion และการบุกรุกช่วงล็อกคลังสินค้าจาก Node 2
    tft.setCursor(10, 105);
    if (warehouse_locked && node2_motion_alert) {
      tft.setTextColor(ST77XX_ORANGE, ST77XX_BLACK);
      tft.println("[!] NIGHT ALERT: Intrusion Found!     ");
    } else if (env_pir_status) {
      tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
      tft.println("[PIR] Motion: DETECTED (Active)       ");
    } else {
      tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
      tft.println("[OK] PIR Motion: Clear / Standby      ");
    }

    // 4. แสดงระดับแสง LDR (Bright / Dark)
    tft.setCursor(10, 125);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.print("[LDR] Light: ");
    if (env_light_raw <= 2500) {
      tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
      tft.print("Bright ");
      tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
      tft.println("(" + String(env_light_raw) + ")         ");
    } else {
      tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
      tft.print("Dark   ");
      tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
      tft.println("(" + String(env_light_raw) + ")         ");
    }

    // 5. แสดงการแจ้งเตือนสภาวะสิ่งแวดล้อมอื่นๆ ที่เกินเกณฑ์วิกฤต
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setCursor(10, 145);
    tft.print("[ENV] ");
    bool any_env_alert = false;
    if (env_temperature > cfg_temp_fan_on) { tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK); tft.print("OVERHEAT "); any_env_alert = true; }
    if (env_humidity > 75.0) { tft.setTextColor(ST77XX_MAGENTA, ST77XX_BLACK); tft.print("HIGH_RH "); any_env_alert = true; }
    if (env_soil_raw > cfg_soil_pump_on && env_soil_raw < 4095) { tft.setTextColor(ST77XX_ORANGE, ST77XX_BLACK); tft.print("SOIL_DRY "); any_env_alert = true; }
    if (env_rain_raw < 1500) { tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK); tft.print("RAIN "); any_env_alert = true; }
    if (!any_env_alert) {
      tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK); tft.print("All Clear                     ");
    } else {
      tft.print("            ");
    }
    tft.println();

    // ปุ่มลัดฟังก์ชันพิเศษสำหรับสั่งพรีวิวดูหลักฐานภาพถ่ายผู้บุกรุก
    tft.drawFastHLine(0, 160, 320, ST77XX_DARKGREY);
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(10, 175);
    tft.println("Press [1] to pull Intruder image matrix from cloud");
    tft.setCursor(10, 195);
    tft.println("Press [B] to reset local Alert log visual parameters");
  } 
  else if (m6_view_image_state == 1) {
    draw_menu_header("AI EVIDENCE PREVIEW", ST77XX_ORANGE);
    tft.drawRect(40, 60, 160, 120, ST77XX_WHITE);
    
    extern uint16_t last_captured_image[19200];
    extern bool has_captured_image;
    if (has_captured_image) {
      tft.drawRGBBitmap(40, 60, last_captured_image, 160, 120);
    } else {
      tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
      tft.setTextSize(1);
      tft.setCursor(55, 110);
      tft.println("[ IMAGE MATRIX ]");
      tft.setCursor(50, 125);
      tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
      tft.println("INTRUDER_LOG.JPG");
    }
    
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(10, 195);
    tft.println("Press [0] to exit preview mode and return to text logs");
  }
}

void handle_keypad_mode6(char key) {
  if (m6_view_image_state == 0 && key == '1') {
    m6_view_image_state = 1;
  }
  else if (m6_view_image_state == 1 && key == '0') {
    m6_view_image_state = 0;
  }
  else if (key == 'B') {
    node2_motion_alert  = false;
    camera_person_alert = false;
    motion_alert_active = false;
  }
  tft.fillScreen(ST77XX_BLACK);
}

// ================= [ เมนูโหมด 7: Live Camera Snapshot UI ] =================
void render_mode7_live_camera() {
  draw_menu_header("MODE 7: LIVE AI SNAPSHOT", ST77XX_CYAN);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  
  // สถานะกล้องด้านซ้าย
  tft.setCursor(10, 55);
  tft.println("AI CAMERA STATUS:");
  
  bool camera_online = (last_camera_packet_time > 0 && (millis() - last_camera_packet_time < 15000));
  tft.setCursor(10, 75);
  if (!camera_online) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.println("[OFFLINE]");
  } else {
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.println("[ONLINE]");
  }
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 100);
  tft.println("ACTION STATE:");
  tft.setCursor(10, 120);
  if (!camera_online) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.println("UNAVAILABLE");
  } else if (m7_waiting_snapshot) {
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.println("CAPTURING...");
  } else {
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.println("READY");
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(10, 140);
    tft.println("Press [A] to");
    tft.setCursor(10, 155);
    tft.println("Get Frame");
  }
  
  // วาดรูปภาพด้านขวา (พิกัด X=110 ให้พอดีหน้าจอขนาด 280x240 โดยไม่ล้นขอบ)
  tft.drawRect(110, 55, 160, 120, ST77XX_WHITE);
  extern uint16_t last_captured_image[19200];
  extern bool has_captured_image;
  if (has_captured_image) {
    tft.drawRGBBitmap(110, 55, last_captured_image, 160, 120);
  } else {
    tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
    tft.setCursor(150, 110);
    tft.println("NO IMAGE");
  }
  
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
  tft.setCursor(10, 185);
  tft.println("This action forces YOLOv8 core to execute a");
  tft.setCursor(10, 200);
  tft.println("real-time image transmission to this TFT screen.");
}

void handle_keypad_mode7(char key) {
  bool camera_online = (last_camera_packet_time > 0 && (millis() - last_camera_packet_time < 15000));
  if (key == 'A' && !m7_waiting_snapshot && camera_online) {
    m7_waiting_snapshot = true;
    
    // ยิงทอปปิกคำสั่งผ่านโปรโตคอล MQTT บังคับกล้อง Python AI ถ่ายรูปภาพทันที
    JsonDocument doc;
    doc["command"] = "capture_now";
    doc["target"] = "camera";
    doc["source"] = "Node1";
    doc["time"] = "REALTIME";
    char buffer[128];
    serializeJson(doc, buffer);
    client.publish("SMP_bot_commands", buffer);
    
    beep_buzzer(100);
  }
  tft.fillScreen(ST77XX_BLACK);
}

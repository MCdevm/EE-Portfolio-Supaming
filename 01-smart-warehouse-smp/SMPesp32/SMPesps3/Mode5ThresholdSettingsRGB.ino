/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 6: เมนูโหมด 5 (ดูค่าเซนเซอร์ทั้งหมด, ตั้งเกณฑ์อุณหภูมิ/ความชื้นดิน และเลือกสีไฟสถานะ RGB)
 */

// ตัวแปรย่อยสำหรับจัดการสถานะภายในเมนูโหมด 5
int m5_edit_sub_state = 0; // 0: หน้าดูค่า/เลือกเมนู, 1: แก้เกณฑ์อุณหภูมิ, 2: แก้เกณฑ์ดิน, 3: เลือกสี RGB
String m5_digit_buffer = "";

extern bool env_pir_status;

// ================= [ เมนูโหมด 5: Threshold & Customization UI ] =================
void render_mode5_threshold_config() {
  if (m5_edit_sub_state == 0) {
    draw_menu_header("MODE 5: SENSORS & CONFIG", ST77XX_GREEN);
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    
    // บรรทัดที่ 1-4: แสดงค่าเซนเซอร์สดที่ดึงมาจาก Node 2 และบอร์ดหลัก (ใช้ ASCII แท็กพร้อมเติมช่องว่างท้ายป้องกันตัวอักษรค้าง)
    tft.setCursor(10, 55);
    tft.print("[TEMP] "); tft.print((int)env_temperature); tft.print(" C (Limit: "); tft.print((int)cfg_temp_fan_on); tft.println(" C)   ");
    tft.setCursor(10, 75);
    tft.print("[SOIL] "); tft.print(env_soil_raw); tft.print(" (Limit: "); tft.print(cfg_soil_pump_on); tft.println(")    ");
    tft.setCursor(10, 95);
    tft.print("[HUMID] "); tft.print((int)env_humidity); tft.print("% | [RAIN] "); tft.print(env_rain_raw); tft.println("    ");
    tft.setCursor(10, 115);
    tft.print("[LDR] "); tft.print(env_light_raw);
    tft.print(" | [PIR] "); tft.print(env_pir_status ? "MOTION" : "CLEAR ");
    tft.print(" | [GAS] "); tft.print(analogRead(MQ2_PIN)); tft.println("   ");
    
    // แสดงคำแนะนำในการกดเปลี่ยนค่าโครงสร้างเมนู
    tft.drawFastHLine(0, 140, 320, ST77XX_DARKGREY);
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(10, 155);
    tft.println("[1] Edit Temperature Threshold (Fan ON)");
    tft.setCursor(10, 175);
    tft.println("[2] Edit Soil Moisture Threshold (Pump ON)");
    tft.setCursor(10, 195);
    tft.println("[3] Customize Default RGB LED Status Color");
  }
  else if (m5_edit_sub_state == 1 || m5_edit_sub_state == 2) {
    draw_menu_header(m5_edit_sub_state == 1 ? "EDIT TEMP THRESHOLD" : "EDIT SOIL THRESHOLD", ST77XX_BLUE);
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setCursor(10, 70);
    tft.println(m5_edit_sub_state == 1 ? "Enter Temp (C):" : "Enter Soil Raw Value:");
    
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(10, 110);
    tft.println(m5_digit_buffer);
    
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
    tft.setCursor(10, 170);
    tft.println("Type digits then press [A] to Save");
    tft.setCursor(10, 190);
    tft.println("Press [B] to Cancel and Return");
  }
  else if (m5_edit_sub_state == 3) {
    draw_menu_header("CUSTOMIZE RGB STATUS COLOR", ST77XX_MAGENTA);
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    tft.setCursor(10, 52);
    tft.println("Choose preset color for warehouse status:");
    
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);   tft.setCursor(15, 68);  tft.println("[1] Factory Green (Default)");
    tft.setTextColor(ST77XX_BLUE, ST77XX_BLACK);    tft.setCursor(15, 82);  tft.println("[2] Ocean Blue");
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);     tft.setCursor(15, 96);  tft.println("[3] Alert Red");
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);  tft.setCursor(15, 110); tft.println("[4] Amber Yellow");
    tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);    tft.setCursor(15, 124); tft.println("[5] Cyberpunk Cyan");
    tft.setTextColor(ST77XX_MAGENTA, ST77XX_BLACK); tft.setCursor(15, 138); tft.println("[6] Neon Magenta");
    tft.setTextColor(ST77XX_ORANGE, ST77XX_BLACK);  tft.setCursor(15, 152); tft.println("[7] Bright Orange");
    tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);   tft.setCursor(15, 166); tft.println("[8] Pure White | [0] LED OFF");
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);  tft.setCursor(15, 180); tft.println("[A] Luxury Gold | [B] Turquoise");
    
    tft.setTextColor(ST77XX_DARKGREY, ST77XX_BLACK);
    tft.setCursor(10, 198);
    tft.println("Press [0-8, A, B] to apply | Press [*] to return");
  }
}

// ลอจิกการรับและประมวลผลแป้นพิมพ์คีย์แพดในโหมด 5
void handle_keypad_mode5(char key) {
  if (m5_edit_sub_state == 0) {
    if (key == '1') { m5_edit_sub_state = 1; m5_digit_buffer = ""; tft.fillScreen(ST77XX_BLACK); }
    else if (key == '2') { m5_edit_sub_state = 2; m5_digit_buffer = ""; tft.fillScreen(ST77XX_BLACK); }
    else if (key == '3') { m5_edit_sub_state = 3; tft.fillScreen(ST77XX_BLACK); }
  }
  else if (m5_edit_sub_state == 1 || m5_edit_sub_state == 2) {
    if (key >= '0' && key <= '9') {
      if (m5_digit_buffer.length() < 4) m5_digit_buffer += key;
    }
    else if (key == 'B') {
      m5_edit_sub_state = 0; // ยกเลิกการแก้ไข ดีดกลับหน้าดูค่าเซนเซอร์
      tft.fillScreen(ST77XX_BLACK);
    }
    else if (key == 'A') {
      if (m5_digit_buffer.length() > 0) {
        if (m5_edit_sub_state == 1) {
          cfg_temp_fan_on = m5_digit_buffer.toFloat(); // เซฟทับเกณฑ์อุณหภูมิพัดลม
          client.publish("SMP_bot_commands", ("{\"command\":\"set_temp_limit\",\"value\":" + String(cfg_temp_fan_on) + ",\"target\":\"Node2\",\"source\":\"Node1\"}").c_str());
        } else {
          cfg_soil_pump_on = m5_digit_buffer.toInt(); // เซฟทับเกณฑ์ดินปั๊มน้ำ
          client.publish("SMP_bot_commands", ("{\"command\":\"set_soil_limit\",\"value\":" + String(cfg_soil_pump_on) + ",\"target\":\"Node2\",\"source\":\"Node1\"}").c_str());
        }
        m5_digit_buffer = "";
        m5_edit_sub_state = 0; // บันทึกเสร็จสิ้นย้ายกลับหน้าหลัก
        
        tft.fillScreen(ST77XX_BLACK);
        tft.setCursor(10, 100);
        tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
        tft.setTextSize(2);
        tft.println("THRESHOLD SAVED!");
        delay(1200);
        tft.fillScreen(ST77XX_BLACK);
      }
    }
  }
  else if (m5_edit_sub_state == 3) {
    bool color_changed = true;
    if (key == '1')      { default_rgb_r = 0;   default_rgb_g = 255; default_rgb_b = 0; }   // เขียวโรงงาน
    else if (key == '2') { default_rgb_r = 0;   default_rgb_g = 0;   default_rgb_b = 255; } // น้ำเงิน
    else if (key == '3') { default_rgb_r = 255; default_rgb_g = 0;   default_rgb_b = 0; }   // แดง
    else if (key == '4') { default_rgb_r = 255; default_rgb_g = 200; default_rgb_b = 0; }   // เหลืองอำพัน
    else if (key == '5') { default_rgb_r = 0;   default_rgb_g = 255; default_rgb_b = 255; } // ฟ้าไซแอน
    else if (key == '6') { default_rgb_r = 255; default_rgb_g = 0;   default_rgb_b = 255; } // ชมพูมาเจนต้า
    else if (key == '7') { default_rgb_r = 255; default_rgb_g = 100; default_rgb_b = 0; }   // ส้ม
    else if (key == '8') { default_rgb_r = 255; default_rgb_g = 255; default_rgb_b = 255; } // ขาว
    else if (key == '0') { default_rgb_r = 0;   default_rgb_g = 0;   default_rgb_b = 0; }   // ปิดไฟ
    else if (key == 'A') { default_rgb_r = 255; default_rgb_g = 180; default_rgb_b = 20; }  // ทอง
    else if (key == 'B') { default_rgb_r = 0;   default_rgb_g = 200; default_rgb_b = 180; } // ฟ้าน้ำทะเล
    else { color_changed = false; }
    
    if (color_changed) {
      set_rgb_led(default_rgb_r, default_rgb_g, default_rgb_b);
      m5_edit_sub_state = 0;
      tft.fillScreen(ST77XX_BLACK);
    }
  }
}

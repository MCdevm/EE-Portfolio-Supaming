/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 4: ระบบโครงสร้างเมนูจอภาพ TFT ST7789, หน้าแรก Home, โหมด 1 (คุมอุปกรณ์ด้วยมือ) และโหมด 2 (คุมองศาเรดาร์ Servo 180 องศา)
 */

// ตัวแปรเก็บสถานะเปิด-ปิดของอุปกรณ์ไฟฟ้า (สำหรับแสดงผลโหมด 1)
extern bool m1_pump_status;
extern bool m1_fan_status;
extern bool m1_led_status;
extern bool auto_fan_temp;
extern bool auto_pump_soil;
extern bool auto_radar_servo;
extern bool auto_flame_sentinel;
extern bool auto_mq_gas_sentinel;
extern bool auto_pir_lighting;
extern float cfg_temp_fan_on;
extern bool m1_in_subsys_menu;
extern int m1_selected_subsys;
int m2_target_angle = 0;
String m2_input_buffer = ""; // บัฟเฟอร์รับค่าองศาโหมด 2 จากการกรอกตัวเลข Keypad

// บัฟเฟอร์เก็บสตริงเวลา NTP สำหรับแสดงบนหน้า Home (ย้ายไปประกาศใน SMPesps3.ino แล้ว)

// ================= [ ฟังก์ชันแสดงผลหน้าจอ Standby เมื่อยังไม่ได้เปิดระบบ ] =================
extern bool standby_screen_needs_clear;
extern bool reset_ready_banner_active;
void render_standby_screen() {
  if (standby_screen_needs_clear) {
    tft.fillScreen(ST77XX_BLACK);
    standby_screen_needs_clear = false;
  }

  // วาดกรอบสไตล์อุตสาหกรรม 2 ชั้น (Double Rounded Border)
  tft.drawRoundRect(10, 8, 260, 224, 10, ST77XX_CYAN);
  tft.drawRoundRect(12, 10, 256, 220, 8, ST77XX_BLUE);

  // ส่วนหัวเรื่อง Header: SMART WAREHOUSE
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(35, 25);
  tft.print("SMART WAREHOUSE");

  // เส้นคั่นแนวนอนจัดสัดส่วนแดชบอร์ด
  tft.drawFastHLine(20, 52, 240, ST77XX_DARKGREY);

  // ป้ายสถานะระบบสแตนด์บาย [ STANDBY ]
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(65, 75);
  tft.print("[ STANDBY ]  ");

  // สภาวะระบบปัจจุบัน SYSTEM OFFLINE
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(45, 115);
  tft.print("SYSTEM OFFLINE");

  // ข้อความแนะนำการเปิดระบบแบบ Static Crisp คมชัด ไร้การกะพริบจอดำ
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
  tft.setCursor(30, 155);
  tft.print(">> PRESS [ON] <<");
  if (reset_ready_banner_active) {
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.setCursor(25, 185);
    tft.print("RESET OK - READY");
  } else {
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(25, 185);
    tft.print("TO START SYSTEM ");
  }
}

// ================= [ ฟังก์ชันวาดกรอบหัวเรื่องของแต่ละหน้าจอเมนู ] =================
void draw_menu_header(const char* title, uint16_t color) {
  tft.fillRect(0, 10, 280, 35, color);
  tft.setTextColor(ST77XX_BLACK, color);
  if (strlen(title) > 21) {
    tft.setTextSize(1);
    tft.setCursor(10, 23);
  } else {
    tft.setTextSize(2);
    tft.setCursor(10, 20);
  }
  tft.print(title);
  
  // พ่นเส้นแบ่งขอบเขตหน้าจอให้สวยงามและอ่านง่ายแบบแผงควบคุมโรงงาน
  tft.drawFastHLine(0, 46, 280, ST77XX_WHITE);
}

// ================= [ ฟังก์ชันดึงเวลา NTP และอัปเดตบัฟเฟอร์แสดงผล ] =================
void update_ntp_time() {
  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    strftime(ntp_time_str, sizeof(ntp_time_str), "%H:%M:%S", &timeinfo);
  }
}

// ================= [ ฟังก์ชันแสดงผลหน้าหลัก: Mode 0 (Home UI Display) ] =================
void render_home_screen() {
  standby_screen_needs_clear = true;
  draw_menu_header("MC COMPUTER WAREHOUSE", ST77XX_CYAN);

  // อัปเดตและแสดงเวลาปัจจุบันจาก NTP (ประเทศไทย UTC+7)
  update_ntp_time();
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(155, 55);
  tft.print(ntp_time_str);
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(10, 60);
  tft.print("STOCK: ");
  tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
  tft.print(current_stock_count);
  tft.print("   ");
  
  // ส่วนแสดงพารามิเตอร์สิ่งแวดล้อมโดยย่อที่ซิงค์มาจาก Node 2
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 100);
  tft.print("Temp: ");
  if (env_temperature > 0.0) {
    tft.print((int)env_temperature);
  } else {
    tft.print("--");
  }
  tft.print("C (Lim:");
  tft.print((int)cfg_temp_fan_on);
  tft.print("C) | ");
  tft.print("Humid: ");
  if (env_humidity > 0.0) {
    tft.print((int)env_humidity);
  } else {
    tft.print("--");
  }
  tft.print(" %   ");
  
  // แสดงสถานะโหมด Auto / Manual (กำหนดความยาวเท่ากัน 13 ตัวอักษร เพื่อไม่ให้ทับซ้อน)
  tft.setCursor(10, 120);
  tft.print("Mode: ");
  tft.setTextColor(auto_mode ? ST77XX_YELLOW : ST77XX_WHITE, ST77XX_BLACK);
  tft.print(auto_mode ? "[AUTO PILOT] " : "[MANUAL MODE]");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 140);
  tft.print("Security: ");
  if (warehouse_locked) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.print("[LOCKED DOWN] ");
  } else {
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.print("[NORMAL STATE]");
  }
  
  // แนะนำขั้นตอนการใช้งานระบบเมนูให้ผู้ปฏิบัติงานผ่าน Keypad
  tft.drawFastHLine(0, 160, 320, ST77XX_DARKGREY);
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.setCursor(10, 175);
  tft.setTextSize(1);
  tft.print("[1] Manual Mode (Pump/Fan/LED) | [*] Home");
  tft.setCursor(10, 195);
  tft.print("Keys [1]-[7] for Menus | [#] Security PIN");
}

// ฟังก์ชันกระจายสัญญาณซิงค์สถานะระบบออโต้เฉพาะส่วนไปยังโหนดอื่นผ่าน MQTT
void broadcast_subsystems_sync() {
  char buf[280];
  snprintf(buf, sizeof(buf),
    "{\"command\":\"set_auto_subsystems\",\"target\":\"all\",\"source\":\"Node1\",\"auto_fan_temp\":%s,\"auto_pump_soil\":%s,\"auto_radar_servo\":%s,\"auto_flame_sentinel\":%s,\"auto_mq_gas_sentinel\":%s,\"auto_pir_lighting\":%s}",
    auto_fan_temp ? "true" : "false",
    auto_pump_soil ? "true" : "false",
    auto_radar_servo ? "true" : "false",
    auto_flame_sentinel ? "true" : "false",
    auto_mq_gas_sentinel ? "true" : "false",
    auto_pir_lighting ? "true" : "false");
  client.publish("SMP_bot_commands", buf);
}

// ฟังก์ชันแสดงผลเมนูย่อยสำหรับตั้งค่าระบบออโต้เฉพาะส่วน (เข้าผ่านปุ่ม 6 ในโหมด 1)
void render_auto_subsystems_menu() {
  draw_menu_header("[AUTO SUBSYSTEMS CONFIG]", ST77XX_MAGENTA);

  const char* labels[6] = {
    "1.FAN & TEMP ",
    "2.PUMP & SOIL",
    "3.RADAR SERVO",
    "4.FLAME SENS ",
    "5.MQ GAS SENS",
    "6.PIR LIGHT  "
  };
  bool states[6] = {
    auto_fan_temp,
    auto_pump_soil,
    auto_radar_servo,
    auto_flame_sentinel,
    auto_mq_gas_sentinel,
    auto_pir_lighting
  };

  tft.setTextSize(1);
  for (int i = 0; i < 6; i++) {
    int y = 52 + (i * 26);
    if (i == m1_selected_subsys) {
      tft.fillRect(5, y - 2, 270, 22, ST77XX_DARKGREY);
      tft.setTextColor(ST77XX_YELLOW, ST77XX_DARKGREY);
      tft.setCursor(8, y + 4);
      tft.print("> ");
    } else {
      tft.fillRect(5, y - 2, 270, 22, ST77XX_BLACK);
      tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
      tft.setCursor(8, y + 4);
      tft.print("  ");
    }
    tft.print(labels[i]);
    tft.print(" : ");
    if (states[i]) {
      tft.setTextColor(ST77XX_GREEN, (i == m1_selected_subsys) ? ST77XX_DARKGREY : ST77XX_BLACK);
      tft.print("[ACTIVE] ");
    } else {
      tft.setTextColor(ST77XX_RED, (i == m1_selected_subsys) ? ST77XX_DARKGREY : ST77XX_BLACK);
      tft.print("[MUTED]  ");
    }
  }

  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(8, 215);
  tft.print("[A]Up [B]Down [#]Toggle [*]Back");
}

// ================= [ เมนูโหมด 1: Manual Control UI ] =================
void render_mode1_manual_control() {
  if (m1_in_subsys_menu) {
    render_auto_subsystems_menu();
    return;
  }

  draw_menu_header("MODE 1: MANUAL CONTROL", ST77XX_YELLOW);
  tft.setTextSize(2);
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 52);
  tft.print("[1] PUMP: ");
  tft.setTextColor(m1_pump_status ? ST77XX_GREEN : ST77XX_RED, ST77XX_BLACK);
  tft.print(m1_pump_status ? "ON " : "OFF");
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 84);
  tft.print("[2] FAN:  ");
  tft.setTextColor(m1_fan_status ? ST77XX_GREEN : ST77XX_RED, ST77XX_BLACK);
  tft.print(m1_fan_status ? "ON " : "OFF");
  
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 116);
  tft.print("[3] LED:  ");
  tft.setTextColor(m1_led_status ? ST77XX_GREEN : ST77XX_RED, ST77XX_BLACK);
  tft.print(m1_led_status ? "ON " : "OFF");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 148);
  tft.print("[4] LOCK: ");
  tft.setTextColor(warehouse_locked ? ST77XX_RED : ST77XX_GREEN, ST77XX_BLACK);
  tft.print(warehouse_locked ? "LOCKED  " : "UNLOCKED");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 180);
  tft.print("[5] AUTO: ");
  tft.setTextColor(auto_mode ? ST77XX_GREEN : ST77XX_YELLOW, ST77XX_BLACK);
  tft.print(auto_mode ? "ACTIVE" : "OFF   ");

  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 215);
  tft.print("[6] AUTO SUBSYSTEMS CONFIG >>");
}

// ลอจิกประมวลผลปุ่มกดสำหรับโหมด 1
void handle_keypad_mode1(char key) {
  if (m1_in_subsys_menu) {
    if (key == 'A') { // Up
      m1_selected_subsys = (m1_selected_subsys + 5) % 6;
      tft.fillScreen(ST77XX_BLACK);
    }
    else if (key == 'B') { // Down
      m1_selected_subsys = (m1_selected_subsys + 1) % 6;
      tft.fillScreen(ST77XX_BLACK);
    }
    else if (key == '#') { // Toggle
      switch (m1_selected_subsys) {
        case 0: auto_fan_temp = !auto_fan_temp; break;
        case 1: auto_pump_soil = !auto_pump_soil; break;
        case 2: auto_radar_servo = !auto_radar_servo; break;
        case 3: auto_flame_sentinel = !auto_flame_sentinel; break;
        case 4: auto_mq_gas_sentinel = !auto_mq_gas_sentinel; break;
        case 5: auto_pir_lighting = !auto_pir_lighting; break;
      }
      broadcast_subsystems_sync();
      tft.fillScreen(ST77XX_BLACK);
    }
    else if (key == '*') { // Back to Mode 1 main menu
      m1_in_subsys_menu = false;
      tft.fillScreen(ST77XX_BLACK);
    }
    return;
  }

  if (key == '1') {
    m1_pump_status = !m1_pump_status;
    beep_buzzer(100);
    if (m1_pump_status) client.publish("SMP_bot_commands", "{\"command\":\"pump_on\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    else client.publish("SMP_bot_commands", "{\"command\":\"pump_off\",\"target\":\"Node2\",\"source\":\"Node1\"}");
  }
  else if (key == '2') {
    m1_fan_status = !m1_fan_status;
    beep_buzzer(100);
    if (m1_fan_status) client.publish("SMP_bot_commands", "{\"command\":\"fan_on\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    else client.publish("SMP_bot_commands", "{\"command\":\"fan_off\",\"target\":\"Node2\",\"source\":\"Node1\"}");
  }
  else if (key == '3') {
    m1_led_status = !m1_led_status;
    beep_buzzer(100);
    if (m1_led_status) client.publish("SMP_bot_commands", "{\"command\":\"led_on\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    else client.publish("SMP_bot_commands", "{\"command\":\"led_off\",\"target\":\"Node2\",\"source\":\"Node1\"}");
  }
  else if (key == '4') {
    warehouse_locked = !warehouse_locked;
    if (warehouse_locked) {
      Serial.println("LCK:1");
      client.publish("SMP_bot_commands", "{\"command\":\"lock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    } else {
      Serial.println("LCK:0");
      Serial.println("PRS:0");
      client.publish("SMP_bot_commands", "{\"command\":\"unlock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    }
  }
  else if (key == '5') {
    auto_mode = !auto_mode;
    if (auto_mode) client.publish("SMP_bot_commands", "{\"command\":\"auto_on\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    else client.publish("SMP_bot_commands", "{\"command\":\"auto_off\",\"target\":\"Node2\",\"source\":\"Node1\"}");
  }
  else if (key == '6') {
    m1_in_subsys_menu = true;
    m1_selected_subsys = 0;
    tft.fillScreen(ST77XX_BLACK);
  }
  render_mode1_manual_control();
}

// ================= [ เมนูโหมด 2: Servo Radar Override UI (0 - 180 DEG) ] =================
void render_mode2_radar_override() {
  draw_menu_header("MODE 2: RADAR 180 DEG", ST77XX_MAGENTA);

  // แก้ไขบัคตัวหนังสือซ้อนทับ: เคลียร์พื้นที่ด้านล่างหัวเรื่องเมื่อสถานะโหมดเปลี่ยน
  extern bool auto_radar_servo;
  bool is_auto_sweeping = (system_online && !emergency_active && auto_radar_servo);
  static int last_rendered_mode = -1;
  static bool last_is_auto_sweeping = false;
  if (current_menu_mode != last_rendered_mode || is_auto_sweeping != last_is_auto_sweeping) {
    tft.fillRect(0, 46, 320, 194, ST77XX_BLACK);
    last_rendered_mode = current_menu_mode;
    last_is_auto_sweeping = is_auto_sweeping;
  }
  
  extern int radar_current_angle;
  int display_angle = is_auto_sweeping ? radar_current_angle : m2_target_angle;
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 55);
  tft.print("Current: ");
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.print(display_angle);
  tft.print(" deg   ");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 85);
  tft.print("Status:  ");
  if (is_auto_sweeping) {
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.print("[AUTO SWEEP] ");
  } else {
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.print("[MANUAL HOLD]");
  }

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 115);
  tft.print("Type:    ");
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  if (m2_input_buffer.length() > 0) {
    tft.print(m2_input_buffer);
    tft.print(" deg   ");
  } else {
    tft.print("___     ");
  }
  
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.setCursor(10, 145);
  tft.print("[0-9] 0-180 deg  | [#]/[A] Confirm  ");
  tft.setCursor(10, 165);
  tft.print("[B] Backspace    | [*] Back to Home ");
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(10, 185);
  tft.print("[C] Jog -15 deg  | [D] Jog +15 deg  ");
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(10, 205);
  tft.print("Manual keypad override precision 100%");
}

void handle_keypad_mode2(char key) {
  if (!system_online || emergency_active) {
    beep_buzzer(200);
    return;
  }
  extern int radar_current_angle;
  extern bool auto_radar_servo;

  // 1. ป้อนค่าตัวเลขมุม 0-180 องศาอิสระ (0-9 สำหรับกรอกค่าตัวเลขลงบัฟเฟอร์เท่านั้น)
  if (key >= '0' && key <= '9') {
    if (m2_input_buffer.length() < 3) m2_input_buffer += key;
  }
  // 2. ยืนยันค่าย้ายตำแหน่งเซอร์โวมอเตอร์ (รองรับทั้ง # และ A)
  else if (key == '#' || key == 'A') {
    if (m2_input_buffer.length() > 0) {
      int entered_angle = m2_input_buffer.toInt();
      if (entered_angle < 0) entered_angle = 0;
      if (entered_angle > 180) entered_angle = 180;
      auto_radar_servo = false; // ปลด auto sweep เข้าสู่ MANUAL HOLD ทันที
      m2_target_angle = entered_angle;
      radarServo.write(m2_target_angle); // หมุนตามองศาอิสระ 0-180 ทันที
      radar_current_angle = m2_target_angle;
      m2_input_buffer = "";
    }
  }
  // 3. ปุ่มเคลียร์/ลบบัฟเฟอร์ (Backspace / Clear)
  else if (key == 'B') {
    if (m2_input_buffer.length() > 0) {
      m2_input_buffer.remove(m2_input_buffer.length() - 1);
    }
  }
  // 4. ปุ่มตัวอักษร C สำหรับหมุนทวนเข็ม (CCW -15 องศา)
  else if (key == 'C') {
    auto_radar_servo = false; // ปลด auto sweep เข้าสู่ MANUAL HOLD ทันที
    m2_input_buffer = "";
    m2_target_angle -= 15;
    if (m2_target_angle < 0) m2_target_angle = 0;
    radarServo.write(m2_target_angle);
    radar_current_angle = m2_target_angle;
  }
  // 5. ปุ่มตัวอักษร D สำหรับหมุนตามเข็ม (CW +15 องศา)
  else if (key == 'D') {
    auto_radar_servo = false; // ปลด auto sweep เข้าสู่ MANUAL HOLD ทันที
    m2_input_buffer = "";
    m2_target_angle += 15;
    if (m2_target_angle > 180) m2_target_angle = 180;
    radarServo.write(m2_target_angle);
    radar_current_angle = m2_target_angle;
  }
}

// ================= [ ระบบศูนย์กลางสลับหน้าต่างเมนู (Menu Core Router) ] =================
void process_menu_navigation(char key) {
  // Mode 1: Subsystem menu exit handling prior to global '*'
  if (current_menu_mode == 1 && m1_in_subsys_menu && key == '*') {
    m1_in_subsys_menu = false;
    tft.fillScreen(ST77XX_BLACK);
    return;
  }

  if (key == '*') {
    current_menu_mode = 0;
    m2_input_buffer = "";
    suppress_builtin_led(); // ดับไฟ Built-in RGB LED บนบอร์ด ESP32-S3
    tft.fillScreen(ST77XX_BLACK);
    return;
  }
  
  if (current_menu_mode == 0) {
    if (key >= '1' && key <= '7') {
      current_menu_mode = key - '0';
      if (current_menu_mode == 4) {
        extern int m4_auth_stage;
        extern String m4_crypto_buffer;
        m4_auth_stage = 0;
        m4_crypto_buffer = "";
      }
      tft.fillScreen(ST77XX_BLACK);
      return;
    }
  }
  
  switch (current_menu_mode) {
    case 1: handle_keypad_mode1(key); break;
    case 2: handle_keypad_mode2(key); break;
    case 3: handle_keypad_mode3(key); break;
    case 4: handle_keypad_mode4(key); break;
    case 5: handle_keypad_mode5(key); break;
    case 6: handle_keypad_mode6(key); break;
    case 7: handle_keypad_mode7(key); break;
  }
}

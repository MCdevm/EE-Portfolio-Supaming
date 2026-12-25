/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 8: ระบบเรดาร์ Ultrasonic, ลอจิกปลดล็อกสิทธิ์ RFID/Passcode, Unified Screen State Machine และลูปการทำงานหลัก
 */

extern bool standby_screen_needs_clear;
extern bool force_tft_state_redraw;
extern bool reset_ready_banner_active;
extern unsigned long emergency_reset_cooldown_until;
extern bool env_pir_status;
extern void clear_factory_emergency();
void update_tft_display_state_machine();

// ================= [ ฟังก์ชันย่อยสำหรับอ่านค่าระยะทางจากเซนเซอร์ Ultrasonic ] =================
float read_ultrasonic_distance() {
  digitalWrite(ULTRA_TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(ULTRA_TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(ULTRA_TRIG_PIN, LOW);
  
  long duration = pulseIn(ULTRA_ECHO_PIN, HIGH, 25000); // Timeout 25ms ป้องกันลูปค้าง
  if (duration == 0) return 999.0;                     // หากตรวจจับพลาดให้ส่งค่าระยะปลอดภัย
  return (duration * 0.0343) / 2.0;                    // คำนวณแปลงค่าจากเวลาเป็นเซนติเมตร
}

// ================= [ ฟังก์ชันวาดหน้าจอแจ้งเตือนผู้บุกรุกพร้อมแสดงค่ารหัสผ่าน ] =================
void draw_intruder_alert_screen(const char* prompt_msg = NULL, bool full_redraw = true) {
  if (full_redraw) {
    tft.fillScreen(ST77XX_RED);
    tft.setCursor(10, 40);
    tft.setTextColor(ST77XX_WHITE, ST77XX_RED);
    tft.setTextSize(2);
    tft.println("[!] INTRUDER ALERT!");
    tft.setTextSize(1);
    tft.setCursor(10, 80);
    tft.println("Radar halted at angle: " + String(radar_current_angle) + " deg   ");
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_YELLOW, ST77XX_RED);
    tft.setCursor(10, 195);
    tft.println("Press [#]/[A] Unlock | [D] Del | [*] Clr");
  } else {
    // การวาดเฉพาะจุด: ลบเฉพาะพื้นที่ข้อความแจ้งเตือนและช่องกรอกรหัสดอกจัน ไม่กะพริบจอทั้งแผ่น
    tft.fillRect(10, 110, 260, 75, ST77XX_RED);
  }
  
  tft.setCursor(10, 115);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_YELLOW, ST77XX_RED);
  if (prompt_msg != NULL) {
    tft.println(prompt_msg);
  } else {
    tft.println("Scan RFID Card or enter Master PIN:     ");
  }
  
  tft.setCursor(10, 145);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE, ST77XX_RED);
  String stars = "";
  for (int i = 0; i < keypad_buffer.length(); i++) {
    stars += "*";
  }
  tft.print(stars.length() > 0 ? stars : "____");
  tft.print("        ");
}

// ================= [ ระบบเรดาร์รักษาความปลอดภัย HC-SR04 ทำงานทุกโหมดเมื่อระบบออนไลน์ ] =================
float last_measured_distance = 999.0;

void process_security_radar() {
  static int radar_consecutive_hits = 0;
  static unsigned long last_ultra_check_time = 0;

  // กฎเหล็ก: ระบบเรดาร์จะทำงานเฉพาะตอนที่ระบบออนไลน์, ไม่ติดสถานะ Emergency, และไม่ใช่ขณะฉายจอแสดงความยินดี 15 วินาที
  if (!system_online || emergency_active || access_granted_state) {
    radar_consecutive_hits = 0;
    if (!system_online) {
      radarServo.write(0); // พับเซอร์โวเรดาร์ SG90 กลับตำแหน่ง 0 องศา หยุดสนิท 100%
      radar_current_angle = 0;
      last_measured_distance = 999.0;
    }
    return;
  }

  unsigned long current_time = millis();

  // 1. กรณีที่ระบบตรวจเจอผู้บุกรุกเข้าใกล้คลังสินค้า (< 12 cm): ล็อกเซอร์โวและส่งเสียงเตือนทุก 5 วินาทีโดยไม่วาดหน้าจอซ้ำ
  if (radar_alert_triggered) {
    if (current_time - last_radar_buzzer_time >= 5000) {
      last_radar_buzzer_time = current_time;
      beep_buzzer(150);
    }
    return;
  }

  // 2. การกวาดเซอร์โวมอเตอร์ 0° - 180° อัตโนมัติ (ทำงานในโหมด Auto เมื่อเปิด auto_radar_servo และไม่ได้อยู่ในหน้าโหมด 2)
  extern bool auto_radar_servo;
  extern String m2_input_buffer;
  if (system_online && !emergency_active && auto_radar_servo && (m2_input_buffer.length() == 0)) {
    if (current_time - last_radar_scan_time >= 1500) {
      last_radar_scan_time = current_time;

      if (radar_moving_forward) {
        radar_current_angle += 30;
        if (radar_current_angle >= 180) {
          radar_current_angle = 180;
          radar_moving_forward = false;
        }
      } else {
        radar_current_angle -= 30;
        if (radar_current_angle <= 0) {
          radar_current_angle = 0;
          radar_moving_forward = true;
        }
      }
      radarServo.write(radar_current_angle);
    }
  }

  // 3. อ่านค่าระยะทาง HC-SR04 ทุกๆ 250ms ตลอดเวลาที่ระบบออนไลน์ (ทั้งโหมดเปิดเครื่องครั้งแรก Manual, โหมด Auto และโหมด Lock)
  if (current_time - last_ultra_check_time >= 250) {
    last_ultra_check_time = current_time;
    float current_distance = read_ultrasonic_distance();
    last_measured_distance = current_distance;

    if (current_distance < radar_critical_distance && current_distance > 0.1) {
      radar_consecutive_hits++;
      // กรองสัญญาณรบกวน: ต้องตรวจพบวัตถุในระยะ < 12 cm ติดต่อกัน 2 ครั้ง (ภายใน 0.5 วินาที)
      if (radar_consecutive_hits >= 2) {
        radar_consecutive_hits = 0;
        radar_alert_triggered = true;
        keypad_buffer = "";
        last_radar_buzzer_time = current_time;
        force_tft_state_redraw = true;
        beep_buzzer(1500);

        // แจ้ง Node 3 ให้ขึ้น !INTRUDER ALERT! บนจอ LCD ทันที
        Serial.println("PRS:1");

        // แจ้งเตือนไปยัง Node-RED และระบบ Log
        client.publish("SMP_bot_commands", 
          ("{\"command\":\"radar_alert\",\"intruder\":true,\"dist\":" + String((int)current_distance) + 
           ",\"angle\":" + String(radar_current_angle) + ",\"target\":\"all\",\"source\":\"Node1\"}").c_str());
        client.publish("SMP_serial_logs", ("[SECURITY ALERT] HC-SR04 Radar detected intruder at angle: " + String(radar_current_angle) + " deg, dist: " + String((int)current_distance) + " cm").c_str());

        update_tft_display_state_machine();
      }
    } else {
      radar_consecutive_hits = 0;
    }
  }
}

// ================= [ ฟังก์ชันวนลูปจัดส่งพารามิเตอร์ข้ามสาย Serial Link ไปหา Node 3 ] =================
void send_telemetry_to_node3() {
  static unsigned long last_serial_transmit = 0;
  if (millis() - last_serial_transmit >= 2000) {
    last_serial_transmit = millis();
    
    if (emergency_active) {
      Serial.println("EMG:1");
      extern char emergency_reason[16];
      if (strcmp(emergency_reason, "FLAME") == 0 || strcmp(emergency_reason, "flame") == 0) {
        Serial.println("ALM:FIRE");
      } else if (strcmp(emergency_reason, "GAS") == 0 || strcmp(emergency_reason, "gas") == 0) {
        Serial.println("ALM:GAS");
      } else {
        Serial.println("ALM:MANUAL");
      }
      return;
    }

    static bool node3_standby_notified = false;
    if (!system_online) {
      if (!node3_standby_notified) {
        Serial.println("STP:0");
        Serial.println("SYS:0");
        node3_standby_notified = true;
      }
      return;
    }
    node3_standby_notified = false;
    
    Serial.print("STK:");
    Serial.println(current_stock_count);
    
    Serial.print("EMG:");
    Serial.println(emergency_active ? "1" : "0");
    
    Serial.print("LCK:");
    Serial.println(warehouse_locked ? "1" : "0");

    Serial.print("SYS:");
    Serial.println(system_online ? "1" : "0");

    Serial.print("PRS:");
    Serial.println((radar_alert_triggered || motion_alert_active) ? "1" : "0");

    if (strcmp(ntp_time_str, "--:--:--") != 0) {
      char time_buf[6];
      strncpy(time_buf, ntp_time_str, 5);
      time_buf[5] = '\0';
      Serial.print("TIM:");
      Serial.println(time_buf);
    }

    // ส่งคำสั่งแจ้งเตือนสภาพแวดล้อมเพิ่มเติมไปยัง Node 3
    if (env_temperature > cfg_temp_fan_on && env_temperature > 0.1) {
      Serial.println("ALR:OVH");
    } else if (env_humidity > 75.0) {
      Serial.println("ALR:HUM");
    } else if (env_soil_raw > cfg_soil_pump_on && env_soil_raw > 100) {
      Serial.println("ALR:SOIL");
    } else if (env_rain_raw < 1500) {
      Serial.println("ALR:RAIN");
    } else {
      Serial.println("ALR:NONE");
    }
  }
}

// ================= [ ฟังก์ชันส่งแพ็กเกจสถานะ Standby ของ Node 1 แจ้งปิดระบบเพียง 1 ครั้งเดียว ] =================
void send_node1_standby_packet() {
  if (!client.connected()) return;
  extern bool auto_fan_temp;
  extern bool auto_pump_soil;
  extern bool auto_radar_servo;
  extern bool auto_flame_sentinel;
  extern bool auto_mq_gas_sentinel;
  extern bool auto_pir_lighting;
  JsonDocument safety_doc;
  safety_doc["node"]        = "Node1_Safety";
  safety_doc["mq2_raw"]     = analogRead(MQ2_PIN);
  safety_doc["flame"]       = (digitalRead(FLAME_PIN) == LOW);
  safety_doc["radar_angle"] = 0;
  safety_doc["distance"]    = 0.0;
  safety_doc["auto_mode"]   = false;
  safety_doc["sys_online"]  = false;
  safety_doc["auto_fan_temp"]        = auto_fan_temp;
  safety_doc["auto_pump_soil"]       = auto_pump_soil;
  safety_doc["auto_radar_servo"]     = auto_radar_servo;
  safety_doc["auto_flame_sentinel"]  = auto_flame_sentinel;
  safety_doc["auto_mq_gas_sentinel"] = auto_mq_gas_sentinel;
  safety_doc["auto_pir_lighting"]    = auto_pir_lighting;
  safety_doc["intruder_alert"]       = false;
  safety_doc["warehouse_locked"]     = warehouse_locked;
  char safety_buf[512];
  serializeJson(safety_doc, safety_buf);
  client.publish("SMP_status", safety_buf);
}

// ================= [ ฟังก์ชันส่งค่า Telemetry ของ Node 1 ขึ้น MQTT ] =================
void publish_node1_telemetry() {
  static bool last_node1_online_state = false;
  static bool initial_node1_standby_sent = false;

  if (!system_online) {
    if (last_node1_online_state || (!initial_node1_standby_sent && client.connected())) {
      last_node1_online_state = false;
      initial_node1_standby_sent = true;
      send_node1_standby_packet();
    }
    return;
  }

  if (!last_node1_online_state) {
    last_node1_online_state = true;
    initial_node1_standby_sent = true;
  }

  static unsigned long last_node1_telemetry = 0;
  if (millis() - last_node1_telemetry >= 2500) {
    last_node1_telemetry = millis();
    if (!client.connected()) return;
    extern bool auto_fan_temp;
    extern bool auto_pump_soil;
    extern bool auto_radar_servo;
    extern bool auto_flame_sentinel;
    extern bool auto_mq_gas_sentinel;
    extern bool auto_pir_lighting;
    JsonDocument safety_doc;
    safety_doc["node"]        = "Node1_Safety";
    safety_doc["mq2_raw"]     = analogRead(MQ2_PIN);
    safety_doc["flame"]       = (digitalRead(FLAME_PIN) == LOW);
    safety_doc["radar_angle"] = radar_current_angle;
    safety_doc["distance"]    = last_measured_distance;
    safety_doc["auto_mode"]   = auto_mode;
    safety_doc["sys_online"]  = system_online;
    safety_doc["intruder_alert"]       = radar_alert_triggered;
    safety_doc["warehouse_locked"]     = warehouse_locked;
    safety_doc["auto_fan_temp"]        = auto_fan_temp;
    safety_doc["auto_pump_soil"]       = auto_pump_soil;
    safety_doc["auto_radar_servo"]     = auto_radar_servo;
    safety_doc["auto_flame_sentinel"]  = auto_flame_sentinel;
    safety_doc["auto_mq_gas_sentinel"] = auto_mq_gas_sentinel;
    safety_doc["auto_pir_lighting"]    = auto_pir_lighting;
    char safety_buf[512];
    serializeJson(safety_doc, safety_buf);
    client.publish("SMP_status", safety_buf);
  }
}

// ================= [ Unified TFT Screen State Machine (ผู้คุมการวาดหน้าจอเพียงจุดเดียว ไร้การทับซ้อน 100%) ] =================
enum ScreenPriorityState {
  SCREEN_STATE_NONE         = 0,
  SCREEN_STATE_EMERGENCY    = 1,
  SCREEN_STATE_STANDBY      = 2,
  SCREEN_STATE_INTRUDER_PIN = 3,
  SCREEN_STATE_WELCOME      = 4,
  SCREEN_STATE_MENU         = 5
};

void update_tft_display_state_machine() {
  static int last_screen_state = SCREEN_STATE_NONE;
  static int last_menu_mode    = -1;
  static bool last_subsys_menu = false;
  static int last_m4_stage     = -1;
  static int last_m5_sub       = -1;
  static int last_m6_view      = -1;

  // ตรวจสอบกรณีหน้าจอต้อนรับครบ 15 วินาที ให้ปลดล็อกกลับสู่เมนูหลักก่อนคำนวณสถานะ
  if (access_granted_state && (millis() - welcome_timer >= 15000)) {
    access_granted_state = false;
    force_tft_state_redraw = true;
  }

  // จัดลำดับความสำคัญสูงสุด 5 ระดับ
  int target_state = SCREEN_STATE_MENU;
  if (emergency_active) {
    target_state = SCREEN_STATE_EMERGENCY;
  } else if (!system_online) {
    target_state = SCREEN_STATE_STANDBY;
  } else if (radar_alert_triggered) {
    target_state = SCREEN_STATE_INTRUDER_PIN;
  } else if (access_granted_state) {
    target_state = SCREEN_STATE_WELCOME;
  } else {
    target_state = SCREEN_STATE_MENU;
  }

  // ---------------- [ PRIORITY 1: SCREEN_EMERGENCY ] ----------------
  if (target_state == SCREEN_STATE_EMERGENCY) {
    set_rgb_led(255, 0, 0);
    if (last_screen_state != SCREEN_STATE_EMERGENCY || force_tft_state_redraw) {
      last_screen_state = SCREEN_STATE_EMERGENCY;
      force_tft_state_redraw = false;
      standby_screen_needs_clear = true;

      tft.fillScreen(ST77XX_RED);
      tft.setTextColor(ST77XX_WHITE, ST77XX_RED);
      tft.setTextSize(3);
      tft.setCursor(10, 35);
      tft.print("! ALARM STOP !");
      tft.setTextSize(2);
      tft.setCursor(15, 75);
      tft.print("FACTORY LOCKOUT ");
      tft.setTextSize(1);
      tft.setCursor(10, 105);
      tft.print("RESET: BTN, KEYPAD [A], OR NODE-RED   ");
    }

    extern char emergency_reason[16];
    tft.setTextColor(ST77XX_WHITE, ST77XX_RED);
    tft.setTextSize(1);
    tft.setCursor(10, 130);
    if (strcmp(emergency_reason, "FLAME") == 0 || strcmp(emergency_reason, "flame") == 0) {
      tft.print("CAUSE: IR FLAME (FIRE DETECTED!)     ");
    } else if (strcmp(emergency_reason, "GAS") == 0 || strcmp(emergency_reason, "gas") == 0) {
      tft.print("CAUSE: MQ-2 GAS LEAK OVER LIMIT!     ");
    } else {
      tft.print("CAUSE: MANUAL E-STOP BUTTON          ");
    }

    int emg_mq2 = analogRead(MQ2_PIN);
    bool emg_flame = (digitalRead(FLAME_PIN) == LOW);
    char mq_buf[42];
    snprintf(mq_buf, sizeof(mq_buf), "Gas MQ2: %-4d (Limit: %-4d)     ", emg_mq2, cfg_mq2_gas_limit);
    tft.setTextColor(ST77XX_YELLOW, ST77XX_RED);
    tft.setTextSize(1);
    tft.setCursor(10, 160);
    tft.print(mq_buf);
    tft.setCursor(10, 185);
    tft.print(emg_flame ? "Flame Sensor: FIRE DETECTED!    " : "Flame Sensor: SAFE              ");
    return;
  }

  // ---------------- [ PRIORITY 2: SCREEN_STANDBY ] ----------------
  if (target_state == SCREEN_STATE_STANDBY) {
    set_rgb_led(0, 0, 0);
    if (last_screen_state != SCREEN_STATE_STANDBY || force_tft_state_redraw) {
      last_screen_state = SCREEN_STATE_STANDBY;
      force_tft_state_redraw = false;
      standby_screen_needs_clear = true;
    }
    extern void render_standby_screen();
    render_standby_screen();
    return;
  }

  // ---------------- [ PRIORITY 3: SCREEN_INTRUDER_PIN ] ----------------
  if (target_state == SCREEN_STATE_INTRUDER_PIN) {
    set_rgb_led(255, 0, 0);
    if (last_screen_state != SCREEN_STATE_INTRUDER_PIN || force_tft_state_redraw) {
      last_screen_state = SCREEN_STATE_INTRUDER_PIN;
      force_tft_state_redraw = false;
      standby_screen_needs_clear = true;
      draw_intruder_alert_screen(NULL, true);
    }
    return;
  }

  // ---------------- [ PRIORITY 4: SCREEN_WELCOME (15 วินาที) ] ----------------
  if (target_state == SCREEN_STATE_WELCOME) {
    set_rgb_led(0, 255, 0);
    if (last_screen_state != SCREEN_STATE_WELCOME || force_tft_state_redraw) {
      last_screen_state = SCREEN_STATE_WELCOME;
      force_tft_state_redraw = false;
      standby_screen_needs_clear = true;

      tft.fillScreen(ST77XX_GREEN);
      tft.setTextColor(ST77XX_BLACK, ST77XX_GREEN);
      tft.setTextSize(3);
      tft.setCursor(60, 70);
      tft.print("WELCOME");
      tft.setTextSize(2);
      tft.setCursor(45, 120);
      tft.print("ACCESS GRANTED");
    }

    int rem_sec = 15 - (int)((millis() - welcome_timer) / 1000);
    if (rem_sec < 0) rem_sec = 0;
    char wc_buf[32];
    snprintf(wc_buf, sizeof(wc_buf), "Radar Resume in: %2d s  ", rem_sec);
    tft.setTextColor(ST77XX_BLACK, ST77XX_GREEN);
    tft.setTextSize(1);
    tft.setCursor(65, 165);
    tft.print(wc_buf);
    return;
  }

  // ---------------- [ PRIORITY 5: SCREEN_MENU (โหมดเมนูปกติ 0 ถึง 7) ] ----------------
  if (env_temperature > 35.0 || env_rain_raw < 1500) {
    set_rgb_led(255, 255, 0);
  } else {
    set_rgb_led(default_rgb_r, default_rgb_g, default_rgb_b);
  }

  extern bool m1_in_subsys_menu;
  extern int m4_auth_stage;
  extern int m5_edit_sub_state;
  extern int m6_view_image_state;

  bool menu_changed = (last_screen_state != SCREEN_STATE_MENU) ||
                      force_tft_state_redraw ||
                      (current_menu_mode != last_menu_mode) ||
                      (current_menu_mode == 1 && m1_in_subsys_menu != last_subsys_menu) ||
                      (current_menu_mode == 4 && m4_auth_stage != last_m4_stage) ||
                      (current_menu_mode == 5 && m5_edit_sub_state != last_m5_sub) ||
                      (current_menu_mode == 6 && m6_view_image_state != last_m6_view);

  if (menu_changed) {
    tft.fillScreen(ST77XX_BLACK);
    last_screen_state      = SCREEN_STATE_MENU;
    last_menu_mode         = current_menu_mode;
    last_subsys_menu       = m1_in_subsys_menu;
    last_m4_stage          = m4_auth_stage;
    last_m5_sub            = m5_edit_sub_state;
    last_m6_view           = m6_view_image_state;
    force_tft_state_redraw = false;
    standby_screen_needs_clear = true;
  }

  switch (current_menu_mode) {
    case 0: render_home_screen(); break;
    case 1: render_mode1_manual_control(); break;
    case 2: render_mode2_radar_override(); break;
    case 3: render_mode3_stepper_control(); break;
    case 4: render_mode4_security_config(); break;
    case 5: render_mode5_threshold_config(); break;
    case 6: render_mode6_alert_log(); break;
    case 7: render_mode7_live_camera(); break;
  }
}

// ================= [ ส่วนการประมวลผลในลูปวงรอบการทำงานหลัก (Main Program Loop) ] =================
void loop() {
  // 0. ดับพินไซเรนเตือนภัยแบบ Non-blocking เมื่อหมดระยะหน่วงเวลา (ยกเว้นกรณีติด Emergency ค้าง)
  if (!emergency_active && buzzer_stop_time > 0 && millis() >= buzzer_stop_time) {
    digitalWrite(BUZZER_PIN, LOW);
    buzzer_stop_time = 0;
  }

  // 0.1 ดักรับคำสั่งย้อนกลับจาก Node 3 ผ่านสาย Serial (เช่น BEEP:300) แบบ Non-blocking
  static String node3_rx_buffer = "";
  while (Serial.available() > 0) {
    char c = (char)Serial.read();
    if (c == '\n') {
      node3_rx_buffer.trim();
      if (node3_rx_buffer.startsWith("BEEP:") && system_online && !emergency_active) {
        int dur = node3_rx_buffer.substring(5).toInt();
        if (dur <= 0) dur = 200;
        beep_buzzer(dur);
      }
      node3_rx_buffer = "";
    } else if (c != '\r') {
      if (node3_rx_buffer.length() < 32) {
        node3_rx_buffer += c;
      }
    }
  }

  // 1. ตรวจสอบสถานะการเชื่อมต่อ MQTT Broker (Non-blocking)
  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) {
      reconnect();
    } else {
      client.loop();
    }
  } else {
    static unsigned long last_wifi_reconnect = 0;
    if (millis() - last_wifi_reconnect >= 10000) {
      last_wifi_reconnect = millis();
      wifiMulti.run();
    }
  }

  // 1.1 ส่งข้อมูล Telemetry เซนเซอร์ของ Node 1 ขึ้น MQTT
  publish_node1_telemetry();

  // 2. รันประมวลผลแผงปุ่มกดนิรภัย 4 ปุ่มระดับโรงงานตลอดเวลา
  process_industrial_buttons();

  // 3. กฎความปลอดภัยวิกฤต: ตรวจจับสัญญาณ Flame / แก๊สรั่ว MQ-2 (กรองสัญญาณรบกวน 2 ครั้งติดกัน + Grace Cooldown 10 วินาทีหลังกด Reset)
  extern bool auto_flame_sentinel;
  extern bool auto_mq_gas_sentinel;
  bool in_reset_cooldown = (millis() < emergency_reset_cooldown_until);

  static unsigned long last_hazard_sample_time = 0;
  static int flame_consecutive_hits = 0;
  static int gas_consecutive_hits   = 0;

  if (in_reset_cooldown || millis() <= 5000) {
    flame_consecutive_hits = 0;
    gas_consecutive_hits   = 0;
  } else if (millis() - last_hazard_sample_time >= 30) {
    last_hazard_sample_time = millis();
    int current_mq2_raw = analogRead(MQ2_PIN);

    if (auto_flame_sentinel && (digitalRead(FLAME_PIN) == LOW)) {
      flame_consecutive_hits++;
    } else {
      flame_consecutive_hits = 0;
    }

    if (auto_mq_gas_sentinel && (millis() > 15000) && (current_mq2_raw > cfg_mq2_gas_limit)) {
      gas_consecutive_hits++;
    } else {
      gas_consecutive_hits = 0;
    }

    bool trigger_flame = (flame_consecutive_hits >= 2);
    bool trigger_gas   = (gas_consecutive_hits >= 2);

    if (trigger_flame || trigger_gas) {
      flame_consecutive_hits = 0;
      gas_consecutive_hits   = 0;
      if (!emergency_active) {
        if (trigger_flame) {
          trigger_factory_emergency("FLAME");
        } else if (trigger_gas) {
          trigger_factory_emergency("GAS");
        }
      }
    }
  }

  // 🛑 หากอยู่ในสถานะ Emergency ให้รีเฟรชเฉพาะค่าเซนเซอร์บนหน้าจอแดงทุก 400ms และบล็อกปุ่ม/เรดาร์ด้านล่างทั้งหมด
  if (emergency_active) {
    static unsigned long last_emg_refresh = 0;
    if (millis() - last_emg_refresh >= 400) {
      last_emg_refresh = millis();
      update_tft_display_state_machine();
    }
    send_telemetry_to_node3();
    return;
  }

  // 4. ดักจับและประมวลผลการแตะบัตรคีย์การ์ด RFID RC522 เพื่อปลดล็อกสิทธิ์ระบบ
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String scanned_uid = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      scanned_uid += (rfid.uid.uidByte[i] < 0x10 ? " 0" : " ");
      scanned_uid += String(rfid.uid.uidByte[i], HEX);
    }
    scanned_uid.toUpperCase();
    scanned_uid = scanned_uid.substring(1);

    if (scanned_uid == allowed_rfid_uid) {
      if (radar_alert_triggered || warehouse_locked) {
        radar_alert_triggered = false;
        warehouse_locked = false;
        access_granted_state = true;
        welcome_timer = millis();
        current_menu_mode = 0;
        keypad_buffer = "";
        force_tft_state_redraw = true;
        digitalWrite(BUZZER_PIN, LOW);
        buzzer_stop_time = 0;
        client.publish("SMP_bot_commands", "{\"command\":\"radar_cleared\",\"status\":\"unlocked\",\"target\":\"all\",\"source\":\"Node1\"}");
        client.publish("SMP_bot_commands", "{\"command\":\"unlock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
        Serial.println("SYS:1");
        Serial.println("LCK:0");
        Serial.println("PRS:0");
        Serial.println("ALM:CLEAR");
        client.publish("SMP_serial_logs", "[SECURITY] Master RFID Verified: Radar Alert Cleared & Warehouse Unlocked.");
        update_tft_display_state_machine();
      }
    } else {
      beep_buzzer(300);
      client.publish("SMP_serial_logs", ("[SECURITY ACCESS DENIED] Invalid RFID Card: " + scanned_uid).c_str());
    }
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
  }

  // 5. อ่านค่าแป้นพิมพ์ Matrix Keypad 4x4 (รองรับการกด [A] หรือ [#] ปลดล็อกฉุกเฉินได้ทันที)
  char pressed_key = customKeypad.getKey();
  if (pressed_key) {
    if (emergency_active) {
      if (pressed_key == 'A' || pressed_key == '#') {
        clear_factory_emergency();
        return;
      }
    }
    if (system_online) {
    if (radar_alert_triggered) {
      if (pressed_key >= '0' && pressed_key <= '9') {
        if (keypad_buffer.length() < 16) {
          keypad_buffer += pressed_key;
          draw_intruder_alert_screen(NULL, false);
        }
      }
      else if (pressed_key == 'D' || pressed_key == 'B' || pressed_key == 'C') {
        if (keypad_buffer.length() > 0) {
          keypad_buffer.remove(keypad_buffer.length() - 1);
          draw_intruder_alert_screen(NULL, false);
        }
      }
      else if (pressed_key == '*') {
        keypad_buffer = "";
        draw_intruder_alert_screen(NULL, false);
      }
      else if (pressed_key == '#' || pressed_key == 'A') {
        String entered_trimmed = keypad_buffer;
        entered_trimmed.trim();
        String master_trimmed = String(master_password);
        master_trimmed.trim();
        if (entered_trimmed.length() > 0 && (entered_trimmed == master_trimmed)) {
          radar_alert_triggered = false;
          warehouse_locked = false;
          access_granted_state = true;
          welcome_timer = millis();
          current_menu_mode = 0;
          keypad_buffer = "";
          force_tft_state_redraw = true;
          digitalWrite(BUZZER_PIN, LOW);
          buzzer_stop_time = 0;
          client.publish("SMP_bot_commands", "{\"command\":\"radar_cleared\",\"status\":\"unlocked\",\"target\":\"all\",\"source\":\"Node1\"}");
          client.publish("SMP_bot_commands", "{\"command\":\"unlock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          Serial.println("SYS:1");
          Serial.println("LCK:0");
          Serial.println("PRS:0");
          Serial.println("ALM:CLEAR");
          client.publish("SMP_serial_logs", "[SECURITY] Master PIN Verified: Radar Alert Cleared & Warehouse Unlocked.");
          update_tft_display_state_machine();
        } else {
          keypad_buffer = "";
          beep_buzzer(300);
          draw_intruder_alert_screen("[!] WRONG PIN - TRY AGAIN             ", false);
          client.publish("SMP_serial_logs", "[SECURITY] Access Denied: Incorrect PIN on Keypad.");
        }
      }
    } else if (!access_granted_state) {
      process_menu_navigation(pressed_key);
      update_tft_display_state_machine();
    }
    }
  }

  // 6. ระบบสแกนเรดาร์ HC-SR04 รอบคลังสินค้าและการส่งข้อมูลไปหา Node 3
  process_security_radar();
  send_telemetry_to_node3();

  // 7. ตรวจจับขอบขาขึ้นแยกแต่ละเหตุการณ์แจ้งเตือน (Individual Rising-Edge Alert Detection) เพื่อสลับไปหน้า Mode 6
  static bool prev_overheat_alert = false;
  static bool prev_humidity_alert = false;
  static bool prev_soil_alert     = false;
  static bool prev_rain_alert     = false;
  static bool prev_night_intrusion = false;
  static bool prev_camera_person   = false;

  bool cur_overheat_alert  = (env_temperature > cfg_temp_fan_on);
  bool cur_humidity_alert  = (env_humidity > 75.0);
  bool cur_soil_alert      = (env_soil_raw > cfg_soil_pump_on && env_soil_raw < 4095);
  bool cur_rain_alert      = (env_rain_raw < 1500);
  bool cur_night_intrusion = (warehouse_locked && node2_motion_alert);
  bool cur_camera_person   = camera_person_alert;

  if (!system_online || radar_alert_triggered || access_granted_state) {
    // ซิงค์สถานะฐานขณะอยู่ใน Standby เพื่อไม่ให้กระโดดเข้าหน้า 6 ทันทีตอนกดเปิดเครื่อง
    prev_overheat_alert  = cur_overheat_alert;
    prev_humidity_alert  = cur_humidity_alert;
    prev_soil_alert      = cur_soil_alert;
    prev_rain_alert      = cur_rain_alert;
    prev_night_intrusion = cur_night_intrusion;
    prev_camera_person   = cur_camera_person;
  } else {
    bool new_alert_edge = (cur_overheat_alert && !prev_overheat_alert) ||
                          (cur_humidity_alert && !prev_humidity_alert) ||
                          (cur_soil_alert && !prev_soil_alert) ||
                          (cur_rain_alert && !prev_rain_alert) ||
                          (cur_night_intrusion && !prev_night_intrusion) ||
                          (cur_camera_person && !prev_camera_person);
    if (new_alert_edge && current_menu_mode != 6) {
      extern int m6_view_image_state;
      m6_view_image_state = 0;
      current_menu_mode = 6;
      force_tft_state_redraw = true;
    }
    prev_overheat_alert  = cur_overheat_alert;
    prev_humidity_alert  = cur_humidity_alert;
    prev_soil_alert      = cur_soil_alert;
    prev_rain_alert      = cur_rain_alert;
    prev_night_intrusion = cur_night_intrusion;
    prev_camera_person   = cur_camera_person;
  }

  // 8. รีเฟรชหน้าจอผ่าน Unified TFT State Machine ทุกๆ 400ms
  static unsigned long last_screen_refresh = 0;
  if (millis() - last_screen_refresh >= 400) {
    last_screen_refresh = millis();
    update_tft_display_state_machine();
  }
}

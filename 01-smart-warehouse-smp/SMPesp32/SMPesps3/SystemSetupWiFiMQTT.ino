/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 2: ฮาร์ดแวร์อินิท (Setup), ระบบสื่อสารเครือข่าย และลอจิกรับคำสั่งจาก LINE / Node-RED ข้ามโหนด
 */

// ================= [ ฟังก์ชันย่อยควบคุมแม่สีหลอดไฟ RGB LED ] =================
void set_rgb_led(int r, int g, int b) {
  analogWrite(RGB_LED_R, r);
  analogWrite(RGB_LED_G, g);
  analogWrite(RGB_LED_B, b);
}

// ================= [ ฟังก์ชันจัดตั้งและเชื่อมต่อเครือข่าย Wi-Fi ] =================
void setup_wifi() {
  Serial.println("📶 [WIFI] Starting WiFi Connection...");
  
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_17dBm); // ปรับลดทรานเชียนท์กระแสกระชาก
  
  // ลงทะเบียนไวไฟทั้งหมด (Hotspot หลัก, พอตเก็ตไวไฟ, และเน็ตสำรอง)
  wifiMulti.addAP("YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD");
  // wifiMulti.addAP("YOUR_BACKUP_WIFI_SSID", "YOUR_BACKUP_WIFI_PASSWORD");
  
  // เรียกใช้ครั้งแรกเพื่อเริ่มต้นการแสกนและเชื่อมต่อ
  Serial.println("📶 [WIFI] Initiating WiFiMulti connection...");
  wifiMulti.run();
  
  // ให้โอกาสเชื่อมต่อสั้นๆ 5 วินาทีระหว่างบูตเครื่อง (Graceful Non-blocking Timeout)
  int connection_timeout = 0;
  while (WiFi.status() != WL_CONNECTED && connection_timeout < 10) {
    delay(500);
    Serial.print(".");
    connection_timeout++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ [WIFI] Connected Successfully!");
    Serial.print("📌 [WIFI] IP Address: ");
    Serial.println(WiFi.localIP());
    tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
    tft.setCursor(20, 165);
    tft.print("Wi-Fi: Connected");
  } else {
    Serial.println("\n[i] [WIFI] Continuing in background...");
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.setCursor(20, 165);
    tft.println("Wi-Fi: Offline (BG Scan)");
  }
}

// ================= [ ฟังก์ชันรับแพ็กเกจ JSON ดักจับข้อมูลและคุมแบบ Override ] =================
void callback(char* topic, byte* payload, unsigned int length) {
  // 0. ดักรับรูปภาพสดแบบไบนารี RGB565 จากกล้อง AI (38,400 bytes) ก่อนรัน JSON Parser
  if (strcmp(topic, "SMP_tft_image") == 0) {
    if (length == 38400) {
      extern uint16_t last_captured_image[19200];
      extern bool has_captured_image;
      extern bool m7_waiting_snapshot;
      memcpy(last_captured_image, payload, 38400);
      has_captured_image = true;
      m7_waiting_snapshot = false;
      
      // วาดภาพขึ้นจอทันทีหากเปิดหน้าโหมด 7 (Live Camera Snapshot) หรือโหมด 6 (AI Evidence Preview)
      if (current_menu_mode == 7) {
        tft.drawRGBBitmap(110, 55, last_captured_image, 160, 120);
        // อัปเดตกล่องสถานะ ACTION STATE ด้านซ้ายกลับเป็น READY ทันที
        tft.fillRect(10, 120, 95, 50, ST77XX_BLACK);
        tft.setCursor(10, 120);
        tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
        tft.println("READY");
        tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
        tft.setCursor(10, 140);
        tft.println("Press [A] to");
        tft.setCursor(10, 155);
        tft.println("Get Frame");
      }
      else if (current_menu_mode == 6) {
        extern int m6_view_image_state;
        if (m6_view_image_state == 1) {
          tft.drawRGBBitmap(40, 60, last_captured_image, 160, 120);
        }
      }
    }
    return; // จบการทำงานของแพ็กเกจภาพทันทีเพื่อไม่ให้วิ่งเข้าสู่ JSON Deserializer
  }

  String message = "";
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, message);
  if (error) return;

  // 1. ถอดห่อข้อมูลสภาวะแวดล้อมสิ่งแวดล้อมที่แชร์มาจาก Node 2 (Wireless Telemetry)
  if (strcmp(topic, "SMP_status") == 0) {
    if (doc.containsKey("node") && strcmp(doc["node"], "Node2_Environment") == 0) {
      if (doc.containsKey("temperature")) {
        float t = doc["temperature"];
        if (t > 0.0) env_temperature = t;
      }
      if (doc.containsKey("humidity")) {
        float h = doc["humidity"];
        if (h > 0.0) env_humidity = h;
      }
      if (doc.containsKey("rain_raw"))    env_rain_raw = doc["rain_raw"];
      if (doc.containsKey("soil_raw"))    env_soil_raw = doc["soil_raw"];
      if (doc.containsKey("light_raw"))   env_light_raw = doc["light_raw"];
      else if (doc.containsKey("ldr"))    env_light_raw = doc["ldr"];
      if (doc.containsKey("pir"))         env_pir_status = doc["pir"].as<bool>();
      if (doc.containsKey("motion_alert")) {
        node2_motion_alert = doc["motion_alert"];
        motion_alert_active = node2_motion_alert || camera_person_alert;
        if (node2_motion_alert && warehouse_locked && !radar_alert_triggered && system_online && !emergency_active) {
          radar_alert_triggered = true;
          keypad_buffer = "";
          last_radar_buzzer_time = millis();
          force_tft_state_redraw = true;
          beep_buzzer(1500);
          Serial.println("PRS:1");
          update_tft_display_state_machine();
          client.publish("SMP_bot_commands", "{\"command\":\"radar_alert\",\"intruder\":true,\"target\":\"all\",\"source\":\"Node1\",\"reason\":\"pir_telemetry\"}");
        }
      }
      if (doc.containsKey("pump_status")) m1_pump_status = doc["pump_status"].as<bool>();
      if (doc.containsKey("fan_status"))  m1_fan_status  = doc["fan_status"].as<bool>();
      if (doc.containsKey("led_status"))  m1_led_status  = doc["led_status"].as<bool>();

      // Auto-sync Node 2 if it booted later or missed a state transition from Node 1 (The Boss)
      if (doc.containsKey("sys_enabled")) {
        bool node2_sys_en = doc["sys_enabled"].as<bool>();
        static unsigned long last_node2_sync_time = 0;
        if (millis() - last_node2_sync_time >= 4000) {
          if (emergency_active && node2_sys_en) {
            last_node2_sync_time = millis();
            client.publish("SMP_bot_commands", "{\"command\":\"emergency_shutdown\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          } else if (!emergency_active && (node2_sys_en != system_online)) {
            last_node2_sync_time = millis();
            if (system_online) {
              client.publish("SMP_bot_commands", "{\"command\":\"sys_on\",\"target\":\"Node2\",\"source\":\"Node1\"}");
            } else {
              client.publish("SMP_bot_commands", "{\"command\":\"sys_off\",\"target\":\"Node2\",\"source\":\"Node1\"}");
            }
          }
        }
      }

      // Forward environmental data to Node 3 via Serial link as integer
      Serial.print("ENV:");
      Serial.print((int)env_temperature);
      Serial.print(",");
      Serial.println((int)env_humidity);

      // Forward PIR / Radar intruder alert to Node 3
      if (radar_alert_triggered || (warehouse_locked && (node2_motion_alert || camera_person_alert))) {
        Serial.println("PRS:1");
      } else if (!radar_alert_triggered && !node2_motion_alert && !camera_person_alert) {
        Serial.println("PRS:0");
      }
    }
    
    // [FIX] ดักจับยอดนับขวดน้ำคงคลังและ person_alert จากกล้อง AI (YOLOv8)
    if (doc.containsKey("stock")) {
      JsonObject stock = doc["stock"];
      if (stock.containsKey("bottle")) {
        current_stock_count = stock["bottle"];
      }
      last_camera_packet_time = millis(); // บันทึกสัญญาณกล้อง AI ออนไลน์ล่าสุด
    }
    // [FIX] ดักจับสถานะผู้บุกรุกจากกล้อง AI แล้วอัปเดต motion_alert_active ใน Node 1
    if (doc.containsKey("person_alert")) {
      camera_person_alert = doc["person_alert"];
      motion_alert_active = node2_motion_alert || camera_person_alert;
    }
  }
  

  
  // 2. กฎเหล็กสิทธิ์ควบคุมสูงสุด (User Override Priority #1) ผ่านทาง LINE Bot / Node-RED
  if (strcmp(topic, "SMP_bot_commands") == 0) {
    // 🛑 ป้องกันลูปสะท้อนกลับ (Self-Echo Guard): ข้ามแพ็กเกจที่ Node 1 เป็นผู้ส่งออกเอง
    if (doc.containsKey("source") && !doc["source"].isNull() && strcmp(doc["source"], "Node1") == 0) {
      return;
    }
    if (!doc.containsKey("command") || doc["command"].isNull()) return;
    const char* cmd = doc["command"];
    if (cmd == NULL) return;

    const char* target = doc["target"];
    bool is_for_node1 = (target == NULL) || (strcmp(target, "Node1") == 0) || (strcmp(target, "all") == 0);
    bool is_for_node2_only = (target != NULL) && (strcmp(target, "Node2") == 0);

    extern bool force_tft_state_redraw;
    extern bool reset_ready_banner_active;
    extern void clear_factory_emergency();
    extern void update_tft_display_state_machine();

    // ดักจับสัญญาณการทำ Snapshot จากกล้อง AI สำเร็จ
    if (strcmp(cmd, "snapshot_done") == 0) {
      m7_waiting_snapshot = false;
      force_tft_state_redraw = true;
      update_tft_display_state_machine();
      return;
    }

    // 2.1 ซิงค์สถานะปุ่มแมนนวลที่ส่งไปหา Node 2 เพื่ออัปเดตหน้าจอโหมด 1 ของ Node 1
    if (strcmp(cmd, "pump_on") == 0) {
      m1_pump_status = true;
      if (system_online && !emergency_active && !radar_alert_triggered && current_menu_mode == 1) update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "pump_off") == 0) {
      m1_pump_status = false;
      if (system_online && !emergency_active && !radar_alert_triggered && current_menu_mode == 1) update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "fan_on") == 0) {
      m1_fan_status = true;
      if (system_online && !emergency_active && !radar_alert_triggered && current_menu_mode == 1) update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "fan_off") == 0) {
      m1_fan_status = false;
      if (system_online && !emergency_active && !radar_alert_triggered && current_menu_mode == 1) update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "led_on") == 0) {
      m1_led_status = true;
      if (system_online && !emergency_active && !radar_alert_triggered && current_menu_mode == 1) update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "led_off") == 0) {
      m1_led_status = false;
      if (system_online && !emergency_active && !radar_alert_triggered && current_menu_mode == 1) update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "lock_warehouse") == 0) {
      warehouse_locked = true;
      Serial.println("LCK:1");
      force_tft_state_redraw = true;
      update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "unlock_warehouse") == 0) {
      warehouse_locked = false;
      if (is_for_node1) {
        radar_alert_triggered = false;
        access_granted_state = true;
        welcome_timer = millis();
        motion_alert_active = false;
        node2_motion_alert = false;
        camera_person_alert = false;
        keypad_buffer = "";
        current_menu_mode = 0;
        digitalWrite(BUZZER_PIN, LOW);
        buzzer_stop_time = 0;
      }
      Serial.println("LCK:0");
      Serial.println("PRS:0");
      Serial.println("ALM:CLEAR");
      force_tft_state_redraw = true;
      update_tft_display_state_machine();
    }
    else if (strcmp(cmd, "set_temp_limit") == 0) {
      if (doc.containsKey("value")) {
        cfg_temp_fan_on = doc["value"].as<float>();
        force_tft_state_redraw = true;
        if (current_menu_mode == 5) update_tft_display_state_machine();
      }
    }
    else if (strcmp(cmd, "set_soil_limit") == 0) {
      if (doc.containsKey("value")) {
        cfg_soil_pump_on = doc["value"].as<int>();
        force_tft_state_redraw = true;
        if (current_menu_mode == 5) update_tft_display_state_machine();
      }
    }

    // 🛑 ป้องกันลูปสะท้อนกลับ (Infinite Self-Echo Loop): หากคำสั่งระบุ target == "Node2" เท่านั้น ให้จบตรงนี้ทันที
    if (is_for_node2_only) {
      return;
    }

    if (is_for_node1) {
      // คำสั่งคุมโหมดการทำงานข้ามระบบโดยตรง
      if (strcmp(cmd, "auto_on") == 0) {
        if (!system_online || emergency_active) {
          client.publish("SMP_serial_logs", "[LOCKED] Cannot enable Auto Mode: System is OFF or in Emergency.");
          return;
        }
        auto_mode = true;
        force_tft_state_redraw = true;
        update_tft_display_state_machine();
      }
      else if (strcmp(cmd, "auto_off") == 0) {
        auto_mode = false;
        force_tft_state_redraw = true;
        update_tft_display_state_machine();
      }
      else if (strcmp(cmd, "sys_on") == 0) {
        if (emergency_active) {
          client.publish("SMP_serial_logs", "[LOCKED] Cannot turn System ON while Emergency is active! Please RESET first.");
          return;
        }
        system_online = true;
        reset_ready_banner_active = false;
        standby_screen_needs_clear = true;
        force_tft_state_redraw = true;
        current_menu_mode = 0;
        Serial.println("SYS:1");
        update_tft_display_state_machine();
      }
      else if (strcmp(cmd, "sys_off") == 0) {
        system_online = false;
        auto_mode = false;
        radar_alert_triggered = false;
        access_granted_state = false;
        reset_ready_banner_active = false;
        standby_screen_needs_clear = true;
        force_tft_state_redraw = true;
        extern bool m3_motor_running;
        m3_motor_running = false;
        radarServo.write(0); // พับเซอร์โวเรดาร์กลับตำแหน่ง 0 องศา หยุดสนิท 100%
        radar_current_angle = 0;
        set_rgb_led(0, 0, 0); // ปิดไฟ RGB ดับสนิท
        m1_pump_status = false;
        m1_fan_status = false;
        m1_led_status = false;
        Serial.println("STP:0"); // สั่งดับสเต็ปเปอร์มอเตอร์สายพาน Node 3 ทันที
        Serial.println("SYS:0"); // แจ้ง Node 3 เข้าสู่สถานะ Standby Offline
        update_tft_display_state_machine();
        client.publish("SMP_serial_logs", "[SYSTEM] Node 1: System is OFF (!system_online). All power actuators shut down 100%.");
      }
      else if (strcmp(cmd, "set_rgb") == 0) {
        if (!system_online) {
          client.publish("SMP_serial_logs", "[LOCKED] Cannot change RGB: System is OFF (!system_online).");
          return;
        }
        if (doc.containsKey("r") && doc.containsKey("g") && doc.containsKey("b")) {
          default_rgb_r = doc["r"].as<int>();
          default_rgb_g = doc["g"].as<int>();
          default_rgb_b = doc["b"].as<int>();
        } else if (doc.containsKey("value")) {
          const char* val = doc["value"];
          if (val[0] == '#') {
            long rgb = strtol(val + 1, NULL, 16);
            default_rgb_r = (rgb >> 16) & 0xFF;
            default_rgb_g = (rgb >> 8) & 0xFF;
            default_rgb_b = rgb & 0xFF;
          } else {
            String color_str = String(val);
            color_str.toUpperCase();
            if (color_str == "GREEN" || color_str.indexOf("GREEN") >= 0) {
              default_rgb_r = 0; default_rgb_g = 255; default_rgb_b = 0;
            } else if (color_str == "BLUE" || color_str.indexOf("BLUE") >= 0) {
              default_rgb_r = 0; default_rgb_g = 0; default_rgb_b = 255;
            } else if (color_str == "CYAN" || color_str.indexOf("CYAN") >= 0) {
              default_rgb_r = 0; default_rgb_g = 255; default_rgb_b = 255;
            } else if (color_str == "MAGENTA" || color_str.indexOf("MAGENTA") >= 0) {
              default_rgb_r = 255; default_rgb_g = 0; default_rgb_b = 255;
            } else if (color_str == "RED" || color_str.indexOf("RED") >= 0 || color_str.indexOf("CRIMSON") >= 0) {
              default_rgb_r = 255; default_rgb_g = 0; default_rgb_b = 0;
            } else if (color_str.indexOf("AMBER") >= 0 || color_str.indexOf("YELLOW") >= 0) {
              default_rgb_r = 255; default_rgb_g = 191; default_rgb_b = 0;
            }
          }
        }
        set_rgb_led(default_rgb_r, default_rgb_g, default_rgb_b);
      }
      else if (strcmp(cmd, "set_servo") == 0 || strcmp(cmd, "set_radar_angle") == 0) {
        if (!system_online || emergency_active) {
          client.publish("SMP_serial_logs", "[LOCKED] Cannot move Servo: System is OFF/EMERGENCY (!system_online). Power cut enforced!");
          return;
        }
        extern int m2_target_angle;
        extern int radar_current_angle;
        extern bool auto_radar_servo;
        auto_radar_servo = false; // ปลด auto sweep เข้าสู่ MANUAL HOLD ทันที
        int ang = doc.containsKey("value") ? doc["value"].as<int>() : (doc.containsKey("angle") ? doc["angle"].as<int>() : 0);
        if (ang < 0) ang = 0;
        if (ang > 180) ang = 180;
        m2_target_angle = ang;
        radarServo.write(m2_target_angle);
        radar_current_angle = m2_target_angle;
        client.publish("SMP_serial_logs", ("[RADAR] Manual Servo Angle Set to: " + String(m2_target_angle) + " deg (MANUAL HOLD)").c_str());
      }
      else if (strcmp(cmd, "set_auto_subsystems") == 0) {
        extern bool auto_fan_temp;
        extern bool auto_pump_soil;
        extern bool auto_radar_servo;
        extern bool auto_flame_sentinel;
        extern bool auto_mq_gas_sentinel;
        extern bool auto_pir_lighting;
        if (doc.containsKey("auto_fan_temp")) auto_fan_temp = doc["auto_fan_temp"];
        if (doc.containsKey("auto_pump_soil")) auto_pump_soil = doc["auto_pump_soil"];
        if (doc.containsKey("auto_radar_servo")) auto_radar_servo = doc["auto_radar_servo"];
        if (doc.containsKey("auto_flame_sentinel")) auto_flame_sentinel = doc["auto_flame_sentinel"];
        if (doc.containsKey("auto_mq_gas_sentinel")) auto_mq_gas_sentinel = doc["auto_mq_gas_sentinel"];
        if (doc.containsKey("auto_pir_lighting")) auto_pir_lighting = doc["auto_pir_lighting"];
        client.publish("SMP_serial_logs", "[CONFIG] Node 1 Auto Subsystems Updated via MQTT.");
      }
      else if (strcmp(cmd, "emergency_shutdown") == 0) {
        if (!emergency_active) {
          const char* reason = doc["reason"] | "manual";
          trigger_factory_emergency(reason);
        }
      }
      else if (strcmp(cmd, "alarm_on") == 0 || strcmp(cmd, "security_alert") == 0) {
        if (system_online && !emergency_active) {
          beep_buzzer(3000);
          node2_motion_alert = true;
          motion_alert_active = true;
          Serial.println("MSG:!! WAREHOUSE SECURITY ALERT !!");
          Serial.println("PRS:1");
          // 🚨 ถ้าล็อกคลังสินค้าอยู่ (warehouse_locked): เข้าสู่ Intruder Lockout ให้กรอกรหัส PIN ทันที!
          if (warehouse_locked && !radar_alert_triggered) {
            radar_alert_triggered = true;
            keypad_buffer = "";
            last_radar_buzzer_time = millis();
            force_tft_state_redraw = true;
            update_tft_display_state_machine();
            client.publish("SMP_bot_commands", "{\"command\":\"radar_alert\",\"intruder\":true,\"target\":\"all\",\"source\":\"Node1\",\"reason\":\"pir_intruder\"}");
          }
        }
      }
      else if (strcmp(cmd, "reset_emergency") == 0 || strcmp(cmd, "emergency_clear") == 0) {
        // ประมวลผลเฉพาะเมื่อติดสถานะ Emergency อยู่ (ป้องกันการสะท้อนลูป MQTT 100%)
        if (emergency_active) {
          clear_factory_emergency();
        }
      }
      else if (strcmp(cmd, "auth_pin") == 0) {
        String entered_pin = "";
        if (doc.containsKey("pin")) entered_pin = doc["pin"].as<String>();
        else if (doc.containsKey("value")) entered_pin = doc["value"].as<String>();
        entered_pin.trim();
        String master_clean = String(master_password);
        master_clean.trim();
        if (entered_pin.length() > 0 && (entered_pin == master_clean)) {
          warehouse_locked = false;
          radar_alert_triggered = false;
          access_granted_state = true;
          welcome_timer = millis();
          digitalWrite(BUZZER_PIN, LOW);
          buzzer_stop_time = 0;
          motion_alert_active = false;
          node2_motion_alert = false;
          camera_person_alert = false;
          keypad_buffer = "";
          current_menu_mode = 0;
          force_tft_state_redraw = true;
          set_rgb_led(0, 255, 0);
          Serial.println("SYS:1");
          Serial.println("LCK:0");
          Serial.println("MSG:WAREHOUSE UNLOCKED");
          Serial.println("PRS:0");
          Serial.println("ALM:CLEAR");
          client.publish("SMP_serial_logs", "[SECURITY] Master PIN Verified: Warehouse UNLOCKED.");
          client.publish("SMP_bot_commands", "{\"command\":\"unlock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          client.publish("SMP_bot_commands", "{\"command\":\"radar_cleared\",\"status\":\"unlocked\",\"target\":\"all\",\"source\":\"Node1\"}");
          update_tft_display_state_machine();
        } else {
          beep_buzzer(300);
          client.publish("SMP_serial_logs", "[SECURITY] Access Denied: Incorrect Master PIN.");
        }
      }
      else if (strcmp(cmd, "change_pin") == 0) {
        String old_pin = doc["old_pin"].as<String>();
        String new_pin = doc["new_pin"].as<String>();
        old_pin.trim();
        new_pin.trim();
        if (strcmp(old_pin.c_str(), master_password) == 0 && new_pin.length() > 0) {
          strncpy(master_password, new_pin.c_str(), sizeof(master_password) - 1);
          master_password[sizeof(master_password) - 1] = '\0';
          save_security_to_nvs();
          client.publish("SMP_serial_logs", "[SECURITY] Master PIN changed successfully and saved to NVS Flash.");
          client.publish("SMP_bot_commands", "{\"command\":\"pin_changed\",\"status\":\"success\",\"target\":\"all\",\"source\":\"Node1\"}");
          if (current_menu_mode == 4) {
            force_tft_state_redraw = true;
            update_tft_display_state_machine();
          }
        } else {
          beep_buzzer(300);
          client.publish("SMP_serial_logs", "[SECURITY] Change PIN Failed: Old PIN mismatch or invalid new PIN.");
        }
      }
    }

    // ระบบสะพานเชื่อมข้อมูลส่งคำสั่งข้าม Serial Link ไปหา Node 3 (Arduino Uno)
    if (doc.containsKey("target") && (strcmp(doc["target"], "Node3") == 0 || strcmp(doc["target"], "Node1") == 0 || strcmp(doc["target"], "all") == 0)) {
      const char* cmd = doc["command"];
      if (strcmp(cmd, "set_msg") == 0) {
        const char* val = doc["value"];
        Serial.print("MSG:");
        Serial.println(val);
      }
      else if (strcmp(cmd, "stepper_speed") == 0) {
        extern int m3_target_rpm;
        if (doc.containsKey("value")) {
          int val = doc["value"].as<int>();
          if (val < 1) val = 1;
          if (val > 15) val = 15;
          m3_target_rpm = val;
          Serial.print("SPD:");
          Serial.println(m3_target_rpm);
          client.publish("SMP_serial_logs", ("[STEPPER] Speed updated to: " + String(m3_target_rpm) + " RPM").c_str());
          if (current_menu_mode == 3) {
            force_tft_state_redraw = true;
            update_tft_display_state_machine();
          }
        }
      }
      else if (strcmp(cmd, "stepper_run") == 0) {
        if (!system_online) {
          client.publish("SMP_serial_logs", "[LOCKED] Cannot run Stepper: System is OFF (!system_online). Power cut enforced!");
          return;
        }
        extern int m3_target_rpm;
        extern bool m3_direction_cw;
        extern bool m3_motor_running;

        String val_str = doc["value"].as<String>();
        val_str.trim();

        if (val_str == "0" || val_str.equalsIgnoreCase("STOP")) {
          m3_motor_running = false;
          Serial.println("STP:0");
          client.publish("SMP_serial_logs", "[STEPPER] Motor STOPPED via MQTT.");
        } else {
          // Starting motor: RUN_CW, RUN_CCW, or step count
          if (val_str.equalsIgnoreCase("RUN_CW")) {
            m3_direction_cw = true;
            m3_motor_running = true;
          } else if (val_str.equalsIgnoreCase("RUN_CCW")) {
            m3_direction_cw = false;
            m3_motor_running = true;
          } else {
            long steps = val_str.toInt();
            if (steps != 0) {
              m3_direction_cw = (steps > 0);
              m3_motor_running = false;
            }
          }
          // Forward SPD:<target_rpm>\n and STP:<val>\n to Node 3 via Serial
          Serial.print("SPD:");
          Serial.println(m3_target_rpm);
          Serial.print("STP:");
          Serial.println(val_str);
          client.publish("SMP_serial_logs", ("[STEPPER] Running " + val_str + " at " + String(m3_target_rpm) + " RPM").c_str());
        }
        if (current_menu_mode == 3) {
          force_tft_state_redraw = true;
          update_tft_display_state_machine();
        }
      }
      else if (strcmp(cmd, "sort_item") == 0) {
        if (!system_online) {
          client.publish("SMP_serial_logs", "[LOCKED] Cannot sort item / run Stepper: System is OFF (!system_online). Power cut enforced!");
          return;
        }
        extern int m3_target_rpm;
        extern bool m3_motor_running;
        m3_motor_running = true;
        Serial.print("SPD:");
        Serial.println(m3_target_rpm);
        Serial.println("STP:2048"); // สั่งหมุน 1 รอบเพื่อคัดแยกสินค้า
        if (current_menu_mode == 3) {
          force_tft_state_redraw = true;
          update_tft_display_state_machine();
        }
      }
    }
  }
}

// ================= [ ฟังก์ชันวนลูปเชื่อมต่อสถานะคลาวด์โบรคเกอร์ MQTT (Non-blocking) ] =================
void reconnect() {
  // ไม่บล็อกการทำงานหากยังไม่ได้เชื่อมต่อ Wi-Fi หรือยังไม่ถึงรอบรีคอนเน็กต์
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  static unsigned long last_mqtt_reconnect = 0;
  if (millis() - last_mqtt_reconnect < 5000) {
    return;
  }
  last_mqtt_reconnect = millis();

  String clientId = "ESP32S3-MainGateway-";
  clientId += String(random(0xffff), HEX);
  if (client.connect(clientId.c_str())) {
    // ลงทะเบียนดักฟังทอปปิกคำสั่งควบคุมและฐานข้อมูลคลังสินค้าทั้งหมด
    client.subscribe("SMP_bot_commands");
    client.subscribe("SMP_status");
    client.subscribe("SMP_tft_image");
    
    // ซิงค์สถานะไปยังเซิร์ฟเวอร์และ Node 2 ทันทีที่บอร์ดหลักต่อเน็ตได้เพื่อความปลอดภัย
    if (emergency_active) {
      client.publish("SMP_bot_commands", "{\"command\":\"emergency_shutdown\",\"target\":\"Node2\",\"source\":\"Node1\"}");
    } else if (!system_online) {
      client.publish("SMP_bot_commands", "{\"command\":\"sys_off\",\"target\":\"all\",\"source\":\"Node1\"}");
      client.publish("SMP_bot_commands", "{\"command\":\"auto_off\",\"target\":\"all\",\"source\":\"Node1\"}");
      client.publish("SMP_serial_logs", "[SYSTEM] Node 1 connected. Synced state to OFFLINE and MANUAL.");
    }
  }
}

// ================= [ ส่วนการตั้งค่าระบบและอินเตอร์เฟสฮาร์ดแวร์แรกเริ่ม ] =================

// ================= [ ระบบบันทึกรหัสผ่านและความปลอดภัยลง Flash NVS ถาวร ] =================
void save_security_to_nvs() {
  prefs.begin("smp_sec", false);
  prefs.putString("pwd", master_password);
  prefs.putString("rfid", allowed_rfid_uid);
  prefs.end();
  Serial.println("[NVS] Security credentials saved permanently to Flash.");
}

void load_security_from_nvs() {
  prefs.begin("smp_sec", true); // read-only mode
  String saved_pw = prefs.getString("pwd", "YOUR_PASSCODE_HERE");
  strncpy(master_password, saved_pw.c_str(), sizeof(master_password) - 1);
  master_password[sizeof(master_password) - 1] = '\0';
  allowed_rfid_uid = prefs.getString("rfid", "YOUR_RFID_UID_HERE");
  prefs.end();
  Serial.printf("[NVS] Loaded: Password=%s | RFID=%s\n", master_password, allowed_rfid_uid.c_str());
}

void setup() {
  Serial.begin(115200); // 1. เปิด Serial ก่อนเป็นอันดับแรก
  delay(200);
  Serial.println("==========================================");
  Serial.println("Node 1 (ESP32-S3) Starting Setup...");
  Serial.println("==========================================");
  
  load_security_from_nvs(); // 2. โหลดความปลอดภัยจาก Flash

  // 3. ป้องกันบัส SPI ชนกัน: ดึง CS ของ TFT และ RFID ขึ้น HIGH ก่อนเริ่มทำงาน
  pinMode(TFT_CS, OUTPUT);
  digitalWrite(TFT_CS, HIGH);
  pinMode(RFID_SDA, OUTPUT);
  digitalWrite(RFID_SDA, HIGH);

  // 4. คืนค่าขา Backlight เป็น High-Z (INPUT) ให้วงจร Pull-up ประจำจอจ่ายไฟสว่างปกติ 100% (ไม่ดับ)
  pinMode(TFT_BLK, INPUT);
  SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI);

  // 5. อินิทหน้าจอ TFT และวาดหน้าจอบูตทันที 100% ไม่ปล่อยให้จอดำ
  tft.init(240, 280);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);
  tft.drawRoundRect(10, 8, 260, 224, 10, ST77XX_CYAN);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(35, 25);
  tft.print("SMART WAREHOUSE");
  tft.drawFastHLine(20, 52, 240, ST77XX_DARKGREY);
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.setCursor(50, 75);
  tft.print("STARTING UP...");
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(20, 115);
  tft.println("TFT ST7789: Ready");
  tft.setCursor(20, 135);
  tft.println("Initializing Peripherals...");
  Serial.println("3. TFT LCD Initialized.");

  // 6. อินิทกำหนดโหมดขาพินปุ่มกดโรงงานความปลอดภัยสูง (Internal Pull-up)
  pinMode(BTN_EMERGENCY, INPUT_PULLUP);
  pinMode(BTN_RESET, INPUT_PULLUP);
  pinMode(BTN_MODE, INPUT_PULLUP);
  pinMode(BTN_ON_OFF, INPUT_PULLUP);
  Serial.println("1. Buttons Configured.");

  // 7. อินิทกำหนดพินสัญญาณระบบแจ้งเตือนภัยและโมดูลสี
  pinMode(FLAME_PIN, INPUT_PULLUP);
  pinMode(MQ2_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  
  pinMode(RGB_LED_R, OUTPUT);
  pinMode(RGB_LED_G, OUTPUT);
  pinMode(RGB_LED_B, OUTPUT);
  set_rgb_led(0, 0, 0); // ดับสัญญาณไฟ LED ทั้งหมดตอนเริ่มต้นระบบ
  Serial.println("2. Safety & RGB Configured.");

  // 8. อินิทเครื่องอ่านการ์ด RFID RC522
  rfid.PCD_Init();
  Serial.println("4. RFID Initialized.");

  // 9. แนบแกนพินกลไกขับเคลื่อน Servo เรดาร์ความปลอดภัย (ใช้ LEDC แนทีฟ) และกำหนดโหมดพินอัลตราโซนิก
  pinMode(ULTRA_TRIG_PIN, OUTPUT);
  pinMode(ULTRA_ECHO_PIN, INPUT);
  radarServo.attach(RADAR_SERVO_PIN);
  radarServo.write(0); // หมุนพับหัวเซนเซอร์อัลตราโซนิกกลับตำแหน่งฐานศูนย์เริ่มต้น
  Serial.println("5. Servo and Ultrasonic Pins Configured.");

  // 10. เชื่อมต่อ Wi-Fi แบบไม่บล็อกระบบ (Graceful Timeout)
  tft.setCursor(20, 150);
  tft.print("Connecting Network...");
  setup_wifi();
  Serial.println("6. WiFi Phase Done.");

  client.setBufferSize(40000); // รองรับรับรูปภาพขนาด 160x120 RGB565 (38.4 KB)
  client.setServer(mqtt_broker, mqtt_port);
  client.setCallback(callback);
  Serial.println("7. MQTT Client Set.");

  // เริ่มต้นระบบ NTP เพื่อดึงเวลาจริงจาก Internet (UTC+7 ประเทศไทย)
  configTime(25200, 0, "pool.ntp.org", "time.nist.gov");
  Serial.println("8. NTP Time Configured.");

  // แจ้งสถานะเริ่มต้นให้ Node 3 และตั้งค่าหน้าจอเริ่มต้นผ่าน Unified Screen State Machine
  Serial.println(system_online ? "SYS:1" : "SYS:0");
  delay(1000);
  extern bool force_tft_state_redraw;
  extern bool standby_screen_needs_clear;
  extern void update_tft_display_state_machine();
  force_tft_state_redraw = true;
  standby_screen_needs_clear = true;
  update_tft_display_state_machine();
  Serial.println("Setup complete! Entering main loop.");
}

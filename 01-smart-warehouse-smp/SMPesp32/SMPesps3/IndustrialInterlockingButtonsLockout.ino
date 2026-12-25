/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * ส่วนที่ 3: ระบบปุ่มกดกลไกโรงงาน (Emergency, Reset, Mode, System ON) และลอจิก Interlocking นิรภัย
 */

// ตัวแปรภายในสำหรับจัดการ Debounce และจับเวลาปุ่มกดควบคุม
unsigned long btn_mode_press_start = 0;
bool btn_mode_was_pressed = false;
bool btn_mode_long_handled = false;
unsigned long btn_reset_press_start = 0;
bool btn_reset_was_pressed = false;
bool btn_reset_long_handled = false;
bool last_btn_emergency_state = HIGH;
bool last_btn_reset_state     = HIGH;
bool last_btn_mode_state      = HIGH;
bool last_btn_on_off_state    = HIGH;

extern bool standby_screen_needs_clear;
extern bool force_tft_state_redraw;
extern bool reset_ready_banner_active;
extern unsigned long emergency_reset_cooldown_until;
extern void update_tft_display_state_machine();
extern char emergency_reason[16];
extern int m2_target_angle;

// ================= [ ฟังก์ชันแสดงผลสถานะแจ้งเตือนฉุกเฉินระดับโรงงาน ] =================
void trigger_factory_emergency(const char* reason) {
  if (reason != NULL && strlen(reason) > 0) {
    strncpy(emergency_reason, reason, sizeof(emergency_reason) - 1);
    emergency_reason[sizeof(emergency_reason) - 1] = '\0';
  } else {
    strcpy(emergency_reason, "MANUAL");
  }

  standby_screen_needs_clear = true;
  force_tft_state_redraw     = true;
  reset_ready_banner_active  = false;
  emergency_active           = true;
  system_online              = false;
  auto_mode                  = false;
  radar_alert_triggered      = false;
  access_granted_state       = false;
  m1_pump_status             = false;
  m1_fan_status              = false;
  m1_led_status              = false;
  m2_target_angle            = 0;
  extern bool m3_motor_running;
  m3_motor_running           = false;

  radarServo.write(0);
  radar_current_angle = 0;

  Serial.println("STP:0");
  Serial.println("EMG:1");
  // ห้ามส่ง SYS:0 ขณะ Emergency เพื่อไม่ให้จอ LCD ของ Node 3 ถูกล้างเป็น [SYSTEM STANDBY] ทับหน้าแจ้งเตือน
  if (strcmp(emergency_reason, "FLAME") == 0 || strcmp(emergency_reason, "flame") == 0) {
    Serial.println("ALM:FIRE");
  } else if (strcmp(emergency_reason, "GAS") == 0 || strcmp(emergency_reason, "gas") == 0) {
    Serial.println("ALM:GAS");
  } else {
    Serial.println("ALM:MANUAL");
  }
  
  // บังคับสับเปลี่ยนค่าสีโมดูล RGB LED เป็นสีแดงแจ้งเตือนภัย
  set_rgb_led(255, 0, 0);
  buzzer_stop_time = 0;
  digitalWrite(BUZZER_PIN, HIGH); // เปิดไซเรนแจ้งเตือนดังยาวต่อเนื่องทันที

  // บรอดแคสต์ส่งแพ็กเกจ JSON ฉุกเฉินไปสั่งปิดการทำงานวงจรกำลังที่ Node 2
  JsonDocument emergency_doc;
  emergency_doc["target"] = "Node2";
  emergency_doc["command"] = "emergency_shutdown";
  emergency_doc["source"] = "Node1";
  if (strcmp(emergency_reason, "FLAME") == 0 || strcmp(emergency_reason, "flame") == 0) {
    emergency_doc["reason"] = "flame";
  } else if (strcmp(emergency_reason, "GAS") == 0 || strcmp(emergency_reason, "gas") == 0) {
    emergency_doc["reason"] = "gas";
    emergency_doc["mq2"] = analogRead(MQ2_PIN);
    emergency_doc["limit"] = cfg_mq2_gas_limit;
  } else {
    emergency_doc["reason"] = "manual";
  }
  char buffer[160];
  serializeJson(emergency_doc, buffer);
  client.publish("SMP_bot_commands", buffer);
  
  // พ่น Log ลิงก์ตรงส่งรายงานไปที่แพลตฟอร์มบอทและ LINE
  if (strcmp(emergency_reason, "FLAME") == 0 || strcmp(emergency_reason, "flame") == 0) {
    client.publish("SMP_serial_logs", "[EMERGENCY] !!! FACTORY LOCKOUT ACTIVATED: FLAME (FIRE DETECTED) !!!");
  } else if (strcmp(emergency_reason, "GAS") == 0 || strcmp(emergency_reason, "gas") == 0) {
    client.publish("SMP_serial_logs", "[EMERGENCY] !!! FACTORY LOCKOUT ACTIVATED: MQ-2 GAS LEAK OVER LIMIT !!!");
  } else {
    client.publish("SMP_serial_logs", "[EMERGENCY] !!! FACTORY LOCKOUT ACTIVATED: MANUAL E-STOP BUTTON !!!");
  }

  // สั่งให้ State Machine วาดหน้าจอแดง ALARM STOP ทันทีโดยไม่ซ้อนทับ
  update_tft_display_state_machine();
}

void trigger_factory_emergency() {
  trigger_factory_emergency("MANUAL");
}

// ================= [ ฟังก์ชันปลดล็อกสถานะฉุกเฉินและกลับสู่หน้า Standby อย่างสะอาด 100% ] =================
void clear_factory_emergency() {
  emergency_active               = false;
  system_online                  = false;
  auto_mode                      = false;
  radar_alert_triggered          = false;
  access_granted_state           = false;
  reset_ready_banner_active      = true;
  emergency_reset_cooldown_until = millis() + 10000; // Grace Period 10 วินาที ป้องกันแก๊สค้างในหัวอ่าน MQ-2 เด้งซ้ำ
  standby_screen_needs_clear     = true;
  force_tft_state_redraw         = true;
  keypad_buffer                  = "";

  digitalWrite(BUZZER_PIN, LOW); // ดับสัญญาณไซเรนเตือนภัย
  buzzer_stop_time = 0;
  set_rgb_led(0, 0, 0);          // อยู่ในสถานะ Standby ปิดไฟ RGB
  radarServo.write(0);
  radar_current_angle = 0;
  m2_target_angle = 0;

  Serial.println("EMG:0");
  Serial.println("ALM:CLEAR");
  Serial.println("PRS:0");
  Serial.println("STP:0");
  Serial.println("SYS:0");

  client.publish("SMP_bot_commands", "{\"command\":\"emergency_clear\",\"target\":\"Node2\",\"source\":\"Node1\"}");
  client.publish("SMP_serial_logs", "[SECURITY] Factory Emergency Cleared. System in Standby (10s sensor grace period).");

  // ให้ State Machine วาดหน้าจอ Standby พร้อมป้าย RESET OK - READY ทันที
  update_tft_display_state_machine();
}

// ================= [ ฟังก์ชันหลักสำหรับตรวจสอบและอ่านค่าปุ่มกด 4 ปุ่ม ] =================
void process_industrial_buttons() {
  // Ignore button presses during the first 3 seconds of boot to avoid temporary fluctuation
  if (millis() < 3000) {
    last_btn_emergency_state = digitalRead(BTN_EMERGENCY);
    last_btn_reset_state     = digitalRead(BTN_RESET);
    last_btn_mode_state      = digitalRead(BTN_MODE);
    last_btn_on_off_state    = digitalRead(BTN_ON_OFF);
    return;
  }

  // อ่านค่าสถานะลอจิกทางกายภาพ (Active LOW เนื่องจากใช้ INPUT_PULLUP)
  bool current_emergency = digitalRead(BTN_EMERGENCY);
  bool current_reset     = digitalRead(BTN_RESET);
  bool current_mode      = digitalRead(BTN_MODE);
  bool current_on_off    = digitalRead(BTN_ON_OFF);

  // 1. ตรวจสอบปุ่ม 1: EMERGENCY SHUTDOWN
  static unsigned long last_btn_emg_time = 0;
  if (current_emergency == LOW && last_btn_emergency_state == HIGH) {
    if (millis() - last_btn_emg_time > 200) {
      last_btn_emg_time = millis();
      if (!emergency_active) {
        trigger_factory_emergency("MANUAL");
      }
    }
  }
  last_btn_emergency_state = current_emergency;

  // 2. ตรวจสอบปุ่ม 2: RESET SYSTEM (ปุ่มเดียวที่จะเคลียร์สถานะล็อกเอาท์ได้ - กด >= 0.3s พร้อม Latch ป้องกันทริกเกอร์ซ้ำขณะกดค้าง)
  if (current_reset == LOW) {
    if (!btn_reset_was_pressed) {
      btn_reset_press_start = millis();
      btn_reset_was_pressed = true;
      btn_reset_long_handled = false;
    } else if (!btn_reset_long_handled && (millis() - btn_reset_press_start >= 300)) {
      btn_reset_long_handled = true;
      clear_factory_emergency();
      beep_buzzer(150);
    }
  } else {
    btn_reset_was_pressed = false;
    btn_reset_long_handled = false;
  }
  last_btn_reset_state = current_reset;

  // 🛑 กฎเหล็ก: หากระบบอยู่ในสถานะ Emergency จะบล็อกไม่ให้อ่านค่าปุ่มที่เหลือด้านล่างเด็ดขาด
  if (emergency_active) return;

  // 3. ตรวจสอบปุ่ม 3: MODE CONTROL (กดสั้นสลับ Auto/Manual | กดค้าง 2 วินาทีล็อกคลังสินค้า)
  if (system_online) {
    if (current_mode == LOW) {
      if (!btn_mode_was_pressed) {
        btn_mode_press_start = millis();
        btn_mode_was_pressed = true;
        btn_mode_long_handled = false;
      }
      else if (!btn_mode_long_handled && (millis() - btn_mode_press_start >= 2000)) {
        btn_mode_long_handled = true;
        warehouse_locked = !warehouse_locked;
        force_tft_state_redraw = true;
        if (warehouse_locked) {
          Serial.println("LCK:1");
          client.publish("SMP_bot_commands", "{\"command\":\"lock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          client.publish("SMP_serial_logs", "[SECURITY] !!! WAREHOUSE LOCKED-DOWN ACTIVATED !!!");
        } else {
          Serial.println("LCK:0");
          Serial.println("PRS:0");
          client.publish("SMP_bot_commands", "{\"command\":\"unlock_warehouse\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          client.publish("SMP_serial_logs", "[SECURITY] Warehouse Unlocked to Normal State.");
        }
        beep_buzzer(200);
        update_tft_display_state_machine();
      }
    } 
    else {
      if (btn_mode_was_pressed) {
        unsigned long press_duration = millis() - btn_mode_press_start;
        // ปล่อยปุ่มโดยใช้เวลาไม่ถึง 2 วินาที และยังไม่เคยทริกเกอร์กดค้าง จะถือว่าเป็นการกดสั้นสลับโหมด Auto
        if (!btn_mode_long_handled && press_duration < 2000 && press_duration > 50) {
          auto_mode = !auto_mode;
          force_tft_state_redraw = true;
          if (auto_mode) {
            client.publish("SMP_bot_commands", "{\"command\":\"auto_on\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          } else {
            client.publish("SMP_bot_commands", "{\"command\":\"auto_off\",\"target\":\"Node2\",\"source\":\"Node1\"}");
          }
          beep_buzzer(50);
          update_tft_display_state_machine();
        }
        btn_mode_was_pressed = false;
        btn_mode_long_handled = false;
      }
    }
  } else {
    btn_mode_was_pressed = false;
    btn_mode_long_handled = false;
  }
  last_btn_mode_state = current_mode;

  // 4. ตรวจสอบปุ่ม 4: SYSTEM ON/OFF (ปลุกบอร์ดหลักและพ่นสเตตัสออนไลน์)
  static unsigned long last_btn_on_off_time = 0;
  if (current_on_off == LOW && last_btn_on_off_state == HIGH) {
    if (millis() - last_btn_on_off_time > 300) {
      last_btn_on_off_time = millis();
      system_online = !system_online;
      reset_ready_banner_active = false;
      standby_screen_needs_clear = true;
      force_tft_state_redraw = true;

      if (system_online) {
        current_menu_mode = 0;
        client.publish("SMP_serial_logs", "[SYSTEM] MC Smart Warehouse Online.");
        client.publish("SMP_bot_commands", "{\"command\":\"sys_on\",\"target\":\"all\",\"source\":\"Node1\"}");
        Serial.println("SYS:1");
      } else {
        auto_mode = false;
        radar_alert_triggered = false;
        access_granted_state = false;
        extern bool m3_motor_running;
        m3_motor_running = false;
        radarServo.write(0); // พับเซอร์โวเรดาร์กลับตำแหน่ง 0 องศา หยุดสนิท 100%
        radar_current_angle = 0;
        set_rgb_led(0, 0, 0); // ปิดไฟ RGB ดับสนิท
        m1_pump_status = false;
        m1_fan_status = false;
        m1_led_status = false;
        client.publish("SMP_serial_logs", "[SYSTEM] MC Smart Warehouse Powering Off Operations. All power actuators shut down 100%.");
        client.publish("SMP_bot_commands", "{\"command\":\"sys_off\",\"target\":\"all\",\"source\":\"Node1\"}");
        Serial.println("STP:0"); // สั่งดับสเต็ปเปอร์มอเตอร์สายพาน Node 3
        Serial.println("SYS:0"); // แจ้ง Node 3 ปิดระบบ
      }
      update_tft_display_state_machine();
    }
  }
  last_btn_on_off_state = current_on_off;
}

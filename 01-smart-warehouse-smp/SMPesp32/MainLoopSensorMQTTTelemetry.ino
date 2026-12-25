/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 2 (Environment & Power Control)
 * บอร์ด: ESP32 (Standard)
 * ส่วนที่ 3: กลไกลูปหลัก (Main Loop), ฟังก์ชันการอ่านค่าเซนเซอร์ และระบบส่งข้อมูล Telemetry สู่ระบบคลาวด์
 */

// ================= [ ฟังก์ชันหลักสำหรับอ่านและคัดกรองค่าเซนเซอร์ ] =================
void read_warehouse_environmental_sensors() {
  static unsigned long last_dht_read_time = 0;
  // DHT11 ต้องการเวลาหน่วงอย่างน้อย 2 วินาทีระหว่างการอ่านแต่ละครั้ง
  if (millis() - last_dht_read_time >= 2000 || last_dht_read_time == 0) {
    last_dht_read_time = millis();
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    
    // อัปเดตเฉพาะเมื่ออ่านค่าได้ถูกต้องสมบูรณ์ ป้องกันตัวเลขสวิงกลับเป็น 0
    if (!isnan(t) && !isnan(h) && t > 0.0 && h > 0.0) {
      current_temp  = (int)round(t);
      current_humid = (int)round(h);
    }
  }
  
  // เซนเซอร์แอนะล็อกและดิจิทัลอ่านค่าสดทุกรอบลูป (Always-On Sensing)
  current_soil_raw   = analogRead(SOIL_PIN);
  current_rain_raw   = analogRead(RAIN_PIN);
  current_light_raw  = analogRead(LDR_PIN);
  current_pir_status = digitalRead(PIR_PIN);
}

// ================= [ ฟังก์ชันส่งแพ็กเกจสถานะ Standby แจ้งปิดระบบเพียง 1 ครั้งเดียว ] =================
void send_node2_standby_packet() {
  if (!client.connected()) return;
  JsonDocument outboundDoc;
  outboundDoc["node"]         = "Node2_Environment";
  outboundDoc["temperature"]  = current_temp;
  outboundDoc["humidity"]     = current_humid;
  outboundDoc["motion_alert"] = false;
  outboundDoc["pir"]          = (current_pir_status == HIGH);
  outboundDoc["ldr"]          = current_light_raw;
  outboundDoc["light_raw"]    = current_light_raw;
  outboundDoc["rain_raw"]     = current_rain_raw;
  outboundDoc["soil_raw"]     = current_soil_raw;
  outboundDoc["fan_status"]   = false;
  outboundDoc["pump_status"]  = false;
  outboundDoc["led_status"]   = false;
  outboundDoc["auto_mode"]    = false;
  outboundDoc["sys_enabled"]  = false;
  outboundDoc["warehouse_locked"]     = warehouse_locked;
  outboundDoc["auto_fan_temp"]        = auto_fan_temp;
  outboundDoc["auto_pump_soil"]       = auto_pump_soil;
  outboundDoc["auto_pir_lighting"]    = auto_pir_lighting;
  outboundDoc["auto_radar_servo"]     = auto_radar_servo;
  outboundDoc["auto_flame_sentinel"]  = auto_flame_sentinel;
  outboundDoc["auto_mq_gas_sentinel"] = auto_mq_gas_sentinel;
  
  char buffer[512];
  serializeJson(outboundDoc, buffer);
  client.publish(topic_status, buffer);
}

// ================= [ ฟังก์ชันม้วนแพ็กเกจ JSON จัดส่งเทเลเมทรีขึ้นระบบ MQTT ] =================
void publish_telemetry_data_stream() {
  unsigned long current_time = millis();
  
  // บรอดแคสต์ข้อมูลเซนเซอร์ทุกๆ 3 วินาที (Always-On Telemetry สดตลอด 24 ชม.)
  if (last_mqtt_publish_time == 0 || (current_time - last_mqtt_publish_time >= 3000)) { 
    last_mqtt_publish_time = current_time;
    
    JsonDocument outboundDoc;
    outboundDoc["node"]         = "Node2_Environment";
    outboundDoc["temperature"]  = current_temp;
    outboundDoc["humidity"]     = current_humid;
    extern unsigned long intrusion_led_hold_until;
    outboundDoc["motion_alert"] = (system_enabled && warehouse_locked && ((current_pir_status == HIGH) || (millis() < intrusion_led_hold_until))) ? true : false;
    outboundDoc["pir"]          = (current_pir_status == HIGH);
    outboundDoc["ldr"]          = current_light_raw;
    outboundDoc["light_raw"]    = current_light_raw;
    outboundDoc["rain_raw"]     = current_rain_raw;
    outboundDoc["soil_raw"]     = current_soil_raw;
    outboundDoc["fan_status"]   = (digitalRead(FAN_RELAY_PIN) == LOW);
    outboundDoc["pump_status"]  = (digitalRead(PUMP_RELAY_PIN) == LOW);
    outboundDoc["led_status"]   = (digitalRead(LED_PIN) == HIGH);
    outboundDoc["auto_mode"]    = auto_mode;
    outboundDoc["sys_enabled"]  = system_enabled;
    outboundDoc["warehouse_locked"]     = warehouse_locked;
    outboundDoc["auto_fan_temp"]        = auto_fan_temp;
    outboundDoc["auto_pump_soil"]       = auto_pump_soil;
    outboundDoc["auto_pir_lighting"]    = auto_pir_lighting;
    outboundDoc["auto_radar_servo"]     = auto_radar_servo;
    outboundDoc["auto_flame_sentinel"]  = auto_flame_sentinel;
    outboundDoc["auto_mq_gas_sentinel"] = auto_mq_gas_sentinel;
    
    char buffer[512];
    serializeJson(outboundDoc, buffer);
    client.publish(topic_status, buffer);
  }
}

// ================= [ ส่วนกลไกวนลูปประมวลผลโปรแกรมหลัก (Main Void Loop) ] =================
void loop() {
  ArduinoOTA.handle();
  
  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) {
      reconnect();
    } else {
      client.loop();
    }
  } else {
    static unsigned long last_node2_wifi_reconnect = 0;
    if (millis() - last_node2_wifi_reconnect >= 10000) {
      last_node2_wifi_reconnect = millis();
      wifiMulti.run();
    }
  }

  static bool last_system_enabled_state = false;

  // 1. บล็อกระบบความปลอดภัย: ดับอุปกรณ์กำลังทั้งหมดเมื่อเกิดเหตุฉุกเฉิน
  if (fire_emergency) {
    if (digitalRead(PUMP_RELAY_PIN) == LOW)  digitalWrite(PUMP_RELAY_PIN, HIGH);
    if (digitalRead(FAN_RELAY_PIN) == LOW)   digitalWrite(FAN_RELAY_PIN, HIGH);
    if (digitalRead(LED_PIN) == HIGH)        digitalWrite(LED_PIN, LOW);
    pump_is_running = false;
    led_manual_override = false;
    fan_manual_override = false;
    pump_manual_override = false;
  }
  else if (!system_enabled) {
    // 2. ตรวจสอบสถานะการปิดระบบ (!system_enabled):
    // เมื่อปิดระบบ: ดับอุปกรณ์กำลังทั้งหมด 100% (Fan, Pump, LED = 0V)
    digitalWrite(PUMP_RELAY_PIN, HIGH); // รีเลย์ Active LOW (HIGH = ตัดวงจร 0V)
    digitalWrite(FAN_RELAY_PIN, HIGH);  // ตัดวงจรพัดลม 0V
    digitalWrite(LED_PIN, LOW);         // ดับไฟส่องสว่าง 0V
    pump_is_running = false;
    led_manual_override = false;
    fan_manual_override = false;
    pump_manual_override = false;

    // ส่ง Packet แจ้ง Standby 1 ครั้งเมื่อสถานะเปลี่ยนเป็น OFF
    if (last_system_enabled_state) {
      last_system_enabled_state = false;
      send_node2_standby_packet();
    }
  } else {
    // 3. เมื่อระบบเปิดทำงาน (system_enabled == true)
    if (!last_system_enabled_state) {
      last_system_enabled_state = true;
      last_mqtt_publish_time = 0; // ส่ง Telemetry ทันทีเมื่อเปิดระบบ
    }
  }

  // 3.1 อ่านค่าเซนเซอร์ตลอดเวลา (Always-On Environmental Sensing)
  read_warehouse_environmental_sensors();

  // 3.2 ส่งข้อมูล Telemetry ขึ้น MQTT สม่ำเสมอทุกๆ 3 วินาที (Always-On Telemetry)
  publish_telemetry_data_stream();

  // 4. หากระบบเปิดทำงานและไม่มีเหตุฉุกเฉิน ให้ประมวลผลระบบอัตโนมัติและความปลอดภัยกลางคืน
  if (system_enabled && !fire_emergency) {
    process_warehouse_automation_logic();
    process_night_security_interlock();
  }
}

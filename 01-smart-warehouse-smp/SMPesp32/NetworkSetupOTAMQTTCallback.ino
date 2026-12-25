/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 2 (Environment & Power Control)
 * บอร์ด: ESP32 (Standard)
 * ส่วนที่ 2: ระบบเครือข่าย WiFi, การรับและแปลคำสั่งควบคุม JSON (MQTT Callback) และอินิทฮาร์ดแวร์เริ่มต้น (Setup Block)
 */

// ================= [ ฟังก์ชันส่ง Log แจ้งสถานะกลับไปยังระบบควบคุมส่วนกลาง ] =================
void logToBot(String msg) {
  client.publish(topic_serial_logs, msg.c_str()); //[cite: 6]
}

// ================= [ ฟังก์ชันจัดตั้งและเชื่อมต่อเครือข่าย Wi-Fi ] =================
void setup_wifi() {
  delay(1500); // หน่วงเวลาให้อุปกรณ์และไฟเลี้ยงนิ่งก่อนเริ่มเปิดวิทยุ Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_17dBm); // ปรับลดทรานเชียนท์กระแสกระชาก
  
  // ลงทะเบียนไวไฟทั้งหมด (Hotspot หลัก, พอตเก็ตไวไฟ, และเน็ตสำรอง)
  wifiMulti.addAP("YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD");
  // wifiMulti.addAP("YOUR_BACKUP_WIFI_SSID", "YOUR_BACKUP_WIFI_PASSWORD");

  Serial.println("📶 [WIFI] Connecting via WiFiMulti...");
  wifiMulti.run();
  
  int timeout_counter = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    timeout_counter++;
    
    // ทุกๆ 10 วินาที ถ้ายังไม่เชื่อมต่อ ให้เรียกเพื่อรีเฟรชสแกนใหม่
    if (timeout_counter % 20 == 0) {
      Serial.println("\n📶 Retrying WiFiMulti...");
      wifiMulti.run();
    }
    
    if (timeout_counter > 60) { // ป้องกันการค้างกรณีค้นหาสัญญาณไม่เจอ (30 วินาที)
      Serial.println("\n⚠️ [WIFI] Connection timeout, continuing in offline mode...");
      break;
    }
  }
  Serial.println("\n✅ [WIFI] Connected!");
  Serial.print("📌 IP Address: ");
  Serial.println(WiFi.localIP());
}

// ================= [ ฟังก์ชันรับแพ็กเกจคำสั่ง JSON และกลไกสิทธิ์สูงสุด (User Override) ] =================
void callback(char* topic, byte* payload, unsigned int length) {
  String message = "";
  for (int i = 0; i < length; i++) message += (char)payload[i];
  
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, message);
  if (error) return;

  // ป้องกันอาการแครช Null Pointer Dereference (LoadProhibited) 100% หากแพ็กเกจไม่มีคีย์ command
  if (!doc.containsKey("command") || doc["command"].isNull()) return;
  const char* command = doc["command"];
  if (command == NULL) return;

  // 1. ดักจับสัญญาณหยุดฉุกเฉินและปลดล็อคฉุกเฉินจากบอร์ดหลัก Node 1 หรือ Node-RED
  if (strcmp(command, "emergency_shutdown") == 0) {
    fire_emergency = true;
    system_enabled = false;
    auto_mode = false;
    fan_manual_override = false;
    pump_manual_override = false;
    led_manual_override = false;
    pump_is_running = false;
    digitalWrite(PUMP_RELAY_PIN, HIGH); // ตัดระบบปั๊มน้ำทันทีเพื่อความปลอดภัย (Active LOW)
    digitalWrite(FAN_RELAY_PIN, HIGH);  // ตัดระบบพัดลมระบายอากาศทันที (Active LOW)
    digitalWrite(LED_PIN, LOW);         // ดับไฟส่องสว่างคลังสินค้า
    last_mqtt_publish_time = 0;         // บังคับส่งสถานะอัปเดตทันที
    logToBot("[CRITICAL] Node 2 received Emergency Shutdown! Power lines disconnected.");
    return;
  }
  else if (strcmp(command, "emergency_clear") == 0 || strcmp(command, "reset_emergency") == 0) {
    fire_emergency = false;
    system_enabled = false;
    auto_mode = false;
    fan_manual_override = false;
    pump_manual_override = false;
    led_manual_override = false;
    pump_is_running = false;
    digitalWrite(PUMP_RELAY_PIN, HIGH);
    digitalWrite(FAN_RELAY_PIN, HIGH);
    digitalWrite(LED_PIN, LOW);
    last_mqtt_publish_time = 0;
    logToBot("[SECURITY] Node 2 Emergency Cleared. Standing by for SYSTEM ON.");
    return;
  }

  // 2. คัดกรองและประมวลผลคำสั่งที่ระบุปลายทางส่งตรงมาที่บอร์ด Node 2
  const char* target = doc["target"];
  bool is_for_node2 = (target == NULL) || (strcmp(target, "Node2") == 0) || (strcmp(target, "all") == 0);
  if (is_for_node2) {
    // 🔓 กลุ่มคำสั่งแมนนวลจาก User Override (สิทธิ์ผู้ใช้สูงสุดเหนือระบบอัตโนมัติ)
    if (strcmp(command, "pump_on") == 0) {
      if (fire_emergency || !system_enabled) {
        logToBot("[LOCKED] Cannot turn ON Pump: Please press SYSTEM ON first!");
      } else {
        pump_manual_override = true;
        digitalWrite(PUMP_RELAY_PIN, LOW); // เปิดมินิปั๊มน้ำทันที (รีเลย์แบบ Active LOW)
        pump_is_running = true;
        last_pump_check_time = millis();
        last_mqtt_publish_time = 0;
        logToBot("[MANUAL] Node 2 Pump turned ON manually.");
      }
    } 
    else if (strcmp(command, "pump_off") == 0) {
      pump_manual_override = auto_mode;   // ล็อก Override หากอยู่ในโหมด Auto เพื่อไม่ให้ปั๊มเด้งติดเองทันที
      digitalWrite(PUMP_RELAY_PIN, HIGH); // ปิดมินิปั๊มน้ำทันที
      pump_is_running = false;
      last_mqtt_publish_time = 0;
      logToBot("[MANUAL] Node 2 Pump turned OFF manually.");
    } 
    else if (strcmp(command, "fan_on") == 0) {
      if (fire_emergency || !system_enabled) {
        logToBot("[LOCKED] Cannot turn ON Fan: Please press SYSTEM ON first!");
      } else {
        fan_manual_override = true;
        digitalWrite(FAN_RELAY_PIN, LOW);  // สั่งเปิดพัดลม DC ด้วยมือทันที (Active LOW)
        last_mqtt_publish_time = 0;
        logToBot("[MANUAL] Node 2 Fan turned ON manually.");
      }
    }
    else if (strcmp(command, "fan_off") == 0) {
      fan_manual_override = auto_mode;   // ล็อก Override หากอยู่ในโหมด Auto เพื่อไม่ให้พัดลมเด้งติดเองทันที
      digitalWrite(FAN_RELAY_PIN, HIGH); // สั่งปิดพัดลม DC ด้วยมือทันที
      last_mqtt_publish_time = 0;
      logToBot("[MANUAL] Node 2 Fan turned OFF manually.");
    }
    else if (strcmp(command, "led_on") == 0) {
      if (fire_emergency || !system_enabled) {
        logToBot("[LOCKED] Cannot turn ON LED: Please press SYSTEM ON first!");
      } else {
        led_manual_override = true;
        manual_led_off_cooldown_until = 0;
        digitalWrite(LED_PIN, HIGH);       // สั่งเปิดไฟส่องสว่าง LED ด้วยมือทันที (Manual Override)
        last_mqtt_publish_time = 0;
        logToBot("💡 [MANUAL] Node 2 Warehouse LED turned ON manually.");
      }
    }
    else if (strcmp(command, "led_off") == 0) {
      led_manual_override = false;
      digitalWrite(LED_PIN, LOW);        // สั่งปิดไฟส่องสว่าง LED ด้วยมือทันที
      last_motion_detected_time = (millis() > PIR_TIMEOUT_LIMIT) ? (millis() - PIR_TIMEOUT_LIMIT) : 0;
      manual_led_off_cooldown_until = millis() + 5000; // กันสัญญาณ PIR ค้างจากมือที่เอื้อมกดปุ่มสั่งเปิดไฟซ้ำทันที
      last_mqtt_publish_time = 0;
      logToBot("🌑 [MANUAL] Node 2 Warehouse LED turned OFF manually.");
    }
    
    // ⚙️ กลุ่มคำสั่งสลับโหมดการทำงานและจัดการเซนเซอร์
    else if (strcmp(command, "auto_on") == 0) { 
      if (!system_enabled) {
        logToBot("[LOCKED] Cannot activate Auto Mode: System is OFF (!system_enabled). Power cut enforced!");
      } else {
        auto_mode = true;
        pump_manual_override = false;
        fan_manual_override = false;
        led_manual_override = false;
        last_mqtt_publish_time = 0;
        logToBot("[SYSTEM] Auto Mode Activated via external override.");
      }
    }
    else if (strcmp(command, "auto_off") == 0) { 
      auto_mode = false; 
      if (!pump_manual_override) {
        digitalWrite(PUMP_RELAY_PIN, HIGH); 
        pump_is_running = false; 
      }
      if (!fan_manual_override) {
        digitalWrite(FAN_RELAY_PIN, HIGH);
      }
      last_mqtt_publish_time = 0;
      logToBot("[SYSTEM] Auto Mode Deactivated.");
    }
    else if (strcmp(command, "sys_off") == 0) { 
      system_enabled = false; 
      auto_mode = false; 
      fan_manual_override = false;
      pump_manual_override = false;
      led_manual_override = false;
      pump_is_running = false;
      digitalWrite(PUMP_RELAY_PIN, HIGH); // ตัดอุปกรณ์กำลังทั้งหมด 100% (ปิดคือปิด)
      digitalWrite(FAN_RELAY_PIN, HIGH); 
      digitalWrite(LED_PIN, LOW); 
      last_mqtt_publish_time = 0;
      logToBot("[SYSTEM] System is OFF (!system_enabled). All power actuators shut down 100%. Standby Zero-Telemetry active.");
    }
    else if (strcmp(command, "sys_on") == 0) {
      system_enabled = true;
      fire_emergency = false; // ปลดล็อกสถานะภัยพิบัติหากมีคำสั่งเปิดระบบกลับเข้ามาใหม่
      fan_manual_override = false;
      pump_manual_override = false;
      led_manual_override = false;
      last_motion_detected_time = millis();
      last_mqtt_publish_time = 0;
      logToBot("[SYSTEM] Node 2 is now ONLINE and standing by.");
    }
    else if (strcmp(command, "enable_soil_rain") == 0) {
      soil_rain_sensors_enabled = true;
    }
    else if (strcmp(command, "disable_soil_rain") == 0) {
      soil_rain_sensors_enabled = false;
      digitalWrite(PUMP_RELAY_PIN, HIGH);
      pump_is_running = false;
    }
    
    // 🔒 คำสั่งเปลี่ยนสเตตัสโหมดล็อกคลังสินค้าเลิกงาน (สิงสถิตร่วมกับปุ่มกด Node 1)
    else if (strcmp(command, "lock_warehouse") == 0) {
      warehouse_locked = true;
      led_manual_override = false;
      digitalWrite(LED_PIN, LOW); // ดับไฟ LED คลังสินค้าทันทีเมื่อเปิดระบบล็อก
      last_mqtt_publish_time = 0;
    }
    else if (strcmp(command, "unlock_warehouse") == 0 || strcmp(command, "radar_cleared") == 0) {
      extern unsigned long intrusion_led_hold_until;
      warehouse_locked = false;
      intrusion_led_hold_until = 0;
      digitalWrite(LED_PIN, LOW);
      last_mqtt_publish_time = 0;
    }
    
    // 📈 คำสั่งซิงค์ปรับแต่งขีดจำกัด Threshold เรียลไทม์จาก Keypad บอร์ดหลัก
    else if (strcmp(command, "set_temp_limit") == 0) {
      threshold_temp_fan_on = doc["value"];
    }
    else if (strcmp(command, "set_soil_limit") == 0) {
      threshold_soil_pump_on = doc["value"];
    }
    // ⚙️ คำสั่งซิงค์ระบบออโต้เฉพาะส่วน (Selective Subsystems)
    else if (strcmp(command, "set_auto_subsystems") == 0) {
      if (doc.containsKey("auto_fan_temp")) auto_fan_temp = doc["auto_fan_temp"];
      if (doc.containsKey("auto_pump_soil")) auto_pump_soil = doc["auto_pump_soil"];
      if (doc.containsKey("auto_radar_servo")) auto_radar_servo = doc["auto_radar_servo"];
      if (doc.containsKey("auto_flame_sentinel")) auto_flame_sentinel = doc["auto_flame_sentinel"];
      if (doc.containsKey("auto_mq_gas_sentinel")) auto_mq_gas_sentinel = doc["auto_mq_gas_sentinel"];
      if (doc.containsKey("auto_pir_lighting")) auto_pir_lighting = doc["auto_pir_lighting"];
      last_mqtt_publish_time = 0;
      logToBot("[CONFIG] Node 2 Auto Subsystems Updated via MQTT.");
    }
  }
}

// ================= [ ฟังก์ชันวนลูปเชื่อมต่อสถานะคลาวด์โบรคเกอร์ MQTT (Non-blocking) ] =================
void reconnect() {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  static unsigned long last_node2_reconnect = 0;
  if (millis() - last_node2_reconnect < 5000) {
    return;
  }
  last_node2_reconnect = millis();

  String clientId = "ESP32-Node2-Environment-";
  clientId += String(random(0, 0xffff), HEX);
  if (client.connect(clientId.c_str())) {
    // รับเฉพาะคำสั่งควบคุม SMP_bot_commands เท่านั้น (ไม่รับ topic_status เพื่อไม่ให้วนลูปประมวลผลข้อมูลตัวเอง)
    client.subscribe(topic_bot_commands);
    logToBot("[NODE 2] Connected to HiveMQ Broker successfully.");
  }
}

// ================= [ ส่วนการตั้งค่าระบบและจัดตั้งพอร์ตฮาร์ดแวร์แรกเริ่ม ] =================
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0); // ปิดระบบ Brownout Reset ป้องกันบอร์ดรีบูตช่วงเริ่มระบบ
  Serial.begin(115200);
  
  // สั่ง Latch ระดับลอจิกเอาต์พุตให้ดับสนิทก่อนเปิดโหมด OUTPUT เพื่อป้องกันรีเลย์กระตุกติดแวบหนึ่งตอนเปิดสวิตช์
  digitalWrite(PUMP_RELAY_PIN, HIGH); // รีเลย์ Active LOW ดับสนิทที่สถานะ HIGH
  digitalWrite(FAN_RELAY_PIN, HIGH);  // รีเลย์ Active LOW ดับสนิทที่สถานะ HIGH
  digitalWrite(LED_PIN, LOW);         // ไฟ LED ดับสนิทที่สถานะ LOW
  
  // กำหนดระดับเอาต์พุตและขาพินระบบวงจรกำลัง
  pinMode(PUMP_RELAY_PIN, OUTPUT);
  pinMode(FAN_RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT); // ใช้ INPUT ปกติเพื่อให้รับสัญญาณ 3.3V จากโมดูล PIR ได้เต็มที่โดยไม่ถูกดึงลง
  
  // ย้ำสถานะดับสนิทอีกครั้งหลังเปิดโหมดพิน
  digitalWrite(PUMP_RELAY_PIN, HIGH);
  digitalWrite(FAN_RELAY_PIN, HIGH);
  digitalWrite(LED_PIN, LOW);
  
  // สตาร์ทเปิดโมดูลและเชื่อมต่อเครือข่าย
  dht.begin();
  setup_wifi();
  client.setServer(mqtt_broker, mqtt_port);
  client.setCallback(callback);
  client.setBufferSize(512); // ขยายบัฟเฟอร์ MQTT รองรับ JSON Telemetry ขนาดเต็ม
  
  // 🛡️ ตั้งค่าความปลอดภัยสำหรับอัปโหลดโค้ดข้ามอากาศโดยไม่ต้องต่อคอมพิวเตอร์ (ArduinoOTA)
  ArduinoOTA.setHostname("SMP-Warehouse-Node2");
  ArduinoOTA.setPassword("YOUR_OTA_PASSWORD_HERE");
  ArduinoOTA.begin();
  
  last_motion_detected_time = millis(); // ปักหมุดเวลาเริ่มต้นระบบประหยัดพลังงาน
}

/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 2 (Environment & Power Control)
 * บอร์ด: ESP32 (Standard)
 * ส่วนที่ 1: การประกาศไลบรารี, การกำหนดพินฮาร์ดแวร์ และโครงสร้างตัวแปรแชร์สถานะส่วนกลาง
 */

#include <WiFi.h>
#include <WiFiMulti.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h> 
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h" 

WiFiMulti wifiMulti;

// ================= [ โซนตั้งค่าเครือข่าย WiFi และ MQTT Broker ] =================
const char* mqtt_broker = "broker.hivemq.com";
const int   mqtt_port   = 1883;

const char* topic_bot_commands = "SMP_bot_commands";
const char* topic_status       = "SMP_status";
const char* topic_serial_logs  = "SMP_serial_logs";

WiFiClient espClient;
PubSubClient client(espClient);

// ================= [ โซนกำหนดพินอุปกรณ์ตามแผง Master Blueprint ] =================
#define DHT_PIN           14   
#define DHT_TYPE          DHT11
#define SOIL_PIN          32   
#define RAIN_PIN          33   
#define LDR_PIN           34   

#define PUMP_RELAY_PIN    25   
#define FAN_RELAY_PIN     26   
#define PIR_PIN           27   
#define LED_PIN           13   

// ================= [ การประกาศสร้างอินสแตนซ์วัตถุ (Object Instances) ] =================
DHT dht(DHT_PIN, DHT_TYPE);

// ================= [ แผงตัวแปรควบคุมสิทธิ์และสถานะการทำงานส่วนกลาง ] =================
bool system_enabled            = false; 
bool auto_mode                 = false; 
bool soil_rain_sensors_enabled = true;  
bool warehouse_locked          = false;
unsigned long intrusion_led_hold_until = 0; 
bool fire_emergency            = false; 
bool led_manual_override       = false; 
bool fan_manual_override       = false;
bool pump_manual_override      = false; 

// ================= [ แผงตัวแปรควบคุมระบบออโต้เฉพาะส่วน (Selective Subsystem Auto Flags) ] =================
bool auto_fan_temp        = true; // ควบคุมพัดลมอัตโนมัติตามอุณหภูมิ
bool auto_pump_soil       = true; // ควบคุมปั๊มน้ำอัตโนมัติตามความชื้นในดิน
bool auto_radar_servo     = true; // ควบคุมเซอร์โวเรดาร์อัตโนมัติ (Node 1)
bool auto_flame_sentinel  = true; // ระบบตรวจจับเปลวไฟอัตโนมัติ (Node 1)
bool auto_mq_gas_sentinel = true; // ระบบตรวจจับแก๊สอัตโนมัติ (Node 1)
bool auto_pir_lighting    = true; // ระบบเปิดไฟคลังอัตโนมัติตาม PIR (Node 2)

// ตัวแปรเก็บค่าเซนเซอร์ส่วนกลาง (ย้ายมาจาก Tab 3 เพื่อแก้ปัญหา Scope Error)
int current_temp        = 0;
int current_humid       = 0;
int current_soil_raw    = 4095;
int current_rain_raw    = 4095;
int current_light_raw   = 4095;
int current_pir_status  = LOW;

// ตัวแปรเก็บค่า Threshold ขีดจำกัดวิกฤต
float threshold_temp_fan_on    = 40.0;  
int threshold_soil_pump_on     = 3000;  
int threshold_soil_pump_off    = 1500;  
int threshold_ldr_dark         = 2500;  
int threshold_rain_heavy       = 1500;  

// ตัวแปรบริหารเวลาระบบและหน่วยความจำจับเวลา
unsigned long last_mqtt_publish_time = 0;
unsigned long last_pump_check_time   = 0;
unsigned long last_motion_detected_time = 0;
unsigned long last_soil_pump_cooldown_time = 0;
unsigned long manual_led_off_cooldown_until = 0;

bool pump_is_running = false; 

const unsigned long PIR_TIMEOUT_LIMIT     = 60000; 
const unsigned long PUMP_RUNNING_INTERVAL = 30000; 
const unsigned long PUMP_COOLDOWN_LIMIT   = 10000; // ปรับลดเป็น 10 วินาทีตามใจท่านประธาน

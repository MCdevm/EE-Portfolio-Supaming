/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 1 (The Boss)
 * บอร์ด: ESP32-S3 N16R8
 * หน้าที่: Gateway ศูนย์กลางคลังสินค้า, หน้าจอ TFT เมนูระบบควบคุมหลัก, เรดาร์ความปลอดภัย 180 องศา (0° - 180°) และระบบ Interlocking
 * ส่วนที่ 1: การประกาศไลบรารี, การกําหนดพินฮาร์ดแวร์ และตัวแปรแชร์สถานะระบบส่วนกลาง
 */

#include <WiFi.h>
#include <WiFiMulti.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Keypad.h>
#include <Preferences.h>

Preferences prefs;
void save_security_to_nvs();
void load_security_from_nvs();

WiFiMulti wifiMulti;

// Custom lightweight servo controller using native LEDC to bypass ESP32Servo library startup delay bug on ESP32-S3
class ESP32S3Servo {
private:
    int _pin;
    int _channel;
public:
    ESP32S3Servo() {
        _pin = -1;
        _channel = 7; // Use LEDC channel 7 to avoid conflicts
    }
    void attach(int pin) {
        _pin = pin;
        #if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
        ledcAttach(_pin, 50, 13); // ใช้ความละเอียด 13 บิต (เสถียรที่สุดสำหรับ 50Hz)
        #else
        ledcSetup(_channel, 50, 13);
        ledcAttachPin(_pin, _channel);
        #endif
    }
    void write(int angle) {
        if (_pin == -1) return;
        if (angle < 0) angle = 0;
        if (angle > 180) angle = 180;
        // แผนผังมุม 0-180 องศา เป็นค่าความกว้างพัลส์ 0.5ms - 2.5ms (ค่าสเต็ป 205 ถึง 1024 ในความละเอียด 13 บิต)
        int duty = map(angle, 0, 180, 205, 1024);
        #if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
        ledcWrite(_pin, duty);
        #else
        ledcWrite(_channel, duty);
        #endif
    }
};

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h> // ไลบรารีขับจอภาพอุตสาหกรรม IPS TFT 1.69 นิ้ว

// ================= [ โซนตั้งค่าเครือข่าย WiFi และ MQTT Broker ] =================
const char* mqtt_broker = "broker.hivemq.com";
const int   mqtt_port   = 1883;

WiFiClient espClient;
PubSubClient client(espClient);

// ================= [ โซนกําหนดพินอุปกรณ์ตาม Master Blueprint ] =================
// 🛡️ กฎเหล็กอุตสาหกรรม: ห้ามตั้งค่าหรือต่อสายอุปกรณ์ใดๆ กับ Strapping Pins (GPIO 0, 45, 46) ตอนบูตระบบเด็ดขาด

// 1. ปุ่มกดควบคุมระบบโรงงาน 4 ปุ่ม (เปิดใช้สถานะ Internal Pull-up ในโค้ด)
#define BTN_EMERGENCY     1
#define BTN_RESET         2
#define BTN_MODE          35
#define BTN_ON_OFF        36

// 2. เซนเซอร์ตรวจสอบภัยพิบัติร้ายแรงและความปลอดภัยขั้นสูง
#define FLAME_PIN         3    // รับสัญญาณ Digital Input จากเซนเซอร์ตรวจจับเปลวไฟ (3.3V)
#define MQ2_PIN           4    // รับสัญญาณควัน/แก๊สรั่ว (Analog ขา AO ต้องผ่านวงจร Divider 1k/2k ลงกราวด์)

// 3. ระบบส่งสัญญาณเตือนภัย และโมดูล RGB LED แสดงผลสถานะภาพรวม
#define BUZZER_PIN        5    // ขาควบคุม Active Buzzer 5V (ต้องต่อผ่านตัวต้านทาน 220Ω ป้องกันพินเสียหาย)
#define RGB_LED_R         40   
#define RGB_LED_G         41   
#define RGB_LED_B         42   

// 4. กลไกระบบเรดาร์รักษาความปลอดภัย (เซอร์โวมอเตอร์ + เซนเซอร์อัลตราโซนิก)
#define RADAR_SERVO_PIN   8    
#define ULTRA_TRIG_PIN    6    
#define ULTRA_ECHO_PIN    7    

// 5. ระบบบัสสัญญาณ SPI ร่วม (Shared SPI Bus Layout)
#define SPI_MOSI          11
#define SPI_SCK           12
#define SPI_MISO          13

// 6. หน้าจอแสดงผลกราฟิกสี TFT LCD 1.69 นิ้ว รหัส ST7789 (ต่อสายตรงรับสัญญาณด้านเดียว)
#define TFT_RES           15
#define TFT_DC            16
#define TFT_CS            17
#define TFT_BLK           18   // ขาควบคุมระบบไฟ Backlight เปิด-ปิดหน้าจอประหยัดพลังงาน

// 7. โมดูลเครื่องอ่านบัตรคีย์การ์ดยืนยันตน RFID RC522 (เกาะระบบบัส SPI ร่วม)
#define RFID_RST          9
#define RFID_SDA          10   // ขาทำหน้าที่เป็น SS / Chip Select ของ RFID

// แปะเพิ่มใน Tab 1 เพื่อสร้างสีเทาเข้มขึ้นมาเองในสารบบ
#define ST77XX_DARKGREY 0x39E7

// 8. แผงปุ่มกด Matrix Keypad 4x4 สําหรับระบบเมนู
const byte ROWS = 4;
const byte COLS = 4;
char hexaKeys[ROWS][COLS] = {
  {'D', 'C', 'B', 'A'},
  {'#', '9', '6', '3'},
  {'0', '8', '5', '2'},
  {'*', '7', '4', '1'}
};
byte rowPins[ROWS] = {19, 20, 21, 47};
byte colPins[COLS] = {48, 37, 38, 39};

// ================= [ การประกาศสร้างอินสแตนซ์วัตถุ (Object Instances) ] =================
Keypad customKeypad = Keypad(makeKeymap(hexaKeys), rowPins, colPins, ROWS, COLS);
MFRC522 rfid(RFID_SDA, RFID_RST);
ESP32S3Servo radarServo;
Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RES);

// ================= [ ตารางหน่วยความจำแชร์สถานะระบบส่วนกลาง (Global States) ] =================
// 1. ระบบ Interlocking ล็อกความปลอดภัยโรงงานหลัก
bool system_online    = false; // เริ่มต้นในโหมด Standby ทุกครั้งที่เปิดสวิตช์จ่ายไฟ
bool emergency_active = false;
char emergency_reason[16] = "MANUAL";
bool auto_mode        = false;
bool warehouse_locked = false;
bool standby_screen_needs_clear = true;
bool force_tft_state_redraw     = true;
bool reset_ready_banner_active  = false;
unsigned long emergency_reset_cooldown_until = 0; // ช่วงเวลาผ่อนผัน 10 วินาทีหลังกด Reset ป้องกันแก๊สค้างในตะแกรง MQ-2 ทริกเกอร์ซ้ำ

// 2. ข้อมูลความปลอดภัยระบบยืนยันตัวตน (Authentication Settings)
char master_password[32] = "YOUR_PASSCODE_HERE";
String allowed_rfid_uid  = "YOUR_RFID_UID_HERE";
String keypad_buffer     = "";
bool access_granted_state = false;
unsigned long welcome_timer = 0;

// 3. พารามิเตอร์เทเลเมทรีเซนเซอร์ (แชร์ข้อมูลข้ามโหนดผ่าน Wi-Fi / MQTT และกล้อง AI)
float env_temperature = 0.0;
float env_humidity    = 0.0;
int env_soil_raw      = 0;
int env_rain_raw      = 4095;
int env_light_raw     = 0;
bool env_pir_status   = false;
int current_stock_count = 0;
bool motion_alert_active = false;
bool node2_motion_alert  = false;
bool camera_person_alert = false;
char ntp_time_str[10] = "--:--:--";
bool m7_waiting_snapshot = false;

// 4. ค่าขีดจำกัดวิกฤต (Customizable Thresholds) ปรับแต่งเรียลไทม์ผ่านปุ่มกดหน้าจอได้
float cfg_temp_fan_on   = 40.0;
int cfg_soil_pump_on    = 3000;
int cfg_mq2_gas_limit   = 2500; // ค่าขีดจำกัดแก๊สรั่ว MQ2 (Default: 2500 ตามสเกล 12-bit ADC อากาศปกติ ~1600)
uint8_t default_rgb_r   = 0;   // สีสถานะปกติ (Default User State ปรับแต่งได้)
uint8_t default_rgb_g   = 255; // เริ่มต้นกำหนดเป็นสีเขียวจากโรงงาน
uint8_t default_rgb_b   = 0;

// 5. ระบบบริหารจัดการเมนูควบคุมหน้าจอ TFT ST7789
int current_menu_mode   = 0;    // 0: หน้า Homeหลัก, 1-7: โหมดการทำงานเมนูย่อยตามเงื่อนไขโปรเจกต์
unsigned long last_camera_packet_time = 0; // เก็บบันทึกเวลาสัญญาณจากกล้อง AI ล่าสุด

// 6. ตัวแปรนาฬิกาควบคุมการสแกนเรดาร์ 180 องศา (0° - 180°) แบบ Non-blocking
int radar_current_angle   = 0;
bool radar_moving_forward = true;
unsigned long last_radar_scan_time = 0;
unsigned long last_radar_buzzer_time = 0;
bool radar_alert_triggered = false;
const int radar_critical_distance = 12; // ระยะวิกฤตตรวจจับวัตถุ/ผู้บุกรุก < 12 ซม. (ทำงานทุกโหมดเมื่อระบบออนไลน์)

// 7. ตัวแปรแชร์ข้ามเมนูสำหรับการควบคุมแมนนวลและนาฬิกาเรดาร์
bool m1_pump_status = false;
bool m1_fan_status  = false;
bool m1_led_status  = false;
unsigned long last_radar_unlock_time = 0;
unsigned long buzzer_stop_time = 0;

// 8. ตัวแปรสำหรับเก็บรูปภาพสดจากกล้อง AI
uint16_t last_captured_image[19200]; // 160 * 120 pixels
bool has_captured_image = false;

// 9. ตัวแปรระบบเลือกเปิด-ปิดออโต้เฉพาะส่วน (Selective Subsystem Auto Flags)
bool auto_fan_temp        = true; // ควบคุมพัดลมอัตโนมัติตามอุณหภูมิ
bool auto_pump_soil       = true; // ควบคุมปั๊มน้ำอัตโนมัติตามความชื้นในดิน
bool auto_radar_servo     = true; // ควบคุมเซอร์โวเรดาร์อัตโนมัติ (Node 1)
bool auto_flame_sentinel  = true; // ระบบตรวจจับเปลวไฟอัตโนมัติ (Node 1)
bool auto_mq_gas_sentinel = true; // ระบบตรวจจับแก๊สอัตโนมัติ (Node 1)
bool auto_pir_lighting    = true; // ระบบเปิดไฟคลังอัตโนมัติตาม PIR (Node 2)
bool m1_in_subsys_menu    = false; // อยู่ในเมนูย่อยเลือกปิดระบบออโต้หรือไม่
int m1_selected_subsys    = 0;     // ดัชนีระบบที่เลือกในเมนูย่อย (0-5)

void beep_buzzer(unsigned long duration) {
  digitalWrite(BUZZER_PIN, HIGH);
  buzzer_stop_time = millis() + duration;
}

// ฟังก์ชันระงับไฟ Built-in LED โดยไม่รบกวน GPIO 48 ที่ใช้งานเป็น Matrix Keypad Col 0
void suppress_builtin_led() {
  // ข้อควรระวังระดับฮาร์ดแวร์: GPIO 48 คือ colPins[0] ของ Keypad (ปุ่ม 'D', '#', '0', '*')
  // ห้ามเรียก neopixelWrite(48, ...) เด็ดขาด เพราะจะผูกโมดูล RMT เข้ากับ GPIO 48 ทำให้การสแกนคีย์บอร์ดล้มเหลว
  #if defined(LED_BUILTIN) && (LED_BUILTIN != 48)
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  #endif
}

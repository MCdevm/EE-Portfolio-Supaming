/*
 * โปรเจกต์: Smart Warehouse System (SMP Project) - Node 3 (Display & On-site Actuator)
 * บอร์ด: Arduino Uno R3
 * แท็บที่ 1: การประกาศไลบรารี, การกำหนดพินฮาร์ดแวร์ และโครงสร้างตัวแปรแชร์สถานะส่วนกลาง (Global Variables)
 */

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <TM1637Display.h>
#include <Stepper.h>
#include <RtcDS1302.h> // เรียกใช้ไลบรารี RTC by Makuna ที่ติดตั้งผ่าน Library Manager

// ================= [ โซนกำหนดพินอุปกรณ์ฮาร์ดแวร์ตามผังโรงงาน Master Blueprint ] =================
#define TM1637_CLK        2
#define TM1637_DIO        3

#define RTC_RST_PIN       4  
#define RTC_DAT_PIN       5  
#define RTC_CLK_PIN       6  

#define STEP_IN1          8
#define STEP_IN2          9
#define STEP_IN3          10
#define STEP_IN4          11

#define LCD_ADDR          0x27
#define LCD_COLS          16
#define LCD_ROWS          2

// ตัวแปรคงที่กำหนดจำนวนก้าว (แก้ไขจุดที่ระบบแจ้งเตือนว่าไม่พบตัวแปรเรียบร้อยแล้ว)
const int STEPS_PER_REV = 2048; 

// ================= [ การประกาศสร้างอินสแตนซ์วัตถุ (Object Instances) ] =================
LiquidCrystal_I2C lcd(LCD_ADDR, LCD_COLS, LCD_ROWS);
TM1637Display display(TM1637_CLK, TM1637_DIO);

// จัดการโครงสร้างสายสัญญาณ 3 เส้นสำหรับโมดูล DS1302 ของ Makuna
ThreeWire myWire(RTC_DAT_PIN, RTC_CLK_PIN, RTC_RST_PIN); 
RtcDS1302<ThreeWire> Rtc(myWire); 

// สลับขาพินคู่กลางขับเฟืองสเต็ปเปอร์มอเตอร์เดินเรียบ
Stepper myStepper(STEPS_PER_REV, STEP_IN1, STEP_IN3, STEP_IN2, STEP_IN4);

// ================= [ แผงตัวแปรควบคุมและเก็บบัฟเฟอร์ข้อมูลส่วนกลาง ] =================
int totalBottleCount = 0;

String marquee_msg = "SMP System Offline - Standby...     ";
int marquee_start_pos = 0;

String input_buffer = "";
bool command_received = false;
bool is_system_online = false;
bool is_warehouse_locked = false; 
bool is_emergency_active = false; 
String m3_time_str = "--:--";

float m3_temp = 0.0;
float m3_humidity = 0.0;
bool m3_pir_intruder = false;
bool m3_gas_alert = false;
bool m3_flame_alert = false;
bool m3_manual_estop = false;
int m3_env_alert = 0; // 0=none, 1=overheat, 2=humidity, 3=soil dry, 4=heavy rain

int stepper_target_steps = 0; 
int stepper_speed_rpm    = 10; 
bool stepper_continuous  = false;
bool stepper_direction_cw = true; 

unsigned long last_marquee_update_time = 0;
unsigned long last_stepper_run_time    = 0;
unsigned long last_serial_watchdog_time = 0; 

const unsigned long MARQUEE_SPEED_INTERVAL = 350;

// ฟังก์ชันตัดไฟขดลวดสเต็ปเปอร์มอเตอร์ทั้งหมดทันทีเพื่อป้องกันมอเตอร์และไดรเวอร์ ULN2003 ร้อน
void stop_stepper() {
  stepper_continuous = false;
  stepper_target_steps = 0;
  digitalWrite(STEP_IN1, LOW);
  digitalWrite(STEP_IN2, LOW);
  digitalWrite(STEP_IN3, LOW);
  digitalWrite(STEP_IN4, LOW);
}

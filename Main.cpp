#include <WiFi.h>
#include <Wire.h>
#include "DFRobot_C4001.h"
#include <DFRobot_SGP40.h>
#include <DFRobot_DHT11.h>
#include <LiquidCrystal_I2C.h>

// I2C pins
const byte SDAP = 21;
const byte SCLP = 22;

// DHT sensor pin
const byte DHPin = 4;

// Buzzer pin
const byte buzzer = 26;

float distanceCm = 0.0;
float tempC = 22.0;
float humidity = 45.0;
uint16_t vocIndex = 100;
bool personPresent = false;

unsigned long focusSeconds = 0;
unsigned long slouchStartMs = 0;
unsigned long lastTickMs = 0;

// cant pass this
const float SLOUCH_DIST_CM = 40.0;  
const float MAX_DESK_DIST_CM = 120.0; 
const float MAX_TEMP_C = 27.0;  
const float MAX_HUMIDITY = 70.0;  
const uint16_t MAX_VOC = 150;
const unsigned long SLOUCH_DELAY_MS = 10000; 
const unsigned long POMODORO_SEC = 25 * 60;

// Objects and stuff
LiquidCrystal_I2C lcd(0x27, 20, 4); 
DFRobot_C4001_I2C radar(&Wire, 0x2A);
DFRobot_SGP40 sgp40(&Wire);
DFRobot_DHT11 dht11;

// States and stuff
enum DeskState { AWAY, FOCUSED, SLOUCH_ALERT, AIR_ALERT, TEMP_ALERT, HUM_ALERT, BREAK_DONE };
DeskState currentState = AWAY;

void chimeAlert(int freq, int durationMs) {
  tone(buzzer, freq, durationMs);
}


// incredibly annoying to shut up the compiler
String statehandling(){
  switch(currentState){
    case AWAY:         return "Not at desk   ";
    case FOCUSED:      return "At desk       ";
    case SLOUCH_ALERT: return "SLOUCHING OVER";
    case AIR_ALERT:    return "BAD AIR       ";
    case TEMP_ALERT:   return "BAD TEMP      ";
    case HUM_ALERT:    return "BAD HUMIDITY  ";
    case BREAK_DONE:   return "break time    ";
    default:           return "on it         ";
  }
}

void updateLCD() {
  unsigned long mins = focusSeconds / 60;
  unsigned long secs = focusSeconds % 60;

  //  Current Mode
  lcd.setCursor(0, 0);
  lcd.print("MODE: ");
  lcd.print(statehandling());

  // Posture Distance
  char line1[21];
  snprintf(line1, sizeof(line1), "TIME:%02lu:%02lu DST:%3.0fcm", mins, secs, distanceCm);
  lcd.setCursor(0, 1);
  lcd.print(line1);

  //Air Quality
  char line2[21];
  snprintf(line2, sizeof(line2), "VOC INDEX: %3u     ", vocIndex);
  lcd.setCursor(0, 2);
  lcd.print(line2);

  // Climate 
  char line3[21];
  snprintf(line3, sizeof(line3), "TEMP:%2.0fC   HUM:%2.0f%%  ", tempC, humidity);
  lcd.setCursor(0, 3);
  lcd.print(line3);
}


void setup() {
  Serial.begin(115200);
  Wire.begin(SDAP, SCLP);

  pinMode(buzzer, OUTPUT);
  pinMode(DHPin, INPUT_PULLUP);

  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("desk focus station");
  lcd.setCursor(0, 1);
  lcd.print("turning on");

  while (!radar.begin()) {
    Serial.println("waiting for C4001 radar");
    delay(500);
  }
  radar.setSensorMode(eSpeedMode);

  // sgp40 warmup 
  while (!sgp40.begin(1000)) {
    Serial.println("waiting for SGP40 air sensor");
    delay(500);
  }

  lcd.clear();
  Serial.println("everything works");
}

void loop() {

  unsigned long now = millis();
  if (now - lastTickMs >= 1000) {
    lastTickMs = now;

    // reading DHT11
    dht11.read(DHPin);
    tempC = dht11.temperature;
    humidity = dht11.humidity;

    // reading air quality 
    sgp40.setRhT(humidity, tempC);
    vocIndex = sgp40.getVoclndex();

    // reading radar thing
    sSensorStatus_t status = radar.getStatus();
    if(status.workStatus == 1 && radar.getTargetNumber() > 0){
      distanceCm = radar.getTargetRange() * 100.0;
      personPresent = (distanceCm > 5.0 && distanceCm <= MAX_DESK_DIST_CM);
    }else{
      personPresent = false;
      distanceCm = 0.0;
    }

    // process the states or something breaks somehow
    bool badAir  = (vocIndex > MAX_VOC);
    bool badTemp = (tempC > MAX_TEMP_C);
    bool badHum  = (humidity > MAX_HUMIDITY);

    // this working was a genuine miracle its not being touched
    if (!personPresent) {
      currentState = AWAY;
      slouchStartMs = 0;
    } else if (focusSeconds >= POMODORO_SEC) {
      currentState = BREAK_DONE;
      chimeAlert(880, 150);
    } else if (distanceCm < SLOUCH_DIST_CM) {
      if (slouchStartMs == 0) slouchStartMs = now;
      if (now - slouchStartMs >= SLOUCH_DELAY_MS) {
        currentState = SLOUCH_ALERT;
        chimeAlert(600, 120);
      }
    } else if (badAir) {
      slouchStartMs = 0;
      currentState = AIR_ALERT;
      chimeAlert(500, 100);
    } else if (badTemp) {
      slouchStartMs = 0;
      currentState = TEMP_ALERT;
      chimeAlert(450, 100);
    } else if (badHum) {
      slouchStartMs = 0;
      currentState = HUM_ALERT;
      chimeAlert(400, 100);
    } else {
      slouchStartMs = 0;
      currentState = FOCUSED;
      focusSeconds++;
    }

    // updating screen
    updateLCD();
    Serial.printf("[STATE: %-14s] Dist:%5.1fcm | VOC:%3u | Temp:%2.0fC | Hum:%2.0f%% | Focus:%02lu:%02lu\n",statehandling().c_str(), distanceCm, vocIndex, tempC, humidity, focusSeconds / 60, focusSeconds % 60);
  }
}

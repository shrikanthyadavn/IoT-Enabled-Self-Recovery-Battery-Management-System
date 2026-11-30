/*
  Soft-start PWM ramp for Smart BMS (ESP32 + P55NF06 + INA219 + DS18B20 + I2C LCD)
  - Uses ESP32 LEDC PWM on MOSFET gate pin
  - Ramp steps: 10,20,40,60,80,100 %
  - At each step it waits & averages INA219 current and checks bus voltage
  - If any safety violation occurs it steps back or cuts off
  - Displays: Voltage, Temp, State, PWM% and Current on 16x2 I2C LCD
*/

#include <WiFi.h>
#include <FirebaseESP32.h>
#include <Wire.h>
#include <Adafruit_INA219.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <LiquidCrystal_I2C.h>

/* ------------ WIFI ------------ */
#define WIFI_SSID "V2109"
#define WIFI_PASSWORD "987654321"

/* --------- FIREBASE ----------- */
#define FIREBASE_HOST "smart-bms-monitor-default-rtdb.asia-southeast1.firebasedatabase.app"
#define FIREBASE_AUTH "YOUR_DATABASE_SECRET"

/* -------- FIREBASE OBJECTS ---- */
FirebaseData fbdo;
FirebaseConfig config;
FirebaseAuth auth;

// ----- Pins -----
#define SDA_PIN 21
#define SCL_PIN 22
#define ONE_WIRE_BUS 4
const int MOSFET_PIN = 16;   // Gate pin to MOSFET

// ----- Devices -----
Adafruit_INA219 ina219;
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature ds18b20(&oneWire);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ----- Voltage Limits -----
const float NORMAL_LOW_VOLT  = 3.8;   // voltage must stay ABOVE this (cut if <=)
const float NORMAL_HIGH_VOLT = 4.2;   // voltage must stay BELOW this (cut if >=)
const float HYSTERESIS = 0.05;        // 50 mV hysteresis for restore check

// Other safety limits
const float MAX_CURRENT_MA = 2000.0;    // maximum allowable current in mA
const float MAX_TEMP_C     = 60.0;      // safety temp in Celsius

// PWM (LEDC)
const int PWM_FREQ = 1000;   // 1 kHz recommended
const int PWM_RES = 10;      // 10-bit resolution (0..1023)
const int PWM_MAX = (1<<PWM_RES) - 1; // 1023

// Soft-start ramp steps (percentage)
const int rampSteps[] = {10, 20, 40, 60, 80, 100};
const int rampCount = sizeof(rampSteps) / sizeof(rampSteps[0]);

// Timing & averaging
const unsigned long STEP_SETTLE_MS = 1000;
const unsigned int AVG_SAMPLES = 8;
const unsigned long SAMPLE_INTERVAL_MS = 120;
const unsigned long LOOP_MS = 800;

// State
bool mosfetOn = true;
int currentPwmPercent = 100;

// helpers
void setPwmPercent(int pct) {
  if (pct <= 0) {
    ledcWrite(MOSFET_PIN, 0); // v3.x API uses pin
    currentPwmPercent = 0;
  } else if (pct >= 100) {
    ledcWrite(MOSFET_PIN, PWM_MAX);
    currentPwmPercent = 100;
  } else {
    int duty = map(pct, 0, 100, 0, PWM_MAX);
    ledcWrite(MOSFET_PIN, duty);
    currentPwmPercent = pct;
  }
}

void mosfetCut() {
  setPwmPercent(0);
  mosfetOn = false;
  digitalWrite(MOSFET_PIN, LOW);
}

void mosfetFullOn() {
  setPwmPercent(100);
  mosfetOn = true;
}

float avgCurrent_mA() {
  float sum = 0.0;
  int valid = 0;
  for (int i = 0; i < AVG_SAMPLES; ++i) {
    float c = ina219.getCurrent_mA();
    if (!isnan(c)) { sum += c; valid++; }
    delay(SAMPLE_INTERVAL_MS);
  }
  if (valid == 0) return NAN;
  return sum / valid;
}

void sendToFirebase(float busV, float tempC, float cur_mA, bool stateOn, int pwmPercent) {
  Firebase.setFloat(fbdo, "/SmartBMS/voltage", busV);
  Firebase.setFloat(fbdo, "/SmartBMS/current_mA", cur_mA);
  Firebase.setFloat(fbdo, "/SmartBMS/temperature", tempC);
  Firebase.setString(fbdo, "/SmartBMS/mosfet_state", stateOn ? "ON" : "CUT");
  Firebase.setInt(fbdo, "/SmartBMS/pwm_percent", pwmPercent);
}

void setup() {
  Serial.begin(115200);
  delay(100);

  /* WIFI */
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi connected. IP: ");
  Serial.println(WiFi.localIP());

  /* FIREBASE */
  config.database_url = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  Wire.begin(SDA_PIN, SCL_PIN);

  ds18b20.begin();
  lcd.init();
  lcd.backlight();

  pinMode(MOSFET_PIN, OUTPUT);
  digitalWrite(MOSFET_PIN, LOW);

  // New LEDC API in ESP32 v3.x
  ledcAttach(MOSFET_PIN, PWM_FREQ, PWM_RES);

  if (!ina219.begin()) {
    Serial.println("INA219 not found - continuing but display will show error");
  }

  mosfetFullOn();
  delay(200);
  Serial.println("Smart BMS + Firebase Started");
}

void displayStatus(float busV, float tempC, float cur_mA, bool stateOn, int pwmPercent) {
  lcd.clear();
  char line1[17];
  char line2[17];

  snprintf(line1, 17, "V:%.2fV T:%.0fC", busV, tempC);
  const char* st = stateOn ? "ON " : "CUT";
  snprintf(line2, 17, "%s P:%3d%% I:%4.0fm", st, pwmPercent, cur_mA);

  lcd.setCursor(0,0); lcd.print(line1);
  lcd.setCursor(0,1); lcd.print(line2);
  
  // Send to Firebase
  sendToFirebase(busV, tempC, cur_mA, stateOn, pwmPercent);
}

void loop() {
  Wire.beginTransmission(0x40);
  if (Wire.endTransmission() != 0) {
    mosfetCut();
    displayStatus(0.0, 0.0, 0.0, false, 0);
    Serial.println("INA219 missing - MOSFET CUT");
    delay(LOOP_MS);
    return;
  }

  float busV = ina219.getBusVoltage_V();
  float current_mA = ina219.getCurrent_mA();
  ds18b20.requestTemperatures();
  float tempC = ds18b20.getTempCByIndex(0);

  bool immediateError = false;
  if (isnan(busV)) immediateError = true;
  if (isnan(current_mA)) current_mA = 0.0;
  if (isnan(tempC)) tempC = 0.0;

  if (busV <= NORMAL_LOW_VOLT || busV >= NORMAL_HIGH_VOLT) immediateError = true;
  if (fabs(current_mA) >= MAX_CURRENT_MA) immediateError = true;
  if (tempC >= MAX_TEMP_C) immediateError = true;

  if (immediateError) {
    mosfetCut();
    displayStatus(busV, tempC, current_mA, false, 0);
    Serial.println("Immediate safety violation -> CUT");
    delay(LOOP_MS);
    return;
  }

  if (!mosfetOn) {
    if ((busV > (NORMAL_LOW_VOLT + HYSTERESIS)) && (busV < (NORMAL_HIGH_VOLT - HYSTERESIS))) {
      Serial.println("Starting soft-start ramp (restore)");
      bool rampFailed = false;
      int lastSafePercent = 0;

      for (int i = 0; i < rampCount; ++i) {
        int pct = rampSteps[i];
        setPwmPercent(pct);
        delay(STEP_SETTLE_MS);

        float avgI = avgCurrent_mA();
        float readV = ina219.getBusVoltage_V();
        ds18b20.requestTemperatures();
        float readT = ds18b20.getTempCByIndex(0);

        Serial.printf("Ramp step %d%% V=%.2f Iavg=%.1f T=%.1f\n", pct, readV, avgI, readT);

        if (isnan(avgI)) avgI = 0;
        if (readV <= NORMAL_LOW_VOLT || readV >= NORMAL_HIGH_VOLT || fabs(avgI) >= MAX_CURRENT_MA || readT >= MAX_TEMP_C) {
          if (lastSafePercent > 0) {
            Serial.println("Violation during ramp -> stepping back");
            setPwmPercent(lastSafePercent);
            rampFailed = true;
            break;
          } else {
            Serial.println("Severe violation at first step -> CUT");
            rampFailed = true;
            break;
          }
        } else {
          lastSafePercent = pct;
          delay(200);
        }
      }

      if (!rampFailed) {
        mosfetFullOn();
        Serial.println("Soft-start complete: FULL ON");
      } else {
        mosfetCut();
        Serial.println("Ramp failed -> MOSFET CUT");
      }
    } else {
      mosfetCut();
      displayStatus(busV, tempC, current_mA, false, 0);
      Serial.println("Voltage not in restore window - remain CUT");
      delay(LOOP_MS);
      return;
    }
  }

  if (mosfetOn && currentPwmPercent < 100) {
    setPwmPercent(100);
  }
  displayStatus(busV, tempC, current_mA, mosfetOn, currentPwmPercent);
  Serial.printf("V=%.2f I=%.1f T=%.1f STATE=%s PWM%%=%d\n",
                busV, current_mA, tempC, mosfetOn ? "ON" : "CUT", currentPwmPercent);

  delay(LOOP_MS);
}

#include <WiFi.h>
#include <FirebaseESP32.h>

/* ---------- WIFI ---------- */
#define WIFI_SSID "YOUR_HOTSPOT_NAME"
#define WIFI_PASSWORD "YOUR_HOTSPOT_PASSWORD"

/* -------- FIREBASE -------- */
#define FIREBASE_HOST "smart-bms-monitor-default-rtdb.asia-southeast1.firebasedatabase.app"
#define FIREBASE_AUTH "YOUR_DATABASE_SECRET"

/* ------- OBJECTS ---------- */
FirebaseData fbdo;
FirebaseConfig config;
FirebaseAuth auth;

/* ---- SIMULATED DATA ---- */
float voltage = 3.95;
float temperature = 36.0;

/* ---- PREDICTIVE VARIABLES ---- */
float lastVoltage = 3.95;
int fluctCount = 0;
unsigned long fluctStartTime = 0;

String systemState = "NORMAL";

/* ---- THRESHOLDS ---- */
#define VOLT_FLUCT_THRESHOLD 0.08
#define FLUCT_LIMIT_WARNING 4
#define FLUCT_LIMIT_CRITICAL 8
#define FLUCT_TIME_LIMIT 30000   // 30 sec

void setup() {
  Serial.begin(115200);
  delay(3000);

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  config.database_url = FIREBASE_HOST;
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  Serial.println("Predictive system started");
}

void loop() {

  /* ---- NORMAL BEHAVIOUR ---- */
  voltage += random(-5, 6) * 0.005;
  voltage = constrain(voltage, 3.8, 4.1);

  /* ---- INTENTIONAL DISTURBANCE (for testing) ---- */
  if (random(0, 10) > 7) {
    voltage += random(-15, 16) * 0.01;  // big jumps
  }

  /* ---- FLUCTUATION DETECTION ---- */
  if (abs(voltage - lastVoltage) > VOLT_FLUCT_THRESHOLD) {
    fluctCount++;
    if (fluctCount == 1) {
      fluctStartTime = millis();
    }
  }

  /* ---- STATE DECISION ---- */
  if (fluctCount >= FLUCT_LIMIT_CRITICAL &&
      millis() - fluctStartTime > FLUCT_TIME_LIMIT) {
    systemState = "CRITICAL";
  }
  else if (fluctCount >= FLUCT_LIMIT_WARNING) {
    systemState = "WARNING";
  }
  else {
    systemState = "NORMAL";
  }

  /* ---- RESET IF STABLE AGAIN ---- */
  if (abs(voltage - lastVoltage) < 0.03) {
    if (millis() - fluctStartTime > 15000) {
      fluctCount = 0;
      systemState = "NORMAL";
    }
  }

  lastVoltage = voltage;

  /* ---- SEND TO FIREBASE ---- */
  Firebase.setFloat(fbdo, "/SmartBMS/voltage", voltage);
  Firebase.setInt(fbdo, "/SmartBMS/fluctuations", fluctCount);
  Firebase.setString(fbdo, "/SmartBMS/state", systemState);

  /* ---- SERIAL DEBUG ---- */
  Serial.print("V: ");
  Serial.print(voltage);
  Serial.print(" | Fluct: ");
  Serial.print(fluctCount);
  Serial.print(" | State: ");
  Serial.println(systemState);

  delay(5000);
}

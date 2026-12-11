#define BLYNK_TEMPLATE_ID "YOUR_BLYNK_TEMPLATE_ID"
#define BLYNK_TEMPLATE_NAME "Smart Irrigation"
#define BLYNK_AUTH_TOKEN "YOUR_BLYNK_AUTH_TOKEN"
#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <time.h>

// ====================== PINS (ADC1 SAFE FOR WI-FI) ======================
const int SOIL_PIN          = 34;  // ADC1_CH6 - Soil Moisture
const int LDR_PIN           = 35;  // ADC1_CH7 - Photoresistor (LDR)
const int EC_PIN            = 32;  // ADC1_CH4 - EC / TDS Sensor
const int PH_PIN            = 33;  // ADC1_CH5 - pH Sensor

const int PUMP_PIN          = 26;  // Main Water Pump Relay
const int NUTRIENT_PUMP_PIN = 18;  // NPK Nutrient Dosing Relay
const int PH_PUMP_PIN       = 19;  // pH-Down Dosing Relay
const int RED_LED           = 27;  // Standby / Lockout LED
const int GREEN_LED         = 25;  // Active Irrigation LED
const int BUZZER_PIN        = 15;  // Audible Dosing / Safety Alert Buzzer

const int BTN_CROP_PIN      = 13;  // Hardware Pushbutton: Cycle Crop
const int BTN_AI_PIN        = 14;  // Hardware Pushbutton: Ask Gemini AI

// ====================== WIFI CREDENTIALS ======================
// Use "Wokwi-GUEST" with "" password when testing in Wokwi Simulator
char ssid[] = "YOUR_WIFI_SSID";
char pass[] = "YOUR_WIFI_PASSWORD";

// ====================== CROP FERTIGATION PROFILES ======================
struct Crop {
  const char* name;
  int minMoisture;   // Minimum soil moisture (%)
  float targetEC;    // Target Electrical Conductivity (mS/cm)
  float targetPH;    // Target optimal pH
};

Crop crops[5] = {
  {"Rice Paddy", 65, 1.2, 6.0},
  {"Tomato",     55, 2.2, 6.0},
  {"Maize",      45, 1.8, 6.2},
  {"Wheat",      40, 1.5, 6.4},
  {"Cotton",     35, 2.0, 6.3}
};

int currentCropIndex   = 2;
String currentCropName = "Maize";
int moistureThreshold  = 45;
float targetEC         = 1.8;
float targetPH         = 6.2;

// ====================== CALIBRATION CONSTANTS ======================
int airDryValue   = 3100;
int waterWetValue = 1100;

float phSlope     = -5.70;
float phIntercept = 21.34;
float ecKValue    = 1.0;
float waterTempC  = 25.0;

// ====================== SYSTEM & DOSING STATE ======================
bool autoMode            = true;
bool fertigationEnabled  = true;
bool pumpState           = false;
bool nutrientDosing      = false;
bool phDosing            = false;

float todayLiters        = 0.0;
float todayNutrientML    = 0.0;
float todayPhML          = 0.0;

float mainFlowRateLPM    = 1.5;
float dosingFlowRateMLPS = 1.2;

unsigned long pumpStartTime       = 0;
unsigned long manualPumpTimeLimit = 600000;

// Closed-loop pulse-and-wait timing
const unsigned long DOSE_PULSE_MS    = 1500;
const unsigned long MIX_COOLDOWN_MS  = 5000;
const float EC_DEADBAND              = 0.10;
const float PH_DEADBAND              = 0.15;
const float MAX_SAFE_EC              = 3.50;
const float MIN_SAFE_PH              = 4.50;

unsigned long nutrientStopAt    = 0;
unsigned long phStopAt          = 0;
unsigned long lastNutrientPulse = 0;
unsigned long lastPhPulse       = 0;
unsigned long lastBtnPress      = 0;

String fertStatusText = "Standby";

// ====================== VIRTUAL PINS ======================
#define VP_SOIL        V0
#define VP_LDR         V1
#define VP_PUMP        V2
#define VP_AUTO        V3
#define VP_CROP        V4
#define VP_TIMER       V5
#define VP_WATER       V6
#define VP_AI          V7
#define VP_TERMINAL    V8
#define VP_RESET       V9
#define VP_TEMP        V10
#define VP_TIME        V11
#define VP_EC          V12
#define VP_PH          V13
#define VP_FERT_MODE   V14
#define VP_NUTRIENT_ML V15
#define VP_PH_ML       V16
#define VP_FERT_STATUS V17

// ====================== GEMINI API KEY ======================
const char* GEMINI_API_KEY = "YOUR_GEMINI_API_KEY";

BlynkTimer timer;
Preferences prefs;
WiFiClientSecure client;
LiquidCrystal_I2C lcd(0x27, 20, 4);

// ====================== LOCATION (Coimbatore) ======================
const float YOUR_LAT = 10.9405;
const float YOUR_LNG = 76.7423;

// ====================== HELPER: BUZZER & MEDIAN FILTER ======================
void beep(int freq, int durationMs) {
  tone(BUZZER_PIN, freq, durationMs);
}

float readFilteredVoltage(int pin) {
  int samples[15];
  for (int i = 0; i < 15; i++) {
    samples[i] = analogRead(pin);
    delay(2);
  }
  for (int i = 1; i < 15; i++) {
    int key = samples[i], j = i - 1;
    while (j >= 0 && samples[j] > key) {
      samples[j + 1] = samples[j];
      j--;
    }
    samples[j + 1] = key;
  }
  return (samples[7] / 4095.0) * 3.3;
}

// ====================== SENSOR READINGS ======================
int getMoisturePercent() {
  int raw = 0;
  for (int i = 0; i < 15; i++) {
    raw += analogRead(SOIL_PIN);
    delay(2);
  }
  raw /= 15;
  return constrain(map(raw, airDryValue, waterWetValue, 0, 100), 0, 100);
}

float getEC() {
  float voltage   = readFilteredVoltage(EC_PIN);
  float compCoeff = 1.0 + 0.02 * (waterTempC - 25.0);
  float compVolt  = voltage / compCoeff;
  float tdsPPM    = (133.42 * pow(compVolt, 3) - 255.86 * pow(compVolt, 2) + 857.39 * compVolt) * 0.5 * ecKValue;
  float ecMsCm    = (tdsPPM * 2.0) / 1000.0;
  return max(0.0f, ecMsCm);
}

float getPH() {
  float voltage = readFilteredVoltage(PH_PIN);
  float ph = (phSlope * voltage) + phIntercept;
  return constrain(ph, 0.0, 14.0);
}

String getDayNight() {
  return (analogRead(LDR_PIN) > 800) ? "Day" : "Night";
}

// ====================== PUMP & DOSING ACTUATORS ======================
void stopAllDosing() {
  if (nutrientDosing) {
    digitalWrite(NUTRIENT_PUMP_PIN, LOW);
    nutrientDosing = false;
  }
  if (phDosing) {
    digitalWrite(PH_PUMP_PIN, LOW);
    phDosing = false;
  }
}

void setPump(bool on) {
  pumpState = on;
  digitalWrite(PUMP_PIN, on ? HIGH : LOW);
  if (Blynk.connected()) Blynk.virtualWrite(VP_PUMP, on ? 1 : 0);
  digitalWrite(GREEN_LED, on ? HIGH : LOW);
  digitalWrite(RED_LED, on ? LOW : HIGH);

  if (!on) {
    stopAllDosing();
    if (pumpStartTime > 0) {
      float minutes = (millis() - pumpStartTime) / 60000.0;
      todayLiters += minutes * mainFlowRateLPM;
      if (Blynk.connected()) Blynk.virtualWrite(VP_WATER, String(todayLiters, 1) + " L");
    }
  } else {
    pumpStartTime = millis();
    beep(1200, 120);
  }
}

void triggerNutrientPulse() {
  digitalWrite(NUTRIENT_PUMP_PIN, HIGH);
  nutrientDosing    = true;
  nutrientStopAt    = millis() + DOSE_PULSE_MS;
  lastNutrientPulse = millis();
  todayNutrientML  += (DOSE_PULSE_MS / 1000.0) * dosingFlowRateMLPS;
  beep(1800, 80);
  if (Blynk.connected()) Blynk.virtualWrite(VP_NUTRIENT_ML, String(todayNutrientML, 1) + " mL");
}

void triggerPhPulse() {
  digitalWrite(PH_PUMP_PIN, HIGH);
  phDosing    = true;
  phStopAt    = millis() + DOSE_PULSE_MS;
  lastPhPulse = millis();
  todayPhML  += (DOSE_PULSE_MS / 1000.0) * dosingFlowRateMLPS;
  beep(2200, 80);
  if (Blynk.connected()) Blynk.virtualWrite(VP_PH_ML, String(todayPhML, 1) + " mL");
}

void handleDosingTimers() {
  unsigned long now = millis();
  if (nutrientDosing && now >= nutrientStopAt) {
    digitalWrite(NUTRIENT_PUMP_PIN, LOW);
    nutrientDosing = false;
  }
  if (phDosing && now >= phStopAt) {
    digitalWrite(PH_PUMP_PIN, LOW);
    phDosing = false;
  }
}

// ====================== CLOSED-LOOP FERTIGATION CONTROLLER ======================
void runClosedLoopFertigation(float currentEC, float currentPH) {
  if (!fertigationEnabled) {
    stopAllDosing();
    fertStatusText = "Plain Water Mode";
    if (Blynk.connected()) Blynk.virtualWrite(VP_FERT_STATUS, fertStatusText);
    return;
  }

  if (!pumpState) {
    stopAllDosing();
    fertStatusText = "Standby (Pump OFF)";
    if (Blynk.connected()) Blynk.virtualWrite(VP_FERT_STATUS, fertStatusText);
    return;
  }

  if (currentEC >= MAX_SAFE_EC || currentPH <= MIN_SAFE_PH) {
    stopAllDosing();
    fertStatusText = "LOCKOUT: Check Tank!";
    beep(600, 300);
    if (Blynk.connected()) Blynk.virtualWrite(VP_FERT_STATUS, fertStatusText);
    return;
  }

  unsigned long now = millis();
  fertStatusText = "Balanced (" + String(currentEC, 1) + "mS)";

  if (currentEC < (targetEC - EC_DEADBAND)) {
    if (!nutrientDosing && (now - lastNutrientPulse >= MIX_COOLDOWN_MS)) {
      triggerNutrientPulse();
      fertStatusText = "Dosing NPK -> " + String(targetEC, 1);
    } else {
      fertStatusText = "Mixing NPK (" + String(currentEC, 1) + "/" + String(targetEC, 1) + ")";
    }
  }

  if (currentPH > (targetPH + PH_DEADBAND)) {
    if (!phDosing && (now - lastPhPulse >= MIX_COOLDOWN_MS)) {
      triggerPhPulse();
      fertStatusText = "Dosing pH -> " + String(targetPH, 1);
    } else if (!nutrientDosing) {
      fertStatusText = "Mixing pH (" + String(currentPH, 1) + "/" + String(targetPH, 1) + ")";
    }
  }

  if (Blynk.connected()) Blynk.virtualWrite(VP_FERT_STATUS, fertStatusText);
}

// ====================== LCD DISPLAY UPDATE ======================
void updateLCD(int moisture, bool isDay, float ec, float ph) {
  lcd.setCursor(0, 0);
  String line0 = currentCropName + " | " + (isDay ? "DAY" : "NGT") + " | " + (autoMode ? "AUTO" : "MAN");
  while (line0.length() < 20) line0 += " ";
  lcd.print(line0.substring(0, 20));

  lcd.setCursor(0, 1);
  String line1 = "Soil:" + String(moisture) + "% (Min:" + String(moistureThreshold) + "%)";
  while (line1.length() < 20) line1 += " ";
  lcd.print(line1.substring(0, 20));

  lcd.setCursor(0, 2);
  String line2 = "EC:" + String(ec, 2) + "  pH:" + String(ph, 1);
  while (line2.length() < 20) line2 += " ";
  lcd.print(line2.substring(0, 20));

  lcd.setCursor(0, 3);
  String line3 = fertStatusText;
  while (line3.length() < 20) line3 += " ";
  lcd.print(line3.substring(0, 20));
}

// ====================== SETTINGS & WEATHER ======================
void applyCropProfile(int idx) {
  currentCropIndex  = idx;
  currentCropName   = crops[idx].name;
  moistureThreshold = crops[idx].minMoisture;
  targetEC          = crops[idx].targetEC;
  targetPH          = crops[idx].targetPH;
}

void loadSettings() {
  prefs.begin("irrigation", false);
  int savedIdx = prefs.getInt("cropIndex", 2);
  fertigationEnabled = prefs.getBool("fertOn", true);
  prefs.end();
  if (savedIdx < 0 || savedIdx >= 5) savedIdx = 2;
  applyCropProfile(savedIdx);
}

void saveSettings() {
  prefs.begin("irrigation", false);
  prefs.putInt("cropIndex", currentCropIndex);
  prefs.putBool("fertOn", fertigationEnabled);
  prefs.end();
}

void getInternetTimeAndTemp() {
  if (WiFi.status() != WL_CONNECTED) return;

  struct tm timeinfo;
  if (getLocalTime(&timeinfo)) {
    char timeStr[40];
    strftime(timeStr, sizeof(timeStr), "%d %b %Y, %I:%M %p", &timeinfo);
    if (Blynk.connected()) Blynk.virtualWrite(VP_TIME, timeStr);
  }

  String url = "http://api.open-meteo.com/v1/forecast?latitude=" +
               String(YOUR_LAT, 4) + "&longitude=" + String(YOUR_LNG,
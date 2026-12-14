// ESP32 single-axis solar tracker - basic LDR tracking + ThingSpeak IoT upload
//
// Wiring (expansion board, V jumper on 3.3 V):
//   Left LDR module AO  -> GPIO34     Right LDR module AO -> GPIO35
//   MG995 signal        -> GPIO18     (servo powered from LM2596, grounds joined)
//   INA219 + DS3231     -> SDA GPIO21, SCL GPIO22
//
// LDR modules read HIGHER when DARKER. The panel turns toward the side with the LOWER reading.
//
// Serial commands (115200 baud, type a letter and press Enter):
//   c  re-calibrate the left/right offset (do it in EVEN light, e.g. room light)
//   f  flip the turning direction (if the panel turns AWAY from the light)
//   p  park the panel flat (90 deg) and pause tracking
//   t  resume tracking
//   SYYYYMMDDhhmmss  set the DS3231 clock, e.g. S20261209194322
//   B7.62  calibrate the battery reading to your multimeter value (saved)
//
// Battery monitor: battery + (LM2596 IN+) -> 20k -> GPIO32 -> 10k -> GND
// Below 6.8 V the panel parks at 90 deg and stops moving; it resumes above 7.2 V.
// The turning direction and battery calibration are saved and survive a restart.
//
// ThingSpeak channel fields (name them like this in your channel):
//   1 Panel current (mA)   2 Battery voltage (V)   3 Servo angle
//   4 Left LDR             5 Right LDR             6 Balance error

#include <Wire.h>
#include <Preferences.h>
#include <WiFi.h>
#include <HTTPClient.h>

// ---------- pins ----------
const int LDR_LEFT  = 34;
const int LDR_RIGHT = 35;
const int SERVO_PIN = 18;
const int SERVO_CH  = 0;     // PWM channel used for the servo (ESP32 core 2.x)
const int BAT_PIN   = 32;

// ---------- battery ----------
const float BAT_CUTOFF = 6.8;    // park and stop below this (LM2596 needs ~1.8 V headroom)
const float BAT_RESUME = 7.2;    // resume tracking above this
const float BAT_NONE   = 1.0;    // below this = no battery connected
float batFactor = 3.0;           // divider ratio (20k+10k)/10k; refined with the B command
float batVolts  = 0;             // smoothed battery voltage
bool  lowBattery = false;
Preferences prefs;

// ---------- Wi-Fi / ThingSpeak (EDIT THESE THREE LINES) ----------
const char* WIFI_SSID  = "YourWiFiName";
const char* WIFI_PASS  = "YourWiFiPassword";
const char* TS_API_KEY = "YOUR_WRITE_API_KEY";
const unsigned long UPLOAD_MS = 20000;   // ThingSpeak free plan: 15 s minimum
unsigned long lastUpload  = 0;
unsigned long lastWifiTry = 0;

// ---------- servo ----------
const int PULSE_MIN_US = 1000;   // MG995 safe range
const int PULSE_MAX_US = 2000;
const int ANGLE_MIN = 10;
const int ANGLE_MAX = 170;
const int ANGLE_PARK = 90;

// ---------- tracking tuning ----------
const int DEAD_ZONE   = 300;     // ignore left/right differences smaller than this
const int DARK_LEVEL  = 3800;    // both sides above this = too dark (night) -> hold
const int STEP_DELAY  = 30;      // ms per 1-degree step (slow = low current peaks)

int  direction = +1;             // +1 or -1; flip with 'f' if it turns the wrong way
int  offset    = 0;              // left - right in even light (set by calibration)
int  angle     = ANGLE_PARK;
bool tracking  = true;

// ---------- helpers ----------
int averageRead(int pin) {
  long sum = 0;
  for (int i = 0; i < 16; i++) { sum += analogRead(pin); delayMicroseconds(500); }
  return sum / 16;
}

void writeAngle(int a) {
  a = constrain(a, ANGLE_MIN, ANGLE_MAX);
  int us = map(a, 0, 180, PULSE_MIN_US, PULSE_MAX_US);
  ledcWrite(SERVO_CH, (uint32_t)us * 65535UL / 20000UL);
}

void moveTo(int target) {
  target = constrain(target, ANGLE_MIN, ANGLE_MAX);
  while (angle != target) {
    angle += (target > angle) ? 1 : -1;
    writeAngle(angle);
    delay(STEP_DELAY);
  }
}

float readPinVolts() {
  long sum = 0;
  for (int i = 0; i < 16; i++) sum += analogReadMilliVolts(BAT_PIN);
  return sum / 16 / 1000.0;
}

void updateBattery() {
  float v = readPinVolts() * batFactor;
  batVolts = (batVolts == 0) ? v : batVolts * 0.9 + v * 0.1;   // smooth out servo dips

  if (batVolts < BAT_NONE) { lowBattery = false; return; }      // no battery fitted
  if (!lowBattery && batVolts < BAT_CUTOFF) {
    lowBattery = true;
    Serial.printf("LOW BATTERY (%.2f V) - parking and stopping\n", batVolts);
    moveTo(ANGLE_PARK);
  } else if (lowBattery && batVolts > BAT_RESUME) {
    lowBattery = false;
    Serial.printf("Battery OK again (%.2f V) - tracking resumes\n", batVolts);
  }
}

void calibrateBattery(float meterVolts) {
  float pin = readPinVolts();
  if (pin < 0.3 || meterVolts < 3 || meterVolts > 9) {
    Serial.println("Battery calibration: give the multimeter reading, e.g. B7.62 (battery must be in)");
    return;
  }
  batFactor = meterVolts / pin;
  batVolts = meterVolts;
  prefs.putFloat("batFactor", batFactor);
  Serial.printf("Battery calibrated: factor %.3f (saved)\n", batFactor);
}

bool present(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }

float panelCurrent_mA() {
  if (!present(0x40)) return NAN;
  Wire.beginTransmission(0x40); Wire.write(0x01);
  if (Wire.endTransmission(false) != 0) return NAN;
  if (Wire.requestFrom((uint8_t)0x40, (uint8_t)2) != 2) return NAN;
  int16_t raw = (Wire.read() << 8) | Wire.read();
  return raw * 0.01f / 0.1f;                 // 10 uV/bit, 0.1 ohm shunt
}

uint8_t bcd2dec(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }

void printTime() {
  if (!present(0x68)) { Serial.print("--:--:--"); return; }
  Wire.beginTransmission(0x68); Wire.write(0x00); Wire.endTransmission(false);
  Wire.requestFrom((uint8_t)0x68, (uint8_t)3);
  uint8_t s = bcd2dec(Wire.read() & 0x7F), m = bcd2dec(Wire.read()), h = bcd2dec(Wire.read() & 0x3F);
  Serial.printf("%02u:%02u:%02u", h, m, s);
}

void calibrate() {
  Serial.println("Calibrating offset - keep the light EVEN on both LDRs...");
  long sum = 0;
  for (int i = 0; i < 40; i++) {
    sum += averageRead(LDR_LEFT) - averageRead(LDR_RIGHT);
    delay(50);
  }
  int measured = sum / 40;
  if (abs(measured) > 1500) {
    Serial.printf("Calibration REJECTED: offset %d is too large - one LDR is shaded or lit by a torch. "
                  "Keeping %d. Make the light even and send 'c' again.\n", measured, offset);
    return;
  }
  offset = measured;
  Serial.printf("Offset set to %d (left - right in even light)\n", offset);
}

uint8_t dec2bcd(uint8_t v) { return ((v / 10) << 4) | (v % 10); }

// Set the DS3231 from a line like "S20261209194322" (S + YYYYMMDDhhmmss)
void setClock(const String &s) {
  if (s.length() < 15) { Serial.println("Clock format: SYYYYMMDDhhmmss"); return; }
  int y = s.substring(1, 5).toInt(), mo = s.substring(5, 7).toInt(), d = s.substring(7, 9).toInt();
  int h = s.substring(9, 11).toInt(), mi = s.substring(11, 13).toInt(), se = s.substring(13, 15).toInt();
  Wire.beginTransmission(0x68);
  Wire.write(0x00);
  Wire.write(dec2bcd(se)); Wire.write(dec2bcd(mi)); Wire.write(dec2bcd(h));
  Wire.write(1); Wire.write(dec2bcd(d)); Wire.write(dec2bcd(mo)); Wire.write(dec2bcd(y - 2000));
  Wire.endTransmission();
  Serial.printf("Clock set to %04d-%02d-%02d %02d:%02d:%02d\n", y, mo, d, h, mi, se);
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'S') { setClock("S" + Serial.readStringUntil('\n')); continue; }
    if (c == 'B') { calibrateBattery(Serial.readStringUntil('\n').toFloat()); continue; }
    if (c == 'c') calibrate();
    if (c == 'f') {
      direction = -direction;
      prefs.putInt("direction", direction);
      Serial.printf("Direction flipped, now %+d (saved)\n", direction);
    }
    if (c == 'p') { tracking = false; moveTo(ANGLE_PARK); Serial.println("Parked at 90 deg, tracking paused"); }
    if (c == 't') { tracking = true; Serial.println("Tracking resumed"); }
  }
}

// ---------- Wi-Fi / ThingSpeak ----------
void connectWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Wi-Fi connecting");
  unsigned long t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 10000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " connected" : " failed (will retry)");
  lastWifiTry = millis();
}

void uploadData(float mA, int left, int right, int error) {
  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - lastWifiTry > 30000) {
      lastWifiTry = millis();
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
    }
    return;
  }
  String url = "http://api.thingspeak.com/update?api_key=" + String(TS_API_KEY);
  if (!isnan(mA)) url += "&field1=" + String(mA, 1);
  url += "&field2=" + String(batVolts, 2);
  url += "&field3=" + String(angle);
  url += "&field4=" + String(left);
  url += "&field5=" + String(right);
  url += "&field6=" + String(error);

  HTTPClient http;
  http.setTimeout(3000);
  http.begin(url);
  int code = http.GET();
  http.end();
  Serial.printf("ThingSpeak HTTP %d\n", code);
}

// ---------- main ----------
void setup() {
  Serial.begin(115200);
  delay(300);
  Wire.begin(21, 22);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  ledcSetup(SERVO_CH, 50, 16);          // channel 0, 50 Hz, 16-bit (ESP32 core 2.x)
  ledcAttachPin(SERVO_PIN, SERVO_CH);   // attach the servo pin to that channel
  writeAngle(angle);
  prefs.begin("tracker", false);
  direction = prefs.getInt("direction", +1);
  batFactor = prefs.getFloat("batFactor", 3.0);
  Serial.println();
  Serial.println("=== Solar tracker started ===");
  Serial.printf("Direction %+d, battery factor %.3f\n", direction, batFactor);
  delay(1500);
  calibrate();
  connectWifi();
}

unsigned long lastLog = 0;

void loop() {
  handleSerial();
  updateBattery();

  int left  = averageRead(LDR_LEFT);
  int right = averageRead(LDR_RIGHT);
  int error = (left - right) - offset;     // > 0: left is darker -> turn toward right
  const char *action = "hold";

  if (lowBattery) {
    action = "LOW BATTERY - parked";
  } else if (!tracking) {
    action = "paused";
  } else if (left > DARK_LEVEL && right > DARK_LEVEL) {
    action = "too dark - hold";
  } else if (error > DEAD_ZONE) {
    angle = constrain(angle + direction, ANGLE_MIN, ANGLE_MAX);
    writeAngle(angle);
    action = "turn -> RIGHT (left side darker)";
  } else if (error < -DEAD_ZONE) {
    angle = constrain(angle - direction, ANGLE_MIN, ANGLE_MAX);
    writeAngle(angle);
    action = "turn -> LEFT (right side darker)";
  } else {
    action = "centred - hold";
  }

  if (millis() - lastLog > 500) {
    lastLog = millis();
    printTime();
    float mA = panelCurrent_mA();
    Serial.printf(" | L:%4d R:%4d err:%5d | angle %3d | panel %s mA | bat %.2f V | %s\n",
                  left, right, error, angle,
                  isnan(mA) ? "--" : String(mA, 1).c_str(), batVolts, action);
  }

  if (millis() - lastUpload > UPLOAD_MS) {
    lastUpload = millis();
    uploadData(panelCurrent_mA(), left, right, error);
  }

  delay(STEP_DELAY);
}

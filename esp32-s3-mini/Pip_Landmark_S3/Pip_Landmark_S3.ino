// Pip-Landmark for the Waveshare ESP32-S3 Mini (also sold as ESP32-S3-Zero).
// One board does it all:
//   - reads a soil moisture sensor and reports it to the watering timer
//   - carries your WiFi further, the same way as Pip_Extender
//   - sends phone alerts for dry soil and a low battery
//   - broadcasts its battery, soil and solar readings over Bluetooth
// Option 2 adds a motion sensor and motion alerts. Option 3 is a small probe for
// garden light solar cells: one soil report every 20 minutes and nothing else.
// Option 4 is the lowest power probe, for soil cells or plain AA batteries: a timer
// board cuts its power between reports, and it sends them without joining WiFi.
// Options 1 and 2:
// Battery OK:       everything on, all the time
// Battery low:      everything on for 10 minutes, then asleep for 20. Every
//                   Landmark switches at the same moments, so a line of them
//                   still carries the WiFi.
// Battery very low: one quick report in each 30 minutes
// Put the same sketch on every board. Only LANDMARK_NUMBER changes.
// Needs "esp32 by Espressif" 4.0.0 or newer in the Arduino Boards Manager, and
// Partition Scheme: Minimal SPIFFS.

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <BLE.h>
#include <Wire.h>
#include <time.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include "probe_radio.h"

// ---------- Your settings ----------
const int LANDMARK_NUMBER = 1;   // Different on every board, Pip_Extender ones too.
                                 // 1 to 15 if it extends WiFi, otherwise 1 to 40

const char HOME_WIFI_NAME[] = "your-wifi-name";          // 2.4 GHz WiFi
const char HOME_WIFI_PASSWORD[] = "your-wifi-password";

const bool EXTEND_WIFI = true;   // false = don't share the WiFi
// The one network that all the extenders offer. It needs a different name from
// your home WiFi. The password needs 8 or more characters.
const char SHARED_NAME[] = "your-wifi-name-outdoor";
const char SHARED_PASSWORD[] = "your-shared-password";

// The watering timer's number address, and the PROBE_KEY from its config.h.
// Leave the key empty for no soil reports.
const char TIMER_ADDRESS[] = "192.168.1.50";
const char PROBE_KEY[] = "";
// Option 4 only: TIMER_RADIO, as shown on the timer's page under "Moisture probe".
const char TIMER_RADIO[] = "";   // such as "12:34:56:78:9A:BC"

// Phone alerts through the ntfy app, such as "https://ntfy.sh/" and a topic.
// Anyone who knows the topic can read the alerts, so make it long and random.
const char ALERT_URL[] = "";     // empty = no alerts

// Soil readings in mV, dry in air and wet in water. The timer's page shows
// them. Only Bluetooth and the dry soil alert use these. 0 = not measured yet.
const int SOIL_DRY_MV = 0;
const int SOIL_WET_MV = 0;
const int SOIL_ALERT_PERCENT = 25;  // alert at or below this

// 1 = everything except motion. 2 = the same, with an HC-SR501 or AM312 motion
// sensor. 3 = small soil probe: no extender, Bluetooth, motion, button or solar light.
// 4 = the same, but its power is cut between reports, and it needs none of the WiFi settings.
const int OPTION = 1;

const bool HAS_BATTERY = true;   // false = no battery divider fitted. Options 3 and 4 need one
// LITHIUM = one 3.7 V cell. Options 3 and 4 only: NIMH_3 = three rechargeable NiMH
// batteries in series, as from three garden lights. ALKALINE_3 = three
// throwaway alkalines, which must never be charged. Option 4 only: CAPACITOR = a
// supercapacitor charged by soil cells.
enum { LITHIUM, NIMH_3, ALKALINE_3, CAPACITOR };
const int BATTERY_TYPE = LITHIUM;

// Option 3: minutes between reports. Must divide 1440 evenly.
const int PROBE_MINUTES = 20;

// Options 1 and 2: the shared cycle. Use the same numbers on every board. Together they must
// divide a day evenly, as 30 minutes does.
const int ON_MINUTES = 10;
const int OFF_MINUTES = 20;
const bool ALWAYS_CYCLE = false;  // true = cycle even when the battery is full

// ---------- Pins (GPIO numbers printed on the board) ----------
const int SOIL_PIN = 1;          // soil sensor AOUT, with 1 megohm to GND
const int BATTERY_PIN = 2;       // battery through a 100k / 100k divider
const int SOIL_POWER_PIN = 4;    // soil sensor VCC, so it is off between readings
const int MOTION_PIN = 5;        // option 2 only: motion sensor OUT
const int SOLAR_LED_PIN = 6;     // LED through a 330 ohm resistor
const int BUTTON_PIN = 7;        // other side to GND: Bluetooth only, on or off
const int SDA_PIN = 8;           // INA219 solar current sensor
const int SCL_PIN = 9;
const int DONE_PIN = 10;         // option 4 only: DONE on the TPL5110 timer board

// ---------- Behaviour ----------
// NiMH stays at almost the same voltage until it is nearly empty.
const int LOW_PERCENT = BATTERY_TYPE == NIMH_3 ? 20 : 50;        // below this: cycle, and send an alert
const int RESUME_PERCENT = BATTERY_TYPE == NIMH_3 ? 40 : 60;     // back above this: always on again
const int SAVER_PERCENT = 20;          // below this: one quick report each cycle
const int EMPTY_PERCENT = BATTERY_TYPE == ALKALINE_3 ? 30 : 10;  // below this: sleep only, to spare
                                       // the battery. Option 3 can't run WiFi on less than about 3.4 V
const int SOLAR_ON_MA = 20;            // solar counts as "producing" above this
const unsigned long REPORT_MS = 60000;       // between reports while awake
const unsigned long SETUP_REPORT_MS = 5000;  // the same, just after switching on
const unsigned long SETUP_MS = 600000;       // how long that lasts: time to calibrate
const unsigned long WAKE_MS = OPTION == 3 ? 25000 : 45000;  // longest a quick report may take
const unsigned long REJOIN_MS = 6000;        // option 3: time to rejoin the same WiFi before searching
const long PROBE_OFFSET = 300;               // option 3 wakes 5 minutes past, when cycling extenders are up
const unsigned long BURST_MS = 3000;         // shortest Bluetooth burst before sleep
const unsigned long ALERT_GAP_MS = 60000;    // shortest time between two alerts
const unsigned long MOTION_HOLD_MS = 30000;  // how long Bluetooth keeps showing "motion"
const unsigned long MOTION_WARMUP_MS = 60000;  // motion sensors give false alarms at power-up
const long MOTION_REST_SECONDS = 300;  // asleep: after motion, ignore it for this long
const long MOTION_OLD_SECONDS = 900;   // give up on a motion alert after this long

const int GOOD_HOME_SIGNAL = -75;      // dBm: at or above this, use home WiFi
const int MAX_HOPS = 4;                // longest chain of extenders
const int MAX_DEVICES = 8;             // per extender, counting other extenders
const unsigned long LOST_MS = 12000;   // link gone this long: stop sharing
const unsigned long RELINK_MS = 6000;  // time between quick reconnects
const unsigned long SEARCH_MS = 15000; // time between searches
// After losing its link, an extender only joins another extender after this
// long. By then, any that depended on it have gone quiet too, so two extenders
// can't end up joined to each other with no way home.
const unsigned long QUIET_MS = 60000;

// Option 4: how long to try the channel that worked last time, and each other one.
const unsigned long RADIO_TRY_MS = 400;
const unsigned long RADIO_SEARCH_MS = 120;

// Approximate resting voltage (in mV) to percent, for each BATTERY_TYPE
const int CURVES[4][11][2] = {
  {{3000, 0}, {3450, 10}, {3600, 20}, {3680, 30}, {3740, 40}, {3800, 50},
   {3870, 60}, {3950, 70}, {4030, 80}, {4100, 90}, {4200, 100}},
  {{3000, 0}, {3450, 10}, {3570, 20}, {3645, 30}, {3690, 40}, {3735, 50},
   {3780, 60}, {3825, 70}, {3885, 80}, {3975, 90}, {4125, 100}},
  {{2700, 0}, {3000, 10}, {3240, 20}, {3420, 30}, {3540, 40}, {3660, 50},
   {3780, 60}, {3900, 70}, {4050, 80}, {4275, 90}, {4650, 100}},
  {{3400, 0}, {3480, 10}, {3560, 20}, {3640, 30}, {3720, 40}, {3800, 50},
   {3880, 60}, {3960, 70}, {4040, 80}, {4120, 90}, {4200, 100}}};

const bool MOTION_SENSOR = OPTION == 2;
const bool PROBE_ONLY = OPTION == 3;
const bool POWER_CUT = OPTION == 4;
const long CYCLE_SECONDS = (PROBE_ONLY ? PROBE_MINUTES : ON_MINUTES + OFF_MINUTES) * 60L;
static_assert(OPTION >= 1 && OPTION <= 4, "OPTION must be from 1 to 4");
static_assert(!(PROBE_ONLY || POWER_CUT) || HAS_BATTERY, "Options 3 and 4 need the battery divider");
static_assert(PROBE_ONLY || POWER_CUT || BATTERY_TYPE == LITHIUM, "Options 1 and 2 need a lithium battery");
static_assert(POWER_CUT || BATTERY_TYPE != CAPACITOR, "Only option 4 runs on a capacitor");
static_assert(sizeof(PROBE_KEY) == 1 || (sizeof(PROBE_KEY) >= 17 && sizeof(PROBE_KEY) <= 65), "PROBE_KEY must be 16 to 64 characters");
static_assert(PROBE_MINUTES >= 10 && 1440 % PROBE_MINUTES == 0, "PROBE_MINUTES must be 10 or more and divide 1440 evenly");
static_assert(ON_MINUTES >= 1 && OFF_MINUTES >= 1 && 1440 % (ON_MINUTES + OFF_MINUTES) == 0,
              "ON_MINUTES + OFF_MINUTES must divide 1440 evenly");

// These are remembered through sleep.
RTC_DATA_ATTR bool charged = false;        // for the 50-60% gap
RTC_DATA_ATTR bool bluetoothOnly = false;
RTC_DATA_ATTR bool toldLow = false, toldDry = false;  // alerts already sent
RTC_DATA_ATTR bool motionWaiting = false;  // motion alert still to send
RTC_DATA_ATTR long motionTime = 0;
RTC_DATA_ATTR int soilMv = -1;             // -1 = not read yet
RTC_DATA_ATTR long reportedCycle = -1;

bool settingsOk = false, sharing = false, switchedOn = false, extending = false;
bool wifiOn = false, bluetoothOn = false;
int battery = 255;                     // percent, 255 = no battery fitted
int solarMa = 0;
unsigned long checkedAt = 0, reportAt = 0, alertAt = 0, busyAt = 0;
bool triedReport = false, triedAlert = false;
bool motionShown = false;
unsigned long motionAt = 0;
volatile bool pressed = false, moved = false;

// Remembered through sleep, so option 3 can rejoin without a search.
RTC_DATA_ATTR uint8_t parent[6];
RTC_DATA_ATTR int parentChannel = 0;
RTC_DATA_ATTR bool parentIsHome = true;
unsigned long lastOnline = 0, lastTry = 0, quietSince = 0;

// ---------- Sensors ----------

int averageMv(int pin) {
  long sum = 0;
  for (int i = 0; i < 64; i++) sum += analogReadMilliVolts(pin);
  return sum / 64;
}

bool napWhileReading = false;           // option 4: doze meanwhile, to save power

void readSoil() {
  digitalWrite(SOIL_POWER_PIN, HIGH);
  if (napWhileReading) {
    gpio_sleep_sel_dis((gpio_num_t)SOIL_POWER_PIN);  // so the sensor stays on
    esp_sleep_enable_timer_wakeup(1000000);
    esp_light_sleep_start();
  } else {
    delay(1000);                       // let the sensor's output settle
  }
  soilMv = averageMv(SOIL_PIN);
  digitalWrite(SOIL_POWER_PIN, LOW);
}

// 255 = not measured, or the sensor reads far outside its dry and wet points.
int soilPercent() {
  long span = SOIL_DRY_MV - SOIL_WET_MV;
  if (SOIL_WET_MV <= 0 || span < 300 || soilMv < SOIL_WET_MV - span / 5 || soilMv > SOIL_DRY_MV + span / 5) return 255;
  return constrain((SOIL_DRY_MV - soilMv) * 100L / span, 0L, 100L);
}

int batteryPercent() {
  const int (&CURVE)[11][2] = CURVES[BATTERY_TYPE];
  int mv = averageMv(BATTERY_PIN) * 2;
  if (mv <= CURVE[0][0]) return 0;
  for (int i = 1; i < 11; i++) {
    if (mv <= CURVE[i][0]) {
      int v1 = CURVE[i - 1][0], p1 = CURVE[i - 1][1];
      return p1 + (CURVE[i][1] - p1) * (mv - v1) / (CURVE[i][0] - v1);
    }
  }
  return 100;
}

bool writeSolar(uint16_t config) {
  Wire.beginTransmission(0x40);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)(config >> 8));
  Wire.write((uint8_t)config);
  return Wire.endTransmission() == 0;
}

int readSolarMa() {
  // INA219 shunt register: 10 uV per step across 0.1 ohm = 0.1 mA per step
  Wire.beginTransmission(0x40);
  Wire.write((uint8_t)0x01);
  if (Wire.endTransmission() != 0 || Wire.requestFrom((uint8_t)0x40, (uint8_t)2) != 2) return 0;
  int high = Wire.read(), low = Wire.read();
  return max(0, (int16_t)(high << 8 | low) / 10);
}

void checkPower() {
  checkedAt = millis();
  if (HAS_BATTERY) battery = batteryPercent();
  if (!HAS_BATTERY || battery >= RESUME_PERCENT) charged = true;
  else if (battery < LOW_PERCENT) charged = false;   // 50-60%: stay as we are
  if (PROBE_ONLY) return;
  solarMa = readSolarMa();
  digitalWrite(SOLAR_LED_PIN, solarMa >= SOLAR_ON_MA);
}

// ---------- The shared cycle ----------

bool clockSet() { return time(nullptr) > 1735689600; }  // after 1 Jan 2025

// Every Landmark gets the time from the internet, so all of them count the same
// cycles. Until then, the count starts at switch-on. It carries on in sleep.
long cycleClock() { return time(nullptr) - (PROBE_ONLY ? PROBE_OFFSET : 0) + CYCLE_SECONDS; }
long cycleNumber() { return cycleClock() / CYCLE_SECONDS; }
long cycleSecond() { return cycleClock() % CYCLE_SECONDS; }

// ---------- Bluetooth ----------

void broadcast() {
  if (!bluetoothOn) return;
  // The same layout as the other Landmarks. 0xFFFF is the "testing" company ID.
  // Then: battery %, soil %, motion 0/1, solar in steps of 10 mA.
  // 255 = not fitted or not measured.
  uint8_t data[4] = {(uint8_t)battery, (uint8_t)soilPercent(), motionShown, (uint8_t)min(255, solarMa / 10)};
  BLEAdvertisementData advert;
  advert.setFlags(BLEAdvFlag::GeneralDisc | BLEAdvFlag::BrEdrNotSupported);
  advert.setName("Pip-Landmark");
  advert.setManufacturerData(0xFFFF, data, sizeof data);
  BLEAdvertising out = BLE.getAdvertising();
  out.stop();
  out.setType(BLEAdvType::NonConnectable);
  out.setInterval(500, 500);
  out.setAdvertisementData(advert);
  out.start();
}

// ---------- WiFi link and extending. The same rules as Pip_Extender. ----------

void joinParent() {
  WiFi.begin(parentIsHome ? HOME_WIFI_NAME : SHARED_NAME,
             parentIsHome ? HOME_WIFI_PASSWORD : SHARED_PASSWORD,
             parentChannel, parent);
}

// Finds the best network to join. Returns false if there is none.
bool chooseParent(bool extendersAllowed) {
  WiFi.disconnect();
  int found = WiFi.scanNetworks();
  int home = -1, extender = -1;
  for (int i = 0; i < found; i++) {
    if (WiFi.SSID(i) == HOME_WIFI_NAME) {
      if (home < 0 || WiFi.RSSI(i) > WiFi.RSSI(home)) home = i;
    } else if (WiFi.SSID(i) == SHARED_NAME && extendersAllowed) {
      if (extender < 0 || WiFi.RSSI(i) > WiFi.RSSI(extender)) extender = i;
    }
  }
  int pick = home;
  if (extender >= 0 && (home < 0 || (WiFi.RSSI(home) < GOOD_HOME_SIGNAL
                                     && WiFi.RSSI(extender) > WiFi.RSSI(home)))) {
    pick = extender;
  }
  if (pick >= 0) {
    parentIsHome = pick == home;
    parentChannel = WiFi.channel(pick);
    memcpy(parent, WiFi.BSSID(pick), 6);
  }
  WiFi.scanDelete();
  return pick >= 0;
}

void startSharing() {
  // Addresses are 10.77.<hop>.x, so the address we were given says how many
  // extenders are between us and home.
  IPAddress mine = WiFi.STA.localIP();
  int hop = parentIsHome ? 1 : mine[2] + 1;
  if (hop > MAX_HOPS) {
    Serial.println("Too many extenders in a row, looking again");
    WiFi.disconnect();
    return;
  }
  IPAddress gateway(10, 77, hop, 1);
  IPAddress mask(255, 255, 255, 0);
  // Each extender hands out its own block of 11 addresses. A phone that keeps
  // its old address after moving then can't clash with one already here.
  IPAddress firstDevice(10, 77, hop, LANDMARK_NUMBER * 16);
  IPAddress dns = WiFi.STA.dnsIP();
  if (dns == IPAddress(0, 0, 0, 0)) dns = WiFi.STA.gatewayIP();

  // An ESP32 has one radio, so everything shares the home WiFi's channel.
  sharing = WiFi.AP.begin()
            && WiFi.AP.config(gateway, gateway, mask, firstDevice, dns)
            && WiFi.AP.create(SHARED_NAME, SHARED_PASSWORD, parentChannel, 0, MAX_DEVICES)
            && WiFi.AP.waitStatusBits(ESP_NETIF_STARTED_BIT, 2000)
            && WiFi.AP.enableNAPT(true);
  if (!sharing) WiFi.AP.end();
  Serial.print(sharing ? "Sharing WiFi, hop " : "Could not share, hop ");
  Serial.println(hop);
}

void stopSharing(const char *why) {
  WiFi.AP.enableNAPT(false);
  WiFi.AP.end();
  sharing = false;
  quietSince = millis();
  Serial.println(why);
}

void updateLink() {
  unsigned long now = millis();
  if (sharing && !extending) stopSharing("Stopped sharing");

  if (WiFi.STA.connected() && WiFi.STA.hasIP()) {
    lastOnline = now;
    if (extending && !sharing) {
      startSharing();
      if (!sharing) { WiFi.disconnect(); lastTry = now; }
    }
    return;
  }

  if (sharing) {
    if (now - lastOnline < LOST_MS) {
      // A short dropout: try the same link again and keep sharing.
      if (now - lastTry >= RELINK_MS) { lastTry = now; joinParent(); }
      return;
    }
    // Go quiet, so phones and other extenders move to one that still works.
    stopSharing("Link lost, stopped sharing");
  }

  if (now - lastTry >= SEARCH_MS) {
    // A board that doesn't share can't form a loop, so it needn't wait.
    if (chooseParent(!extending || now - quietSince >= QUIET_MS)) joinParent();
    else Serial.println("No WiFi to join yet");
    lastTry = millis();
  }
}

void setWifi(bool on) {
  if (on == wifiOn) return;
  wifiOn = on;
  if (on) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(!PROBE_ONLY);   // the chip needs sleep on to share its one antenna with Bluetooth
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    quietSince = millis();
    lastTry = quietSince - SEARCH_MS;
    if (PROBE_ONLY && parentChannel > 0) {
      joinParent();
      lastTry += REJOIN_MS;            // if that fails, search after this long
    }
  } else {
    if (sharing) stopSharing("Stopped sharing");
    WiFi.disconnect();
    WiFi.mode(WIFI_OFF);
  }
}

// ---------- Reporting to the watering timer ----------

// Returns true once the timer has the reading.
bool sendReport() {
  char body[96];
  // The last three bytes of the chip's own address let the timer notice two
  // boards that were given the same number.
  snprintf(body, sizeof body, "n=%d&mv=%d&batt=%d&chip=%lu", LANDMARK_NUMBER, soilMv, battery,
           (unsigned long)(ESP.getEfuseMac() >> 24 & 0xFFFFFF));
  HTTPClient http;
  http.setConnectTimeout(3000);
  http.setTimeout(3000);
  int code = -1;
  if (http.begin(String("http://") + TIMER_ADDRESS + "/probe")) {
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    http.addHeader("X-Probe-Key", PROBE_KEY);
    code = http.POST(body);
  }
  Serial.printf("Soil %d mV, battery %d%%: ", soilMv, battery);
  if (code == 200) Serial.println("the timer has it");
  else if (code > 0) Serial.printf("the timer said %d %s\n", code, http.getString().c_str());
  else Serial.println("the timer did not answer");
  http.end();
  return code == 200;
}

// ---------- Phone alerts ----------

bool sendAlert(const String &text) {
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();     // so nobody can pose as the alert service
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  int code = -1;
  if (http.begin(client, ALERT_URL)) code = http.POST(text);
  http.end();
  Serial.printf("Alert \"%s\": %s\n", text.c_str(), code >= 200 && code < 300 ? "sent" : "failed");
  return code >= 200 && code < 300;
}

// One alert when it happens, and none again until it has recovered.
void updateAlerts() {
  int soil = soilPercent();
  bool low = HAS_BATTERY && battery < LOW_PERCENT;
  bool dry = soil <= SOIL_ALERT_PERCENT;
  if (HAS_BATTERY && battery >= RESUME_PERCENT) toldLow = false;
  if (soil != 255 && soil >= SOIL_ALERT_PERCENT + 10) toldDry = false;
  bool needLow = low && !toldLow, needDry = dry && !toldDry, needMotion = motionWaiting;
  if (ALERT_URL[0] == 0 || !(needLow || needDry || needMotion) || !clockSet()) return;
  if (triedAlert && millis() - alertAt < ALERT_GAP_MS) return;
  triedAlert = true;
  String text = String("Pip-Landmark ") + LANDMARK_NUMBER + ": ";
  if (needMotion) text += "motion detected. ";
  if (needLow) text += String("Battery low, ") + battery + "%. ";
  if (needDry) text += String("Soil is dry, ") + soil + "%. ";
  text.trim();
  if (sendAlert(text)) {
    if (needLow) toldLow = true;
    if (needDry) toldDry = true;
    if (needMotion) motionWaiting = false;
  }
  alertAt = millis();
}

// ---------- Option 2: motion ----------

void ARDUINO_ISR_ATTR onMotion() { moved = true; }

void updateMotion() {
  if (moved) {
    moved = false;
    if (!(switchedOn && millis() < MOTION_WARMUP_MS)) {
      if (!motionShown) Serial.println("Motion");
      motionShown = true;
      motionAt = millis();
      motionWaiting = true;
      motionTime = time(nullptr);
      broadcast();
    }
  }
  if (motionShown && millis() - motionAt > MOTION_HOLD_MS) motionShown = false;
  if (bluetoothOnly || time(nullptr) - motionTime > MOTION_OLD_SECONDS) motionWaiting = false;
}

// ---------- Option 4: report by radio, then have the power cut ----------

volatile int radioResult = 0;   // 0 = waiting, 1 = the timer has it, -1 = no answer

void onRadioSent(const esp_now_send_info_t *, esp_now_send_status_t status) {
  radioResult = status == ESP_NOW_SEND_SUCCESS ? 1 : -1;
}

bool readRadioAddress(uint8_t *to) {
  return sscanf(TIMER_RADIO, "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx", &to[0], &to[1], &to[2], &to[3], &to[4], &to[5]) == 6;
}

// Repeats the message on one channel until the timer's radio confirms it.
bool sendOnChannel(int channel, const uint8_t *to, const ProbeRadio &message, unsigned long tryMs) {
  if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;
  unsigned long start = millis();
  while (millis() - start < tryMs) {
    radioResult = 0;
    unsigned long sentAt = millis();
    if (esp_now_send(to, (const uint8_t *)&message, sizeof message) == ESP_OK) {
      while (radioResult == 0 && millis() - sentAt < 100) delay(1);
    }
    if (radioResult == 1) return true;
    delay(3);
  }
  return false;
}

// Returns true once the timer's radio has the reading.
bool sendRadioReport() {
  ProbeRadio message = {{'P', 'L', 'P', '1'}, (uint8_t)LANDMARK_NUMBER, (uint8_t)battery, (uint16_t)soilMv,
                        (uint32_t)(ESP.getEfuseMac() >> 24 & 0xFFFFFF), 0, {}};
  // Flash memory keeps these while the power is off.
  Preferences saved;
  if (!saved.begin("probe")) return false;
  int channel = saved.getUChar("channel", 0), misses = saved.getUChar("misses", 0);
  message.count = saved.getUInt("count", 0) + 1;
  if (!saved.putUInt("count", message.count)) return false;   // the timer refuses a number twice
  probeRadioProof(message, PROBE_KEY, message.proof);

  esp_now_peer_info_t timer = {};
  readRadioAddress(timer.peer_addr);
  timer.ifidx = WIFI_IF_STA;
  WiFi.persistent(false);
  bool sent = false;
  int heardOn = channel;
  if (WiFi.mode(WIFI_STA) && esp_now_init() == ESP_OK && esp_now_register_send_cb(onRadioSent) == ESP_OK &&
      esp_now_add_peer(&timer) == ESP_OK) {
    if (channel > 0) sent = sendOnChannel(channel, timer.peer_addr, message, RADIO_TRY_MS);
    // The router may have moved to another channel. Searching takes far more power than a
    // report, so do it on the second miss in a row, then on every third.
    if (!sent && (channel == 0 || misses % 3 == 1)) {
      for (heardOn = 1; heardOn <= 13; heardOn++) {
        if (heardOn != channel && sendOnChannel(heardOn, timer.peer_addr, message, RADIO_SEARCH_MS)) {
          sent = true;
          break;
        }
      }
    }
  }
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  if (sent && heardOn != channel) saved.putUChar("channel", heardOn);
  int missed = sent ? 0 : misses % 3 + 1;
  if (missed != misses) saved.putUChar("misses", missed);
  saved.end();
  Serial.printf("Soil %d mV, battery %d%%: %s\n", soilMv, battery, sent ? "the timer's radio has it" : "the timer did not answer");
  return sent;
}

// Asks the TPL5110 to cut our power. Only returns if it can't, as on USB.
void cutPower() {
  for (int i = 0; i < 5; i++) {
    digitalWrite(DONE_PIN, HIGH);
    delay(50);
    digitalWrite(DONE_PIN, LOW);
    delay(50);
  }
}

void runPowerCut() {
  uint8_t to[6];
  if (LANDMARK_NUMBER < 1 || LANDMARK_NUMBER > 40) Serial.println("LANDMARK_NUMBER must be from 1 to 40");
  else if (PROBE_KEY[0] == 0) Serial.println("Set PROBE_KEY");
  else if (!readRadioAddress(to)) Serial.println("Set TIMER_RADIO, from the timer's page");
  else settingsOk = true;

  bool sagged = esp_reset_reason() == ESP_RST_BROWNOUT;
  switchedOn = esp_reset_reason() == ESP_RST_POWERON;
  battery = batteryPercent();
  if (settingsOk && !sagged && battery >= EMPTY_PERCENT) {
    napWhileReading = true;
    readSoil();
    sendRadioReport();
  }
  cutPower();
  // Still on, so this is USB, or there is no timer board. Leave time to calibrate, then sleep.
  napWhileReading = false;
  while (settingsOk && !sagged && switchedOn && millis() < SETUP_MS) {
    battery = batteryPercent();
    if (battery < EMPTY_PERCENT) break;
    readSoil();
    sendRadioReport();
    delay(SETUP_REPORT_MS);
  }
  if (!settingsOk) return;      // stay on, so the message above can be read
  esp_sleep_enable_timer_wakeup(PROBE_MINUTES * 60000000ULL);
  esp_deep_sleep_start();
}

// ---------- Sleep ----------

void goToSleep() {
  long seconds = CYCLE_SECONDS - cycleSecond();
  bool watch = MOTION_SENSOR && battery >= SAVER_PERCENT;
  if (watch && (motionShown || digitalRead(MOTION_PIN) == HIGH)) {
    // Somebody walking about would keep waking us, so rest first.
    watch = false;
    seconds = min(seconds, MOTION_REST_SECONDS);
  }
  if (watch) esp_sleep_enable_ext1_wakeup(1ULL << MOTION_PIN, ESP_EXT1_WAKEUP_ANY_HIGH);
  Serial.printf("Sleeping for %ld seconds\n", seconds);
  Serial.flush();
  digitalWrite(SOLAR_LED_PIN, LOW);
  if (!PROBE_ONLY) writeSolar(0x3998);  // INA219 off
  setWifi(false);
  esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  if (!PROBE_ONLY && digitalRead(BUTTON_PIN) == HIGH) {   // a stuck button must not keep us awake
    rtc_gpio_pullup_en((gpio_num_t)BUTTON_PIN);
    rtc_gpio_pulldown_dis((gpio_num_t)BUTTON_PIN);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)BUTTON_PIN, 0);
  }
  esp_deep_sleep_start();
}

void ARDUINO_ISR_ATTR onButton() { pressed = true; }

void updateButton() {
  static unsigned long pressedAt = 0;
  static bool first = true;
  if (!pressed) return;
  pressed = false;
  if (!first && millis() - pressedAt < 500) return;   // the contacts bounce
  first = false;
  pressedAt = millis();
  bluetoothOnly = !bluetoothOnly;
  Serial.println(bluetoothOnly ? "Bluetooth only: on" : "Bluetooth only: off");
}

void setup() {
  uint32_t causes = esp_sleep_get_wakeup_causes();
  bool byButton = causes >> ESP_SLEEP_WAKEUP_EXT0 & 1, byMotion = causes >> ESP_SLEEP_WAKEUP_EXT1 & 1;
  rtc_gpio_deinit((gpio_num_t)BUTTON_PIN);
  rtc_gpio_deinit((gpio_num_t)MOTION_PIN);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  if (MOTION_SENSOR) pinMode(MOTION_PIN, INPUT_PULLDOWN);
  pinMode(SOIL_POWER_PIN, OUTPUT);
  digitalWrite(SOIL_POWER_PIN, LOW);
  pinMode(SOLAR_LED_PIN, OUTPUT);
  digitalWrite(SOLAR_LED_PIN, LOW);
  if (POWER_CUT) {
    pinMode(DONE_PIN, OUTPUT);
    digitalWrite(DONE_PIN, LOW);
    setCpuFrequencyMhz(80);     // less power, and still enough for the radio
  }
  Serial.begin(115200);
  if (POWER_CUT) return runPowerCut();

  if (LANDMARK_NUMBER < 1 || LANDMARK_NUMBER > (EXTEND_WIFI && !PROBE_ONLY ? 15 : 40)) {
    Serial.println("LANDMARK_NUMBER must be from 1 to 15, or up to 40 if it doesn't extend WiFi");
  } else if (EXTEND_WIFI && strcmp(HOME_WIFI_NAME, SHARED_NAME) == 0) {
    Serial.println("SHARED_NAME must differ from HOME_WIFI_NAME");
  } else if (EXTEND_WIFI && strlen(SHARED_PASSWORD) < 8) {
    Serial.println("SHARED_PASSWORD needs 8 or more characters");
  } else {
    settingsOk = true;
  }
  if (!settingsOk) return;

  // Power-on and the reset button both start the 10 minutes of quick reports.
  // Waking from sleep and recovering from a weak battery don't.
  switchedOn = esp_reset_reason() == ESP_RST_POWERON;
  if (!PROBE_ONLY) {
    Wire.begin(SDA_PIN, SCL_PIN);
    Wire.setTimeOut(50);
  }
  if (!PROBE_ONLY && writeSolar(0x399F)) delay(2);    // INA219 on, and its first reading
  checkPower();
  // Option 3: if starting WiFi pulled the voltage too low, wait for the next turn.
  bool sagged = PROBE_ONLY && esp_reset_reason() == ESP_RST_BROWNOUT;
  if (sagged || (HAS_BATTERY && battery < EMPTY_PERCENT)) goToSleep();

  if (!PROBE_ONLY) {
    pressed = byButton;
    attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), onButton, FALLING);
  }
  moved = byMotion;
  if (MOTION_SENSOR) attachInterrupt(digitalPinToInterrupt(MOTION_PIN), onMotion, RISING);
  if (!PROBE_ONLY) {
    bluetoothOn = (bool)BLE.begin("Pip-Landmark");
    if (!bluetoothOn) Serial.println("Bluetooth did not start");
  }
  if (PROBE_ONLY || soilMv < 0) readSoil();   // before WiFi starts, to save power
  broadcast();

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);   // updateLink() does this itself
}

void loop() {
  delay(200);
  if (!settingsOk || POWER_CUT) return;
  updateButton();
  if (MOTION_SENSOR) updateMotion();

  if (millis() - checkedAt >= 5000) {
    checkPower();
    broadcast();
  }
  if (HAS_BATTERY && battery < EMPTY_PERCENT) goToSleep();

  // What should be running now?
  bool settingUp = switchedOn && millis() < SETUP_MS;
  if (!settingUp) switchedOn = false;   // millis() starts again after 49 days
  bool saver = PROBE_ONLY || (HAS_BATTERY && battery < SAVER_PERCENT);
  bool onTime = PROBE_ONLY || cycleSecond() < ON_MINUTES * 60L;
  bool running = !saver && ((charged && !ALWAYS_CYCLE) || onTime);
  bool quickReport = saver && onTime && !bluetoothOnly && PROBE_KEY[0] != 0 && reportedCycle != cycleNumber();
  // Asleep in the off time, motion wakes us just long enough to send the alert.
  bool quickAlert = motionWaiting && ALERT_URL[0] != 0 && clockSet();
  extending = EXTEND_WIFI && running && !bluetoothOnly;
  if (running || settingUp) busyAt = millis();

  bool expired = millis() - busyAt >= WAKE_MS;
  setWifi(!bluetoothOnly && (running || settingUp || ((quickReport || quickAlert) && !expired)));

  if (wifiOn) updateLink();
  bool online = wifiOn && WiFi.STA.connected() && WiFi.STA.hasIP();

  if (!triedReport || millis() - reportAt >= (settingUp || saver ? SETUP_REPORT_MS : REPORT_MS)) {
    // Read the soil without WiFi too, so Bluetooth stays up to date.
    if (online || bluetoothOnly) {
      triedReport = true;
      reportAt = millis();
      if (!PROBE_ONLY || settingUp) readSoil();
      broadcast();
      if (online && PROBE_KEY[0] != 0 && sendReport()) {
        reportedCycle = cycleNumber();
        quickReport = false;
      }
    }
  }
  if (online) updateAlerts();
  if (!motionWaiting) quickAlert = false;

  if (!running && !settingUp && (!(quickReport || quickAlert) || expired) &&
      (PROBE_ONLY || millis() - busyAt >= BURST_MS)) goToSleep();
}

// Pip-Landmark soil probe and WiFi extender for the Waveshare ESP32-S3 Mini
// (also sold as ESP32-S3-Zero). One board does both jobs:
//   - reads a soil moisture sensor and reports it to the watering timer
//   - carries your WiFi further, the same way as Pip_Extender
// Battery OK:  extends the WiFi all the time and reports every minute
// Battery low: sleeps, and wakes every 20 minutes to report
// Put the same sketch on every board. Only LANDMARK_NUMBER changes.
// Needs "esp32 by Espressif" in the Arduino Boards Manager.

#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_system.h>

// ---------- Your settings ----------
const int LANDMARK_NUMBER = 1;   // 1 to 15, different on every board, Pip_Extender ones too

const char HOME_WIFI_NAME[] = "your-wifi-name";          // 2.4 GHz WiFi
const char HOME_WIFI_PASSWORD[] = "your-wifi-password";

const bool EXTEND_WIFI = true;   // false = soil probe only
// The one network that all the extenders offer. It needs a different name from
// your home WiFi. The password needs 8 or more characters.
const char SHARED_NAME[] = "your-wifi-name-outdoor";
const char SHARED_PASSWORD[] = "your-shared-password";

// The watering timer's number address, and the PROBE_KEY from its config.h.
// Leave the key empty if this board should only extend the WiFi.
const char TIMER_ADDRESS[] = "192.168.1.50";
const char PROBE_KEY[] = "";

const bool HAS_BATTERY = true;   // false = always plugged in, no battery divider fitted

// ---------- Pins (GPIO numbers printed on the board) ----------
const int SOIL_PIN = 1;          // soil sensor AOUT, with 1 megohm to GND
const int BATTERY_PIN = 2;       // battery through a 100k / 100k divider
const int SOIL_POWER_PIN = 4;    // soil sensor VCC, so it is off between readings

// ---------- Behaviour ----------
const int LOW_PERCENT = 50;            // below this: stop extending, sleep between reports
const int RESUME_PERCENT = 60;         // back above this: extend again
const int EMPTY_PERCENT = 10;          // below this: sleep only, to spare the battery
const unsigned long REPORT_MS = 60000;       // between reports while awake
const unsigned long SETUP_REPORT_MS = 5000;  // the same, just after switching on
const unsigned long SETUP_MS = 600000;       // how long that lasts: time to calibrate
const unsigned long WAKE_MS = 45000;         // longest a wake-up may take to report
const int SLEEP_MINUTES = 20;                // the timer ignores readings over 50 minutes old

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

// Approximate resting voltage (in mV) to percent for a 3.7 V lithium-ion cell
const int CURVE[][2] = {{3000, 0}, {3450, 10}, {3600, 20}, {3680, 30}, {3740, 40}, {3800, 50},
                        {3870, 60}, {3950, 70}, {4030, 80}, {4100, 90}, {4200, 100}};

RTC_DATA_ATTR bool extending = false;  // remembered through sleep, for the 50-60% gap

bool settingsOk = false, sharing = false, switchedOn = false;
int battery = 255;                     // percent, 255 = no battery fitted
unsigned long batteryAt = 0, reportAt = 0;
bool triedReport = false, reported = false;

uint8_t parent[6];
int parentChannel = 0;
bool parentIsHome = true;
unsigned long lastOnline = 0, lastTry = 0, quietSince = 0;

// ---------- Sensors ----------

int averageMv(int pin) {
  long sum = 0;
  for (int i = 0; i < 64; i++) sum += analogReadMilliVolts(pin);
  return sum / 64;
}

int readSoilMv() {
  digitalWrite(SOIL_POWER_PIN, HIGH);
  delay(1000);                         // let the sensor's output settle
  int mv = averageMv(SOIL_PIN);
  digitalWrite(SOIL_POWER_PIN, LOW);
  return mv;
}

int batteryPercent() {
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

void checkBattery() {
  batteryAt = millis();
  if (HAS_BATTERY) battery = batteryPercent();
  if (!EXTEND_WIFI) extending = false;
  else if (!HAS_BATTERY || battery >= RESUME_PERCENT) extending = true;
  else if (battery < LOW_PERCENT) extending = false;   // 50-60%: stay as we are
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
  if (sharing && !extending) stopSharing("Battery low, stopped sharing");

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

// ---------- Reporting to the watering timer ----------

// Returns true once the timer has the reading.
bool sendReport() {
  int mv = readSoilMv();
  if (HAS_BATTERY) checkBattery();
  char body[96];
  // The last three bytes of the chip's own address let the timer notice two
  // boards that were given the same number.
  snprintf(body, sizeof body, "n=%d&mv=%d&batt=%d&chip=%lu", LANDMARK_NUMBER, mv, battery,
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
  Serial.printf("Soil %d mV, battery %d%%: ", mv, battery);
  if (code == 200) Serial.println("the timer has it");
  else if (code > 0) Serial.printf("the timer said %d %s\n", code, http.getString().c_str());
  else Serial.println("the timer did not answer");
  http.end();
  return code == 200;
}

void goToSleep() {
  Serial.printf("Sleeping for %d minutes\n", SLEEP_MINUTES);
  Serial.flush();
  WiFi.disconnect();
  WiFi.mode(WIFI_OFF);
  esp_sleep_enable_timer_wakeup(SLEEP_MINUTES * 60ULL * 1000000ULL);
  esp_deep_sleep_start();
}

void setup() {
  pinMode(SOIL_POWER_PIN, OUTPUT);
  digitalWrite(SOIL_POWER_PIN, LOW);
  Serial.begin(115200);

  if (LANDMARK_NUMBER < 1 || LANDMARK_NUMBER > 15) {
    Serial.println("LANDMARK_NUMBER must be from 1 to 15");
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
  checkBattery();
  if (HAS_BATTERY && battery < EMPTY_PERCENT) goToSleep();

  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);   // updateLink() does this itself
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  quietSince = millis();
  lastTry = quietSince - SEARCH_MS;
}

void loop() {
  delay(200);
  if (!settingsOk) return;
  if (HAS_BATTERY && millis() - batteryAt >= 10000) checkBattery();
  if (HAS_BATTERY && battery < EMPTY_PERCENT) goToSleep();

  updateLink();

  bool settingUp = switchedOn && millis() < SETUP_MS;
  if (!settingUp) switchedOn = false;   // millis() starts again after 49 days
  bool online = WiFi.STA.connected() && WiFi.STA.hasIP();
  bool reports = PROBE_KEY[0] != 0;
  if (reports && online &&
      (!triedReport || millis() - reportAt >= (settingUp || (HAS_BATTERY && !extending) ? SETUP_REPORT_MS : REPORT_MS))) {
    triedReport = true;
    reportAt = millis();
    reported = sendReport();
  }

  // Not extending: one report, or 45 seconds of trying, then sleep.
  if (HAS_BATTERY && !extending && !settingUp && (reported || !reports || millis() >= WAKE_MS)) goToSleep();
}

// WATCHDOG COLLECTOR - Refactored for ESP32-C3 SuperMini
// Fixed IP: 192.168.1.4 | Persistent LittleFS Logging | Self-Healing Router Watchdog
// select Tools → Partition Scheme → Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS), and flash once over USB.
// ============================================================================
// ARDUINO IDE FLASHING SETTINGS (Keep identical if flashing over USB/Serial):
//   Board:            ESP32C3 Dev Module
//   Partition Scheme: Minimal SPIFFS (1.9MB APP with OTA / 190KB SPIFFS)
//   USB CDC On Boot:  Enabled (if using native USB serial)
// Note: OTA updates only flash the app partition and preserve LittleFS data.
// ============================================================================

#include <time.h>
#include <esp_sntp.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ping/ping_sock.h>
#include <LittleFS.h>
#include <ArduinoOTA.h>

//#define STACODE "YOUR_VIRTUAL_BUTTONS_ACCESS_CODE_HERE"  // see https://virtualbuttons.com
#define STACODE "amzn1.ask.account.AFHAAQFF43O6XBUSKHQ537XX66QPLCHNUASFIJV6DS4R3Q2NFCMQDCXQLNKFRTM2RQ7SDI6U5RNR6IRXPUYDR4GEYKDJBV6XZKWOT4ZLLG3XRTAJBFLQHEGQZJDKX5YGTWWMJJ64XTHX7ASX4UZ6GFNJQICQI3UTIOQJUQCXSGXTFE4MULS6S7UJVRXAXVDPWQXICV6NKFB4QHQ"  // see www.virtualbuttons.com for more information

const String LastUpDated = "31st Dec 2026 ";

//const char* VirtualButtonsHost = "https://virtualbuttons.com";
const char* VirtualButtonsHost = "api.virtualbuttons.com";
const int httpsPort = 443;
const String access_code = STACODE;

// LittleFS log configuration
const char* FAIL_LOG_FILE = "/wdfaillog.csv";
const char* PROXY_LOG_FILE = "/proxylog.csv";
const int MAX_FAIL_EVENTS = 1000;   // WAS 1000
const int MAX_PROXY_EVENTS = 1000;  // WAS 1000

// Hardware pins (ESP32-C3 SuperMini)
const int LED_PIN = 8;        // Onboard blue LED on ESP32-C3 SuperMini (active LOW)
const int EXT_LED_PIN = 3;    // External BC557 PNP LED driver on GPIO 3 (5V rail)
const int PushButtonPin = 4;  // Free GPIO with internal pullup for future push button use

bool PushButtonState = HIGH;      // Current state of the local push button
bool PrevPushButtonState = HIGH;  // Previous state for edge detection
bool SetTimeWasSuccesfull = false;

WiFiClientSecure vbClient;  // Dedicated outbound TLS client for Virtual Buttons
WiFiServer server(80);      // Local HTTP web server

const long timeoutTime = 2000;  // Web page client timeout in milliseconds
//const long timeoutTime = 500;  // 500ms prevents speculative mobile pre-connect sockets from blocking loop()
unsigned long lastWebClientMillis = 0;



boolean wifiConnected = false;
bool DebugMessages = true;

String RunTimessid = "SmartStuff";
String RunTimepassword = "Password123456";

const int NUM_DEVICES = 13;

// Individual named IP variables
const IPAddress Router1IP(192, 168, 1, 1);          // index 0 (Edge Router)
const IPAddress Router2IP(192, 168, 1, 2);          // index 1
const IPAddress GarageDoorIP(192, 168, 1, 6);       // index 2
const IPAddress FloodDetectorIP(192, 168, 1, 7);    // index 3
const IPAddress FreezerIP(192, 168, 1, 8);          // index 4
const IPAddress OfficeSecurityIP(192, 168, 1, 9);   // index 5
const IPAddress TenantSecurityIP(192, 168, 1, 10);  // index 6
const IPAddress HomeSecurityIP(192, 168, 1, 11);    // index 7
const IPAddress CatFeederIP(192, 168, 1, 12);       // index 8
const IPAddress Bridge1IP(192, 168, 1, 253);        // index 9
const IPAddress Bridge2IP(192, 168, 1, 254);        // index 10
const IPAddress InternetIP(1, 1, 1, 1);             // index 11 (Cloudflare DNS)
const IPAddress MortgageChecker(192, 168, 1, 15);   // index 12

const IPAddress deviceIPs[NUM_DEVICES] = {
  Router1IP, Router2IP, GarageDoorIP, FloodDetectorIP,
  FreezerIP, OfficeSecurityIP, TenantSecurityIP, HomeSecurityIP,
  CatFeederIP, Bridge1IP, Bridge2IP, InternetIP, MortgageChecker
};

bool deviceOnline[NUM_DEVICES] = { false };  // Latest online/offline ping status

// Background pinging & edge router self-healing variables
unsigned long lastPingTime = 0;
int currentDeviceIndex = 0;
const unsigned long PING_INTERVAL = 5000;  // Ping 1 device every 5 seconds
int edgeRouterFailCount = 0;
const int EDGE_ROUTER_FAIL_LIMIT = 3;  // 3 consecutive failed pings trigger reset check
bool bootLoopGuardTripped = false;     // Prevents repeated resets during prolonged outage
const char* ROUTER_RESET_TAG = "Edge Router Unreachable - Forcing Reset";

// Watchdog check-in array (kept in RAM due to 30s update frequency)
int WDResponcesArray[25];  // Only 23 visible, 24 used as zero placeholder
byte WDResponcesArrayIndex = 0;

String LastRebootDate = "-- / --";
String LastRebootTime = "--:--:--";
float UpTimeDays = 0;

int PageMode = 0;  // 0 = WatchDog, 1 = WDFailLog, 3 = ProxyLog

String NormalFaultState = "Normal";
String NormalColor = "ForestGreen";
String FaultColor = "FireBrick";
String ID0Color = "White";              // Default
String ID39Color = "MediumBlue";        // Garage door offline
String ID38Color = "MediumAquaMarine";  // Cat feeder offline
String ID37Color = "OrangeRed";         // Flood Alarm offline
String ID36Color = "Purple";            // Tenant Burglar Alarm offline
String ID35Color = "SaddleBrown";       // Freezer Alarm offline
String ID34Color = "Gold";              // Office Alarm offline
String ID40Color = "Orange";            // 27a security
String ID41Color = "SlateGrey";         // Mortgage Checker
String ID42Color = "RoyalBlue";         // Next Thing
String ID32Color = "RoyalBlue";         // Unused
String ID31Color = "SlateGrey";         // Unused
//end chunk1
//start chunk2
int VBNumber = 0;
int StackedIndex = 0;
byte WebPageMode = 2;  // 1 = Setup, 2 = Runtime

unsigned long currentTime = millis();
unsigned long previousTime = 0;
unsigned long previousMillis = 0;

byte WDResponcesArrayFFSIndex = 0;
byte FirstFreeSlot = 0;
byte WDEntry = 0;
byte ProxyRequestID = 0;
String ProxyRequestText;
String WDEntryText;
byte WDEntrySlot = 0;
byte WDCall = 0;  // Non-zero holds ID of failed watchdog device
byte WDLoopTimer = 0;
byte WDLoopTimerThreshold = 50;  // Seconds

// Static IP configuration
IPAddress local_IP(192, 168, 1, 4);  // Fixed IP for watchdog collector is .4, 3 for testing
IPAddress gateway(192, 168, 1, 1);
IPAddress subnet(255, 255, 255, 0);
IPAddress primaryDNS(8, 8, 8, 8);    // Google DNS for NTP sync
IPAddress secondaryDNS(8, 8, 4, 4);  // Backup DNS

bool FailAlarmMute = true;
bool TestFloodAlarm = 0;
bool InfoMute = 1;  // Not muted state

// Deferred Alexa notification flags (prevents socket exhaustion)
bool pendingAlexaProxy = false;
byte pendingProxyID = 0;

byte currentseconds = 0;
byte currentminutes = 0;
byte currenthours = 0;
long currentday = 0;
long currentmonth = 0;

int AlexaNotifications = 0;
int AlexaNotificationThreshold = 0;

byte RectHeight = 110;
byte RectWidth = 10;
String RectColor = "Black";

// Forward declarations
boolean connectWifi();
void SetTime(bool logSlip = false);
void MapColor();
void FindFreeSlot();
void ClearWDEntrySlots();
void RotateAndCheckWDArray();
void TwitchLED();
void NotifyAlexa();
void NotifyAlexaProxy(byte reqID);
void appendLogEvent(const char* filename, const char* eventText, int maxEvents);
void streamLogToClient(WiFiClient& webClient, const char* filename, const char* eventHeader);
bool lastThreeFailsWereRouterResets();
const char* getEsp32ResetReasonText();
void streamCsvDownload(WiFiClient& webClient, const char* filename, const char* downloadName, const char* csvHeader);

// Returns human-readable reset reason for ESP32-C3
const char* getEsp32ResetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "Power-On Reset";
    case ESP_RST_EXT: return "External Pin Reset";
    case ESP_RST_SW: return "Software Restart, possibly OTA update";
    case ESP_RST_PANIC: return "Exception / Panic Reset";
    case ESP_RST_INT_WDT: return "Interrupt Watchdog Reset";
    case ESP_RST_TASK_WDT: return "Task Watchdog Reset";
    case ESP_RST_WDT: return "Other Watchdog Reset";
    case ESP_RST_DEEPSLEEP: return "Deep Sleep Wake";
    case ESP_RST_BROWNOUT: return "Brownout Voltage Reset";
    case ESP_RST_SDIO: return "SDIO Reset";
    default: return "Unknown Reset";
  }
}  // end getEsp32ResetReasonText

void setLeds(bool turnOn) {
  // Onboard LED on GPIO 8 (3.3V active LOW)
  digitalWrite(LED_PIN, turnOn ? LOW : HIGH);

  // External BC557 on GPIO 3 (5V emitter: drive LOW to turn ON, float INPUT to turn OFF)
  if (turnOn) {
    pinMode(EXT_LED_PIN, OUTPUT);
    digitalWrite(EXT_LED_PIN, LOW);
  } else {
    pinMode(EXT_LED_PIN, INPUT);  // High-Z off state
  }
}  // end setLeds


// Appends a single CSV line (Date,Time,Event) to LittleFS and trims oldest if over cap
void appendLogEvent(const char* filename, const char* eventText, int maxEvents) {
  char dateBuf[16];
  char timeBuf[16];
  snprintf(dateBuf, sizeof(dateBuf), "%02ld / %02ld", currentday, currentmonth);
  snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d:%02d", currenthours, currentminutes, currentseconds);

  File f = LittleFS.open(filename, FILE_APPEND);
  if (!f) {
    Serial.print("Failed to open log for append: ");
    Serial.println(filename);
    return;
  }
  f.print(dateBuf);
  f.print(",");
  f.print(timeBuf);
  f.print(",");
  f.println(eventText);
  f.close();

  // Count lines and trim only when file exceeds maxEvents + 5 (reduces flash wear)
  File rf = LittleFS.open(filename, FILE_READ);
  if (!rf) return;

  int lineCount = 0;
  while (rf.available()) {
    if (rf.read() == '\n') lineCount++;
  }

  if (lineCount > maxEvents + 50) {
    rf.seek(0);
    int linesToSkip = lineCount - maxEvents;
    int skipped = 0;
    while (rf.available() && skipped < linesToSkip) {
      if (rf.read() == '\n') skipped++;
    }

    File tf = LittleFS.open("/temp.csv", FILE_WRITE);
    if (tf) {
      uint8_t buf[128];
      while (rf.available()) {
        size_t len = rf.read(buf, sizeof(buf));
        tf.write(buf, len);
      }
      tf.close();
      rf.close();
      LittleFS.remove(filename);
      LittleFS.rename("/temp.csv", filename);
      return;
    }
  }
  rf.close();
}  // end appendLogEvent
//end chunk2
//start chunk3

// Streams LittleFS CSV log lines in reverse order (newest at top) in a vertically aligned table
void streamLogToClient(WiFiClient& webClient, const char* filename, const char* eventHeader) {
  webClient.println(F("<table style=\"margin:14px auto; border-collapse:collapse; text-align:left; font-size:15px;\">"));
  webClient.println(F("<thead><tr style=\"border-bottom:2px solid #444;\">"));
  webClient.println(F("<th style=\"padding:6px 14px; text-align:center; white-space:nowrap;\">Date</th>"));
  webClient.println(F("<th style=\"padding:6px 14px; text-align:center; white-space:nowrap;\">Time</th>"));
  webClient.print(F("<th style=\"padding:6px 14px; text-align:left;\">"));
  webClient.print(eventHeader);
  webClient.println(F("</th></tr></thead><tbody>"));

  File f = LittleFS.open(filename, FILE_READ);
  if (!f || f.size() == 0) {
    webClient.println(F("<tr><td style=\"padding:6px 14px; text-align:center;\">-</td><td style=\"padding:6px 14px; text-align:center;\">-</td><td style=\"padding:6px 14px;\">No events logged yet</td></tr>"));
    webClient.println(F("</tbody></table>"));
    if (f) f.close();
    return;
  }

  const int MAX_OFFSETS = 1060;
  uint32_t* offsets = (uint32_t*)malloc(MAX_OFFSETS * sizeof(uint32_t));
  if (!offsets) {
    webClient.println(F("<tr><td colspan=\"3\">Memory allocation error</td></tr></tbody></table>"));
    f.close();
    return;
  }

  int count = 0;
  offsets[count++] = 0;
  while (f.available() && count < MAX_OFFSETS) {
    if (f.read() == '\n') {
      uint32_t pos = f.position();
      if (pos < f.size()) {
        offsets[count++] = pos;
      }
    }
  }

  char lineBuf[180];
  for (int i = count - 1; i >= 0; i--) {
    f.seek(offsets[i]);
    size_t len = f.readBytesUntil('\n', lineBuf, sizeof(lineBuf) - 1);
    lineBuf[len] = '\0';
    if (len > 0 && lineBuf[len - 1] == '\r') {
      lineBuf[len - 1] = '\0';
    }
    if (strlen(lineBuf) == 0) continue;

    char* firstComma = strchr(lineBuf, ',');
    char* secondComma = firstComma ? strchr(firstComma + 1, ',') : nullptr;

    if (firstComma && secondComma) {
      *firstComma = '\0';
      *secondComma = '\0';
      webClient.print(F("<tr style=\"border-bottom:1px solid #e0e0e0;\"><td style=\"padding:5px 14px; text-align:center; white-space:nowrap; font-variant-numeric:tabular-nums;\">"));
      webClient.print(lineBuf);
      webClient.print(F("</td><td style=\"padding:5px 14px; text-align:center; white-space:nowrap; font-variant-numeric:tabular-nums;\">"));
      webClient.print(firstComma + 1);
      webClient.print(F("</td><td style=\"padding:5px 14px; text-align:left;\">"));
      webClient.print(secondComma + 1);
      webClient.println(F("</td></tr>"));
    } else {
      webClient.print(F("<tr><td colspan=\"3\" style=\"padding:5px 14px;\">"));
      webClient.print(lineBuf);
      webClient.println(F("</td></tr>"));
    }
  }

  free(offsets);
  webClient.println(F("</tbody></table>"));
  f.close();
}  // end streamLogToClient

// Streams a LittleFS CSV log file as a browser download attachment
void streamCsvDownload(WiFiClient& webClient, const char* filename, const char* downloadName, const char* csvHeader) {
  webClient.println(F("HTTP/1.1 200 OK"));
  webClient.println(F("Content-Type: text/csv"));
  webClient.print(F("Content-Disposition: attachment; filename=\""));
  webClient.print(downloadName);
  webClient.println(F("\""));
  webClient.println(F("Connection: close"));
  webClient.println();
  webClient.println(csvHeader);

  File f = LittleFS.open(filename, FILE_READ);
  if (f) {
    uint8_t buf[256];
    while (f.available()) {
      size_t len = f.read(buf, sizeof(buf));
      webClient.write(buf, len);
    }
    f.close();
  }
  webClient.println();
}  // end streamCsvDownload



// Helper: converts "DD / MM" and "HH:MM:SS" into approximate minutes since start of year
long timestampToMinutes(const char* dateStr, const char* timeStr) {
  int d = 0, m = 0, hr = 0, mn = 0, sc = 0;
  if (sscanf(dateStr, "%d / %d", &d, &m) != 2) return -1;
  if (sscanf(timeStr, "%d:%d:%d", &hr, &mn, &sc) != 3) return -1;
  if (m <= 0 || d <= 0) return -1;
  return ((long)m * 44640L) + ((long)d * 1440L) + ((long)hr * 60L) + mn;
}  // end timestampToMinutes


// Checks if 3 edge-router ping resets occurred within the last 15 minutes
bool lastThreeFailsWereRouterResets() {
  File f = LittleFS.open(FAIL_LOG_FILE, FILE_READ);
  if (!f || f.size() == 0) {
    if (f) f.close();
    return false;
  }

  const int RING_SIZE = 30;
  uint32_t ringOffsets[RING_SIZE];
  int totalLines = 0;

  ringOffsets[totalLines % RING_SIZE] = 0;
  totalLines++;

  while (f.available()) {
    if (f.read() == '\n') {
      uint32_t pos = f.position();
      if (pos < f.size()) {
        ringOffsets[totalLines % RING_SIZE] = pos;
        totalLines++;
      }
    }
  }

  long nowMins = ((long)currentmonth * 44640L) + ((long)currentday * 1440L) + ((long)currenthours * 60L) + currentminutes;
  int recentRouterResets = 0;
  int significantEventsChecked = 0;
  char lineBuf[120];

  int startIdx = totalLines - 1;
  int endIdx = (totalLines > RING_SIZE) ? (totalLines - RING_SIZE) : 0;

  for (int i = startIdx; i >= endIdx && significantEventsChecked < 3; i--) {
    f.seek(ringOffsets[i % RING_SIZE]);
    size_t len = f.readBytesUntil('\n', lineBuf, sizeof(lineBuf) - 1);
    lineBuf[len] = '\0';
    if (strlen(lineBuf) == 0) continue;

    if (strstr(lineBuf, "Software Restart") != nullptr || strstr(lineBuf, "Boot Heap =") != nullptr || strstr(lineBuf, "Heap:") != nullptr || strstr(lineBuf, "Heap =") != nullptr || strstr(lineBuf, "Late SNTP") != nullptr || strstr(lineBuf, "WiFi Reconnected") != nullptr || strstr(lineBuf, "Boot-Loop Guard") != nullptr || strstr(lineBuf, "SNTP Sync Failed") != nullptr || strstr(lineBuf, "RTC Resync") != nullptr || strstr(lineBuf, "Ping Failed:") != nullptr || strstr(lineBuf, "Ping Restored:") != nullptr) {
      continue;
    }




    significantEventsChecked++;
    if (strstr(lineBuf, ROUTER_RESET_TAG) != nullptr) {
      char* firstComma = strchr(lineBuf, ',');
      char* secondComma = firstComma ? strchr(firstComma + 1, ',') : nullptr;
      if (firstComma && secondComma) {
        *firstComma = '\0';
        *secondComma = '\0';
        long eventMins = timestampToMinutes(lineBuf, firstComma + 1);
        long ageMins = (nowMins > 0 && eventMins > 0) ? (nowMins - eventMins) : 0;
        if (ageMins < -500000L) ageMins += 535680L;
        if (ageMins >= 0 && ageMins <= 15) {
          recentRouterResets++;
        }
      }
    }
  }

  f.close();
  return (recentRouterResets >= 3);
}  // end lastThreeFailsWereRouterResets




//start chunk4

void setup() {
  pinMode(LED_PIN, OUTPUT);
  setLeds(false);  // Both onboard and external LEDs OFF initially
  pinMode(PushButtonPin, INPUT_PULLUP);

  Serial.begin(115200);
  Serial.println("void setup starting ");
  Serial.println("Booting Watchdog ESP32-C3, 2 sec delay...");
  delay(2000);

  // Mount LittleFS (auto-formats on first run on new ESP32-C3)
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS Mount Failed!");
  } else {
    Serial.println("LittleFS Mounted successfully.");
  }

  Serial.println("flashing LEDs to indicate boot...");
  for (int b = 0; b < 3; b++) {
    setLeds(true);
    delay(100);
    setLeds(false);
    delay(100);
  }
  Serial.println("boot flashing is over....");

  wifiConnected = connectWifi();

  if (wifiConnected) {
    Serial.println("flashing slow twice to indicate wifi connected...");
    for (int b = 0; b < 2; b++) {
      setLeds(true);
      delay(1000);
      setLeds(false);
      delay(1000);
    }

    Serial.println("");
    Serial.println("WiFi connected.");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    server.begin();
    Serial.println("mid void setup, wifi is connected");
  }

  WDResponcesArray[24] = 0;  // Zero placeholder

  SetTime();  // Sync clock using automatic NZST/NZDT rules
  Serial.println("clock is synced (or it should be)...");
  delay(1000);

  // Save reboot date/time
  char bootDateBuf[16];
  char bootTimeBuf[16];
  snprintf(bootDateBuf, sizeof(bootDateBuf), "%02ld / %02ld", currentday, currentmonth);
  snprintf(bootTimeBuf, sizeof(bootTimeBuf), "%02d:%02d:%02d", currenthours, currentminutes, currentseconds);
  LastRebootDate = String(bootDateBuf);
  LastRebootTime = String(bootTimeBuf);

  // Persist boot reason to LittleFS
  appendLogEvent(FAIL_LOG_FILE, getEsp32ResetReasonText(), MAX_FAIL_EVENTS);

  // Allow TLS connections to Virtual Buttons without certificate chain overhead
  vbClient.setInsecure();

  ArduinoOTA.setHostname("WatchDog");
  ArduinoOTA.begin();

  Serial.println("flashing slow to indicate setup complete...");
  for (int b = 0; b < 4; b++) {
    setLeds(true);
    delay(1000);
    setLeds(false);
    delay(1000);
  }
  Serial.println("end of void setup... Delaying 1 sec...");
  delay(1000);
}  // end void setup

// Native ESP-IDF 3-packet ICMP ping (250ms spacing + safe session teardown)
bool pingSingleHost(IPAddress targetIP, uint32_t perPacketTimeoutMs = 800) {
  volatile bool gotReply = false;

  ip_addr_t targetAddr;
  ip4_addr_set_u32(&targetAddr.u_addr.ip4, (uint32_t)targetIP);
  targetAddr.type = IPADDR_TYPE_V4;

  esp_ping_config_t pingConfig = ESP_PING_DEFAULT_CONFIG();
  pingConfig.target_addr = targetAddr;
  pingConfig.count = 3;  // 3 packets spaced 250ms apart
  pingConfig.interval_ms = 250;
  pingConfig.timeout_ms = perPacketTimeoutMs;

  esp_ping_callbacks_t cbs = {};
  cbs.cb_args = (void*)&gotReply;
  cbs.on_ping_success = [](esp_ping_handle_t hdl, void* args) {
    *(volatile bool*)args = true;
  };

  esp_ping_handle_t pingHandle = nullptr;
  if (esp_ping_new_session(&pingConfig, &cbs, &pingHandle) == ESP_OK && pingHandle != nullptr) {
    esp_ping_start(pingHandle);
    unsigned long startWait = millis();
    while (!gotReply && (millis() - startWait < 1800)) {
      delay(10);
    }
    esp_ping_stop(pingHandle);
    delay(20);  // Let background ping task finish any in-flight callback before freeing session
    esp_ping_delete_session(pingHandle);
  }
  return gotReply;
}  // end pingSingleHost



// Human-readable device names matching deviceIPs[0..12]
const char* deviceNames[NUM_DEVICES] = {
  "Edge Router 1 @27 (192.168.1.1)",
  "User Router 2 @27A (192.168.1.2)",
  "Garage Door @27 (192.168.1.6)",
  "Flood Detector @27 (192.168.1.7)",
  "Freezer Alarm @27 (192.168.1.8)",
  "Office Security @27 (192.168.1.9)",
  "Tenant Security @27 (192.168.1.10)",
  "Home Security @27A (192.168.1.11)",
  "Cat Feeder @27 (192.168.1.12)",
  "AP Bridge 1 @ 27 (192.168.1.253)",
  "STA Bridge 2 @ 27A (192.168.1.254)",
  "Chorus Fibre Proxy @World (1.1.1.1)",
  "27 Mortgage Checker @27A (192.168.1.15)"
};

// Tracks whether each device was previously online (starts false until first successful ping after boot)
bool prevDeviceOnline[NUM_DEVICES] = { false };

void updatePingStatuses() {

 // extern unsigned long lastWebClientMillis;
  if (millis() - lastWebClientMillis < 3000) return;  // Yield network stack while user is browsing

  if (millis() - lastPingTime >= PING_INTERVAL) {
    lastPingTime = millis();

    // Ping only the current device in the queue
    bool pingSuccess = pingSingleHost(deviceIPs[currentDeviceIndex], 800);
    deviceOnline[currentDeviceIndex] = pingSuccess;

    // Log state transitions (Online -> Offline or Offline -> Online) to WDFailLog
    if (pingSuccess && !prevDeviceOnline[currentDeviceIndex]) {
      prevDeviceOnline[currentDeviceIndex] = true;
      char pingUpBuf[72];
      snprintf(pingUpBuf, sizeof(pingUpBuf), "Ping Restored: %s", deviceNames[currentDeviceIndex]);
      appendLogEvent(FAIL_LOG_FILE, pingUpBuf, MAX_FAIL_EVENTS);
    } else if (!pingSuccess && prevDeviceOnline[currentDeviceIndex]) {
      prevDeviceOnline[currentDeviceIndex] = false;
      char pingDownBuf[72];
      snprintf(pingDownBuf, sizeof(pingDownBuf), "Ping Failed: %s", deviceNames[currentDeviceIndex]);
      appendLogEvent(FAIL_LOG_FILE, pingDownBuf, MAX_FAIL_EVENTS);
    }

    // Monitor Edge Router (Router1IP at index 0) for 3-strike self-healing reset
    if (currentDeviceIndex == 0) {
      if (pingSuccess) {
        if (edgeRouterFailCount > 0 || bootLoopGuardTripped) {
          Serial.println("Edge Router ping recovered.");
        }
        edgeRouterFailCount = 0;
        bootLoopGuardTripped = false;  // Re-arm auto-reset once network recovers
      } else {
        edgeRouterFailCount++;
        Serial.print("Edge Router ping failed. Consecutive fails = ");
        Serial.println(edgeRouterFailCount);

        if (edgeRouterFailCount >= EDGE_ROUTER_FAIL_LIMIT) {
          if (lastThreeFailsWereRouterResets()) {
            if (!bootLoopGuardTripped) {
              Serial.println("Boot-loop guard active: last 3 resets were router ping failures. Pausing resets.");
              appendLogEvent(FAIL_LOG_FILE, "Boot-Loop Guard: Edge Router down, auto-reset paused", MAX_FAIL_EVENTS);
              bootLoopGuardTripped = true;
            }
            edgeRouterFailCount = 0;  // Reset counter so it doesn't spam checks
          } else {
            Serial.println("Edge Router unreachable 3 times - logging and forcing ESP32 restart!");
            appendLogEvent(FAIL_LOG_FILE, ROUTER_RESET_TAG, MAX_FAIL_EVENTS);
            delay(500);  // Allow LittleFS flush to complete cleanly
            ESP.restart();
          }
        }
      }
    }

    // Move to the next device, wrapping back to 0 after the last
    currentDeviceIndex++;
    if (currentDeviceIndex >= NUM_DEVICES) {
      currentDeviceIndex = 0;
    }
  }
}  // end updatePingStatuses


//start chunk5
void loop() {

  updatePingStatuses();  // Runs in the background

  // Auto-sync RTC as soon as internet (1.1.1.1) recovers after a cold-boot outage
  if (!SetTimeWasSuccesfull && deviceOnline[11]) {
    Serial.println("Internet (1.1.1.1) reachable - retrying SNTP clock sync...");
    SetTime();
    if (SetTimeWasSuccesfull) {
      char syncBuf[64];
      snprintf(syncBuf, sizeof(syncBuf), "Late SNTP Clock Sync Succeeded (%02ld/%02ld %02d:%02d:%02d)",
               currentday, currentmonth, currenthours, currentminutes, currentseconds);
      appendLogEvent(FAIL_LOG_FILE, syncBuf, MAX_FAIL_EVENTS);
    }
  }


  if (WiFi.status() != WL_CONNECTED) {
    unsigned long wifiDropStart = millis();
    Serial.println("WiFi connection lost - attempting reconnect...");
    delay(10);
    if (connectWifi()) {
      unsigned long downSecs = (millis() - wifiDropStart) / 1000;
      char wifiLogBuf[72];
      snprintf(wifiLogBuf, sizeof(wifiLogBuf), "WiFi Reconnected (was offline %lu s)", downSecs);
      appendLogEvent(FAIL_LOG_FILE, wifiLogBuf, MAX_FAIL_EVENTS);
    }
    return;
  }


  // Read local push button (active LOW with INPUT_PULLUP) and log events to ProxyLog
  PushButtonState = digitalRead(PushButtonPin);
  if (PushButtonState == LOW && PrevPushButtonState == HIGH) {
    Serial.println("Push Button Just pushed");
    appendLogEvent(PROXY_LOG_FILE, "Local Push Button Pressed", MAX_PROXY_EVENTS);
    TwitchLED();
    delay(20);  // Simple debounce
  }
  if (PushButtonState == HIGH && PrevPushButtonState == LOW) {
    Serial.println("Push Button Just released");
    appendLogEvent(PROXY_LOG_FILE, "Local Push Button Released", MAX_PROXY_EVENTS);
    delay(20);  // Simple debounce
  }
  PrevPushButtonState = PushButtonState;

WiFiClient client = server.available();  // Back to proven working behavior
if (client) {
  //lastWebClientMillis = millis();
  Serial.println("New Client.");


      String header = "";
      String currentLine = "";
      currentTime = millis();
      previousTime = currentTime;

      while (client.connected() && currentTime - previousTime <= timeoutTime) {
        currentTime = millis();
        if (client.available()) {
          char c = client.read();
          Serial.write(c);
          if (header.length() < 512) {  // Cap header size to prevent runaway memory growth
            header += c;
          }
          if (c == '\n') {
            if (currentLine.length() == 0) {
              // 1. CSV file download requests

              if (header.indexOf("GET /wdfaillog.csv") >= 0) {
                streamCsvDownload(client, FAIL_LOG_FILE, "wdfaillog.csv", "Date,Time,Event");
                break;
              }
              if (header.indexOf("GET /proxylog.csv") >= 0) {
                streamCsvDownload(client, PROXY_LOG_FILE, "proxylog.csv", "Date,Time,Event Info");
                break;
              }

              // 2. Fast-reject browser favicon requests
              if (header.indexOf("GET /favicon.ico") >= 0) {
                client.println(F("HTTP/1.1 204 No Content"));
                client.println(F("Connection: close"));
                client.println();
                break;
              }

              // Handle raw CSV file upload restore
              if (header.indexOf("POST /uploadFail") >= 0 || header.indexOf("POST /uploadProxy") >= 0) {
                const char* targetFile = (header.indexOf("POST /uploadFail") >= 0) ? FAIL_LOG_FILE : PROXY_LOG_FILE;

                // Parse Content-Length from HTTP headers
                long contentLen = 0;
                int clIdx = header.indexOf("Content-Length:");
                if (clIdx >= 0) {
                  contentLen = header.substring(clIdx + 15).toInt();
                }

                File wf = LittleFS.open(targetFile, FILE_WRITE);
                if (wf && contentLen > 0) {
                  long bytesRead = 0;
                  bool firstLineChecked = false;
                  String firstLineBuf = "";
                  unsigned long ulStart = millis();

                  while (bytesRead < contentLen && (millis() - ulStart < 10000)) {
                    if (client.available()) {
                      char ch = client.read();
                      bytesRead++;
                      ulStart = millis();

                      // Strip optional "Date,Time,..." CSV download header on line 1
                      if (!firstLineChecked) {
                        firstLineBuf += ch;
                        if (ch == '\n') {
                          firstLineChecked = true;
                          if (!firstLineBuf.startsWith("Date,Time,")) {
                            wf.print(firstLineBuf);
                          }
                        }
                      } else {
                        wf.write((uint8_t)ch);
                      }
                    }
                  }
                  wf.close();
                }

                client.println(F("HTTP/1.1 200 OK"));
                client.println(F("Content-Type: text/plain"));
                client.println(F("Connection: close"));
                client.println();
                client.println(F("Restore complete!"));
                break;
              }

            // Standard HTTP/1.1 headers for all HTML pages and endpoint responses
              client.println(F("HTTP/1.1 200 OK"));
              client.println(F("Content-Type: text/html; charset=utf-8"));
              client.println(F("Connection: close"));
              client.println();

              // WatchDog Endpoint Check-Ins
              if (header.indexOf("Host: WatchDog Endpoint41") >= 0) {
                WDEntry = 41;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint39") >= 0) {
                WDEntry = 39;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint38") >= 0) {
                WDEntry = 38;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint37") >= 0) {
                WDEntry = 37;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint36") >= 0) {
                WDEntry = 36;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint35") >= 0) {
                WDEntry = 35;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint34") >= 0) {
                WDEntry = 34;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint40") >= 0) {
                WDEntry = 40;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint32") >= 0) {
                WDEntry = 32;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint31") >= 0) {
                WDEntry = 31;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }
              if (header.indexOf("Host: WatchDog Endpoint30\r") >= 0) {
                WDEntry = 30;
                ClearWDEntrySlots();
                FindFreeSlot();
                WDResponcesArray[FirstFreeSlot] = WDEntry;
                TwitchLED();
              }

              // Proxy Requests (logged to LittleFS and queued for Alexa Virtual Buttons)
              auto handleProxyEvent = [&](byte id, const char* desc) {
                ProxyRequestText = desc;
                ProxyRequestID = id;
                pendingAlexaProxy = true;
                pendingProxyID = id;
                appendLogEvent(PROXY_LOG_FILE, desc, MAX_PROXY_EVENTS);
                TwitchLED();
              };

              if (header.indexOf("Host: ProxyRequest02") >= 0) handleProxyEvent(2, "27a Security Set");
              if (header.indexOf("Host: ProxyRequest03") >= 0) handleProxyEvent(3, "27a Security UnSet");
              if (header.indexOf("Host: ProxyRequest04") >= 0) handleProxyEvent(4, "27a Security Alarm Disarm with No Auth key found");
              if (header.indexOf("Host: ProxyRequest05") >= 0) handleProxyEvent(5, "Mortgage OffSet is sufficent");
              if (header.indexOf("Host: ProxyRequest06") >= 0) handleProxyEvent(6, "Mortgage OffSet is TOO LOW");
              if (header.indexOf("Host: ProxyRequest14") >= 0) handleProxyEvent(14, "Cat Fed");
              if (header.indexOf("Host: ProxyRequest15") >= 0) handleProxyEvent(15, "Garage Door Opened");
              if (header.indexOf("Host: ProxyRequest16") >= 0) handleProxyEvent(16, "Garage Door Closing");
              if (header.indexOf("Host: ProxyRequest17") >= 0) handleProxyEvent(17, "Flood Alarm!!");
              if (header.indexOf("Host: ProxyRequest18") >= 0) handleProxyEvent(18, "Spare18");
              if (header.indexOf("Host: ProxyRequest19") >= 0) handleProxyEvent(19, "Spare19");
              if (header.indexOf("Host: ProxyRequest20") >= 0) handleProxyEvent(20, "Tenant Burglar Alarm Exit Delay");
              if (header.indexOf("Host: ProxyRequest21") >= 0) handleProxyEvent(21, "Tenant Burglar Alarm Entry Delay");
              if (header.indexOf("Host: ProxyRequest22") >= 0) handleProxyEvent(22, "Tenant Burglar Alarm Set");
              if (header.indexOf("Host: ProxyRequest23") >= 0) handleProxyEvent(23, "Tenant Burglar Alarm Unset");
              if (header.indexOf("Host: ProxyRequest24") >= 0) handleProxyEvent(24, "Tenant Burglar Alarm Activated!");
              if (header.indexOf("Host: ProxyRequest25") >= 0) handleProxyEvent(25, "Tenant Burglar Alarm Extended Exit Delay");
              if (header.indexOf("Host: ProxyRequest26") >= 0) handleProxyEvent(26, "Freezer Temp Threshold Exceeded");
              if (header.indexOf("Host: ProxyRequest27") >= 0) handleProxyEvent(27, "Freezer Door Open");
              if (header.indexOf("Host: ProxyRequest28") >= 0) handleProxyEvent(28, "Spare28");
              if (header.indexOf("Host: ProxyRequest30") >= 0) handleProxyEvent(30, "Office Alarm Set");
              if (header.indexOf("Host: ProxyRequest31") >= 0) handleProxyEvent(31, "Office Alarm Unset");
              if (header.indexOf("Host: ProxyRequest32") >= 0) handleProxyEvent(32, "Office Alarm Exit or Entry Delay");
              if (header.indexOf("Host: ProxyRequest33") >= 0) handleProxyEvent(33, "Office Alarm Sounding!");

              // Web navigation and control routes
              if (header.indexOf("GET /WatchDog") >= 0) {
                WebPageMode = 2;
                PageMode = 0;
                TwitchLED();
              }
              if (header.indexOf("GET /WDFailLog") >= 0) {
                WebPageMode = 2;
                PageMode = 1;
                TwitchLED();
              }
              if (header.indexOf("GET /ProxyLog") >= 0) {
                WebPageMode = 2;
                PageMode = 2;
                TwitchLED();
              }
              if (header.indexOf("GET /ProxyLog2") >= 0) {
                WebPageMode = 2;
                PageMode = 3;
                TwitchLED();
              }
              if (header.indexOf("GET /Restore") >= 0) {
                WebPageMode = 2;
                PageMode = 4;
                TwitchLED();
              }

              if (header.indexOf("GET /MuteFailAlarm") >= 0) { FailAlarmMute = 1; }
              if (header.indexOf("GET /UnMuteFailAlarm") >= 0) { FailAlarmMute = 0; }
              if (header.indexOf("GET /TestFloodAlarm") >= 0) {
                Serial.println("Test button detected by GET.");
                Serial.println("Test button routine running.");
                handleProxyEvent(17, "Test Flood Alarm!!");
                TestFloodAlarm = 0;
              }
              if (header.indexOf("GET /IncAlexaNotifyThreshold") >= 0) { AlexaNotificationThreshold++; }
              if (header.indexOf("GET /DecAlexaNotifyThreshold") >= 0) { AlexaNotificationThreshold--; }
              //start chunk6
              switch (WebPageMode) {
                case 1:
                  break;

                case 2:  // Runtime Mode
                  client.println(F("<!DOCTYPE html><html>"));
                  client.println(F("<head><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"));
                  client.println(F("<link rel=\"icon\" href=\"data:,\">"));
                  client.println(F("<style>html { font-family: Helvetica; display: inline; margin: 0; margin-top:0px; padding: 0; text-align: center;}"));
                  client.print(F("@keyframes pulse-ok { 0%, 100% { opacity: 1; transform: scale(1); } 50% { opacity: 0.4; transform: scale(1.08); } }"));
                  client.print(F("@keyframes blink-err { 0%, 100% { opacity: 1; } 50% { opacity: 0.25; } }"));
                  client.print(F(".ok-wave { animation: pulse-ok 1.8s infinite ease-in-out; transform-origin: center; }"));
                  client.print(F(".err-icon { animation: blink-err 1s infinite; }"));
                  client.print(F(".net-card { width: 82px; text-align: center; font-family: sans-serif; display: flex; flex-direction: column; align-items: center; }"));
                  client.print(F(".net-card a { text-decoration: none; color: inherit; display: flex; flex-direction: column; align-items: center; width: 100%; height: 100%; }"));
                  client.print(F(".net-card p { margin: 2px 0 6px 0; font-size: 13px; line-height: 1.2; min-height: 3.6em; display: flex; align-items: flex-end; justify-content: center; }"));
                  client.print(F(".net-card svg { display: block; margin: 0 auto 6px auto; flex-shrink: 0; }"));
                  client.print(F(".net-card div { width: 100%; box-sizing: border-box; margin-top: auto; }"));
                  client.println(F(".button { background-color: #195B6A; border: none; color: white; padding: 16px 40px;"));
                  client.println(F("text-decoration: none; font-size: 30px; margin: 2px; cursor: pointer;}"));
                  client.println(".genericrectangle { background-color: brown; border: none; color: white; padding: " + String(RectHeight) + "px " + String(RectWidth) + "px;}");
                  client.println(".buttonFault {background-color:" + String(FaultColor) + ";}");
                  client.println(".buttonNormal {background-color:" + String(NormalColor) + ";}</style></head>");
                  client.println(F("<body><h1>SmartHome Network Status</h1>"));

                  switch (PageMode) {
                    case 0:  // WatchDog Dashboard
                      {
                        char dtBuf[16];
                        snprintf(dtBuf, sizeof(dtBuf), "%02ld / %02ld", currentday, currentmonth);
                        client.println("<p>Current Date is " + String(dtBuf) + "</p>");

                        snprintf(dtBuf, sizeof(dtBuf), "%02d:%02d:%02d", currenthours, currentminutes, currentseconds);
                        client.println("<p>Current Time is " + String(dtBuf) + "</p>");

                        client.println("<p>Last updated on " + LastUpDated + "</p>");

                        // Plot Watchdog Responces
                        client.println(F("<p>Watchdog Responces: </p>"));
                        RectWidth = 20;
                        RectHeight = 60;

                        client.print(F("<div class=\"chart\" style=\"border:1px solid black; display:inline-flex; gap:2px; padding:0 12px 8px 12px;\">"));
                        for (StackedIndex = 0; StackedIndex < 24; StackedIndex++) {
                          MapColor();
                          client.print("<div style=\"width:" + String(RectWidth) + "px; display:flex; flex-direction:column; align-items:center;\">");
                          client.print("<div style=\"width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + RectColor + ";\"></div>");
                          client.print("<div style=\"margin-top:16px; font-size:14px; line-height:1;\">" + String(StackedIndex) + "</div>");
                          client.print(F("</div>"));
                        }
                        client.print(F("</div>"));

                        // Navigation Buttons
                        client.println(F("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a></p>"));

                        // Mute Button
                        if (FailAlarmMute == 1) {
                          client.println(F("<p><a href=\"/UnMuteFailAlarm\"><button class=\"buttonsmall\"> Fail Mute</button></a> </p>"));
                        } else {
                          client.println(F("<p><a href=\"/MuteFailAlarm\"><button class=\"buttonsmall\">Fail Unmute</button></a></p>"));
                        }

                        // Test Flood Alarm Button
                        client.println(F("<p><a href=\"/TestFloodAlarm\"><button class=\"buttonsmall\"> Test Flood Alarm</button></a> </p>"));

                        // Color Key
                        client.println(F("<p>Color Key:</p>"));
                        RectWidth = 60;
                        RectHeight = 60;

                        client.print(F("<div class=\"chart\" style=\"border:1px solid black; display:inline-flex; gap:6px; padding:8px; align-items:stretch;\">"));

                        auto printKeyItem = [&](const String& color, const char* label, bool online, const char* ipSuffix) {
                          client.print(F("<div style=\"width:76px; display:flex; flex-direction:column; align-items:center; text-align:center;\">"));
                          client.print("<div style=\"width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + color + ";\"></div>");
                          client.print("<p style=\"margin:8px 0; flex-grow:1; line-height:1.2;\">" + String(label) + "</p>");
                          client.print("<a href=\"http://192.168.1." + String(ipSuffix) + "\" target=\"_blank\" rel=\"noopener noreferrer\" style=\"display:block; width:100%; box-sizing:border-box; padding:4px 2px; border-radius:4px; color:white; text-decoration:none; font-size:10px; white-space:nowrap; background-color:");
                          client.print(online ? "green" : "red");
                          client.print(";\">192.168.1." + String(ipSuffix) + "</a>");
                          client.print(F("</div>"));
                        };


                        printKeyItem(ID39Color, "Garage Door", deviceOnline[2], "6");
                        printKeyItem(ID38Color, "Cat Feeder", deviceOnline[8], "12");
                        printKeyItem(ID37Color, "Flood Alarm", deviceOnline[3], "7");
                        printKeyItem(ID36Color, "Tenant Security", deviceOnline[6], "10");
                        printKeyItem(ID35Color, "Freezer Alarm", deviceOnline[4], "8");
                        printKeyItem(ID34Color, "Office Security", deviceOnline[5], "9");
                        printKeyItem(ID40Color, "Home Security", deviceOnline[7], "11");
                        printKeyItem(ID41Color, "Mortgage Checker", deviceOnline[12], "15");
                        //start 7a was somewhere here
                        //map part 1 starts here
                        client.print(F("</div>"));

                        // Network Topology Map
                        client.print(F("<div style=\"display:flex; gap:6px; align-items:stretch; width:fit-content; margin:24px auto 0 auto;\">"));

                        // 0. CHORUS FIBRE (1.1.1.1 - Index 11)
                        bool wanOk = deviceOnline[11];
                        client.print(F("<div class=\"net-card\"><p style=\"margin:2px 0; font-size:13px;\">Chorus Fibre</p>"));
                        client.print(F("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\""));
                        client.print(wanOk ? "" : "err-icon");
                        client.print(F("\"><circle cx=\"24\" cy=\"21\" r=\"14\" fill=\""));
                        client.print(wanOk ? "#e8f8ed" : "#fdecea");
                        client.print(F("\" stroke=\""));
                        client.print(wanOk ? "#28a745" : "#dc3545");
                        client.print(F("\" stroke-width=\"2\"/><ellipse cx=\"24\" cy=\"21\" rx=\"6\" ry=\"14\" fill=\"none\" stroke=\""));
                        client.print(wanOk ? "#28a745" : "#dc3545");
                        client.print(F("\" stroke-width=\"1.5\"/><line x1=\"10\" y1=\"21\" x2=\"38\" y2=\"21\" stroke=\""));
                        client.print(wanOk ? "#28a745" : "#dc3545");
                        client.print(F("\" stroke-width=\"1.5\"/>"));
                        if (wanOk) client.print(F("<circle class=\"ok-wave\" cx=\"24\" cy=\"21\" r=\"17\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"1.5\"/>"));
                        client.print(F("</svg><div style=\"background:"));
                        client.print(wanOk ? "#28a745" : "#dc3545");
                        client.print(F("; color:#fff; border-radius:4px; padding:3px 2px; font-size:10px; white-space:nowrap;\">1.1.1.1</div></div>"));

                        // CONNECTOR 0
                        client.print(F("<svg style=\"flex-shrink:0; align-self:flex-end; margin-bottom:32px;\" width=\"24\" height=\"20\" viewBox=\"0 0 24 20\"><line x1=\"0\" y1=\"10\" x2=\"24\" y2=\"10\" stroke=\"#555\" stroke-width=\"3\" stroke-linecap=\"round\"/></svg>"));

                        // 1. ROUTER 1 (192.168.1.1 - Index 0)
                        bool r1 = deviceOnline[0];
                        client.print(F("<div class=\"net-card\"><a href=\"http://192.168.1.1\" target=\"_blank\" rel=\"noopener noreferrer\"><p style=\"margin:2px 0; font-size:13px;\">Router 1 (Futura)</p>"));
                        client.print(F("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\""));
                        client.print(r1 ? "" : "err-icon");
                        client.print(F("\"><rect x=\"6\" y=\"24\" width=\"36\" height=\"12\" rx=\"3\" fill=\""));
                        client.print(r1 ? "#28a745" : "#dc3545");
                        client.print(F("\"/><line x1=\"14\" y1=\"24\" x2=\"14\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/><line x1=\"34\" y1=\"24\" x2=\"34\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>"));
                        if (r1) client.print(F("<path class=\"ok-wave\" d=\"M18 10 Q24 4 30 10 M15 6 Q24 -2 33 6\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>"));
                        client.print(F("<circle cx=\"13\" cy=\"30\" r=\"2\" fill=\"#fff\"/><circle cx=\"20\" cy=\"30\" r=\"2\" fill=\"#fff\"/></svg><div style=\"background:"));
                        client.print(r1 ? "#28a745" : "#dc3545");
                        client.print(F("; color:#fff; border-radius:4px; padding:3px 2px; font-size:10px; white-space:nowrap;\">192.168.1.1</div></a></div>"));

                        // CONNECTOR 1
                        client.print(F("<svg style=\"flex-shrink:0; align-self:flex-end; margin-bottom:32px;\" width=\"24\" height=\"20\" viewBox=\"0 0 24 20\"><line x1=\"0\" y1=\"10\" x2=\"24\" y2=\"10\" stroke=\"#555\" stroke-width=\"3\" stroke-linecap=\"round\"/></svg>"));

                        // 2. BRIDGE 1 (192.168.1.253 - Index 9)
                        bool b1 = deviceOnline[9];
                        client.print(F("<div class=\"net-card\"><a href=\"http://192.168.1.253\" target=\"_blank\" rel=\"noopener noreferrer\"><p style=\"margin:2px 0; font-size:13px;\">Bridge 1 (Comfast AP)</p>"));
                        client.print(F("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\""));
                        client.print(b1 ? "" : "err-icon");
                        client.print(F("\"><line x1=\"12\" y1=\"16\" x2=\"12\" y2=\"38\" stroke=\"#555\" stroke-width=\"3\"/><path d=\"M12 10 Q24 20 12 30 Z\" fill=\""));
                        client.print(b1 ? "#28a745" : "#dc3545");
                        client.print(F("\"/>"));
                        if (b1) client.print(F("<path class=\"ok-wave\" d=\"M24 14 Q30 20 24 26 M30 10 Q38 20 30 30\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>"));
                        client.print(F("</svg><div style=\"background:"));
                        client.print(b1 ? "#28a745" : "#dc3545");
                        client.print(F("; color:#fff; border-radius:4px; padding:3px 2px; font-size:10px; white-space:nowrap;\">192.168.1.253</div></a></div>"));

                        // CONNECTOR 2
                        client.print(F("<svg style=\"flex-shrink:0; align-self:flex-end; margin-bottom:32px;\" width=\"36\" height=\"20\" viewBox=\"0 0 36 20\"><polyline points=\"8,6 2,10 8,14\" fill=\"none\" stroke=\"#f39c12\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><polyline points=\"3,10 16,10 14,5 22,15 20,10 33,10\" fill=\"none\" stroke=\"#f39c12\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/><polyline points=\"28,6 34,10 28,14\" fill=\"none\" stroke=\"#f39c12\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>"));

                        // 3. BRIDGE 2 (192.168.1.254 - Index 10)
                        bool b2 = deviceOnline[10];
                        client.print(F("<div class=\"net-card\"><a href=\"http://192.168.1.254\" target=\"_blank\" rel=\"noopener noreferrer\"><p style=\"margin:2px 0; font-size:13px;\">Bridge 2 (Comfast STA)</p>"));
                        client.print(F("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\""));
                        client.print(b2 ? "" : "err-icon");
                        client.print(F("\"><line x1=\"36\" y1=\"16\" x2=\"36\" y2=\"38\" stroke=\"#555\" stroke-width=\"3\"/><path d=\"M36 10 Q24 20 36 30 Z\" fill=\""));
                        client.print(b2 ? "#28a745" : "#dc3545");
                        client.print(F("\"/>"));
                        if (b2) client.print(F("<path class=\"ok-wave\" d=\"M24 14 Q18 20 24 26 M18 10 Q10 20 18 30\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>"));
                        client.print(F("</svg><div style=\"background:"));
                        client.print(b2 ? "#28a745" : "#dc3545");
                        client.print(F("; color:#fff; border-radius:4px; padding:3px 2px; font-size:10px; white-space:nowrap;\">192.168.1.254</div></a></div>"));

                        // CONNECTOR 3
                        client.print(F("<svg style=\"flex-shrink:0; align-self:flex-end; margin-bottom:32px;\" width=\"24\" height=\"20\" viewBox=\"0 0 24 20\"><line x1=\"0\" y1=\"10\" x2=\"24\" y2=\"10\" stroke=\"#555\" stroke-width=\"3\" stroke-linecap=\"round\"/></svg>"));

                        // 4. ROUTER 2 (192.168.1.2 - Index 1)
                        bool r2 = deviceOnline[1];
                        client.print(F("<div class=\"net-card\"><a href=\"http://192.168.1.2\" target=\"_blank\" rel=\"noopener noreferrer\"><p style=\"margin:2px 0; font-size:13px;\">Router 2 (Comfast)</p>"));
                        client.print(F("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\""));
                        client.print(r2 ? "" : "err-icon");
                        client.print(F("\"><rect x=\"6\" y=\"24\" width=\"36\" height=\"12\" rx=\"3\" fill=\""));
                        client.print(r2 ? "#28a745" : "#dc3545");
                        client.print(F("\"/><line x1=\"14\" y1=\"24\" x2=\"14\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/><line x1=\"34\" y1=\"24\" x2=\"34\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>"));
                        if (r2) client.print(F("<path class=\"ok-wave\" d=\"M18 10 Q24 4 30 10 M15 6 Q24 -2 33 6\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>"));
                        client.print(F("<circle cx=\"13\" cy=\"30\" r=\"2\" fill=\"#fff\"/><circle cx=\"20\" cy=\"30\" r=\"2\" fill=\"#fff\"/></svg><div style=\"background:"));
                        client.print(r2 ? "#28a745" : "#dc3545");
                        client.print(F("; color:#fff; border-radius:4px; padding:3px 2px; font-size:10px; white-space:nowrap;\">192.168.1.2</div></a></div></div>"));
                      }
                      break;


                    case 1:  // WDFailLog (streamed newest-first from LittleFS)
                      {
                        char dtBuf[16];
                        snprintf(dtBuf, sizeof(dtBuf), "%02ld / %02ld", currentday, currentmonth);
                        client.println("<p>Current Date is " + String(dtBuf) + "</p>");

                        snprintf(dtBuf, sizeof(dtBuf), "%02d:%02d:%02d", currenthours, currentminutes, currentseconds);
                        client.println("<p>Current Time is " + String(dtBuf) + "</p>");

                        client.println("<p>Last Restart was " + LastRebootTime + " on " + LastRebootDate + " which was " + String(UpTimeDays) + " days ago</p>");



                        // Top Navigation, CSV Download & Restore Buttons
                        client.println(F("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a> <a href=\"/wdfaillog.csv\"><button class=\"buttonsmall\">Download .CSV</button></a> <a href=\"/Restore\"><button class=\"buttonsmall\">Restore .CSV</button></a></p>"));

                        streamLogToClient(client, FAIL_LOG_FILE, "Event");

                        // Bottom Navigation Buttons
                        client.println(F("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a></p>"));
                      }
                      break;

                    case 2:  // ProxyLog (falls through to ProxyLog2)
                    case 3:  // ProxyLog2 (streamed newest-first from LittleFS)
                      {
                        char dtBuf[16];
                        snprintf(dtBuf, sizeof(dtBuf), "%02ld / %02ld", currentday, currentmonth);
                        client.println("<p>Current Date is " + String(dtBuf) + "</p>");

                        snprintf(dtBuf, sizeof(dtBuf), "%02d:%02d:%02d", currenthours, currentminutes, currentseconds);
                        client.println("<p>Current Time is " + String(dtBuf) + "</p>");


                        // Top Navigation & CSV Download Buttons
                        client.println(F("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a> <a href=\"/proxylog.csv\"><button class=\"buttonsmall\">Download .CSV</button></a></p>"));

                        streamLogToClient(client, PROXY_LOG_FILE, "Event Info");

                        // Bottom Navigation Buttons
                        client.println(F("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a></p>"));
                      }
                      break;
                    case 4:  // Restore CSV Logs Page
                      {
                        client.println(F("<h2>Restore LittleFS CSV Logs</h2>"));
                        client.println(F("<p>Select your downloaded .csv files to restore them to flash:</p>"));
                        client.println(F("<p><strong>WDFailLog (.csv):</strong> <input type=\"file\" id=\"f1\" accept=\".csv\"> <button onclick=\"up('f1','/uploadFail')\">Upload Fail Log</button></p>"));
                        client.println(F("<p><strong>ProxyLog (.csv):</strong> <input type=\"file\" id=\"f2\" accept=\".csv\"> <button onclick=\"up('f2','/uploadProxy')\">Upload Proxy Log</button></p>"));
                        client.println(F("<p id=\"st\" style=\"font-weight:bold;\"></p>"));
                        client.println(F("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a></p>"));
                        client.println(F("<script>function up(id,url){const f=document.getElementById(id).files[0];if(!f){alert('Choose a file first');return;}document.getElementById('st').innerText='Uploading '+f.name+'...';fetch(url,{method:'POST',body:f}).then(r=>r.text()).then(t=>{document.getElementById('st').innerText=f.name+': '+t;});}</script>"));
                      }
                      break;

                  }  // end switch PageMode
                  break;
              }  // end switch WebPageMode

              client.println(F("</body></html>"));
              client.println();
              break;
            } else {
              currentLine = "";
            }
          } else if (c != '\r') {
            currentLine += c;
          }
        }
      }
      client.stop();  // Always close inbound socket cleanly
    }
    //start chunk7b
    // Execute deferred Alexa Proxy Virtual Button call AFTER inbound socket is closed
    if (pendingAlexaProxy) {
      pendingAlexaProxy = false;
      NotifyAlexaProxy(pendingProxyID);
    }

    // 1-second RTC & Watchdog check timer
    static int lastLoggedHour = -1;
    static int lastSyncedDay = -1;

    if (millis() >= previousMillis) {
      previousMillis = millis() + 1000;

      WDLoopTimer = WDLoopTimer + 1;
      if (WDLoopTimer > WDLoopTimerThreshold) {
        WDLoopTimer = 0;
        RotateAndCheckWDArray();
      }

      // Read drift-free ESP32 hardware RTC directly (never increments manually)
      struct tm timeinfo;
      if (getLocalTime(&timeinfo, 0)) {
        currentseconds = timeinfo.tm_sec;
        currentminutes = timeinfo.tm_min;
        currenthours = timeinfo.tm_hour;
        currentday = timeinfo.tm_mday;
        currentmonth = timeinfo.tm_mon + 1;
      }

      // Hourly tasks (at minute 0, once per hour)
      if (currentminutes == 0 && currenthours != lastLoggedHour) {
        lastLoggedHour = currenthours;
        UpTimeDays = UpTimeDays + 0.0417;  // (1/24)

        uint32_t freeHeap = ESP.getFreeHeap();
        uint32_t maxBlock = ESP.getMaxAllocHeap();
        int fragPct = (freeHeap > 0) ? (100 - (maxBlock * 100 / freeHeap)) : 0;

        size_t fsUsedKB = LittleFS.usedBytes() / 1024;
        size_t fsTotalKB = LittleFS.totalBytes() / 1024;
        int fsPct = (fsTotalKB > 0) ? (fsUsedKB * 100 / fsTotalKB) : 0;

        int rssi = WiFi.RSSI();
        float chipTemp = temperatureRead();

        char heapHourlyBuf[140];
        snprintf(heapHourlyBuf, sizeof(heapHourlyBuf),
                 "Heap: %uB (Max %uB, Frag %d%%) | FS: %u/%uKB (%d%%) | WiFi: %ddBm | Temp: %.1fC",
                 freeHeap, maxBlock, fragPct, fsUsedKB, fsTotalKB, fsPct, rssi, chipTemp);
        appendLogEvent(FAIL_LOG_FILE, heapHourlyBuf, MAX_FAIL_EVENTS);
      }


      // Daily RTC resync + slip logging at 03:00 AM (with 12-hour cooldown guard)
      static unsigned long lastDailySyncMillis = 0;
      if (currenthours == 3 && currentminutes == 0 && currentday != lastSyncedDay && (lastDailySyncMillis == 0 || millis() - lastDailySyncMillis > 43200000UL)) {
        lastSyncedDay = currentday;
        lastDailySyncMillis = millis();
        SetTime(true);  // Syncs clock and logs slip correction to WDFailLog
      }

    }  // end 1 second


    ArduinoOTA.handle();
  }  // end void loop

  void MapColor() {
    RectColor = ID0Color;  // Default is white

    if (WDResponcesArray[StackedIndex] == 41) RectColor = ID41Color;
    if (WDResponcesArray[StackedIndex] == 40) RectColor = ID40Color;
    if (WDResponcesArray[StackedIndex] == 39) RectColor = ID39Color;
    if (WDResponcesArray[StackedIndex] == 38) RectColor = ID38Color;
    if (WDResponcesArray[StackedIndex] == 37) RectColor = ID37Color;
    if (WDResponcesArray[StackedIndex] == 36) RectColor = ID36Color;
    if (WDResponcesArray[StackedIndex] == 35) RectColor = ID35Color;
    if (WDResponcesArray[StackedIndex] == 34) RectColor = ID34Color;
    if (WDResponcesArray[StackedIndex] == 32) RectColor = ID32Color;
    if (WDResponcesArray[StackedIndex] == 31) RectColor = ID31Color;
  }  // end MapColor

  void FindFreeSlot() {
    for (WDResponcesArrayFFSIndex = 23; WDResponcesArrayFFSIndex > 0; WDResponcesArrayFFSIndex = WDResponcesArrayFFSIndex - 1) {
      if (WDResponcesArray[WDResponcesArrayFFSIndex] == 0) {
        FirstFreeSlot = WDResponcesArrayFFSIndex;
        break;
      }
    }
  }  // end FindFreeSlot

  void ClearWDEntrySlots() {
    for (WDResponcesArrayFFSIndex = 23; WDResponcesArrayFFSIndex > 0; WDResponcesArrayFFSIndex = WDResponcesArrayFFSIndex - 1) {
      if (WDResponcesArray[WDResponcesArrayFFSIndex] == WDEntry) {
        WDResponcesArray[WDResponcesArrayFFSIndex] = 0;
      }
    }
  }  // end ClearWDEntrySlots

  void RotateAndCheckWDArray() {
    // Rotates WDResponcesArray one slot to the left (toward index 0)
    for (WDResponcesArrayIndex = 0; WDResponcesArrayIndex < 24; WDResponcesArrayIndex = WDResponcesArrayIndex + 1) {
      WDResponcesArray[WDResponcesArrayIndex] = WDResponcesArray[(WDResponcesArrayIndex + 1)];
    }

    if (WDResponcesArray[0] > 0) {
      WDCall = WDResponcesArray[0];

      NotifyAlexa();
      WDResponcesArray[23] = WDCall;  // Pump entry back to slot 23

      const char* failDesc = "Unknown Device WD Fail";
      if (WDCall == 39) failDesc = "Garage Door WD Fail";
      if (WDCall == 38) failDesc = "Cat Feeder WD Fail";
      if (WDCall == 37) failDesc = "Flood Alarm WD Fail";
      if (WDCall == 36) failDesc = "Tenant Burglar Alarm WD Fail";
      if (WDCall == 35) failDesc = "Freezer WD Fail";
      if (WDCall == 34) failDesc = "Office Alarm WD Fail";
      if (WDCall == 40) failDesc = "27A Security Alarm WD Fail";
      if (WDCall == 41) failDesc = "Mortgage Checker WD Fail";

      WDEntryText = String(failDesc);
      appendLogEvent(FAIL_LOG_FILE, failDesc, MAX_FAIL_EVENTS);
    }
  }  // end RotateAndCheckWDArray
  //start chunk8
  /* old twitchLED
  void TwitchLED() {
    digitalWrite(LED_PIN, LOW);
    delay(10);
    digitalWrite(LED_PIN, HIGH);
  }  // end TwitchLED
  */

  void TwitchLED() {
    setLeds(true); 
    delay(20); 
    setLeds(false);
  }  // end TwitchLED



  // Connect to WiFi – returns true if successful or false if not
  boolean connectWifi() {
    boolean state = true;
    int i = 0;

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // Disable WiFi power save for responsive 24/7 server
    WiFi.setAutoReconnect(true);
    WiFi.persistent(false);  // Prevents wearing out flash on reconnects

    if (!WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS)) {
      Serial.println("STA Failed to configure");
    }

    WiFi.begin(RunTimessid.c_str(), RunTimepassword.c_str());
    WiFi.setTxPower(WIFI_POWER_15dBm);  // Prevents RF self-interference & packet loss on C3 SuperMini

    Serial.println("");
    Serial.println("Connecting to WiFi Network");
    Serial.println(RunTimessid);

    Serial.print("Connecting ...");
    while (WiFi.status() != WL_CONNECTED) {
      delay(2000);
      Serial.print(".");
      if (i > 50) {
        state = false;
        break;
      }
      i++;
    }

    if (state) {
      Serial.println("");
      Serial.print("Connected to ");
      Serial.println(RunTimessid);
      Serial.print("IP address: ");
      Serial.println(WiFi.localIP());
    } else {
      Serial.println("");
      Serial.println("Connection failed. Bugger");
    }
    return state;
  }  // end connectWifi

  void NotifyAlexa() {         // Expects WDCall to be set before calling
    if (FailAlarmMute == 1) {  // ie not muted
      Serial.print("connecting to ");
      Serial.println(VirtualButtonsHost);
      vbClient.setTimeout(3000);
      if (!vbClient.connect(VirtualButtonsHost, httpsPort)) {
        Serial.println("connection failed");
        return;
      }
      Serial.println("client connection checked, it passed...");

      String url = "/v1?virtualButton=" + String(WDCall) + "&accessCode=" + access_code;
      Serial.print("requesting URL: ");
      Serial.println(url);

      vbClient.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: " + VirtualButtonsHost + "\r\n" + "User-Agent: BuildFailureDetectorESP32C3\r\n" + "Connection: close\r\n\r\n");

      Serial.println("VB button " + String(WDCall) + " request sent");
      unsigned long tlsStart = millis();
      while (vbClient.connected() && (millis() - tlsStart < 3000)) {
        String line = vbClient.readStringUntil('\n');
        if (line == "\r") {
          Serial.println("headers received");
          break;
        }
      }
      vbClient.stop();  // Always close outbound TLS socket cleanly
    }
  }  // end NotifyAlexa

  void NotifyAlexaProxy(byte reqID) {
    if (InfoMute == 1) {  // ie not muted
      Serial.print("connecting to ");
      Serial.println(VirtualButtonsHost);
      vbClient.setTimeout(3000);
      if (!vbClient.connect(VirtualButtonsHost, httpsPort)) {
        Serial.println("connection failed");
        return;
      }
      Serial.println("client connection checked, it passed...");

      String url = "/v1?virtualButton=" + String(reqID) + "&accessCode=" + access_code;
      Serial.print("requesting URL: ");
      Serial.println(url);

      vbClient.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: " + VirtualButtonsHost + "\r\n" + "User-Agent: BuildFailureDetectorESP32C3\r\n" + "Connection: close\r\n\r\n");

      Serial.println("VB button " + String(reqID) + " request sent");
      unsigned long tlsStart = millis();
      while (vbClient.connected() && (millis() - tlsStart < 3000)) {
        String line = vbClient.readStringUntil('\n');
        if (line == "\r") {
          Serial.println("headers received");
          break;
        }
      }
      vbClient.stop();  // Always close outbound TLS socket cleanly
    }
  }  // end NotifyAlexaProxy

  volatile bool ntpSyncDone = false;

  void onNtpSyncCallback(struct timeval * tv) {
    ntpSyncDone = true;
  }  // end onNtpSyncCallback

  void SetTime(bool logSlip) {

    Serial.println("trying to synch clock (up to 30s)...");
    Serial.println("Setting time using SNTP with automatic NZST/NZDT rules");

    // Capture old clock reading before SNTP adjusts it
    struct tm oldTime;
    bool hadOldTime = getLocalTime(&oldTime, 0);
    time_t beforeEpoch = hadOldTime ? mktime(&oldTime) : 0;

    ntpSyncDone = false;
    esp_sntp_set_time_sync_notification_cb(onNtpSyncCallback);
    configTzTime("NZST-12NZDT,M9.5.0,M4.1.0/3", "pool.ntp.org", "time.nist.gov");

    // Wait up to 30 seconds (60 x 500ms) for atomic SNTP sync callback
    int retry = 0;
    while (!ntpSyncDone && retry < 60) {
      delay(500);
      Serial.print(".");
      retry++;
    }
    Serial.println("");

    struct tm timeinfo;
    bool gotClock = getLocalTime(&timeinfo, 100);
    bool clockValid = gotClock && (timeinfo.tm_year >= (2025 - 1900));

    if (ntpSyncDone && clockValid) {
      time_t afterEpoch = mktime(&timeinfo);
      currentseconds = timeinfo.tm_sec;
      currentminutes = timeinfo.tm_min;
      currenthours = timeinfo.tm_hour;
      currentday = timeinfo.tm_mday;
      currentmonth = timeinfo.tm_mon + 1;
      SetTimeWasSuccesfull = true;

      Serial.printf("Clock synced via NTP: %02ld/%02ld %02d:%02d:%02d\n",
                    currentday, currentmonth, currenthours, currentminutes, currentseconds);

      if (logSlip && hadOldTime && beforeEpoch > 1700000000) {
        long rawDiff = (long)(afterEpoch - beforeEpoch);
        char slipBuf[72];
        snprintf(slipBuf, sizeof(slipBuf), "Daily 03:00 RTC Resync: slip corrected = %+ld sec", rawDiff);
        appendLogEvent(FAIL_LOG_FILE, slipBuf, MAX_FAIL_EVENTS);
      }
    } else if (clockValid) {
      // NTP failed after 30s, but hardware RTC survived reboot and still holds valid date/time
      currentseconds = timeinfo.tm_sec;
      currentminutes = timeinfo.tm_min;
      currenthours = timeinfo.tm_hour;
      currentday = timeinfo.tm_mday;
      currentmonth = timeinfo.tm_mon + 1;
      SetTimeWasSuccesfull = false;  // Allows automatic retry once 1.1.1.1 pings back

      Serial.printf("SNTP timed out after 30s - retaining hardware RTC: %02ld/%02ld %02d:%02d:%02d\n",
                    currentday, currentmonth, currenthours, currentminutes, currentseconds);
      appendLogEvent(FAIL_LOG_FILE, "SNTP Sync Failed (30s timeout) - Using Retained Hardware RTC", MAX_FAIL_EVENTS);
    } else {
      // Cold boot with no internet and no valid hardware RTC yet
      SetTimeWasSuccesfull = false;
      Serial.println("SNTP timed out after 30s - no valid hardware RTC yet.");
      appendLogEvent(FAIL_LOG_FILE, "SNTP Sync Failed (30s timeout) - No Valid RTC, Awaiting WAN", MAX_FAIL_EVENTS);
    }
  }  // end SetTime

// reworking for IDE 2.3.11 10th December 2026, done on the mac

// WATCHDOG COLLECTOR

//added DNS settings
//changed fixed IP address to .4 as part of the new fixed IP range (was .60)
// added test button (simulates a basement flood event)
// changed web display from showing id number for each device. to its known fixed ip address
//added and tested OTA updates
//forced clock sysnc whenever hour counter is >=24

//added last updated string and displayed that on status page

//#Correct board type for the esp-01 is "generic esp8266"
// boards url http://arduino.esp8266.com/stable/package_esp8266com_index.json
//# Programmer AVRISP mk II
#define USING_AXTLS
#include <time.h>
#include <ESPping.h>

#include <ESP8266WebServer.h>

#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <ArduinoOTA.h>

#define STACODE "amzn1.ask.account.AFHAAQFF43O6XBUSKHQ537XX66QPLCHNUASFIJV6DS4R3Q2NFCMQDCXQLNKFRTM2RQ7SDI6U5RNR6IRXPUYDR4GEYKDJBV6XZKWOT4ZLLG3XRTAJBFLQHEGQZJDKX5YGTWWMJJ64XTHX7ASX4UZ6GFNJQICQI3UTIOQJUQCXSGXTFE4MULS6S7UJVRXAXVDPWQXICV6NKFB4QHQ"  // see www.virtualbuttons.com for more information

//Version History

const String LastUpDated = "13th Dec 2026";

//ALL new & current references here

const char* VirtualButtonsHost = "api.virtualbuttons.com";
const int httpsPort = 443;
// Root certificate used by VirtualButtons.com is Defined in the "VirtualButtonsCACert" tab.
extern const unsigned char caCert[] PROGMEM;
extern const unsigned int caCertLen;
const String access_code = STACODE;

bool PushButtonState = false;  // Current State of the Local Push
bool PrevPushButtonState;
bool SetTimeWasSuccesfull = 0;  // not implemented. couldnt figure out how to test if time was valid or not

//WiFiServer server(80); // internally facing web page is http.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
WiFiClientSecure client;
#pragma GCC diagnostic pop

String header;  // Variable to store the HTTP request for the local webserver

const long timeoutTime = 2000;  // Define web page timeout time in milliseconds (example: 2000ms = 2s)


boolean wifiConnected = false;
bool DebugMessages = true;

//String       RunTimessid = "A_Virtual_Information";
//String       RunTimepassword = "BananaRock";


String RunTimessid = "SmartStuff";
String RunTimepassword = "Password123456";
//This already needs tiding up

// Assign variables to GPIO pins
const int GPIO2 = 2;  // GPIO2 pin - on board LED of some of the ESP-01 variants.
//const int GPIO2 = 1;  // GPIO2 pin - on board LED of some of the earler ESP-01 variants. This conflicts with serial port use, so led doesnt wwink with this active

const int PushButtonPin = 3;  // RXD pb not used currently


const int NUM_DEVICES = 12;

// 1. Declare your individual named IP variables first
const IPAddress Router1IP(192, 168, 1, 1);          // index 0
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

// 2. Put the variable names into the array (separated by commas)
const IPAddress deviceIPs[NUM_DEVICES] = {
  Router1IP,
  Router2IP,
  GarageDoorIP,
  FloodDetectorIP,
  FreezerIP,
  OfficeSecurityIP,
  TenantSecurityIP,
  HomeSecurityIP,
  CatFeederIP,
  Bridge1IP,
  Bridge2IP,
  InternetIP
};

// Stores the latest online/offline status (defaults to false/red on boot)
bool deviceOnline[NUM_DEVICES] = { false };

// Timer variables for background pinging
unsigned long lastPingTime = 0;
int currentDeviceIndex = 0;
const unsigned long PING_INTERVAL = 2000;  // Ping 1 device every 2 seconds




/*  WIRING DETAILS
    CPU TXD connects the external diagnotic port for debug log.)
    CPU RXD connects to the Push Button which isnt used

    LED connected connected to GPIO2, 
   

*/
boolean connectWifi();

int WDResponcesArray[25];   // only 23 visible, 24 used as zero placeholder
String WDFailLogArray[34];  // 10 events each containing Date [0], Time[1], FailedDeviceID [2]. last 3 entries (30,31,32) are headers
String ProxyLogArray[64];   // 20 events each containing Date [0], Time[1], Proxt [2]. last 3 entries (60,61,62) are headers
String LastRebootDate;
String LastRebootTime;
float UpTimeDays = 0;

byte WDResponcesArrayIndex = 0;


int PageMode = 0;  // 0 = WatchDog, 1 = WDFailLog, 2 = unused, 3= ProxyLog

String NormalFaultState = "Normal";

String NormalColor = "ForestGreen";
String FaultColor = "FireBrick";
String ID0Color = "White";  // default
//String ID40Color = "Red"; // Watchdog error code (probably never get used)
String ID39Color = "MediumBlue";        // Garage door offline
String ID38Color = "MediumAquaMarine";  // Cat feeder offline
String ID37Color = "OrangeRed";         // Flood Alarm offline
String ID36Color = "Purple";            // Tenant Burglar Alarm offline
String ID35Color = "SaddleBrown";       // Freezer Alarm offline
String ID34Color = "Gold";              // Office Alarm offline
String ID40Color = "Orange";            // 27a security
String ID32Color = "RoyalBlue";
String ID31Color = "SlateGrey";

int VBNumber = 0;  // defines which Virtual Button is triggered by the NotifyAlexa function
int DSTOffset = 1;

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
byte WDCall = 0;  // If this non zero, then a watchdog failure has occured. WDCall contains the ID of the failed device
byte WDLoopTimer = 0;
byte WDLoopTimerThreshold = 50;  // seconds - was 10seconds, got random triggers from garagedoor
// Set your Static IP address
//IPAddress local_IP(192, 168, 1, 60); // final fixed IP address for the watchdog collector (this code)
IPAddress local_IP(192, 168, 1, 4);  // testing fixed IP address for the watchdog collector (this code)
IPAddress gateway(192, 168, 1, 1);
IPAddress subnet(255, 255, 255, 0);
IPAddress primaryDNS(8, 8, 8, 8);    // Google DNS (crucial for NTP time sync)
IPAddress secondaryDNS(8, 8, 4, 4);  // Optional backup DNS

bool FailAlarmMute = true;
bool TestFloodAlarm = 0;

bool InfoMute = 1;  // not muted state (no current code to change this at runtime)

byte WDFailLogArrayIndex = 0;
byte ProxyLogArrayIndex = 0;

byte currentseconds = 0;
byte currentminutes = 55;
byte currenthours = 12;
long currentday = 0;
long currentmonth = 0;

/*
  The evolving requirements and bug list section.
done Add mute funcinality
  remove surplus code , buttons , tests ect
 done   add twitch indicator to LED
 replace push button
    add Fault/ Normal state to LED ?
 done?    add more complete logging - Force a reboot message as 1st entry ?
 
    add proxy function to allow other devices to request virtual button calls? 
(the desk software can do VB and web, might just be a problem with the early devices like cat feeder and garage?)
    
change function to always rotate eventarray and insert at top rather than searching for a free slot. 
would mean removing the logging and notification from the check event routine
  
  
*/


int AlexaNotifications = 0;
int AlexaNotificationThreshold = 0;


String Newssid = "defaultssid";
String Newpassword = "defaultpw";

byte RectHeight = 110;
byte RectWidth = 10;
String RectColor = "Black";


//ESP8266WebServer server(80); // Creates a standard non-secure HTTP local landing page
// maybe you shpould update this to a modern format one day...

WiFiServer server(80);

//void SetupWirelessOTA();  // 👈 ADD THIS LINE
// Handle non-blocking timing loop for the OTA background processor
//unsigned long lastOtaCheck = 0;
//const unsigned long otaInterval = 50;  // Check for incoming code updates every 50ms

void setup() {


  pinMode(GPIO2, OUTPUT);
  Serial.begin(115200);

  //WiFi.setSleepMode(WIFI_NONE_SLEEP);

  Serial.println("void setup starting ");
  Serial.println("Booting Watchdog  Dec 2026, 2 sec delay...");
  delay(2000);
  Serial.println("flashing LED on GPIO2 to indicate boot...");
  //flash fast a few times to indicate CPU is booting
  digitalWrite(GPIO2, LOW);
  delay(100);
  digitalWrite(GPIO2, HIGH);
  delay(100);
  digitalWrite(GPIO2, LOW);
  delay(100);
  digitalWrite(GPIO2, HIGH);
  delay(100);
  digitalWrite(GPIO2, LOW);
  delay(100);
  digitalWrite(GPIO2, HIGH);

  Serial.println("boot flashing is over....");

  // Initialise wifi connection
  wifiConnected = connectWifi();

  if (wifiConnected) {
    Serial.println("flashing slow twice to indicate wifi connected...");

    digitalWrite(GPIO2, LOW);
    delay(1000);
    digitalWrite(GPIO2, HIGH);
    delay(1000);
    digitalWrite(GPIO2, LOW);
    delay(1000);
    digitalWrite(GPIO2, HIGH);
    //delay(1000);
    //digitalWrite(GPIO2, LOW);
    //delay(1000);
    //digitalWrite(GPIO2, HIGH);

    // Print local IP address and start web server
    Serial.println("");
    Serial.println("WiFi connected.");
    Serial.println("IP address: ");
    Serial.println(WiFi.localIP());
    server.begin();

    Serial.println("mid void setup, wifi is connected, )");
    //delay (2000);
  }
  // populate event log headers
  WDFailLogArray[30] = "Date";
  WDFailLogArray[31] = "Time";
  WDFailLogArray[32] = "Event";

  WDFailLogArray[27] = "1st Entry date";
  WDFailLogArray[28] = "1st Entry time";
  WDFailLogArray[29] = "1st Entry Event";

  //WDFailLogArray[3] = "2nd2Last Entry date";
  //WDFailLogArray[4] = "2nd2Last Entry time";
  //WDFailLogArray[5] = "2nd2Last Event";

  //WDFailLogArray[0] = "oldest date";
  //WDFailLogArray[1] = "oldest Time";
  //WDFailLogArray[2] = "oldest Event";

  // populate event log headers
  ProxyLogArray[60] = "Date";
  ProxyLogArray[61] = "Time";
  ProxyLogArray[62] = "Event Info";

  ProxyLogArray[57] = "1st Entry date";
  ProxyLogArray[58] = "1st Entry time";
  ProxyLogArray[59] = "1st Entry Event";

  ProxyLogArray[54] = "2 Entry date";
  ProxyLogArray[55] = "2 Entry time";
  ProxyLogArray[56] = "2 Entry Event";

  ProxyLogArray[51] = "3 Entry date";
  ProxyLogArray[52] = "3 Entry time";
  ProxyLogArray[53] = "3 Entry Event";

  ProxyLogArray[30] = "1/2way date";
  ProxyLogArray[31] = " 1/2way Time";
  ProxyLogArray[32] = "1/2way Event Info";



  ProxyLogArray[3] = "2nd2Last Entry date";
  ProxyLogArray[4] = "2nd2Last Entry time";
  ProxyLogArray[5] = "2nd2Last Entry Event";

  ProxyLogArray[0] = "oldest Entry date";
  ProxyLogArray[1] = "oldest Entry time";
  ProxyLogArray[2] = "oldest Entry Event";

  /*
 //dummy up some site stand absent data on restart, 
 
  WDResponcesArray[0] = 40; // 
  WDResponcesArray[1] = 31; // 
  WDResponcesArray[2] = 35; // 
  
  WDResponcesArray[3] = 32; // 
  WDResponcesArray[4] = 38; // 
  WDResponcesArray[5] = 34; // 
  
  WDResponcesArray[6] = 35; // 
  WDResponcesArray[7] = 37; // 
  WDResponcesArray[8] = 32; // 
  // 91011 121314 151617
  WDResponcesArray[15] = 31; // 
  WDResponcesArray[16] = 32; // 
  WDResponcesArray[17] = 39; //
  WDResponcesArray[18] = 39; // 
  WDResponcesArray[19] = 0; // 
  WDResponcesArray[20] = 0; // 

  WDResponcesArray[21] = 0; // 
  WDResponcesArray[22] = 0; // 
  WDResponcesArray[23] = 0; // Effectively the top of the visible array
  */
  WDResponcesArray[24] = 0;  // need to put this in setup (only this one)


  SetTime();  // sync the clock..
  Serial.println(" clock is synced (or it should be)...");
  delay(2000);
  //SetTime(); // sysnc the clock..
  //Serial.println(" comleted 2nd clock sync ..");
  // Load root certificate in DER format into WiFiClientSecure object


  // 1. Load the certificate into the modern container
  BearSSL::X509List modernCaCert(caCert, caCertLen);

  // 2. Explicitly validate that BearSSL successfully loaded the array
  //bool res = modernCaCert.isValid();

  // 3. Assign it to your client object
  client.setTrustAnchors(&modernCaCert);

  // 4. Your existing error handling code now works perfectly:
  /*
if (!res) {
  Serial.println("Failed to load root CA certificate!");
  while (true) {
    yield(); // Keeps the watchdog timer from resetting the ESP8266 during the infinite loop
  }
    Serial.println("root CA certificate loaded");
  }
  */

  // Save reboot date/time
  LastRebootDate = (String(currentday) + " / " + String(currentmonth));
  LastRebootTime = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));

  // Insert reboot time as first event in event table
  WDFailLogArray[27] = (String(currentday) + " / " + String(currentmonth));
  WDFailLogArray[28] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
  WDFailLogArray[29] = "Restarted";

  // Rotate WDFailLog towards index 0 each log entry is 3 entries

  for (WDFailLogArrayIndex = 0; WDFailLogArrayIndex < 30; WDFailLogArrayIndex = WDFailLogArrayIndex + 1) {

    WDFailLogArray[WDFailLogArrayIndex] = WDFailLogArray[(WDFailLogArrayIndex + 3)];
  }


  // Populate " - " in all Proxy log slots

  for (ProxyLogArrayIndex = 0; ProxyLogArrayIndex < 57; ProxyLogArrayIndex = ProxyLogArrayIndex + 1) {

    ProxyLogArray[ProxyLogArrayIndex] = " - ";
  }

  // Add this line to allow connections without TLS certificate validation
  client.setInsecure();

  server.begin();  // Boots the raw TCP server

  ArduinoOTA.setHostname("WatchDog");  // Add this before begin()
  ArduinoOTA.begin();
  Serial.println("flashing slow to indicate setup complete...");

  digitalWrite(GPIO2, LOW);
  delay(1000);
  digitalWrite(GPIO2, HIGH);
  delay(1000);
  digitalWrite(GPIO2, LOW);
  delay(1000);
  digitalWrite(GPIO2, HIGH);
  delay(1000);
  digitalWrite(GPIO2, LOW);
  delay(1000);
  digitalWrite(GPIO2, HIGH);
  Serial.println("end of void setup... Delaying 1 sec...");
  delay(1000);
}  // void setup

void updatePingStatuses() {
  if (millis() - lastPingTime >= PING_INTERVAL) {
    lastPingTime = millis();

    // Ping only the current device in the queue
    deviceOnline[currentDeviceIndex] = Ping.ping(deviceIPs[currentDeviceIndex], 1);

    // Move to the next device, wrapping back to 0 after the last
    currentDeviceIndex++;
    if (currentDeviceIndex >= NUM_DEVICES) {
      currentDeviceIndex = 0;
    }
  }
}

void loop() {


  // Serial.println("void loop starting ");

  updatePingStatuses();  // Runs in the background

  if (WiFi.status() != WL_CONNECTED) {
    delay(1);
    connectWifi();
    return;
  }

  pinMode(PushButtonPin, FUNCTION_3);
  pinMode(PushButtonPin, INPUT);

  PushButtonState = digitalRead(PushButtonPin);

  delay(10);
  if (PushButtonState == LOW) {
    if (PrevPushButtonState == HIGH) {
      Serial.println("Push Button Just pushed");


    }  // if button == HIGH
  }    // if prev button == LOW




  if (PushButtonState == HIGH) {
    if (PrevPushButtonState == LOW) {
      Serial.println("Unused Push Button Just released");
    }
  }

  PrevPushButtonState = PushButtonState;  // remember prev state for next pass




  WiFiClient client = server.available();  // Listen for incoming clients
  if (client) {                            // If a new client connects,
    Serial.println("New Client.");         // print a message out in the serial port
    String currentLine = "";               // make a String to hold incoming data from the client
    currentTime = millis();
    previousTime = currentTime;
    while (client.connected() && currentTime - previousTime <= timeoutTime) {  // loop while the client's connected
      currentTime = millis();
      if (client.available()) {  // if there's bytes to read from the client,
        char c = client.read();  // read a byte, then
        Serial.write(c);         // print it out the serial monitor
        header += c;
        if (c == '\n') {  // if the byte is a newline character
          // if the current line is blank, you got two newline characters in a row.
          // that's the end of the client HTTP request, so send a response:
          if (currentLine.length() == 0) {
            // HTTP headers always start with a response code (e.g. HTTP/1.1 200 OK)
            // and a content-type so the client knows what's coming, then a blank line:
            client.println("HTTP/1.1 200 OK");
            client.println("Content-type:text/html");
            client.println("Connection: close");
            client.println();

            Serial.println(header);
            //delay (5); // so you can interpet header contents

            // tidy up this rotten repetative code
            if (header.indexOf("Host: WatchDog Endpoint39") >= 0) {
              WDEntry = 39;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint38") >= 0) {
              WDEntry = 38;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint37") >= 0) {
              WDEntry = 37;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint36") >= 0) {
              WDEntry = 36;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint35") >= 0) {
              WDEntry = 35;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint34") >= 0) {
              WDEntry = 34;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint40") >= 0) {
              WDEntry = 40;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint32") >= 0) {
              WDEntry = 32;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint31") >= 0) {
              WDEntry = 31;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            if (header.indexOf("Host: WatchDog Endpoint30\r") >= 0) {
              WDEntry = 30;
              ClearWDEntrySlots();
              FindFreeSlot();  // Finds the first empty slot  in the array - FirstFreeSlot is the index of that slot
              WDResponcesArray[FirstFreeSlot] = WDEntry;
              TwitchLED();
            }
            header.trim();
            if (header == "Host: ProxyRequest2") {
              //if (header.indexOf("Host: ProxyRequest2") >= 0) {
              ProxyRequestText = "27a Security Set";
              ProxyRequestID = 2;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }
            header.trim();
            if (header == "Host: ProxyRequest3") {
              //if (header.indexOf("Host: ProxyRequest3\r") >= 0) {// code 30 ect was triggering this as well
              ProxyRequestText = "27a Security UnSet";
              ProxyRequestID = 3;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest4") >= 0) {
              ProxyRequestText = "27a Security Alarm Disarm with No Auth key found";
              ProxyRequestID = 4;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest02") >= 0) {
              ProxyRequestText = "27a Security Set";
              ProxyRequestID = 02;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest03") >= 0) {
              ProxyRequestText = "27a Security UnSet";
              ProxyRequestID = 03;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest04") >= 0) {
              ProxyRequestText = "27a Security Alarm Sounding";
              ProxyRequestID = 04;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest14") >= 0) {
              ProxyRequestText = "Cat Fed";
              ProxyRequestID = 14;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest15") >= 0) {
              ProxyRequestText = "Garage Door Opened";
              ProxyRequestID = 15;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest16") >= 0) {
              ProxyRequestText = "Garage Door Closing";
              ProxyRequestID = 16;
              NotifyAlexaProxy();
              RotateProxyLogArray();
              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest17") >= 0) {
              ProxyRequestText = "Flood Alarm!!";
              ProxyRequestID = 17;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }



            if (header.indexOf("Host: ProxyRequest18") >= 0) {
              ProxyRequestText = "Spare18";
              ProxyRequestID = 18;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest19") >= 0) {
              ProxyRequestText = "Spare19";
              ProxyRequestID = 19;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest20") >= 0) {
              ProxyRequestText = "Tenant Burglar Alarm Exit Delay";
              ProxyRequestID = 20;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest21") >= 0) {
              ProxyRequestText = "Tenant Burglar Alarm Entry Delay";
              ProxyRequestID = 21;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest22") >= 0) {
              ProxyRequestText = "Tenant Burglar Alarm Set";
              ProxyRequestID = 22;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest23") >= 0) {
              ProxyRequestText = "Tenant Burglar Alarm Unset";
              ProxyRequestID = 23;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest24") >= 0) {
              ProxyRequestText = "Tenant Burglar Alarm Activated!";
              ProxyRequestID = 24;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest25") >= 0) {
              ProxyRequestText = "Tenant Burglar Alarm Extended Exit Delay";
              ProxyRequestID = 25;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest26") >= 0) {
              ProxyRequestText = "Freezer Temp Threshold Exceeded";
              ProxyRequestID = 26;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest27") >= 0) {
              ProxyRequestText = "Freezer Door Open";
              ProxyRequestID = 27;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest28") >= 0) {
              ProxyRequestText = "Spare28";
              ProxyRequestID = 28;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }
            if (header.indexOf("Host: ProxyRequest30") >= 0) {
              ProxyRequestText = "Office Alarm Set";
              ProxyRequestID = 30;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest31") >= 0) {
              ProxyRequestText = "Office Alarm Unset";
              ProxyRequestID = 31;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }
            if (header.indexOf("Host: ProxyRequest32") >= 0) {
              ProxyRequestText = "Office Alarm Exit or Entry Delay";
              ProxyRequestID = 32;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }

            if (header.indexOf("Host: ProxyRequest33") >= 0) {
              ProxyRequestText = "Office Alarm Sounding!";
              ProxyRequestID = 33;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TwitchLED();
            }


            if (header.indexOf("GET /WatchDog") >= 0) {
              WebPageMode = 2;  // Runtime
              PageMode = 0;     // WatchDog
              TwitchLED();
            }
            if (header.indexOf("GET /WDFailLog") >= 0) {
              WebPageMode = 2;  // Runtime
              PageMode = 1;     // WDFailLog
              TwitchLED();
            }
            if (header.indexOf("GET /ProxyLog") >= 0) {
              WebPageMode = 2;  // Runtime
              PageMode = 2;     // ProxyLog
              TwitchLED();
            }

            if (header.indexOf("GET /ProxyLog2") >= 0) {
              WebPageMode = 2;  // Runtime
              PageMode = 3;     // Runtime ProxyLog2
              TwitchLED();
            }
            if (header.indexOf("GET /MuteFailAlarm") >= 0) {
              FailAlarmMute = 1;
            }
            if (header.indexOf("GET /UnMuteFailAlarm") >= 0) {
              FailAlarmMute = 0;
            }
            if (header.indexOf("GET /TestFloodAlarm") >= 0) {
              Serial.println("Test button detected by GET.");
              TestFloodAlarm = 1;

              Serial.println("Test button routine running.");
              TestFloodAlarm = 0;
              ProxyRequestText = "Test Flood Alarm!!";
              ProxyRequestID = 17;
              NotifyAlexaProxy();
              RotateProxyLogArray();

              ProxyLogArray[57] = (String(currentday) + " / " + String(currentmonth));
              ProxyLogArray[58] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
              ProxyLogArray[59] = (String(ProxyRequestText));
              TestFloodAlarm = 0;
              TwitchLED();
            }
            if (header.indexOf("GET /IncAlexaNotifyThreshold") >= 0) {
              AlexaNotificationThreshold = AlexaNotificationThreshold + 1;
            }
            if (header.indexOf("GET /DecAlexaNotifyThreshold") >= 0) {
              AlexaNotificationThreshold = AlexaNotificationThreshold - 1;
            }



            switch (WebPageMode) {  // 1 = Setup, 2 = WatchDog

              case 1:  // Re-Setup Mode. Here on virgin birth, wifi not found or someone pressed the Re-Setup button

                break;

              case 2:  // Runtime Mode

                //Display the comman parts of the sit/stand coach web page

                client.println("<!DOCTYPE html><html>");
                client.println("<head><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">");
                client.println("<link rel=\"icon\" href=\"data:,\">");
                // CSS to style the on/off buttons
                // Feel free to change the background-color and font-size attributes to fit your preferences
                //client.println("<style>html { font-family: Helvetica; display: inline-block; margin: 0px auto; text-align: center;}");

                client.println("<style>html { font-family: Helvetica; display: inline; margin: 0; margin-top:0px; padding: 0; text-align: center;}");

                client.print("@keyframes pulse-ok { 0%, 100% { opacity: 1; transform: scale(1); } 50% { opacity: 0.4; transform: scale(1.08); } }");
                client.print("@keyframes blink-err { 0%, 100% { opacity: 1; } 50% { opacity: 0.25; } }");
                client.print(".ok-wave { animation: pulse-ok 1.8s infinite ease-in-out; transform-origin: center; }");
                client.print(".err-icon { animation: blink-err 1s infinite; }");
                client.print(".net-card { width: 75px; text-align: center; font-family: sans-serif; }");
                client.print(".net-card a { text-decoration: none; color: inherit; display: block; }");



                client.println(".button { background-color: #195B6A; border: none; color: white; padding: 16px 40px;");
                client.println("text-decoration: none; font-size: 30px; margin: 2px; cursor: pointer;}");

                //client.println(".redrectangle { background-color: red; border: none; color: black; padding: 40px 10px;}");
                //client.println(".purplerectangle { background-color: purple; border: none; color: black; padding: 100px 10px;}");
                client.println(".genericrectangle { background-color: brown; border: none; color: white; padding: " + String(RectHeight) + "px " + String(RectWidth) + "px;}");
                //client.println("text-decoration: none; font-size: 30px; margin: 2px; cursor: pointer;}");


                //client.println(".button2 {background-color: #77878A;}");
                client.println(".buttonFault {background-color:" + String(FaultColor) + ";}");
                client.println(".buttonNormal {background-color:" + String(NormalColor) + ";}</style></head>");

                //client.println(".buttonsmall { background-color: #195B6A; border: none; color: white; padding: 16px 40px;");
                //client.println("text-decoration: none; font-size: 10px; margin: 2px; cursor: pointer;}");

                // Web Page Heading
                client.println("<body><h1>SmartHome Network Status</h1>");

                // Display current watchdog state
                //client.println("<p>Current State " + NormalFaultState + "</p>");
                /*
                if (NormalFaultState == "Fault") {
                  client.println("<p><a href=\"/2/on\"><button class=\"button buttonFault\">Fault</button></a> </p>");
                } else {
                  client.println("<p><a href=\"/2/off\"><button class=\"button buttonNormal\">Normal</button></a></p>");
                }
*/
                switch (PageMode) {  // { 0 =  WatchDog, 1 = WDFailLog, 2 = not used, 3 = ProxyLog2

                  case 0:  // "WatchDog" :

                    // Display date
                    client.println("<p>Current Date is " + String(currentday) + " / " + String(currentmonth) + "</p>");
                    // Display current time of day
                    client.println("<p>Current Time is " + String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds) + ":" + "</p>");

// Display Last UpDate Info
                    client.println("<p>Last updated on " + LastUpDated + "</p>");

                    // Plot Watchdog Responces

                    client.println("<p>Watchdog Responces: </p>");
                    RectWidth = 20;
                    client.print("<div class=\"chart\" style=\" border:1px solid black; width: 560px; height: 100px; display: inline-block\" > ");

                    // Plot 1st entry

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:22px; width: 20px; height: 100px; \" > ");


                    RectHeight = 60;
                    //compiles but shows black... client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + "rgb("+ WDResponcesArray[0]+ "," + WDResponcesArray[0]+ "," + WDResponcesArray[0]+")" + "\"></div>");

                    // map index content to color
                    // routine takes interger as input (as read from WDResponcesArray) and sets string RectColor to approprate color as defined in variable list
                    StackedIndex = 0;

                    MapColor();

                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (RectColor) + "\"></div>");

                    client.println("<p> 0 </p>");

                    client.print("</div>");  // first element bar-container Array 0


                    // plot next 23 entries

                    for (StackedIndex = 1; StackedIndex < 24; StackedIndex = StackedIndex + 1) {
                      client.print("<div class=\"bar-container\"style=\"position: relative; left:" + String((StackedIndex * 22) + 22) + "px; top: -" + String((StackedIndex * 100)) + "px; width: 20px; height: 100px; \" > ");


                      //RectColor = NormalColor;
                      MapColor();

                      RectHeight = 60;
                      // compiles but shows blackclient.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + + "rgb("+ WDResponcesArray[StackedIndex]+ "," + WDResponcesArray[StackedIndex]+ "," + WDResponcesArray[StackedIndex]+")" + "\"></div>");
                      client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (RectColor) + "\"></div>");

                      client.print("<div id=\"genericrectangle\" style=\"position: absolute; top: 76px; \">" + String(StackedIndex) + "</div>");

                      client.print("</div>");  // bar container
                    }

                    client.print("</div>");  // chart

                    client.println("<h1>"
                                   "</h1>");  //blank line
                    client.println("<h1>"
                                   "</h1>");  //blank line
                    client.println("<h1>"
                                   "</h1>");  //blank line





                    //Display WatchDog, WDFailLog, ProxyLog Buttons
                    client.println("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a></p>");


                    // Display Mute Button
                    if (FailAlarmMute == 1) {
                      client.println("<p><a href=\"/UnMuteFailAlarm\"><button class=\"buttonsmall\"> Fail Mute</button></a> </p>");
                    } else {
                      client.println("<p><a href=\"/MuteFailAlarm\"><button class=\"buttonsmall\">Fail Unmute</button></a></p>");
                    }

                    // Display Test Button for flood alarm

                    client.println("<p><a href=\"/TestFloodAlarm\"><button class=\"buttonsmall\"> Test Flood Alarm</button></a> </p>");


                    /*
String ID39Color = "MediumBlue"; // Garage door offline
String ID38Color = "MediumAquaMarine"; // Cat feeder offline
String ID37Color = "OrangeRed"; // Flood Alarm offline
String ID36Color = "Purple"; // Tenant Burglar Alarm offline
*/

                    // Display Color Key
                    client.println("<p>Color Key: </p>");

                    RectWidth = 20;
                    RectHeight = 60;
                    client.print("<div class=\"chart\" style=\" border:1px solid black; width: 500px; height: 160px; display: inline-block\" > ");

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:22px; width: 60px; height: 100px; \" > ");
                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID39Color) + "\"></div>");

                    // Garage Door (Index 2 in deviceIPs)
                    client.print("<p> Garage Door </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[2] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.6\" style=\"color:white; text-decoration:none; display:block;\">1.6</a>");
                    client.print("</p>");

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:65px; top: -170px;  width: 60px; height: 100px; \" > ");
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:70px; top: -175px;  width: 60px; height: 100px; \" > ");
                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID38Color) + "\"></div>");

                    // Cat Feeder (Index 2 in deviceIPs)
                    client.print("<p> Cat Feeder </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[8] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.12\" style=\"color:white; text-decoration:none; display:block;\">1.12</a>");
                    client.print("</p>");

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:65px; top: -170px;  width: 60px; height: 100px; \" > ");
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:100px; top: -180px;  width: 60px; height: 100px; \" > ");
                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID37Color) + "\"></div>");

                    // FLood Alarm (Index 3 in deviceIPs)
                    client.print("<p> Flood Alarm </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[3] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.7\" style=\"color:white; text-decoration:none; display:block;\">1.7</a>");
                    client.print("</p>");

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:65px; top: -170px;  width: 60px; height: 100px; \" > ");

                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:214px; top: -300px;  width: 60px; height: 100px; \" > ");
                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID36Color) + "\"></div>");


                    // Tenant Security (Index 6 in deviceIPs)
                    client.print("<p> Tenant Security </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[6] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.10\" style=\"color:white; text-decoration:none; display:block;\">1.10</a>");
                    client.print("</p>");

                    client.print("</div>");  // bar container

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:130px; top: -270px;  width: 60px; height: 100px; \" > ");
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:130px; top: -280px;  width: 60px; height: 100px; \" > ");
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:120px; top: -300px;  width: 60px; height: 100px; \" > ");
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:100px; top: -340px;  width: 60px; height: 100px; \" > ");
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:140px; top: -240px;  width: 60px; height: 100px; \" > ");
                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID35Color) + "\"></div>");

                    // Freezer Alarm (Index 4 in deviceIPs)
                    client.print("<p> Freezer Alarm </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[4] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.8\" style=\"color:white; text-decoration:none; display:block;\">1.8</a>");
                    client.print("</p>");


                    client.print("</div>");                                                                                                               // bar container
                    client.print("<div class=\"bar-container\"style=\"position: relative; left:195px; top: -370px;  width: 60px; height: 100px; \" > ");  //
                                                                                                                                                          // client.print("<div class=\"bar-container\"style=\"position: relative; left:195px; top: -300px;  width: 60px; height: 100px; \" > ");// about 80 low
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:195px; top: -172px;  width: 60px; height: 100px; \" > ");// correct horizontal, heaps low?
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:195px; top: -240px;  width: 60px; height: 100px; \" > ");// correct horizontal, 120 low?
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:130px; top: -300px;  width: 60px; height: 100px; \" > ");// appears under previous
                    //client.print("<div class=\"bar-container\"style=\"position: relative; left:130px; top: -300px;  width: 60px; height: 100px; \" > ");// appears under previoussition: relative; left:342px; top: -500px;  width: 60px; height: 100px; \" > ");// appears way to right
                    // appears low centre client.print("<div class=\"bar-container\"style=\"position: relative; left:65px; top: -172px;  width: 60px; height: 100px; \" > ");

                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID34Color) + "\"></div>");

                    // Office Security (Index 5 in deviceIPs)
                    client.print("<p> Office Security </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[5] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.9\" style=\"color:white; text-decoration:none; display:block;\">1.9</a>");
                    client.print("</p>");

                    client.print("</div>");  // bar container

                    client.print("<div class=\"bar-container\"style=\"position: relative; left:260px; top: -470px;  width: 60px; height: 100px; \" > ");
                    client.print("<div id=\"genericrectangle\" style=\"display:  width:" + String(RectWidth) + "px; height:" + String(RectHeight) + "px; background-color:" + (ID40Color) + "\"></div>");

                    // Home Security (Index 7 in deviceIPs)
                    client.print("<p> Home Security </p>");
                    client.print("<p style=\"background-color:");
                    client.print(deviceOnline[7] ? "green" : "red");
                    client.print("; padding:4px; border-radius:4px;\">");
                    client.print("<a href=\"http://192.168.1.11\" style=\"color:white; text-decoration:none; display:block;\">1.11</a>");
                    client.print("</p>");

                    client.print("</div>");  // bar container
                    client.print("</div>");  // chart
                    //client.println("<h1>""</h1>");//blank line

                    //client.print("<p> Network Map </p>");

                    {  // avoids // Compilation error: jump to case label
                       //client.print("<div style=\"display:flex; gap:6px; align-items:center; width:fit-content; margin:-80px auto 0 auto;\">");
                       //client.print("<div style=\"display:flex; gap:6px; align-items:center; width:fit-content; margin:-80px auto 0 auto; transform:translateX(-35px);\">");
                      client.print("<div style=\"display:flex; gap:6px; align-items:center; width:fit-content; margin:-80px auto 0 auto; transform:translateX(-95px);\">");

                      //client.print("<div style=\"display:flex; gap:6px; align-items:center;\">");
                      // 0. CHORUS FIBRE (1.1.1.1 - Index 11)
                      bool wanOk = deviceOnline[11];
                      client.print("<div class=\"net-card\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Chorus Fibre</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(wanOk ? "" : "err-icon");
                      client.print("\">");
                      // Globe turns green when online, red when offline
                      client.print("<circle cx=\"24\" cy=\"21\" r=\"14\" fill=\"");
                      client.print(wanOk ? "#e8f8ed" : "#fdecea");
                      client.print("\" stroke=\"");
                      client.print(wanOk ? "#28a745" : "#dc3545");
                      client.print("\" stroke-width=\"2\"/>");
                      client.print("<ellipse cx=\"24\" cy=\"21\" rx=\"6\" ry=\"14\" fill=\"none\" stroke=\"");
                      client.print(wanOk ? "#28a745" : "#dc3545");
                      client.print("\" stroke-width=\"1.5\"/>");
                      client.print("<line x1=\"10\" y1=\"21\" x2=\"38\" y2=\"21\" stroke=\"");
                      client.print(wanOk ? "#28a745" : "#dc3545");
                      client.print("\" stroke-width=\"1.5\"/>");
                      // Animated pulse ring around globe when online
                      if (wanOk) {
                        client.print("<circle class=\"ok-wave\" cx=\"24\" cy=\"21\" r=\"17\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"1.5\"/>");
                      }
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(wanOk ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.1.1.1</div>");
                      client.print("</div>");


                      /*
                      // 0. CHORUS FIBRE (Static Internet Globe)
                      client.print("<div class=\"net-card\">");
                        client.print("<p style=\"margin:2px 0; font-size:13px;\">Chorus Fibre</p>");
                        client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\">");
                          // Globe circle, equator, and meridian lines
                          client.print("<circle cx=\"24\" cy=\"21\" r=\"15\" fill=\"#e8f4fd\" stroke=\"#0288d1\" stroke-width=\"2\"/>");
                          client.print("<ellipse cx=\"24\" cy=\"21\" rx=\"7\" ry=\"15\" fill=\"none\" stroke=\"#0288d1\" stroke-width=\"1.5\"/>");
                          client.print("<line x1=\"9\" y1=\"21\" x2=\"39\" y2=\"21\" stroke=\"#0288d1\" stroke-width=\"1.5\"/>");
                          client.print("<path d=\"M12 13 Q24 16 36 13 M12 29 Q24 26 36 29\" fill=\"none\" stroke=\"#0288d1\" stroke-width=\"1.2\"/>");
                        client.print("</svg>");
                        client.print("<div style=\"background:#0288d1; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">WAN</div>");
                      client.print("</div>");
*/

                      // CONNECTOR 0: Static horizontal Fibre/ONT line (Chorus Fibre -> Router 1)
                      client.print("<svg style=\"flex-shrink:0;\" width=\"24\" height=\"20\" viewBox=\"0 0 24 20\">");
                      client.print("<line x1=\"0\" y1=\"10\" x2=\"24\" y2=\"10\" stroke=\"#555\" stroke-width=\"3\" stroke-linecap=\"round\"/>");
                      client.print("</svg>");

                      // 1. ROUTER 1 (192.168.1.1 - Index 0)
                      bool r1 = deviceOnline[0];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.1\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Router 1 (Futura) </p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(r1 ? "" : "err-icon");
                      client.print("\">");
                      client.print("<rect x=\"6\" y=\"24\" width=\"36\" height=\"12\" rx=\"3\" fill=\"");
                      client.print(r1 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      client.print("<line x1=\"14\" y1=\"24\" x2=\"14\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      client.print("<line x1=\"34\" y1=\"24\" x2=\"34\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      if (r1) {
                        client.print("<path class=\"ok-wave\" d=\"M18 10 Q24 4 30 10 M15 6 Q24 -2 33 6\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("<circle cx=\"13\" cy=\"30\" r=\"2\" fill=\"#fff\"/><circle cx=\"20\" cy=\"30\" r=\"2\" fill=\"#fff\"/>");
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(r1 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.1</div>");
                      client.print("</a></div>");

                      // CONNECTOR 1: Static horizontal Ethernet line (Router 1 -> Bridge 1)
                      client.print("<svg style=\"flex-shrink:0;\" width=\"24\" height=\"20\" viewBox=\"0 0 24 20\">");
                      client.print("<line x1=\"0\" y1=\"10\" x2=\"24\" y2=\"10\" stroke=\"#555\" stroke-width=\"3\" stroke-linecap=\"round\"/>");
                      client.print("</svg>");


                      // 2. BRIDGE 1 (192.168.1.253 - Index 9)
                      bool b1 = deviceOnline[9];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.253\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Bridge 1 (Comfast AP)</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(b1 ? "" : "err-icon");
                      client.print("\">");
                      client.print("<line x1=\"12\" y1=\"16\" x2=\"12\" y2=\"38\" stroke=\"#555\" stroke-width=\"3\"/>");
                      client.print("<path d=\"M12 10 Q24 20 12 30 Z\" fill=\"");
                      client.print(b1 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      if (b1) {
                        client.print("<path class=\"ok-wave\" d=\"M24 14 Q30 20 24 26 M30 10 Q38 20 30 30\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(b1 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.253</div>");
                      client.print("</a></div>");

                      // CONNECTOR 2: Static double-ended wireless lightning bolt (Bridge 1 <-> Bridge 2)
                      client.print("<svg style=\"flex-shrink:0;\" width=\"36\" height=\"20\" viewBox=\"0 0 36 20\">");
                      client.print("<polyline points=\"8,6 2,10 8,14\" fill=\"none\" stroke=\"#f39c12\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>");
                      client.print("<polyline points=\"3,10 16,10 14,5 22,15 20,10 33,10\" fill=\"none\" stroke=\"#f39c12\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>");
                      client.print("<polyline points=\"28,6 34,10 28,14\" fill=\"none\" stroke=\"#f39c12\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>");
                      client.print("</svg>");


                      // 3. BRIDGE 2 (192.168.1.254 - Index 10)
                      bool b2 = deviceOnline[10];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.254\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Bridge 2 (Comfast STA)</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(b2 ? "" : "err-icon");
                      client.print("\">");
                      client.print("<line x1=\"36\" y1=\"16\" x2=\"36\" y2=\"38\" stroke=\"#555\" stroke-width=\"3\"/>");
                      client.print("<path d=\"M36 10 Q24 20 36 30 Z\" fill=\"");
                      client.print(b2 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      if (b2) {
                        client.print("<path class=\"ok-wave\" d=\"M24 14 Q18 20 24 26 M18 10 Q10 20 18 30\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(b2 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.254</div>");
                      client.print("</a></div>");

                      // CONNECTOR 3: Static horizontal Ethernet line (Bridge 2 -> Router 2)
                      client.print("<svg style=\"flex-shrink:0;\" width=\"24\" height=\"20\" viewBox=\"0 0 24 20\">");
                      client.print("<line x1=\"0\" y1=\"10\" x2=\"24\" y2=\"10\" stroke=\"#555\" stroke-width=\"3\" stroke-linecap=\"round\"/>");
                      client.print("</svg>");


                      // 4. ROUTER 2 (192.168.1.2 - Index 1)
                      bool r2 = deviceOnline[1];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.2\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Router 2 (Comfast)</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(r2 ? "" : "err-icon");
                      client.print("\">");
                      client.print("<rect x=\"6\" y=\"24\" width=\"36\" height=\"12\" rx=\"3\" fill=\"");
                      client.print(r2 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      client.print("<line x1=\"14\" y1=\"24\" x2=\"14\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      client.print("<line x1=\"34\" y1=\"24\" x2=\"34\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      if (r2) {
                        client.print("<path class=\"ok-wave\" d=\"M18 10 Q24 4 30 10 M15 6 Q24 -2 33 6\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("<circle cx=\"13\" cy=\"30\" r=\"2\" fill=\"#fff\"/><circle cx=\"20\" cy=\"30\" r=\"2\" fill=\"#fff\"/>");
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(r2 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.2</div>");
                      client.print("</a></div>");

                      client.print("</div>");
                    }  // avoids // Compilation error: jump to case label

                    /*
                    {  // to avoid Compilation error: jump to case label
                      client.print("<div style=\"display:flex; gap:12px; align-items:flex-end;\">");

                      // 1. ROUTER 1 (192.168.1.1 - Index 0)
                      bool r1 = deviceOnline[0];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.1\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Router 1</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(r1 ? "" : "err-icon");
                      client.print("\">");
                      // Router body & antennas
                      client.print("<rect x=\"6\" y=\"24\" width=\"36\" height=\"12\" rx=\"3\" fill=\"");
                      client.print(r1 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      client.print("<line x1=\"14\" y1=\"24\" x2=\"14\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      client.print("<line x1=\"34\" y1=\"24\" x2=\"34\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      // Animated signal waves (green when online)
                      if (r1) {
                        client.print("<path class=\"ok-wave\" d=\"M18 10 Q24 4 30 10 M15 6 Q24 -2 33 6\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      // Status LEDs on router
                      client.print("<circle cx=\"13\" cy=\"30\" r=\"2\" fill=\"#fff\"/><circle cx=\"20\" cy=\"30\" r=\"2\" fill=\"#fff\"/>");
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(r1 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.1</div>");
                      client.print("</a></div>");

                      // 2. BRIDGE 1 (192.168.1.253 - Index 9) - Dish facing right ->
                      bool b1 = deviceOnline[9];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.253\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Bridge 1</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(b1 ? "" : "err-icon");
                      client.print("\">");
                      // Mast & Dish facing right
                      client.print("<line x1=\"12\" y1=\"16\" x2=\"12\" y2=\"38\" stroke=\"#555\" stroke-width=\"3\"/>");
                      client.print("<path d=\"M12 10 Q24 20 12 30 Z\" fill=\"");
                      client.print(b1 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      // Animated beam waves shooting right
                      if (b1) {
                        client.print("<path class=\"ok-wave\" d=\"M24 14 Q30 20 24 26 M30 10 Q38 20 30 30\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(b1 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.253</div>");
                      client.print("</a></div>");

                      // 3. BRIDGE 2 (192.168.1.254 - Index 10) - Dish facing left <-
                      bool b2 = deviceOnline[10];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.254\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Bridge 2</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(b2 ? "" : "err-icon");
                      client.print("\">");
                      // Mast & Dish facing left toward Bridge 1
                      client.print("<line x1=\"36\" y1=\"16\" x2=\"36\" y2=\"38\" stroke=\"#555\" stroke-width=\"3\"/>");
                      client.print("<path d=\"M36 10 Q24 20 36 30 Z\" fill=\"");
                      client.print(b2 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      // Animated beam waves shooting left
                      if (b2) {
                        client.print("<path class=\"ok-wave\" d=\"M24 14 Q18 20 24 26 M18 10 Q10 20 18 30\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(b2 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.254</div>");
                      client.print("</a></div>");

                      // 4. ROUTER 2 (192.168.1.2 - Index 1)
                      bool r2 = deviceOnline[1];
                      client.print("<div class=\"net-card\"><a href=\"http://192.168.1.2\">");
                      client.print("<p style=\"margin:2px 0; font-size:13px;\">Router 2</p>");
                      client.print("<svg width=\"48\" height=\"42\" viewBox=\"0 0 48 42\" class=\"");
                      client.print(r2 ? "" : "err-icon");
                      client.print("\">");
                      client.print("<rect x=\"6\" y=\"24\" width=\"36\" height=\"12\" rx=\"3\" fill=\"");
                      client.print(r2 ? "#28a745" : "#dc3545");
                      client.print("\"/>");
                      client.print("<line x1=\"14\" y1=\"24\" x2=\"14\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      client.print("<line x1=\"34\" y1=\"24\" x2=\"34\" y2=\"12\" stroke=\"#555\" stroke-width=\"2.5\"/>");
                      if (r2) {
                        client.print("<path class=\"ok-wave\" d=\"M18 10 Q24 4 30 10 M15 6 Q24 -2 33 6\" fill=\"none\" stroke=\"#28a745\" stroke-width=\"2\" stroke-linecap=\"round\"/>");
                      }
                      client.print("<circle cx=\"13\" cy=\"30\" r=\"2\" fill=\"#fff\"/><circle cx=\"20\" cy=\"30\" r=\"2\" fill=\"#fff\"/>");
                      client.print("</svg>");
                      client.print("<div style=\"background:");
                      client.print(r2 ? "#28a745" : "#dc3545");
                      client.print("; color:#fff; border-radius:4px; padding:2px; font-size:12px;\">1.2</div>");
                      client.print("</a></div>");

                      client.print("</div>");
                    }  // Compilation error: jump to case label

                    /*
                  // Outer flex row container
client.print("<div style=\"display:flex; gap:10px; text-align:center;\">");

  // 1. Router 1
  client.print("<div style=\"width:70px;\">");
    client.print("<p style=\"margin:4px 0;\">Router 1</p>");
    client.print("<p style=\"margin:0; background-color:");
    client.print(deviceOnline[0] ? "green" : "red");
    client.print("; padding:4px; border-radius:4px;\">");
    client.print("<a href=\"http://192.168.1.1\" style=\"color:white; text-decoration:none; display:block;\">1.1</a>");
    client.print("</p>");
  client.print("</div>");

    // 3. Bridge 1
  client.print("<div style=\"width:70px;\">");
    client.print("<p style=\"margin:4px 0;\">Bridge 1</p>");
    client.print("<p style=\"margin:0; background-color:");
    client.print(deviceOnline[9] ? "green" : "red");
    client.print("; padding:4px; border-radius:4px;\">");
    client.print("<a href=\"http://192.168.1.253\" style=\"color:white; text-decoration:none; display:block;\">1.253</a>");
    client.print("</p>");
  client.print("</div>");

  // 4. Bridge 2
  client.print("<div style=\"width:70px;\">");
    client.print("<p style=\"margin:4px 0;\">Bridge 2</p>");
    client.print("<p style=\"margin:0; background-color:");
    client.print(deviceOnline[10] ? "green" : "red");
    client.print("; padding:4px; border-radius:4px;\">");
    client.print("<a href=\"http://192.168.1.254\" style=\"color:white; text-decoration:none; display:block;\">1.254</a>");
    client.print("</p>");
  client.print("</div>");

  // 2. Router 2
  client.print("<div style=\"width:70px;\">");
    client.print("<p style=\"margin:4px 0;\">Router 2</p>");
    client.print("<p style=\"margin:0; background-color:");
    client.print(deviceOnline[1] ? "green" : "red");
    client.print("; padding:4px; border-radius:4px;\">");
    client.print("<a href=\"http://192.168.1.2\" style=\"color:white; text-decoration:none; display:block;\">1.2</a>");
    client.print("</p>");
  client.print("</div>");

client.print("</div>"); // Close flex row container
*/



                    break;
                  case 1:  // "WDFailLog" :


                    // Display date
                    client.println("<p>Current Date is " + String(currentday) + " / " + String(currentmonth) + "</p>");

                    // Display current time of day
                    client.println("<p>Current Time is " + String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds) + ":" + "</p>");

                    // Display last Reboot Time
                    client.println("<p>Last Restart was " + LastRebootTime + " on " + LastRebootDate + " which was " + String(UpTimeDays) + " days ago" + "</p>");

                    // Display complete log

                    for (WDFailLogArrayIndex = 30; WDFailLogArrayIndex > 0; WDFailLogArrayIndex = WDFailLogArrayIndex - 3) {

                      client.println("<p>" + (WDFailLogArray[WDFailLogArrayIndex]) + "       " + (WDFailLogArray[(WDFailLogArrayIndex + 1)]) + " " + (WDFailLogArray[(WDFailLogArrayIndex + 2)]) + "</p>");
                    }



                    //Display WatchDog, WDFailLog, ProxyLog Buttons
                    client.println("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"><button class=\"buttonsmall\">ProxyLog</button></a></p>");


                    break;

                  case 2:  // "ProxyLog" :

                    /*
                   // Display date
                     client.println("<p>Current Date is " + String(currentday) + " / " + String(currentmonth)  + "</p>");
                                       
                  // Display current time of day
                    client.println("<p>Current Time is " + String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds) + ":" + "</p>");
                    
                    // Display header and latest proxy events
                    client.println("<p>Last few Proxy Requests were: </p>");
                    

                    
                   // Display log from 30 - 0
                    
                   for (ProxyLogArrayIndex=30; ProxyLogArrayIndex>0; ProxyLogArrayIndex = ProxyLogArrayIndex-3){
    
                   client.println("<p>" + (ProxyLogArray[ProxyLogArrayIndex]) + "       " + (ProxyLogArray[(ProxyLogArrayIndex+1)]) + " " + (ProxyLogArray[(ProxyLogArrayIndex+2)])+  "</p>");

    
                   } 
                 
                

                  //Display WatchDog, WDFailLog, ProxyLog Buttons
                    client.println("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog\"><button class=\"buttonsmall\">ProxyLog</button></a><a href=\"/ProxyLog2\"> <button class=\"buttonsmall\">ProxyLog2</button></a></p>");


                    break;
*/

                  case 3:  // "ProxyLog2":
                           // display proxy log
                           // Display date
                    client.println("<p>Current Date is " + String(currentday) + " / " + String(currentmonth) + "</p>");


                    // Display current time of day
                    client.println("<p>Current Time is " + String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds) + ":" + "</p>");

                    // put extended logging stuff here
                    // Display log 60 - 30
                    /*
                    * // populate event log headers
      ProxyLogArray[60] = "Date";
      ProxyLogArray[61] = "Time";
      ProxyLogArray[62] = "Event Info";
      
      ProxyLogArray[57] = "1st Entry date";
      ProxyLogArray[58] = "1st Entry time";
      ProxyLogArray[59] = "1st Entry VB call";

      ProxyLogArray[54] = "2 Entry date";
      ProxyLogArray[55] = "2 Entry time";
      ProxyLogArray[56] = "2 Entry VB call";

      ProxyLogArray[51] = "3 Entry date";
      ProxyLogArray[52] = "3 Entry time";
      ProxyLogArray[53] = "3 Entry VB call";
      
      ProxyLogArray[30] = "1/2way date";
      ProxyLogArray[31] = " 1/2way Time";
      ProxyLogArray[32] = "1/2way Event Info";



      ProxyLogArray[3] = "2nd2Last Entry date";
      ProxyLogArray[4] = "2nd2Last Entry time";
      ProxyLogArray[5] = "2nd2Last Entry VB call";

      ProxyLogArray[0] = "oldest Entry date";
      ProxyLogArray[1] = "oldest Entry time";
      ProxyLogArray[2] = "oldest Entry VB call";
                    */
                    // display proxylog2
                    for (ProxyLogArrayIndex = 63; ProxyLogArrayIndex > 0; ProxyLogArrayIndex = ProxyLogArrayIndex - 3) {

                      client.println("<p>" + (ProxyLogArray[ProxyLogArrayIndex]) + "       " + (ProxyLogArray[(ProxyLogArrayIndex + 1)]) + " " + (ProxyLogArray[(ProxyLogArrayIndex + 2)]) + "</p>");
                    }

                    //Display WatchDog, WDFailLog Buttons, ProxyLog Button
                    client.println("<p><a href=\"/WatchDog\"><button class=\"buttonsmall\">WatchDog</button></a> <a href=\"/WDFailLog\"><button class=\"buttonsmall\">WDFailLog</button></a> <a href=\"/ProxyLog2\"> <button class=\"buttonsmall\">ProxyLog</button></a></p>");


                    break;
                }

                break;
            }

            client.println("</body></html>");
            // The HTTP response ends with another blank line
            client.println();
            // Break out of the while loop
            break;
          } else {  // if you got a newline, then clear currentLine
            currentLine = "";
          }
        } else if (c != '\r') {  // if you got anything else but a carriage return character,
          currentLine += c;      // add it to the end of the currentLine
        }
      }
    }
    // Clear the header variable
    header = "";
    // Close the connection
    client.stop();
    Serial.println("Client disconnected.");
    Serial.println("");
  }

  // Count Standing / Sitting Time
  if (millis() >= (previousMillis)) {
    //Serial.print(" millis = ");
    //Serial.print(String (millis())); // takes about 1300 millis in dev, 431 in prod.
    previousMillis = previousMillis + 1000;
    //Serial.print(" prevmillis = ");
    //Serial.print(String (previousMillis));
    // should be here every second....


    //maintain 10 second timer and call rotate WD

    WDLoopTimer = WDLoopTimer + 1;

    if (WDLoopTimer > WDLoopTimerThreshold) {

      WDLoopTimer = 0;
      RotateAndCheckWDArray();

      //Serial.println(" WDCall = ");
      //Serial.println(String (WDCall));
    }




    // Maintain RTC

    currentseconds = currentseconds + 1;
    if (currentseconds == 60) {
      // Things to do every second here
      currentseconds = 0;
      currentminutes = currentminutes + 1;
      //Serial.println("another minute has passed");
    }
    if (currentminutes == 60) {


      // Things to do every hour here
      currentminutes = 0;
      currenthours = currenthours + 1;
      UpTimeDays = UpTimeDays + 0.0417;  // (1/24)
                                         //Serial.println("UpTimeDays =  " + String(UpTimeDays) );
    }
    if (currenthours >= 24) {
      // Things to do every day here
      currentseconds = 0;
      currentminutes = 0;
      currenthours = 0;

      SetTime();  // resync the clock
      //UpTimeDays = UpTimeDays + 0.5; IDK why but it sometimes counts 2X at this point
    }

  }  // end 1 second

  ArduinoOTA.handle();

}  // end void loop

void MapColor() {

  // map index content to color
  // routine reads the current WDResponcesArray value using WDResponcesArrayIndex and sets string RectColor to approprate color as defined in variable list

  RectColor = ID0Color;  // default is white

  if (WDResponcesArray[StackedIndex] == 40) {
    RectColor = ID40Color;
  }
  if (WDResponcesArray[StackedIndex] == 39) {
    RectColor = ID39Color;
  }
  if (WDResponcesArray[StackedIndex] == 38) {
    RectColor = ID38Color;
  }
  if (WDResponcesArray[StackedIndex] == 37) {
    RectColor = ID37Color;
  }
  if (WDResponcesArray[StackedIndex] == 36) {
    RectColor = ID36Color;
  }
  if (WDResponcesArray[StackedIndex] == 35) {
    RectColor = ID35Color;
  }
  if (WDResponcesArray[StackedIndex] == 34) {
    RectColor = ID34Color;
  }
  if (WDResponcesArray[StackedIndex] == 32) {
    RectColor = ID32Color;
  }
  if (WDResponcesArray[StackedIndex] == 31) {
    RectColor = ID31Color;
  }
}

void FindFreeSlot() {
  // Finds the first free (zero value) slot in the WDResponcesArray
  //Sets FirstFreeSlot to the index number of that free slot

  for (WDResponcesArrayFFSIndex = 23; WDResponcesArrayFFSIndex > 0; WDResponcesArrayFFSIndex = WDResponcesArrayFFSIndex - 1) {

    if (WDResponcesArray[WDResponcesArrayFFSIndex] == 0) {
      FirstFreeSlot = WDResponcesArrayFFSIndex;
      break;
    }
  }
}

void ClearWDEntrySlots() {


  // Finds all the values of WDEntry in WDResponcesArray and sets them to zero
  for (WDResponcesArrayFFSIndex = 23; WDResponcesArrayFFSIndex > 0; WDResponcesArrayFFSIndex = WDResponcesArrayFFSIndex - 1) {

    if (WDResponcesArray[WDResponcesArrayFFSIndex] == WDEntry) {
      WDResponcesArray[WDResponcesArrayFFSIndex] = 0;
    }
  }
}

void RotateAndCheckWDArray() {

  // Rotates WDResponcesArray one slot to the left (toward index 0)
  //if the value at Index 0 is non zero, then pump it back to the start of the array
  // populate the failed end point in WDCall on exit


  for (WDResponcesArrayIndex = 0; WDResponcesArrayIndex < 24; WDResponcesArrayIndex = WDResponcesArrayIndex + 1) {

    WDResponcesArray[WDResponcesArrayIndex] = WDResponcesArray[(WDResponcesArrayIndex + 1)];
  }

  if (WDResponcesArray[0] > 0) {
    WDCall = WDResponcesArray[0];

    NotifyAlexa();
    // pump entry back to slot 23
    WDResponcesArray[23] = WDCall;

    // create entry in WDFailLog
    // WDFailLogArray[33] ; // 10 events each containing Date [0], Time[1], FailedDeviceID [2]

    // Rotate WDFailLog towards index 0 each log entry is 3 entries

    for (WDFailLogArrayIndex = 0; WDFailLogArrayIndex < 30; WDFailLogArrayIndex = WDFailLogArrayIndex + 1) {

      WDFailLogArray[WDFailLogArrayIndex] = WDFailLogArray[(WDFailLogArrayIndex + 3)];


      if (WDCall == 39) {
        WDEntryText = "Garage Door WD Fail";
      }

      if (WDCall == 38) {
        WDEntryText = "Cat Feeder WD Fail";
      }

      if (WDCall == 37) {
        WDEntryText = "Flood Alarm WD Fail";
      }

      if (WDCall == 36) {
        WDEntryText = "Tenant Burglar Alarm WD Fail";
      }

      if (WDCall == 35) {
        WDEntryText = "Freezer WD Fail";
      }

      if (WDCall == 34) {
        WDEntryText = "Office Alarm WD Fail";
      }
      if (WDCall == 40) {
        WDEntryText = "27A Security Alarm WD Fail";
      }


      // put latest entry into 2nd from the top
      // top 3 function as headers

      WDFailLogArray[27] = (String(currentday) + " / " + String(currentmonth));
      WDFailLogArray[28] = (String(currenthours) + ":" + String(currentminutes) + ":" + String(currentseconds));
      WDFailLogArray[29] = (String(WDEntryText));
    }
  }
}

void RotateProxyLogArray() {


  // Rotates ProxyLogArray[64] one slot to the left (toward index 0)


  for (ProxyLogArrayIndex = 0; ProxyLogArrayIndex < 64; ProxyLogArrayIndex = ProxyLogArrayIndex + 1) {

    ProxyLogArray[ProxyLogArrayIndex] = ProxyLogArray[(ProxyLogArrayIndex + 3)];
  }
}

void TwitchLED() {


  digitalWrite(GPIO2, LOW);
  delay(10);
  digitalWrite(GPIO2, HIGH);
}

// connect to wifi – returns true if successful or false if not
boolean connectWifi() {
  boolean state = true;
  int i = 0;

  WiFi.mode(WIFI_STA);

    WiFi.setSleepMode(WIFI_NONE_SLEEP); // lets add this to everything, like the OTA stuff
      WiFi.setAutoReconnect(true);
      WiFi.persistent(false); // Prevents wearing out flash on reconnects

  // Configures static IP address
  if (!WiFi.config(local_IP, gateway, subnet, primaryDNS, secondaryDNS)) {
    Serial.println("STA Failed to configure");
  }

  WiFi.begin(RunTimessid, RunTimepassword);
  Serial.println("");
  Serial.println("Connecting to WiFi Network");

  Serial.println(RunTimessid);

  // Wait for connection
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
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
  return state;
}



void NotifyAlexa() {         //Expect WDCAll to be set before calling this
  if (FailAlarmMute == 1) {  // ie not muted


    String url = "/v1?virtualButton=40&accessCode=" + access_code;  // set message 0 as default

    // Connect to remote server
    Serial.print("connecting to ");
    Serial.println(VirtualButtonsHost);
    if (!client.connect(VirtualButtonsHost, httpsPort)) {
      Serial.println("connection failed");
      return;
    }
    Serial.println("client connection checked, it passed...");
    // can we flush here?
    client.read();  // does this efectivly flush?
    Serial.println("client.read() executed...");
    /* This chunk of code causes exception error 29 if there are multiple attempts at sending the VB notifications
      // Verify validity of server's certificate
      if (client.verifyCertChain(VirtualButtonsHost)) { //it's crashing here! (do we need this at all?)
        Serial.println("Server certificate verified");
      } else {
        Serial.println("ERROR: certificate verification failed!");
        return;
      }
      */
    Serial.println("Skipping Server certificate check.. (see source code, it causes random exception errors");

    url = "/v1?virtualButton=" + (String(WDCall) + "&accessCode=") + access_code;

    Serial.print("requesting URL: ");
    Serial.println(url);

    client.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: " + VirtualButtonsHost + "\r\n" + "User-Agent: BuildFailureDetectorESP8266\r\n" + "Connection: close\r\n\r\n");

    Serial.println("VB button" + (String(WDCall)) + " request sent");
    while (client.connected()) {
      String line = client.readStringUntil('\n');
      if (line == "\r") {
        Serial.println("headers received");
        break;
      }
    }
  }
}



void NotifyAlexaProxy() {  //Expect ProxyRequestID to be set before calling this
  if (InfoMute == 1) {     // ie not muted


    String url = "/v1?virtualButton=40&accessCode=" + access_code;  // set message 0 as default

    // Connect to remote server
    Serial.print("connecting to ");
    Serial.println(VirtualButtonsHost);
    if (!client.connect(VirtualButtonsHost, httpsPort)) {
      Serial.println("connection failed");
      return;
    }
    Serial.println("client connection checked, it passed...");
    // can we flush here?
    client.read();  // does this efectivly flush?
    Serial.println("client.read() executed...");
    /* This chunk of code causes exception error 29 if there are multiple attempts at sending the VB notifications
      // Verify validity of server's certificate
      if (client.verifyCertChain(VirtualButtonsHost)) { //it's crashing here! (do we need this at all?)
        Serial.println("Server certificate verified");
      } else {
        Serial.println("ERROR: certificate verification failed!");
        return;
      }
      */
    Serial.println("Skipping Server certificate check.. (see source code, it causes random exception errors");

    url = "/v1?virtualButton=" + (String(ProxyRequestID) + "&accessCode=") + access_code;

    Serial.print("requesting URL: ");
    Serial.println(url);

    client.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: " + VirtualButtonsHost + "\r\n" + "User-Agent: BuildFailureDetectorESP8266\r\n" + "Connection: close\r\n\r\n");

    Serial.println("VB button" + (String(ProxyRequestID)) + " request sent");
    while (client.connected()) {
      String line = client.readStringUntil('\n');
      if (line == "\r") {
        Serial.println("headers received");
        break;
      }
    }
  }
}

void SetTime() {
  SetTimeWasSuccesfull = 0;

  Serial.println(" trying to synch clock...");
  // Synchronize time using SNTP. This is necessary to verify that
  // the TLS certificates offered by the server are currently valid. Also used by the graph plotting routines
  Serial.println("Setting time using SNTP");
  configTime(-13 * 3600, DSTOffset, "pool.ntp.org", "time.nist.gov");  // set localtimezone, DST Offset, timeservers, timeservers...


  time_t now = time(nullptr);
  //while (now < 8 * 3600 * 2) { // would take 8 hrs to fall thru. Thats a long time....
  while (now < 100) {
    delay(200);
    Serial.print(".");
    Serial.print(String(now));
    now = time(nullptr);
  }
  Serial.println("");


  struct tm* timeinfo;  //http://www.cplusplus.com/reference/ctime/tm/
  time(&now);
  timeinfo = localtime(&now);
  Serial.println(timeinfo->tm_mon);
  Serial.println(timeinfo->tm_mday);
  Serial.println(timeinfo->tm_hour);
  Serial.println(timeinfo->tm_min);
  Serial.println(timeinfo->tm_sec);
  currentseconds = timeinfo->tm_sec;
  currentminutes = timeinfo->tm_min;
  currenthours = timeinfo->tm_hour;
  currentday = timeinfo->tm_mday;
  currentmonth = timeinfo->tm_mon;
  currentmonth = currentmonth + 1;  // month counted from 0
  currentday = currentday + 1;      // found it 1 day out dec 26
  currenthours = currenthours + 2;  // found it 2 hours out dec 26
  SetTimeWasSuccesfull = 1;
}




void SaveSSIDFunction() {
  Serial.println("savessid ran!");
  Serial.println(String(Newssid));
  Serial.println(String(Newpassword));

  // client.println("<input value=\"\" id=\"Newssid\" placeholder=\"SSID\"> <input type=\"password\" value=\"\" id=\"Newpassword\" placeholder=\"password\">");
};

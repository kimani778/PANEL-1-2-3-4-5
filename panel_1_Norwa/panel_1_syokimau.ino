
#define TINY_GSM_MODEM_SIM800

// Set serial for debug console (to the Serial Monitor, default speed 115200)
#define SerialMon Serial

// Set serial for AT commands (to the module)
#define SerialAT Serial2

// Increase RX buffer to capture the entire response
#if !defined(TINY_GSM_RX_BUFFER)
#define TINY_GSM_RX_BUFFER 650
#endif

// Define the serial console for debug prints, if needed
#define TINY_GSM_DEBUG SerialMon
// #define LOGGING  // <- Logging is for the HTTP library

// Range to attempt to autobaud
// NOTE:  DO NOT AUTOBAUD in production code.  Once you've established
// communication, set a fixed baud rate using modem.setBaud(#).
#define GSM_AUTOBAUD_MIN 9600
#define GSM_AUTOBAUD_MAX 115200

// Add a reception delay, if needed. 
// This may be needed for a fast processor at a slow baud rate.
// #define TINY_GSM_YIELD() { delay(2); }

// Define how you're planning to connect to the internet
// These defines are only for this example; they are not needed in other code.
#define TINY_GSM_USE_GPRS true
#define TINY_GSM_USE_WIFI false

// set GSM PIN, if any
#define GSM_PIN ""

// Your GPRS credentials, if any
const char apn[]      = "safaricom.iot.com";
const char gprsUser[] = "";
const char gprsPass[] = "";

// Server details
const char server[]   = "sensor.waterhub.africa";
const char path[] = "/api/panel1";
char resource[50];
const int  port       = 80;

#include <TinyGsmClient.h>
#include <ArduinoHttpClient.h>
#include <avr/wdt.h>


// Just in case someone defined the wrong thing..
#if TINY_GSM_USE_GPRS && not defined TINY_GSM_MODEM_HAS_GPRS
#undef TINY_GSM_USE_GPRS
#undef TINY_GSM_USE_WIFI
#define TINY_GSM_USE_GPRS false
#define TINY_GSM_USE_WIFI true
#endif
#if TINY_GSM_USE_WIFI && not defined TINY_GSM_MODEM_HAS_WIFI
#undef TINY_GSM_USE_GPRS
#undef TINY_GSM_USE_WIFI
#define TINY_GSM_USE_GPRS true
#define TINY_GSM_USE_WIFI false
#endif

#ifdef DUMP_AT_COMMANDS
#include <StreamDebugger.h>
StreamDebugger debugger(SerialAT, SerialMon);
TinyGsm        modem(debugger);
#else
TinyGsm        modem(SerialAT);
#endif

TinyGsmClient client(modem);
HttpClient    http(client, server, port);

// Define sensor pins
#define CURRENT_SENSOR_PIN A8
#define INLET_PRESSURE_SENSOR_PIN A10
#define OUTLET_PRESSURE_SENSOR_PIN 9
#define INLET_FLOW_PIN 3
#define OUTLET_FLOW_PIN 2
#define POWER_SENSOR_PIN 41

// Flow meter pulse counters
volatile unsigned long inletFlowCount = 0;
volatile unsigned long outletFlowCount = 0;



// ISR for inlet flow meter
void inletFlowISR() {
  inletFlowCount++;
}

// ISR for outlet flow meter
void outletFlowISR() {
  outletFlowCount++;
}

void setup() {
  // Set console baud rate
  SerialMon.begin(115200);
  delay(10);

  // !!!!!!!!!!!
  // Set your reset, enable, power pins here
  // !!!!!!!!!!!

  SerialMon.println("Wait...");

  // Set GSM module baud rate
  // TinyGsmAutoBaud(SerialAT, GSM_AUTOBAUD_MIN, GSM_AUTOBAUD_MAX);
  SerialAT.begin(115200);
  delay(500);

  // Restart takes quite some time
  // To skip it, call init() instead of restart()
  SerialMon.println("Initializing modem...");
  modem.restart();
  // modem.init();

  String modemInfo = modem.getModemInfo();
  SerialMon.print("Modem Info: ");
  SerialMon.println(modemInfo);

#if TINY_GSM_USE_GPRS
  // Unlock your SIM card with a PIN if needed
  if (GSM_PIN && modem.getSimStatus() != 3) { modem.simUnlock(GSM_PIN); }
#endif

// Attach interrupt for flow meters
  pinMode(INLET_FLOW_PIN, INPUT_PULLUP);
  pinMode(OUTLET_FLOW_PIN, INPUT_PULLUP);
  pinMode(POWER_SENSOR_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(INLET_FLOW_PIN), inletFlowISR, RISING);
  attachInterrupt(digitalPinToInterrupt(OUTLET_FLOW_PIN), outletFlowISR, RISING);
 // Enable watchdog timer (8 seconds max)
  wdt_enable(WDTO_8S);

}

void loop() {
   // Read analog sensors
  int currentSensorValue = analogRead(CURRENT_SENSOR_PIN);
  int inletPressureValue = analogRead(INLET_PRESSURE_SENSOR_PIN);
  int outletPressureValue = analogRead(OUTLET_PRESSURE_SENSOR_PIN);
  int powerStatus = digitalRead(POWER_SENSOR_PIN);

  // Store and reset flow counts
 // noInterrupts(); // Disable interrupts to safely read and reset counters
  unsigned long inletFlowValue = inletFlowCount;
  unsigned long outletFlowValue = outletFlowCount;
  inletFlowCount = 0;
  outletFlowCount = 0;
  //interrupts(); // Re-enable interrupts

  // Concatenate data
  String data = String(currentSensorValue) + "_" +
                String(inletPressureValue) + "_" +
                String(outletPressureValue) + "_" +
                String(inletFlowValue) + "_" +
                String(outletFlowValue) + "_" +
                String(powerStatus);

  // Construct the resource string
  sprintf(resource, "%s/%s", path, data.c_str());

  SerialMon.println(resource);
static unsigned long watchdogTimer = millis();

// Force restart every 5 minutes
if (millis() - watchdogTimer >= 300000UL) {  // 5 minutes
  while (1); // Watchdog will reset Arduino
}

#if TINY_GSM_USE_GPRS && defined TINY_GSM_MODEM_XBEE
  // The XBee must run the gprsConnect function BEFORE waiting for network!
  if(!modem.isNetworkConnected())  modem.gprsConnect(apn, gprsUser, gprsPass);
#endif

  SerialMon.print("Waiting for network...");
  if (!modem.waitForNetwork()) {
    SerialMon.println(" fail");
    delay(3000);
    return;
  }
  SerialMon.println(" success");

  if (modem.isNetworkConnected()) { SerialMon.println("Network connected"); }

#if TINY_GSM_USE_GPRS
 if (!modem.isGprsConnected()){
  // GPRS connection parameters are usually set after network registration
  SerialMon.print(F("Connecting to "));
  SerialMon.print(apn);
  if (!modem.gprsConnect(apn, gprsUser, gprsPass)) {
    SerialMon.println(" fail");
    delay(10000);
    return;
  }
  SerialMon.println(" success");
 }

  if (modem.isGprsConnected()) { SerialMon.println("GPRS connected"); }
#endif

  SerialMon.print(F("Performing HTTP GET request... "));
  int err = http.get(resource);
  if (err != 0) {
    SerialMon.println(F("failed to connect"));
    delay(10000);
    return;
  }

 int status = http.responseStatusCode();
SerialMon.print(F("Response status code: "));
SerialMon.println(status);

if (status == 200) {
  SerialMon.println("Success: Data uploaded to server");
} else {
  SerialMon.println("Failed: Invalid server response, restarting...");
  delay(3000);
 


  }

  SerialMon.println(F("Response Headers:"));
  while (http.headerAvailable()) {
    String  headerName  = http.readHeaderName();
    String headerValue = http.readHeaderValue();
    SerialMon.println("    " + headerName + " : " + headerValue);
  }

  int length = http.contentLength();
  if (length >= 0) {
    SerialMon.print(F("Content length is: "));
    SerialMon.println(length); 
  }
  if (http.isResponseChunked()) {
    SerialMon.println(F("The response is chunked"));
  } 

  String body = http.responseBody();
  SerialMon.println(F("Response:"));
  SerialMon.println(body);

  SerialMon.print(F("Body length is: "));
  SerialMon.println(body.length());
 
  delay(120000);
  

}

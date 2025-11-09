#include <Wire.h>
#include <RTClib.h>
#include <SPI.h>
#include <SD.h>

// ===================== SYSTEM CONFIGURATION =====================
// Tracked Panel Control
const int LDR_LEFT = A6;           // East-facing LDR
const int LDR_RIGHT = A7;          // West-facing LDR
const int MOTOR_RELAY_LEFT = 8;    // Moves panel East (active LOW)
const int MOTOR_RELAY_RIGHT = 9;   // Moves panel West (active LOW)

// Measurement System
const int PANEL1_RELAY = 6;        // Tracked panel relay (active LOW)
const int PANEL2_RELAY = 7;        // Static panel relay (active LOW)
const int CURRENT_SENSORS[] = {A3, A2};  // ACS712 sensor inputs
const int VOLTAGE_SENSORS[] = {A1, A0};  // Voltage divider inputs

// Timing Constants
const unsigned long TRACKER_UPDATE_INTERVAL = 900000;  // 1 second
const unsigned long MEASUREMENT_INTERVAL = 800000;   // 5 minutes (300000ms)
const unsigned long DAILY_RESET_HOUR = 4;            // 4 AM daily reset
const int OPERATION_START_HOUR = 5;                  // Start tracking at 5 AM
const int OPERATION_END_HOUR = 21;                   // Stop tracking at 9 PM (21)

// Threshold Values
const int TRACKING_THRESHOLD = 8;    // Light difference to move panel

// Movement Parameters
const unsigned long MOVE_TIME = 1500;       // Regular movement duration (ms)
const unsigned long HOME_MOVE_TIME = 40000;// Return to home duration (ms)
const unsigned long SHORT_DURATION =2500; // Short circuit duration (ms)

// Sensor Calibration
const float V_ZERO[] = {2.5299, 2.4906};  // ACS712 zero points
const float SENSITIVITY = 0.066;          // 66mV/A for 30A model
const float VOLTAGE_DIVIDER_RATIO = 11.0; // (10k + 1k)/1k

// ===================== GLOBAL VARIABLES =====================
RTC_DS3231 rtc;                     // Real-Time Clock object
File dataFile;                      // SD card file handler
String currentFilename = "";        // Current log file name
bool isMeasuring = false;           // Measurement state flag
unsigned long lastTrackerUpdate = 0;// Tracker timing control
unsigned long lastMeasurement = 0;  // Measurement timing control
bool systemActive = false;          // Global operation state

void setup() {
  Serial.begin(9600);
  while (!Serial); // Wait for serial connection
  
  Serial.println(F("\nSolar Monitoring System Initializing..."));
  initializeHardware();
  initializeRTC();
  initializeSDCard();
  printSystemStatus();
}

void loop() {
  DateTime now = rtc.now();
  
  // Update system state
  systemActive = shouldOperate(now);
  
  if (systemActive) {
    if (!isMeasuring) updateTracker();
    handleMeasurements(now);
  } else {
    if (now.hour() == OPERATION_END_HOUR && now.minute() == 0) {
      returnToHomePosition();
    }
  }
  
  manageDailyFileReset(now);
  printStatusLED(); // Visual feedback (optional)
}

// ===================== HARDWARE CONTROL FUNCTIONS =====================
void initializeHardware() {
  Serial.println(F("Initializing hardware..."));
  const int relayPins[] = {MOTOR_RELAY_LEFT, MOTOR_RELAY_RIGHT, 
                          PANEL1_RELAY, PANEL2_RELAY};
  for (int pin : relayPins) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  Serial.println(F("All relays initialized OFF"));
}

void movePanel(int relayPin, unsigned long duration) {
  if (isMeasuring) {
    Serial.println(F("Movement blocked during measurement"));
    return;
  }
  
  Serial.print(F("Moving "));
  Serial.print(relayPin == MOTOR_RELAY_LEFT ? "EAST" : "WEST");
  Serial.print(F(" for "));
  Serial.print(duration/1000);
  Serial.println(F(" seconds"));
  
  digitalWrite(relayPin, LOW);
  delay(duration);
  digitalWrite(relayPin, HIGH);
}

void returnToHomePosition() {
  Serial.println(F("\n=== Returning to home position ==="));
  movePanel(MOTOR_RELAY_LEFT, HOME_MOVE_TIME);
  Serial.println(F("=== Home position reached ==="));
}

// ===================== MEASUREMENT FUNCTIONS =====================
void handleMeasurements(DateTime timestamp) {
  if (millis() - lastMeasurement >= MEASUREMENT_INTERVAL) {
    Serial.println(F("\nStarting measurement cycle..."));
    isMeasuring = true;
    lastMeasurement = millis();
    
    // Stop panel movement during measurements
    digitalWrite(MOTOR_RELAY_LEFT, HIGH);
    digitalWrite(MOTOR_RELAY_RIGHT, HIGH);

    // Measure tracked panel
    Serial.println(F("Measuring tracked panel..."));
    float trackedCurrent = measurePanel(0, PANEL1_RELAY);
    float trackedVoltage = measureVoltage(VOLTAGE_SENSORS[0]);
    
    // Measure static panel
    Serial.println(F("Measuring static panel..."));
    float staticCurrent = measurePanel(1, PANEL2_RELAY);
    float staticVoltage = measureVoltage(VOLTAGE_SENSORS[1]);

    // Log results
    logData(timestamp, trackedCurrent, trackedVoltage, 
           staticCurrent, staticVoltage);
    
    Serial.println(F("Measurement cycle complete\n"));
    isMeasuring = false;
  }
}

float measurePanel(int panelIndex, int relayPin) {
  Serial.print(F("Shorting panel "));
  Serial.print(panelIndex+1);
  Serial.println(F(" for Isc measurement..."));
  
  digitalWrite(relayPin, LOW);    // Short circuit
  delay(SHORT_DURATION);          // Wait for relay stabilization
  
  float current = readCurrent(panelIndex);
  
  digitalWrite(relayPin, HIGH);   // Open circuit
  Serial.print(F("Isc measured: "));
  Serial.print(current, 3);
  Serial.println(F(" A"));
  
  return current;
}

float readCurrent(int panelIndex) {
  uint16_t raw = 0;
  for (byte i = 0; i < 4; i++) {
    raw += analogRead(CURRENT_SENSORS[panelIndex]);
    delayMicroseconds(150);
  }
  float voltage = (raw / 4.0) * (5.0 / 1023.0);
  return (voltage - V_ZERO[panelIndex]) / SENSITIVITY;
}

float measureVoltage(int pin) {
  Serial.println(F("Measuring Voc..."));
  delay(1000);  // Wait after opening circuit
  int raw = analogRead(pin);
  float voltage = raw * (5.0 / 1023.0) * VOLTAGE_DIVIDER_RATIO;
  Serial.print(F("Voc measured: "));
  Serial.print(voltage, 2);
  Serial.println(F(" V"));
  return voltage;
}

// ===================== TRACKING LOGIC =====================
void updateTracker() {
  if (millis() - lastTrackerUpdate >= TRACKER_UPDATE_INTERVAL) {
    lastTrackerUpdate = millis();
    
    int leftValue = analogRead(LDR_LEFT);
    int rightValue = analogRead(LDR_RIGHT);
    
    Serial.print(F("LDR East: "));
    Serial.print(leftValue);
    Serial.print(F(" | West: "));
    Serial.println(rightValue);
    
    int difference = leftValue - rightValue;
    
    if (difference > TRACKING_THRESHOLD) {
      movePanel(MOTOR_RELAY_LEFT, MOVE_TIME);
    } else if (difference < -TRACKING_THRESHOLD) {
      movePanel(MOTOR_RELAY_RIGHT, MOVE_TIME);
    }
  }
}

// ===================== DATA LOGGING SYSTEM =====================
void logData(DateTime timestamp, float p1I, float p1V, float p2I, float p2V) {
  String dataString = 
    formatTimestamp(timestamp) + "," +
    String(p1I, 3) + "," + String(p1V, 2) + "," +
    String(p2I, 3) + "," + String(p2V, 2) + "," +
    String(analogRead(LDR_LEFT)) + "," +
    String(analogRead(LDR_RIGHT));

  dataFile = SD.open(currentFilename, FILE_WRITE);
  if (dataFile) {
    dataFile.println(dataString);
    dataFile.close();
    Serial.print(F("Data logged to "));
    Serial.print(currentFilename);
    Serial.print(F(": "));
    Serial.println(dataString);
  } else {
    Serial.println(F("Error writing to SD card!"));
  }
}

String formatTimestamp(DateTime dt) {
  return String(dt.month()) + "/" + 
         String(dt.day()) + "/" + 
         String(dt.year()) + " " +
         pad2(dt.hour()) + ":" + 
         pad2(dt.minute());
}

void manageDailyFileReset(DateTime now) {
  String newFilename = getDailyFilename(now);
  
  if (currentFilename != newFilename) {
    currentFilename = newFilename;
    initializeLogFile();
    Serial.print(F("New log file created: "));
    Serial.println(currentFilename);
  }
}

String getDailyFilename(DateTime dt) {
  // Adjust date for 4 AM daily reset
  if (dt.hour() < DAILY_RESET_HOUR) dt = dt - TimeSpan(86400);
  
  return String(dt.year()) + 
         pad2(dt.month()) + 
         pad2(dt.day()) + ".csv";
}

void initializeLogFile() {
  if (SD.exists(currentFilename)) return;
  
  dataFile = SD.open(currentFilename, FILE_WRITE);
  if (dataFile) {
    dataFile.println(F("Timestamp,Panel1_I,Panel1_V,Panel2_I,Panel2_V,LDR_East,LDR_West"));
    dataFile.close();
  }
}

// ===================== SYSTEM CHECKS =====================
bool shouldOperate(DateTime now) {
  // Operate between 5 AM (5) and 9 PM (21)
  return (now.hour() >= OPERATION_START_HOUR && 
          now.hour() < OPERATION_END_HOUR);
}

// ===================== UTILITY FUNCTIONS =====================
String pad2(int number) {
  return (number < 10) ? "0" + String(number) : String(number);
}

void initializeRTC() {
  Serial.println(F("Initializing RTC..."));
  if (!rtc.begin()) {
    Serial.println(F("RTC initialization failed!"));
    while(1);
  }
  if (rtc.lostPower()) {
    Serial.println(F("RTC lost power, setting to compile time"));
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }
  Serial.print(F("RTC initialized. Current time: "));
  Serial.println(formatTimestamp(rtc.now()));
}

void initializeSDCard() {
  Serial.println(F("Initializing SD card..."));
  if (!SD.begin(10)) {
    Serial.println(F("SD Card initialization failed!"));
    while(1);
  }
  Serial.println(F("SD Card initialized successfully"));
}

void printSystemStatus() {
  Serial.println(F("\n===== System Status ====="));
  Serial.print(F("Operation Hours: "));
  Serial.print(OPERATION_START_HOUR);
  Serial.print(F(":00 to "));
  Serial.print(OPERATION_END_HOUR);
  Serial.println(F(":00"));
  Serial.print(F("Measurement Interval: "));
  Serial.print(MEASUREMENT_INTERVAL/60000);
  Serial.println(F(" minutes"));
  Serial.print(F("Short Circuit Duration: "));
  Serial.print(SHORT_DURATION/1000);
  Serial.println(F(" seconds"));
  Serial.println(F("=========================\n"));
}

void printStatusLED() {
  // Optional: Add LED status indicators here
  // Blink pattern when active, solid when measuring, etc.
}
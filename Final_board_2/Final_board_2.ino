/*
  ==============================================================================
    Final_board_2.ino
    Created: 20 Jan 2025 2:10:30pm
    Author:  Kai

  ==============================================================================
*/
#include <Wire.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_GFX.h>
#include "RTClib.h"
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>

// Wi-Fi Credentials
const char* ssid = "Your WIFI name";
const char* password = "WIFI Password";

// Telegram Bot Credentials
const String TELEGRAM_BOT_TOKEN = "8048078729:AAEPyOqIBNR0eKlydHyIWnywc-TYTX355Q8";
const String TELEGRAM_CHAT_ID = "482161024";

// Web Server & WebSocket Server
ESP8266WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);

// OLED Display Settings
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// RTC DS3231 Object
RTC_DS3231 rtc;

// Buzzer & Button Pin
#define BUTTON_PIN D3
#define BUZZER_PIN D5

// RGB LED Pins
#define RED_PIN D6
#define GREEN_PIN D7
#define BLUE_PIN D8

// Global Variables
bool buzzerActive = false;
bool alarmTriggered = false;
bool buzzerStopped = false;  // Added to track if the buzzer was manually stopped
String activeMedication = "";
unsigned long lastButtonPress = 0;
const int debounceDelay = 200;       // 200ms debounce time
unsigned long lastTelegramTime = 0;  // Store last Telegram message time

// Medication Storage (JSON)
DynamicJsonDocument medicationData(1024);

const uint8_t frame1[] PROGMEM = {
  0b00001111, 0b11000000,
  0b00011111, 0b11100000,
  0b00111111, 0b11110000,
  0b00111111, 0b11110000,
  0b01111110, 0b11111000,
  0b01111111, 0b11111000,
  0b00111111, 0b11110000,
  0b00011111, 0b11100000,
  0b00001111, 0b11000000,
  0b00000111, 0b10000000,
  0b00000111, 0b10000000,
  0b00001111, 0b11000000,
  0b00011111, 0b11100000,
  0b00111111, 0b11110000,
  0b01111111, 0b11111000,
  0b11111111, 0b11111100
};

// Function to center text on OLED
int getCenteredX(String text, int textSize) {
  int charWidth = 6 * textSize;  // Each character is 6 pixels wide
  return (SCREEN_WIDTH - (charWidth * text.length())) / 2;
}

// Function Prototypes
void connectWiFi();
void initializeRTC();
void initializeOLED();
void sendDataToClients();
void updateOLED();
void clear_json();
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length);
void get_index();
void get_json();
void checkMedicationTime();
void playAlarm(String importance, String name, String dosage);
void stopBuzzer();
void displayMedicationReminder(String name, String dosage, String interval, String beforeAfterFood, String importance);

// Setup
void setup() {
  Serial.begin(9600);

  // Initialize Buzzer & Button
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  noTone(BUZZER_PIN);  // Ensure buzzer is off

  // Initialize RGB LED
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(BLUE_PIN, OUTPUT);
  turnOffRGB();  // Ensure LED is off at startup

  Wire.begin(D2, D1);  // I2C Init
  initializeRTC();
  initializeOLED();

  // Display RTC Time Before WiFi Connection
  updateOLED();

  // Connect to WiFi
  connectWiFi();

  // Start Web Server & WebSocket
  server.on("/", get_index);
  server.on("/json", get_json);
  server.on("/clear", clear_json);
  server.begin();
  Serial.println("Web Server started!");

  webSocket.begin();
  webSocket.onEvent(webSocketEvent);
}

// LOOP
void loop() {
  server.handleClient();
  webSocket.loop();

  updateOLED();
  sendDataToClients();
  checkMedicationTime();
  checkAlarmTimeout();

  // Check Button Press to Stop Alarm
  if (buzzerActive && digitalRead(BUTTON_PIN) == LOW) {
    if (millis() - lastButtonPress > debounceDelay) {  // Debounce check
      stopBuzzer();
      lastButtonPress = millis();
    }
  }
}

// Connect to WiFi
void connectWiFi() {
  Serial.print("Connecting to WiFi...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// Initialize RTC DS3231
void initializeRTC() {
  if (!rtc.begin()) {
    Serial.println("RTC not detected! Check wiring.");
    while (1)
      ;
  }
  Serial.println("RTC detected at 0x68!");

  if (rtc.lostPower()) {
    Serial.println("RTC lost power, resetting time.");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }
}

// Initialize OLED Display
void initializeOLED() {
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED not detected! Check wiring.");
    while (1)
      ;
  }
  Serial.println("OLED detected at 0x3C!");

  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(WHITE);
  display.display();
}

// Update OLED with RTC Time
void updateOLED() {
  DateTime now = rtc.now();
  display.clearDisplay();

  // Display Time
  display.setTextSize(2);
  char timeStr[9];
  sprintf(timeStr, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  int timeX = (SCREEN_WIDTH - (12 * strlen(timeStr))) / 2;  // Each char is ~12px wide in size 2
  display.setCursor(timeX, 10);
  display.println(timeStr);

  // Draw separator line
  display.drawLine(10, 30, SCREEN_WIDTH - 10, 30, WHITE);

  // Display Date
  display.setTextSize(1);
  char dateStr[11];
  sprintf(dateStr, "%02d/%02d/%04d", now.day(), now.month(), now.year());
  int dateX = (SCREEN_WIDTH - (6 * strlen(dateStr))) / 2;
  display.setCursor(dateX, 40);
  display.println(dateStr);

  // Draw Static Image (Frame 1)
  display.drawBitmap(56, 50, frame1, 16, 16, WHITE);

  display.display();
}

// Send JSON Data to Web Clients via WebSocket
void sendDataToClients() {
  StaticJsonDocument<1024> doc;

  // RTC Data
  DateTime now = rtc.now();
  JsonObject rtcData = doc.createNestedObject("RTC");

  // Format Date as DD/MM/YYYY
  char dateStr[11];  // "DD/MM/YYYY" (10 chars + null terminator)
  sprintf(dateStr, "%02d/%02d/%04d", now.day(), now.month(), now.year());
  rtcData["date"] = dateStr;

  // Format Time as XX:XX:XX
  char timeStr[9];  // "XX:XX:XX" (8 chars + null terminator)
  sprintf(timeStr, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());
  rtcData["time"] = timeStr;

  // Medication Data
  doc["medications"] = medicationData;

  // System States
  JsonObject systemState = doc.createNestedObject("system");
  systemState["buzzerActive"] = buzzerActive;
  systemState["alarmTriggered"] = alarmTriggered;
  systemState["buzzerStopped"] = buzzerStopped;
  systemState["activeMedication"] = activeMedication;

  // RGB LED Status
  JsonObject rgbState = doc.createNestedObject("RGB_LED");
  rgbState["RED"] = digitalRead(RED_PIN);
  rgbState["GREEN"] = digitalRead(GREEN_PIN);
  rgbState["BLUE"] = digitalRead(BLUE_PIN);

  // Serialize and send JSON to WebSocket clients
  String jsonData;
  serializeJson(doc, jsonData);
  webSocket.broadcastTXT(jsonData);
}

// WebSocket Event Handler (Receive Medication Data)
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_TEXT) {
    Serial.printf("Received Data: %s\n", payload);

    StaticJsonDocument<256> doc;
    deserializeJson(doc, payload);

    // Extract medication details
    String newName = doc["name"].as<String>();
    String newDosage = doc["dosage"].as<String>();
    int newIntervalMinutes = doc["interval"].as<int>();
    String newImportance = doc["importance"].as<String>();
    String newBeforeAfterFood = doc["beforeAfterFood"].as<String>();
    String newEndDate = doc["endDate"].as<String>();

    // Check if medication already exists
    for (JsonObject med : medicationData.as<JsonArray>()) {
      if (med["name"] == newName &&
          med["dosage"] == newDosage &&
          med["interval"] == newIntervalMinutes &&
          med["importance"] == newImportance &&
          med["beforeAfterFood"] == newBeforeAfterFood &&
          med["endDate"] == newEndDate) {
        Serial.println("Medication already exists. Not adding again.");
        return;  // Exit function without adding duplicate
      }
    }

    // If medication does not exist, add it
    JsonObject newMed = medicationData.createNestedObject();
    newMed["name"] = newName;
    newMed["dosage"] = newDosage;
    newMed["interval"] = newIntervalMinutes;  // Store interval in minutes
    newMed["importance"] = newImportance;
    newMed["beforeAfterFood"] = newBeforeAfterFood;
    newMed["endDate"] = newEndDate;

    DateTime now = rtc.now();
    char timeStr[6];
    sprintf(timeStr, "%02d:%02d", now.hour(), now.minute());
    newMed["lastTaken"] = timeStr;

    Serial.println("New Medication Added!");

    // Send updated medication list to clients
    sendDataToClients();
  }
}

// Turn Off RGB LED
void turnOffRGB() {
  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, LOW);
  digitalWrite(BLUE_PIN, LOW);
}

// REST API - Returns System Data in JSON
void get_json() {
  StaticJsonDocument<1024> doc;

  // RTC Data
  DateTime now = rtc.now();
  JsonObject rtcData = doc.createNestedObject("RTC");
  rtcData["date"] = String(now.day()) + "/" + String(now.month()) + "/" + String(now.year());
  rtcData["time"] = String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second());

  // Medication Data
  doc["medications"] = medicationData;

  // System States
  JsonObject systemState = doc.createNestedObject("system");
  systemState["buzzerActive"] = buzzerActive;
  systemState["alarmTriggered"] = alarmTriggered;
  systemState["buzzerStopped"] = buzzerStopped;
  systemState["activeMedication"] = activeMedication;

  // RGB LED Status
  JsonObject rgbState = doc.createNestedObject("RGB_LED");
  rgbState["RED"] = digitalRead(RED_PIN);
  rgbState["GREEN"] = digitalRead(GREEN_PIN);
  rgbState["BLUE"] = digitalRead(BLUE_PIN);

  // Serialize and send response
  String jsonResponse;
  serializeJsonPretty(doc, jsonResponse);
  server.send(200, "application/json", jsonResponse);
}


// REST API - Clear Medication Data
void clear_json() {
  medicationData.clear();
  server.send(200, "text/plain", "Medication data cleared.");
}

// Stop Buzzer & Turn Off RGB LED
void stopBuzzer() {
  Serial.println("Buzzer Stopped!");
  noTone(BUZZER_PIN);

  buzzerActive = false;
  alarmTriggered = false;
  buzzerStopped = true;
  activeMedication = "";

  turnOffRGB();  // Turn off LED

  display.clearDisplay();
  display.setCursor(20, 20);
  display.setTextSize(2);
  display.println("Stopped!");
  display.display();

  delay(2000);
  updateOLED();
}

// Play Alarm with RGB LED Alert
void playAlarm(String importance, String name, String dosage, String interval, String beforeAfterFood) {
  if (alarmTriggered || buzzerStopped) return;  // Don't retrigger if manually stopped

  Serial.printf("Buzzer Activated! %s - %s, Interval: %s, %s, Importance: %s\n",
                name.c_str(), dosage.c_str(), interval.c_str(), beforeAfterFood.c_str(), importance.c_str());

  alarmTriggered = true;
  buzzerActive = true;

  // Set RGB LED Based on Importance
  if (importance == "High") {
    digitalWrite(RED_PIN, HIGH);
    digitalWrite(GREEN_PIN, LOW);
    digitalWrite(BLUE_PIN, LOW);
  } else if (importance == "Medium") {
    digitalWrite(RED_PIN, HIGH);
    digitalWrite(GREEN_PIN, HIGH);  // Red + Green = Yellow
    digitalWrite(BLUE_PIN, LOW);
  } else {  // Low Importance
    digitalWrite(RED_PIN, LOW);
    digitalWrite(GREEN_PIN, HIGH);
    digitalWrite(BLUE_PIN, LOW);
  }

  displayMedicationReminder(name, dosage, interval, beforeAfterFood, importance);

  int beepFrequency;
  int beepOnTime;
  int beepOffTime;
  int repeatCount;

  if (importance == "High") {
    beepFrequency = 2500;  // Very urgent high-pitched beep
    beepOnTime = 300;      // Fast ON
    beepOffTime = 100;     // Short OFF
    repeatCount = 6;       // Repeated quickly
  } else if (importance == "Medium") {
    beepFrequency = 1500;  // Medium urgency
    beepOnTime = 500;      // Balanced ON duration
    beepOffTime = 500;     // Balanced OFF duration
    repeatCount = 4;
  } else { // Low Importance
    beepFrequency = 1000;  // Lower frequency
    beepOnTime = 700;      // Longer ON
    beepOffTime = 1200;    // Longer OFF (more relaxed)
    repeatCount = 2;
  }

  unsigned long beepStartTime = millis();
  unsigned long alarmStartTime = millis();
  int beepCount = 0;
  bool buzzerOn = false;
  bool telegramSent = false;

  while (buzzerActive) {
    unsigned long currentTime = millis();

    if (beepCount < repeatCount) {
      if (buzzerOn) {
        if (currentTime - beepStartTime >= beepOnTime) {
          noTone(BUZZER_PIN);
          buzzerOn = false;
          beepStartTime = currentTime;
        }
      } else {
        if (currentTime - beepStartTime >= beepOffTime) {
          tone(BUZZER_PIN, beepFrequency);
          buzzerOn = true;
          beepStartTime = currentTime;
          beepCount++;
        }
      }
    } else {
      noTone(BUZZER_PIN);
      buzzerOn = false;
      beepCount = 0;  // Reset beep count after a cycle
      delay(1000);    // Short pause before repeating alarm
    }

    if (digitalRead(BUTTON_PIN) == LOW) {
      stopBuzzer();
      return;
    }

    if (currentTime - alarmStartTime >= 10000 && !telegramSent) {
      sendTelegramMessage("ALERT! Medication Reminder Missed! Please check on the patient.");
      telegramSent = true;
    }
  }
}

// Display Medication Reminder on OLED
void displayMedicationReminder(String name, String dosage, String interval, String beforeAfterFood, String importance) {
  Serial.println("Displaying medication reminder on OLED...");

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);

  // Function to calculate the centered position
  auto getCenteredX = [](String text, int textSize) {
    int charWidth = 6 * textSize;  // Each character is 6 pixels wide in default font
    return (SCREEN_WIDTH - (charWidth * text.length())) / 2;
  };

  // Centered Title
  display.setCursor(getCenteredX("Medication Reminder", 1), 0);
  display.println("Medication Reminder");

  // Separator Line
  display.drawLine(0, 10, SCREEN_WIDTH, 10, WHITE);

  // Medication Name (Large & Centered)
  display.setTextSize(2);
  display.setCursor(getCenteredX(name, 2), 15);
  display.println(name);

  // Dosage (Smaller & Centered)
  display.setTextSize(1);
  String dosageText = "Dosage: " + dosage;
  display.setCursor(getCenteredX(dosageText, 1), 35);
  display.println(dosageText);

  // Interval (Smaller & Centered)
  String intervalText = "Interval: " + interval;
  display.setCursor(getCenteredX(intervalText, 1), 45);
  display.println(intervalText);

  // Before/After Food & Importance (Centered)
  String timingText = beforeAfterFood + " | " + importance;
  display.setCursor(getCenteredX(timingText, 1), 55);
  display.println(timingText);

  display.display();
}

// Check Medication Time & Trigger Alarm
void checkMedicationTime() {
  DateTime now = rtc.now();
  int currentTime = now.hour() * 60 + now.minute();  // Convert current time to minutes

  for (JsonObject med : medicationData.as<JsonArray>()) {
    int intervalMinutes = round(med["interval"].as<float>());
    String importance = med["importance"];
    String name = med["name"].as<String>();
    String dosage = med["dosage"].as<String>();
    String beforeAfterFood = med["beforeAfterFood"].as<String>();

    // Convert interval to hours & minutes format
    char intervalStr[10];
    sprintf(intervalStr, "%d hr %d min", intervalMinutes / 60, intervalMinutes % 60);

    String lastTaken = med["lastTaken"].as<String>();

    int lastHour = -1, lastMinute = -1;
    if (lastTaken.length() > 0) {
      sscanf(lastTaken.c_str(), "%d:%d", &lastHour, &lastMinute);
    }

    // Only check if lastTaken has been set
    if (lastHour != -1) {
      int lastTakenTime = lastHour * 60 + lastMinute;
      int nextIntakeTime = lastTakenTime + intervalMinutes;
      int elapsedTime = currentTime - lastTakenTime;

      // Only reset buzzerStopped if the full interval has passed
      if (elapsedTime >= intervalMinutes && buzzerStopped) {
        Serial.println("Resetting buzzerStopped for new medication alarm.");
        buzzerStopped = false;
      }

      // Trigger buzzer only when interval has fully passed
      if (currentTime >= nextIntakeTime && !alarmTriggered && !buzzerStopped) {
        Serial.printf("Time to take %s!\n", name.c_str());
        playAlarm(importance, name, dosage, intervalStr, beforeAfterFood);

        // Update lastTaken only when the buzzer triggers
        char timeStr[6];
        sprintf(timeStr, "%02d:%02d", now.hour(), now.minute());
        med["lastTaken"] = timeStr;
      }
    }
  }
}

// Function to monitor alarm timeout and send alert
void checkAlarmTimeout() {
  static unsigned long alarmStartTime = 0;
  static bool telegramSent = false;

  if (buzzerActive) {
    if (alarmStartTime == 0) {
      alarmStartTime = millis();  // Record the time the alarm started
    }

    // Check if 10 seconds have passed without the button being pressed
    if (millis() - alarmStartTime >= 10000 && !telegramSent) {
      sendTelegramMessage("ALERT! Medication Reminder Missed! Please check on the patient.");
      telegramSent = true;  // Ensure message is sent only once per alarm
    }

    // If button is pressed, reset the timer
    if (digitalRead(BUTTON_PIN) == LOW) {
      stopBuzzer();
      alarmStartTime = 0;
      telegramSent = false;
    }
  } else {
    alarmStartTime = 0;
    telegramSent = false;
  }
}

void sendTelegramMessage(String message) {
  // Enforce a 10-second delay between messages
  if (millis() - lastTelegramTime < 10000) {
    Serial.println("Waiting before sending another Telegram message...");
    return;
  }

  Serial.println("\nSending Telegram Alert...");
  lastTelegramTime = millis();  // Update timestamp

  WiFiClientSecure client;
  client.setInsecure();  // Disable SSL verification

  const char* server = "api.telegram.org";  // Telegram API Server
  String url = "/bot" + TELEGRAM_BOT_TOKEN + "/sendMessage?chat_id=" + TELEGRAM_CHAT_ID + "&text=" + message;

  Serial.println("Connecting to Telegram API...");

  // Close previous connection
  client.stop();
  delay(200);

  int retryCount = 0;
  const int maxRetries = 3;

  while (!client.connect(server, 443) && retryCount < maxRetries) {
    Serial.printf("Connection attempt %d failed, retrying...\n", retryCount + 1);
    retryCount++;
    delay(2000);  // Wait before retrying
  }

  if (retryCount == maxRetries) {
    Serial.println("Failed to connect to Telegram API after multiple attempts.");
    return;
  }

  Serial.println("Connected to Telegram API, sending request...");

  // Send HTTP GET Request
  client.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: api.telegram.org\r\n" + "Connection: close\r\n\r\n");

  delay(1000);  // Wait for response

  // Read API response
  Serial.println("Telegram API Response:");
  String response = "";
  while (client.available()) {
    String line = client.readStringUntil('\n');
    response += line;
  }

  Serial.println(response);  // Print full response for debugging

  if (response.indexOf("\"ok\":true") != -1) {
    Serial.println("\nTelegram Alert Sent Successfully!");
  } else {
    Serial.println("\nTelegram Alert Failed!");
  }

  client.stop();
}

// Web Page (HTML + WebSocket + Medication Form)
void get_index() {
  String html = "<!DOCTYPE html> <html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<title>ESP8266 RTC DS3231 Dashboard</title>";
  html += "<link rel='stylesheet' href='https://cdn.jsdelivr.net/npm/bootstrap@5.3.0/dist/css/bootstrap.min.css'>";
  html += "</head><body class='bg-light'>";

  // Top Navigation Bar
  html += "<nav class='navbar navbar-expand-lg navbar-dark bg-primary'>";
  html += "<div class='container-fluid'>";
  html += "<span class='navbar-brand'>Medication Reminder Dashboard</span>";
  html += "<div class='d-flex'>";
  html += "<a href='/json' class='btn btn-warning me-2'>View JSON</a>";
  html += "<a href='http://192.168.18.32' class='btn btn-success' target='_blank'>Go to Node 1</a>"; // Node 1 IP address
  html += "</div>";
  html += "</div></nav>";

  // Main Container
  html += "<div class='container mt-4'>";
  
  // RTC Date & Time Card
  html += "<div class='row justify-content-center'>";
  html += "<div class='col-md-6'>";
  html += "<div class='card text-center shadow-sm'>";
  html += "<div class='card-body'>";
  html += "<h5 class='card-title'>Current Date & Time</h5>";
  html += "<p class='card-text'><strong>Date:</strong> <span id='date'>--/--/----</span></p>";
  html += "<p class='card-text'><strong>Time:</strong> <span id='time'>--:--:--</span></p>";
  html += "</div></div></div></div>";

  // Medication Reminder Section
  html += "<h2 class='text-center mt-4'>Medication Reminder</h2>";
  html += "<div class='row justify-content-center'>";
  html += "<div class='col-md-6'>";
  html += "<div class='card shadow-sm'>";
  html += "<div class='card-body'>";
  
  // Form
  html += "<form>";

  // Medication Name
  html += "<div class='mb-3'>";
  html += "<label for='name' class='form-label'>Medication Name</label>";
  html += "<input type='text' class='form-control' id='name' placeholder='Enter medication name'>";
  html += "</div>";

  // Dosage and Unit
  html += "<div class='mb-3'>";
  html += "<label class='form-label'>Dosage</label>";
  html += "<div class='input-group'>";
  html += "<input type='number' class='form-control' id='dosage' placeholder='Enter dosage'>";
  html += "<select id='dosageUnit' class='form-select'>";
  html += "<option value='pill'>Pill(s)</option>";
  html += "<option value='ml'>ml</option>";
  html += "</select></div></div>";

  // Intake Interval
  html += "<div class='mb-3'>";
  html += "<label for='interval' class='form-label'>Intake Interval (hours)</label>";
  html += "<input type='number' step='0.1' min='0.1' class='form-control' id='interval' placeholder='Enter interval'>";
  html += "</div>";

  // Importance Level
  html += "<div class='mb-3'>";
  html += "<label for='importance' class='form-label'>Importance Level</label>";
  html += "<select id='importance' class='form-select'>";
  html += "<option value='High'>High</option>";
  html += "<option value='Medium'>Medium</option>";
  html += "<option value='Low'>Low</option>";
  html += "</select></div>";

  // Before/After Food
  html += "<div class='mb-3'>";
  html += "<label for='beforeAfterFood' class='form-label'>Before/After Food</label>";
  html += "<select id='beforeAfterFood' class='form-select'>";
  html += "<option value='Before Food'>Before Food</option>";
  html += "<option value='After Food'>After Food</option>";
  html += "</select></div>";

  // End Date
  html += "<div class='mb-3'>";
  html += "<label for='endDate' class='form-label'>End Date</label>";
  html += "<input type='date' class='form-control' id='endDate'>";
  html += "</div>";

  // Submit Button
  html += "<button type='button' class='btn btn-primary w-100' onclick='sendData()'>Add Medication</button>";

  html += "</form>";
  html += "</div></div></div></div>";

  // Medication List
  html += "<h2 class='text-center mt-4'>Medications</h2>";
  html += "<ul class='list-group mx-auto' style='max-width: 600px;' id='medications'></ul>";

  html += "</div>"; // Close container
  html += "<script>";
  
  // WebSocket & JavaScript Logic
  html += "var socket = new WebSocket('ws://' + location.hostname + ':81/');";
  html += "socket.onmessage = function (event) {";
  html += "var data = JSON.parse(event.data);";
  html += "if (data.RTC) {";
  html += "document.getElementById('date').innerHTML = data.RTC.date || '--/--/----';";
  html += "document.getElementById('time').innerHTML = data.RTC.time || '--:--:--'; }";

  // Update Medication List
  html += "var medList = document.getElementById('medications');";
  html += "medList.innerHTML = '';";
  html += "if (data.medications && data.medications.length > 0) {";
  html += "data.medications.forEach(function(med) {";
  html += "var intervalHours = (parseInt(med.interval) / 60).toFixed(1);";
  html += "var listItem = document.createElement('li');";
  html += "listItem.className = 'list-group-item';";
  html += "listItem.innerHTML = `<b>${med.name}</b> - ${med.dosage}, ";
  html += "every ${intervalHours} hours (${med.importance}), ";
  html += "${med.beforeAfterFood}`;";
  html += "medList.appendChild(listItem); }); }";
  html += "else { medList.innerHTML = '<li class=\"list-group-item\">No medications scheduled</li>'; } };";

  // Send Medication Data via WebSocket
  html += "function sendData() {";
  html += "var med = {";
  html += "name: document.getElementById('name').value,";
  html += "dosage: document.getElementById('dosage').value + ' ' + document.getElementById('dosageUnit').value,";
  html += "interval: parseFloat(document.getElementById('interval').value) * 60,";
  html += "importance: document.getElementById('importance').value,";
  html += "beforeAfterFood: document.getElementById('beforeAfterFood').value,";
  html += "endDate: document.getElementById('endDate').value };";
  html += "socket.send(JSON.stringify(med));";
  html += "alert('Medication added successfully!');";
  html += "}";
  
  html += "</script>";
  html += "</body></html>";

  server.send(200, "text/html", html);
}
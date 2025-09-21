/*
  ==============================================================================
    Final_board_1.ino
    Created: 20 Jan 2025 2:10:30pm
    Author:  Kai

  ==============================================================================
*/
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_GFX.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>
#include "DHT.h"

// Wi-Fi Credentials
const char* ssid = "Your WIFI name";
const char* password = "WIFI Password";

// Telegram Bot Credentials
const String TELEGRAM_BOT_TOKEN = "8048078729:AAEPyOqIBNR0eKlydHyIWnywc-TYTX355Q8";
const String TELEGRAM_CHAT_ID = "482161024";

// Web Server & WebSocket Setup
ESP8266WebServer server(80);
WebSocketsServer webSocket(81);
bool wifiConnected = false;

// Define I2C Pins
#define SCL_PIN D1
#define SDA_PIN D2

// MPU6050 and OLED Definitions
Adafruit_MPU6050 mpu;
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// Step Counter Variables
int stepCount = 0;
float previousAcceleration = 0.0;
const float stepThreshold = 1.5;
const unsigned long debounceTime = 300;
unsigned long lastStepTime = 0;
bool milestoneReached = false;  // Track if milestone message is displayed

// Fall Detection Variables
bool fallDetected = false;
bool buzzerTriggered = false;
const float fallImpactThreshold = 20.0;
const float movementThreshold = 8.5;
unsigned long fallTime = 0;
unsigned long fallStartTime = 0;  // Stores the time when the fall is detected
bool telegramSent = false;        // Prevents duplicate Telegram messages

// Heart Rate Sensor (KY-039)
#define HR_SENSOR_PIN A0
#define RISE_THRESHOLD 4
#define FINGER_THRESHOLD 100  // ADC Value Below this = No Finger
#define MIN_VALID_BPM 40      // Ignore BPM readings below this
#define MAX_VALID_BPM 160     // Ignore BPM readings above this
#define SAMPLE_RATE 10

float first, second, third, before, bpm;
int rise_count = 0;
bool rising = false;
long last_beat = 0;
float heartRate = 0;
bool fingerDetected = false;
bool heartRateCritical = false;

// DHT11 Sensor Configuration
#define DHTPIN D4  // DHT11 connected to GPIO2 (D4)
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

// Temperature & Variables
float temperature = 0;
bool tempAlertTriggered = false;

// Buzzer and Button
#define BUTTON_PIN D3
#define BUZZER_PIN D5
bool buzzerActive = false;
int buzzerState = 0;

// RGB LED Pins
#define RED_PIN D6
#define GREEN_PIN D7
#define BLUE_PIN D8

// Function Prototypes
void connectWiFiAsync();
void initializeMPU6050();
void initializeOLED();
void readSensorData();
void displaySensorData();
void countSteps(float az);
void detectFall(float ax, float ay, float az);
void stopBuzzer();
void triggerBuzzer();
void checkButtonPress();
void checkStepMilestone();
void handleWiFiStatus();
void updateRGBLED();
void readHeartRate();
void checkHeartRateAlert();
void readTemperature();
void checkTemperatureAlert();

void setup() {
  Serial.begin(115200);

  // Buzzer & Button Setup
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  noTone(BUZZER_PIN);  // Ensure buzzer is off

  // Initialize RGB LED
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  pinMode(BLUE_PIN, OUTPUT);
  turnOffRGB();  // Ensure LED is off at startup

  initializeMPU6050();
  initializeOLED();

  // Initialize DHT11 Sensor
  dht.begin();
  delay(2000);  // Allow sensor to stabilize

  // Attempt to connect WiFi in the background
  connectWiFiAsync();

  // Register HTTP routes
  server.on("/", get_index);
  server.on("/json", sendJSONData);

  server.begin();
  Serial.println("Web Server started!");
}

void loop() {
  readSensorData();    // Always read sensor data
  checkButtonPress();  // Check button press
  checkStepMilestone();
  readHeartRate();  // Read heart rate from KY-039
  checkHeartRateAlert();
  handleBuzzer();
  readTemperature();        // Read temperature
  checkTemperatureAlert();  // Function to check temp alerts

  handleWiFiStatus();  // Handle WiFi connection

  if (wifiConnected) {
    server.handleClient();  // Handle web requests
    webSocket.loop();       // Handle WebSocket communication

    // Send real-time updates via WebSocket
    String jsonData = getSensorJSON();
    webSocket.broadcastTXT(jsonData);
  }

  // Keep buzzer ON if fall is detected
  if (fallDetected) {
    Serial.println("Fall detected, keeping buzzer ON.");
    tone(BUZZER_PIN, 2000);  // Keep buzzer sounding
    updateRGBLED();          // Keep Red LED ON
                             // Check if button is NOT pressed within 10 seconds
    if (millis() - fallStartTime >= 10000 && !telegramSent) {
      sendTelegramMessage("ALERT! A fall has been detected. No response received! Please check on the patient.");
      telegramSent = true;  // Ensure message is sent only once
    }
  }
}

// Turn Off RGB LED
void turnOffRGB() {
  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, LOW);
  digitalWrite(BLUE_PIN, LOW);
}

// Update RGB LED based on status
void updateRGBLED() {
  if (fallDetected) {
    // Serial.println("Fall detected! Red LED ON.");
    digitalWrite(RED_PIN, HIGH);
    digitalWrite(GREEN_PIN, LOW);
    digitalWrite(BLUE_PIN, LOW);
    return;
  }

  if (heartRateCritical) {
    Serial.println("Critical Heart Rate! Red LED ON.");
    digitalWrite(RED_PIN, HIGH);
    digitalWrite(GREEN_PIN, LOW);
    digitalWrite(BLUE_PIN, LOW);
    return;
  }

  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, LOW);
  digitalWrite(BLUE_PIN, LOW);
}

//    Connect to WiFi (Non-blocking)
void connectWiFiAsync() {
  Serial.print("Connecting to WiFi...");
  WiFi.begin(ssid, password);
}

void handleWiFiStatus() {
  if (WiFi.status() == WL_CONNECTED && !wifiConnected) {
    wifiConnected = true;
    Serial.println("\nWi-Fi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());

    // Start Web Server & WebSocket
    server.on("/", get_index);
    server.on("/data", sendJSONData);  // REST API
    server.begin();
    webSocket.begin();
    webSocket.onEvent(webSocketEvent);
    Serial.println("Web Server & WebSocket started!");
  } else if (WiFi.status() != WL_CONNECTED && wifiConnected) {
    wifiConnected = false;
    Serial.println("WiFi Disconnected! Running in offline mode.");
  }
}

// Initialize MPU6050
void initializeMPU6050() {
  Wire.begin(SDA_PIN, SCL_PIN);
  if (!mpu.begin()) {
    Serial.println("MPU6050 NOT FOUND! Check wiring.");
    while (1)
      ;
  }
  Serial.println("MPU6050 detected.");
}

// Initialize OLED Display
void initializeOLED() {
  Serial.println("Initializing OLED...");
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED display NOT FOUND! Check wiring.");
    while (1)
      ;  // Stop execution if OLED is not found
  }

  Serial.println("OLED initialized successfully.");
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);
  display.setCursor(0, 0);
  display.println("System Ready...");
  display.display();
  delay(2000);  // Show "System Ready" for 2 seconds
  display.clearDisplay();
}

// Read and Display Sensor Data
void readSensorData() {
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  countSteps(a.acceleration.z);
  detectFall(a.acceleration.x, a.acceleration.y, a.acceleration.z);
  displaySensorData();
}

// Step Counter Function
void countSteps(float az) {
  unsigned long currentTime = millis();
  float accelerationChange = abs(az - previousAcceleration);

  if (accelerationChange > stepThreshold && (currentTime - lastStepTime > debounceTime)) {
    stepCount++;
    lastStepTime = currentTime;
    Serial.printf("Step Detected! Total Steps: %d\n", stepCount);
  }

  previousAcceleration = az;
}

// Fall Detection Function
void detectFall(float ax, float ay, float az) {
  float totalAcceleration = sqrt(ax * ax + ay * ay + az * az);

  if (totalAcceleration > fallImpactThreshold && !fallDetected) {
    Serial.println("Fall Detected! Triggering Alarm...");
    fallDetected = true;
    fallStartTime = millis();  // Store the time the fall was detected
    telegramSent = false;      // Reset Telegram flag for this fall event
    triggerBuzzer();
    displayFallAlert();
  }
}

// Trigger Buzzer Immediately
void triggerBuzzer() {
  Serial.println("Buzzer Activated!");
  tone(BUZZER_PIN, 2000);
  buzzerActive = true;
  buzzerTriggered = true;
  updateRGBLED();
}

// Stop Buzzer & Reset Alerts
void stopBuzzer() {
  Serial.println("Stopping all alerts.");
  noTone(BUZZER_PIN);
  fallDetected = false;
  heartRateCritical = false;
  updateRGBLED();
  displaySensorData();
}

// Check Step Milestone & RGB Feedback
void checkStepMilestone() {
  static int lastMilestone = 0;

  // Determine milestone message
  String title = "";
  String subtitle = "";

  if (stepCount >= 10 && lastMilestone != 10 && !milestoneReached) {
    title = "Good Job!";
    subtitle = "Target met!";
    lastMilestone = 10;
    milestoneReached = true;
  } else if (stepCount % 5 == 0 && stepCount > lastMilestone && !milestoneReached) {
    title = "Keep Going!";
    subtitle = "Steps: " + String(stepCount);
    lastMilestone = stepCount;
    milestoneReached = true;
  } else {
    return;  // No milestone reached, exit function
  }

  // Display milestone message
  display.clearDisplay();
  display.drawLine(0, 10, SCREEN_WIDTH, 10, WHITE);  // Draw separator

  // Title (Smaller Font, Proper Centering)
  display.setTextSize(1);
  int titleWidth = title.length() * 6;  // Approximate width at textSize(1)
  int xCenter = (SCREEN_WIDTH - titleWidth) / 2;
  display.setCursor(xCenter, 20);
  display.println(title);

  // Subtitle (Smaller Font, Proper Centering)
  int subtitleWidth = subtitle.length() * 6;  // Approximate width at textSize(1)
  xCenter = (SCREEN_WIDTH - subtitleWidth) / 2;
  display.setCursor(xCenter, 40);
  display.println(subtitle);

  display.display();
}

// Read Heart Rate Sensor (KY-039)
void readHeartRate() {
  float sensorValue = analogRead(HR_SENSOR_PIN);

  if (sensorValue < FINGER_THRESHOLD) {
    Serial.println("No finger detected, resetting BPM.");
    fingerDetected = false;
    heartRate = 0;
    heartRateCritical = false;
    noTone(BUZZER_PIN);
    updateRGBLED();
    return;
  }

  fingerDetected = true;

  float reader = 0;
  int n = 0;
  long start = millis();

  while (millis() < start + SAMPLE_RATE) {
    reader += analogRead(HR_SENSOR_PIN);
    n++;
  }
  reader /= n;

  if (reader > before) {
    rise_count++;
    if (!rising && rise_count > RISE_THRESHOLD) {
      rising = true;
      float beatInterval = millis() - last_beat;
      last_beat = millis();
      bpm = 60000.0 / (0.4 * beatInterval + 0.3 * second + 0.3 * third);

      if (bpm >= MIN_VALID_BPM && bpm <= MAX_VALID_BPM) {
        Serial.print("BPM: ");
        Serial.println(bpm);
        third = second;
        second = beatInterval;
        heartRate = bpm;
      } else {
        heartRate = 0;
      }
    }
  } else {
    rising = false;
    rise_count = 0;
  }

  before = reader;
}

// Check Heart Rate & Trigger Alerts with Non-Blocking Timing
void checkHeartRateAlert() {
  if (fallDetected) {  // Prioritize fall detection
    Serial.println("Fall detected! Prioritizing fall alarm.");
    tone(BUZZER_PIN, 2000);  // Continuous fall alarm
    return;
  }

  if (!fingerDetected) {
    Serial.println("No finger detected. Turning off heart rate alerts.");
    heartRateCritical = false;
    buzzerState = 0;
    noTone(BUZZER_PIN);
    updateRGBLED();
    return;
  }

  if (heartRate == 0) {
    heartRateCritical = false;
    buzzerState = 0;
    noTone(BUZZER_PIN);
    updateRGBLED();
    return;
  }

  if (heartRate < 40) {  // Low heart rate warning (slow, low tone)
    // Serial.println("Low Heart Rate Detected! Slow buzzer.");
    heartRateCritical = true;
    buzzerState = 1;            // Set state for slow beep
  } else if (heartRate > 140) {  // High heart rate warning (fast, high tone)
    // Serial.println("High Heart Rate Detected! Fast buzzer.");
    heartRateCritical = true;
    buzzerState = 2;  // Set state for fast beep
  } else {            // Normal heart rate, stop buzzer
    // Serial.println("Heart rate normal. Stopping buzzer.");
    heartRateCritical = false;
    buzzerState = 0;
    noTone(BUZZER_PIN);
  }

  updateRGBLED();
}

// Handle Non-Blocking Buzzer Alerts
void handleBuzzer() {
  if (fallDetected) {  // Fall alert takes priority
    tone(BUZZER_PIN, 2000);  // Continuous 2000 Hz tone for fall detection
    return;
  }

  if (buzzerState == 1) {  // Low BPM alert
    tone(BUZZER_PIN, 1000);  // Continuous 1000 Hz tone
  } else if (buzzerState == 2) {  // High BPM alert
    tone(BUZZER_PIN, 1500);  // Slightly higher 1500 Hz tone
  } else {
    noTone(BUZZER_PIN);  // No alert, turn off buzzer
  }
}

void readTemperature() {
  float newTemp = dht.readTemperature();

  if (!isnan(newTemp)) {
    temperature = newTemp;
  } else {
    Serial.println("Failed to read from DHT sensor! Keeping previous values.");
  }
}

void checkTemperatureAlert() {
  if (temperature == 0) {
    Serial.println("DHT11 sensor error! Skipping temperature alert.");
    return;  // Prevents false alerts if sensor fails
  }

  if (temperature < 18 && !tempAlertTriggered) {
    Serial.println("Low Temperature Alert! Blue LED ON.");
    digitalWrite(RED_PIN, LOW);
    digitalWrite(GREEN_PIN, LOW);
    digitalWrite(BLUE_PIN, HIGH);  // Blue for cold warning
    triggerBuzzer();
    tempAlertTriggered = true;
    return;
  }

  if (temperature > 32 && !tempAlertTriggered) {
    Serial.println("High Temperature Alert! Red LED ON.");
    digitalWrite(RED_PIN, HIGH);
    digitalWrite(GREEN_PIN, LOW);
    digitalWrite(BLUE_PIN, LOW);
    triggerBuzzer();
    tempAlertTriggered = true;
    return;
  }

  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, LOW);
  digitalWrite(BLUE_PIN, LOW);
  noTone(BUZZER_PIN);
  tempAlertTriggered = false;  // Reset alert trigger
}

// Button Press to Stop Alarm
void checkButtonPress() {
  if (digitalRead(BUTTON_PIN) == LOW) {
    Serial.println("Button pressed! Resetting alerts.");
    fallDetected = false;
    stopBuzzer();
    milestoneReached = false;
    telegramSent = true;
    displaySensorData();
    delay(500);
  }
}

// Display Sensor Data on OLED
void displaySensorData() {
  if (milestoneReached) return;  // Do NOT update OLED if milestone message is showing

  display.clearDisplay();

  // Display system title
  display.setTextSize(1);
  display.setTextColor(WHITE);
  int titleWidth = 14 * 6;
  int xCenter = (SCREEN_WIDTH - titleWidth) / 2;
  display.setCursor(xCenter, 0);
  display.println("Safety Tracker");

  // Draw separator line
  display.drawLine(0, 10, SCREEN_WIDTH, 10, WHITE);

  // Show "FALL ALERT!"
  if (fallDetected) {
    display.clearDisplay();
    display.drawLine(0, 10, SCREEN_WIDTH, 10, WHITE);
    display.setTextSize(1);  // Smaller text for neatness
    display.setTextColor(WHITE);

    // Center align text horizontally
    display.setCursor((SCREEN_WIDTH - (11 * 6)) / 2, 20);  // Approximate centering
    display.println("FALL ALERT!");
    display.setCursor((SCREEN_WIDTH - (21 * 6)) / 2, 40);
    display.println("Press Button to Reset");

    display.display();
    return;  // Prevents other sensor data from displaying
  }

  // Set text size for normal sensor data
  display.setTextSize(1);
  display.setCursor(0, 15);  // Start below the separator

  // Display Sensor Data
  display.println("Steps: " + String(stepCount));

  if (fingerDetected) {
    display.println("BPM: " + String(heartRate));
  } else {
    display.println("Finger Not Detected");
  }

  display.println("Temp: " + String(temperature) + (char)247 + "C");

  if (wifiConnected) {
    display.println("WiFi: Connected");
  } else {
    display.println("WiFi: Offline");
  }

  display.display();
}

// ====================================
//      Display Fall Alert on OLED
// ====================================
void displayFallAlert() {
  display.clearDisplay();
  display.setTextSize(2);
  display.setCursor(10, 20);
  display.setTextColor(WHITE);
  display.println("FALL!");
  display.setTextSize(1);
  display.setCursor(10, 50);
  display.println("Press Button to Reset");
  display.display();
}

void sendTelegramMessage(String message) {
  Serial.println("\nSending Telegram Alert...");

  WiFiClientSecure client;
  client.setInsecure();  // Disable SSL verification

  const char* server = "api.telegram.org";
  String url = "/bot" + TELEGRAM_BOT_TOKEN + "/sendMessage?chat_id=" + TELEGRAM_CHAT_ID + "&text=" + message;

  Serial.println("Connecting to Telegram API...");

  client.stop();  // Close previous connection
  delay(200);

  int retryCount = 0;
  const int maxRetries = 3;

  while (!client.connect(server, 443) && retryCount < maxRetries) {
    Serial.printf("Connection attempt %d failed, retrying...\n", retryCount + 1);
    retryCount++;
    delay(2000);
  }

  if (retryCount == maxRetries) {
    Serial.println("Failed to connect to Telegram API after multiple attempts.");
    return;
  }

  Serial.println("Connected to Telegram API, sending request...");

  // Send HTTP GET Request
  client.print(String("GET ") + url + " HTTP/1.1\r\n" + "Host: api.telegram.org\r\n" + "Connection: close\r\n\r\n");

  delay(1000);

  // Read API response
  Serial.println("Telegram API Response:");
  String response = "";
  while (client.available()) {
    String line = client.readStringUntil('\n');
    response += line;
  }

  Serial.println(response);

  if (response.indexOf("\"ok\":true") != -1) {
    Serial.println("\nTelegram Alert Sent Successfully!");
  } else {
    Serial.println("\nTelegram Alert Failed!");
  }

  client.stop();
}

// Web Server - REST API (JSON Data)
void sendJSONData() {
  String json = getSensorJSON();
  server.send(200, "application/json", json);
}

// Generate JSON
String getSensorJSON() {
  StaticJsonDocument<256> doc;
  doc["steps"] = stepCount;
  doc["bpm"] = heartRate;
  doc["temperature"] = temperature;
  doc["fallDetected"] = fallDetected;
  doc["wifi_status"] = wifiConnected ? "ON" : "OFF";

  String jsonString;
  serializeJsonPretty(doc, jsonString);
  return jsonString;
}

// WebSocket Event Handling
void webSocketEvent(uint8_t num, WStype_t type, uint8_t* payload, size_t length) {
  if (type == WStype_CONNECTED) {
    Serial.println("WebSocket Client Connected");
  }
}

//   Web Server - Display Sensor Data
void get_index() {
  String ipAddress = WiFi.localIP().toString();  // Get ESP8266 IP Address

  String html = "<!DOCTYPE html> <html lang='en'><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1'>";
  html += "<title>Wearable Health Monitor</title>";
  html += "<link rel='stylesheet' href='https://cdn.jsdelivr.net/npm/bootstrap@5.3.0/dist/css/bootstrap.min.css'>";
  html += "</head><body class='bg-light'>";

  // Navigation Bar
  html += "<nav class='navbar navbar-expand-lg navbar-dark bg-primary'>";
  html += "<div class='container-fluid'>";
  html += "<span class='navbar-brand'>Wearable Health Monitor</span>";
  html += "<div class='d-flex'>";
  html += "<a href='/json' class='btn btn-warning me-2' target='_blank'>View JSON</a>";  
  html += "<a href='http://192.168.18.31' class='btn btn-success' target='_blank'>Go to Node 2</a>"; // Node 2 IP address
  html += "</div></nav>";

  // Main Container
  html += "<div class='container mt-4'>";

  // Row with Four Cards (Steps, Heart Rate, Temperature, WiFi)
  html += "<div class='row justify-content-center'>";

  // Step Counter Card
  html += "<div class='col-md-3 mb-3'>";
  html += "<div class='card text-center shadow-sm'>";
  html += "<div class='card-body'>";
  html += "<h5 class='card-title'>Step Counter</h5>";
  html += "<p id='steps' class='lead fw-bold text-dark'>Loading...</p>";
  html += "</div></div></div>";

  // Heart Rate Card
  html += "<div class='col-md-3 mb-3'>";
  html += "<div class='card text-center shadow-sm'>";
  html += "<div class='card-body'>";
  html += "<h5 class='card-title'>Heart Rate</h5>";
  html += "<p id='bpm' class='lead fw-bold text-dark'>Loading...</p>";
  html += "</div></div></div>";

  // Temperature Card
  html += "<div class='col-md-3 mb-3'>";
  html += "<div class='card text-center shadow-sm'>";
  html += "<div class='card-body'>";
  html += "<h5 class='card-title'>Temperature</h5>";
  html += "<p id='temp' class='lead fw-bold text-dark'>Loading...</p>";
  html += "</div></div></div>";

  // WiFi Status Card
  html += "<div class='col-md-3 mb-3'>";
  html += "<div class='card text-center shadow-sm'>";
  html += "<div class='card-body'>";
  html += "<h5 class='card-title'>WiFi Status</h5>";
  html += "<p id='wifi' class='lead fw-bold text-dark'>Checking...</p>";  // Placeholder
  html += "</div></div></div>";

  html += "</div>";  // End row

  // Fall Detection Alert (Separate Card)
  html += "<div class='row justify-content-center'>";
  html += "<div class='col-md-6'>";
  html += "<div class='card text-center shadow-sm'>";
  html += "<div class='card-body'>";
  html += "<h5 class='card-title'>Fall Detection</h5>";
  html += "<p id='fall' class='lead'><span class='badge bg-warning'>Checking...</span></p>";
  html += "</div></div></div></div>";

  html += "</div>";  // Close container

  // JavaScript Logic
  html += "<script>";

  // WebSocket for real-time updates
  html += "var socket = new WebSocket('ws://' + location.hostname + ':81/');";
  html += "socket.onmessage = function(event) {";
  html += "var data = JSON.parse(event.data);";
  html += "document.getElementById('steps').innerText = 'Steps: ' + data.steps;";
  html += "document.getElementById('bpm').innerText = 'BPM: ' + data.bpm;";
  html += "document.getElementById('temp').innerText = 'Temperature: ' + data.temperature + ' \\u00B0C';";
  html += "document.getElementById('wifi').innerHTML = data.wifi_status === 'ON' ? '<span class=\"badge bg-success\">Connected</span>' : '<span class=\"badge bg-danger\">Offline</span>';";
  html += "document.getElementById('fall').innerHTML = data.fallDetected ? '<span class=\"badge bg-danger\">FALL DETECTED!</span>' : '<span class=\"badge bg-success\">No Fall</span>'; };";

  html += "</script>";
  html += "</body></html>";

  server.send(200, "text/html", html);
}
# ESP8266 Wearable Health Monitor & Medication Reminder

[![Arduino](https://img.shields.io/badge/Arduino-ESP8266-blue?logo=arduino)](https://www.arduino.cc/)

This project contains two ESP8266-based systems:

- **Final_board_1.ino** — Wearable node with sensors for steps, falls, heart rate, and temperature.
- **Final_board_2.ino** — Medication reminder node with RTC scheduling, Web UI, and missed-dose alerts.

Both communicate via Wi-Fi, expose a live WebSocket dashboard, and send **Telegram alerts** for critical events.

---

## ✨ Features

### Node 1 — Wearable Health Monitor
- Step counting with **MPU6050 accelerometer**  
- **Fall detection** with buzzer, OLED alert, RGB LED  
- **Heart rate (KY-039)** with alerts for low/high BPM  
- **Temperature (DHT11)** with low/high threshold warnings  
- OLED dashboard showing live stats (steps, BPM, temp, Wi-Fi)  
- Web UI with JSON endpoint + real-time WebSocket telemetry  
- Telegram alert if a fall is detected and not reset  

### Node 2 — Medication Reminder
- **RTC DS3231** keeps accurate time/date  
- Web UI to add medications (name, dosage, interval, importance, timing)  
- Stores medications in JSON (broadcasts via WebSocket)  
- Alarms based on **importance level** (RGB LED + buzzer pattern)  
- OLED reminder screen showing medication details  
- Sends Telegram alert if a reminder is ignored  

---

## 🔧 Hardware

| Node | Sensors/Modules | Display | Actuators |
|------|-----------------|----------|-----------|
| **Wearable** | MPU6050, KY-039, DHT11 | SSD1306 OLED | RGB LED, Buzzer, Button |
| **Medication Base** | DS3231 RTC | SSD1306 OLED | RGB LED, Buzzer, Button |

- I²C pins: `SDA = D2`, `SCL = D1`  
- Buttons use `INPUT_PULLUP`  

---

## 📦 Libraries

Install from Arduino Library Manager:

- `Adafruit_MPU6050`
- `Adafruit_SSD1306`
- `Adafruit_GFX`
- `DHT sensor library`
- `RTClib`
- `ESP8266WiFi`
- `ESP8266WebServer`
- `WebSocketsServer`
- `ArduinoJson`

---

## 🔐 Configuration

In each `.ino` file, replace these placeholders with your actual details:

```cpp
const char* ssid = "Your WIFI name";
const char* password = "WIFI Password";
```

---

## 🚀 Build & Upload

Open Arduino IDE.

Select board: NodeMCU 1.0 (ESP-12E Module) (or your ESP8266 variant).

Baud rate:

Node 1 → 115200

Node 2 → 9600

Insert your Wi-Fi details in the .ino.

Upload the sketches to each ESP8266.

Open Serial Monitor to see the assigned IP addresses.

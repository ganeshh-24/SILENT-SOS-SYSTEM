/*
  SILENT SOS - Adaptive Communication System
  Board: ESP32 Dev Module
  Sensor: IR eye-blink sensor OUT -> GPIO 27
  LCD: 16x2 I2C, address 0x27, SDA -> GPIO 21, SCL -> GPIO 22

  Blink mapping:
    1 recognised blink  -> NORMAL BLINK
    2 recognised blinks -> I NEED WATER + Telegram notification
    3+ recognised blinks -> EMERGENCY HELP + Telegram notification

  Libraries:
    - LiquidCrystal_I2C
    - ESP32 Arduino core (WiFi, WiFiClientSecure, HTTPClient)

  IMPORTANT:
    Enter your own Wi-Fi and Telegram details below.
    Do not publish real passwords or bot tokens in a public repository.
*/

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

// ---------- Hardware settings ----------
#define EYE_SENSOR 27
#define BLINK_STATE HIGH

#define LCD_ADDRESS 0x27
#define LCD_COLUMNS 16
#define LCD_ROWS 2

// ---------- Timing settings ----------
const unsigned long debounceDelay = 100;
const unsigned long blinkTimeout = 1500;

// ---------- Wi-Fi and Telegram settings ----------
// Replace these placeholders with your own details.
// Keep real credentials private; do not upload them to a public GitHub repo.
const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

const char* TELEGRAM_BOT_TOKEN = "YOUR_BOT_TOKEN";
const char* TELEGRAM_CHAT_ID = "YOUR_CHAT_ID";

// ---------- Objects and variables ----------
LiquidCrystal_I2C lcd(LCD_ADDRESS, LCD_COLUMNS, LCD_ROWS);
WiFiClientSecure secureClient;

int lastRawState = LOW;
int stableSensorState = LOW;

unsigned long lastDebounceTime = 0;
unsigned long lastBlinkTime = 0;

unsigned int blinkCount = 0;

String urlEncode(const String &value) {
  String encoded = "";
  char c;
  char hex[4];

  for (unsigned int i = 0; i < value.length(); i++) {
    c = value.charAt(i);

    if (isalnum((unsigned char)c) || c == '-' || c == '_' ||
        c == '.' || c == '~') {
      encoded += c;
    } else if (c == ' ') {
      encoded += "%20";
    } else {
      sprintf(hex, "%%%02X", (unsigned char)c);
      encoded += hex;
    }
  }
  return encoded;
}

bool telegramConfigured() {
  return String(TELEGRAM_BOT_TOKEN) != "YOUR_BOT_TOKEN" &&
         String(TELEGRAM_CHAT_ID) != "YOUR_CHAT_ID" &&
         String(WIFI_SSID) != "YOUR_WIFI_NAME";
}

void connectWiFi() {
  if (!telegramConfigured()) {
    Serial.println("Wi-Fi/Telegram credentials not configured.");
    return;
  }

  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startAttempt = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startAttempt < 15000) {
    delay(300);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWi-Fi connected.");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nWi-Fi connection failed. LCD operation remains available.");
  }
}

void sendTelegramMessage(const String &message) {
  if (!telegramConfigured()) {
    Serial.println("Telegram skipped: configure Wi-Fi and bot details first.");
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Telegram not sent: Wi-Fi is not connected.");
    return;
  }

  // Prototype setting only. Production systems should verify the server certificate.
  secureClient.setInsecure();

  String url = "https://api.telegram.org/bot";
  url += TELEGRAM_BOT_TOKEN;
  url += "/sendMessage?chat_id=";
  url += TELEGRAM_CHAT_ID;
  url += "&text=";
  url += urlEncode(message);

  HTTPClient https;
  if (https.begin(secureClient, url)) {
    int httpCode = https.GET();

    if (httpCode > 0) {
      Serial.print("Telegram HTTP response: ");
      Serial.println(httpCode);
    } else {
      Serial.print("Telegram request failed: ");
      Serial.println(https.errorToString(httpCode));
    }

    https.end();
  } else {
    Serial.println("Unable to start Telegram HTTPS request.");
  }
}

void showReadyScreen() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("SILENT SOS");
  lcd.setCursor(0, 1);
  lcd.print("SYSTEM READY");
}

void showMessage(const String &line1, const String &line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
}

void processBlinkGroup() {
  if (blinkCount == 1) {
    showMessage("NORMAL BLINK", "");
    Serial.println("NORMAL BLINK");
  } else if (blinkCount == 2) {
    showMessage("I NEED WATER", "");
    Serial.println("I NEED WATER");
    sendTelegramMessage("SILENT SOS ALERT: I NEED WATER");
  } else if (blinkCount >= 3) {
    showMessage("EMERGENCY HELP", "");
    Serial.println("EMERGENCY HELP");
    sendTelegramMessage("SILENT SOS ALERT: EMERGENCY HELP");
  }

  blinkCount = 0;
  delay(2000);
  showReadyScreen();
}

void setup() {
  Serial.begin(115200);

  pinMode(EYE_SENSOR, INPUT);

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  showReadyScreen();

  lastRawState = digitalRead(EYE_SENSOR);
  stableSensorState = lastRawState;
  lastDebounceTime = millis();

  connectWiFi();

  showReadyScreen();
  Serial.println("SILENT SOS SYSTEM READY");
}

void loop() {
  int reading = digitalRead(EYE_SENSOR);

  // Restart debounce timer whenever the raw sensor signal changes.
  if (reading != lastRawState) {
    lastDebounceTime = millis();
    lastRawState = reading;
  }

  // Accept the new sensor state only after it remains stable.
  if ((millis() - lastDebounceTime) >= debounceDelay) {
    if (reading != stableSensorState) {
      stableSensorState = reading;

      // Count only the transition into the configured blink state.
      if (stableSensorState == BLINK_STATE) {
        blinkCount++;
        lastBlinkTime = millis();

        Serial.print("Recognised blink count: ");
        Serial.println(blinkCount);
      }
    }
  }

  // Interpret the group 1500 ms after the latest recognised blink.
  if (blinkCount > 0 && (millis() - lastBlinkTime) >= blinkTimeout) {
    processBlinkGroup();
  }

  delay(5);
}

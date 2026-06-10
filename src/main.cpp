#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include <DHT.h>
#include <SPIFFS.h>                     

// ============================================
// KONFIGURACJA WiFi
// ============================================
const char* ssid = "Szymon";
const char* password = "kdyr7005";

// ============================================
// KONFIGURACJA MQTT z TLS
// ============================================
const char* mqtt_server = "broker.emqx.io";
const int mqtt_port = 8883;  // Port TLS
const char* mqtt_topic_motion = "dom/alarm/ruch";
const char* mqtt_topic_sensors = "dom/alarm/sensors";

// ============================================
// KONFIGURACJA TLS - Certyfikat CA
// ============================================
const char* ca_cert = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)EOF";

// ============================================
// PINY
// ============================================
const int motionSensorPin = 27;
const int buzzerPin = 26;
const int dhtPin = 4;

// ============================================
// INICJALIZACJA DHT11
// ============================================
#define DHTTYPE DHT11
DHT dht(dhtPin, DHTTYPE);

// ============================================
// ZMIENNE GLOBALNE
// ============================================
bool motionDetected = false;
bool alarmActive = false;
unsigned long lastReconnectAttempt = 0;
unsigned long lastSensorRead = 0;
const unsigned long sensorReadInterval = 5000; // Odczyt co 5 sekund

WiFiClientSecure espClient;
PubSubClient client(espClient);

// ============================================
// FUNKCJE ZAPISU DO PLIKU
// ============================================
void appendToLog(String text) {
  File file = SPIFFS.open("/log.txt", FILE_APPEND);
  if (!file) {
    Serial.println("❌ Błąd otwarcia pliku do zapisu");
    return;
  }
  if (file.println(text)) {
    Serial.println("✅ Zapisano w pliku: " + text);
  } else {
    Serial.println("❌ Błąd zapisu do pliku");
  }
  file.close();
}

// ============================================
// FUNKCJA SZYFROWANIA (XOR)
// ============================================
String encryptMessage(String message) {
  String encrypted = "";
  byte key = 0x5A;
  for (int i = 0; i < message.length(); i++) {
    encrypted += char(message[i] ^ key);
    key = key ^ message[i];
  }
  return encrypted;
}

// ============================================
// ZWYKŁY SYGNAŁ ALARMOWY
// ============================================
void playAlarm() {
  Serial.println("🔊 ALARM - Syrena włączona!");
  for (int i = 0; i < 4; i++) {
    for (int freq = 400; freq <= 1200; freq += 20) {
      tone(buzzerPin, freq, 30);
      delay(30);
    }
    for (int freq = 1200; freq >= 400; freq -= 20) {
      tone(buzzerPin, freq, 30);
      delay(30);
    }
  }
  noTone(buzzerPin);
}

// ============================================
// TEST ALARMU
// ============================================
void testAlarm() {
  Serial.println("🔔 Test alarmu...");
  tone(buzzerPin, 1000, 500);
  delay(500);
  tone(buzzerPin, 800, 500);
  delay(500);
  noTone(buzzerPin);
  Serial.println("✅ Test zakończony");
}

// ============================================
// POBRANIE DATY I CZASU
// ============================================
String getCurrentDateTime() {
  time_t now = time(nullptr);
  struct tm timeinfo;
  localtime_r(&now, &timeinfo);
  char buffer[64];
  strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buffer);
}

// ============================================
// ODCZYT DHT11
// ============================================
void readDHT11(float &temperature, float &humidity) {
  humidity = dht.readHumidity();
  temperature = dht.readTemperature();
  if (isnan(humidity) || isnan(temperature)) {
    Serial.println("❌ Błąd odczytu DHT11!");
    humidity = -1;
    temperature = -1;
  } else {
    Serial.printf("✅ DHT11 - Temperatura: %.1f°C, Wilgotność: %.1f%%\n", temperature, humidity);
  }
}

// ============================================
// WYSYŁANIE DANYCH Z CZUJNIKÓW (z zapisem do pliku)
// ============================================
void sendSensorData() {
  if (!client.connected()) return;
  
  float temperature, humidity;
  readDHT11(temperature, humidity);
  
  String datetime = getCurrentDateTime();
  String sensorData = "TEMP:" + String(temperature) + "|HUM:" + String(humidity);
  String encrypted = encryptMessage(sensorData);
  
  // Zapis do pliku
  String logLine = datetime + " | Sensor | Temp: " + String(temperature) + "°C, Hum: " + String(humidity) + "%";
  appendToLog(logLine);
  
  StaticJsonDocument<512> doc;
  doc["event"] = "sensor_data";
  doc["timestamp"] = datetime;
  doc["temperature"] = temperature;
  doc["humidity"] = humidity;
  doc["data_encrypted"] = encrypted;
  doc["encryption"] = "xor_stream_cipher";
  
  String jsonPayload;
  serializeJson(doc, jsonPayload);
  
  if (client.publish(mqtt_topic_sensors, jsonPayload.c_str())) {
    Serial.println("📡 WYSŁANO DANE Z CZUJNIKÓW:");
    Serial.printf("   Temperatura: %.1f°C\n", temperature);
    Serial.printf("   Wilgotność: %.1f%%\n", humidity);
  } else {
    Serial.println("❌ Błąd wysyłania danych sensorów!");
  }
}

// ============================================
// WYSYŁANIE ALARMU O RUCHU (z zapisem do pliku)
// ============================================
void sendMotionAlert() {
  if (!client.connected()) return;
  
  String datetime = getCurrentDateTime();
  String alertData = "MOTION|" + datetime + "|ALARM_ACTIVATED";
  String encrypted = encryptMessage(alertData);
  
  // Zapis do pliku
  String logLine = datetime + " | ALARM | Wykryto ruch!";
  appendToLog(logLine);
  
  StaticJsonDocument<512> doc;
  doc["event"] = "motion_detected";
  doc["timestamp"] = datetime;
  doc["data_encrypted"] = encrypted;
  doc["encryption"] = "xor_stream_cipher";
  doc["sensor"] = "HC-SR501";
  doc["pin"] = motionSensorPin;
  
  String jsonPayload;
  serializeJson(doc, jsonPayload);
  
  client.publish(mqtt_topic_motion, jsonPayload.c_str());
  Serial.println("📡 WYSŁANO ALARM O RUCHU");
}

// ============================================
// OBSŁUGA MQTT
// ============================================
boolean reconnectMQTT() {
  String clientId = "ESP32_Alarm_Client_" + String(random(0xffff), HEX);
  if (client.connect(clientId.c_str())) {
    Serial.println("✅ Połączono z brokerem MQTT (TLS)!");
    return true;
  } else {
    Serial.print("❌ Błąd MQTT, rc=");
    Serial.print(client.state());
    return false;
  }
}

void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }
  Serial.println("========================================");
  Serial.print("📩 Otrzymano na temacie: ");
  Serial.println(topic);
  Serial.print("   Wiadomość: ");
  Serial.println(message);
  Serial.println("========================================");
}

// ============================================
// OBSŁUGA CZUJNIKA RUCHU
// ============================================
void checkMotion() {
  int motionState = digitalRead(motionSensorPin);
  if (motionState == HIGH && !motionDetected) {
    motionDetected = true;
    Serial.println("🔴 RUCH WYKRYTY! 🔴");
  } else if (motionState == LOW && motionDetected) {
    motionDetected = false;
    Serial.println("✅ Brak ruchu");
  }
}

// ============================================
// SETUP
// ============================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n========================================");
  Serial.println("ESP32 - SYSTEM ALARMOWY z DHT11");
  Serial.println("🔐 Szyfrowanie: XOR Stream Cipher");
  Serial.println("💾 Zapis danych do pliku /log.txt");
  Serial.println("========================================\n");
  
  // Inicjalizacja SPIFFS (system plików)
  if (!SPIFFS.begin(true)) {
    Serial.println("❌ Błąd montowania SPIFFS");
  } else {
    Serial.println("✅ SPIFFS zamontowany");
    // Usuń stary plik jeśli przekroczy 50KB (przykładowa rotacja)
    File f = SPIFFS.open("/log.txt", FILE_READ);
    if (f && f.size() > 50000) {
      f.close();
      SPIFFS.remove("/log.txt");
      Serial.println("🗑️ Stary plik logów usunięty (przekroczono 50KB)");
    }
    if (f) f.close();
  }
  
  // Konfiguracja pinów
  pinMode(motionSensorPin, INPUT);
  pinMode(buzzerPin, OUTPUT);
  digitalWrite(buzzerPin, LOW);
  
  // Inicjalizacja DHT11
  dht.begin();
  Serial.println("🌡️ DHT11 zainicjalizowany na GPIO4");
  
  // Test alarmu
  testAlarm();
  
  // Łączenie z Wi-Fi
  Serial.print("📡 Łączenie z Wi-Fi");
  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ Połączono z Wi-Fi!");
    Serial.print("📡 Adres IP ESP32: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n❌ Błąd połączenia WiFi!");
  }
  
  // Konfiguracja czasu NTP
  configTime(3600, 3600, "pool.ntp.org", "time.nist.gov");
  Serial.println("🕐 Synchronizacja czasu NTP...");
  delay(2000);
  
  // Konfiguracja TLS
  espClient.setCACert(ca_cert);
  
  // Konfiguracja MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  
  Serial.println("\n========================================");
  Serial.println("🔐 KONFIGURACJA MQTT:");
  Serial.print("   Broker: ");
  Serial.println(mqtt_server);
  Serial.print("   Port: ");
  Serial.println(mqtt_port);
  Serial.print("   Temat ruchu: ");
  Serial.println(mqtt_topic_motion);
  Serial.print("   Temat sensorów: ");
  Serial.println(mqtt_topic_sensors);
  Serial.println("========================================\n");
  
  Serial.println("⚠️ UWAGA: Czujnik HC-SR501 potrzebuje 30-60s na stabilizację!");
  Serial.println("🌡️ DHT11 wysyła dane co 5 sekund (zapis do pliku)");
  Serial.println("🔊 Monitorowanie ruchu rozpoczęte...\n");
  
  delay(1000);
  
  // Pierwszy odczyt DHT11
  float temp, hum;
  readDHT11(temp, hum);
  // Dodaj nagłówek pliku (przy starcie)
  appendToLog("=== Start logowania ===");
}

// ============================================
// LOOP
// ============================================
void loop() {
  // Obsługa połączenia MQTT
  if (!client.connected()) {
    if (millis() - lastReconnectAttempt > 5000) {
      lastReconnectAttempt = millis();
      if (reconnectMQTT()) {
        lastReconnectAttempt = 0;
      }
    }
  } else {
    client.loop();
  }
  
  // Wysyłanie danych z DHT11 co 5 sekund
  if (millis() - lastSensorRead >= sensorReadInterval) {
    lastSensorRead = millis();
    sendSensorData();
  }
  
  // Sprawdzanie czujnika ruchu
  checkMotion();
  
  // Obsługa wykrycia ruchu
  if (motionDetected && !alarmActive) {
    motionDetected = false;
    alarmActive = true;
    
    Serial.println("========================================");
    Serial.println("🚨 ALARM WŁĄCZONY! 🚨");
    Serial.println("========================================");
    
    playAlarm();
    sendMotionAlert();
    
    alarmActive = false;
    Serial.println("✅ Alarm zakończony\n");
  }
  
  delay(50);
}
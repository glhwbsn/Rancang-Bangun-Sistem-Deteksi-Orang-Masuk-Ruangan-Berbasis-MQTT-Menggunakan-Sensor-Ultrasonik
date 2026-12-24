// Sistem Deteksi Orang Masuk Ruangan - ESP32-C3 Super Mini + HC-SR04 + MQTT
#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include "secrets.h"   // salin dari secrets.h.example

// ---------- Pin & parameter ----------
constexpr uint8_t  PIN_TRIG      = 6;
constexpr uint8_t  PIN_ECHO      = 7;       // WAJIB lewat pembagi tegangan (5V -> 3.3V)
constexpr float    THRESHOLD_CM  = 40.0f;   // jarak <= nilai ini = ada orang di pintu
constexpr float    HYSTERESIS_CM = 10.0f;   // dianggap kosong jika jarak > THRESHOLD + HYSTERESIS
constexpr uint8_t  CONFIRM_READS = 2;       // jumlah pembacaan berturut-turut untuk konfirmasi
constexpr uint32_t SAMPLE_MS     = 100;     // interval pembacaan sensor
constexpr uint32_t COOLDOWN_MS   = 1500;    // jeda minimal antar hitungan
constexpr uint32_t TELEMETRY_MS  = 10000;   // interval kirim telemetri
constexpr uint32_t MQTT_RETRY_MS = 5000;    // jeda percobaan konek ulang MQTT

// ---------- Topic ----------
String topicCount, topicEvent, topicStatus, topicTelemetry, topicCmd;

WiFiClient   wifiClient;
PubSubClient mqtt(wifiClient);

// ---------- State ----------
uint32_t entryCount     = 0;
bool     personPresent  = false;
uint8_t  presentStreak  = 0;
uint32_t lastEntryMs    = 0;
uint32_t lastSampleMs   = 0;
uint32_t lastTelemetryMs = 0;
uint32_t lastMqttTryMs  = 0;
float    lastDistance   = -1.0f;

// ---------- Sensor ----------
float readDistanceOnce() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, 25000UL);  // timeout ~4 m
  if (us == 0) return -1.0f;
  return us * 0.0343f / 2.0f;                           // cm
}

// Median dari 3 pembacaan untuk meredam noise. Return -1 jika tidak ada objek.
float readDistanceCm() {
  float v[3];
  for (int i = 0; i < 3; i++) {
    float d = readDistanceOnce();
    v[i] = (d < 0) ? 999.0f : d;
    delay(10);
  }
  if (v[0] > v[1]) { float t = v[0]; v[0] = v[1]; v[1] = t; }
  if (v[1] > v[2]) { float t = v[1]; v[1] = v[2]; v[2] = t; }
  if (v[0] > v[1]) { float t = v[0]; v[0] = v[1]; v[1] = t; }
  return (v[1] >= 999.0f) ? -1.0f : v[1];
}

// ---------- MQTT ----------
void publishCount() {
  char buf[16];
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)entryCount);
  mqtt.publish(topicCount.c_str(), buf, true);  // retained
}

void publishEntryEvent(float dist) {
  char buf[128];
  snprintf(buf, sizeof(buf),
           "{\"event\":\"entry\",\"count\":%lu,\"distance_cm\":%.1f,\"uptime_s\":%lu}",
           (unsigned long)entryCount, dist, (unsigned long)(millis() / 1000));
  mqtt.publish(topicEvent.c_str(), buf);
}

void publishTelemetry() {
  char buf[160];
  snprintf(buf, sizeof(buf),
           "{\"distance_cm\":%.1f,\"present\":%s,\"count\":%lu,\"rssi\":%d,\"uptime_s\":%lu}",
           lastDistance, personPresent ? "true" : "false",
           (unsigned long)entryCount, WiFi.RSSI(), (unsigned long)(millis() / 1000));
  mqtt.publish(topicTelemetry.c_str(), buf);
}

void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg;
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim();
  msg.toLowerCase();
  Serial.printf("[MQTT] %s -> %s\n", topic, msg.c_str());
  if (msg == "reset") {
    entryCount = 0;
    publishCount();
    Serial.println("Counter di-reset");
  }
}

bool connectMqtt() {
  String clientId = String(DEVICE_ID) + "-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  Serial.print("Menghubungkan ke MQTT... ");
  // Last Will: broker menandai "offline" otomatis jika ESP32 terputus tiba-tiba
  bool ok = mqtt.connect(clientId.c_str(), MQTT_USER, MQTT_PASS,
                         topicStatus.c_str(), 1, true, "offline");
  if (ok) {
    Serial.println("terhubung");
    mqtt.publish(topicStatus.c_str(), "online", true);
    mqtt.subscribe(topicCmd.c_str());
    publishCount();
  } else {
    Serial.printf("gagal, rc=%d\n", mqtt.state());
  }
  return ok;
}

// ---------- WiFi ----------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // memperbaiki WiFi tidak stabil di banyak board C3 Super Mini
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Menghubungkan WiFi");
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWiFi OK, IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\nWiFi belum terhubung, akan dicoba lagi di loop");
  }
}

// ---------- Logika deteksi ----------
void processSensor(uint32_t now) {
  float d = readDistanceCm();
  lastDistance = d;
  Serial.printf("jarak: %.1f cm\n", d);

  bool near = (d > 0 && d <= THRESHOLD_CM);
  bool far  = (d < 0 || d > THRESHOLD_CM + HYSTERESIS_CM);

  if (!personPresent) {
    if (near) {
      if (++presentStreak >= CONFIRM_READS) {
        personPresent = true;
        presentStreak = 0;
        if (now - lastEntryMs >= COOLDOWN_MS) {
          entryCount++;
          lastEntryMs = now;
          Serial.printf("ORANG TERDETEKSI | jarak %.1f cm | total %lu\n", d, (unsigned long)entryCount);
          if (mqtt.connected()) {
            publishEntryEvent(d);
            publishCount();
          }
        }
      }
    } else {
      presentStreak = 0;
    }
  } else if (far) {
    personPresent = false;
    presentStreak = 0;
  }
}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 2000) delay(10);  // tunggu USB-CDC siap
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);

  String base = ROOM_TOPIC;
  topicCount     = base + "/count";
  topicEvent     = base + "/event";
  topicStatus    = base + "/status";
  topicTelemetry = base + "/telemetry";
  topicCmd       = base + "/cmd";

  connectWiFi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMessage);
  if (WiFi.status() == WL_CONNECTED) connectMqtt();
}

void loop() {
  uint32_t now = millis();

  if (WiFi.status() == WL_CONNECTED) {
    if (mqtt.connected()) {
      mqtt.loop();
    } else if (now - lastMqttTryMs >= MQTT_RETRY_MS) {
      lastMqttTryMs = now;
      connectMqtt();
    }
  }

  if (now - lastSampleMs >= SAMPLE_MS) {
    lastSampleMs = now;
    processSensor(now);
  }

  if (mqtt.connected() && now - lastTelemetryMs >= TELEMETRY_MS) {
    lastTelemetryMs = now;
    publishTelemetry();
  }
}
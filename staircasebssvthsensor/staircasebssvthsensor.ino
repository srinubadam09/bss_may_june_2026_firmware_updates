/*
============================================================
4-Channel Staircase Node Controller + LD2420 MQTT Trigger
ESP8266 + 4 MOSFETs + LD2420 + MQTT + OTA

Node MQTT:
  smart_home/staircase/node2/command
  smart_home/staircase/node2/status
  smart_home/staircase/node2/debug

LD2420 Trigger MQTT:
  smart_home/staircase/trigger
  smart_home/staircase/motion/status
  smart_home/staircase/radar/config
  smart_home/staircase/motion/lock
============================================================
*/

#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <SoftwareSerial.h>

// ============================================================
// CHANGE THIS ONLY
// Bottom ESP: "UP"
// Top ESP:    "DOWN"
// ============================================================
const char* DEVICE_DIRECTION = "DOWN";

// ---------------- LD2420 UART ----------------
// LD2420 TX -> ESP8266 D5 / GPIO14
#define LD2420_RX_PIN 14
#define LD2420_TX_PIN 16   // dummy TX, not connected

SoftwareSerial radarSerial(LD2420_RX_PIN, LD2420_TX_PIN);

// ---------------- LED CHANNEL PINS ----------------
#define CH1_PIN 4
#define CH2_PIN 5
#define CH3_PIN 12
#define CH4_PIN 13

const uint8_t NUM_CHANNELS = 4;
const uint8_t channelPins[NUM_CHANNELS] = {
  CH1_PIN, CH2_PIN, CH3_PIN, CH4_PIN
};

// ---------------- WIFI ----------------
const char* ssid     = "srinath";
const char* password = "9440813856";

// ---------------- NODE CONFIG ----------------
const char* DEVICE_TYPE = "staircase";
const char* DEVICE_ID   = "node6";   // CHANGE: node1, node2, node3...

// ---------------- OTA ----------------
const char* ota_password = "stair1234";

// ---------------- MQTT ----------------
const char* mqtt_broker = "35.154.62.193";
const int mqtt_port = 1883;

char mqtt_client_id[64];
char mqtt_command_topic[128];
char mqtt_status_topic[128];
char mqtt_debug_topic[128];

// ---------------- LD2420 MQTT TOPICS ----------------
const char* trigger_topic       = "smart_home/staircase/trigger";
const char* motion_log_topic    = "smart_home/staircase/motion/status";
const char* range_config_topic  = "smart_home/staircase/radar/config";
const char* lock_topic          = "smart_home/staircase/motion/lock";

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ---------------- PWM ----------------
const uint16_t PWM_RES  = 255;
const uint16_t PWM_FREQ = 1000;

// Keep TRUE because your working code lights up with this
const bool PWM_INVERTED = true;

// ---------------- BRIGHTNESS ----------------
float currentBrightness[NUM_CHANNELS] = {0, 0, 0, 0};
uint8_t targetBrightness[NUM_CHANNELS] = {0, 0, 0, 0};

const unsigned long FADE_INTERVAL = 5;
float fadeStep = 1.5;
unsigned long lastFadeUpdate = 0;

// ---------------- STATUS ----------------
unsigned long lastStatusPublish = 0;
const unsigned long STATUS_INTERVAL = 1000;

// ---------------- LD2420 SENSOR DATA ----------------
String line = "";

bool personDetected = false;
int rangeValue = 999;

int rangeLimit = 50;

const int MIN_RANGE = 1;
const int MAX_RANGE = 200;

// ---------------- LD2420 COOLDOWN / LOCK ----------------
const unsigned long COOLDOWN_TIME = 15000;
unsigned long lastTriggerTime = 0;

bool globalBusy = false;
bool localTriggered = false;

// ---------------- BUILD MQTT TOPICS ----------------
void buildMqttTopics() {
  snprintf(
    mqtt_client_id,
    sizeof(mqtt_client_id),
    "smart_home_%s_%s_%lu",
    DEVICE_TYPE,
    DEVICE_ID,
    ESP.getChipId()
  );

  snprintf(
    mqtt_command_topic,
    sizeof(mqtt_command_topic),
    "smart_home/%s/%s/command",
    DEVICE_TYPE,
    DEVICE_ID
  );

  snprintf(
    mqtt_status_topic,
    sizeof(mqtt_status_topic),
    "smart_home/%s/%s/status",
    DEVICE_TYPE,
    DEVICE_ID
  );

  snprintf(
    mqtt_debug_topic,
    sizeof(mqtt_debug_topic),
    "smart_home/%s/%s/debug",
    DEVICE_TYPE,
    DEVICE_ID
  );
}

// ---------------- PWM WRITE ----------------
void writePwm(uint8_t pin, uint8_t duty) {
  duty = constrain(duty, 0, 255);

  if (PWM_INVERTED) {
    analogWrite(pin, PWM_RES - duty);
  } else {
    analogWrite(pin, duty);
  }
}

// ---------------- DEBUG ----------------
void debugLog(const char* msg) {
  Serial.println(msg);

  if (!mqttClient.connected()) return;

  StaticJsonDocument<128> doc;
  doc["message"] = msg;
  doc["uptime"] = millis();

  char payload[128];
  serializeJson(doc, payload);

  mqttClient.publish(mqtt_debug_topic, payload, false);
}

// ---------------- PUBLISH STATUS ----------------
void publishStatus() {
  if (!mqttClient.connected()) return;

  StaticJsonDocument<256> doc;

  doc["device"] = DEVICE_ID;
  doc["direction"] = DEVICE_DIRECTION;
  doc["rangeLimit"] = rangeLimit;
  doc["globalBusy"] = globalBusy;

  JsonArray current = doc.createNestedArray("current");
  JsonArray target = doc.createNestedArray("target");

  for (int i = 0; i < NUM_CHANNELS; i++) {
    current.add((int)currentBrightness[i]);
    target.add(targetBrightness[i]);
  }

  char payload[256];
  serializeJson(doc, payload);

  mqttClient.publish(mqtt_status_topic, payload, true);
}

// ---------------- FADE ENGINE ----------------
void processFading() {
  unsigned long now = millis();

  if (now - lastFadeUpdate < FADE_INTERVAL) return;

  lastFadeUpdate = now;

  for (int i = 0; i < NUM_CHANNELS; i++) {
    if (currentBrightness[i] < targetBrightness[i]) {
      currentBrightness[i] += fadeStep;

      if (currentBrightness[i] > targetBrightness[i]) {
        currentBrightness[i] = targetBrightness[i];
      }

      writePwm(channelPins[i], (uint8_t)currentBrightness[i]);
    }

    else if (currentBrightness[i] > targetBrightness[i]) {
      currentBrightness[i] -= fadeStep;

      if (currentBrightness[i] < targetBrightness[i]) {
        currentBrightness[i] = targetBrightness[i];
      }

      writePwm(channelPins[i], (uint8_t)currentBrightness[i]);
    }
  }
}

// ---------------- LED CONTROL ----------------
void setChannel(uint8_t channel, uint8_t brightness) {
  if (channel < 1 || channel > 4) return;

  targetBrightness[channel - 1] = constrain(brightness, 0, 255);
}

void setAllChannels(uint8_t c1, uint8_t c2, uint8_t c3, uint8_t c4) {
  targetBrightness[0] = constrain(c1, 0, 255);
  targetBrightness[1] = constrain(c2, 0, 255);
  targetBrightness[2] = constrain(c3, 0, 255);
  targetBrightness[3] = constrain(c4, 0, 255);
}

void emergencyOff() {
  for (int i = 0; i < NUM_CHANNELS; i++) {
    targetBrightness[i] = 0;
    currentBrightness[i] = 0;
    writePwm(channelPins[i], 0);
  }
}

// ---------------- PUBLISH LOCK ----------------
void publishLock(bool busy) {
  if (!mqttClient.connected()) return;

  StaticJsonDocument<128> doc;

  doc["busy"] = busy;
  doc["source"] = DEVICE_DIRECTION;
  doc["timestamp"] = millis();

  char payload[128];
  serializeJson(doc, payload);

  mqttClient.publish(lock_topic, payload, true);

  Serial.print("Lock published: ");
  Serial.println(payload);
}

// ---------------- PUBLISH LD2420 TRIGGER ----------------
void publishTrigger() {
  if (!mqttClient.connected()) return;

  StaticJsonDocument<128> doc;

  doc["trigger"] = DEVICE_DIRECTION;

  char payload[128];
  serializeJson(doc, payload);

  Serial.print("Publishing trigger to ");
  Serial.print(trigger_topic);
  Serial.print(": ");
  Serial.println(payload);

  mqttClient.publish(trigger_topic, payload, false);

  StaticJsonDocument<128> logDoc;

  logDoc["sensor"] = DEVICE_DIRECTION;
  logDoc["motionDetected"] = true;
  logDoc["range"] = rangeValue;
  logDoc["timestamp"] = millis();

  char logPayload[128];
  serializeJson(logDoc, logPayload);

  mqttClient.publish(motion_log_topic, logPayload, true);
}

// ---------------- CHECK LD2420 TRIGGER ----------------
void checkTrigger() {
  unsigned long now = millis();

  // If staircase is already busy, do not send trigger
  if (globalBusy) {
    return;
  }

  // Local cooldown
  if (lastTriggerTime != 0 && now - lastTriggerTime < COOLDOWN_TIME) {
    return;
  }

  // Do not repeatedly send while same person is present
  if (localTriggered) {
    return;
  }

  if (personDetected && rangeValue > 0 && rangeValue < rangeLimit) {
    Serial.println();
    Serial.print("[MOTION] Valid detection. Direction: ");
    Serial.println(DEVICE_DIRECTION);

    // First lock both ESP boards
    globalBusy = true;
    publishLock(true);

    // Small time to deliver lock
    mqttClient.loop();
    delay(150);
    mqttClient.loop();

    // Then send actual trigger
    publishTrigger();

    lastTriggerTime = millis();
    localTriggered = true;
  }
}

// ---------------- PROCESS LD2420 LINE ----------------
void processRadarLine(String data) {
  data.trim();

  if (data == "ON") {
    personDetected = true;
  }

  else if (data == "OFF") {
    personDetected = false;
    rangeValue = 999;
    localTriggered = false;

    Serial.println("No Person");
  }

  else if (data.startsWith("Range")) {
    rangeValue = data.substring(6).toInt();

    Serial.print("Range: ");
    Serial.print(rangeValue);
    Serial.print(" / Limit: ");
    Serial.println(rangeLimit);

    if (!(personDetected && rangeValue > 0 && rangeValue < rangeLimit)) {
      localTriggered = false;
    }

    checkTrigger();
  }
}

// ---------------- MQTT CALLBACK ----------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  char message[length + 1];

  memcpy(message, payload, length);
  message[length] = '\0';

  Serial.print("MQTT Received [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  // ============================================================
  // 1) NODE LED COMMAND TOPIC
  // smart_home/staircase/node2/command
  // ============================================================
  if (String(topic) == mqtt_command_topic) {
    StaticJsonDocument<256> doc;

    DeserializationError error = deserializeJson(doc, message);

    if (error) {
      debugLog("JSON parse failed");
      return;
    }

    if (doc.containsKey("channel") && doc.containsKey("brightness")) {
      uint8_t channel = doc["channel"];
      uint8_t brightness = doc["brightness"];

      setChannel(channel, brightness);
    }

    if (doc.containsKey("channels")) {
      JsonArray ch = doc["channels"];

      if (ch.size() == 4) {
        setAllChannels(ch[0], ch[1], ch[2], ch[3]);
      }
    }

    if (doc.containsKey("command")) {
      const char* command = doc["command"];

      if (strcmp(command, "OFF") == 0) {
        setAllChannels(0, 0, 0, 0);
      }

      else if (strcmp(command, "EMERGENCY_OFF") == 0) {
        emergencyOff();
      }
    }

    if (doc.containsKey("fadeStep")) {
      fadeStep = constrain((float)doc["fadeStep"], 0.2, 20.0);
    }

    publishStatus();
    return;
  }

  // ============================================================
  // 2) RADAR RANGE CONFIG TOPIC
  // smart_home/staircase/radar/config
  // Payload: {"range":50}
  // ============================================================
  if (String(topic) == range_config_topic) {
    StaticJsonDocument<128> doc;

    DeserializationError error = deserializeJson(doc, message);

    if (error) {
      Serial.println("Invalid range JSON. Use: {\"range\":50}");
      return;
    }

    if (doc.containsKey("range")) {
      int newRange = doc["range"];

      if (newRange >= MIN_RANGE && newRange <= MAX_RANGE) {
        rangeLimit = newRange;

        Serial.print("Range updated to: ");
        Serial.println(rangeLimit);

        publishStatus();
      }
    }

    return;
  }

  // ============================================================
  // 3) SHARED LOCK TOPIC
  // smart_home/staircase/motion/lock
  // ============================================================
  if (String(topic) == lock_topic) {
    StaticJsonDocument<128> doc;

    DeserializationError error = deserializeJson(doc, message);

    if (!error && doc.containsKey("busy")) {
      globalBusy = doc["busy"];

      Serial.print("Global busy state: ");
      Serial.println(globalBusy ? "BUSY" : "FREE");

      if (globalBusy) {
        lastTriggerTime = millis();
      }
    }

    return;
  }
}

// ---------------- WIFI ----------------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  Serial.print("Connecting to WiFi");

  while (WiFi.status() != WL_CONNECTED) {
    ArduinoOTA.handle();
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi Connected");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

// ---------------- OTA ----------------
void setupOTA() {
  ArduinoOTA.setHostname(DEVICE_ID);
  ArduinoOTA.setPassword(ota_password);
  ArduinoOTA.begin();

  debugLog("OTA Ready");
}

// ---------------- MQTT CONNECT ----------------
void connectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Connecting MQTT... ");

    if (mqttClient.connect(mqtt_client_id)) {
      Serial.println("connected");

      mqttClient.subscribe(mqtt_command_topic);
      mqttClient.subscribe(range_config_topic);
      mqttClient.subscribe(lock_topic);

      Serial.print("Subscribed LED command: ");
      Serial.println(mqtt_command_topic);

      Serial.print("Subscribed radar config: ");
      Serial.println(range_config_topic);

      Serial.print("Subscribed lock: ");
      Serial.println(lock_topic);

      publishStatus();

    } else {
      Serial.print("failed, rc=");
      Serial.println(mqttClient.state());
      delay(2000);
    }
  }
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);
  radarSerial.begin(115200);

  buildMqttTopics();

  analogWriteRange(PWM_RES);
  analogWriteFreq(PWM_FREQ);

  for (int i = 0; i < NUM_CHANNELS; i++) {
    pinMode(channelPins[i], OUTPUT);
    writePwm(channelPins[i], 0);
  }

  connectWiFi();
  setupOTA();

  mqttClient.setServer(mqtt_broker, mqtt_port);
  mqttClient.setCallback(mqttCallback);

  connectMQTT();

  Serial.println();
  Serial.println("Merged Staircase Node + LD2420 Ready");
  Serial.print("Device ID: ");
  Serial.println(DEVICE_ID);
  Serial.print("Direction: ");
  Serial.println(DEVICE_DIRECTION);
  Serial.println("LD2420 TX -> D5 / GPIO14");

  debugLog("Merged Staircase Node Ready");
}

// ---------------- LOOP ----------------
void loop() {
  ArduinoOTA.handle();

  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (!mqttClient.connected()) {
    connectMQTT();
  }

  mqttClient.loop();

  // LED smooth fading
  processFading();

  // LD2420 serial reading
  while (radarSerial.available()) {
    char c = radarSerial.read();

    if (c == '\n') {
      processRadarLine(line);
      line = "";
    }
    else if (c != '\r') {
      line += c;
    }
  }

  unsigned long now = millis();

  // Clear shared lock after cooldown
  if (globalBusy && lastTriggerTime > 0 && now - lastTriggerTime >= COOLDOWN_TIME) {
    globalBusy = false;
    localTriggered = false;
    publishLock(false);

    Serial.println("Cooldown finished. Lock cleared.");
  }

  static unsigned long lastCooldownPrint = 0;

  if (globalBusy && lastTriggerTime > 0 && now - lastTriggerTime < COOLDOWN_TIME) {
    if (now - lastCooldownPrint >= 3000) {
      unsigned long remaining = (COOLDOWN_TIME - (now - lastTriggerTime)) / 1000;

      Serial.print("[GLOBAL COOLDOWN] ");
      Serial.print(remaining);
      Serial.println("s left");

      lastCooldownPrint = now;
    }
  }

  // Publish node status every second
  if (millis() - lastStatusPublish >= STATUS_INTERVAL) {
    lastStatusPublish = millis();
    publishStatus();
  }

  delay(1);
}
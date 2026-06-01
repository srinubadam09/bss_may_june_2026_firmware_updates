/*
============================================================
4-Channel Staircase Node Controller
ESP8266 + 4 MOSFETs + MQTT + OTA

Node 1 = Steps 1-4
Node 2 = Steps 5-8
Node 3 = Steps 9-12
...smart_home/staircase/node1/command
============================================================
*/

#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ---------------- PINS ----------------
#define CH1_PIN 4
#define CH2_PIN 5
#define CH3_PIN 12
#define CH4_PIN 13

const uint8_t NUM_CHANNELS = 4;
const uint8_t channelPins[NUM_CHANNELS] = {
  CH1_PIN, CH2_PIN, CH3_PIN, CH4_PIN
};

// ---------------- WIFI ----------------
const char* ssid     = "Coral_Wifi_Mesh";
const char* password = "Coral@Wifi";

// ---------------- NODE CONFIG ----------------
const char* DEVICE_TYPE = "staircase";
const char* DEVICE_ID   = "node2";   // CHANGE: node1, node2, node3...

// ---------------- OTA ----------------
const char* ota_password = "stair1234";

// ---------------- MQTT ----------------
const char* mqtt_broker = "35.154.62.193";
const int mqtt_port = 1883;

char mqtt_client_id[64];
char mqtt_command_topic[128];
char mqtt_status_topic[128];
char mqtt_debug_topic[128];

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

// ---------------- MQTT TOPICS ----------------
void buildMqttTopics() {
  snprintf(
    mqtt_client_id,
    sizeof(mqtt_client_id),
    "smart_home_%s_%s",
    DEVICE_TYPE,
    DEVICE_ID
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

// ---------------- CONTROL ----------------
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

// ---------------- MQTT CALLBACK ----------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  char message[length + 1];

  memcpy(message, payload, length);
  message[length] = '\0';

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
}

// ---------------- WIFI ----------------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    ArduinoOTA.handle();
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  debugLog("WiFi Connected");
}

// ---------------- OTA ----------------
void setupOTA() {
  ArduinoOTA.setHostname(DEVICE_ID);
  ArduinoOTA.setPassword(ota_password);
  ArduinoOTA.begin();

  debugLog("OTA Ready");
}

// ---------------- MQTT ----------------
void connectMQTT() {
  while (!mqttClient.connected()) {
    debugLog("Connecting MQTT...");

    if (mqttClient.connect(mqtt_client_id)) {
      debugLog("MQTT Connected");

      mqttClient.subscribe(mqtt_command_topic);
      publishStatus();

    } else {
      delay(2000);
    }
  }
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);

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

  debugLog("Staircase Node Ready");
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

  processFading();

  if (millis() - lastStatusPublish >= STATUS_INTERVAL) {
    lastStatusPublish = millis();
    publishStatus();
  }

  delay(1);
}
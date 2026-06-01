#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <SoftwareSerial.h>

// ---------------- LD2420 UART ----------------
// LD2420 TX -> ESP8266 D5 / GPIO14
#define LD2420_RX_PIN 14
#define LD2420_TX_PIN 16   // dummy TX, not connected

SoftwareSerial radarSerial(LD2420_RX_PIN, LD2420_TX_PIN);

// ---------------- WIFI ----------------
const char* ssid = "Coral_Wifi_Mesh";
const char* password = "Coral@Wifi";

// ---------------- MQTT ----------------
const char* mqtt_broker = "35.154.62.193";
const int mqtt_port = 1883;

const char* mqtt_topic = "smart_home/staircase/motion";

// ---------------- SENSOR ----------------
String line = "";

bool personDetected = false;
int rangeValue = 999;
int rangeLimit = 50;

// ---------------- TIMER ----------------
unsigned long lastSendTime = 0;
const unsigned long SEND_INTERVAL = 3000;   // send every 3 seconds

unsigned long motionHoldStartTime = 0;
const unsigned long MOTION_HOLD_TIME = 10000; // keep value 1 for 10 seconds

bool motionHoldActive = false;

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ---------------- WIFI CONNECT ----------------
void connectWiFi() {
  Serial.print("Connecting to WiFi");

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi connected");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

// ---------------- MQTT CONNECT ----------------
void connectMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Connecting MQTT... ");

    String clientId = "LD2420_";
    clientId += String(ESP.getChipId());

    if (mqttClient.connect(clientId.c_str())) {
      Serial.println("connected");
    } else {
      Serial.print("failed, rc=");
      Serial.println(mqttClient.state());
      delay(3000);
    }
  }
}

// ---------------- PROCESS SENSOR DATA ----------------
void processRadarLine(String data) {
  data.trim();

  if (data == "ON") {
    personDetected = true;
  }

  else if (data == "OFF") {
    personDetected = false;
    rangeValue = 999;
  }

  else if (data.startsWith("Range")) {
    rangeValue = data.substring(6).toInt();

    Serial.print("Range: ");
    Serial.print(rangeValue);
    Serial.print(" / Limit: ");
    Serial.println(rangeLimit);
  }
}

// ---------------- GET REAL MOTION STATUS ----------------
bool isMotionDetectedNow() {
  if (personDetected && rangeValue > 0 && rangeValue < rangeLimit) {
    return true;
  } else {
    return false;
  }
}

// ---------------- SEND MOTION VALUE ----------------
void sendMotionValue(int value) {
  String payload = "{\"value\":";
  payload += value;
  payload += "}";

  mqttClient.publish(mqtt_topic, payload.c_str());

  Serial.print("MQTT Sent: ");
  Serial.println(payload);
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);
  radarSerial.begin(115200);

  connectWiFi();

  mqttClient.setServer(mqtt_broker, mqtt_port);

  Serial.println("LD2420 Simple MQTT Motion Started");
}

// ---------------- LOOP ----------------
void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (!mqttClient.connected()) {
    connectMQTT();
  }

  mqttClient.loop();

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

  bool currentMotion = isMotionDetectedNow();

  // If motion detected, start/restart 10-second hold
  if (currentMotion) {
    motionHoldActive = true;
    motionHoldStartTime = now;
  }

  // Stop hold after 10 seconds
  if (motionHoldActive && now - motionHoldStartTime >= MOTION_HOLD_TIME) {
    motionHoldActive = false;
  }

  // Send MQTT every 3 seconds
  if (now - lastSendTime >= SEND_INTERVAL) {
    lastSendTime = now;

    if (motionHoldActive) {
      sendMotionValue(1);
    } else {
      sendMotionValue(0);
    }
  }
}
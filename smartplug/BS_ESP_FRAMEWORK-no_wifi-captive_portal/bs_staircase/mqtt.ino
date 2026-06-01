#include "all.h"

WiFiClient espClient;
PubSubClient mqttClient(espClient);

char mqtt_client_id[MQTT_CLIENT_ID_SIZE];
char mqtt_command_topic[MQTT_TOPIC_SIZE];
char mqtt_status_topic[MQTT_TOPIC_SIZE];
char mqtt_debug_topic[MQTT_TOPIC_SIZE];

static unsigned long lastMqttReconnectAttempt = 0;

void buildMqttTopics() {
  snprintf(
    mqtt_client_id,
    sizeof(mqtt_client_id),
    "smart_home_%s_%s",
    DEVICE_TYPE,
    MQTT_NODE_ID
  );

  snprintf(
    mqtt_command_topic,
    sizeof(mqtt_command_topic),
    "smart_home/%s/%s/command",
    DEVICE_TYPE,
    MQTT_NODE_ID
  );

  snprintf(
    mqtt_status_topic,
    sizeof(mqtt_status_topic),
    "smart_home/%s/%s/status",
    DEVICE_TYPE,
    MQTT_NODE_ID
  );

  snprintf(
    mqtt_debug_topic,
    sizeof(mqtt_debug_topic),
    "smart_home/%s/%s/debug",
    DEVICE_TYPE,
    MQTT_NODE_ID
  );
}

void debugLog(const char* msg) {
  Serial.println(msg);

  if (!mqttClient.connected()) {
    return;
  }

  StaticJsonDocument<MQTT_DEBUG_PAYLOAD_SIZE> doc;
  doc["message"] = msg;
  doc["uptime"] = millis();

  char payload[MQTT_DEBUG_PAYLOAD_SIZE];
  serializeJson(doc, payload, sizeof(payload));

  mqttClient.publish(mqtt_debug_topic, payload, false);
}

static void mqttConnect() {
  if (mqttClient.connected()) {
    return;
  }

  if (millis() - lastMqttReconnectAttempt < MQTT_RECONNECT_INTERVAL) {
    return;
  }

  lastMqttReconnectAttempt = millis();
  debugLog("Connecting MQTT...");

  if (mqttClient.connect(mqtt_client_id)) {
    debugLog("MQTT Connected");
    mqttClient.subscribe(mqtt_command_topic);
    publishStatus();
  }
}

void mqttSetup() {
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  loopRegister(mqttLoop);
}

void mqttLoop() {
  if (!wifiConnected()) {
    return;
  }

  if (!mqttClient.connected()) {
    mqttConnect();
    return;
  }

  mqttClient.loop();
}

#include "all.h"

const uint8_t channelPins[NUM_CHANNELS] = {
  CH1_PIN, CH2_PIN, CH3_PIN, CH4_PIN
};

float currentBrightness[NUM_CHANNELS] = {0, 0, 0, 0};
uint8_t targetBrightness[NUM_CHANNELS] = {0, 0, 0, 0};
float fadeStep = 1.5f;

static unsigned long lastFadeUpdate = 0;
static unsigned long lastStatusPublish = 0;

void writePwm(uint8_t pin, uint8_t duty) {
  duty = constrain(duty, 0, PWM_RES);

  if (PWM_INVERTED) {
    analogWrite(pin, PWM_RES - duty);
  } else {
    analogWrite(pin, duty);
  }
}

void publishStatus() {
  if (!mqttClient.connected()) {
    return;
  }

  StaticJsonDocument<MQTT_STATUS_PAYLOAD_SIZE> doc;
  doc["device"] = MQTT_NODE_ID;
  doc["type"] = DEVICE_TYPE;
  doc["fw"] = FW_VERSION;
  doc["fadeStep"] = fadeStep;
  doc["backendDeviceId"] = settingsGetBackendDeviceId();
  doc["apMode"] = wifiApModeActive();
  doc["elegantOta"] = otaElegantEnabled();

  JsonArray current = doc.createNestedArray("current");
  JsonArray target = doc.createNestedArray("target");

  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    current.add((int)currentBrightness[i]);
    target.add(targetBrightness[i]);
  }

  char payload[MQTT_STATUS_PAYLOAD_SIZE];
  serializeJson(doc, payload, sizeof(payload));

  mqttClient.publish(mqtt_status_topic, payload, true);
}

void setChannel(uint8_t channel, uint8_t brightness) {
  if (channel < 1 || channel > NUM_CHANNELS) {
    return;
  }

  targetBrightness[channel - 1] = constrain(brightness, 0, PWM_RES);
}

void setAllChannels(uint8_t c1, uint8_t c2, uint8_t c3, uint8_t c4) {
  targetBrightness[0] = constrain(c1, 0, PWM_RES);
  targetBrightness[1] = constrain(c2, 0, PWM_RES);
  targetBrightness[2] = constrain(c3, 0, PWM_RES);
  targetBrightness[3] = constrain(c4, 0, PWM_RES);
}

void emergencyOff() {
  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    targetBrightness[i] = 0;
    currentBrightness[i] = 0;
    writePwm(channelPins[i], 0);
  }

  publishStatus();
}

void processFading() {
  unsigned long now = millis();

  if (now - lastFadeUpdate < FADE_INTERVAL) {
    return;
  }

  lastFadeUpdate = now;

  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    if (currentBrightness[i] < targetBrightness[i]) {
      currentBrightness[i] += fadeStep;

      if (currentBrightness[i] > targetBrightness[i]) {
        currentBrightness[i] = targetBrightness[i];
      }
    } else if (currentBrightness[i] > targetBrightness[i]) {
      currentBrightness[i] -= fadeStep;

      if (currentBrightness[i] < targetBrightness[i]) {
        currentBrightness[i] = targetBrightness[i];
      }
    } else {
      continue;
    }

    writePwm(channelPins[i], (uint8_t)currentBrightness[i]);
  }
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, mqtt_command_topic) != 0) {
    return;
  }

  char message[MQTT_MESSAGE_BUFFER_SIZE];
  unsigned int copyLength = length < sizeof(message) - 1 ? length : sizeof(message) - 1;

  memcpy(message, payload, copyLength);
  message[copyLength] = '\0';

  StaticJsonDocument<MQTT_STATUS_PAYLOAD_SIZE> doc;
  DeserializationError error = deserializeJson(doc, message);

  if (error) {
    debugLog("JSON parse failed");
    return;
  }

  if (doc.containsKey("channel") && doc.containsKey("brightness")) {
    setChannel(doc["channel"], doc["brightness"]);
  }

  if (doc.containsKey("channels")) {
    JsonArray channels = doc["channels"].as<JsonArray>();

    if (channels.size() == NUM_CHANNELS) {
      setAllChannels(channels[0], channels[1], channels[2], channels[3]);
    }
  }

  const char* command = nullptr;
  if (doc.containsKey("command")) {
    command = doc["command"];
  } else if (doc.containsKey("action")) {
    command = doc["action"];
  }

  if (command != nullptr) {
    if (strcmp(command, "OFF") == 0) {
      setAllChannels(0, 0, 0, 0);
    } else if (strcmp(command, "EMERGENCY_OFF") == 0) {
      emergencyOff();
      return;
    } else if (
      strcmp(command, "factoryset") == 0 ||
      strcmp(command, "FACTORYSET") == 0 ||
      strcmp(command, "factoryreset") == 0 ||
      strcmp(command, "FACTORYRESET") == 0
    ) {
      debugLog("Factory config mode requested");
      wifiEnterFactoryConfigMode(true);
      return;
    } else if (
      strcmp(command, "enableota") == 0 ||
      strcmp(command, "ENABLEOTA") == 0 ||
      strcmp(command, "enable_eota") == 0 ||
      strcmp(command, "ENABLE_EOTA") == 0
    ) {
      otaSetElegantEnabled(true);
      return;
    } else if (
      strcmp(command, "disableota") == 0 ||
      strcmp(command, "DISABLEOTA") == 0 ||
      strcmp(command, "disable_eota") == 0 ||
      strcmp(command, "DISABLE_EOTA") == 0
    ) {
      otaSetElegantEnabled(false);
      return;
    }
  }

  if (doc.containsKey("fadeStep")) {
    fadeStep = constrain(doc["fadeStep"].as<float>(), 0.2f, 20.0f);
  }

  publishStatus();
}

void staircaseSetup() {
  analogWriteRange(PWM_RES);
  analogWriteFreq(PWM_FREQ);

  for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
    pinMode(channelPins[i], OUTPUT);
    writePwm(channelPins[i], 0);
  }

  loopRegister(staircaseLoop);
}

void staircaseLoop() {
  processFading();

  if (millis() - lastStatusPublish >= STATUS_INTERVAL) {
    lastStatusPublish = millis();
    publishStatus();
  }
}

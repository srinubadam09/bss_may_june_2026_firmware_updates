#include "all.h"

extern AsyncMqttClient mqttClient;

const uint8_t NUM_CHANNELS = 4;
const uint8_t staircaseChannelPins[NUM_CHANNELS] = {
    STAIRCASE_CH1_PIN,
    STAIRCASE_CH2_PIN,
    STAIRCASE_CH3_PIN,
    STAIRCASE_CH4_PIN
};

const uint16_t PWM_RES = 255;
const uint16_t PWM_FREQ = 1000;
const bool PWM_INVERTED = STAIRCASE_PWM_INVERTED;

float currentBrightness[NUM_CHANNELS] = {0, 0, 0, 0};
uint8_t targetBrightness[NUM_CHANNELS] = {0, 0, 0, 0};

const unsigned long FADE_INTERVAL = 5;
const unsigned long STATUS_INTERVAL = 1000;

float fadeStep = 1.5;
unsigned long lastFadeUpdate = 0;
unsigned long lastStatusPublish = 0;

String staircaseDeviceId() {
    String deviceId = getSetting(SETTING_DEVICE_ID, HOSTNAME);
    return deviceId.length() ? deviceId : String(HOSTNAME);
}

void staircaseBuildTopic(char* topic, size_t size, const char* suffix) {
    String deviceId = staircaseDeviceId();
    snprintf(topic, size, "smart_home/staircase/%s/%s", deviceId.c_str(), suffix);
}

void writePwm(uint8_t pin, uint8_t duty) {
    duty = constrain(duty, 0, PWM_RES);
    analogWrite(pin, PWM_INVERTED ? (PWM_RES - duty) : duty);
}

void staircaseDebugLog(const char* msg) {
    Serial.println(msg);

    if (!mqttConnected()) return;

    StaticJsonDocument<160> doc;
    doc["message"] = msg;
    doc["uptime"] = millis();

    char payload[160];
    serializeJson(doc, payload, sizeof(payload));

    char topic[96];
    staircaseBuildTopic(topic, sizeof(topic), "debug");
    mqttClient.publish(topic, 0, false, payload);
}

void publishStatus() {
    if (!mqttConnected()) return;

    StaticJsonDocument<256> doc;
    doc["device"] = staircaseDeviceId();

    JsonArray current = doc.createNestedArray("current");
    JsonArray target = doc.createNestedArray("target");

    for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
        current.add((int) currentBrightness[i]);
        target.add(targetBrightness[i]);
    }

    char payload[256];
    serializeJson(doc, payload, sizeof(payload));

    char topic[96];
    staircaseBuildTopic(topic, sizeof(topic), "status");
    mqttClient.publish(topic, 0, true, payload);
}

void setChannel(uint8_t channel, uint8_t brightness) {
    if (channel < 1 || channel > NUM_CHANNELS) return;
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
        writePwm(staircaseChannelPins[i], 0);
    }
}

void processFading() {
    unsigned long now = millis();
    if (now - lastFadeUpdate < FADE_INTERVAL) return;

    lastFadeUpdate = now;

    for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
        if (currentBrightness[i] < targetBrightness[i]) {
            currentBrightness[i] += fadeStep;
            if (currentBrightness[i] > targetBrightness[i]) {
                currentBrightness[i] = targetBrightness[i];
            }
            writePwm(staircaseChannelPins[i], (uint8_t) currentBrightness[i]);
        } else if (currentBrightness[i] > targetBrightness[i]) {
            currentBrightness[i] -= fadeStep;
            if (currentBrightness[i] < targetBrightness[i]) {
                currentBrightness[i] = targetBrightness[i];
            }
            writePwm(staircaseChannelPins[i], (uint8_t) currentBrightness[i]);
        }
    }
}

void lightMqttCallback(uint8_t event, const char* topic, const char* payload, unsigned int length) {
    (void) length;

    char commandTopic[96];
    staircaseBuildTopic(commandTopic, sizeof(commandTopic), "command");

    if (event == MQTT_EVENT_CONNECT) {
        mqtt_subscribe(commandTopic);
        publishStatus();
        staircaseDebugLog("Staircase light ready");
        return;
    }

    if (event != MQTT_EVENT_MESSAGE || strcmp(commandTopic, topic) != 0) {
        return;
    }

    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, payload);
    if (error) {
        staircaseDebugLog("JSON parse failed");
        return;
    }

    if (doc.containsKey("channel") && doc.containsKey("brightness")) {
        setChannel(doc["channel"].as<uint8_t>(), doc["brightness"].as<uint8_t>());
    }

    if (doc.containsKey("channels")) {
        JsonArray channels = doc["channels"].as<JsonArray>();
        if (channels.size() == NUM_CHANNELS) {
            setAllChannels(
                channels[0].as<uint8_t>(),
                channels[1].as<uint8_t>(),
                channels[2].as<uint8_t>(),
                channels[3].as<uint8_t>()
            );
        }
    }

    if (doc.containsKey("command")) {
        const char* command = doc["command"];
        if (strcmp(command, "OFF") == 0) {
            setAllChannels(0, 0, 0, 0);
        } else if (strcmp(command, "EMERGENCY_OFF") == 0) {
            emergencyOff();
        }
    }

    if (doc.containsKey("fadeStep")) {
        fadeStep = constrain(doc["fadeStep"].as<float>(), 0.2f, 20.0f);
    }

    publishStatus();
}

void lightSetup() {
    analogWriteRange(PWM_RES);
    analogWriteFreq(PWM_FREQ);

    for (uint8_t i = 0; i < NUM_CHANNELS; i++) {
        pinMode(staircaseChannelPins[i], OUTPUT);
        writePwm(staircaseChannelPins[i], 0);
    }

    mqttRegisterCallback(lightMqttCallback);
    loopRegister(lightLoop);
}

void lightLoop() {
    processFading();

    if (millis() - lastStatusPublish >= STATUS_INTERVAL) {
        lastStatusPublish = millis();
        publishStatus();
    }
}

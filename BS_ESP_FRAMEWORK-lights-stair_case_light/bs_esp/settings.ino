#include "all.h"
#include "Embedis.h"
#include "EEPROM_Rotate.h"
#include <ArduinoJson.h>

Embedis embedis(Serial);

bool _settings_save = false;
bool _sentInfoOnBoot = false;

template <typename T> String getSetting(const String& key, T defaultValue) {
    String value;
    if (!Embedis::get(key, value)) value = String(defaultValue);
    return value;
}

String getSetting(const String& key) {
    return getSetting(key, "");
}

bool hasSetting(const String& key) {
    return getSetting(key).length() != 0;
}

template <typename T> bool setSetting(const String& key, T value) {
    return Embedis::set(key, String(value));
}

bool delSetting(const String& key) {
    return Embedis::del(key);
}

bool delSetting(const String& key, unsigned int index) {
    return delSetting(key + String(index));
}

unsigned long getUptime() {
    static unsigned long lastUptime = 0;
    static unsigned char uptimeOverflows = 0;

    if (millis() < lastUptime) ++uptimeOverflows;
    lastUptime = millis();

    return uptimeOverflows * (UPTIME_OVERFLOW / 1000) + (lastUptime / 1000);
}

void getInfo(JsonDocument& root) {
    root["app"] = APP_NAME;
    root["version"] = APP_VERSION;
    root["buildDate"] = __DATE__;
    root["buildTime"] = __TIME__;
    root["mac"] = WiFi.macAddress();
    root["device"] = String(HOSTNAME);
    root["hostname"] = getSetting("hostname", HOSTNAME);
    root["network"] = getNetwork();
    root["deviceip"] = getIP();
    root["heap"] = ESP.getFreeHeap();
    root["uptime"] = getUptime();
    root["rssi"] = WiFi.RSSI();
    root["distance"] = wifiDistance(WiFi.RSSI());
    root["mqttStatus"] = mqttConnected();
}

bool sendInfo() {
    if (!mqttConnected()) return false;

    DynamicJsonDocument root(256);
    getInfo(root);

    String json;
    serializeJson(root, json);

    char topic[64];
    String deviceId = getSetting(SETTING_DEVICE_ID, HOSTNAME);
    snprintf(topic, sizeof(topic), "%s/%s/info/status", MQTT_DEVICE_AS, deviceId.c_str());

    return mqtt_publish(topic, json.c_str());
}

void mqttCallbackConfig(uint8_t event, const char* topic, const char* payload, unsigned int length) {
    (void) payload;
    (void) length;

    char subscriptionTopic[64];
    String deviceId = getSetting(SETTING_DEVICE_ID, HOSTNAME);
    snprintf(subscriptionTopic, sizeof(subscriptionTopic), "%s/%s/info/command", MQTT_DEVICE_AS, deviceId.c_str());

    if (event == MQTT_EVENT_CONNECT) {
        mqtt_subscribe(subscriptionTopic);
        return;
    }

    if (event == MQTT_EVENT_MESSAGE && strcmp(subscriptionTopic, topic) == 0) {
        _sentInfoOnBoot = false;
    }
}

void saveSettings(bool force) {
    _settings_save = true;
    if (force) EEPROMr.commit();
}

void settingsSetup() {
    EEPROMr.begin(SPI_FLASH_SEC_SIZE);

    Embedis::dictionary(
        F("EEPROM"),
        SPI_FLASH_SEC_SIZE,
        [](size_t pos) -> char { return EEPROMr.read(pos); },
        [](size_t pos, char value) { EEPROMr.write(pos, value); },
#if AUTO_SAVE
        []() { _settings_save = true; }
#else
        []() {}
#endif
    );

    mqttRegisterCallback(mqttCallbackConfig);
    loopRegister(settingsLoop);
}

void settingsLoop() {
    if (_settings_save && EEPROMr.commit()) {
        _settings_save = false;
    }

    if (!_sentInfoOnBoot && sendInfo()) {
        _sentInfoOnBoot = true;
    }
}

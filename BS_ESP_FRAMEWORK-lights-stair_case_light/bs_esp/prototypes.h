template <typename T> bool setSetting(const String& key, T value);
template <typename T> String getSetting(const String& key, T defaultValue);
void saveSettings(bool force);
bool hasSetting(const String& key);
bool delSetting(const String& key);
bool delSetting(const String& key, unsigned int index);

typedef std::function<void(uint8_t, const char*, const char*, unsigned int)> mqtt_callback_f;
bool mqttConnected();
bool mqtt_publish(const char* topic, const char* payload);
void mqttRegisterCallback(mqtt_callback_f callback);
void mqtt_subscribe(const char* topic);
void mqtt2Setup();

#include "JustWifi.h"
typedef std::function<void(justwifi_messages_t code, char* parameter)> wifi_callback_f;
void wifiRegister(wifi_callback_f callback);
bool wifiConnected();
String getIP();
String getNetwork();
double wifiDistance(int rssi);
bool _is_wifiAPMode();
void wifi2Setup();

void eepromSetup();
void settingsSetup();
void httpSetup();
void httpClientSetup();
void OTA_Setup();
void OTA_Handle();
void lightSetup();
void lightLoop();
void loopRegister(void (*callback)());

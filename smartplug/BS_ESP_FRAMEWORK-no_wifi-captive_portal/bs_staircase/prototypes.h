#ifndef BS_STAIRCASE_PROTOTYPES_H
#define BS_STAIRCASE_PROTOTYPES_H

extern WiFiClient espClient;
extern PubSubClient mqttClient;
extern ESP8266WebServer httpServer;

extern char mqtt_client_id[MQTT_CLIENT_ID_SIZE];
extern char mqtt_command_topic[MQTT_TOPIC_SIZE];
extern char mqtt_status_topic[MQTT_TOPIC_SIZE];
extern char mqtt_debug_topic[MQTT_TOPIC_SIZE];

extern const uint8_t channelPins[NUM_CHANNELS];
extern float currentBrightness[NUM_CHANNELS];
extern uint8_t targetBrightness[NUM_CHANNELS];
extern float fadeStep;

void loopRegister(void (*callback)());

void buildMqttTopics();
void debugLog(const char* msg);

bool wifiConnected();
bool wifiApModeActive();
void wifiSetup();
void wifiLoop();
void wifiStartConfigPortal();
void wifiStopConfigPortal();
void wifiEnterFactoryConfigMode(bool clearWifi);

void otaSetup();
void otaLoop();
void otaSetElegantEnabled(bool enabled);
bool otaElegantEnabled();

void mqttSetup();
void mqttLoop();
void mqttCallback(char* topic, byte* payload, unsigned int length);

void staircaseSetup();
void staircaseLoop();
void publishStatus();
void processFading();
void writePwm(uint8_t pin, uint8_t duty);
void setChannel(uint8_t channel, uint8_t brightness);
void setAllChannels(uint8_t c1, uint8_t c2, uint8_t c3, uint8_t c4);
void emergencyOff();

void settingsSetup();
String settingsGetWifiSsid();
String settingsGetWifiPassword();
bool settingsHasWifiCredentials();
bool settingsShouldFetchDeviceId();
void settingsMarkFetchDeviceId(bool pending);
String settingsGetBackendDeviceId();
String settingsGetApName();
void settingsSetWifiCredentials(const String& ssid, const String& password);
void settingsSetBackendDeviceId(const String& deviceId);
void settingsEnterFactoryMode(bool clearWifi);
bool settingsIsFactoryMode();
bool settingsIsElegantOtaEnabled();
void settingsSetElegantOtaEnabled(bool enabled);

void httpSetup();
void httpLoop();
void httpClientSetup();
void httpClientLoop();

#endif

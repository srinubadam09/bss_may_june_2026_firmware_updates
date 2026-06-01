/*
============================================================
RGBW Smart Light Controller
ESP8266 + MQTT + OTA + BH1750 Lux Sensor
FULLY FIXED + INTEGRATED VERSION
============================================================

MQTT TOPICS
============================================================

COMMAND:
smart_home/rgbw/rgbw2/command

STATUS:
smart_home/rgbw/rgbw2/status

DEBUG:
smart_home/rgbw/rgbw2/debug

LUX SENSOR:
smart_home/rgbw/rgbw2/sensor/lux

============================================================
MQTT COMMANDS
============================================================

TURN ON:
{
  "state":"ON"
}

TURN OFF:
{
  "state":"OFF"
}

SET BRIGHTNESS:
{
  "brightness":180
}

SET RGBW COLOR:
{
  "color":[255,120,0,0]
}

RAINBOW EFFECT:
{
  "effect":"rainbow"
}

AUTO LUX MODE:
{
  "effect":"auto"
}

POLICE EFFECT:
{
  "effect":"police"
}

============================================================
LUX SENSOR MQTT OUTPUT
============================================================

TOPIC:
smart_home/rgbw/rgbw1/sensor/lux

PAYLOAD:
{
  "value":77
}

============================================================
*/

#include <ESP8266WiFi.h>
#include <ArduinoOTA.h>
#include <Wire.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <EEPROM.h>
#include <math.h>
#include <stdarg.h>

// ─────────────────────────────────────────────
// PIN DEFINITIONS
// ─────────────────────────────────────────────
#define RED_PIN        4
#define GREEN_PIN      5
#define BLUE_PIN       12
#define WHITE_PIN      13

#define I2C_SDA_PIN    14
#define I2C_SCL_PIN    2

// ─────────────────────────────────────────────
// WIFI
// ─────────────────────────────────────────────
const char* ssid     = "Coral_Wifi_Mesh";
const char* password = "Coral@Wifi";

// ─────────────────────────────────────────────
// OTA
// ─────────────────────────────────────────────
const char* ota_hostname = "rgbw2";
const char* ota_password = "rgbw1234";

// ─────────────────────────────────────────────
// MQTT
// ─────────────────────────────────────────────
const char* mqtt_broker = "35.154.62.193";
const int mqtt_port = 1883;

const char* DEVICE_TYPE = "rgbw";
const char* DEVICE_ID   = "rgbw2";

char mqtt_client_id[64];

char mqtt_command_topic[128];
char mqtt_status_topic[128];
char mqtt_log_topic[128];
char mqtt_lux_topic[128];

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ─────────────────────────────────────────────
// BUILD MQTT TOPICS
// ─────────────────────────────────────────────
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
        mqtt_log_topic,
        sizeof(mqtt_log_topic),
        "smart_home/%s/%s/debug",
        DEVICE_TYPE,
        DEVICE_ID
    );

    snprintf(
        mqtt_lux_topic,
        sizeof(mqtt_lux_topic),
        "smart_home/%s/%s/sensor/lux",
        DEVICE_TYPE,
        DEVICE_ID
    );
}

// ─────────────────────────────────────────────
// DEBUG LOGGER
// ─────────────────────────────────────────────
void debugLog(const char* format, ...) {

    char message[180];

    va_list args;

    va_start(args, format);

    vsnprintf(message, sizeof(message), format, args);

    va_end(args);

    Serial.println(message);

    if (!mqttClient.connected())
        return;

    StaticJsonDocument<256> doc;

    doc["message"]  = message;
    doc["uptime"]   = millis();
    doc["freeHeap"] = ESP.getFreeHeap();

    char payload[256];

    serializeJson(doc, payload);

    mqttClient.publish(
        mqtt_log_topic,
        payload,
        false
    );
}

// ─────────────────────────────────────────────
// PWM
// ─────────────────────────────────────────────
const uint16_t PWM_RES  = 255;
const uint16_t PWM_FREQ = 1000;

uint8_t redDuty   = 0;
uint8_t greenDuty = 0;
uint8_t blueDuty  = 0;
uint8_t whiteDuty = 0;

// ─────────────────────────────────────────────
// LIGHT STATE
// ─────────────────────────────────────────────
uint8_t brightness       = 255;
uint8_t targetBrightness = 255;

float currentBrightness = 0;

uint8_t colorComponents[4] = {255,255,255,0};
uint8_t targetColors[4]    = {255,255,255,0};

float currentColors[4] = {255,255,255,0};

bool isOn = false;

// ─────────────────────────────────────────────
// EFFECTS
// ─────────────────────────────────────────────
enum EffectMode {

    EFFECT_SOLID,
    EFFECT_PULSE,
    EFFECT_RAINBOW,
    EFFECT_BREATHE,
    EFFECT_COLOR_WIPE,
    EFFECT_SPARKLE,
    EFFECT_FIRE,
    EFFECT_POLICE,
    EFFECT_AUTO
};

EffectMode currentEffect = EFFECT_SOLID;

const unsigned long EFFECT_INTERVAL = 25;

unsigned long lastEffectUpdate = 0;

uint16_t effectStep = 0;

// ─────────────────────────────────────────────
// BH1750
// ─────────────────────────────────────────────
const uint8_t BH1750_PRIMARY_ADDRESS   = 0x23;
const uint8_t BH1750_SECONDARY_ADDRESS = 0x5C;

bool bh1750Ready = false;

uint8_t bh1750Address = BH1750_PRIMARY_ADDRESS;

float currentLux = 0;

const unsigned long LUX_READ_INTERVAL = 1000;

unsigned long lastLuxRead = 0;

const float AUTO_MIN_LUX = 5.0f;
const float AUTO_MAX_LUX = 450.0f;

const uint8_t AUTO_MIN_BRIGHTNESS = 35;
const uint8_t AUTO_MAX_BRIGHTNESS = 255;

uint8_t autoBrightness = 255;

// ─────────────────────────────────────────────
// HEARTBEAT
// ─────────────────────────────────────────────
const unsigned long DEBUG_HEARTBEAT_INTERVAL = 10000;

unsigned long lastDebugHeartbeat = 0;

// ─────────────────────────────────────────────
// TRANSITIONS
// ─────────────────────────────────────────────
const float TRANSITION_SPEED = 0.05f;

const unsigned long TRANSITION_INTERVAL = 20;

unsigned long lastTransitionUpdate = 0;

// ─────────────────────────────────────────────
// EEPROM
// ─────────────────────────────────────────────
#define EEPROM_SIZE 128
#define EEPROM_MAGIC_NUMBER 0xAB

const unsigned long EEPROM_SAVE_DELAY = 1500;

bool savePending = false;

unsigned long lastStateChange = 0;

struct LightState {

    uint8_t magic;
    uint8_t brightness;
    uint8_t colorComponents[4];
    bool isOn;
};

// ─────────────────────────────────────────────
// FORWARD DECLARATIONS
// ─────────────────────────────────────────────
void publishLightState();
void scheduleLightStateSave();

// ─────────────────────────────────────────────
// PWM WRITE
// ─────────────────────────────────────────────
void writePwm(uint8_t pin, uint8_t duty) {

    analogWrite(pin, PWM_RES - duty);
}

// ─────────────────────────────────────────────
// RGBW OUTPUT
// ─────────────────────────────────────────────
void writeRgbw(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t w,
    uint8_t level
) {

    if (!isOn) {

        writePwm(RED_PIN, 0);
        writePwm(GREEN_PIN, 0);
        writePwm(BLUE_PIN, 0);
        writePwm(WHITE_PIN, 0);

        return;
    }

    float scale = level / 255.0f;

    writePwm(RED_PIN,   r * scale);
    writePwm(GREEN_PIN, g * scale);
    writePwm(BLUE_PIN,  b * scale);
    writePwm(WHITE_PIN, w * scale);
}

// ─────────────────────────────────────────────
// COLOR WHEEL
// ─────────────────────────────────────────────
void colorWheel(
    uint8_t position,
    uint8_t &r,
    uint8_t &g,
    uint8_t &b
) {

    position = 255 - position;

    if (position < 85) {

        r = 255 - position * 3;
        g = 0;
        b = position * 3;

    } else if (position < 170) {

        position -= 85;

        r = 0;
        g = position * 3;
        b = 255 - position * 3;

    } else {

        position -= 170;

        r = position * 3;
        g = 255 - position * 3;
        b = 0;
    }
}

// ─────────────────────────────────────────────
// BH1750 SETUP
// ─────────────────────────────────────────────
bool setupBH1750() {

    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

    Wire.setClock(100000);

    Wire.beginTransmission(BH1750_PRIMARY_ADDRESS);

    if (Wire.endTransmission() == 0) {

        bh1750Address = BH1750_PRIMARY_ADDRESS;

    } else {

        Wire.beginTransmission(BH1750_SECONDARY_ADDRESS);

        if (Wire.endTransmission() == 0) {

            bh1750Address = BH1750_SECONDARY_ADDRESS;

        } else {

            debugLog("BH1750 not found");

            return false;
        }
    }

    Wire.beginTransmission(bh1750Address);
    Wire.write(0x01);

    if (Wire.endTransmission() != 0) {

        debugLog("BH1750 power on failed");

        return false;
    }

    delay(10);

    Wire.beginTransmission(bh1750Address);
    Wire.write(0x10);

    if (Wire.endTransmission() != 0) {

        debugLog("BH1750 measurement mode failed");

        return false;
    }

    debugLog("BH1750 Ready");

    return true;
}

// ─────────────────────────────────────────────
// READ LUX
// ─────────────────────────────────────────────
bool readLux(float &lux) {

    if (!bh1750Ready)
        return false;

    Wire.requestFrom(bh1750Address, (uint8_t)2);

    if (Wire.available() < 2)
        return false;

    uint16_t raw = Wire.read();

    raw <<= 8;

    raw |= Wire.read();

    lux = raw / 1.2f;

    return true;
}

// ─────────────────────────────────────────────
// PUBLISH LUX
// { "value":77 }
// ─────────────────────────────────────────────
void publishLuxSensor(float lux) {

    if (!mqttClient.connected())
        return;

    StaticJsonDocument<64> doc;

    doc["value"] = (int)lux;

    char payload[64];

    serializeJson(doc, payload);

    mqttClient.publish(
        mqtt_lux_topic,
        payload,
        true
    );
}

// ─────────────────────────────────────────────
// AUTO BRIGHTNESS
// ─────────────────────────────────────────────
uint8_t brightnessFromLux(float lux) {

    if (lux <= AUTO_MIN_LUX)
        return AUTO_MAX_BRIGHTNESS;

    if (lux >= AUTO_MAX_LUX)
        return AUTO_MIN_BRIGHTNESS;

    float range = AUTO_MAX_LUX - AUTO_MIN_LUX;

    float position =
        (lux - AUTO_MIN_LUX) / range;

    return (uint8_t)(
        AUTO_MAX_BRIGHTNESS -
        position *
        (AUTO_MAX_BRIGHTNESS -
         AUTO_MIN_BRIGHTNESS)
    );
}

void updateAutoBrightness() {

    unsigned long now = millis();

    if (now - lastLuxRead < LUX_READ_INTERVAL)
        return;

    lastLuxRead = now;

    float lux;

    if (readLux(lux)) {

        currentLux = lux;

        publishLuxSensor(currentLux);

        if (currentEffect == EFFECT_AUTO) {

            autoBrightness =
                brightnessFromLux(lux);

            targetBrightness =
                autoBrightness;
        }

        publishLightState();

    } else {

        debugLog("BH1750 read failed");
    }
}

// ─────────────────────────────────────────────
// EFFECT NAME
// ─────────────────────────────────────────────
const char* getEffectName() {

    switch (currentEffect) {

        case EFFECT_PULSE:
            return "pulse";

        case EFFECT_RAINBOW:
            return "rainbow";

        case EFFECT_BREATHE:
            return "breathe";

        case EFFECT_COLOR_WIPE:
            return "color_wipe";

        case EFFECT_SPARKLE:
            return "sparkle";

        case EFFECT_FIRE:
            return "fire";

        case EFFECT_POLICE:
            return "police";

        case EFFECT_AUTO:
            return "auto";

        default:
            return "solid";
    }
}

// ─────────────────────────────────────────────
// SET EFFECT
// ─────────────────────────────────────────────
bool setEffectByName(const char* effectName) {

    if (strcmp(effectName, "solid") == 0)
        currentEffect = EFFECT_SOLID;

    else if (strcmp(effectName, "pulse") == 0)
        currentEffect = EFFECT_PULSE;

    else if (strcmp(effectName, "rainbow") == 0)
        currentEffect = EFFECT_RAINBOW;

    else if (strcmp(effectName, "breathe") == 0)
        currentEffect = EFFECT_BREATHE;

    else if (strcmp(effectName, "color_wipe") == 0)
        currentEffect = EFFECT_COLOR_WIPE;

    else if (strcmp(effectName, "sparkle") == 0)
        currentEffect = EFFECT_SPARKLE;

    else if (strcmp(effectName, "fire") == 0)
        currentEffect = EFFECT_FIRE;

    else if (strcmp(effectName, "police") == 0)
        currentEffect = EFFECT_POLICE;

    else if (strcmp(effectName, "auto") == 0)
        currentEffect = EFFECT_AUTO;

    else
        return false;

    effectStep = 0;

    lastEffectUpdate = 0;

    isOn = true;

    debugLog(
        "Effect: %s",
        getEffectName()
    );

    return true;
}

// ─────────────────────────────────────────────
// EEPROM SAVE
// ─────────────────────────────────────────────
void saveLightState() {

    LightState state;

    state.magic = EEPROM_MAGIC_NUMBER;
    state.brightness = brightness;
    state.isOn = isOn;

    memcpy(
        state.colorComponents,
        colorComponents,
        sizeof(colorComponents)
    );

    EEPROM.put(0, state);

    EEPROM.commit();
}

void scheduleLightStateSave() {

    savePending = true;

    lastStateChange = millis();
}

void processPendingSave() {

    if (
        savePending &&
        millis() - lastStateChange >= EEPROM_SAVE_DELAY
    ) {

        savePending = false;

        saveLightState();
    }
}

// ─────────────────────────────────────────────
// LOAD STATE
// ─────────────────────────────────────────────
void loadLightState() {

    LightState state;

    EEPROM.get(0, state);

    if (state.magic == EEPROM_MAGIC_NUMBER) {

        brightness = state.brightness;
        isOn = state.isOn;

        memcpy(
            colorComponents,
            state.colorComponents,
            sizeof(colorComponents)
        );

        targetBrightness = brightness;

        for (int i = 0; i < 4; i++) {

            targetColors[i]  = colorComponents[i];
            currentColors[i] = colorComponents[i];
        }

        currentBrightness = brightness;
    }
}

// ─────────────────────────────────────────────
// UPDATE COLORS
// ─────────────────────────────────────────────
void updateColors() {

    unsigned long now = millis();

    if (
        now - lastTransitionUpdate <
        TRANSITION_INTERVAL
    )
        return;

    lastTransitionUpdate = now;

    if (
        fabs(currentBrightness -
             targetBrightness) > 1.0f
    ) {

        float diff =
            targetBrightness -
            currentBrightness;

        currentBrightness +=
            diff * TRANSITION_SPEED;

    } else {

        currentBrightness =
            targetBrightness;
    }

    for (int i = 0; i < 4; i++) {

        float diff =
            targetColors[i] -
            currentColors[i];

        if (fabs(diff) > 0.5f) {

            currentColors[i] +=
                diff * TRANSITION_SPEED;

        } else {

            currentColors[i] =
                targetColors[i];
        }
    }

    float scale =
        currentBrightness / 255.0f;

    redDuty   = currentColors[0] * scale;
    greenDuty = currentColors[1] * scale;
    blueDuty  = currentColors[2] * scale;
    whiteDuty = currentColors[3] * scale;

    writePwm(RED_PIN, redDuty);
    writePwm(GREEN_PIN, greenDuty);
    writePwm(BLUE_PIN, blueDuty);
    writePwm(WHITE_PIN, whiteDuty);
}

// ─────────────────────────────────────────────
// UPDATE EFFECT
// ─────────────────────────────────────────────
void updateEffect() {

    updateAutoBrightness();

    if (currentEffect == EFFECT_SOLID ||
        currentEffect == EFFECT_AUTO) {

        updateColors();

        return;
    }

    unsigned long now = millis();

    if (now - lastEffectUpdate <
        EFFECT_INTERVAL)
        return;

    lastEffectUpdate = now;

    effectStep++;

    uint8_t r = colorComponents[0];
    uint8_t g = colorComponents[1];
    uint8_t b = colorComponents[2];
    uint8_t w = colorComponents[3];

    uint8_t level = brightness;

    switch (currentEffect) {

        case EFFECT_RAINBOW:

            colorWheel(
                effectStep & 255,
                r,g,b
            );

            break;

        case EFFECT_POLICE:

            if ((effectStep / 10) % 2 == 0) {

                r = 255;
                g = 0;
                b = 0;

            } else {

                r = 0;
                g = 0;
                b = 255;
            }

            break;

        default:
            break;
    }

    writeRgbw(r,g,b,w,level);
}

// ─────────────────────────────────────────────
// LIGHT CONTROL
// ─────────────────────────────────────────────
void setLightState(bool state) {

    isOn = state;

    if (state) {

        targetBrightness = brightness;

        for (int i = 0; i < 4; i++) {

            targetColors[i] =
                colorComponents[i];
        }

    } else {

        targetBrightness = 0;

        for (int i = 0; i < 4; i++) {

            targetColors[i] = 0;
        }
    }

    scheduleLightStateSave();
}

void setBrightness(uint8_t value) {

    brightness = value;

    targetBrightness = brightness;

    scheduleLightStateSave();
}

void setColor(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t w
) {

    currentEffect = EFFECT_SOLID;

    colorComponents[0] = r;
    colorComponents[1] = g;
    colorComponents[2] = b;
    colorComponents[3] = w;

    for (int i = 0; i < 4; i++) {

        targetColors[i] =
            colorComponents[i];
    }

    scheduleLightStateSave();
}

// ─────────────────────────────────────────────
// PUBLISH STATE
// ─────────────────────────────────────────────
void publishLightState() {

    if (!mqttClient.connected())
        return;

    StaticJsonDocument<256> doc;

    doc["state"] =
        isOn ? "ON" : "OFF";

    doc["brightness"] =
        currentEffect == EFFECT_AUTO ?
        autoBrightness :
        brightness;

    doc["effect"] =
        getEffectName();

    doc["lux"] =
        (int)currentLux;

    JsonArray color =
        doc.createNestedArray("color");

    color.add(colorComponents[0]);
    color.add(colorComponents[1]);
    color.add(colorComponents[2]);
    color.add(colorComponents[3]);

    char payload[256];

    serializeJson(doc, payload);

    mqttClient.publish(
        mqtt_status_topic,
        payload,
        true
    );
}

// ─────────────────────────────────────────────
// MQTT CALLBACK
// ─────────────────────────────────────────────
void mqttCallback(
    char* topic,
    byte* payload,
    unsigned int length
) {

    char message[length + 1];

    memcpy(message, payload, length);

    message[length] = '\0';

    StaticJsonDocument<256> doc;

    DeserializationError error =
        deserializeJson(doc, message);

    if (error) {

        debugLog("JSON parse failed");

        return;
    }

    if (doc.containsKey("state")) {

        const char* state =
            doc["state"];

        if (strcmp(state, "ON") == 0)
            setLightState(true);

        else if (strcmp(state, "OFF") == 0)
            setLightState(false);
    }

    if (doc.containsKey("brightness")) {

        setBrightness(
            doc["brightness"]
        );
    }

    if (doc.containsKey("color")) {

        JsonArray c = doc["color"];

        if (c.size() == 4) {

            setColor(
                c[0],
                c[1],
                c[2],
                c[3]
            );
        }
    }

    if (doc.containsKey("effect")) {

        setEffectByName(
            doc["effect"]
        );
    }

    publishLightState();
}

// ─────────────────────────────────────────────
// HEARTBEAT
// ─────────────────────────────────────────────
void publishDebugHeartbeat() {

    if (!mqttClient.connected())
        return;

    unsigned long now = millis();

    if (
        now - lastDebugHeartbeat <
        DEBUG_HEARTBEAT_INTERVAL
    )
        return;

    lastDebugHeartbeat = now;

    debugLog(
        "RSSI:%d Heap:%u Effect:%s",
        WiFi.RSSI(),
        ESP.getFreeHeap(),
        getEffectName()
    );
}

// ─────────────────────────────────────────────
// WIFI
// ─────────────────────────────────────────────
void connectToWiFi() {

    WiFi.mode(WIFI_STA);

    WiFi.begin(ssid, password);

    while (WiFi.status() != WL_CONNECTED) {

        delay(500);

        Serial.print(".");
    }

    debugLog(
        "WiFi Connected IP:%s",
        WiFi.localIP().toString().c_str()
    );
}

// ─────────────────────────────────────────────
// OTA
// ─────────────────────────────────────────────
void setupOTA() {

    ArduinoOTA.setHostname(ota_hostname);

    ArduinoOTA.setPassword(ota_password);

    ArduinoOTA.begin();

    debugLog("OTA Ready");
}

// ─────────────────────────────────────────────
// MQTT CONNECT
// ─────────────────────────────────────────────
void connectToMQTT() {

    while (!mqttClient.connected()) {

        debugLog("Connecting MQTT...");

        if (mqttClient.connect(mqtt_client_id)) {

            debugLog("MQTT Connected");

            mqttClient.subscribe(
                mqtt_command_topic
            );

            publishLightState();

        } else {

            debugLog(
                "MQTT Failed rc=%d",
                mqttClient.state()
            );

            delay(2000);
        }
    }
}

// ─────────────────────────────────────────────
// SETUP
// ─────────────────────────────────────────────
void setup() {

    Serial.begin(115200);

    randomSeed(micros());

    buildMqttTopics();

    EEPROM.begin(EEPROM_SIZE);

    pinMode(RED_PIN, OUTPUT);
    pinMode(GREEN_PIN, OUTPUT);
    pinMode(BLUE_PIN, OUTPUT);
    pinMode(WHITE_PIN, OUTPUT);

    analogWriteRange(PWM_RES);

    analogWriteFreq(PWM_FREQ);

    writePwm(RED_PIN, 0);
    writePwm(GREEN_PIN, 0);
    writePwm(BLUE_PIN, 0);
    writePwm(WHITE_PIN, 0);

    bh1750Ready = setupBH1750();

    loadLightState();

    connectToWiFi();

    setupOTA();

    mqttClient.setServer(
        mqtt_broker,
        mqtt_port
    );

    mqttClient.setCallback(
        mqttCallback
    );

    connectToMQTT();

    debugLog("System Ready");
}

// ─────────────────────────────────────────────
// LOOP
// ─────────────────────────────────────────────
void loop() {

    ArduinoOTA.handle();

    if (WiFi.status() != WL_CONNECTED) {

        connectToWiFi();
    }

    if (!mqttClient.connected()) {

        connectToMQTT();
    }

    mqttClient.loop();

    publishDebugHeartbeat();

    updateEffect();

    processPendingSave();

    delay(1);
}
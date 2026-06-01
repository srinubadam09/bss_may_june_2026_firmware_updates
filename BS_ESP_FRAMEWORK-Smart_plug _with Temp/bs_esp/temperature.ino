#include <OneWire.h>
#include <DallasTemperature.h>
#include "all.h"

#define ONE_WIRE_BUS 2 // GPIO 2

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

float _externalTemperature = -127.0;

void temperatureSetup() {
    sensors.begin();
    loopRegister(temperatureLoop);
}

void temperatureLoop() {
    static unsigned long lastUpdate = 0;
    static unsigned long lastMqttPublish = 0;

    // Read temperature every 2 seconds
    if (millis() - lastUpdate >= 2000) {
        lastUpdate = millis();
        sensors.requestTemperatures();
        float temp = sensors.getTempCByIndex(0);
        
        if (temp != DEVICE_DISCONNECTED_C) {
            _externalTemperature = temp;
            DEBUG_PRINT("[TEMP] DS18B20 Temp: %.2f C\n", _externalTemperature);
        } else {
            DEBUG_PRINT("[TEMP] DS18B20 Disconnected\n");
        }
    }

    // Publish to specific MQTT topic every 10 seconds (as requested in ref code)
    if (millis() - lastMqttPublish >= 10000) {
        lastMqttPublish = millis();
        if (_externalTemperature != -127.0) {
            char tempStr[10];
            dtostrf(_externalTemperature, 1, 2, tempStr);
            char topic[64];
            String dev = DEVICE_ID();
            if(dev.length() == 0) dev = "unknown";
            snprintf(topic, sizeof(topic), "smart-switch/%s/temp", dev.c_str());
            mqtt_publish(topic, tempStr);
        }
    }
}

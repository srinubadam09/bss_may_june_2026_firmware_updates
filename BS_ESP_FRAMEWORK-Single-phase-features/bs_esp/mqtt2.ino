#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#ifdef MAX_SOCK_NUM
#undef MAX_SOCK_NUM
#endif
#ifdef UDP_TX_PACKET_MAX_SIZE
#undef UDP_TX_PACKET_MAX_SIZE
#endif
#include <Ethernet.h>
#include "all.h"

extern bool ethernetConnected();

WiFiClient mqttWifiClient;
EthernetClient mqttEthernetClient;
PubSubClient mqttClient(mqttWifiClient);

std::vector<mqtt_callback_f> _mqtt_callbacks;

#define MQTT_TRANSPORT_NONE 0
#define MQTT_TRANSPORT_WIFI 1
#define MQTT_TRANSPORT_ETHERNET 2

uint8_t _mqtt_transport = MQTT_TRANSPORT_NONE;

const char* _mqttTransportName(uint8_t transport) {
    if (transport == MQTT_TRANSPORT_WIFI) return "wifi";
    if (transport == MQTT_TRANSPORT_ETHERNET) return "ethernet";
    return "none";
}

uint8_t mqttDesiredTransport() {
    if (wifiConnected()) return MQTT_TRANSPORT_WIFI;
    if (ethernetConnected()) return MQTT_TRANSPORT_ETHERNET;
    return MQTT_TRANSPORT_NONE;
}

void mqttSetTransport(uint8_t transport) {
    if (_mqtt_transport == transport) return;

    if (mqttClient.connected()) {
        mqttClient.disconnect();
    }

    if (transport == MQTT_TRANSPORT_WIFI) {
        mqttClient.setClient(mqttWifiClient);
    } else if (transport == MQTT_TRANSPORT_ETHERNET) {
        mqttClient.setClient(mqttEthernetClient);
    }

    _mqtt_transport = transport;
    DEBUG_PRINT("[MQTT] TRANSPORT -> %s\n", _mqttTransportName(transport));
}

bool mqttConnected() {
    return mqttClient.connected();
}

bool mqtt_publish(const char* topic, const char* payload) {
    if (!mqttConnected()) return false;

    DEBUG_PRINT("[MQTT] PUBLISHING TOPIC: %s\nPAYLOAD: %s\n", topic, payload);
    return mqttClient.publish(topic, payload, true);
}

void mqttRegisterCallback(mqtt_callback_f callback) {
    _mqtt_callbacks.push_back(callback);
}

void mqtt_subscribe(const char* topic) {
    mqtt_subscribeRaw(topic, 0);
}

void mqtt_subscribeRaw(const char* topic, uint8_t qos) {
    if (!mqttConnected()) return;

    DEBUG_PRINT("[MQTT] SUBSCRIBING TOPIC -> %s (qos=%u)\n", topic, qos);
    mqttClient.subscribe(topic, qos);
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
    char* payloadCopy = new char[length + 1];
    memcpy(payloadCopy, payload, length);
    payloadCopy[length] = '\0';

    DEBUG_PRINT("[MQTT] MESSAGE TOPIC: %s\nPAYLOAD: %s\n", topic, payloadCopy);

    for (uint8_t i = 0; i < _mqtt_callbacks.size(); i++) {
        (_mqtt_callbacks[i])(MQTT_EVENT_MESSAGE, topic, payloadCopy, length);
    }

    delete[] payloadCopy;
}

String mqttClientId() {
    String clientId = DEVICE_ID();
    if (!clientId.length()) clientId = getSetting("hostname", HOSTNAME);
    clientId += "-";
    clientId += String(ESP.getChipId(), HEX);
    return clientId;
}

void mqttNotifyConnect() {
    for (uint8_t i = 0; i < _mqtt_callbacks.size(); i++) {
        (_mqtt_callbacks[i])(MQTT_EVENT_CONNECT, NULL, NULL, 0);
    }
}

void mqttConnect() {
    static unsigned long lastTried = 0;
    static uint8_t reconnectCounter = 0;

    if (getSetting("confst", true).toInt()) return;

    uint8_t desiredTransport = mqttDesiredTransport();
    if (desiredTransport == MQTT_TRANSPORT_NONE) return;

    mqttSetTransport(desiredTransport);

    if (mqttConnected()) {
        reconnectCounter = 0;
        return;
    }

    if (millis() - lastTried <= 10000) return;
    lastTried = millis();

    String clientId = mqttClientId();
    DEBUG_PRINT("[MQTT] CONNECTING AS %s VIA %s\n", clientId.c_str(), _mqttTransportName(desiredTransport));

    reconnectCounter++;
    if (reconnectCounter >= MQTT_RECONNECT_MAX_ATTEMPTS) {
        DEBUG_PRINT("[MQTT] Connection failed after %u attempts. Restarting...\n", reconnectCounter);
        resetReason(CUSTOM_RESET_MQTT);
        ESP.restart();
    }

    if (mqttClient.connect(clientId.c_str())) {
        DEBUG_PRINT("[MQTT] CONNECTED\n");
        reconnectCounter = 0;
        mqttNotifyConnect();
    } else {
        DEBUG_PRINT("[MQTT] CONNECT FAILED rc=%d\n", mqttClient.state());
    }
}

void mqtt2Setup() {
    mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
    mqttClient.setBufferSize(1024);
    mqttClient.setKeepAlive(15);
    mqttClient.setCallback(onMqttMessage);
    loopRegister(mqtt2Loop);
}

void mqtt2Loop() {
    uint8_t desiredTransport = mqttDesiredTransport();

    if (desiredTransport == MQTT_TRANSPORT_NONE) {
        if (mqttConnected()) {
            mqttClient.disconnect();
        }
        _mqtt_transport = MQTT_TRANSPORT_NONE;
        return;
    }

    if (_mqtt_transport != desiredTransport) {
        mqttSetTransport(desiredTransport);
    }

    mqttConnect();
    if (mqttConnected()) {
        mqttClient.loop();
    }
}

#include "all.h"

std::vector<void (*)()> _loops;

void loopRegister(void (*callback)()) {
  _loops.push_back(callback);
}

void setup() {
  delay(INITIAL_DELAY);
  Serial.begin(SERIAL_BAUDRATE);

  settingsSetup();
  buildMqttTopics();
  staircaseSetup();
  wifiSetup();
  httpSetup();
  httpClientSetup();
  otaSetup();
  mqttSetup();

  debugLog("BS Staircase boot complete");
}

void loop() {
  for (unsigned char i = 0; i < _loops.size(); i++) {
    (_loops[i])();
  }
}

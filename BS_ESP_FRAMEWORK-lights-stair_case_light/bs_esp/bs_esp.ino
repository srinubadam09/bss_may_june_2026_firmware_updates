#include <Arduino.h>
#include "prototypes.h"
#include "all.h"

std::vector<void (*)()> _loops;
void loopRegister(void (*callback)()) {
  _loops.push_back(callback);
}

void setup() {
  // put your setup code here, to run once:
  delay(INITIAL_DELAY);
  Serial.begin(SERIAL_BAUDRATE);
  eepromSetup();
  settingsSetup();
  wifi2Setup();
  httpSetup();
  httpClientSetup();
  mqtt2Setup();
  OTA_Setup();
  lightSetup();
}

void loop() {
  // put your main code here, to run repeatedly:
  OTA_Handle();
  for (unsigned char i = 0; i < _loops.size(); i++) {
      (_loops[i])();
  }
}

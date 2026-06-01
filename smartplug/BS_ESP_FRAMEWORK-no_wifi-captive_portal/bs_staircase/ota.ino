#include "all.h"

static bool otaStarted = false;
static bool elegantOtaStarted = false;
static bool otaRestartScheduled = false;
static unsigned long otaRestartAt = 0;

static void onOtaStart() {
  debugLog("OTA Start");
}

static void onOtaEnd() {
  debugLog("OTA End");
}

static void onOtaProgress(unsigned int progress, unsigned int total) {
  static unsigned long lastProgressLog = 0;

  if (millis() - lastProgressLog < 1000) {
    return;
  }

  lastProgressLog = millis();
  DEBUG_PRINT("[OTA] %u / %u\n", progress, total);
}

static void onElegantOtaStart() {
  debugLog("ElegantOTA Start");
}

static void onElegantOtaEnd(bool success) {
  if (success) {
    debugLog("ElegantOTA End");
  } else {
    debugLog("ElegantOTA Failed");
  }
}

static void onElegantOtaProgress(size_t current, size_t final) {
  static unsigned long lastProgressLog = 0;

  if (millis() - lastProgressLog < 1000) {
    return;
  }

  lastProgressLog = millis();
  DEBUG_PRINT("[ELEGANT OTA] %u / %u\n", current, final);
}

bool otaElegantEnabled() {
  return settingsIsElegantOtaEnabled();
}

void otaSetElegantEnabled(bool enabled) {
  settingsSetElegantOtaEnabled(enabled);
  otaRestartScheduled = true;
  otaRestartAt = millis() + 1000;

  if (enabled) {
    debugLog("ElegantOTA enabled, restarting");
  } else {
    debugLog("ElegantOTA disabled, restarting");
  }
}

void otaSetup() {
  ArduinoOTA.setHostname(MQTT_NODE_ID);
  ArduinoOTA.setPassword(OTA_PASSWORD);
  ArduinoOTA.onStart(onOtaStart);
  ArduinoOTA.onEnd(onOtaEnd);
  ArduinoOTA.onProgress(onOtaProgress);

  if (settingsIsElegantOtaEnabled()) {
    ElegantOTA.onStart(onElegantOtaStart);
    ElegantOTA.onProgress(onElegantOtaProgress);
    ElegantOTA.onEnd(onElegantOtaEnd);
    ElegantOTA.begin(&httpServer);
    elegantOtaStarted = true;
    debugLog("ElegantOTA Ready");
  }

  loopRegister(otaLoop);
}

void otaLoop() {
  if (otaRestartScheduled && millis() >= otaRestartAt) {
    ESP.restart();
    return;
  }

  if (!otaStarted && wifiConnected()) {
    ArduinoOTA.begin();
    otaStarted = true;
    debugLog("OTA Ready");
  }

  if (otaStarted) {
    ArduinoOTA.handle();
  }

  if (elegantOtaStarted) {
    ElegantOTA.loop();
  }
}

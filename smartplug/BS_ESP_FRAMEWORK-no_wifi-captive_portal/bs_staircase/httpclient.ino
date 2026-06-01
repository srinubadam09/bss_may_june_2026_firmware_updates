#include "all.h"

static bool fetchDeviceIdConf = false;
static unsigned long lastConfigFetchAttempt = 0;

static bool getConfigFromServer() {
  if (!wifiConnected()) {
    return false;
  }

  if (millis() - lastConfigFetchAttempt < HTTP_CONF_RETRY_GAP) {
    return false;
  }

  lastConfigFetchAttempt = millis();

  String macAddress = WiFi.macAddress();
  std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure);
  client->setInsecure();

  HTTPClient http;
  String url = "https://receiver.bharatsmr.com/api/" + String(DEVICE_ID_GET_HTTP_LINK) + "?MacID=" + macAddress + String(DEVICE_ID_GET_HTTP_DATA);

  DEBUG_PRINT("[HTTPCLIENT] Requesting device config: %s\n", url.c_str());

  http.begin(*client, url);
  int httpResponseCode = http.GET();

  if (httpResponseCode <= 0) {
    http.end();
    DEBUG_PRINT("[HTTPCLIENT] Request failed\n");
    return false;
  }

  String payload = http.getString();
  http.end();

  StaticJsonDocument<256> doc;
  DeserializationError error = deserializeJson(doc, payload);

  if (error) {
    DEBUG_PRINT("[HTTPCLIENT] JSON parse failed\n");
    return false;
  }

  if (doc.containsKey("DeviceID")) {
    settingsSetBackendDeviceId(String(doc["DeviceID"].as<const char*>()));
    return true;
  }

  if (doc.containsKey("plugId")) {
    settingsSetBackendDeviceId(String(doc["plugId"].as<const char*>()));
    return true;
  }

  return false;
}

void httpClientSetup() {
  fetchDeviceIdConf = settingsShouldFetchDeviceId();
  loopRegister(httpClientLoop);
}

void httpClientLoop() {
  if (!fetchDeviceIdConf) {
    fetchDeviceIdConf = settingsShouldFetchDeviceId();
  }

  if (!fetchDeviceIdConf) {
    return;
  }

  if (getConfigFromServer()) {
    fetchDeviceIdConf = false;
    debugLog("Backend device id fetched");
  }
}

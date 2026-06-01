#include "all.h"

static unsigned long lastWifiReconnectAttempt = 0;
static bool lastWifiConnectedState = false;
static bool apModeActive = false;

static void beginWiFiConnection() {
  if (!settingsHasWifiCredentials()) {
    return;
  }

  WiFi.mode(apModeActive ? WIFI_AP_STA : WIFI_STA);
  WiFi.begin(settingsGetWifiSsid().c_str(), settingsGetWifiPassword().c_str());
  lastWifiReconnectAttempt = millis();

  DEBUG_PRINT("[WIFI] Connecting to saved SSID: %s\n", settingsGetWifiSsid().c_str());
}

bool wifiConnected() {
  return WiFi.status() == WL_CONNECTED;
}

bool wifiApModeActive() {
  return apModeActive;
}

void wifiStartConfigPortal() {
  String apName = settingsGetApName();

  WiFi.mode(WIFI_AP_STA);
  delay(100);
  WiFi.softAP(apName.c_str());
  apModeActive = true;

  DEBUG_PRINT("[WIFI] AP mode started: %s IP=%s\n", apName.c_str(), WiFi.softAPIP().toString().c_str());
}

void wifiStopConfigPortal() {
  if (!apModeActive) {
    return;
  }

  WiFi.softAPdisconnect(true);
  apModeActive = false;
  DEBUG_PRINT("[WIFI] AP mode stopped\n");
}

void wifiEnterFactoryConfigMode(bool clearWifi) {
  settingsEnterFactoryMode(clearWifi);

  mqttClient.disconnect();
  WiFi.disconnect(false);
  delay(100);
  wifiStartConfigPortal();

  debugLog("Factory AP mode enabled");
}

void wifiSetup() {
  WiFi.persistent(false);
  WiFi.setAutoConnect(false);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);

  if (!settingsHasWifiCredentials() || settingsIsFactoryMode()) {
    wifiStartConfigPortal();
  }

  if (settingsHasWifiCredentials() && !settingsIsFactoryMode()) {
    beginWiFiConnection();
  }

  loopRegister(wifiLoop);
}

void wifiLoop() {
  bool connected = wifiConnected();

  if (connected && !lastWifiConnectedState) {
    DEBUG_PRINT("[WIFI] Connected. IP: %s\n", WiFi.localIP().toString().c_str());
    debugLog("WiFi Connected");
  } else if (!connected && lastWifiConnectedState) {
    DEBUG_PRINT("[WIFI] Disconnected\n");
    debugLog("WiFi Disconnected");
  }

  lastWifiConnectedState = connected;

  if (connected) {
    return;
  }

  if (!settingsHasWifiCredentials()) {
    if (!apModeActive) {
      wifiStartConfigPortal();
    }
    return;
  }

  if (settingsIsFactoryMode()) {
    if (!apModeActive) {
      wifiStartConfigPortal();
    }
    return;
  }

  if (millis() - lastWifiReconnectAttempt >= WIFI_RECONNECT_INTERVAL) {
    beginWiFiConnection();
  }
}

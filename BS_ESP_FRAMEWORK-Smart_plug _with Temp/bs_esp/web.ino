#include "all.h"
extern unsigned long forceAPModeUntil;
// static int wifiFailCount = 0;
bool wifiEventHandlerRegistered = false;

bool wifiConnecting = false;  // NEW: Track connecting state

#if ENABLE_WEB_SERVER_SUPPORT

#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <DNSServer.h>
#include <ESPping.h>
// ESP8266WebServer httpServer(80);
DNSServer dnsServer;
const byte DNS_PORT = 53;

static int wifiFailCount = 0;

// Add these globals at top
static bool wifiGood = false;
static unsigned long wifiGoodSince = 0;
// WiFiClient client;

IPAddress ip(192,168,4,1);

static inline bool isForcedAPWindowActive() {
  return forceAPModeUntil && millis() < forceAPModeUntil;
}

// Unified HTML page with inline JavaScript in event attributes, NO redirection toggle/status
const char COMBINED_PAGE_HTML[] PROGMEM = R"HTMLPAGE(
<!DOCTYPE html>
<html lang='en'>
<head>
<meta charset='UTF-8'>
<meta name='viewport' content='width=device-width, initial-scale=1.0'>
<title>Smart Plug Control</title>
<style>
  body {
    font-family: Arial, sans-serif;
    display: flex;
    flex-direction: column;
    align-items: center;
    min-height: 100vh;
    margin: 0;
    background: linear-gradient(120deg, #ff9800 10%, #ffffff 90%);
  }
  h1 {
    margin-bottom: 20px;
    font-weight: 700;
    font-size: 1.8rem;
    color: #111;
  }
  .container {
    background: #fff;
    padding: 25px 30px;
    border-radius: 20px;
    margin: 10px 0 30px 0;
    box-shadow: 0 10px 20px rgba(255, 140, 0, 0.15);
    max-width: 420px;
    width: 95vw;
    display: flex;
    flex-direction: column;
    gap: 20px;
  }
  .status-section {
    display: flex;
    align-items: center;
    gap: 20px;
  }
  .bulb-icon {
    width: 70px;
    height: 70px;
    background: #699dc0ff;
    border-radius: 50%;
    display: flex;
    justify-content: center;
    align-items: center;
    box-shadow: 0 5px 12px rgba(105, 157, 192, 0.3);
    color: white;
    font-size: 32px;
  }
  .status-text {
    font-weight: 600;
    font-size: 1.2rem;
    color: #333;
  }
  .values {
    margin-top: 10px;
    background: #ffecb3;
    border-radius: 12px;
    padding: 18px 24px;
    box-shadow: 0 4px 8px #ffd18034;
    display: grid;
    grid-template-columns: auto auto;
    gap: 10px 30px;
    font-size: 1rem;
    color: #444;
  }
  .values b {
    font-weight: 600;
  }
  .button-group {
    display: flex;
    justify-content: center;
    align-items: center;
    gap: 18px;
  }
  .button-group button {
    border-radius: 30px;
    padding: 12px 28px;
    font-weight: 600;
    font-size: 1rem;
    border: none;
    cursor: pointer;
    box-shadow: 0 3px 8px rgba(255,140,0,0.22);
    transition: background 0.3s;
  }
  .refresh {
    background: #f0f2f5;
    color: #446d92;
    box-shadow: none;
  }
  .refresh:hover {
    background: #dfe7ef;
  }
  .toggle-on {
    background: #81d65d;
    color: white;
    box-shadow: 0 3px 12px rgba(129, 214, 93, 0.55);
  }
  .toggle-on:hover {
    background: #66bb6a;
  }
  .toggle-off {
    background: #ff4936;
    color: #777;
    box-shadow: none;
  }
  .toggle-off:hover {
    background: #c7c9cc;
  }
  .features {
    background: #fff;
    border-radius: 18px;
    padding: 25px 30px;
    box-shadow: 0 10px 20px rgba(255, 140, 0, 0.12);
    max-width: 420px;
    width: 95vw;
  }
  .features h3 {
    margin-top: 0;
    color: #ff9800;
    font-weight: 700;
    font-size: 1.2rem;
    margin-bottom: 15px;
  }
  .features ul {
    list-style: none;
    padding: 0;
    margin: 0;
  }
  .features ul li {
    margin-bottom: 12px;
    font-size: 1rem;
    color: #333;
    padding-left: 28px;
    position: relative;
  }
  .features ul li::before {
    content: '';
    position: absolute;
    left: 8px;
    top: 6px;
    width: 14px;
    height: 14px;
    background: url('data:image/svg+xml;utf8,<svg fill="%23777" xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><path d="M9 16.172l-3.828-3.828-1.414 1.414L9 19 20.242 7.758l-1.414-1.414z"/></svg>') no-repeat center center;
    background-size: contain;
  }
  .redirect-app {
    margin-top: 20px;
    display: block;
    width: 160px;
    margin-left: auto;
    margin-right: auto;
    padding: 14px 0;
    background: #699dc0ff;
    color: white;
    font-weight: 600;
    font-size: 1.1rem;
    border-radius: 30px;
    box-shadow: 0 5px 15px rgba(105, 157, 192, 0.6);
    border: none;
    cursor: pointer;
    text-align: center;
    transition: background 0.3s;
  }
  .redirect-app:hover {
    background: #4e7ea5ff;
  }
  #loading {
    display: none;
    text-align: center;
    margin-top: 15px;
    font-weight: 600;
    color: #ff9800;
  }
</style>
</head>
<body>
  <h1>Bharat Smart Plug</h1>
  <div class="container">
    <div class="status-section">
      <div class="bulb-icon">💡</div>
      <div>
        <div class="status-text">Status: %STATUS_TEXT%</div>
        <div class="values">
          <b>Power:</b><span>%POWER% W</span>
          <b>Voltage:</b><span>%VOLTAGE% V</span>
          <b>Current:</b><span>%CURRENT% A</span>
          <b>Power Factor:</b><span>%POWER_FACTOR%</span>
        </div>
      </div>
    </div>
    <div class="button-group">
      <form method="get">
        <button class="refresh">🔄 Refresh</button>
      </form>
      <form method="post" action="/?state=on">
        <button type="submit" class="toggle-on" id="toggle-on" name="toggle" value="on"
          >
          🔌 Turn On
        </button>
      </form>
      <form method="post" action="/?state=off">
        <button type="submit" class="toggle-off" id="toggle-off" name="toggle" value="off"
          >
          🔌 Turn Off
        </button>
      </form>
    </div>
    <div id="loading">Loading...</div>
  </div>

  <div class="features">
    <h3>App Features</h3>
    <ul>
      <li>Remote Control & Setup</li>
      <li>Timers & Schedules</li>
      <li>Energy Monitoring</li>
    </ul>
    <button type="button" class="redirect-app"
      onclick="window.location.href='bss://configurewifi/'; setTimeout(function(){window.location.href='/';},5000);">
      Configure WiFi (Via APP)
    </button>
  </div>
</body>
</html>
)HTMLPAGE";



// WiFi Event Handler - INSTANT DISCONNECT DETECTION (0ms latency)
void onWiFiStationModeDisconnected(const WiFiEventStationModeDisconnected& evt) {
   DEBUG_PRINT("WiFi DC: reason=%d RSSI=%d", evt.reason, WiFi.RSSI());
  
  // Common disconnect reasons (REASON_ constants)
  if (evt.reason == REASON_BEACON_TIMEOUT ||        // 200
      evt.reason == REASON_NO_AP_FOUND ||           // 201  
      evt.reason == REASON_HANDSHAKE_TIMEOUT ||      // 202
      evt.reason == REASON_AUTH_EXPIRE ||            // 203
      evt.reason > 200) {                            // Beacon/auth issues
    WiFi.reconnect();
  }
}


void handleCombinedPage() {
  if (httpServer.method() == HTTP_POST) {
    if (httpServer.hasArg("state")) {
      String state = httpServer.arg("state");
      if (state == "on")
        relayUpdate(1, true, RELAY_ONOFF_CAUSE_WEB);
      else if (state == "off")
        relayUpdate(1, false, RELAY_ONOFF_CAUSE_WEB);
    }
  }

  bool isOn = relayStatus(1);
  String html = FPSTR(COMBINED_PAGE_HTML);
  html.replace("%STATUS_CLASS%", isOn ? "status-on" : "status-off");
  html.replace("%STATUS_TEXT%", isOn ? "ON" : "OFF");
  html.replace("%POWER%", String(_powerActivePower()));
  html.replace("%VOLTAGE%", String(_powerVoltage()));
  html.replace("%CURRENT%", String(_powerCurrent()));
  html.replace("%POWER_FACTOR%", String(_powerPowerFactor()));

  bool redirectionDisabled = getSetting(SETTINGS_DISABLE_REDIRECTION, "0").toInt() == 1;
  if (!redirectionDisabled) {
    html.replace("%APP_REDIRECT_BLOCK%",
      "<button type='button' class='redirect-app' onclick=\"window.location.href='bss://configurewifi/';setTimeout(function(){window.location.href='/';},5000);\">Configure Wifi(via APP)</button>");
  } else {
    html.replace("%APP_REDIRECT_BLOCK%", "");
  }

  httpServer.send(200, "text/html", html);
}

void setupWiFiStability() {
  if (!wifiEventHandlerRegistered) {
    WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected& evt) {
      DEBUG_PRINT("WiFi DC: reason=%d", evt.reason);
      wifiGood = false;
    });
    wifiEventHandlerRegistered = true;
  }
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
}
bool connectWiFi5s() {
  // Already good?
  if (WiFi.status() == WL_CONNECTED) {
    wifiGood = true;
    return true;
  }
  
  // NON-BLOCKING WiFi start
  static unsigned long wifiStartTime = 0;
  static bool wifiAttemptActive = false;
  
  if (!wifiAttemptActive) {
    // WiFi.disconnect(); // Removed aggressive disconnect
    WiFi.mode(WIFI_STA);
    String ssid = getSetting("ssid1", "");
    if (ssid.length() == 0) return false;
    
    WiFi.begin(ssid.c_str(), getSetting("pass1", "").c_str());
    wifiStartTime = millis();
    wifiAttemptActive = true;
    DEBUG_PRINT("WiFi start: %s\n", ssid.c_str());
  }
  
  // Check timeout (5s max)
  if (wifiAttemptActive && (millis() - wifiStartTime > 5000 || WiFi.status() == WL_CONNECTED)) {
    bool success = (WiFi.status() == WL_CONNECTED);
    wifiAttemptActive = false;
    
    if (success) {
      wifiGood = true;
      wifiGoodSince = millis();
      _is_wifiAPMode(false);
      wifiFailCount = 0;
      DEBUG_PRINT("WiFi %s | RSSI=%d | IP=%s\n", 
                  success ? "OK" : "FAIL", WiFi.RSSI(), WiFi.localIP().toString().c_str());
    }
    return success;
  }
  
  return false;  // Still trying...
}



// WEB CONFIG BUTTON HANDLER
void handleConfigRequest() {
  if (httpServer.hasArg("config")) {
    handleCombinedPage();
    return;
  }
  handleCombinedPage();
}
void wifiBoss() {
  static unsigned long lastCheck = 0;
  static bool forcedAPLockActive = false;
  if (millis() - lastCheck < 1000) return;  // 1s check (faster)
  lastCheck = millis();

  // Keep captive AP stable while WiFi credential test is running
  // or while success restart is pending.
  if (wifiTestInProgress || restartScheduled) {
    _is_wifiAPMode(true);
    return;
  }
  
  // Long press override
  if (forceAPModeUntil && millis() < forceAPModeUntil) {
    if (!forcedAPLockActive) {
      // Force AP-only for the entire window so STA does not reconnect in background.
      jw.setAPMode(AP_MODE_ALONE);
      createLongAP(true);
      WiFi.disconnect(false);
      forcedAPLockActive = true;
      DEBUG_PRINT("Forced AP lock enabled\n");
    }
    _is_wifiAPMode(true);
    wifiGood = false;
    return;
  }

  // AP timeout elapsed: return to WiFi scan/reconnect flow.
  if (forceAPModeUntil && millis() >= forceAPModeUntil) {
    forceAPModeUntil = 0;
    if (forcedAPLockActive) {
      jw.setAPMode(AP_MODE);
      forcedAPLockActive = false;
      DEBUG_PRINT("Forced AP lock disabled\n");
    }
    _is_wifiAPMode(false);
    wifiDisconnectSafe();
    DEBUG_PRINT("AP portal window ended, returning to WiFi scan\n");
    return;
  }

  // During normal operation, wifi2/JustWifi owns STA connect/disconnect decisions.
  _is_wifiAPMode(false);
}


void webServerLoop() {
  // httpServer.handleClient() is already called in httpLoop()
  // Captive redirect only during explicit 30s portal trigger window.
  if (_is_wifiAPMode() && isForcedAPWindowActive()) dnsServer.processNextRequest();
  wifiBoss();
}

void webServerSetup() {
  if (getSetting(SETTING_OTA_MODE, "0").toInt() == 1) return;
  
  setupWiFiStability();
  dnsServer.start(DNS_PORT, "*", ip);
  
  httpServer.on("/", handleCombinedPage);
  httpServer.on("/config", handleConfigRequest);
  httpServer.onNotFound(handleCombinedPage);
  httpServer.begin();
  DEBUG_PRINT("WiFi+AP web server ready | IP=%s\n", WiFi.localIP().toString().c_str());
  loopRegister(webServerLoop);
}



#endif

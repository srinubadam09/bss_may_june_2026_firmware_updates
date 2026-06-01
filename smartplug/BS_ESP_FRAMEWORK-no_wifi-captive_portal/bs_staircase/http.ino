#include "all.h"

ESP8266WebServer httpServer(80);

static bool wifiTestInProgress = false;
static unsigned long wifiTestStartTime = 0;
static bool restartScheduled = false;
static unsigned long restartTime = 0;
static String pendingSSID;
static String pendingPassword;
static String testStatusMessage;

static void processWifiTestStatusNow();

static String buildTestStatusJson() {
  String status = wifiTestInProgress ? "testing" : "failed";
  String color = wifiTestInProgress ? "lightyellow" : "lightcoral";

  if (!wifiTestInProgress && restartScheduled) {
    status = "success";
    color = "lightgreen";
  }

  if (testStatusMessage.length() == 0) {
    testStatusMessage = "Waiting for WiFi test";
  }

  String json = "{";
  json += "\"status\":\"" + status + "\",";
  json += "\"message\":\"" + testStatusMessage + "\",";
  json += "\"color\":\"" + color + "\"";
  json += "}";
  return json;
}

static void handleRoot() {
  String html = "<body style=\"background-color:powderblue;\">";
  html += "<h1 style=\"text-align:center;\">BS Staircase WiFi Setup</h1>";
  html += "<p style=\"text-align:center;\">Node: " + String(MQTT_NODE_ID) + "</p>";
  html += "<p style=\"text-align:center;\"><a href=\"/getnetwork.cmd\">Scan Networks</a></p>";
  html += "</body>";
  httpServer.send(200, "text/html", html);
}

static void handleNetworkList() {
  bool isJson = httpServer.arg("isJson") == "true";
  int n = WiFi.scanNetworks();

  if (isJson) {
    DynamicJsonDocument doc(1024);
    JsonArray networks = doc.createNestedArray("networks");

    for (int i = 0; i < n; ++i) {
      JsonObject network = networks.createNestedObject();
      network["ssid"] = WiFi.SSID(i);
      network["rssi"] = WiFi.RSSI(i);
    }

    String output;
    serializeJson(doc, output);
    httpServer.send(200, "application/json", output);
    return;
  }

  String html = "<body style=\"background-color:powderblue;\">";
  html += "<h1 style=\"text-align:center;\">Available Networks</h1><ul>";

  if (n <= 0) {
    html += "<li>No networks found</li>";
  } else {
    for (int i = 0; i < n; ++i) {
      html += "<li>" + WiFi.SSID(i) + " (RSSI: " + String(WiFi.RSSI(i)) + ")</li>";
    }
  }

  html += "</ul>";
  html += "<form action=\"/setdata.cmd\" method=\"get\">";
  html += "SSID: <input type=\"text\" name=\"ssid\"><br>";
  html += "Password: <input type=\"text\" name=\"password\"><br>";
  html += "<input type=\"submit\" value=\"Submit\">";
  html += "</form>";
  html += "<p><a href=\"/\">Back</a></p>";
  html += "</body>";

  httpServer.send(200, "text/html", html);
}

static void startWiFiTest() {
  wifiTestInProgress = true;
  wifiTestStartTime = millis();
  restartScheduled = false;
  testStatusMessage = "Testing WiFi credentials...";

  wifiStartConfigPortal();
  WiFi.mode(WIFI_AP_STA);
  delay(100);
  WiFi.disconnect(false);
  delay(100);
  WiFi.begin(pendingSSID.c_str(), pendingPassword.c_str());

  DEBUG_PRINT("[HTTP] Testing WiFi for SSID: %s\n", pendingSSID.c_str());
}

static void handleSetWifiData() {
  if (httpServer.arg("ssid").length() == 0 || httpServer.arg("password").length() == 0) {
    httpServer.send(200, "text/plain", "SSID or Password Missing");
    return;
  }

  pendingSSID = httpServer.arg("ssid");
  pendingPassword = httpServer.arg("password");
  bool isJson = httpServer.arg("isJson") == "true";
  testStatusMessage = "";

  if (!isJson) {
    String html = "<body style=\"background-color:lightyellow;\">";
    html += "<p style=\"text-align:center;\">Testing connection to " + pendingSSID + "...</p>";
    html += "<script>setTimeout(()=>location='/teststatus',1000);</script>";
    html += "</body>";
    httpServer.send(200, "text/html", html);
  }

  startWiFiTest();

  if (isJson) {
    unsigned long waitStart = millis();

    while (wifiTestInProgress && millis() - waitStart < WIFI_TEST_TIMEOUT + 500) {
      processWifiTestStatusNow();
      delay(100);
    }

    httpServer.send(200, "application/json", buildTestStatusJson());
  }
}

static void handleTestStatus() {
  httpServer.send(200, "application/json", buildTestStatusJson());
}

static void processWifiTestStatusNow() {
  if (!wifiTestInProgress) {
    return;
  }

  wl_status_t status = WiFi.status();
  unsigned long elapsed = millis() - wifiTestStartTime;

  if (status == WL_CONNECTED) {
    settingsSetWifiCredentials(pendingSSID, pendingPassword);
    wifiTestInProgress = false;
    restartScheduled = true;
    restartTime = millis() + 5000;
    testStatusMessage = "Data Received. ESP will restart.";
    DEBUG_PRINT("[HTTP] WiFi test passed for %s\n", pendingSSID.c_str());
    return;
  }

  if (status == WL_NO_SSID_AVAIL && elapsed > 3000) {
    wifiTestInProgress = false;
    testStatusMessage = "NETWORK NOT FOUND! WiFi network '" + pendingSSID + "' not found.";
    WiFi.disconnect(false);
    wifiStartConfigPortal();
    return;
  }

  if (status == WL_CONNECT_FAILED && elapsed > 12000) {
    wifiTestInProgress = false;
    testStatusMessage = "FAILED! Could not connect to " + pendingSSID + ". Please check credentials.";
    WiFi.disconnect(false);
    wifiStartConfigPortal();
    return;
  }

  if (elapsed > WIFI_TEST_TIMEOUT) {
    wifiTestInProgress = false;
    testStatusMessage = "FAILED! Timed out while connecting to " + pendingSSID + ". Please retry.";
    WiFi.disconnect(false);
    wifiStartConfigPortal();
  }
}

void httpSetup() {
  httpServer.on("/", handleRoot);
  httpServer.on("/getnetwork.cmd", handleNetworkList);
  httpServer.on("/setdata.cmd", handleSetWifiData);
  httpServer.on("/teststatus", handleTestStatus);
  httpServer.begin();

  loopRegister(httpLoop);
}

void httpLoop() {
  httpServer.handleClient();

  if (wifiTestInProgress) {
    processWifiTestStatusNow();
  }

  if (restartScheduled && millis() >= restartTime) {
    ESP.restart();
  }
}

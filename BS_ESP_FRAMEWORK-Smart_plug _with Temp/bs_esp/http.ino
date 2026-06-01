#include "all.h"
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>
#include <ESP8266httpUpdate.h>
#include <ArduinoJson.h>
#include <Ticker.h>

WiFiClient espClient;
// PubSubClient client(espClient);
ESP8266WebServer httpServer(80);

String Temp_SSID;
String Temp_Password;
String WiFi_SSID;
String WiFi_Password;
int counter = 0;
String deviceId;
bool gotWiFiCreds = false;
unsigned int gotWiFiCredsAt = 0;

// Add these global variables at the top of your file
bool wifiTestInProgress = false;
bool wifiTestResult = false;
unsigned long wifiTestStartTime = 0;
String pendingSSID = "";
String pendingPassword = "";
String PendingJson = "";
String testStatusMessage = "";
bool restartScheduled = false;
unsigned long restartTime = 0;
const unsigned long WIFI_TEST_TIMEOUT = 30000; // 30 seconds for stable auth + DHCP
const unsigned long WIFI_TEST_API_WAIT_TIMEOUT = WIFI_TEST_TIMEOUT + 500; // wait long enough to return final result

enum WifiTestState {
    WIFI_TEST_IDLE = 0,
    WIFI_TEST_RUNNING = 1,
    WIFI_TEST_SUCCESS = 2,
    WIFI_TEST_FAILED = 3
};
WifiTestState wifiTestState = WIFI_TEST_IDLE;


Ticker otaTicker;

// Update state management
volatile bool _ota_check_pending = false;
enum UpdateState {
    IDLE,
    CHECKING,
    DOWNLOADING
} updateState = IDLE;

unsigned long lastUpdateCheck = 0;
unsigned long updateCheckStartTime = 0;
const unsigned long UPDATE_CHECK_TIMEOUT = 15000; // 15 second timeout for HTTP check
const unsigned long UPDATE_DOWNLOAD_TIMEOUT = 180000; // 3 minute timeout for download
HTTPClient *updateClient = nullptr;
WiFiClientSecure *secureClient = nullptr;
void elegantotaBegin(ESP8266WebServer &server);
void handleUpdateState();
void processWifiTestStatusNow();
String buildTestStatusJson();

uint8_t INIT_FLAG_ADDR = 0;  // Address to store initialization flag

const char WIFI_TEST_HTML[] PROGMEM = R"rawliteral(
<html>
<head>
<title>WiFi Test</title>
<script>
let checkCount = 0; function checkStatus() {
  fetch('/teststatus')
    .then(response => response.json())
    .then(data => {
      document.getElementById('status').innerHTML = data.message;
      document.body.style.backgroundColor = data.color;
      if(data.status === 'testing') {
        setTimeout(checkStatus, 500);
      } else if(data.status === 'failed') {
        document.getElementById('retry').style.display = 'block';
      }
    })
    .catch(error => {
      document.getElementById('status').innerHTML = 'Data Received. ESP will restart.';
      document.body.style.backgroundColor = 'lightyellow';
      console.log(JSON.stringify(error));
    });
} setTimeout(checkStatus, 1000);
</script>
</head>
<body style="background-color:lightyellow;">
<p id="status" style="text-align:center;">Please wait while we test the WiFi connection to: %SSID%</p>
<div id="retry" style="display:none; text-align:center;">
<br><a href="/getnetwork.cmd">Try Again</a>
</div>
</body>
</html>
)rawliteral";

// Modified callback function to handle test connection
void _wiFiTestCallback(justwifi_messages_t code, char* parameter) {
    // if (!wifiTestInProgress) {
    //     // Use original callback for normal operations
    //     _wiFiStatusCallback(code, parameter);
    //     return;
    // }

    // DEBUG_PRINT(PSTR("[WIFI TEST] Callback - Code: %d, Parameter: %s\n"), code, parameter ? parameter : "NULL");

    // // Handle test connection responses
    if (code == MESSAGE_CONNECTED) {
        // DEBUG_PRINT(PSTR("[WIFI TEST] Successfully connected to %s\n"), parameter);
        wifiTestResult = true;
        wifiTestInProgress = false;
        
        // Save the credentials since connection was successful
        setSetting("ssid1", pendingSSID);
        setSetting("pass1", pendingPassword);
        setSetting("confst", true);
        saveSettings(true);
        
        testStatusMessage = "Data Received. ESP will restart.";
        
        // Don't restart immediately - schedule it for later
        restartScheduled = true;
        restartTime = millis() + 5000; // 5 seconds delay
        _is_wifiAPMode(true);
        
        DEBUG_PRINT(PSTR("[WIFI TEST] Restart scheduled for 5 seconds\n"));
    }
    
    else if (code == MESSAGE_CONNECT_FAILED) {
        // DEBUG_PRINT(PSTR("[WIFI TEST] Failed to connect to %s\n"), parameter);
        wifiTestResult = false;
        wifiTestInProgress = false;
        
        testStatusMessage = "FAILED! Could not connect to " + pendingSSID + ". Please check credentials.";
        
        // Safely return to AP mode with delay
        delay(100);
        jw.setAPMode(AP_MODE_ALONE);
        delay(100);
        
        // Restore original callback
        jw.subscribe(_wiFiStatusCallback);
        
        // Recreate AP after a short delay
        delay(500);
        createLongAP(true);
        _is_wifiAPMode(true);
    }
    
    else if (code == MESSAGE_NO_NETWORKS || code == MESSAGE_NO_KNOWN_NETWORKS) {
        DEBUG_PRINT(PSTR("[WIFI TEST] Network not found\n"));
        wifiTestResult = false;
        wifiTestInProgress = false;
        
        testStatusMessage = "NETWORK NOT FOUND! WiFi network '" + pendingSSID + "' not found.";
        
        // Safely return to AP mode with delay
        delay(100);
        jw.setAPMode(AP_MODE_ALONE);
        delay(100);
        
        // Restore original callback
        jw.subscribe(_wiFiStatusCallback);
        
        // Recreate AP after a short delay
        delay(500);
        createLongAP(true);
        _is_wifiAPMode(true);
    }
    
    else if (code == MESSAGE_CONNECTING) {
        // DEBUG_PRINT(PSTR("[WIFI TEST] Attempting to connect to %s\n"), parameter);
        testStatusMessage = "Connecting to " + pendingSSID + "...";
        _is_wifiAPMode(true);
    }
    
    else if (code == MESSAGE_FOUND_NETWORK) {
        // DEBUG_PRINT(PSTR("[WIFI TEST] Found network %s\n"), parameter);
        testStatusMessage = "Found network " + pendingSSID + ", connecting...";
        _is_wifiAPMode(true);
    }
    
    else if (code == MESSAGE_SCANNING) {
        DEBUG_PRINT(PSTR("[WIFI TEST] Scanning for networks\n"));
        testStatusMessage = "Scanning for network " + pendingSSID + "...";
        _is_wifiAPMode(true);
    }
}

// Add new endpoint to check test status
void handleTestStatus(boolean isApi = true) {
    String jsonResponse = buildTestStatusJson();
    if(isApi == true)
    {
        DEBUG_PRINT(PSTR("[HTTP] /teststatus response: %s\n"), jsonResponse.c_str());
        httpServer.send(200, "application/json", jsonResponse);
    }
}

String buildTestStatusJson() {
    String status = "testing";
    String message = "Testing connection...";
    String color = "lightyellow";
    int wifiStatusCode = (int) WiFi.status();
    unsigned long elapsedMs = wifiTestInProgress ? (millis() - wifiTestStartTime) : 0;

    if (wifiTestState == WIFI_TEST_SUCCESS) {
        status = "success";
        message = testStatusMessage;
        color = "lightgreen";
    } else if (wifiTestState == WIFI_TEST_FAILED) {
        status = "failed";
        message = testStatusMessage;
        color = "lightcoral";
    } else if (wifiTestState == WIFI_TEST_RUNNING && testStatusMessage.length() > 0) {
        message = testStatusMessage;
    }

    String jsonResponse = "{";
    jsonResponse += "\"status\":\"" + status + "\",";
    jsonResponse += "\"message\":\"" + message + "\",";
    jsonResponse += "\"color\":\"" + color + "\",";
    jsonResponse += "\"debugWifiStatus\":" + String(wifiStatusCode) + ",";
    jsonResponse += "\"debugElapsedMs\":" + String(elapsedMs) + ",";
    jsonResponse += "\"debugTestState\":" + String((int)wifiTestState);
    jsonResponse += "}";
    return jsonResponse;
}

void Set_Networks() {
  int n = WiFi.scanNetworks();
  DynamicJsonDocument doc(1024);
  JsonArray networks = doc.createNestedArray("networks");

  if (n == 0) {
    DEBUG_PRINT("No networks found\n");
    httpServer.send(200, "application/json", "{\"networks\": []}");
  } else {
    for (int i = 0; i < n; ++i) {
      JsonObject network = networks.createNestedObject();
      network["ssid"] = WiFi.SSID(i);
      network["rssi"] = WiFi.RSSI(i);
      delay(10);
    }

    String output;
    serializeJson(doc, output);
    DEBUG_PRINT("%s\n", output.c_str());

    httpServer.send(200, "application/json", output);

    String html = "<body style=\"background-color:powderblue;\">"
                  "<h1 style=\"text-align:center;\">Available Networks</h1>"
                  "<ul>";

    for (int i = 0; i < n; ++i) {
      html += "<li>" + WiFi.SSID(i) + " (RSSI: " + String(WiFi.RSSI(i)) + ")</li>";
    }

    html += "</ul>"
            "<form action=\"/getdata.cmd\" method=\"get\">"
            "SSID: <input type=\"text\" name=\"ssid\"><br>"
            "Password: <input type=\"text\" name=\"password\"><br>"
            "<input type=\"submit\" value=\"Submit\">"
            "</form>"
            "<a href=\"/\">Back</a>"
            "</body>";

    httpServer.send(200, "text/html", html);
  }
}

String extractVersionFromDownloadLink(const String& downloadLink) {
  int startIndex = downloadLink.lastIndexOf('/', downloadLink.lastIndexOf('/') - 1) + 1;  // Find the second-to-last '/'
  int endIndex = downloadLink.indexOf('/', startIndex);                                   // Find the next '/' after the version
  if (endIndex == -1) endIndex = downloadLink.indexOf('.', startIndex);                   // If no '/', find the '.'
  return downloadLink.substring(startIndex, endIndex);                                    // Extract version number
}

void handleRoot() {
  httpServer.send(200, "text/html", "<body style=\"background-color:powderblue;\">  <h1 style=\"text-align:center;\">SMART PLUG</h1> <p>Updating...</p>");
}
void startWiFiTest() {
    wifiTestInProgress = true;
    wifiTestResult = false;
    wifiTestStartTime = millis();
    restartScheduled = false; // Reset restart flag
    wifiTestState = WIFI_TEST_RUNNING;
    testStatusMessage = "Testing connection...";
    
    DEBUG_PRINT(PSTR("[WIFI TEST] Starting test for SSID: %s\n"), pendingSSID.c_str());

    // Keep AP up and perform isolated STA auth test.
    // Do NOT touch JustWifi network list here.
    _is_wifiAPMode(true);
    WiFi.mode(WIFI_AP_STA);
    delay(100);
    WiFi.disconnect(false);
    delay(100);
    WiFi.begin(pendingSSID.c_str(), pendingPassword.c_str());
    DEBUG_PRINT(PSTR("[WIFI TEST] STA auth started for %s (timeout=%lums)\n"), pendingSSID.c_str(), WIFI_TEST_TIMEOUT);
}

// Modified Get_Wifi_Data function

void Get_Wifi_Data() {
    if (httpServer.arg("ssid") == "" || httpServer.arg("password") == "") {
        httpServer.send(200, "text/html", "SSID or Password Missing");
        return;
    }
    
    pendingSSID = httpServer.arg("ssid");
    pendingPassword = httpServer.arg("password");
    PendingJson = httpServer.arg("isJson");
    testStatusMessage = ""; // Clear previous message
    wifiTestState = WIFI_TEST_IDLE;
    
    DEBUG_PRINT("Testing connection to SSID: %s\n", pendingSSID.c_str());
    if(PendingJson != "true") {
    // Send webpage with auto-refresh JavaScript
    String html = FPSTR(WIFI_TEST_HTML);
    html.replace("%SSID%", pendingSSID);
    
    httpServer.send(200, "text/html", html);
    
    // Start the test connection
    startWiFiTest();
    } else {
            startWiFiTest();
            unsigned long waitStart = millis();
            while (wifiTestInProgress && (millis() - waitStart < WIFI_TEST_API_WAIT_TIMEOUT)) {
                processWifiTestStatusNow();
                delay(100);
            }
            String jsonResponse = buildTestStatusJson();
            DEBUG_PRINT(PSTR("[HTTP] /setdata.cmd json response: %s\n"), jsonResponse.c_str());
            httpServer.send(200, "application/json", jsonResponse);
    }

    

}

void updateClientStart() {
    DEBUG_PRINT("Update started");
}

void updateClientProgress(int cur, int total) {
    DEBUG_PRINT("Update progress: %d/%d\n", cur, total);
}

void updateClientEnd() {
    setSetting(SETTING_OTA_MODE, "0");
    saveSettings(true);
    DEBUG_PRINT("Update finished");
}

void onUpdateError(int err) {
    DEBUG_PRINT("Update error: %d\n", err);
    // startUpdateCheck();
}

void startUpdateCheck() {
    // Prevent multiple simultaneous update checks
    if (updateState != IDLE) {
        DEBUG_PRINT("Update already in progress, skipping check\n");
        return;
    }

    if (updateClient != nullptr) {
        delete updateClient;
    }
    if (secureClient != nullptr) {
        delete secureClient;
    }

    updateClient = new HTTPClient();
    secureClient = new WiFiClientSecure();
    secureClient->setInsecure();

    ESPhttpUpdate.onStart(updateClientStart);
    ESPhttpUpdate.onError(onUpdateError);
    ESPhttpUpdate.onEnd(updateClientEnd);

    updateState = CHECKING;
    updateCheckStartTime = millis(); // Start timeout timer
    DEBUG_PRINT("Update check initiated\n");
}

void handleUpdateState() {
    if (!updateClient) return;

    // Check for timeout - abort if taking too long
    unsigned long elapsed = millis() - updateCheckStartTime;
    if (elapsed > UPDATE_CHECK_TIMEOUT && updateState == CHECKING) {
        DEBUG_PRINT("Update check timeout after %lu ms\n", elapsed);
        updateState = IDLE;
        if (updateClient) {
            updateClient->end();
            delete updateClient;
            updateClient = nullptr;
        }
        if (secureClient) {
            delete secureClient;
            secureClient = nullptr;
        }
        return;
    }

    if (elapsed > UPDATE_DOWNLOAD_TIMEOUT && updateState == DOWNLOADING) {
        DEBUG_PRINT("Update download timeout after %lu ms\n", elapsed);
        updateState = IDLE;
        if (updateClient) {
            updateClient->end();
            delete updateClient;
            updateClient = nullptr;
        }
        if (secureClient) {
            delete secureClient;
            secureClient = nullptr;
        }
        return;
    }

    switch (updateState) {
        case CHECKING: {
            DEBUG_PRINT("Checking for updates...\n");
            deviceId = getSetting(SETTING_DEVICE_ID);
            String versionUrl = "https://receiver.bharatsmr.com/api/bsh/update?entityId=" + 
                            String(deviceId) + "&version=" + APP_VERSION + "&entityType=" + ENTITY_TYPE;

            DEBUG_PRINT("Starting update check: %s\n", versionUrl.c_str());
            
            // Set timeout BEFORE beginning connection
            updateClient->setTimeout(UPDATE_CHECK_TIMEOUT);
            updateClient->begin(*secureClient, versionUrl);
            

            int httpCode = updateClient->GET();  // This sends the request and gets response
            DEBUG_PRINT("HTTP code: %d\n", httpCode);
            
            if (httpCode > 0) {
                if (httpCode == HTTP_CODE_OK) {
                    String payload = updateClient->getString();
                    DEBUG_PRINT("Update response: %s\n", payload.c_str());

                    DynamicJsonDocument doc(1024);
                    DeserializationError error = deserializeJson(doc, payload);
                    
                    if (!error) {
                        String message = doc["message"];
                        if (message.indexOf("No update found") == -1) {
                            bool success = doc["success"];
                            String downloadLink = doc["downloadLink"];
                            
                            if (success && downloadLink != "") {
                                String newVersion = extractVersionFromDownloadLink(downloadLink);
                                
                                DEBUG_PRINT("Starting download from: %s\n", downloadLink.c_str());
                       
                                // Clean up old client and create new one for download
                                updateClient->end();
                                delete updateClient;
                                updateClient = new HTTPClient();
                                updateClient->setTimeout(UPDATE_DOWNLOAD_TIMEOUT);
                                updateClient->begin(*secureClient, downloadLink);

                                // Stop server to free up resources for download
                                httpServer.stop();
                                delay(50);
                                
                                updateState = DOWNLOADING;
                                // Perform the update - this will block, but only after confirming file exists
                                int updateResult = ESPhttpUpdate.update(*updateClient, downloadLink);
                                
                                DEBUG_PRINT("Update result: %d\n", updateResult);
                                updateState = IDLE;
                            } else {
                                DEBUG_PRINT("Invalid success or downloadLink\n");
                                updateState = IDLE;
                            }
                        } else {
                            DEBUG_PRINT("No update available\n");
                            updateState = IDLE;
                        }
                    } else {
                        DEBUG_PRINT("JSON parse error\n");
                        updateState = IDLE;
                    }
                } else {
                    DEBUG_PRINT("HTTP error code: %d\n", httpCode);
                    updateState = IDLE;
                }
            } else {
                DEBUG_PRINT("HTTP request failed\n");
                updateState = IDLE;
            }
            
            // Cleanup
            if (updateClient) {
                updateClient->end();
                delete updateClient;
                updateClient = nullptr;
            }
            if (secureClient) {
                delete secureClient;
                secureClient = nullptr;
            }
            break;
        }

        default:
            break;
    }
}

void handleTestStatusHandler(){
        handleTestStatus(true);
}

void setupAndStartServer(){
    // httpServer.on("/", handleRoot);
    httpServer.on("/setdata.cmd", Get_Wifi_Data);
    httpServer.on("/getnetwork.cmd", Set_Networks);
    
    httpServer.on("/teststatus", handleTestStatusHandler); // Add this new endpoint
    httpServer.begin();
}

void httpSetup(){
    // if(!_is_wifiAPMode()) return;

      otaTicker.attach(120, []() {  // 600 seconds = 10 minutes
        _ota_check_pending = true;
    });


    DEBUG_PRINT("UPDATE VERSION: %s\n", APP_VERSION);
    
    if(getSetting(SETTING_OTA_MODE, "0").toInt() == 0){
        setupAndStartServer();
    }else{
        DEBUG_PRINT("OTA Mode Enabled, HTTP Server not started\n");
        startUpdateCheck();
    }

    #if ELEGANT_OTA_SUPPORT
    if(getSetting(SETTINGS_ENABLE_ELEGANT_OTA, false).toInt()) elegantotaBegin(httpServer);
    #endif


    loopRegister(httpLoop);
}

void httpLoop() {
  static int lastChecked = 0;
  static unsigned long lastTestDebugAt = 0;
  
  if (_ota_check_pending && WiFi.isConnected()) {
      _ota_check_pending = false;
      startUpdateCheck();
  }

  httpServer.handleClient();

  // Handle scheduled restart safely
  if (restartScheduled && millis() >= restartTime) {
      DEBUG_PRINT(PSTR("[WIFI TEST] Performing scheduled restart\n"));
      deferredReset(5000, CUSTOM_RESET_WIFI_CONFIG);
      restartScheduled = 0;
      return;
  }
  
  if (wifiTestInProgress) {
      wl_status_t st = WiFi.status();
      if (millis() - lastTestDebugAt > 1000) {
          lastTestDebugAt = millis();
          DEBUG_PRINT(PSTR("[WIFI TEST] running... status=%d elapsed=%lums ssid=%s\n"), (int)st, millis() - wifiTestStartTime, pendingSSID.c_str());
      }
      processWifiTestStatusNow();
  }
  
  if (restartScheduled) return;

  // Process update state - this should happen regardless of AP mode
  // but only if WiFi is actually connected
  if (WiFi.isConnected() && updateState != IDLE) {
      handleUpdateState();
  }
}

void processWifiTestStatusNow() {
    if (!wifiTestInProgress) return;

    wl_status_t st = WiFi.status();
    unsigned long elapsed = millis() - wifiTestStartTime;
    if (st == WL_CONNECTED) {
        String connectedSsid = WiFi.SSID();
        if (connectedSsid.length() == 0 || connectedSsid == pendingSSID) {
            wifiTestResult = true;
            wifiTestInProgress = false;
            wifiTestState = WIFI_TEST_SUCCESS;

            setSetting("ssid1", pendingSSID);
            setSetting("pass1", pendingPassword);
            setSetting("confst", true);
            saveSettings(true);

            testStatusMessage = "Data Received. ESP will restart.";
            restartScheduled = true;
            restartTime = millis() + 5000;
            _is_wifiAPMode(true);
            DEBUG_PRINT(PSTR("[WIFI TEST] PASS: connected to %s, restart scheduled\n"), connectedSsid.c_str());
        } else {
            DEBUG_PRINT(PSTR("[WIFI TEST] waiting, connected to different SSID: %s\n"), connectedSsid.c_str());
        }
    } else if (st == WL_NO_SSID_AVAIL && elapsed > 3000) {
        wifiTestResult = false;
        wifiTestInProgress = false;
        wifiTestState = WIFI_TEST_FAILED;
        testStatusMessage = "NETWORK NOT FOUND! WiFi network '" + pendingSSID + "' not found.";
        WiFi.disconnect(false);
        _is_wifiAPMode(true);
        DEBUG_PRINT(PSTR("[WIFI TEST] FAIL: network not found for %s\n"), pendingSSID.c_str());
    } else if (st == WL_CONNECT_FAILED && elapsed > 12000) {
        wifiTestResult = false;
        wifiTestInProgress = false;
        wifiTestState = WIFI_TEST_FAILED;
        testStatusMessage = "FAILED! Could not connect to " + pendingSSID + ". Please check credentials.";
        WiFi.disconnect(false);
        _is_wifiAPMode(true);
        DEBUG_PRINT(PSTR("[WIFI TEST] FAIL: status=%d message=%s\n"), (int)st, testStatusMessage.c_str());
    } else if (elapsed > WIFI_TEST_TIMEOUT) {
        wifiTestResult = false;
        wifiTestInProgress = false;
        wifiTestState = WIFI_TEST_FAILED;
        testStatusMessage = "FAILED! Timed out while connecting to " + pendingSSID + ". Please retry.";
        WiFi.disconnect(false);
        _is_wifiAPMode(true);
        DEBUG_PRINT(PSTR("[WIFI TEST] FAIL: timeout after %lums\n"), WIFI_TEST_TIMEOUT);
    }
}

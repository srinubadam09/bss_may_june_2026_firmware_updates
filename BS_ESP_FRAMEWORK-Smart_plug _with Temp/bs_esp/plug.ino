#include "all.h"
// 👈 LONG PRESS AP MODE FLAGS
unsigned long forceAPModeUntil = 0;  // Timestamp when forced AP ends
#define LONG_PRESS_AP_DURATION 300000UL   // 5 minutes
#define AP_TRIGGER_HOLD_MS 10000UL        // 10 seconds (enter AP mode)
#define PORTAL_TRIGGER_HOLD_MS 30000UL    // 30 seconds (enable captive portal window)
#define FACTORY_RESET_HOLD_MS 60000UL     // 60 seconds (keep above AP trigger)

// WiFi connecting status from wifi2.ino
extern bool _wifi_connecting;

#if defined(BSS_SMART_PLUG)


#define LED1_PIN 12  // Green LED pin
#define LED2_PIN 13  // Red LED pin

void sendRelayStateToMQTT(const char* statusMessage) {
  StaticJsonDocument<200> doc;

  doc["entityId"] = DEVICE_ID();  //BSP00000002
  doc["relayState"] = getRelayStatus(1) ? "ON" : "OFF";
  doc["statusMessage"] = statusMessage;

  String output;
  serializeJson(doc, output);

  if (mqttConnected()) {
    mqtt_publish("smart-switch/status", output.c_str());
    DEBUG_PRINT("Relay state published: %s\n", output);
    // DEBUG_PRINT(output);
    
  } else {
    DEBUG_PRINT("Relay state not published: \n");
  }
}

void buttonProcess() {
    static unsigned long lastDebounceTime = 0;
    static unsigned long debounceDelay = 50; // Debounce delay of 50 milliseconds
    static bool buttonState = HIGH; // Initial state of the button
    static bool lastButtonState = HIGH; // Previous state of the button
    static unsigned long pressStartTime = 0;
    static bool longPressDetected = false;
    static bool portalPressDetected = false;
    static bool longLongPressDetected = false;
  
    bool reading = digitalRead(BUTTON1_PIN);
  
    if (reading != lastButtonState) {
      lastDebounceTime = millis();
    }
  
    if ((millis() - lastDebounceTime) > debounceDelay) {
      if (reading != buttonState) {
        buttonState = reading;
  
        if (buttonState == LOW) {
          pressStartTime = millis();
          longPressDetected = false;
          portalPressDetected = false;
          longLongPressDetected = false;
        } else {
          unsigned long pressDuration = millis() - pressStartTime;
  
          if (!longLongPressDetected && pressDuration >= FACTORY_RESET_HOLD_MS) {
            // Long long press detected
            DEBUG_PRINT("Long long press detected\n");
            longLongPressDetected = true;
            // Add your long long press action here
          } else if (pressDuration < 5000) {
            // Short press detected
            DEBUG_PRINT("Short press detected\n");
            // toggleRelayState();
            relayUpdate(1, !relayStatus(1), RELAY_ONOFF_CAUSE_BUTTON); // Toggle relay state
            sendRelayStateToMQTT("Button press");
          } else {
            if (!longPressDetected && pressDuration >= AP_TRIGGER_HOLD_MS) {
              // Long press detected
              DEBUG_PRINT("Long press detected\n");
              longPressDetected = true;
              disableOfflineTimer();
              createLongAP(true);
              DEBUG_PRINT("LONG PRESS -> AP MODE enabled at 10s hold\n");
            }
            if (!portalPressDetected && pressDuration >= PORTAL_TRIGGER_HOLD_MS) {
              DEBUG_PRINT("Portal long press detected\n");
              portalPressDetected = true;
              forceAPModeUntil = millis() + LONG_PRESS_AP_DURATION;
              disableOfflineTimer();
              createLongAP(true);
              DEBUG_PRINT("LONG PRESS -> 5 MIN CAPTIVE PORTAL WINDOW until %lums\n", forceAPModeUntil);
            }
          }
        }
      }
    }
  
    if (buttonState == LOW) {
      unsigned long pressDuration = millis() - pressStartTime;
  
      if (!longLongPressDetected && pressDuration >= FACTORY_RESET_HOLD_MS) {
        // Long long press detected
        DEBUG_PRINT("Long long press detected\n");
        longLongPressDetected = true;
        if(!getSetting(SETTING_FACTORY_MODE, "0").toInt()) settingFactoryReset();
      } else {
        if (!longPressDetected && pressDuration >= AP_TRIGGER_HOLD_MS) {
        // Long press detected
        DEBUG_PRINT("Long press detected\n");
        longPressDetected = true;
        disableOfflineTimer();
        createLongAP(true);
        DEBUG_PRINT("LONG PRESS -> AP MODE enabled at 10s hold\n");
        }
        if (!portalPressDetected && pressDuration >= PORTAL_TRIGGER_HOLD_MS) {
          DEBUG_PRINT("Portal long press detected\n");
          portalPressDetected = true;
          forceAPModeUntil = millis() + LONG_PRESS_AP_DURATION;
          disableOfflineTimer();
          createLongAP(true);
          DEBUG_PRINT("LONG PRESS -> 5 MIN CAPTIVE PORTAL WINDOW until %lums\n", forceAPModeUntil);
        }
      }
    }
  
    lastButtonState = reading;
  }

void handleLEDs() {
  static unsigned long lastMillis = 0;
  static int blinkInterval = 500;  // 👈 DEFAULT 500ms (WiFi checking)
  static bool firstRun = true;
  
  // Execute immediately on first run, then check interval
  if (firstRun || millis() - lastMillis >= blinkInterval) {
    firstRun = false;
    lastMillis = millis();
    
    // PRIORITY 1: 30s portal window -> fastest blink
    if (forceAPModeUntil && millis() < forceAPModeUntil) {
      blinkInterval = 70;
      if (relayStatus(1)) {
        digitalWrite(LED1_PIN, !digitalRead(LED1_PIN));  // Toggle GREEN
        digitalWrite(LED2_PIN, LOW);                      // RED OFF
      } else {
        digitalWrite(LED2_PIN, !digitalRead(LED2_PIN));  // Toggle RED
        digitalWrite(LED1_PIN, LOW);                      // GREEN OFF
      }
      return;
    }

    // PRIORITY 2: AP interface active without 30s portal window -> 100ms blink
    if ((WiFi.getMode() & WIFI_AP) == WIFI_AP) {
      blinkInterval = 100;
      if (relayStatus(1)) {
        digitalWrite(LED1_PIN, !digitalRead(LED1_PIN));  // Toggle GREEN
        digitalWrite(LED2_PIN, LOW);                      // RED OFF
      } else {
        digitalWrite(LED2_PIN, !digitalRead(LED2_PIN));  // Toggle RED
        digitalWrite(LED1_PIN, LOW);                      // GREEN OFF
      }
      return;
    }
    
    // PRIORITY 3: WIFI CONNECTED -> steady LED
    if (wifiConnected()) {
      blinkInterval = 0;  // Steady
      digitalWrite(LED1_PIN, relayStatus(1) ? HIGH : LOW);
      digitalWrite(LED2_PIN, relayStatus(1) ? LOW : HIGH);
      return;
    }
    
    // PRIORITY 4: all other states -> 500ms blink
    blinkInterval = 500;  // 500ms BLINK
    if (relayStatus(1)) {
      digitalWrite(LED1_PIN, !digitalRead(LED1_PIN));    // Toggle GREEN
      digitalWrite(LED2_PIN, LOW);                        // RED OFF
    } else {
      digitalWrite(LED2_PIN, !digitalRead(LED2_PIN));    // Toggle RED
      digitalWrite(LED1_PIN, LOW);                        // GREEN OFF
    }
  }
}


bool publishBootData() {
  // Create a StaticJsonDocument
  StaticJsonDocument<200> doc;

  // Populate the JSON document
  doc["DeviceID"] = getSetting(SETTING_DEVICE_ID, "BSP000000");
  doc["Version"] = APP_VERSION;
  
  // Serialize JSON to a string
  char jsonBuffer[512];
  serializeJson(doc, jsonBuffer);

  // Publish JSON data to the MQTT topic
  if (mqtt_publish("smart-switch/boot-data", jsonBuffer)) {
    DEBUG_PRINT("Boot data Published: %s\n", jsonBuffer);
    // DEBUG_PRINT(jsonBuffer);
    return true;

  }
  DEBUG_PRINT("Boot data Publish failed\n");
  return false;
}

// String getFormattedTime() {
//   unsigned long ms = millis() % 1000;  // Get milliseconds
//   time_t currentTime = now();  // Get the current time using the Time library
//   char timeBuffer[20];
  
//   snprintf(timeBuffer, sizeof(timeBuffer), "%02d:%02d:%02d.%03lu", hour(currentTime), minute(currentTime), second(currentTime), ms);
//   return String(timeBuffer);
// }

float calculateTimeDifference(String startTime, String endTime) {
  int startHours = startTime.substring(0, 2).toInt();
  int startMinutes = startTime.substring(3, 5).toInt();
  int startSeconds = startTime.substring(6, 8).toInt();
  int startMillis = startTime.substring(9, 12).toInt();

  int endHours = endTime.substring(0, 2).toInt();
  int endMinutes = endTime.substring(3, 5).toInt();
  int endSeconds = endTime.substring(6, 8).toInt();
  int endMillis = endTime.substring(9, 12).toInt();

  unsigned long startTimeInMillis = startHours * 3600000 + startMinutes * 60000 + startSeconds * 1000 + startMillis;
  unsigned long endTimeInMillis = endHours * 3600000 + endMinutes * 60000 + endSeconds * 1000 + endMillis;

  unsigned long timeDifferenceMillis = endTimeInMillis - startTimeInMillis;
  return timeDifferenceMillis / 1000.0;  // Convert to seconds
}

bool sendRelayStateToMQTT_withTime(int connectionTime, const char* statusMessage) {
  StaticJsonDocument<200> doc;

  doc["entityId"] = DEVICE_ID();  // BSP00000002
  doc["relayState"] = getRelayStatus(1) ? "ON" : "OFF";
  doc["ReconnectTime"] = String(connectionTime); 
  doc["statusMessage"] = statusMessage;  

  String output;
  serializeJson(doc, output);

  if (mqttConnected()) {
    mqtt_publish("smart-switch/status", output.c_str());
    DEBUG_PRINT("Relay state published: %s\n", output);
    // DEBUG_PRINT(output);
    return true;
  } else {
    DEBUG_PRINT("Relay state not published: \n");
  }

  return false;
}

void reportBootData() {
  static bool _bootDataSent = false;
  static unsigned long StartTimeStr = millis();  // Store the time when booted
  static unsigned long EndTimeStr;

  if (!_bootDataSent && mqttConnected()) {
    DEBUG_PRINT("Boot data not sent yet, preparing to send...\n");
    EndTimeStr = millis();  // Store the time when connected
    int connectionTime = (EndTimeStr - StartTimeStr) / 1000;  // Calculate the time difference in seconds
    DEBUG_PRINT("Connection time: %d seconds\n", connectionTime);
    if (publishBootData() && sendRelayStateToMQTT_withTime(connectionTime, "Device started")) {
      _bootDataSent = true;
    }
  }
  static bool wasConnected = false;
  if (mqttConnected())
  {
    if (!wasConnected && _bootDataSent)
    {
      // Network was just reconnected
      sendRelayStateToMQTT("Network Reconnected");
    }
    wasConnected = true;
  }
  else
  {
    wasConnected = false;
  }
}

void retrieveOldSettings(){
  // if(getSetting(SETTING_IMPORT_DONE, false)) return;
  // Retrieve old settings from EEPROM
  EEPROM.begin(512);
  String WiFi_SSID = "";
  String WiFi_Password = "";
  for (int i = 0; i < 32; ++i) {
      WiFi_SSID += char(EEPROM.read(i));
  }

  for (int i = 32; i < 96; ++i) {
      WiFi_Password += char(EEPROM.read(i));
  }

  DEBUG_PRINT(PSTR("\n[EEPROM] Importing WiFi settings from EEPROM: SSID: %s, Password: %s\n"), WiFi_SSID.c_str(), WiFi_Password.c_str());
  bool tempRelayStatus = EEPROM.read(100);
  DEBUG_PRINT(PSTR("[EEPROM] Importing Relay status from EEPROM: %d\n"), tempRelayStatus);
  bool disable_redirection = EEPROM.read(200)==1;
  DEBUG_PRINT(PSTR("[EEPROM] Importing disable redirection from EEPROM: %d\n"), disable_redirection);

  int addr = 200;           // Start address in EEPROM
  char storedDeviceId[15];  
  int i = 0;
  while (EEPROM.read(addr + i) != '\0' && i < sizeof(storedDeviceId) - 1) {
    storedDeviceId[i++] = EEPROM.read(addr + i);
  }
  storedDeviceId[i] = '\0';  // Null-terminate the string

  DEBUG_PRINT(PSTR("[EEPROM] Importing Device ID from EEPROM: %s\n"), storedDeviceId);

  float tempPowerEnergyTotal = 0.0;

  EEPROM.get(405, tempPowerEnergyTotal);
  DEBUG_PRINT(PSTR("[EEPROM] Importing Power Energy Total from EEPROM: %.2f\n"), tempPowerEnergyTotal);
  EEPROM.end();

  if(((WiFi_SSID.length() == 32) && (WiFi_SSID[0]==0xFF) && (WiFi_SSID[(WiFi_SSID.length()/2)-1]==0xFF) && (WiFi_SSID[WiFi_SSID.length()-1]==0xFF)) || WiFi_SSID == ""){
    DEBUG_PRINT(PSTR("[EEPROM] No valid WiFi settings found in EEPROM, skipping import.\n"));
    setSetting(SETTING_IMPORT_DONE, true); // Mark that import is done
    saveSettings(true);
    return;
  }else{
    setSetting("ssid1", WiFi_SSID);
    setSetting("pass1", WiFi_Password);
  }

  // Relay restore logic reads relay1/relay2... keys, so store slot-1 state in relay1.
  setSetting("relay1", tempRelayStatus);
  // setSetting(SETTINGS_DISABLE_REDIRECTION, disable_redirection);
  if (((storedDeviceId[0] == 'B') || (storedDeviceId[0] == 'b')) && ((storedDeviceId[1] == 'S') || (storedDeviceId[0] == 's')))
  setSetting(SETTING_DEVICE_ID, String(storedDeviceId));
  if(tempPowerEnergyTotal>0 && tempPowerEnergyTotal < 10000) setSetting(SETTING_POWER_ENERGY_TOTAL, String(tempPowerEnergyTotal * 1000 * 60)); // Convert kWh to Wh and store in minutes
  setSetting(SETTING_IMPORT_DONE, true); // Mark that import is done

  setSetting(SETTING_CONFIG_MODE, 0); //disable config mode
  setSetting("confst", false);
  
  saveSettings(true);

}

void plugSetup(){

  //   if(!getSetting(SETTING_IMPORT_DONE, 0).toInt()) {
  //    retrieveOldSettings();
  //  }

    pinMode(LED1_PIN, OUTPUT);
    pinMode(LED2_PIN, OUTPUT);
    pinMode(BUTTON1_PIN, INPUT_PULLUP); // Set button pin as input with pull-up resistor
    
    // 👈 IMMEDIATE LED STATE on startup
    digitalWrite(LED1_PIN, LOW);
    digitalWrite(LED2_PIN, LOW);

    webServerSetup();

    loopRegister(plugLoop);
}

void plugLoop(){

    
  handleLEDs();
  reportBootData();

    // handleLEDs();
    buttonProcess();

}

#endif

#include "JustWifi.h"
#include <lwip/netif.h>
#include <lwip/etharp.h>
#include "all.h"
// bool portalActive = false;
uint8_t wifiConnectCount=0;
// NOTE: Due to the wifi sleep issue - https://github.com/esp8266/Arduino/issues/2330. We are using this.
extern uint8_t ping_should_stop;
bool _wifi_connecting = false;
// extern void pingFault(void);
unsigned long last_sent_gratuitous_arp = 0;
bool _wifi_hard_reset_flag = false;

bool AP_flag = false;

#if defined(VIRTUAL_SWITCH)
static const unsigned long VSW_WIFI_CHECK_INTERVAL_MS = 30000UL;   // 30 seconds
static const unsigned long VSW_AP_HOLD_INTERVAL_MS = 180000UL;     // 3 minutes
static unsigned long vsw_disconnected_since = 0;
static unsigned long vsw_ap_started_at = 0;
static bool vsw_ap_window_active = false;
#endif

void _is_wifiAPMode(bool status){
    AP_flag=status;
}

bool _is_wifiAPMode(){
    return AP_flag;
}


String getIP() {
    if (WiFi.getMode() == WIFI_AP) {
        return WiFi.softAPIP().toString();
    }
    return WiFi.localIP().toString();
}

String getNetwork() {
    if (WiFi.getMode() == WIFI_AP) {
        return jw.getAPSSID();
    }
    return WiFi.SSID();
}

double wifiDistance(int rssi) {
    double exponent = (double)(WIFI_RSSI_1M - rssi) / WIFI_PROPAGATION_CONST / 10.0;
    return round(pow(10, exponent));
}

void wifiRegister(wifi_callback_f callback) {
    jw.subscribe(callback);
}

void wifiReconnectCheck() {
    // This function is called only once in wifiConfigure
    // and wifiConfigure is called mostly once in the begining and otherwise int i = 0;
    // aftere config parse
    jw.setReconnectTimeout(WIFI_RECONNECT_INTERVAL);
}

void wifiReconnectCheck(int time) {
    jw.setReconnectTimeout(time);
}

void resetConnectionTimeout() {
    DEBUG_PRINT(PSTR("[DEBUG] RESETTING CONNECTION TIMEOUT \n"));
    jw.resetReconnectTimeout();
}

bool createLongAP(bool withDelay) {
    jw.disconnect();
    // delay(100);
    if (withDelay) {
        // Sometimes its not disconnecting and resulting into AP + STA mode. Thats why using delay(100);
        delay(100);
    }
    // jw.setSoftAP(getSetting("hostname", HOSTNAME).c_str(), NULL);
    // jw.setSoftAP(getSetting("hostname", HOSTNAME).c_str(), NULL, "192.168.4.1", "192.168.4.1", "255.255.0.0");
    wifiReconnectCheck(WIFI_RECONNECT_LONG_INTERVAL);
    resetConnectionTimeout();
    return jw.createAP();
}

void wifiStatus() {
    // delay(200);
    if (WiFi.getMode() == WIFI_AP_STA) {
        // Serial.println("MODE AP + STA");
        DEBUG_PRINT(PSTR("[WIFI] MODE AP + STA --------------------------------\n"));
    } else if (WiFi.getMode() == WIFI_AP) {
        //  Serial.println("MODE AP");
        DEBUG_PRINT(PSTR("[WIFI] MODE AP --------------------------------------\n"));
    } else if (WiFi.getMode() == WIFI_STA) {
        DEBUG_PRINT(PSTR("[WIFI] MODE STA -------------------------------------\n"));
    } else {
        //  Serial.println("MODE OFF");
        DEBUG_PRINT(PSTR("[WIFI] MODE OFF -------------------------------------\n"));
        DEBUG_PRINT(PSTR("[WIFI] No connection\n"));
    }

    if ((WiFi.getMode() & WIFI_AP) == WIFI_AP) {
        DEBUG_PRINT(PSTR("[WIFI] SSID %s\n"), jw.getAPSSID().c_str());
        DEBUG_PRINT(PSTR("[WIFI] PASS %s\n"), getSetting("adminPass", ADMIN_PASS).c_str());
        DEBUG_PRINT(PSTR("[WIFI] IP   %s\n"), WiFi.softAPIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] MAC  %s\n"), WiFi.softAPmacAddress().c_str());
    }

    if ((WiFi.getMode() & WIFI_STA) == WIFI_STA) {
        //  Serial.println("STA SS");
        DEBUG_PRINT(PSTR("[WIFI] SSID %s\n"), WiFi.SSID().c_str());
        DEBUG_PRINT(PSTR("[WIFI] IP   %s\n"), WiFi.localIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] MAC  %s\n"), WiFi.macAddress().c_str());
        DEBUG_PRINT(PSTR("[WIFI] GW   %s\n"), WiFi.gatewayIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] DNS  %s\n"), WiFi.dnsIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] MASK %s\n"), WiFi.subnetMask().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] HOST %s\n"), WiFi.hostname().c_str());
        DEBUG_PRINT(PSTR("[WIFI] Channel %d \n"), WiFi.channel());
        DEBUG_PRINT(PSTR("[WIFI] Bssid %s \n"), WiFi.BSSIDstr().c_str());
        
        // jw.setWifiMode(WIFI_STA);
    }
    DEBUG_PRINT(PSTR("[WIFI] ----------------------------------------------\n"));
}

void resetWifiBeatFlags() {
    // wifi_connected_beat = false;
}

bool _wifiClean(unsigned char num) {
    bool changed = false;

    // guard against invalid numbers
    if (num == 0) num = 1;
    if (num > WIFI_MAX_NETWORKS) num = WIFI_MAX_NETWORKS;

    // Use 1-based indexing to match rest of code
    int i = 1;

    // Clean defined settings until first missing ssid
    for (; i <= num; ++i) {
        if (!hasSetting("ssid" + String(i))) {
            // first non-defined setting -> done
            delSetting("ssid" + String(i));
            break;
        }
        if (!hasSetting("pass" + String(i))) delSetting("pass" + String(i));
        if (!hasSetting("ip" + String(i))) delSetting("ip" + String(i));
        if (!hasSetting("gw" + String(i))) delSetting("gw" + String(i));
        if (!hasSetting("mask" + String(i))) delSetting("mask" + String(i));
        if (!hasSetting("dns" + String(i))) delSetting("dns" + String(i));
    }

    // Delete all remaining configured slots up to WIFI_MAX_NETWORKS
    for (; i <= WIFI_MAX_NETWORKS; ++i) {
        if (hasSetting("ssid" + String(i))) changed = true;
        delSetting("ssid" + String(i));
        delSetting("pass" + String(i));
        delSetting("ip" + String(i));
        delSetting("gw" + String(i));
        delSetting("mask" + String(i));
        delSetting("dns" + String(i));
    }

    return changed;
}


bool wifiConnected() {
    return jw.connected();
}

bool sendGratuitousARP() {
    if (!wifiConnected()) {
        return false;
    }
    bool result = false;
    for (netif* interface = netif_list; interface != nullptr; interface = interface->next) {
        if (
            (interface->flags & NETIF_FLAG_ETHARP)
            && (interface->hwaddr_len == ETHARP_HWADDR_LEN)
        #if LWIP_VERSION_MAJOR == 1
            && (!ip_addr_isany(&interface->ip_addr))
        #else
            && (!ip4_addr_isany_val(*netif_ip4_addr(interface)))
        #endif
            && (interface->flags & NETIF_FLAG_LINK_UP)
            && (interface->flags & NETIF_FLAG_UP)
        ) {
            etharp_gratuitous(interface);
            result = true;
        }
    }
    if(result){
        DEBUG_PRINT(PSTR("Sent Gratuitous ARP %d \n"), result);
    }else{
        DEBUG_PRINT(PSTR("Could not send ARP. Result is false"));
    }
    
    last_sent_gratuitous_arp = millis(); 
    return result;
}

void wifiDisconnect() {
    jw.disconnect();
}

void wifiDisconnectSafe() {
    _wifiConfigure();
    wifiDisconnect();
}


void _wiFiStatusCallback(justwifi_messages_t code, char* parameter) {
    if (code == MESSAGE_SCANNING) {
        DEBUG_PRINT(PSTR("[WIFI] Scanning\n"));
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_SCAN_FAILED) {
        _is_wifiAPMode(false);
        DEBUG_PRINT(PSTR("[WIFI] Scan failed\n"));
    }

    if (code == MESSAGE_NO_NETWORKS) {
        DEBUG_PRINT(PSTR("[WIFI] No networks found\n"));
        // resetLeds();
        // setLedPattern(LED_PAT_CON_ERROR);
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_NO_KNOWN_NETWORKS) {
        DEBUG_PRINT(PSTR("[WIFI] No known networks found\n"));
        // resetLeds();
        // setLedPattern(LED_PAT_CON_ERROR);
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_FOUND_NETWORK) {
        DEBUG_PRINT(PSTR("[WIFI] %s\n"), parameter);
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_CONNECTING) {
        // #if DEVELOPMENT_MODE 
        // Serial.print(millis());
        // Serial.println("Connecting");
        // #endif
        DEBUG_PRINT(PSTR("[WIFI] Connecting to %s\n"), parameter);
        _wifi_connecting = true;
        // DelayCustom(20);
        // resetLeds();
        // ledPattern = 5;
        // setLedPattern(LED_PAT_CONNECTING);
        // dontCheckWiFiStatus = true;
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_CONNECT_WAITING) {
        // too much noise
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_CONNECT_FAILED) {
        DEBUG_PRINT(PSTR("[WIFI] Could not connect to %s\n"), parameter);
        // Need to set it again as
        wifiReconnectCheck();

       
            _wifi_connecting = false;
            _is_wifiAPMode(false);
        
    }

    if (code == MESSAGE_CONNECTED) {
        // Serial.print(millis());
        // Serial.println(" Connected");
        DEBUG_PRINT(PSTR("[WIFI] Connected Wifi \n"));
        // SET WiFi Mode back to STA.
        // jw.setWifiMode(WIFI_STA);
        // Need to set it again as
        wifiReconnectCheck();
        wifiStatus();
        // connectToMqtt();
        // resetLeds();
        // dontCheckWiFiStatus = false;
        // disableWifiLedCheck(false);

        resetWifiBeatFlags();
        // ledPattern = 3;
        // setLedPattern(LED_PAT_WIFICONNECT);
        wifiConnectCount++;
        
        _wifi_connecting = false;
        
        // We are using this
        delay(100);  // FIXME TD-er: See https://github.com/letscontrolit/ESPEasy/issues/1987#issuecomment-451644424
        // startPingAlive();
        // delay(100);
        // THIS IS TRIGGERING DEVICE RESTARTS. Thats why for now not using it.
        // sendGratuitousARP();
        _is_wifiAPMode(false);
        #if LOW_POWER_OPTIMIZATION
        saveNetworkInfoForFasterConnection();
        #endif

    }

    if (code == MESSAGE_ACCESSPOINT_CREATED) {
        DEBUG_PRINT(PSTR("[WIFI] Created Access Point"));
        wifiStatus();
        _is_wifiAPMode(true);
        WiFi.setOutputPower(20.5f);
        // setLedPattern(LED_PAT_SETUPMODE);
        
        _wifi_connecting = false;
    }

    if (code == MESSAGE_DISCONNECTED) {
        DEBUG_PRINT(PSTR("[WIFI] Disconnected\n"));
        // wifi_connected_beat = false;
        // setLedPattern(LED_PAT_CON_ERROR);
        _wifi_connecting = false;
        _is_wifiAPMode(false);
        #if LOW_POWER_OPTIMIZATION
        delateNetworkInfoForFasterConnection();
        #endif
        // _stopPingAlive();
    }

    if (code == MESSAGE_ACCESSPOINT_CREATING) {
        DEBUG_PRINT(PSTR("[WIFI] Creating access point\n"));
        // jw.setSoftAP(getSetting("hostname", HOSTNAME).c_str(), NULL, "192.168.4.1", "192.168.4.1", "255.255.0.0");
        // resetLeds();
        // dontCheckWiFiStatus = false;
        // disableWifiLedCheck(false);
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_ACCESSPOINT_FAILED) {
        DEBUG_PRINT(PSTR("[WIFI] Could not create access point\n"));
        // ledPattern=1;
        // dontCheckWiFiStatus = true;
        // resetLeds();
        // setLedPattern(LED_PAT_CON_ERROR);
        _wifi_connecting = false;
        _is_wifiAPMode(false);
        // _stopPingAlive();
    }
}

void _wifiConfigure() {
    DEBUG_PRINT(PSTR("[DEBUG] Debugging Wifi Configure \n"));
    jw.setHostname(getSetting("host", IDENTIFIER()).c_str());
    jw.setSoftAP(getSetting("host", IDENTIFIER()).c_str());
    jw.setConnectTimeout(WIFI_CONNECT_TIMEOUT);
    wifiReconnectCheck();

    jw.setAPMode(AP_MODE);
    jw.cleanNetworks();

    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    WiFi.setOutputPower(getSetting("wtxp", WIFI_OUTPUT_POWER).toFloat());

    // Clean settings
    _wifiClean(WIFI_MAX_NETWORKS);

    int i;
    for (i = 1; i <= WIFI_MAX_NETWORKS; ++i) {
        String ssid = getSetting("ssid" + String(i));
        if (ssid.length() == 0) break;

        String pass = getSetting("pass" + String(i));
        String ip = getSetting("ip" + String(i));
        String gw = getSetting("gw" + String(i));
        String mask = getSetting("mask" + String(i));
        String dns = getSetting("dns" + String(i));

        // Debug prints to verify values and heap
        DEBUG_PRINT(PSTR("[WIFI] slot %d ssid:'%s' pass_len:%d free_heap:%u\n"), i, ssid.c_str(), pass.length(), ESP.getFreeHeap());

        if (ip.length() == 0) {
            jw.addNetwork(ssid.c_str(), pass.c_str());
            DEBUG_PRINT(PSTR("[WIFI] addNetwork(name,pass) called for slot %d\n"), i);
        } else {
            jw.addNetwork(ssid.c_str(), pass.c_str(),
                          ip.c_str(), gw.c_str(), mask.c_str(), dns.c_str());
            DEBUG_PRINT(PSTR("[WIFI] addNetwork(name,pass,ip,gw,mask,dns) called for slot %d\n"), i);
        }

        DEBUG_PRINT(PSTR("[WIFI] free heap after addNetwork: %u\n"), ESP.getFreeHeap());
    }

    jw.scanNetworks(getSetting("wifiScan", WIFI_SCAN_NETWORKS).toInt() == 1 && i > 1);

    // Run direct connect test in debug builds to validate each stored network
    #if DEBUG_ENABLE && !defined(BSS_SMART_PLUG)
    debugConnectNetworks(); // <-- tries WiFi.begin() for each SSID and reports results
    #endif
}

// New helper: try direct connection to each configured SSID to validate credentials & reachability
void debugConnectNetworks() {
    DEBUG_PRINT(PSTR("[WIFI-DEBUG] Starting direct connect test for configured networks\n"));
    for (int i = 1; i <= WIFI_MAX_NETWORKS; ++i) {
        String ssid = getSetting("ssid" + String(i));
        if (ssid.length() == 0) break;
        String pass = getSetting("pass" + String(i));

        DEBUG_PRINT(PSTR("[WIFI-DEBUG] Testing slot %d: '%s' (pass_len=%d) free_heap:%u\n"), i, ssid.c_str(), pass.length(), ESP.getFreeHeap());

        // Use WiFi direct connect to verify credentials (short timeout)
        WiFi.disconnect(true);
        delay(200);
        WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : NULL);

        unsigned long start = millis();
        bool ok = false;
        while (millis() - start < 10000) { // 10s timeout per network
            if (WiFi.status() == WL_CONNECTED) { ok = true; break; }
            delay(200);
        }

        if (ok) {
            DEBUG_PRINT(PSTR("[WIFI-DEBUG] Connected to '%s' rssi=%d ip=%s free_heap:%u\n"), ssid.c_str(), WiFi.RSSI(), WiFi.localIP().toString().c_str(), ESP.getFreeHeap());
            // disconnect and continue testing others
            WiFi.disconnect();
            delay(200);
        } else {
            DEBUG_PRINT(PSTR("[WIFI-DEBUG] FAILED to connect to '%s' (status=%d) free_heap:%u\n"), ssid.c_str(), WiFi.status(), ESP.getFreeHeap());
        }

        delay(200);
    }
    DEBUG_PRINT(PSTR("[WIFI-DEBUG] Direct connect test finished\n"));
}

void _wifiScanFix() {
    int result = WiFi.scanComplete();
    if (result == -2 || result == 0) {
        DEBUG_PRINT(PSTR("[WIFI] AP Scan failed, scan result : %d \n"), result);
        // WiFi.scanDelete();
        WiFi.scanNetworks(true);
    }

 
}

void wifiScanSetup() {
    _wifiScanFix();
}

void wifi2Setup(){

   #if defined(BSS_SMART_PLUG)
   if(!getSetting(SETTING_IMPORT_DONE, 0).toInt()) {
     retrieveOldSettings();
   }
   #endif

    wifiScanSetup();
    WiFi.setSleepMode(WIFI_NONE_SLEEP);

    if(WiFi.getMode() == WIFI_OFF) {
        WiFi.enableSTA(true);
    }

    _wifiConfigure();

    wifiRegister(_wiFiStatusCallback);
    loopRegister(wifi2Loop);
}

void wifi2Loop() {
    jw.loop();

#if defined(VIRTUAL_SWITCH)
    unsigned long now = millis();

    if (wifiConnected()) {
        // Reset cycle once STA reconnects.
        if (vsw_ap_window_active) {
            DEBUG_PRINT(PSTR("[VSW] WiFi restored, ending AP window\n"));
        }
        vsw_disconnected_since = 0;
        vsw_ap_started_at = 0;
        vsw_ap_window_active = false;
        // Keep normal reconnect policy after recovery.
        wifiReconnectCheck(WIFI_RECONNECT_INTERVAL);
    } else {
        if (vsw_disconnected_since == 0) {
            vsw_disconnected_since = now;
            wifiReconnectCheck(VSW_WIFI_CHECK_INTERVAL_MS);
            DEBUG_PRINT(PSTR("[VSW] WiFi disconnected, retry window started (30s)\n"));
        }

        if (!vsw_ap_window_active && (now - vsw_disconnected_since >= VSW_WIFI_CHECK_INTERVAL_MS)) {
            // Could not reconnect within 30s -> open AP for 3 minutes.
            DEBUG_PRINT(PSTR("[VSW] No WiFi for 30s, entering AP mode for 3 minutes\n"));
            jw.setAPMode(AP_MODE_ALONE);
            createLongAP(true);
            vsw_ap_window_active = true;
            vsw_ap_started_at = now;
        }

        if (vsw_ap_window_active && (now - vsw_ap_started_at >= VSW_AP_HOLD_INTERVAL_MS)) {
            // AP window ended -> return to STA retry flow.
            DEBUG_PRINT(PSTR("[VSW] AP window ended, returning to WiFi retry mode\n"));
            jw.setAPMode(AP_MODE);
            wifiDisconnectSafe();
            wifiReconnectCheck(VSW_WIFI_CHECK_INTERVAL_MS);
            vsw_ap_window_active = false;
            vsw_disconnected_since = now;
            vsw_ap_started_at = 0;
        }
    }
#endif

    // Gratuitous arp
    // https://github.com/esp8266/Arduino/issues/5998
    if (millis() - last_sent_gratuitous_arp > GRATUITIOUS_ARP_DELAY) {
        sendGratuitousARP();
    }
    if(_wifi_hard_reset_flag){
        DEBUG_PRINT("Hard RESETTING THE WIFI \n");
        _wifi_hard_reset_flag = false;
        wifiDisconnectSafe();
        jw.turnOff();
        jw.turnOn();
    }

}

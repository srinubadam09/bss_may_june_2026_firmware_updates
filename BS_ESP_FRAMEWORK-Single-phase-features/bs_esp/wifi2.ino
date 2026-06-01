#include "JustWifi.h"
#include <lwip/netif.h>
#include <lwip/etharp.h>
#include <SPI.h>
#ifdef MAX_SOCK_NUM
#undef MAX_SOCK_NUM
#endif
#ifdef UDP_TX_PACKET_MAX_SIZE
#undef UDP_TX_PACKET_MAX_SIZE
#endif
#include <Ethernet.h>
#include "all.h"

uint8_t wifiConnectCount = 0;
// NOTE: Due to the wifi sleep issue - https://github.com/esp8266/Arduino/issues/2330. We are using this.
extern uint8_t ping_should_stop;
bool _wifi_connecting = false;
// extern void pingFault(void);
unsigned long last_sent_gratuitous_arp = 0;
bool _wifi_hard_reset_flag = false;

bool AP_flag = false;
bool _ethernet_started = false;
bool _ethernet_connected = false;
bool _wifi_suspended_for_ethernet = false;
bool _ethernet_retry_enabled = false;
bool _ethernet_fallback_pending = false;
uint8_t _ethernet_mac[6] = {0};
unsigned long _ethernet_fallback_requested_at = 0;

void _is_wifiAPMode(bool status){
    AP_flag=status;
}

bool _is_wifiAPMode(){
    return AP_flag;
}

void buildEthernetMac() {
    uint32_t chipId = ESP.getChipId();
    _ethernet_mac[0] = 0x02;
    _ethernet_mac[1] = 0x42;
    _ethernet_mac[2] = 0xAC;
    _ethernet_mac[3] = (chipId >> 16) & 0xFF;
    _ethernet_mac[4] = (chipId >> 8) & 0xFF;
    _ethernet_mac[5] = chipId & 0xFF;
}

void hardwareResetEthernet() {
    if (ETHERNET_RESET_PIN < 0) return;

    pinMode(ETHERNET_RESET_PIN, OUTPUT);
    digitalWrite(ETHERNET_RESET_PIN, LOW);
    delay(100);
    digitalWrite(ETHERNET_RESET_PIN, HIGH);
    delay(250);
}

String ethernetMacAddress() {
    char macString[18];
    snprintf(
        macString,
        sizeof(macString),
        "%02X:%02X:%02X:%02X:%02X:%02X",
        _ethernet_mac[0],
        _ethernet_mac[1],
        _ethernet_mac[2],
        _ethernet_mac[3],
        _ethernet_mac[4],
        _ethernet_mac[5]
    );
    return String(macString);
}

String getMacAddress() {
    if (wifiConnected()) {
        return WiFi.macAddress();
    }
    if ((WiFi.getMode() & WIFI_AP) == WIFI_AP) {
        return WiFi.softAPmacAddress();
    }
    if (_ethernet_started) {
        return ethernetMacAddress();
    }
    return WiFi.macAddress();
}

String getIP() {
    if (wifiConnected()) {
        return WiFi.localIP().toString();
    }
    if (ethernetConnected()) {
        return Ethernet.localIP().toString();
    }
    if ((WiFi.getMode() & WIFI_AP) == WIFI_AP) {
        return WiFi.softAPIP().toString();
    }
    return "";
}

String getNetwork() {
    if (wifiConnected()) {
        return WiFi.SSID();
    }
    if (ethernetConnected()) {
        return "ethernet";
    }
    if ((WiFi.getMode() & WIFI_AP) == WIFI_AP) {
        return jw.getAPSSID();
    }
    return "";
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

void wifiStatus() {
    // delay(200);
    if (WiFi.getMode() == WIFI_AP_STA) {
        DEBUG_PRINT(PSTR("[WIFI] MODE AP + STA --------------------------------\n"));
    } else if (WiFi.getMode() == WIFI_AP) {
        DEBUG_PRINT(PSTR("[WIFI] MODE AP --------------------------------------\n"));
    } else if (WiFi.getMode() == WIFI_STA) {
        DEBUG_PRINT(PSTR("[WIFI] MODE STA -------------------------------------\n"));
    } else {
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
        DEBUG_PRINT(PSTR("[WIFI] SSID %s\n"), WiFi.SSID().c_str());
        DEBUG_PRINT(PSTR("[WIFI] IP   %s\n"), WiFi.localIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] MAC  %s\n"), WiFi.macAddress().c_str());
        DEBUG_PRINT(PSTR("[WIFI] GW   %s\n"), WiFi.gatewayIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] DNS  %s\n"), WiFi.dnsIP().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] MASK %s\n"), WiFi.subnetMask().toString().c_str());
        DEBUG_PRINT(PSTR("[WIFI] HOST %s\n"), WiFi.hostname().c_str());
        DEBUG_PRINT(PSTR("[WIFI] Channel %d \n"), WiFi.channel());
        DEBUG_PRINT(PSTR("[WIFI] Bssid %s \n"), WiFi.BSSIDstr().c_str());
    }
    DEBUG_PRINT(PSTR("[WIFI] ----------------------------------------------\n"));
}

void ethernetStatus() {
    DEBUG_PRINT("[ETH] MAC  %s\n", ethernetMacAddress().c_str());
    DEBUG_PRINT("[ETH] IP   %s\n", Ethernet.localIP().toString().c_str());
    DEBUG_PRINT("[ETH] GW   %s\n", Ethernet.gatewayIP().toString().c_str());
    DEBUG_PRINT("[ETH] DNS  %s\n", Ethernet.dnsServerIP().toString().c_str());
    DEBUG_PRINT("[ETH] MASK %s\n", Ethernet.subnetMask().toString().c_str());
}

void resetWifiBeatFlags() {
    // wifi_connected_beat = false;
}

bool _wifiClean(unsigned char num) {
    bool changed = false;
    int i = 0;

    // Clean defined settings
    while (i < num) {
        // Skip on first non-defined setting
        if (!hasSetting("ssid", i)) {
            delSetting("ssid", i);
            break;
        }

        // Delete empty values
        if (!hasSetting("pass", i)) delSetting("pass", i);
        if (!hasSetting("ip", i)) delSetting("ip", i);
        if (!hasSetting("gw", i)) delSetting("gw", i);
        if (!hasSetting("mask", i)) delSetting("mask", i);
        if (!hasSetting("dns", i)) delSetting("dns", i);

        ++i;
    }

    // Delete all other settings
    while (i < WIFI_MAX_NETWORKS) {
        changed = hasSetting("ssid", i);
        delSetting("ssid", i);
        delSetting("pass", i);
        delSetting("ip", i);
        delSetting("gw", i);
        delSetting("mask", i);
        delSetting("dns", i);
        ++i;
    }

    return changed;
}

bool wifiConnected() {
    return jw.connected();
}

bool ethernetConnected() {
    if (!_ethernet_started) return false;
    if (Ethernet.linkStatus() == LinkOFF) return false;
    return Ethernet.localIP() != INADDR_NONE;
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

bool ethernetBegin() {
    buildEthernetMac();
    hardwareResetEthernet();
    Ethernet.init(ETHERNET_CS_PIN);

    int dhcpResult = Ethernet.begin(_ethernet_mac, 15000, 4000);
    _ethernet_started = dhcpResult == 1;

    if (_ethernet_started) {
        DEBUG_PRINT("[ETH] DHCP OK\n");
        ethernetStatus();
    } else {
        DEBUG_PRINT("[ETH] DHCP FAILED. Link=%d Hardware=%d\n", Ethernet.linkStatus(), Ethernet.hardwareStatus());
    }

    return _ethernet_started;
}

void ethernetSetup() {
    _ethernet_retry_enabled = true;
    ethernetBegin();
}

void enableEthernetFallback() {
    if (_ethernet_retry_enabled) return;

    DEBUG_PRINT("[ETH] ENABLING ETHERNET FALLBACK\n");
    _ethernet_retry_enabled = true;

    if (!_ethernet_started || !ethernetConnected()) {
        ethernetBegin();
    }
}

void scheduleEthernetFallback() {
    if (_ethernet_retry_enabled || _ethernet_fallback_pending || wifiConnected()) return;

    _ethernet_fallback_pending = true;
    _ethernet_fallback_requested_at = millis();
    DEBUG_PRINT("[ETH] WIFI UNAVAILABLE. SCHEDULING ETHERNET FALLBACK.\n");
}

void cancelEthernetFallback() {
    _ethernet_fallback_pending = false;
    _ethernet_fallback_requested_at = 0;
}

void disableEthernetFallback() {
    cancelEthernetFallback();
    if (!_ethernet_retry_enabled) return;

    DEBUG_PRINT("[ETH] DISABLING ETHERNET FALLBACK. WIFI IS ACTIVE.\n");
    _ethernet_retry_enabled = false;
}

void suspendWifiForEthernet() {
    if (_wifi_suspended_for_ethernet) return;

    DEBUG_PRINT("[WIFI] SUSPENDING WIFI. Ethernet is active.\n");
    _wifi_suspended_for_ethernet = true;
    _wifi_connecting = false;
    _is_wifiAPMode(false);
    jw.turnOff();
}

void resumeWifiFromEthernet() {
    if (!_wifi_suspended_for_ethernet) return;

    DEBUG_PRINT("[WIFI] RESUMING WIFI. Ethernet is not active.\n");
    _wifi_suspended_for_ethernet = false;
    jw.turnOn();
    _wifiConfigure();
}

void ethernetLoop() {
    static unsigned long lastReconnectAttempt = 0;

    if (!_ethernet_retry_enabled) return;

    Ethernet.maintain();

    bool connectedNow = ethernetConnected();
    if (connectedNow != _ethernet_connected) {
        _ethernet_connected = connectedNow;
        if (connectedNow) {
            DEBUG_PRINT("[ETH] LINK UP\n");
            ethernetStatus();
        } else {
            DEBUG_PRINT("[ETH] LINK DOWN\n");
        }
    }

    if (!connectedNow && millis() - lastReconnectAttempt >= 5000) {
        lastReconnectAttempt = millis();
        DEBUG_PRINT("[ETH] RETRYING DHCP\n");
        ethernetBegin();
    }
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
        _is_wifiAPMode(false);
        scheduleEthernetFallback();
    }

    if (code == MESSAGE_NO_KNOWN_NETWORKS) {
        DEBUG_PRINT(PSTR("[WIFI] No known networks found\n"));
        _is_wifiAPMode(false);
        scheduleEthernetFallback();
    }

    if (code == MESSAGE_FOUND_NETWORK) {
        DEBUG_PRINT(PSTR("[WIFI] %s\n"), parameter);
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_CONNECTING) {
        DEBUG_PRINT(PSTR("[WIFI] Connecting to %s\n"), parameter);
        _wifi_connecting = true;
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_CONNECT_WAITING) {
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_CONNECT_FAILED) {
        DEBUG_PRINT(PSTR("[WIFI] Could not connect to %s\n"), parameter);
        wifiReconnectCheck();
        _wifi_connecting = false;
        _is_wifiAPMode(false);
        scheduleEthernetFallback();
    }

    if (code == MESSAGE_CONNECTED) {
        DEBUG_PRINT(PSTR("[WIFI] Connected Wifi \n"));
        wifiReconnectCheck();
        wifiStatus();

        resetWifiBeatFlags();
        wifiConnectCount++;
        
        _wifi_connecting = false;
        
        delay(100);
        _is_wifiAPMode(false);
        disableEthernetFallback();
        #if LOW_POWER_OPTIMIZATION
        saveNetworkInfoForFasterConnection();
        #endif

    }

    if (code == MESSAGE_ACCESSPOINT_CREATED) {
        DEBUG_PRINT(PSTR("[WIFI] Created Access Point"));
        wifiStatus();
        _is_wifiAPMode(true);
        
        _wifi_connecting = false;
    }

    if (code == MESSAGE_DISCONNECTED) {
        DEBUG_PRINT(PSTR("[WIFI] Disconnected\n"));
        _wifi_connecting = false;
        _is_wifiAPMode(false);
        scheduleEthernetFallback();
        #if LOW_POWER_OPTIMIZATION
        delateNetworkInfoForFasterConnection();
        #endif
    }

    if (code == MESSAGE_ACCESSPOINT_CREATING) {
        DEBUG_PRINT(PSTR("[WIFI] Creating access point\n"));
        _is_wifiAPMode(false);
    }

    if (code == MESSAGE_ACCESSPOINT_FAILED) {
        DEBUG_PRINT(PSTR("[WIFI] Could not create access point\n"));
        _wifi_connecting = false;
        _is_wifiAPMode(false);
    }
}

void _wifiConfigure() {
    DEBUG_PRINT(PSTR("[DEBUG] Debugging Wifi Configure \n"));
    jw.setHostname(getSetting("hostname", IDENTIFIER()).c_str());
    jw.setSoftAP(getSetting("hostname", IDENTIFIER()).c_str());
    jw.setConnectTimeout(WIFI_CONNECT_TIMEOUT);
    wifiReconnectCheck();
    jw.setAPMode(AP_MODE_ALONE);
    jw.cleanNetworks();


    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    WiFi.setOutputPower(getSetting("wtxp", WIFI_OUTPUT_POWER).toFloat());

    // Clean settings
    _wifiClean(WIFI_MAX_NETWORKS);

    int i;
    for (i = 0; i < WIFI_MAX_NETWORKS; i++) {
        if (getSetting("ssid" + String(i)).length() == 0) break;
        DEBUG_PRINT(PSTR("[DEBUG] %s\n"), getSetting("ssid" + String(i)).c_str());
        uint8_t bssid[6] = {0,0,0,0,0,0};
        uint8_t channel = 0;
        (void) bssid;
        (void) channel;
        
        if (getSetting("ip" + String(i)).length() == 0) {
            jw.addNetwork(
                getSetting("ssid" + String(i)).c_str(),
                getSetting("pass" + String(i)).c_str());

        } else {
            jw.addNetwork(
                getSetting("ssid" + String(i)).c_str(),
                getSetting("pass" + String(i)).c_str(),
                getSetting("ip" + String(i)).c_str(),
                getSetting("gw" + String(i)).c_str(),
                getSetting("mask" + String(i)).c_str(),
                getSetting("dns" + String(i)).c_str());
        }
    }

    // Scan for best network only if we have more than 1 defined and wifiScan is set to true
    jw.scanNetworks(getSetting("wifiScan", WIFI_SCAN_NETWORKS).toInt() == 1 && i > 1);
}

void _wifiScanFix() {
    int result = WiFi.scanComplete();
    if (result == -2 || result == 0) {
        DEBUG_PRINT(PSTR("[WIFI] AP Scan failed, scan result : %d \n"), result);
        WiFi.scanNetworks(true);
    }
}

void wifiScanSetup() {
    _wifiScanFix();
}

void wifi2Setup(){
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
    if (
        _ethernet_fallback_pending
        && !wifiConnected()
        && (millis() - _ethernet_fallback_requested_at >= WIFI_CONNECT_TIMEOUT)
    ) {
        DEBUG_PRINT("[ETH] WIFI TIMEOUT EXPIRED. ENABLING ETHERNET FALLBACK.\n");
        cancelEthernetFallback();
        enableEthernetFallback();
    }

    ethernetLoop();

    if (ethernetConnected() && !wifiConnected()) {
        suspendWifiForEthernet();
    } else if (!ethernetConnected() && _wifi_suspended_for_ethernet) {
        resumeWifiFromEthernet();
    }

    if (_wifi_suspended_for_ethernet) return;

    jw.loop();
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

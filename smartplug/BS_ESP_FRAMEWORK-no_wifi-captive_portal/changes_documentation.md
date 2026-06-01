# Smart Plug Firmware - Complete Documentation

This document provides a comprehensive overview of the web interface, system architecture, and recent stability improvements made to the Smart Plug firmware.

## 1. Web Interface & API Endpoints

The device hosts a built-in web server for control and configuration. Below are the available pages and endpoints:

### User Interface Pages
*   **`/` (Main Control Page):** 
    *   **Function:** Primary dashboard for toggling the plug ON/OFF.
    *   **Displays:** Real-time Power (W), Voltage (V), Current (A), and Power Factor.
    *   **WiFi Info:** Shows the current SSID the device is connected to.
    *   **Links:** Provides deep-links to the Mobile App setup and the Browser-based WiFi setup.
*   **`/getnetwork.cmd` (WiFi Setup):**
    *   **Function:** Scans for available WiFi networks and presents a list to the user.
    *   **Features:** Includes a form to enter a new SSID and Password for configuration via browser.

### API & System Endpoints
*   **`/setdata.cmd`:** 
    *   **Function:** Receives WiFi credentials from the setup form.
    *   **Logic:** Triggers an isolated connection test. If successful, it saves the credentials and schedules a restart.
*   **`/teststatus`:** 
    *   **Function:** Returns a JSON object indicating the progress/result of the WiFi connection test (Testing, Success, or Failed).
*   **`/config`:** 
    *   **Function:** A legacy entry point used by early versions of the app, now unified with the main control page.

---

## 2. Recent Stability & Reliability Changes

The following changes were implemented to address "retrieving wifi configurable credentials" and overall system robustness:

### WiFi Credential Migration (`retrieveOldSettings`)
*   **Improved Extraction:** Fixed bugs where WiFi SSID and Password were not being correctly null-terminated when read from legacy EEPROM sectors.
*   **Pointer Safety:** Fixed undefined behavior in the Device ID reading loop.
*   **Validation:** Fixed a typo in the prefix check (e.g., verifying "BS" prefix) that prevented some valid Device IDs from being imported.

### Connectivity & Network Stability
*   **Removed RSSI Locks:** Eliminated a strict `-75dBm` disconnect threshold that caused unstable behavior in medium-signal environments.
*   **JustWifi Integration:** Cleaned up "dead" connection code in `web.ino` to ensure the `JustWifi` library has exclusive control over the radio, preventing connection loops.
*   **Double Response Fix:** Fixed a bug in the network scanner that attempted to send both JSON and HTML simultaneously, improving browser compatibility.

### Safety & Crash Prevention
*   **Interrupt-Safe Timers:** Moved the `relayUpdate` calls out of the `Ticker` interrupt service routine (ISR). This prevents the "Exception (9)" crashes and hardware watchdog resets that occurred when an offline timer expired.
*   **Static Filtering:** Replaced dynamic `std::vector` usage in `MeanPowerFilter` with a static implementation to prevent heap fragmentation during long-term power monitoring.
*   **MQTT QoS 1:** Switched status reporting to **QoS 1** (At least once) to ensure that every toggle action is successfully reported to the server, even on flaky networks.

---

## 3. User Interaction Refinements
*   **5-Tap Factory Reset:** Replaced the "long-hold" reset with a specific 5-tap sequence to prevent accidental resets from moisture or static.
*   **Boot Lockout:** The reset sequence is now only active for **60 seconds after power-up**, ensuring the device remains secure during normal operation.

**Current Version:** 1.0.x (Enhanced)
**Stability Level:** High
**Next Steps:** Maintenance and power monitoring calibration.

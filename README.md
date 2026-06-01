# Bharat Services Smart Home IoT - Knowledge Transfer (KT) Documentation

This documentation provides a comprehensive overview of the ESP8266/ESP32-based Smart Home IoT framework developed by Bharat Services. It covers the core architecture, device workflows, MQTT topic structures, payloads, and the evolution of the codebase across various modules.

> [!NOTE]
> This KT is based on the multi-project workspace structure which includes Smart Plugs, RGBW Light Controllers, Staircase Motion Systems, and IR HVAC Controllers. 

---

## 1. Overall System Architecture

The core of the IoT devices in this ecosystem is built upon the **BS_ESP_FRAMEWORK**. This framework standardizes the basic requirements for any smart device operating within the Bharat Services ecosystem.

### Key Framework Components (`bs_esp/`)
1. **WiFi & Captive Portal (`wifi2.ino`, `http.ino`)**: Manages network connectivity. If the device cannot connect to a known network, it falls back to a captive portal mode, broadcasting its own Access Point (AP) to allow the user to provision WiFi credentials.
2. **MQTT Integration (`mqtt2.ino`, `mqtt.ino`)**: Handles persistent connection to the central MQTT broker. Implements auto-reconnects, subscribes to required command topics on boot, and manages Quality of Service (QoS).
3. **OTA Updates (`ota.ino`)**: Standardized Over-The-Air firmware update capabilities allowing remote flashing.
4. **Settings & EEPROM (`settings.ino`, `eeprom.ino`)**: Stores persistent configurations like WiFi credentials, last known states, and device IDs so they survive power cycles.
5. **Ping & Heartbeat (`ping.ino`, `offlineTimer.ino`)**: Ensures the device actively reports its alive status (e.g., via LWT - Last Will and Testament topics).

### General MQTT Topic Architecture
The enterprise-grade architecture relies on a highly scalable structure:
`smart_home/<device_type>/<device_id>/<channel>`

Where `<channel>` is typically one of:
- `command`: Subscribed by the device to receive instructions.
- `status`: Published by the device to confirm its current state.
- `sensor/...`: Published by the device to send telemetry data.
- `debug`: Published by the device for logging/troubleshooting.

---

## 2. Device Categories & Working Mechanisms

### A. Smart Plugs & Relays
**Folders Involved**: `BS_ESP_FRAMEWORK-Smart_plug _wifi_updatdd`, `BS_ESP_FRAMEWORK-Smart_plug _with Temp`, `BS_ESP_FRAMEWORK-Single-phase-features`, `smartplug`, `plug2.0`

**Working Mechanism**:
These devices control physical relays to switch AC mains power. They monitor energy consumption using dedicated ICs (like BL0940 or BL6552) and frequently report back voltage, current, and power metrics. Advanced versions include temperature sensing for safety or environmental monitoring.

**MQTT Topics**:
- **Command (Sub)**: `smart-switch/command` or specific relay topics (`MQTT_TOPIC_RELAY_PLUG`)
- **Status (Pub)**: `smart-switch/status`, `MQTT_TOPIC_STATUS`, `MQTT_TOPIC_WILL_STATUS`
- **Telemetry (Pub)**: `MQTT_TOPIC_ENERGY_PLUG`, `MQTT_TOPIC_ENERGY`
- **System (Pub)**: `smart-switch/boot-data`, `smart-switch/communication`

**Common Payloads**:
*Command (Toggle Relay)*:
```json
{"state":"ON"} 
// or {"state":"OFF"}
```
*Status / Info*: JSON strings detailing the current relay state and occasionally boot metrics/settings payload.

### B. Lighting & RGBW Controllers
**Folders Involved**: `lux_rgbw`, `BS_ESP_FRAMEWORK-lights-stair_case_light`

**Working Mechanism**:
These nodes drive LED strips or bulbs. They parse detailed JSON payloads to adjust brightness, set exact RGBW colors, or trigger pre-programmed animations (like 'rainbow' or 'police'). They are also integrated with BH1750 Lux sensors to enable an `auto` effect mode that adjusts brightness based on ambient light.

**MQTT Topics**:
- **Command (Sub)**: `smart_home/rgbw/rgbw1/command`
- **Status (Pub)**: `smart_home/rgbw/rgbw1/status`
- **Debug (Pub)**: `smart_home/rgbw/rgbw1/debug`
- **Sensor (Pub)**: `smart_home/rgbw/rgbw1/sensor/lux`

**Common Payloads**:
*Command Variations*:
```json
{"state": "ON"}
{"state": "OFF"}
{"brightness": 180}
{"color": [255, 120, 0, 0]}
{"effect": "rainbow"}
{"effect": "auto"}
{"effect": "police"}
```
*Lux Sensor Output*:
```json
{"value": 77}
```

### C. Staircase Automation & Motion Sensors
**Folders Involved**: `stair case`, `staircasebssvthsensor`, `motionsensors_stair`

**Working Mechanism**:
This system uses a master-node or trigger-node architecture. Motion sensors (like the LD2420 radar or PIR) detect presence on the stairs. Upon detection, they publish a trigger payload. Staircase controller nodes (which drive MOSFETs for stair lights) subscribe to these triggers and activate cascading or simultaneous lighting effects. The radar sensors can have their ranges configured remotely, and the system can be locked out via MQTT.

**MQTT Topics**:
- **Command/Config (Sub)**: `smart_home/staircase/node2/command`, `smart_home/staircase/radar/config`, `smart_home/staircase/motion/lock`, `smart_home/staircase/trigger`
- **Status/Log (Pub)**: `smart_home/staircase/node2/status`, `smart_home/staircase/motion/status`

**Common Payloads**:
*Triggers & Status*:
Typically boolean, numeric threshold payloads, or simple string states (`"true"`, `"false"`, or distance measurements).

### D. IR & HVAC Control
**Folders Involved**: `ircontrolvthtemp`

**Working Mechanism**:
Acts as an infrared bridge. It receives generic MQTT commands to control appliances (like Air Conditioners) and translates them into specific IR signals (e.g., using IRremote libraries). It is tightly coupled with a temperature sensor to provide a closed-loop feedback mechanism (you ask for 24°C, and it reports the actual room temp).

**MQTT Topics**:
- **Command (Sub)**: `ac_command_topic`, `ac_temperature_topic`
- **Status (Pub)**: `ac_status_topic`, `ac_temperature_status_topic`, `sensor_status_topic`

**Common Payloads**:
Payloads typically encapsulate the target mode (Cool/Heat), fan speed, and target temperature.

---

## 3. Notable Iterations & Changes

Throughout the project's lifecycle, the codebase has evolved significantly across multiple folders:

1. **Evolution of Connectivity**:
   - The transition from hardcoded WiFi or basic `wifi.ino` to robust captive portal managers (`BS_ESP_FRAMEWORK-no_wifi-captive_portal`).
2. **Sensor Upgrades**:
   - The staircase system evolved from basic PIR motion sensors to advanced mmWave radar sensors (LD2420) which require dynamic configuration (`range_config_topic`).
3. **Smart Plug Maturity**:
   - **V1 -> Plug 2.0**: The newer plug versions separated the single-phase features and added enhanced OTA and updated WiFi management (`BS_ESP_FRAMEWORK-Smart_plug _wifi_updatdd`).
   - The addition of temperature monitoring to the smart plugs (`BS_ESP_FRAMEWORK-Smart_plug _with Temp`) to prevent overheating of high-load appliances.

> [!IMPORTANT] 
> When deploying new firmware, always base your custom logic off the `bs_esp/bs_esp.ino` file inside the most mature framework folders (e.g., `plug2.0` or `BS_ESP_FRAMEWORK-Smart_plug _wifi_updatdd`) to ensure you inherit the latest captive portal, OTA, and MQTT reconnect logic.

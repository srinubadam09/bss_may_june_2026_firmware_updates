# Smart Home System - Comprehensive Knowledge Transfer (KT) Document

Welcome to the Smart Home System! This document serves as a complete reference for new developers joining the project. It covers the entire architecture, every feature on the frontend and backend, how they interact, and all required MQTT topics and payloads for replication.

## Architecture Overview

The system is a monolithic full-stack JavaScript application separated into two main parts:
1. **Frontend (`/frontend`)**: A React (Vite) Single Page Application (SPA) providing a modern, responsive, and aesthetic user interface.
2. **Backend (`/backend`)**: A Node.js (Express) server that acts as the central brain. It integrates with MongoDB (via Mongoose), an MQTT broker, and Home Assistant via REST API and Long-Lived Access Tokens.

### Communication Flow
- **Client ↔ Server**: REST API for configuration (adding rooms, devices, automations) and WebSockets (`socket.io`) for real-time bidirectional updates (device states, sensor telemetry).
- **Server ↔ Physical Devices**: MQTT for commands and status telemetry.
- **Server ↔ Home Assistant (HA)**: REST API to sync states to HA and control HA media players (Music/Audio).
- **Home Assistant ↔ Server**: MQTT proxy or Webhooks to send HA device states to the backend.

---

## 1. Frontend Features & Mechanics

The frontend is built with React, using CSS modules and Lucide-React icons.

### 1.1 Dashboard & Rooms View (`App.jsx`)
- **How it works**: Displays a grid of `Room Cards`. Each card shows the number of registered devices and how many are currently "Active" (e.g., turned on).
- **Navigation**: Clicking a room opens the `Room View`, rendering all devices and sensors assigned to that room.
- **Dynamic Rooms**: Rooms can be explicitly added to the database via the UI, or implicitly generated dynamically if Home Assistant devices have an associated room name that doesn't exist in the database.
- **Add / Delete Room**: Users can add a new room (stores in MongoDB) or delete it (cascading unassignment of devices).

### 1.2 Device Cards & Controls
- **How it works**: Devices are rendered as interactive cards. Depending on the device `type`, different controls are shown:
  - `rgbw` / `light`: Toggle button, brightness slider, color picker, effect selector.
  - `switch` / `plug`: Simple toggle.
  - `fan`: Multi-speed dimmer.
  - `curtain` / `shutter`: Open/Close/Pause controls.
- **Real-time**: When a user clicks a toggle, an API request is sent to `/api/devices/:id/command`. The UI instantly optimistically updates, but it is ultimately driven by WebSocket `device_state_update` events emitted when the device reports back its state over MQTT.

### 1.3 Automations & Scenes (`Scenes.jsx`)
- **How it works**: A dedicated page for creating `IF-THEN` rules. 
- **Conditions**: Check sensor values (e.g., `temperature > 25`, `lux < 10`, `motion == 1`).
- **Actions**: Trigger specific commands on devices (e.g., `turn_on`, `set_brightness`, `set_speed`, or route actions to Home Assistant entities).
- **Logic**: Users can select "ALL Conditions Met" (AND) or "ANY Condition Met" (OR).
- **Automations vs. Scenes**: Automations trigger automatically based on sensors. Scenes are manual triggers (essentially Automations without conditions) executed via a button.

### 1.4 Music Integration (`MusicHome.jsx` & `MusicDeck.jsx`)
- **How it works**: A fully responsive mobile/desktop Music Player integrated tightly with Home Assistant's `media_player` domain.
- **Media Browsing**: Displays HA media sources (Spotify, Local Media, Radio) in a responsive grid. Users can browse directories, artists, albums, and tracks.
- **Music Deck**: A floating persistent music player component appearing globally when media is active. It supports expanding to a full-screen view.
- **Queue System**: Handles an "Up Next" queue, communicating directly with Home Assistant to stream media.

### 1.5 Staircase Controller UI
- **How it works**: Dedicated modal for managing a 24-step staircase LED strip.
- **Features**: Real-time visualization of the 24 steps (highlighting steps that are ON). Sliders for global brightness, fade time, step gap, frame rate (FPS), and auto-off timeout.

---

## 2. Backend Features & Mechanics

The backend acts as an MQTT and Home Assistant bridge. 

### 2.1 MQTT Manager & Event Processing (`mqtt.js` & `mqttManager.js`)
- **How it works**: Connects to the primary MQTT broker (e.g., `mqtt://35.154.62.193:1883`) and subscribes to a wide range of topic patterns (e.g., `smarthome/#`, `smart-switch/#`, `touch-panel/#`).
- **Telemetry Parsing**: When a message arrives, the `deviceId` is parsed from the topic or payload. The raw JSON is processed, extracting relevant fields (`voltage`, `current`, `power`, `switch`, `relayStatus`, `dimmer`).
- **State Mutator**: State updates are written to MongoDB (`findOneAndUpdate`). Once written, the backend fires a WebSocket `device_state_update` to all connected frontend clients to keep the UI perfectly synchronized.

### 2.2 Automation Engine (`automationEngine.js`)
- **How it works**: Central engine evaluating `Sensor` data against `Automation` rules.
- **Loop Prevention**: Implements an execution lock (`_isExecuting`) and a post-execution suppression window (2000ms) to prevent MQTT echoes from triggering infinite loops.
- **Edge-Triggering**: Rules only fire on a FALSE → TRUE transition (tracked via `_previousConditionState`). If a condition is met, it will not fire again until it becomes false and then true again.
- **Execution**: Dispatches the corresponding MQTT payloads or routes the command to Home Assistant via its REST API (e.g., turning off media players).

### 2.3 Follow-Me Audio (`followMeAudio.js`)
- **How it works**: Ties presence sensors (Motion/Occupancy) to Home Assistant Media Players.
- **Mechanism**: When a person enters a room, `handlePresenceChange(roomName, true)` is called. The engine finds HA media players associated with that room and automatically plays/resumes music, fading the volume up smoothly over 2 seconds (0.1 → target volume).
- **Fade Out**: When the person leaves, it smoothly crossfades the volume to 0 over 2 seconds and pauses playback.

### 2.4 Staircase Engine (`staircaseService.js`)
- **How it works**: Calculates sub-frame interpolation for a physical 24-step stair LED system using the `smoothstep` algorithm.
- **Mechanism**: On receiving a trigger (`UP`, `DOWN`, `OFF`), it calculates a sequence of brightness targets for all 24 steps, factoring in `stepGap` and `fadeTime`.
- **Transmission**: Publishes real-time target brightness to MQTT (`smart_home/staircase/nodeX/command`) at a highly frequent interval (e.g., 30 FPS).
- **Visualization**: Broadcasts real-time step brightness to the frontend via WebSockets (`staircase_vis_update`).

### 2.5 Home Assistant Discovery Bridge (`ha-discovery.js` & `ha-client.js`)
- **How it works**: Automatically exposes native database devices (like Touch Panels or Smart Plugs) to Home Assistant via MQTT Discovery (`homeassistant/switch/.../config`).
- **Mechanism**: On boot, pushes config payloads to HA's discovery prefix. HA immediately adopts the devices. Whenever the backend receives an MQTT update from the physical device, it proxies the state to HA (`smarthome/ha/.../state`).
- **Bi-directional**: If a user toggles the switch in Home Assistant, HA sends a command to `smarthome/ha/.../command`. The backend intercepts this, executes the physical MQTT command, and updates MongoDB.

---

## 3. MQTT Topics & Payloads

To replicate the physical hardware, simulators, or add new hardware, follow these topic structures:

### 3.1 Touch Panels (`touch-panel`)
A touch panel represents multiple switches (channels) and potentially a fan dimmer.
- **Status Topic**: `touch-panel/<DEVICE_ID>/switch/status` or `touch-panel/<DEVICE_ID>/ping/status`
- **Status Payload**:
  ```json
  {
    "switch": [1, 0, 1, 0], 
    "dimmer": [0, 4, 0, 0]
  }
  ```
  *(Index 0 in array maps to sub-device index 1. Dimmer represents fan speed).*
- **Command Topic**: `touch-panel/<DEVICE_ID>/switch/command`
- **Command Payload**: `{"index": 0, "status": 1}`

### 3.2 Smart Switches & Energy Meters (`smart-switch` & `energy-meter`)
Single relays, smart plugs, or Bijli auditors.
- **Status Topic**: `smart-switch/<DEVICE_ID>/data` or `smart-switch/data`
- **Status Payload**:
  ```json
  {
    "entityId": "BSP12345",
    "relayStatus": "ON",
    "voltage": 235.4,
    "current": 1.2,
    "power": 280,
    "energy": 1042.1
  }
  ```
- **Command Topic**: `smart-switch/command/<DEVICE_ID>`
- **Command Payload**: `{"entityId": "BSP12345", "relayStatus": "ON"}`

### 3.3 Three-Phase Energy Meters
- **Status Topic**: `energy-meter/three-phase`
- **Status Payload**:
  ```json
  {
    "DeviceID": "TP_METER_01",
    "Voltage_R": 230.1, "Current_R": 5.4, "Power_R": 1200,
    "Voltage_Y": 232.0, "Current_Y": 5.1, "Power_Y": 1150,
    "Voltage_B": 229.5, "Current_B": 5.6, "Power_B": 1250,
    "Energy": 145000.5
  }
  ```

### 3.4 RGBW / LED Controllers (`smart_home/rgbw`)
- **Status Topic**: `smart_home/rgbw/<DEVICE_ID>/status`
- **Status Payload**:
  ```json
  {
    "state": "ON",
    "brightness": 255,
    "color": [255, 0, 0, 0],
    "effect": "solid"
  }
  ```
- **Command Topic**: `smart_home/rgbw/<DEVICE_ID>/command`
- **Command Payload**: *(Identical to status payload structure)*

### 3.5 Custom Sensors (Presence, Temperature, Lux)
Custom sensors are dynamically subscribed to on backend boot based on database configuration.
- **Status Topic**: `<USER_DEFINED_TOPIC>`
- **Status Payload**: Supports multiple formats:
  - Raw JSON: `{"value": 24.5}`
  - Raw String/Number: `1` or `24.5`
  - Key-Value String: `value="612"`
*(Note: Automations and FollowMe Audio use these values. Presence is triggered if value equals `1`, `true`, `ON`, etc.)*

### 3.6 Staircase Controller (`smart_home/staircase`)
- **Trigger Topic**: `smart_home/staircase/trigger`
- **Trigger Payload**: `{"trigger": "UP"}` (Valid: `UP`, `DOWN`, `OFF_UP`, `OFF_DOWN`, `EMERGENCY_OFF`)
- **Node Command Topic**: `smart_home/staircase/node<1-6>/command`
- **Node Command Payload**: `{"channel": 2, "brightness": 255}` *(Handled internally by the Node.js backend)*

---

## 4. How to Extend the Project

1. **Adding a New Device Type**:
   - Update `Device.js` schema if new specialized properties are needed.
   - Map the new device UI in `frontend/src/components/RoomView.jsx`.
   - Add MQTT topic interception logic inside `mqtt.js` (`mqttClient.on('message', ...)`).
2. **Adding a New Automation Action**:
   - Update `executeAction()` in `automationEngine.js` to dispatch the correct MQTT payload for the specific device type.
3. **Modifying Home Assistant Entity Mapping**:
   - Update `backend/src/integrations/homeassistant/ha-mapper.js` to define how a DB device translates to an HA JSON payload structure.

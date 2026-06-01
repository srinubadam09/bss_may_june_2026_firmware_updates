# IoT MQTT Monitor

A full-stack MQTT monitoring and control server with an Express backend, MQTT.js broker client, authenticated REST API, WebSocket live updates, and a responsive React dashboard.

## Folder Structure

```text
.
├── backend/
│   ├── .env.example
│   ├── package.json
│   └── src/server.js
├── frontend/
│   ├── index.html
│   ├── package.json
│   └── src/
│       ├── App.jsx
│       ├── main.jsx
│       └── styles.css
├── mosquitto/mosquitto.conf
├── docker-compose.yml
├── package.json
└── README.md
```

## Features

- MQTT broker support for local Mosquitto or cloud brokers using `mqtt://`, `mqtts://`, `ws://`, or `wss://` URLs.
- Dynamic topic subscriptions from the UI and REST API.
- Device auto-discovery from incoming MQTT topics.
- Device state tracking for switches, status, sensor values, and arbitrary metrics.
- Recent in-memory logs and sensor series.
- REST API for login, broker settings, subscriptions, publishing, rules, and state.
- WebSocket push updates to the dashboard.
- Device cards with controls, status indicators, metrics, and topic grouping.
- Sensor graphs using Recharts.
- Dark and light themes.
- Live MQTT console.
- Basic JWT login.
- Simple rule engine: when a numeric metric matches a threshold, publish an MQTT action.
- Docker Compose with Mosquitto, backend, and frontend.

## Local Setup

1. Install dependencies:

```bash
npm run install:all
```

2. Configure the backend:

```bash
cp backend/.env.example backend/.env
```

3. Start a local MQTT broker, or use Docker:

```bash
docker compose up mosquitto
```

4. Run the app:

```bash
npm run dev
```

5. Open the dashboard:

```text
http://localhost:5173
```

Default login:

```text
username: admin
password: admin
```

Change `ADMIN_USER`, `ADMIN_PASSWORD`, and `JWT_SECRET` before deploying.

## Docker Setup

Run the whole stack:

```bash
docker compose up
```

Then open:

```text
http://localhost:5173
```

## MQTT Broker Settings

The dashboard includes a broker settings panel. Example broker URLs:

```text
mqtt://localhost:1883
mqtt://mosquitto:1883
mqtts://your-cloud-broker.example.com:8883
wss://your-cloud-broker.example.com:443/mqtt
```

For cloud brokers, enter the username and password in the UI or `.env`.

## Example Topics And Payloads

Switch state:

```text
Topic: home/livingroom/light/state
Payload: on
```

Switch command:

```text
Topic: home/livingroom/light/set
Payload: off
```

Sensor payload:

```text
Topic: home/livingroom/climate
Payload: {"temperature":26.4,"humidity":58}
```

Device availability:

```text
Topic: devices/esp32-01/status
Payload: online
```

Light sensor:

```text
Topic: sensors/garden/light
Payload: 720
```

OTA trigger:

```text
Topic: devices/esp32-01/ota
Payload: {"version":"1.2.0","url":"https://example.com/firmware.bin"}
```

## Test With Mosquitto CLI

Subscribe to all messages:

```bash
mosquitto_sub -h localhost -t "home/#" -v
```

Publish sample sensor data:

```bash
mosquitto_pub -h localhost -t "home/livingroom/climate" -m "{\"temperature\":27.5,\"humidity\":61}"
```

Publish light state:

```bash
mosquitto_pub -h localhost -t "home/livingroom/light/state" -m "on"
```

Send a control command:

```bash
mosquitto_pub -h localhost -t "home/livingroom/light/set" -m "off"
```

## REST API

Login:

```http
POST /api/auth/login
Content-Type: application/json

{"username":"admin","password":"admin"}
```

Get full dashboard state:

```http
GET /api/state
Authorization: Bearer <token>
```

Configure broker:

```http
POST /api/mqtt/config
Authorization: Bearer <token>
Content-Type: application/json

{"url":"mqtt://localhost:1883","username":"","password":""}
```

Subscribe dynamically:

```http
POST /api/subscribe
Authorization: Bearer <token>
Content-Type: application/json

{"topic":"home/kitchen/#"}
```

Publish command:

```http
POST /api/publish
Authorization: Bearer <token>
Content-Type: application/json

{"topic":"home/livingroom/light/set","payload":"on"}
```

Add a rule:

```http
POST /api/rules
Authorization: Bearer <token>
Content-Type: application/json

{
  "name":"Turn fan on when hot",
  "metric":"temperature",
  "operator":">",
  "threshold":28,
  "actionTopic":"home/livingroom/fan/set",
  "actionPayload":"on"
}
```

## UI Mock Description

The dashboard starts with a compact top bar showing connection status, broker URL, and a theme toggle. Below it are three scan-friendly stats for devices, groups, and sensor series. Devices appear in grouped cards such as `home/livingroom`, each with a state switch, online indicator, and latest metrics. Sensor graphs sit below the cards, followed by broker/topic controls, a rule builder, and a live MQTT console.

On mobile, the layout collapses into a single column with full-width cards and forms.

## Notes

This implementation uses in-memory storage to stay simple and portable. For production, replace the in-memory maps with SQLite or another persistent store, enforce stronger password management, enable HTTPS, and configure broker TLS certificates for cloud MQTT.

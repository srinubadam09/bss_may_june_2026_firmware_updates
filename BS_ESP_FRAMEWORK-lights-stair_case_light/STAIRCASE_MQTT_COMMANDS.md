# Staircase Light MQTT Commands

This document is for the `stair_case_light` firmware.

## Topic Format

Replace `<device_id>` with the actual stored device ID of the device.

Command topic:

```text
smart_home/staircase/<device_id>/command
```

Status topic:

```text
smart_home/staircase/<device_id>/status
```

Debug topic:

```text
smart_home/staircase/<device_id>/debug
```

## Supported MQTT Command Payloads

### 1. Control One Channel

Use this to set brightness for one channel only.

```json
{
  "channel": 1,
  "brightness": 255
}
```

Notes:
- `channel` supports `1` to `4`
- `brightness` supports `0` to `255`

Example:

```json
{
  "channel": 2,
  "brightness": 120
}
```

### 2. Control All 4 Channels Together

Use this to set all staircase channels at once.

```json
{
  "channels": [255, 180, 90, 0]
}
```

Channel mapping:
- Channel 1 = GPIO 4
- Channel 2 = GPIO 5
- Channel 3 = GPIO 12
- Channel 4 = GPIO 13

### 3. Turn All Channels Off

```json
{
  "command": "OFF"
}
```

This sets all target brightness values to `0` and fades them off.

### 4. Emergency Off

```json
{
  "command": "EMERGENCY_OFF"
}
```

This turns off all channels immediately without waiting for fade transition.

### 5. Change Fade Speed

```json
{
  "fadeStep": 3.5
}
```

Notes:
- Allowed range is `0.2` to `20.0`
- Higher value = faster fading
- Lower value = smoother/slower fading

### 6. Combined Command Example

You can send brightness and fade step together in one payload.

```json
{
  "channels": [255, 255, 180, 100],
  "fadeStep": 4.0
}
```

## Status Payload Format

The device publishes current and target brightness arrays to:

```text
smart_home/staircase/<device_id>/status
```

Example:

```json
{
  "device": "node2",
  "current": [120, 120, 90, 0],
  "target": [255, 255, 180, 0]
}
```

Notes:
- `current` shows the live PWM brightness currently applied
- `target` shows the destination brightness values being faded toward

## Debug Payload Format

The device publishes debug messages to:

```text
smart_home/staircase/<device_id>/debug
```

Example:

```json
{
  "message": "Staircase light ready",
  "uptime": 12567
}
```

Possible debug messages:
- `Staircase light ready`
- `JSON parse failed`

## Example MQTT Publish Commands

### Mosquitto CLI

Single channel:

```bash
mosquitto_pub -h 35.154.62.193 -p 1883 -t "smart_home/staircase/node2/command" -m "{\"channel\":1,\"brightness\":255}"
```

All channels:

```bash
mosquitto_pub -h 35.154.62.193 -p 1883 -t "smart_home/staircase/node2/command" -m "{\"channels\":[255,200,120,50]}"
```

Off:

```bash
mosquitto_pub -h 35.154.62.193 -p 1883 -t "smart_home/staircase/node2/command" -m "{\"command\":\"OFF\"}"
```

Emergency off:

```bash
mosquitto_pub -h 35.154.62.193 -p 1883 -t "smart_home/staircase/node2/command" -m "{\"command\":\"EMERGENCY_OFF\"}"
```

Fade speed:

```bash
mosquitto_pub -h 35.154.62.193 -p 1883 -t "smart_home/staircase/node2/command" -m "{\"fadeStep\":2.5}"
```

## Important Note

The firmware uses the existing stored `device_id` from settings, so the MQTT topic must use that exact device ID value.

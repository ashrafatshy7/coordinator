# Zigbee Smart Home Hub (ESP32-C6, two chips)

A smart home hub built from two ESP32-C6 boards, written in C with ESP-IDF and FreeRTOS.

- **zigbee-chip** runs a Zigbee coordinator: it forms the network, lets devices join, and sends light and shutter commands.
- **wifi-chip** connects to home Wi-Fi and serves a web page. The page talks to the hub over a WebSocket, so you can pair devices and control them from a browser.

The two chips talk over UART using a small binary protocol defined in `protocol.h`.

```
Browser <-- WebSocket/JSON --> wifi-chip <-- UART frames --> zigbee-chip <-- Zigbee --> lights / shutters
```

## UART protocol

```
| SYNC 0xAA | LEN (1B) | CMD (1B) | PAYLOAD (0-250B) | CHECKSUM (1B, XOR of LEN, CMD, PAYLOAD) |
```

| Direction | Messages |
|---|---|
| Wi-Fi to Zigbee | `PERMIT_JOIN`, `LIGHT_SET`, `SHUTTER_CMD` (open, close, stop, set position) |
| Zigbee to Wi-Fi | `DEVICE_JOINED`, `DEVICE_LEFT`, `LIGHT_STATE`, `SHUTTER_STATE`, `PERMIT_JOIN_STATUS` |

Each side reads the UART in a FreeRTOS task and parses frames with a byte-level state machine (sync, length, command, payload, checksum). Frames with a bad checksum are dropped.

## Code layout

| Path | What it does |
|---|---|
| `wifi-chip/main/wifi_setup.c` | Wi-Fi station connection with retries |
| `wifi-chip/main/web_server.c` | HTTP server, embedded web UI and WebSocket endpoint `/ws` |
| `wifi-chip/main/device_manager.c` | Table of joined devices and their endpoints (light or shutter) |
| `zigbee-chip/main/zigbee_coordinator.c` | Zigbee network setup, joining, and ZCL On/Off and Window Covering commands |
| `*/main/uart_comm.c` | Frame encoder and parser shared by both chips |
| `flash_both.sh` | Builds and flashes both boards in one step |

## Build and flash

Needs ESP-IDF 5.x.

1. Set your network in `wifi-chip/main/wifi_config.h` (`WIFI_SSID`, `WIFI_PASS`).
2. Wire the two boards: TX/RX crossed on the UART pins in `uart_comm.c`, and a common GND.
3. Run `./flash_both.sh` (auto-detects the ports), or `./flash_both.sh <wifi-port> <zigbee-port>`.
4. Open the IP address printed by the Wi-Fi chip in a browser.

Matching end devices: [smart_light_shutter](https://github.com/ashrafatshy7/smart_light_shutter).

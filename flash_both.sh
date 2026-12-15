#!/bin/bash
# ============================================================
# One-Click Build & Flash for Smart Hub (WiFi + ZigBee chips)
# ============================================================
# Usage:
#   ./flash_both.sh                    # Auto-detect ports
#   ./flash_both.sh /dev/cu.X /dev/cu.Y  # Specify ports manually
#
# First argument  = WiFi chip serial port
# Second argument = ZigBee chip serial port

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
WIFI_DIR="$SCRIPT_DIR/wifi-chip"
ZIGBEE_DIR="$SCRIPT_DIR/zigbee-chip"

# Source ESP-IDF environment
IDF_PATH="${IDF_PATH:-/Users/ashrafatshy/.espressif/v5.5.3/esp-idf}"
if [ -f "$IDF_PATH/export.sh" ]; then
    source "$IDF_PATH/export.sh"
fi

echo "============================================"
echo "  Smart Hub — Build & Flash"
echo "============================================"

# Detect serial ports
if [ -n "$1" ] && [ -n "$2" ]; then
    WIFI_PORT="$1"
    ZIGBEE_PORT="$2"
else
    echo ""
    echo "Detecting ESP32-C6 serial ports..."
    PORTS=($(ls /dev/cu.usbserial-* /dev/cu.usbmodem-* /dev/cu.SLAB_USBtoUART* 2>/dev/null || true))

    if [ ${#PORTS[@]} -lt 2 ]; then
        echo "ERROR: Need 2 serial ports, found ${#PORTS[@]}"
        echo "Connect both ESP32-C6 boards via USB and try again."
        echo ""
        echo "Or specify ports manually:"
        echo "  ./flash_both.sh /dev/cu.usbserial-XXXX /dev/cu.usbserial-YYYY"
        exit 1
    fi

    echo "Found ports:"
    for i in "${!PORTS[@]}"; do
        echo "  [$i] ${PORTS[$i]}"
    done

    echo ""
    read -p "Which port is the WiFi chip? [0-$((${#PORTS[@]}-1))]: " WIFI_IDX
    read -p "Which port is the ZigBee chip? [0-$((${#PORTS[@]}-1))]: " ZIGBEE_IDX

    WIFI_PORT="${PORTS[$WIFI_IDX]}"
    ZIGBEE_PORT="${PORTS[$ZIGBEE_IDX]}"
fi

echo ""
echo "WiFi chip port:   $WIFI_PORT"
echo "ZigBee chip port: $ZIGBEE_PORT"
echo ""

# ---- Build & Flash WiFi Chip ----
echo "============================================"
echo "  [1/2] Building WiFi Chip..."
echo "============================================"
cd "$WIFI_DIR"
# Remove old sdkconfig to use sdkconfig.defaults
[ -f sdkconfig ] && rm sdkconfig
idf.py set-target esp32c6
idf.py build
echo ""
echo "  Flashing WiFi Chip to $WIFI_PORT..."
idf.py -p "$WIFI_PORT" flash

# ---- Build & Flash ZigBee Chip ----
echo ""
echo "============================================"
echo "  [2/2] Building ZigBee Chip..."
echo "============================================"
cd "$ZIGBEE_DIR"
[ -f sdkconfig ] && rm sdkconfig
idf.py set-target esp32c6
idf.py build
echo ""
echo "  Flashing ZigBee Chip to $ZIGBEE_PORT..."
idf.py -p "$ZIGBEE_PORT" flash

echo ""
echo "============================================"
echo "  ✅ Both chips flashed successfully!"
echo ""
echo "  WiFi chip:   $WIFI_PORT"
echo "  ZigBee chip: $ZIGBEE_PORT"
echo ""
echo "  To monitor WiFi chip:"
echo "    idf.py -p $WIFI_PORT monitor"
echo ""
echo "  To monitor ZigBee chip:"
echo "    idf.py -p $ZIGBEE_PORT monitor"
echo "============================================"

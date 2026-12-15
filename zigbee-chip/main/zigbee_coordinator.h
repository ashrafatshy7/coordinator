#pragma once
#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

// Initialize ZigBee coordinator and form network
void zigbee_coordinator_init(void);

// Open network for device pairing (duration in seconds, 0 = close)
void zigbee_coordinator_permit_join(uint8_t duration);

// Send on/off command to an end device
void zigbee_coordinator_light_set(uint16_t addr, uint8_t endpoint, bool state);

// Send shutter command to an end device
// subcmd: SHUTTER_SUBCMD_OPEN/CLOSE/STOP/SET_POSITION
void zigbee_coordinator_shutter_cmd(uint16_t addr, uint8_t endpoint,
                                     uint8_t subcmd, uint8_t value);

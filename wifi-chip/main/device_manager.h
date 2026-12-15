#pragma once
#include <stdint.h>
#include <stdbool.h>

#define MAX_DEVICES     20
#define MAX_ENDPOINTS   16

typedef struct {
    uint8_t type;       // EP_TYPE_LIGHT or EP_TYPE_SHUTTER
    uint8_t ep_num;     // Endpoint number on the device
    bool    light_state;    // For lights: on/off
    uint8_t shutter_pos;    // For shutters: 0-100 position
    uint8_t shutter_status; // For shutters: 0=idle, 0x05=opening, 0x0A=closing
} endpoint_info_t;

typedef struct {
    uint16_t        short_addr;
    uint8_t         num_endpoints;
    endpoint_info_t endpoints[MAX_ENDPOINTS];
    bool            active;
} device_info_t;

// Initialize device manager
void device_manager_init(void);

// Add a new device with its endpoints. Returns pointer to device or NULL if full.
device_info_t *device_manager_add(uint16_t short_addr, uint8_t num_eps,
                                   const uint8_t *ep_types, const uint8_t *ep_nums);

// Remove a device by short address
void device_manager_remove(uint16_t short_addr);

// Find a device by short address
device_info_t *device_manager_find(uint16_t short_addr);

// Update a light state
void device_manager_set_light(uint16_t addr, uint8_t ep, bool state);

// Update a shutter state
void device_manager_set_shutter(uint16_t addr, uint8_t ep, uint8_t pos, uint8_t status);

// Get count of active devices
int device_manager_count(void);

// Build JSON string of all devices. Caller must free() the returned string.
char *device_manager_to_json(void);

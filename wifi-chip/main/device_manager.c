#include "device_manager.h"
#include "protocol.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "DEV_MGR";
static device_info_t s_devices[MAX_DEVICES];

void device_manager_init(void) {
    memset(s_devices, 0, sizeof(s_devices));
}

device_info_t *device_manager_add(uint16_t short_addr, uint8_t num_eps,
                                   const uint8_t *ep_types, const uint8_t *ep_nums) {
    // Check if device already exists
    device_info_t *existing = device_manager_find(short_addr);
    if (existing) {
        ESP_LOGI(TAG, "Device 0x%04X already exists, updating", short_addr);
        existing->num_endpoints = 0; // Reset and re-add endpoints
        for (int i = 0; i < num_eps && i < MAX_ENDPOINTS; i++) {
            existing->endpoints[i].type = ep_types[i];
            existing->endpoints[i].ep_num = ep_nums[i];
            existing->endpoints[i].light_state = false;
            existing->endpoints[i].shutter_pos = 0;
            existing->endpoints[i].shutter_status = 0;
            existing->num_endpoints++;
        }
        return existing;
    }

    // Find empty slot
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (!s_devices[i].active) {
            s_devices[i].short_addr = short_addr;
            s_devices[i].active = true;
            s_devices[i].num_endpoints = 0;
            for (int j = 0; j < num_eps && j < MAX_ENDPOINTS; j++) {
                s_devices[i].endpoints[j].type = ep_types[j];
                s_devices[i].endpoints[j].ep_num = ep_nums[j];
                s_devices[i].endpoints[j].light_state = false;
                s_devices[i].endpoints[j].shutter_pos = 0;
                s_devices[i].endpoints[j].shutter_status = 0;
                s_devices[i].num_endpoints++;
            }
            ESP_LOGI(TAG, "Added device 0x%04X with %d endpoints", short_addr, num_eps);
            return &s_devices[i];
        }
    }
    ESP_LOGW(TAG, "Device table full, cannot add 0x%04X", short_addr);
    return NULL;
}

void device_manager_remove(uint16_t short_addr) {
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (s_devices[i].active && s_devices[i].short_addr == short_addr) {
            s_devices[i].active = false;
            ESP_LOGI(TAG, "Removed device 0x%04X", short_addr);
            return;
        }
    }
}

device_info_t *device_manager_find(uint16_t short_addr) {
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (s_devices[i].active && s_devices[i].short_addr == short_addr) {
            return &s_devices[i];
        }
    }
    return NULL;
}

void device_manager_set_light(uint16_t addr, uint8_t ep, bool state) {
    device_info_t *dev = device_manager_find(addr);
    if (!dev) return;
    for (int i = 0; i < dev->num_endpoints; i++) {
        if (dev->endpoints[i].ep_num == ep && dev->endpoints[i].type == EP_TYPE_LIGHT) {
            dev->endpoints[i].light_state = state;
            return;
        }
    }
}

void device_manager_set_shutter(uint16_t addr, uint8_t ep, uint8_t pos, uint8_t status) {
    device_info_t *dev = device_manager_find(addr);
    if (!dev) return;
    for (int i = 0; i < dev->num_endpoints; i++) {
        if (dev->endpoints[i].ep_num == ep && dev->endpoints[i].type == EP_TYPE_SHUTTER) {
            dev->endpoints[i].shutter_pos = pos;
            dev->endpoints[i].shutter_status = status;
            return;
        }
    }
}

int device_manager_count(void) {
    int count = 0;
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (s_devices[i].active) count++;
    }
    return count;
}

char *device_manager_to_json(void) {
    // Estimate max size: ~200 bytes per endpoint, max 20 devices × 16 endpoints
    size_t buf_size = 4096;
    char *buf = malloc(buf_size);
    if (!buf) return NULL;

    int pos = 0;
    pos += snprintf(buf + pos, buf_size - pos, "{\"event\":\"devices\",\"devices\":[");

    bool first_dev = true;
    for (int i = 0; i < MAX_DEVICES; i++) {
        if (!s_devices[i].active) continue;
        device_info_t *dev = &s_devices[i];

        if (!first_dev) pos += snprintf(buf + pos, buf_size - pos, ",");
        first_dev = false;

        pos += snprintf(buf + pos, buf_size - pos,
            "{\"addr\":\"0x%04X\",\"endpoints\":[", dev->short_addr);

        for (int j = 0; j < dev->num_endpoints; j++) {
            endpoint_info_t *ep = &dev->endpoints[j];
            if (j > 0) pos += snprintf(buf + pos, buf_size - pos, ",");

            if (ep->type == EP_TYPE_LIGHT) {
                pos += snprintf(buf + pos, buf_size - pos,
                    "{\"type\":\"light\",\"ep\":%d,\"state\":%s}",
                    ep->ep_num, ep->light_state ? "true" : "false");
            } else if (ep->type == EP_TYPE_SHUTTER) {
                const char *status_str = "idle";
                if (ep->shutter_status == 0x05) status_str = "opening";
                else if (ep->shutter_status == 0x0A) status_str = "closing";
                pos += snprintf(buf + pos, buf_size - pos,
                    "{\"type\":\"shutter\",\"ep\":%d,\"position\":%d,\"status\":\"%s\"}",
                    ep->ep_num, ep->shutter_pos, status_str);
            }
        }
        pos += snprintf(buf + pos, buf_size - pos, "]}");
    }
    pos += snprintf(buf + pos, buf_size - pos, "]}");
    return buf;
}

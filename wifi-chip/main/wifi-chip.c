#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "nvs_flash.h"
#include "esp_log.h"

#include "wifi_setup.h"
#include "web_server.h"
#include "uart_comm.h"
#include "device_manager.h"
#include "protocol.h"

static const char *TAG = "WIFI_CHIP";

// ============================================================
// Handle incoming UART events from ZigBee chip
// ============================================================
static void on_uart_rx(uint8_t cmd, const uint8_t *payload, uint8_t len) {
    char json_buf[512];

    switch (cmd) {
    case EVT_DEVICE_JOINED: {
        if (len < 3) break;
        uint16_t addr = proto_unpack_addr(payload);
        uint8_t num_eps = payload[2];
        if (len < 3 + num_eps * 2) break;

        uint8_t ep_types[MAX_ENDPOINTS];
        uint8_t ep_nums[MAX_ENDPOINTS];
        for (int i = 0; i < num_eps && i < MAX_ENDPOINTS; i++) {
            ep_types[i] = payload[3 + i * 2];
            ep_nums[i]  = payload[3 + i * 2 + 1];
        }
        device_manager_add(addr, num_eps, ep_types, ep_nums);

        // Build JSON event for browser
        int pos = snprintf(json_buf, sizeof(json_buf),
            "{\"event\":\"device_joined\",\"addr\":\"0x%04X\",\"endpoints\":[", addr);
        for (int i = 0; i < num_eps; i++) {
            if (i > 0) pos += snprintf(json_buf + pos, sizeof(json_buf) - pos, ",");
            const char *type_str = (ep_types[i] == EP_TYPE_LIGHT) ? "light" : "shutter";
            pos += snprintf(json_buf + pos, sizeof(json_buf) - pos,
                "{\"type\":\"%s\",\"ep\":%d,\"state\":false,\"position\":0,\"status\":\"idle\"}",
                type_str, ep_nums[i]);
        }
        snprintf(json_buf + pos, sizeof(json_buf) - pos, "]}");
        web_server_broadcast(json_buf);
        ESP_LOGI(TAG, "Device 0x%04X joined with %d endpoints", addr, num_eps);
        break;
    }
    case EVT_DEVICE_LEFT: {
        if (len < 2) break;
        uint16_t addr = proto_unpack_addr(payload);
        device_manager_remove(addr);
        snprintf(json_buf, sizeof(json_buf),
            "{\"event\":\"device_left\",\"addr\":\"0x%04X\"}", addr);
        web_server_broadcast(json_buf);
        break;
    }
    case EVT_LIGHT_STATE: {
        if (len < 4) break;
        uint16_t addr = proto_unpack_addr(payload);
        uint8_t ep = payload[2];
        bool state = payload[3];
        device_manager_set_light(addr, ep, state);
        snprintf(json_buf, sizeof(json_buf),
            "{\"event\":\"light_state\",\"addr\":\"0x%04X\",\"ep\":%d,\"state\":%s}",
            addr, ep, state ? "true" : "false");
        web_server_broadcast(json_buf);
        break;
    }
    case EVT_SHUTTER_STATE: {
        if (len < 5) break;
        uint16_t addr = proto_unpack_addr(payload);
        uint8_t ep = payload[2];
        uint8_t position = payload[3];
        uint8_t status = payload[4];
        device_manager_set_shutter(addr, ep, position, status);
        const char *st = "idle";
        if (status == 0x05) st = "opening";
        else if (status == 0x0A) st = "closing";
        snprintf(json_buf, sizeof(json_buf),
            "{\"event\":\"shutter_state\",\"addr\":\"0x%04X\",\"ep\":%d,\"position\":%d,\"status\":\"%s\"}",
            addr, ep, position, st);
        web_server_broadcast(json_buf);
        break;
    }
    case EVT_PERMIT_JOIN_STATUS: {
        if (len < 2) break;
        bool active = payload[0];
        uint8_t remaining = payload[1];
        snprintf(json_buf, sizeof(json_buf),
            "{\"event\":\"permit_join\",\"active\":%s,\"remaining\":%d}",
            active ? "true" : "false", remaining);
        web_server_broadcast(json_buf);
        break;
    }
    default:
        ESP_LOGW(TAG, "Unknown UART event: 0x%02X", cmd);
        break;
    }
}

// ============================================================
// Main Entry Point
// ============================================================
void app_main(void) {
    // Initialize NVS (required for WiFi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    // Initialize device manager
    device_manager_init();

    // Initialize UART communication with ZigBee chip
    uart_comm_init();
    uart_comm_set_rx_callback(on_uart_rx);

    // Connect to home WiFi router
    ESP_LOGI(TAG, "Connecting to WiFi...");
    ret = wifi_init_sta();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi connection failed! Check SSID/password in wifi_config.h");
        return;
    }

    // Start web server (HTTP + WebSocket)
    web_server_start();

    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "  Smart Hub WiFi Chip Ready!");
    ESP_LOGI(TAG, "  Open the IP shown above in browser");
    ESP_LOGI(TAG, "========================================");
}

#include <stdio.h>
#include "nvs_flash.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_zigbee_core.h"
#include "uart_comm.h"
#include "zigbee_coordinator.h"

static const char *TAG = "ZIGBEE_CHIP";

void app_main(void) {
    // Initialize NVS (required for ZigBee network keys)
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    // Initialize UART communication with WiFi chip
    uart_comm_init();

    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "  Smart Hub ZigBee Coordinator");
    ESP_LOGI(TAG, "  Starting ZigBee network...");
    ESP_LOGI(TAG, "========================================");

    // Initialize ZigBee coordinator (registers UART callback internally)
    zigbee_coordinator_init();

    // Run ZigBee stack main loop (never returns)
    esp_zb_stack_main_loop();
}

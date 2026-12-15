#pragma once
#include "esp_err.h"
#include <stdbool.h>

// Initialize WiFi in STA mode and connect to home router
esp_err_t wifi_init_sta(void);

// Returns true if WiFi is connected and has an IP
bool wifi_is_connected(void);

#pragma once
#include "esp_err.h"

// Start the HTTP + WebSocket server
esp_err_t web_server_start(void);

// Broadcast a JSON message to all connected WebSocket clients
void web_server_broadcast(const char *json_msg);

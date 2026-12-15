#pragma once
#include <stdint.h>
#include "esp_err.h"

// Callback for received protocol frames
typedef void (*uart_comm_rx_cb_t)(uint8_t cmd, const uint8_t *payload, uint8_t len);

// Initialize UART communication (UART1 on GPIO 4 TX, GPIO 5 RX)
esp_err_t uart_comm_init(void);

// Register callback for received frames
void uart_comm_set_rx_callback(uart_comm_rx_cb_t cb);

// Send a protocol frame (thread-safe)
esp_err_t uart_comm_send(uint8_t cmd, const uint8_t *payload, uint8_t len);

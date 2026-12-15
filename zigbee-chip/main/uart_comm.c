#include "uart_comm.h"
#include "protocol.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>

static const char *TAG = "UART_COMM";

#define UART_PORT       UART_NUM_1
#define UART_TX_PIN     GPIO_NUM_4
#define UART_RX_PIN     GPIO_NUM_5
#define UART_BAUD       115200
#define UART_BUF_SIZE   512

static uart_comm_rx_cb_t s_rx_callback = NULL;

void uart_comm_set_rx_callback(uart_comm_rx_cb_t cb) {
    s_rx_callback = cb;
}

esp_err_t uart_comm_send(uint8_t cmd, const uint8_t *payload, uint8_t len) {
    if (len > PROTO_MAX_PAYLOAD) return ESP_ERR_INVALID_SIZE;

    uint8_t frame[PROTO_FRAME_OVERHEAD + PROTO_MAX_PAYLOAD];
    frame[0] = PROTO_SYNC_BYTE;
    frame[1] = len;
    frame[2] = cmd;
    if (len > 0 && payload) {
        memcpy(&frame[3], payload, len);
    }
    frame[3 + len] = proto_checksum(len, cmd, payload ? payload : frame);

    int written = uart_write_bytes(UART_PORT, frame, 4 + len);
    if (written < 0) {
        ESP_LOGE(TAG, "UART write failed");
        return ESP_FAIL;
    }
    return ESP_OK;
}

// RX task: reads bytes from UART, parses protocol frames
static void uart_rx_task(void *pvParameters) {
    uint8_t byte;
    enum { STATE_SYNC, STATE_LEN, STATE_CMD, STATE_PAYLOAD, STATE_CHECKSUM } state = STATE_SYNC;
    uint8_t frame_len = 0;
    uint8_t frame_cmd = 0;
    uint8_t payload[PROTO_MAX_PAYLOAD];
    uint8_t payload_idx = 0;

    while (1) {
        int rd = uart_read_bytes(UART_PORT, &byte, 1, pdMS_TO_TICKS(100));
        if (rd <= 0) continue;

        switch (state) {
        case STATE_SYNC:
            if (byte == PROTO_SYNC_BYTE) state = STATE_LEN;
            break;
        case STATE_LEN:
            frame_len = byte;
            if (frame_len > PROTO_MAX_PAYLOAD) {
                ESP_LOGW(TAG, "Frame too large: %d", frame_len);
                state = STATE_SYNC;
            } else {
                state = STATE_CMD;
            }
            break;
        case STATE_CMD:
            frame_cmd = byte;
            payload_idx = 0;
            state = (frame_len > 0) ? STATE_PAYLOAD : STATE_CHECKSUM;
            break;
        case STATE_PAYLOAD:
            payload[payload_idx++] = byte;
            if (payload_idx >= frame_len) {
                state = STATE_CHECKSUM;
            }
            break;
        case STATE_CHECKSUM: {
            uint8_t expected = proto_checksum(frame_len, frame_cmd, payload);
            if (byte == expected) {
                ESP_LOGI(TAG, "RX cmd=0x%02X len=%d", frame_cmd, frame_len);
                if (s_rx_callback) {
                    s_rx_callback(frame_cmd, payload, frame_len);
                }
            } else {
                ESP_LOGW(TAG, "Checksum mismatch: got 0x%02X expected 0x%02X", byte, expected);
            }
            state = STATE_SYNC;
            break;
        }
        }
    }
}

esp_err_t uart_comm_init(void) {
    uart_config_t uart_config = {
        .baud_rate = UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(UART_PORT, UART_BUF_SIZE * 2, UART_BUF_SIZE * 2, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_PORT, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    xTaskCreate(uart_rx_task, "uart_rx", 4096, NULL, 10, NULL);
    ESP_LOGI(TAG, "UART%d initialized (TX=%d, RX=%d, %d baud)", UART_PORT, UART_TX_PIN, UART_RX_PIN, UART_BAUD);
    return ESP_OK;
}

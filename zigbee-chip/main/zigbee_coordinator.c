#include "zigbee_coordinator.h"
#include "uart_comm.h"
#include "protocol.h"
#include "esp_zigbee_core.h"
#include "ha/esp_zigbee_ha_standard.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "ZB_COORD";

#define COORDINATOR_ENDPOINT 1

// ============================================================
// Track pending device discovery
// ============================================================
#define MAX_PENDING 10

typedef struct {
    uint16_t addr;
    uint8_t  ep_count;
    uint8_t  ep_nums[16];
    uint8_t  ep_types[16];
    uint8_t  eps_discovered;
    uint8_t  eps_total;
    bool     active;
} pending_device_t;

static pending_device_t s_pending[MAX_PENDING];

static pending_device_t *find_pending(uint16_t addr) {
    for (int i = 0; i < MAX_PENDING; i++) {
        if (s_pending[i].active && s_pending[i].addr == addr) return &s_pending[i];
    }
    return NULL;
}

static pending_device_t *alloc_pending(uint16_t addr) {
    for (int i = 0; i < MAX_PENDING; i++) {
        if (!s_pending[i].active) {
            memset(&s_pending[i], 0, sizeof(pending_device_t));
            s_pending[i].addr = addr;
            s_pending[i].active = true;
            return &s_pending[i];
        }
    }
    return NULL;
}

// ============================================================
// Send device info to WiFi chip over UART
// ============================================================
static void notify_device_joined(pending_device_t *pd) {
    // payload: addr(2B) + num_eps(1B) + [type(1B)+ep(1B)]...
    uint8_t payload[3 + pd->ep_count * 2];
    proto_pack_addr(payload, pd->addr);
    payload[2] = pd->ep_count;
    for (int i = 0; i < pd->ep_count; i++) {
        payload[3 + i * 2] = pd->ep_types[i];
        payload[3 + i * 2 + 1] = pd->ep_nums[i];
    }
    uart_comm_send(EVT_DEVICE_JOINED, payload, 3 + pd->ep_count * 2);
    ESP_LOGI(TAG, "Notified WiFi chip: device 0x%04X joined with %d endpoints",
             pd->addr, pd->ep_count);
    pd->active = false;
}

// ============================================================
// ZDO Callbacks for device discovery
// ============================================================

static void simple_desc_cb(esp_zb_zdp_status_t zdo_status,
                            esp_zb_af_simple_desc_1_1_t *simple_desc,
                            void *user_ctx) {
    uint16_t addr = (uint16_t)(uintptr_t)user_ctx;
    pending_device_t *pd = find_pending(addr);
    if (!pd) return;

    if (zdo_status == ESP_ZB_ZDP_STATUS_SUCCESS && simple_desc) {
        uint8_t ep = simple_desc->endpoint;
        uint16_t device_id = simple_desc->app_device_id;

        uint8_t type = 0;
        if (device_id == ESP_ZB_HA_ON_OFF_LIGHT_DEVICE_ID ||
            device_id == ESP_ZB_HA_DIMMABLE_LIGHT_DEVICE_ID) {
            type = EP_TYPE_LIGHT;
            ESP_LOGI(TAG, "  EP %d = Light (device_id=0x%04X)", ep, device_id);
        } else if (device_id == ESP_ZB_HA_WINDOW_COVERING_DEVICE_ID ||
                   device_id == ESP_ZB_HA_WINDOW_COVERING_CONTROLLER_DEVICE_ID) {
            type = EP_TYPE_SHUTTER;
            ESP_LOGI(TAG, "  EP %d = Shutter (device_id=0x%04X)", ep, device_id);
        } else {
            ESP_LOGW(TAG, "  EP %d = Unknown device_id=0x%04X, treating as light", ep, device_id);
            type = EP_TYPE_LIGHT;
        }

        pd->ep_nums[pd->ep_count] = ep;
        pd->ep_types[pd->ep_count] = type;
        pd->ep_count++;
    }

    pd->eps_discovered++;
    if (pd->eps_discovered >= pd->eps_total) {
        // All endpoints discovered, notify WiFi chip
        if (pd->ep_count > 0) {
            notify_device_joined(pd);
        } else {
            ESP_LOGW(TAG, "Device 0x%04X has no recognized endpoints", addr);
            pd->active = false;
        }
    }
}

static void active_ep_cb(esp_zb_zdp_status_t zdo_status,
                          uint8_t ep_count, uint8_t *ep_list,
                          void *user_ctx) {
    uint16_t addr = (uint16_t)(uintptr_t)user_ctx;

    if (zdo_status != ESP_ZB_ZDP_STATUS_SUCCESS || ep_count == 0) {
        ESP_LOGW(TAG, "Active EP request failed for 0x%04X (status=%d, count=%d)",
                 addr, zdo_status, ep_count);
        return;
    }

    ESP_LOGI(TAG, "Device 0x%04X has %d active endpoints", addr, ep_count);

    pending_device_t *pd = find_pending(addr);
    if (!pd) pd = alloc_pending(addr);
    if (!pd) {
        ESP_LOGW(TAG, "No pending slots for 0x%04X", addr);
        return;
    }
    pd->eps_total = ep_count;
    pd->eps_discovered = 0;

    // Query simple descriptor for each endpoint
    for (int i = 0; i < ep_count; i++) {
        ESP_LOGI(TAG, "  Querying simple desc for EP %d", ep_list[i]);
        esp_zb_zdo_simple_desc_req_param_t desc_req = {
            .addr_of_interest = addr,
            .endpoint = ep_list[i],
        };
        esp_zb_zdo_simple_desc_req(&desc_req, simple_desc_cb, (void *)(uintptr_t)addr);
    }
}

// ============================================================
// ZigBee Action Handler (reports from end devices)
// ============================================================
static esp_err_t zb_action_handler(esp_zb_core_action_callback_id_t callback_id,
                                    const void *message) {
    switch (callback_id) {
    case ESP_ZB_CORE_REPORT_ATTR_CB_ID: {
        const esp_zb_zcl_report_attr_message_t *msg =
            (esp_zb_zcl_report_attr_message_t *)message;
        if (!msg || msg->status != ESP_ZB_ZCL_STATUS_SUCCESS) break;

        uint16_t addr = msg->src_address.u.short_addr;
        uint8_t ep = msg->src_endpoint;

        if (msg->cluster == ESP_ZB_ZCL_CLUSTER_ID_ON_OFF) {
            if (msg->attribute.id == ESP_ZB_ZCL_ATTR_ON_OFF_ON_OFF_ID) {
                bool state = *(bool *)msg->attribute.data.value;
                ESP_LOGI(TAG, "Report: Light 0x%04X EP%d = %s", addr, ep, state ? "ON" : "OFF");
                uint8_t payload[4];
                proto_pack_addr(payload, addr);
                payload[2] = ep;
                payload[3] = state ? 1 : 0;
                uart_comm_send(EVT_LIGHT_STATE, payload, 4);
            }
        } else if (msg->cluster == ESP_ZB_ZCL_CLUSTER_ID_WINDOW_COVERING) {
            if (msg->attribute.id == 0x0008) { // Current position
                uint8_t pos = *(uint8_t *)msg->attribute.data.value;
                ESP_LOGI(TAG, "Report: Shutter 0x%04X EP%d pos=%d%%", addr, ep, pos);
                uint8_t payload[5];
                proto_pack_addr(payload, addr);
                payload[2] = ep;
                payload[3] = pos;
                payload[4] = 0; // status not in this report
                uart_comm_send(EVT_SHUTTER_STATE, payload, 5);
            } else if (msg->attribute.id == 0x000A) { // Operational status
                uint8_t status = *(uint8_t *)msg->attribute.data.value;
                ESP_LOGI(TAG, "Report: Shutter 0x%04X EP%d status=0x%02X", addr, ep, status);
                uint8_t payload[5];
                proto_pack_addr(payload, addr);
                payload[2] = ep;
                payload[3] = 0; // position not in this report
                payload[4] = status;
                uart_comm_send(EVT_SHUTTER_STATE, payload, 5);
            }
        }
        break;
    }
    default:
        break;
    }
    return ESP_OK;
}

// ============================================================
// Signal Handler (network lifecycle)
// ============================================================
void esp_zb_app_signal_handler(esp_zb_app_signal_t *signal_struct) {
    uint32_t *p_sg_p = signal_struct->p_app_signal;
    esp_err_t err_status = signal_struct->esp_err_status;
    esp_zb_app_signal_type_t sig_type = *p_sg_p;

    switch (sig_type) {
    case ESP_ZB_ZDO_SIGNAL_SKIP_STARTUP:
        ESP_LOGI(TAG, "ZigBee stack initialized");
        esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_INITIALIZATION);
        break;

    case ESP_ZB_BDB_SIGNAL_DEVICE_FIRST_START:
    case ESP_ZB_BDB_SIGNAL_DEVICE_REBOOT:
        if (err_status == ESP_OK) {
            if (esp_zb_bdb_is_factory_new()) {
                ESP_LOGI(TAG, "Forming ZigBee network...");
                esp_zb_bdb_start_top_level_commissioning(
                    ESP_ZB_BDB_MODE_NETWORK_FORMATION);
            } else {
                ESP_LOGI(TAG, "Coordinator rebooted. Network already formed.");
                ESP_LOGI(TAG, "PAN ID: 0x%04hx, Channel: %d",
                         esp_zb_get_pan_id(), esp_zb_get_current_channel());
            }
        } else {
            ESP_LOGE(TAG, "Init failed (0x%x). Retrying...", err_status);
            esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_INITIALIZATION);
        }
        break;

    case ESP_ZB_BDB_SIGNAL_FORMATION:
        if (err_status == ESP_OK) {
            ESP_LOGI(TAG, "=== ZigBee Network Formed! ===");
            ESP_LOGI(TAG, "PAN ID: 0x%04hx, Channel: %d",
                     esp_zb_get_pan_id(), esp_zb_get_current_channel());
            // Open steering to allow devices to join
            esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_NETWORK_STEERING);
        } else {
            ESP_LOGW(TAG, "Network formation failed (0x%x). Retrying...", err_status);
            esp_zb_bdb_start_top_level_commissioning(ESP_ZB_BDB_MODE_NETWORK_FORMATION);
        }
        break;

    case ESP_ZB_BDB_SIGNAL_STEERING:
        if (err_status == ESP_OK) {
            ESP_LOGI(TAG, "Network steering complete. Ready for devices.");
        }
        break;

    case ESP_ZB_ZDO_SIGNAL_DEVICE_ANNCE: {
        esp_zb_zdo_signal_device_annce_params_t *dev_annce =
            (esp_zb_zdo_signal_device_annce_params_t *)
                esp_zb_app_signal_get_params(p_sg_p);
        uint16_t addr = dev_annce->device_short_addr;
        ESP_LOGI(TAG, "=== New device announced: 0x%04X ===", addr);

        // Query active endpoints to discover device capabilities
        esp_zb_zdo_active_ep_req_param_t req = {
            .addr_of_interest = addr,
        };
        esp_zb_zdo_active_ep_req(&req, active_ep_cb, (void *)(uintptr_t)addr);
        break;
    }

    case ESP_ZB_ZDO_SIGNAL_LEAVE_INDICATION: {
        esp_zb_zdo_signal_leave_indication_params_t *leave_params =
            (esp_zb_zdo_signal_leave_indication_params_t *)
                esp_zb_app_signal_get_params(p_sg_p);
        if (leave_params) {
            ESP_LOGI(TAG, "Device left network: short_addr=0x%04X",
                     leave_params->short_addr);
            uint8_t payload[2];
            proto_pack_addr(payload, leave_params->short_addr);
            uart_comm_send(EVT_DEVICE_LEFT, payload, 2);
        }
        break;
    }

    default:
        ESP_LOGI(TAG, "ZDO signal: 0x%x, status: %d", sig_type, err_status);
        break;
    }
}

// ============================================================
// Handle commands from WiFi chip via UART
// ============================================================
static void on_uart_rx(uint8_t cmd, const uint8_t *payload, uint8_t len) {
    switch (cmd) {
    case CMD_PERMIT_JOIN: {
        if (len < 1) break;
        uint8_t duration = payload[0];
        ESP_LOGI(TAG, "Permit join: %d seconds", duration);

        esp_zb_lock_acquire(portMAX_DELAY);
        esp_zb_bdb_open_network(duration);
        esp_zb_lock_release();

        // Notify WiFi chip that pairing started
        uint8_t resp[2] = { 1, duration };
        uart_comm_send(EVT_PERMIT_JOIN_STATUS, resp, 2);
        break;
    }
    case CMD_LIGHT_SET: {
        if (len < 4) break;
        uint16_t addr = proto_unpack_addr(payload);
        uint8_t ep = payload[2];
        bool state = payload[3];
        ESP_LOGI(TAG, "Light set: 0x%04X EP%d = %s", addr, ep, state ? "ON" : "OFF");

        esp_zb_zcl_on_off_cmd_t cmd_req = {
            .zcl_basic_cmd = {
                .dst_addr_u.addr_short = addr,
                .dst_endpoint = ep,
                .src_endpoint = COORDINATOR_ENDPOINT,
            },
            .address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT,
            .on_off_cmd_id = state ? ESP_ZB_ZCL_CMD_ON_OFF_ON_ID
                                   : ESP_ZB_ZCL_CMD_ON_OFF_OFF_ID,
        };
        esp_zb_lock_acquire(portMAX_DELAY);
        esp_zb_zcl_on_off_cmd_req(&cmd_req);
        esp_zb_lock_release();
        break;
    }
    case CMD_SHUTTER_CMD: {
        if (len < 5) break;
        uint16_t addr = proto_unpack_addr(payload);
        uint8_t ep = payload[2];
        uint8_t subcmd = payload[3];
        uint8_t value = payload[4];

        ESP_LOGI(TAG, "Shutter cmd: 0x%04X EP%d subcmd=%d value=%d",
                 addr, ep, subcmd, value);

        if (subcmd == SHUTTER_SUBCMD_SET_POSITION) {
            // Use attribute write for position setting
            esp_zb_zcl_write_attr_cmd_t write_cmd = {
                .zcl_basic_cmd = {
                    .dst_addr_u.addr_short = addr,
                    .dst_endpoint = ep,
                    .src_endpoint = COORDINATOR_ENDPOINT,
                },
                .address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT,
                .clusterID = ESP_ZB_ZCL_CLUSTER_ID_WINDOW_COVERING,
                .attr_number = 1,
            };
            esp_zb_zcl_attribute_t attr_field = {
                .id = 0x0008,  // Current position lift percentage
                .data = {
                    .type = ESP_ZB_ZCL_ATTR_TYPE_U8,
                    .size = 1,
                    .value = &value,
                }
            };
            write_cmd.attr_field = &attr_field;

            esp_zb_lock_acquire(portMAX_DELAY);
            esp_zb_zcl_write_attr_cmd_req(&write_cmd);
            esp_zb_lock_release();
        } else {
            // Use window covering movement commands
            uint8_t zb_cmd;
            switch (subcmd) {
            case SHUTTER_SUBCMD_OPEN:  zb_cmd = ESP_ZB_ZCL_CMD_WINDOW_COVERING_UP_OPEN; break;
            case SHUTTER_SUBCMD_CLOSE: zb_cmd = ESP_ZB_ZCL_CMD_WINDOW_COVERING_DOWN_CLOSE; break;
            case SHUTTER_SUBCMD_STOP:  zb_cmd = ESP_ZB_ZCL_CMD_WINDOW_COVERING_STOP; break;
            default: return;
            }

            esp_zb_zcl_window_covering_cluster_send_cmd_req_t wc_cmd = {
                .zcl_basic_cmd = {
                    .dst_addr_u.addr_short = addr,
                    .dst_endpoint = ep,
                    .src_endpoint = COORDINATOR_ENDPOINT,
                },
                .address_mode = ESP_ZB_APS_ADDR_MODE_16_ENDP_PRESENT,
                .cmd_id = zb_cmd,
            };
            esp_zb_lock_acquire(portMAX_DELAY);
            esp_zb_zcl_window_covering_cluster_send_cmd_req(&wc_cmd);
            esp_zb_lock_release();
        }
        break;
    }
    default:
        ESP_LOGW(TAG, "Unknown UART command: 0x%02X", cmd);
        break;
    }
}

// ============================================================
// Initialization
// ============================================================
void zigbee_coordinator_init(void) {
    memset(s_pending, 0, sizeof(s_pending));

    // Register UART callback
    uart_comm_set_rx_callback(on_uart_rx);

    // Configure ZigBee platform
    esp_zb_platform_config_t config = {
        .radio_config = { .radio_mode = ZB_RADIO_MODE_NATIVE },
        .host_config = { .host_connection_mode = ZB_HOST_CONNECTION_MODE_NONE },
    };
    ESP_ERROR_CHECK(esp_zb_platform_config(&config));

    // Initialize as coordinator
    esp_zb_cfg_t zb_cfg = {
        .esp_zb_role = ESP_ZB_DEVICE_TYPE_COORDINATOR,
        .install_code_policy = false,
        .nwk_cfg.zczr_cfg.max_children = 20,
    };
    esp_zb_init(&zb_cfg);

    // Register coordinator endpoint (minimal HA gateway)
    esp_zb_ep_list_t *ep_list = esp_zb_ep_list_create();
    esp_zb_cluster_list_t *cluster_list = esp_zb_zcl_cluster_list_create();

    // Add basic cluster
    esp_zb_attribute_list_t *basic_cluster = esp_zb_basic_cluster_create(NULL);
    esp_zb_basic_cluster_add_attr(basic_cluster,
        ESP_ZB_ZCL_ATTR_BASIC_MANUFACTURER_NAME_ID, "\x0cAshraf Atshy");
    esp_zb_basic_cluster_add_attr(basic_cluster,
        ESP_ZB_ZCL_ATTR_BASIC_MODEL_IDENTIFIER_ID, "\x09Smart Hub");
    esp_zb_cluster_list_add_basic_cluster(cluster_list, basic_cluster,
        ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    // Add identify cluster (required by HA profile)
    esp_zb_attribute_list_t *identify_cluster = esp_zb_identify_cluster_create(NULL);
    esp_zb_cluster_list_add_identify_cluster(cluster_list, identify_cluster,
        ESP_ZB_ZCL_CLUSTER_SERVER_ROLE);

    esp_zb_endpoint_config_t ep_config = {
        .endpoint = COORDINATOR_ENDPOINT,
        .app_profile_id = ESP_ZB_AF_HA_PROFILE_ID,
        .app_device_id = ESP_ZB_HA_HOME_GATEWAY_DEVICE_ID,
        .app_device_version = 0,
    };
    esp_zb_ep_list_add_ep(ep_list, cluster_list, ep_config);
    esp_zb_device_register(ep_list);

    // Register action handler for attribute reports
    esp_zb_core_action_handler_register(zb_action_handler);

    // Set channel mask and start
    esp_zb_set_primary_network_channel_set(ESP_ZB_TRANSCEIVER_ALL_CHANNELS_MASK);

    ESP_LOGI(TAG, "ZigBee coordinator initialized");
    esp_zb_start(false);
}

void zigbee_coordinator_permit_join(uint8_t duration) {
    esp_zb_lock_acquire(portMAX_DELAY);
    esp_zb_bdb_open_network(duration);
    esp_zb_lock_release();
}

void zigbee_coordinator_light_set(uint16_t addr, uint8_t endpoint, bool state) {
    uint8_t payload[4];
    proto_pack_addr(payload, addr);
    payload[2] = endpoint;
    payload[3] = state ? 1 : 0;
    on_uart_rx(CMD_LIGHT_SET, payload, 4);
}

void zigbee_coordinator_shutter_cmd(uint16_t addr, uint8_t endpoint,
                                     uint8_t subcmd, uint8_t value) {
    uint8_t payload[5];
    proto_pack_addr(payload, addr);
    payload[2] = endpoint;
    payload[3] = subcmd;
    payload[4] = value;
    on_uart_rx(CMD_SHUTTER_CMD, payload, 5);
}

#include "web_server.h"
#include "device_manager.h"
#include "uart_comm.h"
#include "protocol.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "cJSON.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "WEB_SERVER";
static httpd_handle_t s_server = NULL;

// ============================================================
// Embedded Web Page (HTML + CSS + JS)
// ============================================================
static const char INDEX_HTML[] =
"<!DOCTYPE html>"
"<html lang=\"en\"><head>"
"<meta charset=\"UTF-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1.0\">"
"<title>Smart Hub</title>"
"<link href=\"https://fonts.googleapis.com/css2?family=Inter:wght@300;400;500;600;700&display=swap\" rel=\"stylesheet\">"
"<style>"
"*{margin:0;padding:0;box-sizing:border-box}"
"body{font-family:'Inter',sans-serif;background:#0f172a;color:#f1f5f9;min-height:100vh;"
"background-image:radial-gradient(ellipse at 20% 50%,rgba(124,58,237,0.08) 0%,transparent 50%),"
"radial-gradient(ellipse at 80% 20%,rgba(6,182,212,0.06) 0%,transparent 50%)}"
".container{max-width:900px;margin:0 auto;padding:20px}"
"header{text-align:center;padding:30px 0 20px}"
"header h1{font-size:2rem;font-weight:700;background:linear-gradient(135deg,#7c3aed,#06b6d4);"
"-webkit-background-clip:text;-webkit-text-fill-color:transparent;margin-bottom:6px}"
"header p{color:#94a3b8;font-size:0.9rem}"
".status-bar{display:flex;align-items:center;justify-content:center;gap:8px;margin:10px 0}"
".status-dot{width:10px;height:10px;border-radius:50%;background:#ef4444;transition:background 0.3s}"
".status-dot.connected{background:#22c55e;box-shadow:0 0 8px rgba(34,197,94,0.5)}"
".status-text{font-size:0.85rem;color:#94a3b8}"
".controls{display:flex;align-items:center;justify-content:center;gap:16px;margin:24px 0}"
".btn{border:none;padding:12px 28px;border-radius:12px;font-family:'Inter',sans-serif;"
"font-size:0.95rem;font-weight:600;cursor:pointer;transition:all 0.2s;outline:none}"
".btn-primary{background:linear-gradient(135deg,#7c3aed,#6d28d9);color:#fff;"
"box-shadow:0 4px 15px rgba(124,58,237,0.3)}"
".btn-primary:hover{transform:translateY(-2px);box-shadow:0 6px 20px rgba(124,58,237,0.4)}"
".btn-primary:active{transform:translateY(0)}"
".btn-primary.pairing{animation:pulse 1.5s infinite}"
"@keyframes pulse{0%,100%{box-shadow:0 4px 15px rgba(124,58,237,0.3)}"
"50%{box-shadow:0 4px 30px rgba(124,58,237,0.6)}}"
".pair-timer{color:#06b6d4;font-weight:600;font-size:0.95rem;min-width:80px}"
".devices-grid{display:grid;gap:16px;margin-top:16px}"
".device-card{background:rgba(30,41,59,0.7);backdrop-filter:blur(12px);"
"border:1px solid rgba(148,163,184,0.1);border-radius:16px;padding:20px;"
"animation:slideIn 0.4s ease-out}"
"@keyframes slideIn{from{opacity:0;transform:translateY(20px)}to{opacity:1;transform:translateY(0)}}"
".device-header{display:flex;align-items:center;justify-content:space-between;margin-bottom:16px;"
"padding-bottom:12px;border-bottom:1px solid rgba(148,163,184,0.1)}"
".device-addr{font-size:0.85rem;color:#94a3b8;font-family:monospace;background:rgba(148,163,184,0.1);"
"padding:4px 10px;border-radius:6px}"
".device-badge{font-size:0.75rem;color:#22c55e;font-weight:500}"
".ep-row{display:flex;align-items:center;justify-content:space-between;padding:10px 0;"
"border-bottom:1px solid rgba(148,163,184,0.05)}"
".ep-row:last-child{border-bottom:none}"
".ep-label{display:flex;align-items:center;gap:8px;font-size:0.9rem}"
".ep-icon{font-size:1.2rem}"
".ep-controls{display:flex;align-items:center;gap:8px}"
".toggle{position:relative;width:48px;height:26px;cursor:pointer}"
".toggle input{opacity:0;width:0;height:0}"
".toggle-slider{position:absolute;inset:0;background:#334155;border-radius:26px;"
"transition:0.3s}"
".toggle-slider:before{content:'';position:absolute;height:20px;width:20px;left:3px;"
"bottom:3px;background:#94a3b8;border-radius:50%;transition:0.3s}"
".toggle input:checked+.toggle-slider{background:linear-gradient(135deg,#7c3aed,#6d28d9)}"
".toggle input:checked+.toggle-slider:before{transform:translateX(22px);background:#fff}"
".btn-sm{padding:8px 14px;font-size:0.8rem;border-radius:8px;border:1px solid rgba(148,163,184,0.2);"
"background:rgba(148,163,184,0.1);color:#f1f5f9;cursor:pointer;font-family:'Inter',sans-serif;"
"transition:all 0.2s}"
".btn-sm:hover{background:rgba(148,163,184,0.2);border-color:rgba(148,163,184,0.3)}"
".btn-sm.active-up{background:rgba(34,197,94,0.2);border-color:#22c55e;color:#22c55e}"
".btn-sm.active-down{background:rgba(239,68,68,0.2);border-color:#ef4444;color:#ef4444}"
".shutter-pos{font-size:0.8rem;color:#06b6d4;font-weight:600;min-width:36px;text-align:center}"
".empty-state{text-align:center;padding:60px 20px;color:#64748b}"
".empty-state .icon{font-size:3rem;margin-bottom:16px}"
".empty-state p{font-size:0.95rem}"
".toast{position:fixed;bottom:20px;right:20px;padding:12px 20px;border-radius:10px;"
"font-size:0.85rem;font-weight:500;z-index:100;animation:toastIn 0.3s ease-out;"
"box-shadow:0 8px 25px rgba(0,0,0,0.3)}"
".toast-success{background:rgba(34,197,94,0.9);color:#fff}"
".toast-info{background:rgba(6,182,212,0.9);color:#fff}"
"@keyframes toastIn{from{opacity:0;transform:translateY(20px)}to{opacity:1;transform:translateY(0)}}"
"</style></head><body>"
"<div class=\"container\">"
"<header><h1>Smart Hub</h1><p>ZigBee Device Controller</p></header>"
"<div class=\"status-bar\">"
"<div class=\"status-dot\" id=\"statusDot\"></div>"
"<span class=\"status-text\" id=\"statusText\">Connecting...</span>"
"</div>"
"<div class=\"controls\">"
"<button class=\"btn btn-primary\" id=\"pairBtn\" onclick=\"togglePairing()\">Start Pairing</button>"
"<span class=\"pair-timer\" id=\"pairTimer\"></span>"
"</div>"
"<div class=\"devices-grid\" id=\"devicesGrid\">"
"<div class=\"empty-state\" id=\"emptyState\">"
"<div class=\"icon\">📡</div>"
"<p>No devices paired yet.<br>Click <b>Start Pairing</b> to add devices.</p>"
"</div></div></div>"
"<script>"
"let ws,devices={},pairingActive=false,pairCountdown=0,pairInterval=null;"
"function connect(){"
"const host=location.hostname||'localhost';"
"ws=new WebSocket('ws://'+host+':80/ws');"
"ws.onopen=()=>{setStatus(true);ws.send(JSON.stringify({cmd:'get_devices'}))};"
"ws.onclose=()=>{setStatus(false);setTimeout(connect,2000)};"
"ws.onerror=()=>{ws.close()};"
"ws.onmessage=(e)=>{try{handleMsg(JSON.parse(e.data))}catch(err){console.error(err)}}"
"}"
"function setStatus(on){"
"document.getElementById('statusDot').className='status-dot'+(on?' connected':'');"
"document.getElementById('statusText').textContent=on?'Connected':'Disconnected'}"
"function handleMsg(m){"
"if(m.event==='devices'){devices={};(m.devices||[]).forEach(d=>{devices[d.addr]=d});renderDevices()}"
"else if(m.event==='device_joined'){devices[m.addr]=m;renderDevices();showToast('Device '+m.addr+' joined!','success')}"
"else if(m.event==='device_left'){delete devices[m.addr];renderDevices();showToast('Device '+m.addr+' left','info')}"
"else if(m.event==='light_state'){updateLight(m.addr,m.ep,m.state)}"
"else if(m.event==='shutter_state'){updateShutter(m.addr,m.ep,m.position,m.status)}"
"else if(m.event==='permit_join'){setPairState(m.active,m.remaining)}"
"}"
"function togglePairing(){"
"if(!pairingActive){ws.send(JSON.stringify({cmd:'permit_join',duration:60}))}"
"}"
"function setPairState(active,remaining){"
"pairingActive=active;const btn=document.getElementById('pairBtn');"
"const timer=document.getElementById('pairTimer');"
"if(active){btn.classList.add('pairing');btn.textContent='Pairing...';"
"pairCountdown=remaining;timer.textContent=pairCountdown+'s';"
"clearInterval(pairInterval);pairInterval=setInterval(()=>{"
"pairCountdown--;timer.textContent=pairCountdown+'s';"
"if(pairCountdown<=0){clearInterval(pairInterval);setPairState(false,0)}"
"},1000)}else{btn.classList.remove('pairing');btn.textContent='Start Pairing';"
"timer.textContent='';clearInterval(pairInterval)}}"
"function renderDevices(){"
"const grid=document.getElementById('devicesGrid');"
"const keys=Object.keys(devices);"
"if(keys.length===0){grid.innerHTML='<div class=\"empty-state\" id=\"emptyState\">"
"<div class=\"icon\">📡</div><p>No devices paired yet.<br>Click <b>Start Pairing</b> to add devices.</p></div>';return}"
"let html='';"
"keys.forEach(addr=>{"
"const dev=devices[addr];html+='<div class=\"device-card\" id=\"dev-'+addr+'\">';"
"html+='<div class=\"device-header\"><span class=\"device-addr\">'+addr+'</span>';"
"html+='<span class=\"device-badge\">Online</span></div>';"
"(dev.endpoints||[]).forEach((ep,idx)=>{"
"html+='<div class=\"ep-row\">';"
"if(ep.type==='light'){"
"html+='<div class=\"ep-label\"><span class=\"ep-icon\">💡</span>Light '+ep.ep+'</div>';"
"html+='<div class=\"ep-controls\"><label class=\"toggle\">';"
"html+='<input type=\"checkbox\" '+(ep.state?'checked':'')+' onchange=\"setLight(\\''+addr+'\\','+ep.ep+',this.checked)\">';"
"html+='<span class=\"toggle-slider\"></span></label></div>'"
"}else if(ep.type==='shutter'){"
"const st=ep.status||'idle';"
"html+='<div class=\"ep-label\"><span class=\"ep-icon\">🪟</span>Shutter '+ep.ep+'</div>';"
"html+='<div class=\"ep-controls\">';"
"html+='<button class=\"btn-sm'+(st==='opening'?' active-up':'')+'\" onclick=\"shutterCmd(\\''+addr+'\\','+ep.ep+',\\'open\\')\">▲</button>';"
"html+='<button class=\"btn-sm\" onclick=\"shutterCmd(\\''+addr+'\\','+ep.ep+',\\'stop\\')\">■</button>';"
"html+='<button class=\"btn-sm'+(st==='closing'?' active-down':'')+'\" onclick=\"shutterCmd(\\''+addr+'\\','+ep.ep+',\\'close\\')\">▼</button>';"
"html+='<span class=\"shutter-pos\" id=\"pos-'+addr+'-'+ep.ep+'\">'+(ep.position||0)+'%</span>';"
"html+='</div>'"
"}"
"html+='</div>'});"
"html+='</div>'});"
"grid.innerHTML=html}"
"function setLight(addr,ep,state){"
"ws.send(JSON.stringify({cmd:'light_set',addr:addr,ep:ep,state:state}));"
"if(devices[addr]){devices[addr].endpoints.forEach(e=>{if(e.ep===ep)e.state=state})}}"
"function shutterCmd(addr,ep,action){"
"ws.send(JSON.stringify({cmd:'shutter_'+action,addr:addr,ep:ep}))}"
"function updateLight(addr,ep,state){"
"if(devices[addr]){devices[addr].endpoints.forEach(e=>{if(e.ep===ep)e.state=state});renderDevices()}}"
"function updateShutter(addr,ep,pos,status){"
"if(devices[addr]){devices[addr].endpoints.forEach(e=>{"
"if(e.ep===ep){e.position=pos;e.status=status}});renderDevices()}}"
"function showToast(msg,type){"
"const t=document.createElement('div');t.className='toast toast-'+type;t.textContent=msg;"
"document.body.appendChild(t);setTimeout(()=>t.remove(),3000)}"
"connect();"
"</script></body></html>";

// ============================================================
// WebSocket Handler
// ============================================================

static esp_err_t ws_handler(httpd_req_t *req) {
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "WebSocket handshake from client");
        return ESP_OK;
    }

    httpd_ws_frame_t ws_pkt;
    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;

    esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 0);
    if (ret != ESP_OK) return ret;
    if (ws_pkt.len == 0) return ESP_OK;

    uint8_t *buf = malloc(ws_pkt.len + 1);
    if (!buf) return ESP_ERR_NO_MEM;
    ws_pkt.payload = buf;
    ret = httpd_ws_recv_frame(req, &ws_pkt, ws_pkt.len);
    if (ret != ESP_OK) { free(buf); return ret; }
    buf[ws_pkt.len] = '\0';

    ESP_LOGI(TAG, "WS recv: %s", (char *)buf);

    // Parse JSON command from browser
    cJSON *json = cJSON_Parse((char *)buf);
    free(buf);
    if (!json) return ESP_OK;

    const char *cmd = cJSON_GetStringValue(cJSON_GetObjectItem(json, "cmd"));
    if (!cmd) { cJSON_Delete(json); return ESP_OK; }

    if (strcmp(cmd, "get_devices") == 0) {
        char *json_str = device_manager_to_json();
        if (json_str) {
            httpd_ws_frame_t resp = {
                .type = HTTPD_WS_TYPE_TEXT,
                .payload = (uint8_t *)json_str,
                .len = strlen(json_str),
            };
            httpd_ws_send_frame(req, &resp);
            free(json_str);
        }
    } else if (strcmp(cmd, "permit_join") == 0) {
        int duration = 60;
        cJSON *dur = cJSON_GetObjectItem(json, "duration");
        if (dur && cJSON_IsNumber(dur)) duration = dur->valueint;
        uint8_t payload[] = { (uint8_t)duration };
        uart_comm_send(CMD_PERMIT_JOIN, payload, 1);
    } else if (strcmp(cmd, "light_set") == 0) {
        const char *addr_str = cJSON_GetStringValue(cJSON_GetObjectItem(json, "addr"));
        cJSON *ep_j = cJSON_GetObjectItem(json, "ep");
        cJSON *state_j = cJSON_GetObjectItem(json, "state");
        if (addr_str && ep_j && state_j) {
            uint16_t addr = (uint16_t)strtol(addr_str, NULL, 0);
            uint8_t payload[4];
            proto_pack_addr(payload, addr);
            payload[2] = (uint8_t)ep_j->valueint;
            payload[3] = cJSON_IsTrue(state_j) ? 1 : 0;
            uart_comm_send(CMD_LIGHT_SET, payload, 4);
            device_manager_set_light(addr, payload[2], payload[3]);
        }
    } else if (strncmp(cmd, "shutter_", 8) == 0) {
        const char *action = cmd + 8; // "open", "close", "stop", "set_pos"
        const char *addr_str = cJSON_GetStringValue(cJSON_GetObjectItem(json, "addr"));
        cJSON *ep_j = cJSON_GetObjectItem(json, "ep");
        if (addr_str && ep_j) {
            uint16_t addr = (uint16_t)strtol(addr_str, NULL, 0);
            uint8_t payload[5];
            proto_pack_addr(payload, addr);
            payload[2] = (uint8_t)ep_j->valueint;
            payload[4] = 0;
            if (strcmp(action, "open") == 0) payload[3] = SHUTTER_SUBCMD_OPEN;
            else if (strcmp(action, "close") == 0) payload[3] = SHUTTER_SUBCMD_CLOSE;
            else if (strcmp(action, "stop") == 0) payload[3] = SHUTTER_SUBCMD_STOP;
            else if (strcmp(action, "set_pos") == 0) {
                payload[3] = SHUTTER_SUBCMD_SET_POSITION;
                cJSON *val = cJSON_GetObjectItem(json, "value");
                if (val) payload[4] = (uint8_t)val->valueint;
            }
            uart_comm_send(CMD_SHUTTER_CMD, payload, 5);
        }
    }

    cJSON_Delete(json);
    return ESP_OK;
}

// ============================================================
// Root page handler
// ============================================================
static esp_err_t root_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, INDEX_HTML, sizeof(INDEX_HTML) - 1);
    return ESP_OK;
}

// ============================================================
// Broadcast to all WebSocket clients
// ============================================================
void web_server_broadcast(const char *json_msg) {
    if (!s_server) return;

    size_t max_clients = 8;
    int client_fds[8];
    size_t num_clients = max_clients;

    if (httpd_get_client_list(s_server, &num_clients, client_fds) != ESP_OK) return;

    for (int i = 0; i < num_clients; i++) {
        httpd_ws_client_info_t info = httpd_ws_get_fd_info(s_server, client_fds[i]);
        if (info == HTTPD_WS_CLIENT_WEBSOCKET) {
            httpd_ws_frame_t frame = {
                .type = HTTPD_WS_TYPE_TEXT,
                .payload = (uint8_t *)json_msg,
                .len = strlen(json_msg),
            };
            httpd_ws_send_frame_async(s_server, client_fds[i], &frame);
        }
    }
}

// ============================================================
// Start server
// ============================================================
esp_err_t web_server_start(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 8;
    config.stack_size = 8192;

    if (httpd_start(&s_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return ESP_FAIL;
    }

    httpd_uri_t root_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = root_handler,
    };
    httpd_register_uri_handler(s_server, &root_uri);

    httpd_uri_t ws_uri = {
        .uri = "/ws",
        .method = HTTP_GET,
        .handler = ws_handler,
        .is_websocket = true,
    };
    httpd_register_uri_handler(s_server, &ws_uri);

    ESP_LOGI(TAG, "Web server started on port 80");
    return ESP_OK;
}

// Station setup web page. See webcfg.h.
#include "webcfg.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h> // strcasecmp
#include <string>
#include "esp_http_server.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "k4.h"
#include "net_wifi.h"
#include "store.h"
#include "display.h"
#include "ui.h"

static const char *TAG = "web";
static const size_t kMaxBody = 4096;

// ---------------------------------------------------------------- helpers
static std::string esc(const char *s)
{
    std::string o;
    for (; *s; s++) {
        switch (*s) {
        case '&': o += "&amp;"; break;
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '"': o += "&quot;"; break;
        case '\'': o += "&#39;"; break;
        default: o += *s;
        }
    }
    return o;
}

// JSON escaping: esc() is for HTML and would break the JSON body.
static std::string jesc(const std::string &s)
{
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') {
            o += '\\';
            o += c;
        } else if ((unsigned char)c < 0x20) {
            o += ' ';
        } else {
            o += c;
        }
    }
    return o;
}

// A page on another site can post here from the browser the user has open and key the
// transmitter. Browsers send Origin on every cross-site POST, so refuse anything that is not
// this stick. Tools that send no Origin (curl, a script) are still accepted.
static bool from_this_page(httpd_req_t *req)
{
    char origin[96];
    if (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK) return true;
    const char *h = strstr(origin, "://");
    if (!h) return false;
    char host[64], self[64];
    strlcpy(host, h + 3, sizeof(host));
    if (httpd_req_get_hdr_value_str(req, "Host", self, sizeof(self)) != ESP_OK) return false;
    // host names only: the ports of the two headers can differ
    char *c = strrchr(host, ':');
    if (c && !strchr(host, ']')) *c = 0;
    c = strrchr(self, ':');
    if (c && !strchr(self, ']')) *c = 0;
    return host[0] && strcasecmp(host, self) == 0;
}

static int hexv(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c = (char)tolower((unsigned char)c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static std::string urldecode(const char *p, size_t n)
{
    std::string o;
    for (size_t i = 0; i < n; i++) {
        if (p[i] == '+') o += ' ';
        else if (p[i] == '%' && i + 2 < n && hexv(p[i + 1]) >= 0 && hexv(p[i + 2]) >= 0) {
            o += (char)(hexv(p[i + 1]) * 16 + hexv(p[i + 2]));
            i += 2;
        } else o += p[i];
    }
    return o;
}

// Value of `key` in an x-www-form-urlencoded body; false if absent.
static bool field(const std::string &body, const char *key, std::string &out)
{
    size_t kl = strlen(key), pos = 0;
    while (pos <= body.size()) {
        size_t end = body.find('&', pos);
        if (end == std::string::npos) end = body.size();
        size_t eq = body.find('=', pos);
        if (eq != std::string::npos && eq < end && eq - pos == kl && body.compare(pos, kl, key) == 0) {
            out = urldecode(body.data() + eq + 1, end - eq - 1);
            // trim
            while (!out.empty() && isspace((unsigned char)out.back())) out.pop_back();
            size_t s = 0;
            while (s < out.size() && isspace((unsigned char)out[s])) s++;
            out.erase(0, s);
            return true;
        }
        pos = end + 1;
    }
    return false;
}

static void put(char *dst, size_t n, const std::string &v) { strlcpy(dst, v.c_str(), n); }

// ---------------------------------------------------------------- browser audio
// The page plays the radio's audio itself, so the stick sends plain 16-bit PCM: WebCodecs
// (Opus in the browser) needs a secure page, and this page is served over http on the local
// network. Each record is [length LE16][PCM bytes], after a 10-byte header.
static const int kWebSlot = 642;    // 2 bytes + 320 samples * 2 bytes, with room to spare
static const int kWebSlots = 40;    // 800 ms
static uint8_t(*s_webq)[kWebSlot] = nullptr; // PSRAM ring
static int s_web_head = 0, s_web_tail = 0;
static SemaphoreHandle_t s_web_mux = nullptr;
static volatile int s_web_clients = 0;
static volatile bool s_web_busy = false; // one listener at a time
static const uint32_t kWebKeepAliveMs = 200; // an empty record keeps a quiet stream honest

// Browser audio needs the Opus path: audio straight from the station, not Mumble.
static bool webaudio_ok() { return store_relay().use_relay && store_station_audio(); }

void webaudio_push(const int16_t *pcm, size_t samples)
{
    if (s_web_clients <= 0 || !s_webq || !pcm || samples == 0) return;
    size_t bytes = samples * 2;
    if (bytes > (size_t)kWebSlot - 2) bytes = (size_t)kWebSlot - 2;
    if (xSemaphoreTake(s_web_mux, 0) != pdTRUE) return; // never wait: a lost 20 ms is not heard
    int next = (s_web_head + 1) % kWebSlots;
    if (next != s_web_tail) {
        s_webq[s_web_head][0] = (uint8_t)(bytes & 0xFF);
        s_webq[s_web_head][1] = (uint8_t)(bytes >> 8);
        memcpy(s_webq[s_web_head] + 2, pcm, bytes);
        s_web_head = next;
    }
    xSemaphoreGive(s_web_mux);
}

static esp_err_t get_stream(httpd_req_t *req)
{
    if (!webaudio_ok()) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "browser audio needs Opus audio");
        return ESP_FAIL;
    }
    if (s_web_busy) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "one listener at a time");
        return ESP_FAIL;
    }
    s_web_busy = true;
    s_web_clients = s_web_clients + 1;
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    // start with the next frame, not with what the speaker has already played
    xSemaphoreTake(s_web_mux, portMAX_DELAY);
    s_web_head = s_web_tail = 0;
    xSemaphoreGive(s_web_mux);
    uint8_t hdr[10] = {'R', 'S', 'P', 'C', 'M', '0', '1', (uint8_t)(AUDIO_RATE & 0xFF),
                       (uint8_t)(AUDIO_RATE >> 8), 1};
    esp_err_t err = httpd_resp_send_chunk(req, (const char *)hdr, sizeof(hdr));
    uint32_t last = (uint32_t)(esp_timer_get_time() / 1000);
    static uint8_t out[2 * 642];
    while (err == ESP_OK) {
        size_t used = 0;
        xSemaphoreTake(s_web_mux, portMAX_DELAY);
        while (s_web_tail != s_web_head && used + kWebSlot <= sizeof(out)) {
            const uint8_t *e = s_webq[s_web_tail];
            size_t n = (size_t)(e[0] | (e[1] << 8)) + 2;
            memcpy(out + used, e, n);
            used += n;
            s_web_tail = (s_web_tail + 1) % kWebSlots;
        }
        xSemaphoreGive(s_web_mux);
        if (used) {
            err = httpd_resp_send_chunk(req, (const char *)out, used);
            last = (uint32_t)(esp_timer_get_time() / 1000);
            continue;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        if (now - last >= kWebKeepAliveMs) {
            // no audio (a transmission, or a quiet receiver): an empty record. The browser skips
            // it, and a client that has gone away fails here instead of later.
            static const uint8_t keepalive[2] = {0, 0};
            err = httpd_resp_send_chunk(req, (const char *)keepalive, sizeof(keepalive));
            last = now;
        }
    }
    httpd_resp_send_chunk(req, nullptr, 0);
    s_web_clients = s_web_clients - 1;
    s_web_busy = false;
    ESP_LOGI(TAG, "browser audio: stream ended");
    return ESP_OK;
}

// The page server has a single task, so a long stream gets its own server and task.
static void start_stream_server()
{
    if (!s_webq)
        s_webq = (uint8_t(*)[kWebSlot])heap_caps_malloc((size_t)kWebSlots * kWebSlot, MALLOC_CAP_SPIRAM);
    if (!s_web_mux) s_web_mux = xSemaphoreCreateMutex();
    if (!s_webq || !s_web_mux) {
        ESP_LOGW(TAG, "browser audio needs PSRAM: off");
        return;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 8080;
    cfg.ctrl_port = 32769; // the page server keeps the default one
    cfg.max_open_sockets = 3;
    cfg.lru_purge_enable = true;
    httpd_handle_t h = nullptr;
    if (httpd_start(&h, &cfg) != ESP_OK) {
        ESP_LOGW(TAG, "browser audio server did not start");
        return;
    }
    httpd_uri_t uri = {.uri = "/stream", .method = HTTP_GET, .handler = get_stream, .user_ctx = nullptr};
    httpd_register_uri_handler(h, &uri);
    ESP_LOGI(TAG, "browser audio on port 8080");
}

// ---------------------------------------------------------------- page
static const char kHead[] =
    "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>RemoteStick setup</title><style>"
    "body{margin:0;background:#0f172a;color:#e2e8f0;font:15px system-ui,Segoe UI,sans-serif}"
    "main{max-width:560px;margin:auto;padding:16px}h1{font-size:20px;color:#38bdf8;margin:4px 0 2px}"
    ".sub{color:#94a3b8;font-size:13px;margin-bottom:14px}"
    "fieldset{border:1px solid #263354;border-radius:10px;margin:0 0 14px;padding:10px 14px 14px;background:#111c33}"
    "legend{color:#38bdf8;padding:0 6px;font-weight:600}"
    "label{display:block;color:#94a3b8;font-size:12px;margin-top:10px}"
    "input,select{width:100%;box-sizing:border-box;margin-top:4px;padding:9px;border-radius:7px;"
    "border:1px solid #263354;background:#0b1222;color:#e2e8f0;font:inherit}"
    ".row{display:flex;gap:10px}.row>div{flex:1}"
    ".hint{color:#94a3b8;font-size:12px;margin-top:8px}"
    "button{width:100%;padding:12px;border:0;border-radius:8px;background:#38bdf8;color:#082f49;font:600 16px system-ui}"
    ".ok{background:#14532d;color:#bbf7d0;padding:10px;border-radius:8px;margin-bottom:14px}"
    ".warn{background:#78350f;color:#fde68a;padding:10px;border-radius:8px;margin-bottom:14px}"
    "</style></head><body><main>";

static esp_err_t send_page(httpd_req_t *req, const char *banner, bool ok)
{
    const StationCfg &sc = store_station();
    const RelayCfg &ry = store_relay();
    const RadioCfg &rc = store_radio();
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr_chunk(req, kHead);
    std::string h;
    h += "<h1>RemoteStick setup</h1><div class=sub>";
    {
        k4::State st;
        k4::snapshot(st);
        h += store_station_ready() ? "Ready. Press <b>Connect</b> on the stick." : "Not set up yet.";
        if (st.status == k4::Status::ONLINE)
            h += " Connected to " + esc(st.relay ? st.radio.c_str() : "Elecraft K4") + ".";
    }
    h += "</div>";
    if (banner) h += std::string("<div class=") + (ok ? "ok" : "warn") + ">" + banner + "</div>";
    // Pairing: a new stick needs the station key before anything else. This is a form of
    // its own, so the main Save below cannot change the key by accident.
    {
        char kh[24] = "";
        size_t kl = strlen(ry.key);
        if (kl >= 4) snprintf(kh, sizeof(kh), "set, ends %s", ry.key + kl - 4);
        std::string ph = kl ? esc(kh) + "; type to replace" : std::to_string(RELAY_KEY_LEN) + " characters";
        h += "<form method=post action=/pair autocomplete=off><fieldset><legend>Pair this RemoteStick</legend>"
             "<label>Station name (your label; the key sets the account)"
             "<input name=name maxlength=31 required placeholder='W1VE Maine' value=\"" + esc(sc.name) + "\"></label>"
             "<label>Station key (from the relay admin; the same key goes into the station)"
             "<input name=key type=password maxlength=39 placeholder=\"" + ph + "\"></label>"
             "<div class=hint>Enter the key to pair, or to use another station. Leave it empty to keep the current key. "
             "When you change the key and leave the name unchanged, the stick checks the relay and replaces the name with the station call.</div>"
             "<button>Pair</button></fieldset></form>";
        httpd_resp_sendstr_chunk(req, h.c_str());
        h.clear();
    }
    // CW keyboard: macro buttons, then the text box. Text goes out at each space, or after
    // 700 ms without typing. The page keeps the transmit lease while it is in use.
    {
        const RadioCfg &r = store_radio();
        h += "<fieldset><legend>CW keyboard</legend><div class=sub id=cwst>Checking the radio...</div>"
             "<div style='display:flex;flex-wrap:wrap;gap:6px;margin-bottom:8px'>";
        for (int i = 0; i < CW_MACROS; i++) {
            if (!r.macro[i][0]) continue;
            h += "<button type=button class=mac style='width:auto;padding:8px 12px;font-size:14px' data-t=\"" +
                 esc(r.macro[i]) + "\">" + esc(r.macro[i]) + "</button>";
        }
        h += "</div><textarea id=cw rows=4 style='width:100%;box-sizing:border-box;padding:9px;border-radius:7px;"
             "border:1px solid #263354;background:#0b1222;color:#e2e8f0;font:16px ui-monospace,monospace;"
             "text-transform:uppercase' placeholder='Type to send CW'></textarea>"
             "<div style='display:flex;gap:8px;margin-top:8px'><button type=button id=cwstop "
             "style='background:#7f1d1d;color:#fecaca'>Stop sending</button><button type=button id=cwclr "
             "style='background:#1e293b;color:#e2e8f0'>Clear</button></div>"
             "<div class=hint>Sent as you type: at each space, or after a short pause. The radio must be in CW "
             "with break-in on.</div></fieldset>";
    }
    h += "<form method=post action=/save autocomplete=off>";

    // station: the name is in the Pair card; here only the radio path
    h += "<fieldset><legend>Station</legend><label>How the stick reaches the radio<select name=link id=link onchange=sh()>";
    h += std::string("<option value=relay") + (ry.use_relay ? " selected" : "") +
         ">Through the RemoteStick relay (any station radio)</option>";
    h += std::string("<option value=k4") + (!ry.use_relay ? " selected" : "") +
         ">Elecraft K4 on the network (direct, with radio audio)</option></select></label></fieldset>";
    httpd_resp_sendstr_chunk(req, h.c_str());
    h.clear();

    // relay host (the station key is in the Pair card at the top)
    h += "<fieldset id=f_relay><legend>Relay</legend>"
         "<div class=hint>The station key is set at the top of this page.</div>"
         "<label>Relay host<input name=relay_host maxlength=63 value=\"" + esc(ry.host) +
         "\"></label></fieldset>";
    // K4 direct
    char port[8];
    snprintf(port, sizeof(port), "%u", rc.port ? rc.port : 9205);
    h += "<fieldset id=f_k4><legend>Direct radio: Elecraft K4</legend><div class=row><div><label>Address"
         "<input name=k4_host maxlength=63 placeholder='192.168.1.50' value=\"" +
         esc(rc.host) + "\"></label></div><div style='flex:.4'><label>Port<input name=k4_port type=number min=1 max=65535 value=" +
         port + "></label></div></div><label>Remote password<input name=k4_pass type=password maxlength=63 placeholder=\"" +
         std::string(rc.pass[0] ? "set; type to replace" : "") + "\"></label></fieldset>";
    httpd_resp_sendstr_chunk(req, h.c_str());
    h.clear();

    // audio path for relay radios
    h += "<fieldset id=f_audio><legend>Radio audio</legend><label>Audio for relay radios<select name=audio id=audio onchange=sh()>";
    h += std::string("<option value=station") + (store_station_audio() ? " selected" : "") +
         ">Straight from the station (its USB sound card)</option>";
    h += std::string("<option value=mumble") + (!store_station_audio() ? " selected" : "") +
         ">Through the Mumble server below</option></select></label>"
         "<div class=hint>Station audio needs no Mumble server: the station sends the radio's audio to the stick "
         "and plays the stick's microphone into the radio while you transmit.</div></fieldset>";
    httpd_resp_sendstr_chunk(req, h.c_str());
    h.clear();

    // browser audio: hear the radio on the phone or PC that has this page open
    h += "<fieldset id=f_browser><legend>Hear the radio in the browser</legend>"
         "<button type=button id=b-play style='width:auto;padding:9px 14px;font-size:15px'>Hear the radio in the Browser</button>"
         "<div id=volbox style='display:none;margin-top:12px'><label>Volume<input id=vol type=range min=0 max=100 value=70 "
         "style='width:100%;padding:0;margin-top:6px'></label><div class=hint id=astat>Off</div></div>"
         "<div class=hint>Only for Opus audio (straight from the station). With Mumble audio, listen in the Mumble app.</div>"
         "</fieldset>";
    httpd_resp_sendstr_chunk(req, h.c_str());
    h.clear();

    // mumble
    const ServerCfg &m = sc.mumble;
    snprintf(port, sizeof(port), "%u", m.port ? m.port : 64738);
    h += "<fieldset><legend>Mumble (radio audio)</legend>"
         "<div class=hint id=m_hint></div>"
         "<div class=row><div><label>Server<input name=m_host maxlength=63 placeholder='mumble.example.com' value=\"" +
         esc(m.host) + "\"></label></div><div style='flex:.4'><label>Port<input name=m_port type=number min=1 max=65535 value=" +
         port + "></label></div></div>"
         "<label>User name (empty: RemoteStick-XXXX)<input name=m_user maxlength=31 value=\"" + esc(m.user) +
         "\"></label><label>Password<input name=m_pass type=password maxlength=31 placeholder=\"" +
         std::string(m.pass[0] ? "set; type to replace, or - to clear" : "(none)") +
         "\"></label><label>Default channel (optional)<input name=m_chan maxlength=39 placeholder='(root)' value=\"" +
         esc(m.channel) + "\"></label></fieldset>";
    httpd_resp_sendstr_chunk(req, h.c_str());
    h.clear();

    // CW macros
    h += "<fieldset><legend>CW macros</legend>";
    for (int i = 0; i < CW_MACROS; i++) {
        char n[8];
        snprintf(n, sizeof(n), "c%d", i + 1);
        h += "<label>Macro " + std::to_string(i + 1) + "<input name=" + n + " maxlength=" +
             std::to_string(CW_MACRO_LEN) + " value=\"" + esc(rc.macro[i]) + "\"></label>";
    }
    h += "</fieldset><fieldset><legend>Display</legend><label style='display:flex;gap:8px;align-items:center;color:#e2e8f0'>"
         "<input type=hidden name=flip_set value=1><input type=checkbox name=aor value=1 style='width:auto'" +
         std::string(store_auto_orient() ? " checked" : "") +
         "> Turn the screen by how the stick is held</label>"
         "<label style='display:flex;gap:8px;align-items:center;color:#e2e8f0'><input type=checkbox name=flip value=1 style='width:auto'" +
         std::string(store_settings().flip ? " checked" : "") +
         "> Otherwise: screen turned over (USB connector at the top, BOOT key under the left thumb)</label>"
         "</fieldset><button>Save</button></form>"
         "<fieldset><legend>Screen</legend><label style='display:flex;gap:8px;align-items:center;color:#e2e8f0'>"
         "<input type=checkbox id=blank style='width:auto'> Turn the display off (brightness 0) to save battery"
         "</label><div class=hint>Press the PTT key on the side to turn it back on: the check mark clears itself.</div></fieldset>"
         "<div class=hint>Wi-Fi is set up on the stick itself (Settings). Stick address: " +
         esc(wifi_mgr_ip()) + "</div></main><script>function sh(){var r=document.getElementById('link').value=='relay';"
         "document.getElementById('f_relay').style.display=r?'':'none';"
         "document.getElementById('f_k4').style.display=r?'none':'';"
         "document.getElementById('f_audio').style.display=r?'':'none';"
         "document.getElementById('f_browser').style.display=r?'':'none';"
         "var st=r&&document.getElementById('audio').value=='station';"
         "document.getElementById('m_hint').textContent=st?'Not used while audio comes straight from the station.':"
         "(r?'Audio from the relay radio comes through this Mumble server. Connect joins it together with the radio.':"
         "'Optional for the K4 (it streams its own audio). If set, Connect also joins this server.');}"
         "sh();"
         // CW keyboard
         "var cw=document.getElementById('cw'),st=document.getElementById('cwst'),sent=0,tmr=null,on=false;"
         "function post(u,b){return fetch(u,{method:'POST',body:b||''}).then(function(r){return r.text();});}"
         "function flush(){clearTimeout(tmr);var v=cw.value.toUpperCase();if(v.length<sent)sent=v.length;"
         "var t=v.slice(sent);if(!t)return;post('/cw/send',t).then(function(x){if(x=='ok')sent=v.length;else st.textContent=x;});}"
         "cw.addEventListener('input',function(){post('/cw/hold');if(/\\s$/.test(cw.value))flush();"
         "else{clearTimeout(tmr);tmr=setTimeout(flush,700);}});"
         "document.querySelectorAll('.mac').forEach(function(b){b.onclick=function(){post('/cw/hold');"
         "post('/cw/send',b.dataset.t+' ');};});"
         "document.getElementById('cwstop').onclick=function(){post('/cw/stop');sent=cw.value.length;};"
         "document.getElementById('cwclr').onclick=function(){cw.value='';sent=0;};"
         "function poll(){fetch('/cw/status').then(function(r){return r.json();}).then(function(j){on=j.online;"
         "st.textContent=j.online?(j.radio+' connected'+(j.tx?' - TRANSMITTING':'')+(j.speed?' - '+j.speed+' wpm':'')):"
         "'The stick is not connected to a radio: press Connect on the stick.';cw.disabled=!j.online;"
         "if(j.online&&document.activeElement===cw)post('/cw/hold');"
         "if(window.rsStatus)window.rsStatus(j);}).catch(function(){});}"
         "poll();setInterval(poll,2000);"
         // browser audio: play the PCM the stick is hearing; the volume is in the page
         "var playBtn=document.getElementById('b-play'),volBox=document.getElementById('volbox'),"
         "vol=document.getElementById('vol'),astat=document.getElementById('astat');"
         "var ac=null,gain=null,rdr=null,playing=false,nextT=0,rate=16000,hdr=false,pend=new Uint8Array(0),lastPcm=0;"
         "function setA(t){astat.textContent=t;}"
         "function stopAudio(msg){playing=false;if(rdr){try{rdr.cancel();}catch(e){}}rdr=null;"
         "if(ac){try{ac.close();}catch(e){}}ac=null;gain=null;nextT=0;pend=new Uint8Array(0);hdr=false;"
         "volBox.style.display='none';playBtn.textContent='Hear the radio in the Browser';if(msg)setA(msg);}"
         "function playPcm(f){var b=ac.createBuffer(1,f.length,rate);b.copyToChannel(f,0);"
         "var s=ac.createBufferSource();s.buffer=b;s.connect(gain);"
         "var t=Math.max(ac.currentTime+0.10,nextT);if(t>ac.currentTime+1.0)t=ac.currentTime+0.10;"
         "s.start(t);nextT=t+b.duration;}"
         "function feed(chunk){var u=new Uint8Array(pend.length+chunk.length);u.set(pend);"
         "u.set(chunk,pend.length);pend=u;"
         "if(!hdr){if(pend.length<10)return;rate=(pend[7]|(pend[8]<<8))||16000;hdr=true;pend=pend.subarray(10);}"
         "while(pend.length>=2){var n=pend[0]|(pend[1]<<8);if(pend.length<2+n)break;"
         "if(n<2){pend=pend.subarray(2);continue;}lastPcm=Date.now();"
         "var f=new Float32Array(n>>1),i,v;for(i=0;i<f.length;i++){v=pend[2+i*2]|(pend[3+i*2]<<8);"
         "if(v>32767)v-=65536;f[i]=v/32768;}playPcm(f);pend=pend.subarray(2+n);}}"
         "function startAudio(){"
         "var AC=window.AudioContext||window.webkitAudioContext;"
         "if(!AC){setA('This browser cannot play audio.');return;}"
         "ac=new AC();gain=ac.createGain();gain.gain.value=vol.value/100;gain.connect(ac.destination);"
         "nextT=0;hdr=false;pend=new Uint8Array(0);"
         "var url=location.protocol+'//'+location.hostname+':8080/stream';"
         "fetch(url,{cache:'no-store'}).then(function(r){"
         "if(!r.ok)throw new Error('the stick said '+r.status);return r.body.getReader();}).then(function(rd){"
         "rdr=rd;playing=true;playBtn.textContent='Stop';volBox.style.display='';setA('Playing.');"
         "function pump(){rd.read().then(function(x){if(!playing)return;"
         "if(x.done){stopAudio('The station stopped sending audio.');return;}feed(x.value);pump();})"
         ".catch(function(){if(playing)stopAudio('The stream stopped.');});}pump();"
         "}).catch(function(e){stopAudio('Cannot start audio: '+e.message);});}"
         "playBtn.onclick=function(){if(playing)stopAudio('');else startAudio();};"
         "vol.oninput=function(){if(gain)gain.gain.value=vol.value/100;};"
         "var blankBox=document.getElementById('blank');"
         "blankBox.onchange=function(){post('/screen',blankBox.checked?'1':'0');};"
         "window.rsStatus=function(j){playBtn.disabled=!j.opus;"
         "if(!j.opus&&playing)stopAudio('The stick uses Mumble audio: listen in the Mumble app.');"
         "else if(playing)setA(Date.now()-lastPcm>2500?'Waiting for audio from the station.':'Playing.');"
         "else setA(j.opus?'Ready.':'Opus audio only.');"
         "if(typeof j.blank==='boolean'&&blankBox.checked!==j.blank)blankBox.checked=j.blank;};"
         "</script></body></html>";
    httpd_resp_sendstr_chunk(req, h.c_str());
    return httpd_resp_sendstr_chunk(req, nullptr);
}

static esp_err_t get_root(httpd_req_t *req) { return send_page(req, nullptr, true); }

static std::string body_of(httpd_req_t *req, size_t max)
{
    std::string b;
    if (req->content_len <= 0 || (size_t)req->content_len > max) return b;
    b.resize(req->content_len);
    size_t got = 0;
    while (got < b.size()) {
        int r = httpd_req_recv(req, &b[got], b.size() - got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (r <= 0) return std::string();
        got += r;
    }
    return b;
}

static esp_err_t cw_send(httpd_req_t *req)
{
    if (!from_this_page(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "not from this page");
        return ESP_FAIL;
    }
    std::string t = body_of(req, 200);
    k4::cw_keyboard_hold(15000);
    bool ok = !t.empty() && k4::send_cw(t.c_str());
    httpd_resp_sendstr(req, ok ? "ok" : "The stick is not connected to a radio.");
    return ESP_OK;
}

static esp_err_t cw_hold(httpd_req_t *req)
{
    if (!from_this_page(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "not from this page");
        return ESP_FAIL;
    }
    body_of(req, 16);
    k4::cw_keyboard_hold(15000);
    httpd_resp_sendstr(req, "ok");
    return ESP_OK;
}

static esp_err_t cw_stop(httpd_req_t *req)
{
    if (!from_this_page(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "not from this page");
        return ESP_FAIL;
    }
    body_of(req, 16);
    k4::abort_tx();
    httpd_resp_sendstr(req, "ok");
    return ESP_OK;
}

static esp_err_t cw_status(httpd_req_t *req)
{
    k4::State st;
    k4::snapshot(st);
    std::string radio = st.relay ? (st.radio.empty() ? std::string("Radio") : st.radio) : std::string("Elecraft K4");
    char b[288];
    snprintf(b, sizeof(b),
             "{\"online\":%s,\"radio\":\"%s\",\"tx\":%s,\"speed\":%d,\"opus\":%s,\"blank\":%s}",
             st.status == k4::Status::ONLINE ? "true" : "false", jesc(radio).c_str(), st.tx ? "true" : "false",
             st.speed, webaudio_ok() ? "true" : "false", display_is_blank() ? "true" : "false");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_sendstr(req, b);
    return ESP_OK;
}

// Screen off from the page (battery): the next touch on the stick turns it back on.
static esp_err_t post_screen(httpd_req_t *req)
{
    if (!from_this_page(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "not from this page");
        return ESP_FAIL;
    }
    char b[8] = {0};
    int n = httpd_req_recv(req, b, sizeof(b) - 1);
    if (n > 0) display_set_blank(b[0] == '1');
    httpd_resp_sendstr(req, "ok");
    return ESP_OK;
}

// ---------------------------------------------------------------- screen bitmaps
// Capture the active screen, or (with ?name=) a documentation scene built from sample data.
static esp_err_t send_bmp(httpd_req_t *req, uint8_t *buf, size_t len)
{
    httpd_resp_set_type(req, "image/bmp");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = ESP_OK;
    for (size_t off = 0; err == ESP_OK && off < len; off += 16384) {
        size_t n = len - off > 16384 ? 16384 : len - off;
        err = httpd_resp_send_chunk(req, (const char *)(buf + off), (ssize_t)n);
    }
    if (err == ESP_OK) err = httpd_resp_send_chunk(req, nullptr, 0);
    heap_caps_free(buf);
    return err;
}

static esp_err_t get_screen_bmp(httpd_req_t *req)
{
    uint8_t *bmp = nullptr;
    size_t len = 0;
    if (!display_screenshot_bmp(&bmp, &len) || !bmp) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "screen capture failed");
        return ESP_FAIL;
    }
    if (send_bmp(req, bmp, len) != ESP_OK) return ESP_FAIL;
    return ESP_OK;
}

static esp_err_t get_shot_bmp(httpd_req_t *req)
{
    std::string name;
    const char *q = strchr(req->uri, '?');
    if (!q || !field(std::string(q + 1), "name", name) || name.empty()) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "missing name");
        return ESP_FAIL;
    }
    uint8_t *bmp = nullptr;
    size_t len = 0;
    bool known = false, captured = false;
    if (display_lock(-1)) {
        known = ui_gallery_show(name.c_str());
        if (known) captured = display_screenshot_bmp(&bmp, &len) && bmp != nullptr;
        ui_gallery_end();
        display_unlock();
    }
    if (!known) {
        httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "unknown shot name");
        return ESP_FAIL;
    }
    if (!captured || !bmp) {
        if (bmp) heap_caps_free(bmp);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "screen capture failed");
        return ESP_FAIL;
    }
    if (send_bmp(req, bmp, len) != ESP_OK) return ESP_FAIL;
    ESP_LOGI(TAG, "shot '%s' (%u bytes)", name.c_str(), (unsigned)len);
    return ESP_OK;
}

static esp_err_t post_save(httpd_req_t *req)
{
    if (!from_this_page(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "not from this page");
        return ESP_FAIL;
    }
    if (req->content_len <= 0 || req->content_len > kMaxBody) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad form");
        return ESP_FAIL;
    }
    std::string body(req->content_len, '\0');
    size_t got = 0;
    while (got < body.size()) {
        int r = httpd_req_recv(req, &body[got], body.size() - got);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            return ESP_FAIL;
        }
        got += r;
    }
    std::string v;
    StationCfg &sc = store_station_mut();
    RelayCfg &ry = store_relay_mut();
    RadioCfg &rc = store_radio_mut();
    bool was_relay = ry.use_relay != 0;
    char old_k4[sizeof(rc.host)], old_rhost[sizeof(ry.host)], old_pass[sizeof(rc.pass)];
    strlcpy(old_k4, rc.host, sizeof(old_k4));
    strlcpy(old_rhost, ry.host, sizeof(old_rhost));
    strlcpy(old_pass, rc.pass, sizeof(old_pass));
    uint16_t old_port = rc.port;

    if (field(body, "link", v)) ry.use_relay = v != "k4";
    if (field(body, "relay_host", v)) put(ry.host, sizeof(ry.host), v.empty() ? RELAY_DEFAULT_HOST : v);
    if (field(body, "k4_host", v)) put(rc.host, sizeof(rc.host), v);
    if (field(body, "k4_port", v)) {
        int p = atoi(v.c_str());
        rc.port = (p > 0 && p < 65536) ? (uint16_t)p : 9205;
    }
    if (field(body, "k4_pass", v) && !v.empty()) put(rc.pass, sizeof(rc.pass), v);
    if (field(body, "audio", v)) store_set_station_audio(v != "mumble");
    if (field(body, "m_host", v)) put(sc.mumble.host, sizeof(sc.mumble.host), v);
    if (field(body, "m_port", v)) {
        int p = atoi(v.c_str());
        sc.mumble.port = (p > 0 && p < 65536) ? (uint16_t)p : 64738;
    }
    if (field(body, "m_user", v)) put(sc.mumble.user, sizeof(sc.mumble.user), v);
    if (field(body, "m_pass", v) && !v.empty()) put(sc.mumble.pass, sizeof(sc.mumble.pass), v == "-" ? "" : v);
    if (field(body, "m_chan", v)) put(sc.mumble.channel, sizeof(sc.mumble.channel), v);
    for (int i = 0; i < CW_MACROS; i++) {
        char n[8];
        snprintf(n, sizeof(n), "c%d", i + 1);
        if (!field(body, n, v)) continue;
        std::string t;
        for (char c : v)
            if (c != ';' && (unsigned char)c >= 0x20 && (unsigned char)c < 0x7f) t += (char)toupper((unsigned char)c);
        put(rc.macro[i], sizeof(rc.macro[i]), t);
    }
    if (field(body, "flip_set", v)) {
        // an unchecked box sends nothing
        bool flip = field(body, "flip", v);
        store_set_auto_orient(field(body, "aor", v));
        if ((store_settings().flip != 0) != flip) {
            store_settings_mut().flip = flip;
            store_save_settings();
            display_set_flip(flip);
        }
    }
    bool saved = store_save_station();
    saved = store_save_relay() && saved;
    store_save_radio();
    // a different path: drop the current link; Connect starts again
    bool changed_link = was_relay != (ry.use_relay != 0) || strcmp(old_k4, rc.host) != 0;
    if (changed_link) k4::disconnect();
    // reconnect only when how the radio is reached changed (not for audio, macros, display...)
    bool reach = changed_link || strcmp(old_rhost, ry.host) != 0 || strcmp(old_pass, rc.pass) != 0 || old_port != rc.port;
    if (reach) k4::configure(rc.host, rc.port, rc.pass);
    ESP_LOGI(TAG, "setup saved: '%s', %s%s", sc.name, ry.use_relay ? "relay" : "K4 direct",
             store_station_ready() ? ", ready" : ", incomplete");

    const char *msg;
    bool ok = store_station_ready();
    if (!saved) {
        ok = false;
        msg = "The stick did not save the change. Try again.";
    } else if (ok) msg = "Saved. Press <b>Connect</b> on the stick.";
    else if (!sc.name[0]) msg = "Saved, but the station needs a name.";
    else if (ry.use_relay) msg = "Saved, but the relay account key is missing.";
    else msg = "Saved, but the K4 address is missing.";
    return send_page(req, msg, ok);
}

// Pair: save the station name and key. A key switches the stick to the relay and starts a
// fresh session: drop the link and show the startup page, where Connect is.
static esp_err_t post_pair(httpd_req_t *req)
{
    if (!from_this_page(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "not from this page");
        return ESP_FAIL;
    }
    if (req->content_len <= 0 || req->content_len > kMaxBody) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "bad form");
        return ESP_FAIL;
    }
    std::string body = body_of(req, kMaxBody);
    StationCfg &sc = store_station_mut();
    RelayCfg &ry = store_relay_mut();
    char old_name[sizeof(sc.name)], old_key[sizeof(ry.key)];
    strlcpy(old_name, sc.name, sizeof(old_name));
    strlcpy(old_key, ry.key, sizeof(old_key));
    std::string v;
    if (field(body, "name", v) && !v.empty()) put(sc.name, sizeof(sc.name), v);
    std::string key;
    bool key_given = false;
    if (field(body, "key", v) && !v.empty()) {
        key_given = true;
        // letters and digits only: the dashes and spaces people copy along are dropped
        for (char c : v)
            if (isalnum((unsigned char)c)) key += (char)toupper((unsigned char)c);
    }
    bool bad_key = key_given && key.size() != RELAY_KEY_LEN;
    if (bad_key) key.clear();
    bool paired = !key.empty();
    if (paired) {
        put(ry.key, sizeof(ry.key), key);
        ry.use_relay = 1;
    }
    strlcpy(sc.mumble.name, sc.name[0] ? sc.name : "Station", sizeof(sc.mumble.name));
    bool saved = store_save_station();
    if (paired) saved = store_save_relay() && saved;
    if (saved) {
        bool name_edited = strcmp(old_name, sc.name) != 0;
        bool key_changed = paired && strcmp(old_key, ry.key) != 0;
        if (name_edited || key_changed) store_station_pair_changed(name_edited, key_changed);
        if (paired) {
            k4::disconnect(); // the new key needs a new session
            ui_home();
        }
    }
    bool ok = store_station_ready() && !bad_key;
    const char *msg;
    if (!saved) msg = "The stick did not save the change. Try again.";
    else if (!sc.name[0]) msg = "Enter a station name.";
    else if (bad_key) msg = "The station key must have 26 letters and digits.";
    else if (paired) msg = "Station key saved. Press <b>Connect</b> on the stick.";
    else if (ry.use_relay && !ry.key[0]) msg = "Enter the station key to pair.";
    else msg = "Station saved.";
    ESP_LOGI(TAG, "pair: '%s', %s", sc.name, ok ? "ready" : "incomplete");
    return send_page(req, msg, ok);
}

void webcfg_start()
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.max_open_sockets = 4;
    cfg.max_uri_handlers = 12; // root, save, pair, CW (4), screen, screen.bmp, shot.bmp
    cfg.lru_purge_enable = true;
    httpd_handle_t h = nullptr;
    if (httpd_start(&h, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "web server did not start");
        return;
    }
    httpd_uri_t root = {.uri = "/", .method = HTTP_GET, .handler = get_root, .user_ctx = nullptr};
    httpd_uri_t save = {.uri = "/save", .method = HTTP_POST, .handler = post_save, .user_ctx = nullptr};
    httpd_uri_t pair = {.uri = "/pair", .method = HTTP_POST, .handler = post_pair, .user_ctx = nullptr};
    httpd_register_uri_handler(h, &root);
    httpd_register_uri_handler(h, &save);
    httpd_register_uri_handler(h, &pair);
    httpd_uri_t u[] = {
        {.uri = "/cw/send", .method = HTTP_POST, .handler = cw_send, .user_ctx = nullptr},
        {.uri = "/cw/hold", .method = HTTP_POST, .handler = cw_hold, .user_ctx = nullptr},
        {.uri = "/cw/stop", .method = HTTP_POST, .handler = cw_stop, .user_ctx = nullptr},
        {.uri = "/cw/status", .method = HTTP_GET, .handler = cw_status, .user_ctx = nullptr},
        {.uri = "/screen", .method = HTTP_POST, .handler = post_screen, .user_ctx = nullptr},
        {.uri = "/screen.bmp", .method = HTTP_GET, .handler = get_screen_bmp, .user_ctx = nullptr},
        {.uri = "/shot.bmp", .method = HTTP_GET, .handler = get_shot_bmp, .user_ctx = nullptr},
    };
    for (auto &x : u) httpd_register_uri_handler(h, &x);
    ESP_LOGI(TAG, "setup page on port 80");
    start_stream_server();
}

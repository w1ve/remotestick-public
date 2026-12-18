// Mumble session engine. Ported from dchote/esp32-mumble's MumbleComponent:
// the protocol, crypto (OCB2/GCM), UDP, Opus and jitter-buffer code are used
// unchanged from components/mumble; this file replaces the ESPHome glue with
// a FreeRTOS task, the board audio engine and push-to-talk.
#include "mumble_app.h"
#include <algorithm>
#include <atomic>
#include <functional>
#include <map>
#include <string.h>
#include "audio.h"
#include "config.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "net_wifi.h"
#include "mumble_audio.h"
#include "mumble_client.h"
#include "mumble_gcm.h"
#include "mumble_ocb2.h"
#include "mumble_udp.h"
#include "mumble_voice.h"

using namespace esphome::mumble;

static const char *TAG = "mumble.app";

enum CmdType : uint8_t { CMD_CONNECT, CMD_DISCONNECT, CMD_JOIN, CMD_MUTE, CMD_DEAF };
struct Cmd {
    CmdType type;
    uint32_t arg;
    ServerCfg srv;
};

static QueueHandle_t s_cmdq = nullptr;
static SemaphoreHandle_t s_snap_mux = nullptr;
static UiSnapshot s_snap;
static std::atomic<bool> s_ptt{false};
static std::atomic<bool> s_tx_flag{false}; // mirrors tx_active_ for other tasks
static std::atomic<bool> s_rx_mute{false}; // FT8/FT4: do not play received audio

// ---- engine state (owned by the mumble task) ----
static MumbleClient *client_ = nullptr;
static MumbleUdp *udp_ = nullptr;
static MumbleCryptState crypt_state_;
static MumbleCryptStateGcm crypt_state_gcm_;
static OpusAudioDecoder opus_decoder_;
static OpusAudioEncoder opus_encoder_;
static JitterBuffer jitter_buffer_;
static bool crypt_initialized_ = false;
static bool legacy_resync_sent_ = false;
static bool active_ = false; // a server is selected
static ServerCfg cur_srv_;
static bool self_mute_ = false, self_deaf_ = false;
static bool tx_active_ = false;
static uint64_t tx_sequence_ = 0;
static uint8_t tx_packet_buf_[MumbleUdp::MAX_PACKET_SIZE];
static int16_t pcm_buf_[JitterBuffer::FRAME_SAMPLES];
static uint64_t voice_frame_id_ = 0;
static bool voice_active_ = false;
static uint32_t last_voice_push_ms_ = 0;
static std::map<uint32_t, uint32_t> talk_ms_; // session -> last voice time
static uint32_t last_talker_ = 0;
static ConnectionState prev_state_ = ConnectionState::DISCONNECTED;
static int failed_attempts_ = 0;
static std::string last_list_sig_;
static uint32_t list_version_ = 0;

static constexpr uint32_t VOICE_IDLE_TIMEOUT_MS = 400;
static constexpr uint32_t TALK_HOLD_MS = 350;

static std::string default_username()
{
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char b[24];
    snprintf(b, sizeof(b), "RemoteStick-%02X%02X", mac[4], mac[5]);
    return b;
}

// ---------------- voice RX ----------------
static void on_voice_packet(const uint8_t *data, size_t len)
{
    VoicePacket pkt;
    if (!parse_voice_packet(data, len, &pkt)) return;
    if (pkt.codec != AudioCodec::OPUS || pkt.frame_length == 0) return;
    uint32_t now = mumble_millis();
    talk_ms_[pkt.sender_session] = now;
    last_talker_ = pkt.sender_session;
    if (self_deaf_ || tx_active_ || s_rx_mute.load()) return; // deafened, half-duplex, or FT8 muted
    int n = opus_decoder_.decode(pkt.frame_data, pkt.frame_length, pcm_buf_, JitterBuffer::FRAME_SAMPLES);
    if (n > 0) {
        if (!voice_active_) {
            voice_active_ = true;
            ESP_LOGI(TAG, "Voice RX started (session %u)", (unsigned)pkt.sender_session);
        }
        last_voice_push_ms_ = now;
        jitter_buffer_.push(voice_frame_id_++, pcm_buf_, (size_t)n);
    }
}

static void audio_playout()
{
    if (!voice_active_) return;
    if (s_rx_mute.load() || store_radio_audio()) {
        // FT8/FT4 mute, or receive audio comes from the K4 stream: do not play Mumble voice.
        while (jitter_buffer_.pop(pcm_buf_, JitterBuffer::FRAME_SAMPLES) > 0) {
        }
        if ((mumble_millis() - last_voice_push_ms_) > VOICE_IDLE_TIMEOUT_MS) {
            voice_active_ = false;
            jitter_buffer_.reset();
        }
        return;
    }
    int frames = 0;
    while (frames < 8 && audio_play_free() >= JitterBuffer::FRAME_SAMPLES) {
        size_t n = jitter_buffer_.pop(pcm_buf_, JitterBuffer::FRAME_SAMPLES);
        if (n == 0) break;
        audio_play(pcm_buf_, n);
        frames++;
    }
    if (frames == 0 && (mumble_millis() - last_voice_push_ms_) > VOICE_IDLE_TIMEOUT_MS) {
        voice_active_ = false;
        jitter_buffer_.reset();
        ESP_LOGI(TAG, "Voice RX stopped");
    }
}

// ---------------- voice TX ----------------
static void send_voice_packet(const uint8_t *opus, size_t opus_len, bool terminator)
{
    if (opus_len > MumbleUdp::MAX_PACKET_SIZE - 32) return;
    // Sequence counts 10 ms units; a 20 ms Opus frame advances it by 2 (see upstream notes).
    static constexpr uint64_t SEQ_PER_PACKET = OpusAudioEncoder::FRAME_SAMPLES / (16000 / 100);
    size_t n = build_voice_packet(tx_packet_buf_, sizeof(tx_packet_buf_), tx_sequence_, opus, opus_len, terminator, 0);
    if (n == 0) return;
    tx_sequence_ += SEQ_PER_PACKET;
    if (udp_->is_active()) udp_->send_audio(tx_packet_buf_, n);
    else client_->send_udp_tunnel(tx_packet_buf_, n);
}

static void audio_capture()
{
    // PTT goes to Mumble only when Mumble is the audio path; with K4 audio the K4 client
    // streams the mic straight to the radio instead.
    bool want = s_ptt.load() && client_->is_connected() && !self_mute_ && !store_radio_audio();
    if (want && !tx_active_) {
        tx_active_ = true;
        s_tx_flag.store(true);
        audio_capture_enable(true);
        voice_active_ = false;
        jitter_buffer_.reset();
        audio_play_flush();
        ESP_LOGI(TAG, "Voice TX started");
    } else if (!want && tx_active_) {
        tx_active_ = false;
        s_tx_flag.store(false);
        audio_capture_enable(false);
        send_voice_packet(nullptr, 0, true); // end-of-stream terminator
        ESP_LOGI(TAG, "Voice TX stopped");
    }
    if (!tx_active_) return;
    int16_t frame[OpusAudioEncoder::FRAME_SAMPLES];
    uint8_t opus[OpusAudioEncoder::MAX_PAYLOAD_BYTES];
    int guard = 4;
    while (guard-- > 0 && audio_mic_read(frame, OpusAudioEncoder::FRAME_SAMPLES)) {
        int n = opus_encoder_.encode(frame, OpusAudioEncoder::FRAME_SAMPLES, opus, sizeof(opus));
        if (n > 0) send_voice_packet(opus, (size_t)n, false);
    }
}

// ---------------- crypto / UDP (from MumbleComponent::loop) ----------------
static void crypto_and_udp()
{
    MumbleCryptStateBase *cs = udp_->get_crypt_state();
    if (cs != nullptr) {
        client_->set_udp_stats(cs->good(), cs->late(), cs->lost(), cs->resync(), udp_->get_udp_packets_sent());
        if (cs == &crypt_state_) {
            const uint8_t *iv = crypt_state_.get_encrypt_iv();
            if (iv != nullptr && iv[0] >= 250 && !legacy_resync_sent_) {
                client_->send_crypt_resync(iv, 16);
                legacy_resync_sent_ = true;
            } else if (iv != nullptr && iv[0] < 10) {
                legacy_resync_sent_ = false;
            }
        }
    }
    bool connected = client_->is_connected();
    if (connected && client_->has_crypt_setup()) {
        uint8_t mode = client_->get_crypt_negotiated_mode();
        const auto &key = client_->get_crypt_key();
        const auto &cn = client_->get_crypt_client_nonce();
        const auto &sn = client_->get_crypt_server_nonce();
        if (key.empty() && !sn.empty()) {
            crypt_state_.set_decrypt_iv(sn.data(), sn.size());
            legacy_resync_sent_ = false;
        } else if (!crypt_initialized_) {
            if (mode == 0) {
                udp_->set_crypt_state(nullptr);
                crypt_initialized_ = true;
            } else if (mode == 1 && key.size() == 16 && cn.size() == 16 && sn.size() == 16) {
                if (crypt_state_.set_key(key.data(), key.size(), cn.data(), cn.size(), sn.data(), sn.size())) {
                    udp_->set_crypt_state(&crypt_state_);
                    crypt_initialized_ = true;
                }
            } else if (mode == 2 && key.size() == 32) {
                if (crypt_state_gcm_.set_key(key.data(), key.size(), cn.data(), cn.size(), sn.data(), sn.size())) {
                    udp_->set_crypt_state(&crypt_state_gcm_);
                    crypt_initialized_ = true;
                }
            }
        }
        client_->clear_crypt_setup();
    }
    if (connected) {
        if (!udp_->is_started()) udp_->start(cur_srv_.host, cur_srv_.port, client_->get_peer_ip());
        udp_->loop();
    } else if (udp_->is_started()) {
        udp_->stop();
        udp_->set_crypt_state(nullptr);
        crypt_initialized_ = false;
        jitter_buffer_.reset();
        voice_active_ = false;
        if (tx_active_) {
            tx_active_ = false;
            s_tx_flag.store(false);
            audio_capture_enable(false);
        }
    }
}

// ---------------- commands ----------------
static void do_disconnect()
{
    if (tx_active_) {
        tx_active_ = false;
        s_tx_flag.store(false);
        audio_capture_enable(false);
    }
    udp_->stop();
    udp_->set_crypt_state(nullptr);
    crypt_initialized_ = false;
    client_->disconnect();
    client_->set_server(""); // prevents the client's auto-reconnect
    jitter_buffer_.reset();
    voice_active_ = false;
    active_ = false;
    talk_ms_.clear();
}

static void handle_cmd(const Cmd &c)
{
    switch (c.type) {
    case CMD_CONNECT: {
        do_disconnect();
        cur_srv_ = c.srv;
        if (cur_srv_.port == 0) cur_srv_.port = 64738;
        std::string user = cur_srv_.user[0] ? cur_srv_.user : default_username();
        client_->set_server(cur_srv_.host);
        client_->set_port(cur_srv_.port);
        client_->set_username(user);
        client_->set_password(cur_srv_.pass);
        client_->set_channel(cur_srv_.channel);
        client_->set_crypto(1); // Legacy OCB2-AES128 (standard Mumble / Murmur)
        client_->set_ca_cert("");
        client_->reset_reject_count();
        client_->clear_last_reject_reason();
        self_mute_ = self_deaf_ = false;
        failed_attempts_ = 0;
        active_ = true;
        ESP_LOGI(TAG, "Connect to %s:%u as %s", cur_srv_.host, cur_srv_.port, user.c_str());
        break;
    }
    case CMD_DISCONNECT:
        do_disconnect();
        break;
    case CMD_JOIN:
        if (client_->is_connected()) client_->join_channel_by_id(c.arg);
        break;
    case CMD_MUTE:
        self_mute_ = c.arg != 0;
        if (!self_mute_ && self_deaf_) {
            self_deaf_ = false; // unmuting also undeafens (desktop Mumble behaviour)
            if (client_->is_connected()) client_->send_self_deaf(false);
        }
        if (client_->is_connected()) client_->send_self_mute(self_mute_);
        break;
    case CMD_DEAF:
        self_deaf_ = c.arg != 0;
        if (self_deaf_) self_mute_ = true;
        if (client_->is_connected()) {
            client_->send_self_deaf(self_deaf_);
            client_->send_self_mute(self_mute_);
        }
        if (self_deaf_) {
            jitter_buffer_.reset();
            audio_play_flush();
        }
        break;
    }
}

// ---------------- snapshot ----------------
static void build_lists(UiSnapshot &s)
{
    const auto &chs = client_->get_channels();
    const auto &users = client_->get_users();
    uint32_t me = client_->get_session_id();
    uint32_t my_ch = client_->get_current_channel_id();
    uint32_t now = mumble_millis();

    std::map<uint32_t, int> counts;
    for (const auto &u : users) counts[u.channel_id]++;

    // depth-first channel tree ordered by position then name
    std::vector<const ChannelInfo *> sorted;
    for (const auto &c : chs) sorted.push_back(&c);
    std::sort(sorted.begin(), sorted.end(), [](const ChannelInfo *a, const ChannelInfo *b) {
        if (a->position != b->position) return a->position < b->position;
        return a->name < b->name;
    });
    std::function<void(uint32_t, int)> walk = [&](uint32_t parent, int depth) {
        if (depth > 8) return;
        for (const ChannelInfo *c : sorted) {
            if (c->id == 0 || c->parent_id != parent) continue;
            s.channels.push_back({c->id, c->parent_id, depth, c->name, counts[c->id]});
            walk(c->id, depth + 1);
        }
    };
    for (const ChannelInfo *c : sorted) {
        if (c->id == 0) {
            s.channels.push_back({0, 0, 0, c->name.empty() ? std::string("Root") : c->name, counts[0]});
            break;
        }
    }
    walk(0, 1);

    for (const auto &u : users) {
        if (u.channel_id != my_ch) continue;
        auto it = talk_ms_.find(u.session);
        bool talking = (u.session == me) ? tx_active_ : (it != talk_ms_.end() && now - it->second < TALK_HOLD_MS);
        s.users.push_back({u.session, u.name, u.mute || u.self_mute, u.deaf || u.self_deaf, talking, u.session == me});
    }
    std::sort(s.users.begin(), s.users.end(), [](const UiUser &a, const UiUser &b) { return a.name < b.name; });
}

static void publish()
{
    UiSnapshot s;
    ConnectionState st = client_->get_state();
    if (!active_) s.conn = AppConn::IDLE;
    else if (!wifi_mgr_connected()) s.conn = AppConn::WAIT_WIFI;
    else if (client_->is_reject_limit_reached()) s.conn = AppConn::FAILED;
    else if (st == ConnectionState::CONNECTED) s.conn = AppConn::CONNECTED;
    else if (st == ConnectionState::AUTHENTICATING) s.conn = AppConn::AUTHENTICATING;
    else s.conn = AppConn::CONNECTING;

    // Count failed connection attempts (CONNECTING/AUTH -> DISCONNECTED)
    if (prev_state_ != ConnectionState::DISCONNECTED && prev_state_ != ConnectionState::CONNECTED &&
        st == ConnectionState::DISCONNECTED && active_)
        failed_attempts_++;
    if (st == ConnectionState::CONNECTED) failed_attempts_ = 0;
    if (st == ConnectionState::CONNECTED && prev_state_ != ConnectionState::CONNECTED) {
        audio_beep(1320, 60); // connected chirp
    }
    prev_state_ = st;

    s.server_name = cur_srv_.name[0] ? cur_srv_.name : cur_srv_.host;
    if (!client_->get_last_reject_reason().empty() && st != ConnectionState::CONNECTED)
        s.error = client_->get_last_reject_reason();
    else if (failed_attempts_ > 0 && st != ConnectionState::CONNECTED)
        s.error = "Server unreachable - retrying";
    s.ping_ms = client_->get_ping_rtt_ms();
    s.udp = udp_->is_active();
    s.tx = tx_active_;
    s.self_mute = self_mute_;
    s.self_deaf = self_deaf_;
    s.rx_active = voice_active_;

    if (s.conn == AppConn::CONNECTED) {
        uint32_t my_ch = client_->get_current_channel_id();
        s.channel_id = my_ch;
        for (const auto &c : client_->get_channels())
            if (c.id == my_ch) s.channel_name = c.name.empty() ? "Root" : c.name;
        if (last_talker_ && mumble_millis() - talk_ms_[last_talker_] < 3000) {
            for (const auto &u : client_->get_users())
                if (u.session == last_talker_) s.talker = u.name;
        }
        build_lists(s);
    }
    // signature to detect list changes
    std::string sig;
    for (const auto &c : s.channels) sig += std::to_string(c.id) + c.name + std::to_string(c.users) + ";";
    for (const auto &u : s.users)
        sig += std::to_string(u.session) + u.name + (u.talking ? "T" : "") + (u.muted ? "M" : "") +
               (u.deaf ? "D" : "") + ";";
    sig += std::to_string(s.channel_id);
    if (sig != last_list_sig_) {
        last_list_sig_ = sig;
        list_version_++;
    }
    s.list_version = list_version_;

    xSemaphoreTake(s_snap_mux, portMAX_DELAY);
    s_snap = std::move(s);
    xSemaphoreGive(s_snap_mux);
}

// ---------------- task ----------------
static void mumble_task(void *)
{
    client_ = new MumbleClient();
    udp_ = new MumbleUdp();
    opus_decoder_.init(16000, 1);
    opus_encoder_.init(16000, 1);
    jitter_buffer_.init(JitterBuffer::DEFAULT_CAPACITY);
    client_->set_voice_packet_callback([](const uint8_t *d, size_t l) { on_voice_packet(d, l); });
    udp_->set_audio_callback([](const uint8_t *d, size_t l) { on_voice_packet(d, l); });
    client_->set_text_message_callback([](const MsgTextMessage &m) {
        ESP_LOGI(TAG, "Text from %u: %s", (unsigned)m.actor, m.message.c_str());
    });

    uint32_t last_pub = 0;
    for (;;) {
        Cmd c;
        while (xQueueReceive(s_cmdq, &c, 0) == pdTRUE) handle_cmd(c);
        if (active_) {
            client_->loop();
            crypto_and_udp();
            if (client_->is_connected()) {
                audio_playout();
                audio_capture();
            }
        }
        uint32_t now = mumble_millis();
        if (now - last_pub >= 120) {
            last_pub = now;
            publish();
        }
        vTaskDelay(pdMS_TO_TICKS(tx_active_ || voice_active_ ? 2 : 5));
    }
}

void mumble_app_start()
{
    s_cmdq = xQueueCreate(8, sizeof(Cmd));
    s_snap_mux = xSemaphoreCreateMutex();
    // The 20 KB stack goes in PSRAM so internal RAM stays free for the relay/TLS tasks.
    if (xTaskCreatePinnedToCoreWithCaps(mumble_task, "mumble", 20 * 1024, nullptr, 10, nullptr, 1,
                                        MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGW(TAG, "no PSRAM for the Mumble task stack; using internal RAM");
        xTaskCreatePinnedToCore(mumble_task, "mumble", 20 * 1024, nullptr, 10, nullptr, 1);
    }
}

static void post(CmdType t, uint32_t arg, const ServerCfg *srv = nullptr)
{
    Cmd c = {};
    c.type = t;
    c.arg = arg;
    if (srv) c.srv = *srv;
    xQueueSend(s_cmdq, &c, pdMS_TO_TICKS(100));
}

void mumble_app_connect(const ServerCfg &srv) { post(CMD_CONNECT, 0, &srv); }
void mumble_app_disconnect() { post(CMD_DISCONNECT, 0); }
void mumble_app_join(uint32_t id) { post(CMD_JOIN, id); }
void mumble_app_set_ptt(bool down) { s_ptt.store(down); }
bool mumble_app_tx_active() { return s_tx_flag.load(); }
void mumble_app_set_mute(bool m) { post(CMD_MUTE, m ? 1 : 0); }
void mumble_app_set_deaf(bool d) { post(CMD_DEAF, d ? 1 : 0); }
void mumble_app_set_rx_mute(bool m) { s_rx_mute.store(m); }

void mumble_app_snapshot(UiSnapshot &out, bool with_lists)
{
    xSemaphoreTake(s_snap_mux, portMAX_DELAY);
    if (with_lists) {
        out = s_snap;
    } else {
        // status only: keep the caller's existing lists untouched
        std::vector<UiChannel> ch = std::move(out.channels);
        std::vector<UiUser> us = std::move(out.users);
        out.conn = s_snap.conn;
        out.server_name = s_snap.server_name;
        out.error = s_snap.error;
        out.channel_name = s_snap.channel_name;
        out.channel_id = s_snap.channel_id;
        out.ping_ms = s_snap.ping_ms;
        out.udp = s_snap.udp;
        out.tx = s_snap.tx;
        out.self_mute = s_snap.self_mute;
        out.self_deaf = s_snap.self_deaf;
        out.talker = s_snap.talker;
        out.rx_active = s_snap.rx_active;
        out.list_version = s_snap.list_version;
        out.channels = std::move(ch);
        out.users = std::move(us);
    }
    xSemaphoreGive(s_snap_mux);
}

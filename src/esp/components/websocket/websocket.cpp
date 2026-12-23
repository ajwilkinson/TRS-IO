
#include <string.h>
#include <string>
#include <atomic>

#include "trs-io.h"
#include "websocket.h"
#include "ws_channel.h"
#include "settings.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_crt_bundle.h"
#include "mbedtls/ssl.h"
#include "esp_websocket_client.h"

/****

WebSocket client, port 31 module 2. See doc/websocket.md.

Threads involved:
  - action task: runs the port 31 command handlers below. Must never block.
  - websocket client task (owned by esp_websocket_client): delivers events.
    It is the only producer of the receive ring.
  - ws_ctl task (ours): connects, sends and closes, because those calls can
    block on the network.
  - io task: polls ws_take_notify() to tell the Z80 that something changed.

Receive ring: single producer (websocket task), single consumer (action
task). Each frame is stored as [opcode:1][length:4 LE][payload]. A frame
only becomes visible to the consumer once it has been completely written.
Frames that don't fit are dropped and the overflow flag is set.

Channel mode: when a channel is configured, the connection only counts as up
once the message that joins the channel has been sent. See ws_channel.h.

****/

static const char* TAG = "WS";

#define WS_RING_SIZE_PSRAM    (64 * 1024)
#define WS_RING_SIZE_INTERNAL (16 * 1024)
#define WS_RECORD_HEADER      5
#define WS_CTL_QUEUE_LEN      8
#define WS_SEND_TIMEOUT_MS    5000
#define WS_CLOSE_TIMEOUT_MS   2000
#define WS_OPCODE_NONE        0xff

//-----Receive ring-----------------------------------------------------------

static uint8_t* ring = nullptr;
static uint32_t ring_size = 0;

// Monotonic byte counters; position in ring = counter % ring_size
static std::atomic<uint32_t> ring_head(0);       // consumer
static std::atomic<uint32_t> ring_committed(0);  // producer, published
static uint32_t ring_write = 0;                  // producer, private

static std::atomic<uint32_t> records_committed(0);
static std::atomic<uint32_t> records_consumed(0);

// Producer state for the frame being received
static bool frame_dropping = false;
static uint32_t frame_start = 0;
static Utf8Decoder rx_decoder;

// Consumer state for a partially read record
static uint32_t rec_remaining = 0;
static uint8_t rec_opcode = WS_OPCODE_NONE;

static std::atomic<bool> overflow(false);
static std::atomic<int> link_state(WS_STATE_DOWN);
// Whether this connection is to a channel. Set before connecting.
static std::atomic<bool> channel_mode(false);
static std::atomic<bool> irq_enabled(false);
static std::atomic<bool> notify_req(false);

static void ring_put(uint32_t pos, const uint8_t* src, uint32_t len)
{
  uint32_t idx = pos % ring_size;
  uint32_t first = ring_size - idx;
  if (first > len) {
    first = len;
  }
  memcpy(ring + idx, src, first);
  memcpy(ring, src + first, len - first);
}

static void ring_get(uint32_t pos, uint8_t* dst, uint32_t len)
{
  uint32_t idx = pos % ring_size;
  uint32_t first = ring_size - idx;
  if (first > len) {
    first = len;
  }
  memcpy(dst, ring + idx, first);
  memcpy(dst + first, ring, len - first);
}

static bool rx_pending()
{
  return rec_remaining > 0 || records_committed.load() != records_consumed.load();
}

static void notify()
{
  if (irq_enabled.load()) {
    notify_req.store(true);
  }
}

extern "C" bool ws_take_notify()
{
  return notify_req.exchange(false);
}

static void ring_append(const uint8_t* src, uint32_t len)
{
  ring_put(ring_write, src, len);
  ring_write += len;
}

// Appends UTF-8 text to the ring in the TRS-80's character set. This never
// takes more room than the UTF-8 did.
static void ring_append_decoded(const char* src, uint32_t len)
{
  uint8_t chunk[128];
  while (len > 0) {
    uint32_t n = len < sizeof(chunk) ? len : sizeof(chunk);
    ring_append(chunk, rx_decoder.decode(src, n, chunk));
    src += n;
    len -= n;
  }
}

static void ring_put_header(uint32_t pos, uint8_t op, uint32_t len)
{
  uint8_t header[WS_RECORD_HEADER];
  header[0] = op;
  memcpy(header + 1, &len, sizeof(len));
  ring_put(pos, header, WS_RECORD_HEADER);
}

// Called from the websocket client task only.
static void on_data(const esp_websocket_event_data_t* data)
{
  uint8_t op = data->op_code;
  if (op != WS_OPCODE_CONT && op != WS_OPCODE_TEXT && op != WS_OPCODE_BINARY) {
    // Ping, pong and close are handled by esp_websocket_client.
    return;
  }

  if (data->payload_offset == 0) {
    if (op != WS_OPCODE_CONT) {
      rx_decoder.reset();
    }
    uint32_t need = WS_RECORD_HEADER + (uint32_t) data->payload_len;
    uint32_t used = ring_write - ring_head.load();
    frame_dropping = (ring == nullptr) || (need > ring_size - used);
    if (frame_dropping) {
      overflow.store(true);
      ESP_LOGW(TAG, "RX ring full, dropping frame of %d bytes", data->payload_len);
    } else {
      // The header is written last, when the decoded length is known.
      frame_start = ring_write;
      ring_write += WS_RECORD_HEADER;
    }
  }

  if (!frame_dropping && data->data_len > 0) {
    if (channel_mode.load()) {
      ring_append_decoded(data->data_ptr, data->data_len);
    } else {
      ring_append((const uint8_t*) data->data_ptr, data->data_len);
    }
  }

  if (data->payload_offset + data->data_len >= data->payload_len) {
    if (!frame_dropping) {
      ring_put_header(frame_start, op, ring_write - frame_start - WS_RECORD_HEADER);
      bool was_empty = !rx_pending();
      ring_committed.store(ring_write);
      records_committed++;
      if (was_empty) {
        notify();
      }
    }
    frame_dropping = false;
  }
}

// Joins the configured channel. Called from the websocket client task as soon
// as it is connected, so nothing else can be sent first.
static bool join_channel(esp_websocket_client_handle_t ws)
{
  std::string request = ws_channel_join_request(settings_get_ws_name(),
                                                settings_get_ws_channel());
  int sent = esp_websocket_client_send_text(ws, request.data(), request.size(),
                                            pdMS_TO_TICKS(WS_SEND_TIMEOUT_MS));
  return sent == (int) request.size();
}

static void ws_event_handler(void* arg, esp_event_base_t base,
                             int32_t event_id, void* event_data)
{
  auto data = (esp_websocket_event_data_t*) event_data;

  switch (event_id) {
  case WEBSOCKET_EVENT_CONNECTED:
    ESP_LOGI(TAG, "Connected");
    if (channel_mode.load() && !join_channel(data->client)) {
      ESP_LOGE(TAG, "Cannot join the channel");
      link_state.store(WS_STATE_DOWN);
      notify();
      break;
    }
    link_state.store(WS_STATE_UP);
    notify();
    break;
  case WEBSOCKET_EVENT_DISCONNECTED:
  case WEBSOCKET_EVENT_CLOSED:
    ESP_LOGI(TAG, "Disconnected");
    link_state.store(WS_STATE_DOWN);
    notify();
    break;
  case WEBSOCKET_EVENT_DATA:
    on_data(data);
    break;
  case WEBSOCKET_EVENT_ERROR:
    ESP_LOGW(TAG, "Error event");
    break;
  }
}

//-----Control task (connect, send, close)-------------------------------------

enum ctl_kind_t { CTL_CONNECT, CTL_SEND, CTL_CLOSE };

typedef struct {
  ctl_kind_t kind;
  uint8_t opcode;
  uint32_t len;
  char* data;   // URL for CTL_CONNECT, payload for CTL_SEND
} ctl_msg_t;

static QueueHandle_t ctl_queue = nullptr;
static esp_websocket_client_handle_t client = nullptr;  // owned by ctl task

static void destroy_client()
{
  if (client == nullptr) {
    return;
  }
  if (esp_websocket_client_is_connected(client)) {
    esp_websocket_client_close(client, pdMS_TO_TICKS(WS_CLOSE_TIMEOUT_MS));
  }
  esp_websocket_client_destroy(client);
  client = nullptr;
}

// Used in place of esp_crt_bundle_attach when the user chose to accept any
// server certificate. esp-tls sets VERIFY_REQUIRED just before calling this.
static esp_err_t accept_any_cert_attach(void* conf)
{
  mbedtls_ssl_conf_authmode((mbedtls_ssl_config*) conf, MBEDTLS_SSL_VERIFY_NONE);
  return ESP_OK;
}

static void do_connect(const char* url)
{
  destroy_client();
  // Tearing down an old client can report DISCONNECTED; we are connecting.
  link_state.store(WS_STATE_CONNECTING);
  channel_mode.store(!settings_get_ws_channel().empty());

  static std::string headers;
  headers = settings_get_ws_headers();
  if (!headers.empty() &&
      (headers.size() < 2 || headers.compare(headers.size() - 2, 2, "\r\n") != 0)) {
    headers += "\r\n";
  }
  static std::string subprotocol;
  subprotocol = settings_get_ws_subprotocol();

  esp_websocket_client_config_t cfg;
  memset(&cfg, 0, sizeof(cfg));
  cfg.uri = url;
  cfg.disable_auto_reconnect = true;
  cfg.task_stack = 6 * 1024;
  cfg.headers = headers.empty() ? NULL : headers.c_str();
  cfg.subprotocol = subprotocol.empty() ? NULL : subprotocol.c_str();
  static std::string ca_pem;
  ca_pem = settings_get_ws_ca_pem();
  if (strncmp(url, "wss://", 6) == 0) {
    if (settings_ws_accept_any_cert()) {
      ESP_LOGW(TAG, "Server certificate verification is OFF");
      cfg.crt_bundle_attach = accept_any_cert_attach;
    } else if (!ca_pem.empty()) {
      // Trust exactly this certificate, e.g. a self-signed server cert.
      cfg.cert_pem = ca_pem.c_str();
    } else {
      cfg.crt_bundle_attach = esp_crt_bundle_attach;
    }
  }

  client = esp_websocket_client_init(&cfg);
  if (client == nullptr) {
    ESP_LOGE(TAG, "Init failed for %s", url);
    link_state.store(WS_STATE_DOWN);
    notify();
    return;
  }
  esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, ws_event_handler, NULL);
  if (esp_websocket_client_start(client) != ESP_OK) {
    ESP_LOGE(TAG, "Start failed");
    destroy_client();
    link_state.store(WS_STATE_DOWN);
    notify();
  }
}

static void do_send(uint8_t opcode, const char* data, uint32_t len)
{
  if (client == nullptr || !esp_websocket_client_is_connected(client)) {
    ESP_LOGW(TAG, "Send dropped, not connected");
    return;
  }
  int sent = (opcode == WS_OPCODE_TEXT) ?
    esp_websocket_client_send_text(client, data, len, pdMS_TO_TICKS(WS_SEND_TIMEOUT_MS)) :
    esp_websocket_client_send_bin(client, data, len, pdMS_TO_TICKS(WS_SEND_TIMEOUT_MS));
  if (sent < 0) {
    ESP_LOGW(TAG, "Send of %u bytes failed", (unsigned) len);
  }
}

static void ctl_task(void* p)
{
  ctl_msg_t msg;
  while (true) {
    if (xQueueReceive(ctl_queue, &msg, portMAX_DELAY) != pdTRUE) {
      continue;
    }
    switch (msg.kind) {
    case CTL_CONNECT:
      do_connect(msg.data);
      break;
    case CTL_SEND:
      do_send(msg.opcode, msg.data, msg.len);
      break;
    case CTL_CLOSE:
      destroy_client();
      link_state.store(WS_STATE_DOWN);
      break;
    }
    free(msg.data);
  }
}

static char* alloc_copy(const void* src, uint32_t len, bool terminate)
{
  char* buf = (char*) heap_caps_malloc(len + (terminate ? 1 : 0),
                                       MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (buf == nullptr) {
    buf = (char*) malloc(len + (terminate ? 1 : 0));
  }
  if (buf != nullptr) {
    memcpy(buf, src, len);
    if (terminate) {
      buf[len] = '\0';
    }
  }
  return buf;
}

static bool post_ctl(ctl_kind_t kind, uint8_t opcode, char* data, uint32_t len)
{
  ctl_msg_t msg = { kind, opcode, len, data };
  if (xQueueSend(ctl_queue, &msg, 0) != pdTRUE) {
    free(data);
    return false;
  }
  return true;
}

//-----Port 31 module----------------------------------------------------------

class WebSocketModule : public TrsIO {
public:
  WebSocketModule(int id) : TrsIO(id) {
    addCommand(static_cast<cmd_t>(&WebSocketModule::doVersion), "BB");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doConnect), "S");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doStatus), "");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doSend), "BX");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doRecv), "I");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doSetIrq), "B");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doClose), "");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doSetDriver), "I");
    addCommand(static_cast<cmd_t>(&WebSocketModule::doGetDriver), "");
  }

  void initModule() override {
    ring = (uint8_t*) heap_caps_malloc(WS_RING_SIZE_PSRAM, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ring_size = WS_RING_SIZE_PSRAM;
    if (ring == nullptr) {
      ring = (uint8_t*) malloc(WS_RING_SIZE_INTERNAL);
      ring_size = WS_RING_SIZE_INTERNAL;
    }
    if (ring == nullptr) {
      ring_size = 0;
      ESP_LOGE(TAG, "Cannot allocate RX ring");
    }
    ctl_queue = xQueueCreate(WS_CTL_QUEUE_LEN, sizeof(ctl_msg_t));
    xTaskCreate(ctl_task, "ws_ctl", 4096, NULL, 5, NULL);
  }

  void error(uint8_t reason) {
    addByte(WS_ERROR);
    addByte(reason);
  }

  void doVersion() {
    addByte(WS_VERSION_MAJOR);
    addByte(WS_VERSION_MINOR);
  }

  void doConnect() {
    if (link_state.load() != WS_STATE_DOWN) {
      error(WS_ERR_ALREADY_OPEN);
      return;
    }
    std::string url = S(0);
    if (url.empty()) {
      url = settings_get_ws_url();
    }
    if (url.empty()) {
      error(WS_ERR_NO_URL);
      return;
    }
    char* copy = alloc_copy(url.c_str(), url.size(), true);
    if (copy == nullptr) {
      error(WS_ERR_NO_MEMORY);
      return;
    }
    if (!post_ctl(CTL_CONNECT, 0, copy, url.size())) {
      error(WS_ERR_BUSY);
      return;
    }
    link_state.store(WS_STATE_CONNECTING);
    addByte(WS_OK);
  }

  void doStatus() {
    uint8_t flags = 0;
    if (rx_pending()) flags |= WS_FLAG_RX_PENDING;
    if (overflow.exchange(false)) flags |= WS_FLAG_OVERFLOW;
    if (irq_enabled.load()) flags |= WS_FLAG_IRQ_ON;
    uint32_t msgs = records_committed.load() - records_consumed.load();
    uint32_t bytes = ring_committed.load() - ring_head.load();
    addByte(WS_OK);
    addByte((uint8_t) link_state.load());
    addByte(flags);
    addInt(msgs > 0xffff ? 0xffff : (uint16_t) msgs);
    addLong(bytes);
  }

  void doSend() {
    uint8_t opcode = B(0);
    uint32_t len = XL(0);
    if (opcode != WS_OPCODE_TEXT && opcode != WS_OPCODE_BINARY) {
      error(WS_ERR_BAD_OPCODE);
      return;
    }
    if (link_state.load() != WS_STATE_UP) {
      error(WS_ERR_NOT_CONNECTED);
      return;
    }
    const void* payload = X(0);
    uint32_t payload_len = len;
    std::string message;
    if (channel_mode.load()) {
      if (opcode != WS_OPCODE_TEXT) {
        error(WS_ERR_BAD_OPCODE);
        return;
      }
      if (len > 0 && memchr(payload, '\0', len) != nullptr) {
        error(WS_ERR_BAD_DATA);
        return;
      }
      message = ws_channel_message((const uint8_t*) payload, len);
      payload = message.data();
      payload_len = message.size();
    }
    char* copy = alloc_copy(payload, payload_len, false);
    if (copy == nullptr) {
      error(WS_ERR_NO_MEMORY);
      return;
    }
    if (!post_ctl(CTL_SEND, opcode, copy, payload_len)) {
      error(WS_ERR_BUSY);
      return;
    }
    addByte(WS_OK);
    addLong(len);
  }

  void doRecv() {
    uint32_t max = I(0);
    if (max > WS_RECV_MAX_CHUNK) {
      max = WS_RECV_MAX_CHUNK;
    }
    uint32_t room = getSendBufferFreeSize() - 8;
    if (max > room) {
      max = room;
    }

    addByte(WS_OK);

    if (rec_remaining == 0) {
      uint32_t head = ring_head.load();
      if (head == ring_committed.load()) {
        // Nothing waiting
        addByte(WS_OPCODE_NONE);
        addByte(0);
        addInt(0);
        return;
      }
      uint8_t header[WS_RECORD_HEADER];
      ring_get(head, header, WS_RECORD_HEADER);
      rec_opcode = header[0];
      memcpy(&rec_remaining, header + 1, sizeof(rec_remaining));
      ring_head.store(head + WS_RECORD_HEADER);
      if (rec_remaining == 0) {
        // Empty message
        records_consumed++;
        addByte(rec_opcode);
        addByte(0);
        addInt(0);
        if (rx_pending()) notify();
        return;
      }
    }

    uint32_t n = rec_remaining < max ? rec_remaining : max;
    uint32_t head = ring_head.load();
    addByte(rec_opcode);
    addByte((rec_remaining - n) > 0 ? WS_RECV_MORE : 0);
    uint8_t* buf = startBlob16();
    ring_get(head, buf, n);
    skip(n);
    endBlob16();
    ring_head.store(head + n);
    rec_remaining -= n;
    if (rec_remaining == 0) {
      records_consumed++;
    }
    if (rx_pending()) {
      notify();
    }
  }

  void doSetIrq() {
    bool on = B(0) != 0;
    irq_enabled.store(on);
    if (!on) {
      notify_req.store(false);
    } else if (rx_pending()) {
      notify();
    }
    addByte(WS_OK);
  }

  void doSetDriver();
  void doGetDriver();

  void doClose() {
    if (!post_ctl(CTL_CLOSE, 0, nullptr, 0)) {
      error(WS_ERR_BUSY);
      return;
    }
    link_state.store(WS_STATE_DOWN);
    addByte(WS_OK);
  }
};

// The resident Z80 driver (WSDRV) registers the address of its jump table
// here when it loads, so programs in any language can find it with
// WS_CMD_GET_DRIVER instead of a DOS-specific lookup. 0 = no driver.
static uint16_t driver_addr = 0;

void WebSocketModule::doSetDriver() {
  driver_addr = I(0);
  addByte(WS_OK);
}

void WebSocketModule::doGetDriver() {
  addByte(WS_OK);
  addInt(driver_addr);
}

WebSocketModule theWebSocketModule(WS_MODULE_ID);

#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * WebSocket client module for TRS-IO (port 31, module ID 2).
 *
 * The ESP holds a single WebSocket connection to the URL configured in the
 * web UI (ws_url). The connection is only opened when the TRS-80 sends
 * WS_CMD_CONNECT. Incoming frames are queued in a ring buffer and fetched
 * with WS_CMD_RECV. See doc/websocket.md for the wire protocol.
 *
 * When a channel is configured (ws_channel), the server is a websocketeer
 * server: the ESP joins the channel as soon as it is connected, and converts
 * text to and from the server's format. See ws_channel.h.
 */

#define WS_MODULE_ID 2

#define WS_VERSION_MAJOR 0
#define WS_VERSION_MINOR 1

// Commands (second byte after the module ID)
#define WS_CMD_VERSION  0
#define WS_CMD_CONNECT  1
#define WS_CMD_STATUS   2
#define WS_CMD_SEND     3
#define WS_CMD_RECV     4
#define WS_CMD_SET_IRQ  5
#define WS_CMD_CLOSE    6
#define WS_CMD_SET_DRIVER 7
#define WS_CMD_GET_DRIVER 8

// First byte of every reply
#define WS_OK    0
#define WS_ERROR 1

// Error reasons (second byte when the first is WS_ERROR)
#define WS_ERR_NOT_CONNECTED 1
#define WS_ERR_NO_URL        2
#define WS_ERR_BUSY          3
#define WS_ERR_NO_MEMORY     4
#define WS_ERR_ALREADY_OPEN  5
#define WS_ERR_INIT          6
#define WS_ERR_BAD_OPCODE    7
#define WS_ERR_BAD_DATA      8

// Connection states reported by WS_CMD_STATUS
#define WS_STATE_DOWN       0
#define WS_STATE_CONNECTING 1
#define WS_STATE_UP         2

// Flags reported by WS_CMD_STATUS
#define WS_FLAG_RX_PENDING 0x01
#define WS_FLAG_OVERFLOW   0x02
#define WS_FLAG_IRQ_ON     0x04

// Flags reported by WS_CMD_RECV
#define WS_RECV_MORE 0x01

// Opcodes (as in RFC 6455)
#define WS_OPCODE_CONT   0
#define WS_OPCODE_TEXT   1
#define WS_OPCODE_BINARY 2

#define WS_RECV_MAX_CHUNK 4096

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Called by the io task when the port 31 parser is idle. Returns true (and
 * clears the request) when the Z80 should be told that WebSocket data or a
 * state change is waiting.
 */
bool ws_take_notify();

#ifdef __cplusplus
}
#endif

#pragma once

#include <stdint.h>
#include <string>

/*
 * The message format of a websocketeer server
 * (https://github.com/ajwilkinson/websocketeer), which relays text between
 * the clients in a named channel. Every message is a WebSocket text message
 * holding strings, each followed by a null character:
 *
 *   ESP to server, first message:   name NUL channel NUL
 *   ESP to server, after that:      text NUL
 *   Server to ESP:                  sender name NUL text NUL
 *
 * The server only accepts UTF-8, but the TRS-80 uses one byte per character.
 * Bytes 0-127 are ASCII in both. Bytes 128-255 travel as the Unicode
 * characters with the same numbers, so they arrive unchanged on another
 * TRS-80. Any other character becomes '?' on the TRS-80.
 */

// Name used to join a channel when none is configured.
#define WS_CHANNEL_DEFAULT_NAME "TRS-80"

// The message that joins a channel. Both parameters are UTF-8.
std::string ws_channel_join_request(const std::string& name,
                                    const std::string& channel);

// The message that sends TRS-80 text, which must not contain a null.
std::string ws_channel_message(const uint8_t* text, uint32_t len);

// Converts UTF-8 to TRS-80 text. The input can be split at any point.
class Utf8Decoder {
public:
  void reset();

  // Returns the number of bytes written to dst, which is at most len.
  uint32_t decode(const char* src, uint32_t len, uint8_t* dst);

private:
  uint32_t code_point = 0;
  uint8_t bytes_missing = 0;
};

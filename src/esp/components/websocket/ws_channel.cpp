#include "ws_channel.h"

std::string ws_channel_join_request(const std::string& name,
                                    const std::string& channel)
{
  std::string request = name.empty() ? WS_CHANNEL_DEFAULT_NAME : name;
  request += '\0';
  request += channel;
  request += '\0';
  return request;
}

std::string ws_channel_message(const uint8_t* text, uint32_t len)
{
  std::string message;
  message.reserve(len + 1);
  for (uint32_t i = 0; i < len; i++) {
    uint8_t c = text[i];
    if (c < 0x80) {
      message += (char) c;
    } else {
      message += (char) (0xc0 | (c >> 6));
      message += (char) (0x80 | (c & 0x3f));
    }
  }
  message += '\0';
  return message;
}

void Utf8Decoder::reset()
{
  code_point = 0;
  bytes_missing = 0;
}

uint32_t Utf8Decoder::decode(const char* src, uint32_t len, uint8_t* dst)
{
  uint32_t n = 0;
  for (uint32_t i = 0; i < len; i++) {
    uint8_t c = (uint8_t) src[i];
    if (c < 0x80) {
      dst[n++] = c;
      bytes_missing = 0;
    } else if (c >= 0xc0) {
      // First byte of a character: it says how many more follow.
      bytes_missing = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
      code_point = c & (0x3f >> bytes_missing);
    } else if (bytes_missing > 0) {
      code_point = (code_point << 6) | (c & 0x3f);
      if (--bytes_missing == 0) {
        dst[n++] = code_point < 0x100 ? (uint8_t) code_point : '?';
      }
    }
  }
  return n;
}

# WebSocket client

TRS-IO can hold one WebSocket connection (`ws://` or `wss://`) on behalf of the
TRS-80. The ESP32 does the TCP, TLS and WebSocket work. The Z80 talks to it
through port 31, the same way as the other TRS-IO modules.

## Configuration

Set these in the web UI under Settings, WebSocket:

| Setting     | Meaning |
| ----------- | ------- |
| URL         | Target, for example `wss://example.com/chat`. Used when CONNECT is sent with an empty URL. |
| Headers     | Optional extra HTTP header line(s) for the handshake, for example `Authorization: Bearer abc`. |
| Subprotocol | Optional `Sec-WebSocket-Protocol` value. |
| Channel     | Optional channel to join on a websocketeer server. See [Channels](#channels). Leave it empty for any other server. |
| Name        | The name to join the channel with. `TRS-80` if empty. |
| Certificates | Verify (default), or Accept any (insecure): skips all `wss://` server certificate checks. |
| Trusted cert | Optional PEM certificate, for example a server's self-signed certificate. When set, only this certificate is trusted instead of the CA bundle. The host name must still match the certificate. |

By default `wss://` servers are verified against ESP-IDF's common CA bundle.
For a self-signed server, prefer pasting its certificate into Trusted cert;
use Accept any only on a network you trust. The ESP only
connects when the TRS-80 sends CONNECT, and it does not reconnect by itself.

## Channels

A [websocketeer](https://github.com/ajwilkinson/websocketeer) server relays
text between all the clients in a named channel, for example several TRS-80s,
or a TRS-80 and a Mac running in
[umac](https://github.com/ajwilkinson/umac). To use one:

| Setting | Value |
| ------- | ----- |
| URL     | The server, for example `ws://192.168.1.10:8765`. |
| Headers | `Authorization: Bearer <token>`, with the token from the server's configuration. |
| Channel | Any name. Clients that give the same name can talk to each other. |
| Name    | What the others see as the sender. |

TRS-IO joins the channel by itself, before the state becomes `2` (up). After
that, a TRS-80 program works as with any other server, with these differences:

* **SEND** takes text only. TRS-IO adds the null character that the server
  expects at the end. Opcode 2 gives error 7, and text that contains a null
  gives error 8.
* **RECV** returns two strings in each message, each followed by a null (`0`):
  the sender's name, then the text. A program doesn't receive its own messages.
* **Characters 128 to 255** arrive unchanged on another TRS-80. On other
  machines they are the Unicode characters with the same numbers. A character
  that the TRS-80 doesn't have arrives as `?`.

The server doesn't confirm that a client has joined. If the token is wrong the
state goes to `0` (down) without ever being up.

## Port 31 protocol (module 2)

Every command starts with the module byte `2` and the command byte. Multi-byte
numbers are little endian. After the last byte, wait for TRS-IO to finish (Model
I: `PEEK(14304) AND 32` becomes 0; Model III: `INP(224) AND 8` becomes 0), then
read the reply from port 31. Every reply starts with a status byte: `0` for OK,
or `1` followed by an error byte.

| Cmd | Name    | Parameters after `2, cmd` | Reply on success |
| --- | ------- | ------------------------- | ---------------- |
| 0   | VERSION | client major, client minor | major, minor (no status byte) |
| 1   | CONNECT | URL bytes, then `0`. Just `0` uses the configured URL. | `0`. Connecting happens in the background; poll STATUS. |
| 2   | STATUS  | none | `0`, state, flags, messages queued (2 bytes), bytes queued (4 bytes) |
| 3   | SEND    | opcode (1 text, 2 binary), length (4 bytes), data | `0`, length accepted (4 bytes) |
| 4   | RECV    | max bytes (2 bytes, at most 4096) | `0`, opcode, flags, length (2 bytes), data |
| 5   | SET_IRQ | 0 off, 1 on | `0` |
| 6   | CLOSE   | none | `0` |
| 7   | SET_DRIVER | address (2 bytes) | `0`. Used by WSDRV/CMD to register its jump table. |
| 8   | GET_DRIVER | none | `0`, address (2 bytes), 0 when no driver registered |

State: `0` down, `1` connecting, `2` up.

STATUS flags: bit 0 data waiting, bit 1 messages were dropped since the last
STATUS (the receive buffer was full), bit 2 notification on.

RECV returns one frame at a time. Opcode `255` with length 0 means nothing is
waiting. Opcode `0` is a continuation frame of the previous message. Flag bit 0
means more bytes of this frame follow; call RECV again. RECV never waits for the
network.

SEND queues the data and returns at once; the ESP transmits it in the
background.

Errors: 1 not connected, 2 no URL configured, 3 busy (send queue full), 4 out of
memory, 5 already open, 6 init failed, 7 bad opcode, 8 bad data (a null in text
for a channel).

## Receive buffer and notification

Incoming frames are kept in a 64 KB buffer on the ESP (16 KB if the board has no
PSRAM). When it is full, new frames are dropped and the overflow flag is set.

After SET_IRQ 1, the ESP signals waiting data by setting the TRS-IO "done" bit
(Model I: bit 5 of 37E0h reads 0) while no command is in progress. A resident
driver can check that bit from the heartbeat interrupt and fetch data with RECV.
The ESP raises the bit again after each RECV while more data is waiting, and on
every connect or disconnect. Leave SET_IRQ off when polling from BASIC.

See `examples/trs-nic/WSECHO.BAS` for a polled example, and `src/trs/wsdrv` plus `examples/websocket` for the resident driver and its language bindings.

The address from GET_DRIVER can be stale after a reboot of the TRS-80. Check the signature `WSDRV` at address + 18 before calling into it.

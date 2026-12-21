/*
 * ws.h: C interface to WSDRV, the resident WebSocket driver for LDOS 5.3.1
 * on the Model I with TRS-IO. Built with SDCC (z80 port, sdcccall(0)).
 *
 * WSDRV receives in the background from an LDOS task and keeps messages in
 * its own 2 KB ring, so a program only has to call ws_recv() when it is
 * ready; nothing is lost while the program is busy unless the ring fills.
 */
#ifndef WS_H
#define WS_H

#define WS_TEXT     1
#define WS_BINARY   2

#define WS_DOWN       0
#define WS_CONNECTING 1
#define WS_UP         2

#define WS_MORE     1   /* ws_recv flags: more of this message follows */
#define WS_WAITING  1   /* ws_status flags: received data is waiting */
#define WS_DROPPED  2   /* ws_status flags: TRS-IO dropped a message */

#define WS_NONE    (-1) /* ws_recv: nothing received */

/* The wrappers in ws.c read their arguments off the stack. */
#define WSCALL __sdcccall(0)

/* Finds WSDRV above HIGH$. Returns 0 when it is loaded, -1 when not. */
int ws_find(void) WSCALL;

/* Opens the URL, or the URL set in the TRS-IO web UI when url is 0.
 * Returns 0 or a TRS-IO error code (see doc/websocket.md). The connection
 * comes up in the background: poll ws_status() for WS_UP. */
unsigned int ws_open(const char *url) WSCALL;

/* Sends one message. op is WS_TEXT or WS_BINARY. Returns 0 or an error. */
unsigned int ws_send(unsigned int op, const void *data, unsigned int len) WSCALL;

/* Copies up to max (1-255) bytes of the next message into buf. Returns the
 * number of bytes, or WS_NONE. A message longer than max comes in pieces:
 * *flags has WS_MORE set on every piece but the last. */
int ws_recv(void *buf, unsigned int max, unsigned char *op,
            unsigned char *flags) WSCALL;

/* Returns WS_DOWN, WS_CONNECTING or WS_UP. flags and buffered may be 0. */
unsigned int ws_status(unsigned char *flags, unsigned int *buffered) WSCALL;

/* Closes the connection. Returns 0 or an error. */
unsigned int ws_close(void) WSCALL;

#endif

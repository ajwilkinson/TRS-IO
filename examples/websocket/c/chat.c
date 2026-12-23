/*
 * chat.c: WebSocket terminal for LDOS 5.3.1 on the Model I. Load WSDRV/CMD
 * first and set the WebSocket URL in the TRS-IO web UI. Lines you type are
 * sent as text messages; whatever the server sends is shown as it arrives.
 * BREAK quits.
 */
#include "ws.h"

/* Level II ROM: 0033H shows the character in A, 002BH scans the keyboard
 * (A = key or 0). Both may change DE and IY, so save everything. */
static void putch(char c) __naked __sdcccall(0)
{
    (void)c;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      a, (hl)
        push    ix
        push    iy
        call    0x0033
        pop     iy
        pop     ix
        ret
    __endasm;
}

static char getkey(void) __naked __sdcccall(0)
{
    __asm
        push    ix
        push    iy
        call    0x002b
        pop     iy
        pop     ix
        ld      l, a
        ret
    __endasm;
}

static void puts_(const char *s)
{
    while (*s)
        putch(*s++);
}

static void putnum(unsigned int n)
{
    char b[6];
    int i = 0;
    do {
        b[i++] = '0' + n % 10;
        n /= 10;
    } while (n);
    while (i)
        putch(b[--i]);
}

static unsigned char in_name;       /* no null seen in this message yet */

/* Shows a received character. A message from a channel is the sender's name
 * and the text, each followed by a null: show it as "NAME: TEXT". */
static void show(char c)
{
    if (c)
        putch(c);
    else if (in_name) {
        puts_(": ");
        in_name = 0;
    }
}

static unsigned char rx[255];
static char line[64];

void main(void)
{
    unsigned int r, state, n = 0;
    unsigned char op, flags, sflags, tick = 0;
    int len, i;
    char k;

    if (ws_find()) {
        puts_("WSDRV IS NOT LOADED\r");
        return;
    }
    r = ws_open(0);
    if (r) {
        puts_("OPEN ERROR ");
        putnum(r);
        putch('\r');
        return;
    }
    puts_("CONNECTING");
    while ((state = ws_status(0, 0)) == WS_CONNECTING) {
        putch('.');
        for (i = 0; i < 2000; i++)
            ;
    }
    if (state != WS_UP) {
        puts_("\rCONNECTION FAILED\r");
        return;
    }
    puts_("\rCONNECTED. BREAK QUITS.\r");
    in_name = 1;

    for (;;) {
        /* Anything the driver received in the background. */
        while ((len = ws_recv(rx, sizeof rx, &op, &flags)) != WS_NONE) {
            if (op == WS_TEXT)
                for (i = 0; i < len; i++)
                    show(rx[i]);
            else {
                puts_("[BINARY ");
                putnum(len);
                putch(']');
            }
            if (!(flags & WS_MORE)) {
                putch('\r');
                in_name = 1;
            }
        }
        /* Ask TRS-IO about the link only every 256th pass: status is a
         * port 31 command, while ws_recv above only reads TRS-80 memory. */
        if (++tick == 0) {
            state = ws_status(&sflags, 0);
            if (sflags & WS_DROPPED)
                puts_("[MESSAGES DROPPED]\r");
            if (state != WS_UP) {
                puts_("CONNECTION LOST\r");
                break;
            }
        }

        k = getkey();
        if (k == 0)
            continue;
        if (k == 0x01)                  /* BREAK */
            break;
        if (k == 0x08) {                /* left arrow: backspace */
            if (n) {
                n--;
                putch(0x08);
            }
        } else if (k == '\r') {
            putch('\r');
            r = ws_send(WS_TEXT, line, n);
            if (r) {
                puts_("SEND ERROR ");
                putnum(r);
                putch('\r');
            }
            n = 0;
        } else if (n < sizeof line) {
            line[n++] = k;
            putch(k);
        }
    }
    ws_close();
    puts_("CLOSED\r");
}

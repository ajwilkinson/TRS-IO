# C example guide

The C example has five files:

| File | What it is |
| --- | --- |
| `ws.h` | The library interface: constants and six functions. This is all a program needs to include. |
| `ws.c` | The glue between C and WSDRV: one C function, plus small assembly wrappers. |
| `chat.c` | The example program, a WebSocket terminal. |
| `crt0.s` | Startup code that turns an SDCC program into an LDOS `/CMD` file. |
| `Makefile` | Builds `CHAT/CMD` with SDCC 4.x. |

The program connects to the URL set in the TRS-IO web UI. It prints what the server sends as it arrives, and sends each line you type. BREAK quits.

## Building and running

```
make                 # needs sdcc 4.x and python3
```

This produces `chat.cmd`. Copy it to an LDOS disk as `CHAT/CMD`. Then, at `LDOS Ready`:

```
WSDRV
CHAT
```

---

## ws.h: the interface

```c
#define WS_TEXT     1
#define WS_BINARY   2
```
These are the WebSocket opcodes for a text frame and a binary frame. `ws_send` takes one, and `ws_recv` reports one.

```c
#define WS_DOWN       0
#define WS_CONNECTING 1
#define WS_UP         2
```
These are the connection states that `ws_status` returns.

```c
#define WS_MORE     1   /* ws_recv flags: more of this message follows */
#define WS_WAITING  1   /* ws_status flags: received data is waiting */
#define WS_DROPPED  2   /* ws_status flags: TRS-IO dropped a message */
#define WS_NONE    (-1) /* ws_recv: nothing received */
```
These are the flag bits. `WS_MORE` and `WS_WAITING` are both bit 0, but they belong to different functions.

```c
#define WSCALL __sdcccall(0)
```
SDCC 4.2 has two calling conventions for the Z80. The default, `sdcccall(1)`, passes the first arguments in registers. The older `sdcccall(0)` pushes every argument on the stack and returns 8-bit values in L and 16-bit values in HL. The wrappers in `ws.c` are hand-written assembly that reads arguments from the stack, so every library function is marked `WSCALL`. That way the library works whichever convention the rest of the program is compiled with.

The six functions:

| Function | Does |
| --- | --- |
| `int ws_find(void)` | Looks for WSDRV in memory. 0 = found, -1 = not loaded. Call it first. |
| `unsigned ws_open(const char *url)` | Starts connecting. Pass 0 to use the URL from the web UI. Returns 0 or an error code. |
| `unsigned ws_send(unsigned op, const void *data, unsigned len)` | Sends one message. |
| `int ws_recv(void *buf, unsigned max, unsigned char *op, unsigned char *flags)` | Takes up to `max` (1–255) bytes of the next message. Returns the byte count or `WS_NONE`. |
| `unsigned ws_status(unsigned char *flags, unsigned *buffered)` | Returns the state. Either pointer may be 0. |
| `unsigned ws_close(void)` | Closes the connection. |

Every parameter is 16 bits wide, even where a byte would do. On the stack each argument then takes exactly two bytes, which keeps the assembly simple: the first argument is at SP+2, the second at SP+4, and so on.

---

## ws.c: talking to the driver

### Finding WSDRV

```c
unsigned int ws_base;   /* load address of WSDRV, set by ws_find() */
```
This holds the address of the driver's jump table. Every other function calls through it.

```c
int ws_find(void) WSCALL
{
    unsigned int a = (*(unsigned int *)0x4049 + 1) & 0xff00;  /* HIGH$+1 */
```
4049H is LDOS's HIGH$, the top of memory free for programs. WSDRV lowered it when it loaded and sits just above, starting on a 256-byte page. `& 0xff00` rounds down to a page boundary.

```c
    for (;;) {
        const char *s = (const char *)(a + 18);
        if (s[0] == 'W' && s[1] == 'S' && s[2] == 'D' && s[3] == 'R' &&
            s[4] == 'V') {
            ws_base = a;
            return 0;
        }
        if (a == 0xff00)
            return -1;
        a += 0x100;
    }
```
This checks each page for the signature `WSDRV` at offset 18 and stops at the last page of memory.

### The jump helper

```c
static void ws_jump(void) __naked
{
    __asm
        push    hl
        ld      hl, (_ws_base)
        add     hl, de
        ex      (sp), hl
        ret
    __endasm;
}
```
The driver's address is only known at run time, but the Z80 has no "call the address in a variable" instruction. This helper provides one. A wrapper puts the jump-table offset in DE and does `call _ws_jump`. Then:

1. `push hl` saves HL, which already holds an argument for the driver.
2. `ld hl,(_ws_base)` and `add hl,de` work out the entry point, for example the base + 3 for send.
3. `ex (sp),hl` swaps the two: the entry point goes onto the stack and HL gets its argument back.
4. `ret` pops the entry point and jumps there.

The stack now holds only the return address from `call _ws_jump`. When the driver finishes with its own `ret`, control goes straight back to the wrapper. A, BC and HL pass through untouched, because `add hl,de` only changes the flags.

`__naked` tells SDCC not to add any entry or exit code, because the function is entirely hand-written.

### ws_open

```asm
        ld      hl, #2
        add     hl, sp
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a                ; HL = url or 0
```
On entry the stack holds the return address (SP+0) and `url` (SP+2). These lines point HL at SP+2 and load the two bytes, low byte first, into HL.

```asm
        ld      de, #0              ; open
        call    _ws_jump
        ld      l, a
        ld      h, #0
        ret
```
Offset 0 is open. The driver wants the URL in HL, with 0 meaning "use the configured one". The driver returns a status in A, and the wrapper widens it to 16 bits in HL, where `sdcccall(0)` expects return values.

### ws_send

```asm
        ld      hl, #6
        add     hl, sp
        ld      c, (hl)
        inc     hl
        ld      b, (hl)             ; BC = len
        dec     hl
        dec     hl
        ld      d, (hl)
        dec     hl
        ld      e, (hl)             ; DE = data
        dec     hl
        dec     hl
        ld      a, (hl)             ; A = op
        ex      de, hl              ; HL = data
        ld      de, #3              ; send
        call    _ws_jump
```
The arguments are `op` at SP+2, `data` at SP+4 and `len` at SP+6. The code starts at the last one and walks back down, loading `len` into BC, `data` into DE and the low byte of `op` into A. `ex de,hl` moves the data pointer into HL, where the driver wants it. Offset 3 is send.

The driver sends the opcode, a 4-byte length and the data over port 31. TRS-IO copies the message into its send queue and replies at once, so the call returns in milliseconds whatever the network is doing.

### ws_recv

```asm
        ld      hl, #4
        add     hl, sp
        ld      b, (hl)             ; B = max
        dec     hl
        ld      a, (hl)
        dec     hl
        ld      l, (hl)
        ld      h, a                ; HL = buf
        ld      de, #6              ; recv
        call    _ws_jump
```
This loads `max` (SP+4, low byte) into B and `buf` (SP+2) into HL, then calls offset 6.

The driver doesn't touch port 31 here. It takes the next record from its own 2 KB ring, which the LDOS task filled in the background. It returns:
- A = 0FFH if the ring is empty, or
- A = 0, C = byte count, D = opcode, E = flags.

```asm
        inc     a
        jr      z, 20101$           ; A was 0FFH: nothing
```
Adding 1 to 0FFH gives 0, which is a quick test for "nothing waiting". In that case the wrapper returns -1 (`WS_NONE`).

```asm
        push    de                  ; D = opcode, E = flags
        ld      hl, #8
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)             ; DE = op pointer
        pop     hl                  ; H = opcode, L = flags
```
To store the results through the `op` and `flags` pointers, the wrapper needs DE for the pointer. So it pushes the opcode and flags first, which shifts every argument 2 bytes deeper. That is why `op`, normally at SP+6, is read at SP+8. Then it pops the opcode and flags into H and L.

```asm
        ld      a, d
        or      e
        jr      z, 20102$
        ld      a, h
        ld      (de), a
```
If the `op` pointer isn't null, the opcode is stored there. The same steps follow for `flags` at SP+8, now that the stack is back to normal. Finally `ld l,c` / `ld h,#0` returns the byte count.

`20101$` and the like are SDCC local labels. Each function uses its own number range (201xx, 301xx) so that they don't clash with the labels SDCC generates for `ws_find`.

### ws_status

```asm
        ld      de, #9              ; status
        call    _ws_jump
        push    af                  ; A = state
        push    hl                  ; HL = bytes buffered
```
Offset 9 asks TRS-IO for the link state, over port 31. The driver returns A = state, B = flags and HL = bytes waiting in the TRS-80 ring. Two pushes move the arguments 4 bytes deeper, so `flags` is read from SP+6 and `buffered` from SP+8. Each is stored only if its pointer isn't 0. The final `pop af` gets the state back to return it.

### ws_close

This calls offset 12 and returns the status.

---

## chat.c: the program

### Screen and keyboard

```c
static void putch(char c) __naked __sdcccall(0)
{
    ...
        ld      hl, #2
        add     hl, sp
        ld      a, (hl)
        push    ix
        push    iy
        call    0x0033
        pop     iy
        pop     ix
        ret
```
ROM routine 0033H prints the character in A at the cursor, and handles carriage return, backspace and scrolling. SDCC uses IX as its frame pointer and expects IY to survive, so both are saved around the ROM call. The ROM may change them.

```c
static char getkey(void) __naked __sdcccall(0)
{
    ...
        call    0x002b
        ...
        ld      l, a
        ret
```
ROM routine 002BH scans the keyboard once and returns the key in A, or 0 if no key is down. It never waits.

`puts_` prints a string, and `putnum` prints an unsigned number in decimal. The C library's `printf` isn't used because it would make the program several KB larger and needs a console driver.

### Buffers

```c
static unsigned char rx[255];
static char line[64];
```
`rx` holds one received piece (255 is the most WSDRV hands over per call). `line` holds what you are typing.

### Startup

```c
    if (ws_find()) {
        puts_("WSDRV IS NOT LOADED\r");
        return;
    }
```
Returning from `main` goes back to `crt0.s`, which exits to LDOS.

```c
    r = ws_open(0);
    if (r) { ... print "OPEN ERROR" and the code ... }
```
This opens the URL from the web UI. Error codes are listed in `doc/websocket.md`.

```c
    while ((state = ws_status(0, 0)) == WS_CONNECTING) {
        putch('.');
        for (i = 0; i < 2000; i++)
            ;
    }
    if (state != WS_UP) { ... "CONNECTION FAILED" ... }
```
This polls until the connection is up or has failed, printing a dot each time. The empty loop is a short delay.

### Main loop

```c
    for (;;) {
        while ((len = ws_recv(rx, sizeof rx, &op, &flags)) != WS_NONE) {
```
First, it empties everything WSDRV has collected. Each call only copies from TRS-80 memory, so this is fast.

```c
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
```
Text is printed by `show`. It prints every character as is, except zero bytes. A message from a [channel](../../../doc/websocket.md#channels) is the sender's name, a zero byte, the text and another zero byte, so `show` prints the first zero byte of a message as `: ` and skips the other one. `in_name` remembers whether the first one is still to come. Binary messages are only reported by size. A message longer than 255 bytes arrives as several pieces, with `WS_MORE` set on all but the last, so the line ends only after the last piece.

```c
        if (++tick == 0) {
            state = ws_status(&sflags, 0);
            if (sflags & WS_DROPPED)
                puts_("[MESSAGES DROPPED]\r");
            if (state != WS_UP) {
                puts_("CONNECTION LOST\r");
                break;
            }
        }
```
`tick` is an `unsigned char`, so `++tick == 0` is true once every 256 passes. Only then does the program ask TRS-IO about the link. Status is a real port 31 command, unlike `ws_recv`, and doing it every pass would keep the bus busy for nothing. `WS_DROPPED` means TRS-IO's 64 KB buffer filled up and it threw away new messages. TRS-IO clears that flag once it has been reported.

```c
        k = getkey();
        if (k == 0)
            continue;
        if (k == 0x01)                  /* BREAK */
            break;
```
With no key, the loop goes back to receiving. BREAK (code 01H) leaves the loop.

```c
        if (k == 0x08) {                /* left arrow: backspace */
            if (n) {
                n--;
                putch(0x08);
            }
```
The left arrow deletes the last character, both from `line` and from the screen. 0033H handles 08H as a backspace.

```c
        } else if (k == '\r') {
            putch('\r');
            r = ws_send(WS_TEXT, line, n);
            ...
            n = 0;
```
ENTER sends the line as one text message and starts a new one. `line` isn't NUL-terminated because `ws_send` takes a length.

```c
        } else if (n < sizeof line) {
            line[n++] = k;
            putch(k);
        }
```
Any other key is stored and echoed, up to 64 characters.

```c
    ws_close();
    puts_("CLOSED\r");
```
Once the loop has ended, the program closes the connection. WSDRV stays loaded for the next program.

---

## crt0.s: startup

```asm
        .area   _HEADER (ABS)
        .org    0x5200
        call    gsinit
        call    _main
        jp      0x402d          ; @EXIT
```
LDOS loads `/CMD` programs at 5200H and up. LDOS jumps to 5200H, which runs `gsinit`, then `main`, then returns to `LDOS Ready` through `@EXIT` (402DH). The program uses the stack LDOS set up.

```asm
        .area   _HOME
        .area   _CODE
        ...
        .area   _HEAP
```
Listing the areas here fixes their order in memory: code first, then data. SDCC's linker places areas in the order it first sees them.

```asm
gsinit:
        ld      bc, #l__INITIALIZER
        ld      a, b
        or      a, c
        jr      z, gsinit_done
        ld      de, #s__INITIALIZED
        ld      hl, #s__INITIALIZER
        ldir
gsinit_done:
```
Global variables that have starting values (`int x = 5;`) are stored in `_INITIALIZER`, next to the code. This loop copies them to their place in RAM before `main` runs. The linker provides the `l__` (length) and `s__` (start) symbols.

## Makefile

```make
CFLAGS = -mz80 --sdcccall 0 --opt-code-size
LDFLAGS = -mz80 --no-std-crt0 --code-loc 0x5210 --data-loc 0
```
- `--sdcccall 0` uses the stack convention everywhere. `ws.h` forces it on the library functions anyway.
- `--no-std-crt0` uses our `crt0.s` instead of SDCC's own, which assumes a bare machine.
- `--code-loc 0x5210` puts the C code just after crt0's header. `--data-loc 0` tells the linker to put data straight after the code.

```make
chat.cmd: chat.ihx
	python3 $(MKCMD) ihx $< 0x5200 $@
```
SDCC writes Intel HEX. `src/trs/wsdrv/mkcmd.py` turns it into the TRS-80 `/CMD` format. That format is a series of load records (01H, length, address, data) followed by a transfer record (02H, 02H, start address).

## Using the library in your own program

Copy `ws.h`, `ws.c` and `crt0.s`, then write your own `main`:

```c
#include "ws.h"

void main(void)
{
    unsigned char buf[255], op, fl;
    int n;

    if (ws_find() || ws_open(0))
        return;
    while (ws_status(0, 0) == WS_CONNECTING)
        ;
    ws_send(WS_TEXT, "hello", 5);
    for (;;) {
        n = ws_recv(buf, sizeof buf, &op, &fl);
        if (n != WS_NONE) {
            /* handle n bytes */
        }
        /* do other work: WSDRV keeps receiving meanwhile */
    }
}
```

Other Z80 C compilers, such as z88dk, can use the same jump table. Only the wrappers in `ws.c` have to change to match each compiler's calling convention.

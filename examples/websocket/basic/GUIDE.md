# BASIC example guide

This guide walks through the two BASIC programs:

- **WSUSR.BAS** talks to WSDRV through `USR`. It works in any Disk BASIC that keeps the Level II `USR` conventions.
- **WSCMD.BAS** uses the `CMD"WS ..."` statements that WSDRV adds to LDOS 5.3.1 Disk BASIC.

Both are the same small chat program. They connect to the URL set in the TRS-IO web UI and show each message the server sends. Each line you type goes out as a text message, and typing `END` quits. Against an echo server, every line you type comes straight back.

## Before you start

1. At `LDOS Ready`, type `WSDRV`. The driver loads into high memory and prints where it is.
2. In the TRS-IO web UI, set the WebSocket URL, for example `wss://echo.websocket.org`.
3. Start BASIC and `RUN"WSUSR/BAS"` or `RUN"WSCMD/BAS"`.

## How the pieces fit

```
 server ──TLS──> ESP32 ring (64 KB) ──port 31──> WSDRV ring (2 KB) ──> your BASIC program
                       │                            ▲
                       └─ raises "data ready" ──────┘  (LDOS heartbeat task, every 25 ms)
```

Your program never waits for the network. WSDRV's LDOS task copies messages into TRS-80 memory in the background. Asking for a message only copies from that ring into a BASIC string, and the answer is "nothing yet" if the ring is empty.

---

## WSUSR.BAS

### Lines 10–220: the header

These lines are all `REM`s. They hold the setup steps, the list of WSDRV commands and a table of variables. The commands are worth knowing before reading on:

| P%(0) | Command | What goes in | What comes back |
| --- | --- | --- | --- |
| 1 | open | P%(1) = VARPTR(URL$), or 0 for the web UI URL | R = 0 or an error code |
| 2 | status | | R = 0 down, 1 connecting, 2 up |
| 3 | send | P%(1) = VARPTR(TEXT$) | R = 0 or an error code |
| 4 | receive | P%(1) = VARPTR(BUFFER$) | R = length, or -1 if nothing waits; P%(3) = opcode; P%(4) bit 0 = more of this message follows |
| 5 | close | | R = 0 or an error code |

### Lines 230–300: set up memory and variables

```
230 CLEAR 1000
```
This reserves 1000 bytes of string space. Received text and the line you type both live there.

```
260 DIM P%(4)
270 D = 0 : R = 0 : S = 0 : T = 0 : U = 0
280 A = 0 : B = 0 : H = 0
290 L$ = "" : K$ = ""
300 M$ = STRING$(255," ")
```
- `P%(0)`–`P%(4)` is the parameter block passed to WSDRV. It's an integer array, so each element is exactly two bytes at a known place in memory, which the driver can read and write.
- Lines 270–290 create every variable the program will use. This matters. BASIC stores simple variables in a table, with arrays right after it. When the program uses a new variable for the first time, BASIC adds it to the table and moves every array up in memory. Creating them all now means that `P%()` and the string descriptors stay where they are once their addresses have been passed to the driver.
- Line 300 makes `M$` 255 spaces long. Receive writes into `M$` in place, up to its current length, and never makes it longer. A string built by `STRING$` lives in string space, so overwriting it is safe. A string literal typed into the program text would not be: the driver would write over the program itself.

### Lines 400–450: find WSDRV and point USR0 at it

```
410 GOSUB 9000
420 IF D = 0 THEN PRINT "WSDRV IS NOT LOADED" : END
```
The subroutine at 9000 searches memory and sets `D` to the driver's address, or 0 if it can't find it.

```
430 U = D + 15
440 IF U > 32767 THEN U = U - 65536
450 DEFUSR0 = U
```
The driver's `USR` entry point is 15 bytes past its start. `DEFUSR0` only takes a number from -32768 to 32767. Addresses above 32767 are written as negative numbers: 65536 less than the address gives the same 16-bit value.

### Lines 500–520: open the connection

```
510 P%(0) = 1 : P%(1) = 0 : GOSUB 8000
520 IF R <> 0 THEN PRINT "OPEN ERROR"; R : END
```
Command 1 is open. `P%(1) = 0` means "use the URL from the web UI". To use another URL, put it in a string, say `U$`, and set `P%(1) = VARPTR(U$)`. The subroutine at 8000 calls the driver and leaves the result in `R`. A result of 0 means TRS-IO has started connecting. It does not mean the connection is up yet. The error codes are listed in `doc/websocket.md`: for example, 2 means no URL is set and 5 means a connection is already open.

### Lines 600–700: wait for the connection

```
620 P%(0) = 2 : GOSUB 8000 : S = R
630 IF S <> 1 THEN 670
640 PRINT ".";
650 FOR T = 1 TO 200 : NEXT T
660 GOTO 620
```
Command 2 is status. While the state is 1 (connecting), the program prints a dot, waits a moment and asks again. TLS setup on the ESP32 takes from under a second to a few seconds.

```
670 PRINT
680 IF S <> 2 THEN PRINT "CONNECTION FAILED" : END
```
Anything other than 2 (up) means the attempt failed: a wrong URL, no Wi-Fi, or a certificate problem. The TRS-IO web UI status page shows why.

### Lines 1000–1160: the main loop

The loop does two jobs over and over. It shows a received message if there is one, then checks the keyboard. Neither job waits, so the screen stays live while you type.

```
1010 L$ = ""
```
This starts a new empty input line.

```
1030 P%(0) = 4 : P%(1) = VARPTR(M$) : GOSUB 8000
```
Command 4 is receive. `VARPTR(M$)` gives the address of `M$`'s descriptor: its length, then its address in string space. The driver copies up to `LEN(M$)` bytes (255 here) of the next message straight into the string.

```
1040 IF R < 0 THEN 1100
1044 N = INSTR(M$, CHR$(0)) : IF N >= R THEN N = 0
1048 IF N > 0 THEN PRINT LEFT$(M$, N-1); ": ";
1050 PRINT MID$(M$, N+1, R-N);
1060 IF (P%(4) AND 1) = 0 THEN PRINT
```
- `R = -1` means nothing was waiting, so the program skips to the keyboard.
- Otherwise `R` bytes arrived, and `MID$` prints just those.
- A message from a [channel](../../../doc/websocket.md#channels) is the sender's name, a zero byte, the text and another zero byte. `INSTR` finds the first zero byte, and the name in front of it is printed as `NAME: `. If the only zero byte is the last one, or there is none in this message (`M$` can hold an old one further along), `N` becomes 0 and everything is printed as text.
- A message longer than 255 bytes comes in pieces. Every piece except the last has bit 0 of `P%(4)` set. The program ends the screen line only after the last piece, so a long message prints as one block.
- `P%(3)` holds the opcode: 1 for text, 2 for binary. This example prints both as text.

```
1110 K$ = INKEY$
1120 IF K$ = "" THEN 1030
1130 IF K$ = CHR$(13) THEN 1200
1140 PRINT K$;
1150 L$ = L$ + K$
1160 GOTO 1030
```
`INKEY$` returns the key being pressed, or `""` if there isn't one, and never waits. With no key, the loop goes back to receive. ENTER (13) goes to the send code. Any other key is echoed and added to `L$`. Line input is built by hand, because `INPUT` would stop the program until ENTER and nothing received in that time would be shown. WSDRV would still keep receiving in the background, so nothing would be lost either way.

### Lines 1200–1250: send the line

```
1220 IF L$ = "END" THEN 2000
1230 P%(0) = 3 : P%(1) = VARPTR(L$) : GOSUB 8000
1240 IF R <> 0 THEN PRINT "SEND ERROR"; R
1250 GOTO 1010
```
Command 3 sends the string as one text message. TRS-IO copies it into its send queue and answers at once, so `GOSUB 8000` returns quickly however slow the network is. Error 1 means the connection has gone down.

### Lines 2000–2030: close

Command 5 closes the WebSocket. WSDRV stays loaded, so you can run the program again.

### Lines 8000–8020: call WSDRV

```
8010 R = USR0(VARPTR(P%(0)))
```
This is the only line that calls the driver. It passes the address of `P%(0)`. From there the driver reads the command in `P%(0)` and the parameters in `P%(1)` and `P%(2)`. It writes any extra results into `P%(1)`–`P%(4)`, and the main result comes back as the value of `USR0`.

### Lines 9000–9120: find WSDRV

```
9040 H = PEEK(16457) + 256 * PEEK(16458) + 1
```
Locations 16457–16458 (4049H) hold LDOS's HIGH$, the top of memory programs may use. WSDRV lowered HIGH$ when it loaded and put itself just above. `H` is the first byte above HIGH$.

```
9050 FOR A = INT(H / 256) * 256 TO 65280 STEP 256
9060 B = A + 18
9070 IF B > 32767 THEN B = B - 65536
```
WSDRV always starts on a 256-byte page boundary, so the loop tries only those. `B` is the place where its signature would be (offset 18), turned negative above 32767 so that `PEEK` accepts it.

```
9080 IF PEEK(B) <> 87 OR PEEK(B+1) <> 83 THEN 9110
9090 IF PEEK(B+2) <> 68 OR PEEK(B+3) <> 82 THEN 9110
9100 IF PEEK(B+4) = 86 THEN D = A : RETURN
```
87, 83, 68, 82 and 86 are the ASCII codes for `W`, `S`, `D`, `R`, `V`. The check is split over three lines to keep each one short.

---

## WSCMD.BAS

This is the same program, using statements instead of `USR` calls. Only the parts that differ are covered here.

### Lines 10–180: the header

This lists the statements WSDRV adds:

| Statement | Meaning |
| --- | --- |
| `CMD"WS OPEN"` | open the URL from the web UI |
| `CMD"WS OPEN",U$` | open the URL in `U$` |
| `CMD"WS STATUS",S%` | `S%` = 0 down, 1 connecting, 2 up |
| `CMD"WS SEND",M$` | send `M$` as one text message |
| `CMD"WS RECV",M$,L%` | receive into `M$`; `L%` = length or -1 |
| `CMD"WS CLOSE"` | close |

`S%` and `L%` must be integer variables (with `%`), because the driver writes a two-byte integer into them. Any other type gives `?FC ERROR`.

### Lines 190–230: setup

This is the same as WSUSR. `S%` and `L%` are created here too, so they don't move later.

### Lines 300–380: install the statements

```
350 DEFUSR0 = U
380 P%(0) = 0 : R = USR0(VARPTR(P%(0)))
```
`USR` command 0 hooks LDOS BASIC's `CMD` vector at 4173H. After that, every `CMD"..."` goes to WSDRV first. WSDRV handles the ones that start with `WS ` and passes everything else to LDOS, so `CMD"DIR"` and the rest still work. BASIC resets this vector each time it starts, which is why the program installs the hook itself instead of WSDRV doing it at load time.

### Lines 400–480: open and wait

```
410 CMD"WS OPEN"
430 CMD"WS STATUS",S%
440 IF S% = 1 THEN PRINT "."; : GOTO 430
```
This is the same logic as WSUSR's lines 510–680, in three statements. There's no delay loop here because each `CMD` takes a few milliseconds.

### Lines 1000–1240: the main loop

```
1030 CMD"WS RECV",M$,L%
1040 IF L% < 0 THEN 1100
1060 N = INSTR(M$, CHR$(0)) : IF N >= L% THEN N = 0
1070 IF N > 0 THEN PRINT LEFT$(M$, N-1); ": ";
1080 PRINT MID$(M$, N+1, L%-N)
```
This gets the next waiting message (up to `LEN(M$)` bytes) and prints it, with the sender's name first if it came from a channel, as in WSUSR. `CMD"WS RECV"` doesn't return the "more" flag, so a message longer than 255 bytes prints over several lines. Use the `USR` interface if you need the flag. The keyboard and send code works as in WSUSR, with `CMD"WS SEND",L$` in place of command 3.

### Lines 9000–9120: find WSDRV

This is identical to WSUSR.

---

## Things to keep in mind

- **Receive buffers must be real strings in string space.** Build them with `STRING$` or by joining strings, never by assigning a literal.
- **Create variables before passing addresses.** A `VARPTR` value becomes stale as soon as a new simple variable is created. Get it right before the call, as these programs do.
- **Other BASICs.** WSUSR only needs `USR`, `VARPTR` and integer arrays, all of which Level II provides. It should work with any Level II based Disk BASIC on the Model I. WSCMD needs LDOS 5.3.1 Disk BASIC.
- **Binary messages.** Use `USR` commands 6 and 7 with an integer array, one byte per element: `P%(1) = VARPTR(B%(0))`, `P%(2) = count`.

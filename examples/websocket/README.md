# WebSocket from TRS-80 programs (phase 2)

Phase 1 put the WebSocket client in the TRS-IO firmware: the ESP32 keeps the
TLS connection and buffers what arrives. A TRS-80 program still had to poll
port 31 to collect it. Phase 2 adds **WSDRV/CMD**, a small resident driver for
LDOS 5.3.1 on the Model I, which collects messages in the background:

1. A message arrives. The ESP32 buffers it and raises the "data ready" bit
   (bit 5 of the 37E0H interrupt latch on the Model I, active low).
2. LDOS takes its 25 ms heartbeat interrupt and saves the latch in INTIM$
   (404BH), then runs the task slots.
3. WSDRV's task (slot 9, every tick) sees the bit and pulls up to four
   messages over port 31 into a 2 KB ring in high memory.
4. Your program calls WSDRV's `recv` whenever it likes, and gets the message
   from TRS-80 memory without touching port 31.

So a BASIC, C, assembly or Fortran program can be busy for seconds and nothing
is lost unless the 2 KB ring fills (then the driver leaves the rest buffered
on the ESP32, which holds 64 KB and drops new messages beyond that).

## Load the driver

```
WSDRV
```

It moves HIGH$ down by about 3.5 KB, puts itself under it on a page boundary,
adds its task to slot 9 (8 if 9 is taken), and tells TRS-IO where it is.
It prints its address and the `DEFUSR` value for BASIC. Loading it twice is
harmless: the second load finds the first and stops. Build: `make` in
`src/trs/wsdrv` (needs `z80asm` and `python3`).

## Calling the driver

Every language finds WSDRV the same way: look for the text `WSDRV` at offset
18 of each 256-byte page from HIGH$+1 up. The page where it is found is the
driver's base address. The jump table starts there:

| Offset | Entry | In | Out |
| --- | --- | --- | --- |
| +0  | open   | HL = URL (ends in 00H), or 0 for the configured URL | A = 0 or error |
| +3  | send   | A = opcode (1 text, 2 binary), HL = data, BC = length | A = 0 or error |
| +6  | recv   | HL = buffer, B = max (1-255) | A = 0, C = length, D = opcode, E = flags (bit 0: more of this message follows); or A = 0FFH, nothing waiting |
| +9  | status | | A = state (0 down, 1 connecting, 2 up), B = flags (bit 0 data waiting, bit 1 dropped), HL = bytes waiting on the TRS-80 |
| +12 | close  | | A = 0 or error |
| +15 | USR entry for BASIC | | |

The entries keep IX and IY. Error codes are listed in `doc/websocket.md`.

## Examples

Each folder has a GUIDE.md that walks through its example almost line by line: [BASIC](basic/GUIDE.md), [C](c/GUIDE.md), [assembly](asm/GUIDE.md), [FORTRAN-80](fortran/GUIDE.md).

| Language | Files | Interface |
| --- | --- | --- |
| BASIC (any Level II Disk BASIC) | `basic/WSUSR.BAS` | `USR` with a parameter array |
| LDOS 5.3.1 Disk BASIC | `basic/WSCMD.BAS` | `CMD"WS OPEN"`, `CMD"WS SEND",M$` ... |
| C (SDCC) | `c/ws.h`, `c/ws.c`, `c/chat.c` | C functions, `make` builds `CHAT/CMD` |
| Z80 assembly | `asm/wsdemo.asm` | the jump table directly, `make` builds `WSDEMO/CMD` |
| FORTRAN-80 | `fortran/WSF80.MAC`, `fortran/WSTEST.FOR` | `CALL WSOPEN(IST)` ... |

### BASIC with USR

Works with any BASIC that keeps the Level II `USR` conventions. One `USR`
entry takes the address of an integer array; element 0 is the command.

```
DIM P%(4): DEFUSR0=<value WSDRV printed>
P%(0)=1: P%(1)=0: R=USR0(VARPTR(P%(0)))           ' open configured URL
P%(0)=3: P%(1)=VARPTR(L$): R=USR0(VARPTR(P%(0)))  ' send L$
P%(0)=4: P%(1)=VARPTR(M$): R=USR0(VARPTR(P%(0)))  ' receive into M$
```

| P%(0) | Command | Result |
| --- | --- | --- |
| 0 | install `CMD"WS ..."` (LDOS Disk BASIC) | 0 |
| 1 | open, P%(1) = VARPTR(U$) or 0 for the configured URL | status |
| 2 | status, P%(1) = flags, P%(2) = bytes waiting | state |
| 3 | send text, P%(1) = VARPTR(M$) | status |
| 4 | receive into M$ (up to LEN(M$)), P%(1) = VARPTR(M$) | length or -1; P%(3) = opcode, P%(4) = flags |
| 5 | close | status |
| 6 | send binary, P%(1) = VARPTR(B%(0)), P%(2) = count | status |
| 7 | receive into B%(), P%(1) = VARPTR(B%(0)), P%(2) = max | count or -1; P%(3), P%(4) as for 4 |

Receive overwrites M$ in place, so make it long first (`M$=STRING$(255," ")`)
and don't let it be a literal in the program text.

### LDOS Disk BASIC statements

After `USR` command 0, LDOS 5.3.1 Disk BASIC understands:

```
CMD"WS OPEN"            CMD"WS OPEN",U$
CMD"WS SEND",M$
CMD"WS RECV",M$,L%      ' L% = length or -1
CMD"WS STATUS",S%       ' S% = 0 down, 1 connecting, 2 up
CMD"WS CLOSE"
```

Other `CMD"..."` statements go to LDOS as before. Run command 0 again after
reloading BASIC, because BASIC sets its vectors when it starts.

### C

`ws.h` declares `ws_find`, `ws_open`, `ws_send`, `ws_recv`, `ws_status` and
`ws_close`; `ws.c` is the glue, with SDCC inline assembly. `chat.c` is a
terminal that shows what arrives and sends each line you type. `crt0.s` makes
an LDOS /CMD that loads at 5200H. Build with `make` (SDCC 4.x).

### Assembly

`wsdemo.asm` finds the driver, patches its own `CALL` instructions with the
driver's addresses, connects, sends a greeting and prints what comes back
until BREAK. Build with `make` (`z80asm`).

### FORTRAN-80

`WSF80.MAC` is an M80 module with the subroutines below; link it with L80
next to your program. `WSTEST.FOR` sends five messages and prints the
replies (for example against an echo server).

```
CALL WSFIND(IST)                IST = 0 when WSDRV is loaded
CALL WSOPEN(IST)
CALL WSSEND(BUF,N,IST)          BUF is a LOGICAL (byte) array
CALL WSRECV(BUF,MAX,N,IOP,IFL)  N = -1 when nothing waits
CALL WSSTAT(IS)
CALL WSCLOS(IST)
```

```
M80 =WSF80
F80 =WSTEST
L80 WSTEST,WSF80,WSTEST/N/E
```

## Limits and what is not tested yet

* Model I with LDOS 5.3.1 only. Other DOSes need their own way to run the
  task (see the design doc).
* Programs that use port 31 directly (TCP, RetroStore, file access) while
  WSDRV is loaded can collide with its task. Use WSDRV for all WebSocket
  traffic and avoid other TRS-IO modules while a connection is busy.
* None of this has run on hardware or in an emulator yet. The C and assembly
  examples build; the FORTRAN-80 sources were not assembled (M80/F80 are not
  available here), and the F80 argument convention used is the documented one
  from the FORTRAN-80 manual, still to be checked on a real system.

# FORTRAN-80 example guide

There are two files:

| File | What it is |
| --- | --- |
| `WSF80.MAC` | An M80 assembly module with six subroutines that FORTRAN programs `CALL`. |
| `WSTEST.FOR` | A test program. It sends five text messages and prints the replies. Point it at an echo server. |

> **Status:** these sources have not been assembled or compiled yet, because M80, F80 and L80 aren't available in the build environment. The argument-passing rules below are the ones documented for Microsoft FORTRAN-80. Check them on a real system first, together with WSTEST's assignment of a number to a `LOGICAL` element (line 26).

## Building and running

On a disk with Microsoft FORTRAN-80, M80 and L80 (the TRS-80 release runs under TRSDOS/LDOS):

```
M80 =WSF80                       assemble the library   -> WSF80/REL
F80 =WSTEST                      compile the program    -> WSTEST/REL
L80 WSTEST,WSF80,WSTEST/N/E      link both, save WSTEST/CMD, exit
```

Then at `LDOS Ready`: `WSDRV`, then `WSTEST`.

---

## How FORTRAN-80 calls assembly

This is what the whole library is built on:

- **Every argument is passed by address.** For `CALL WSSEND(MSG,24,IST)`, the subroutine receives the address of `MSG(1)`, the address of a constant 24, and the address of `IST`. It reads values through those addresses and stores results the same way.
- **With up to three arguments, the addresses arrive in registers:** the first in HL, the second in DE, the third in BC.
- **With more than three,** HL and DE still hold the first two, but BC points to a list in memory. That list holds the addresses of the third, fourth and later arguments, two bytes each.
- An `INTEGER` is two bytes, low byte first. A `LOGICAL` is one byte, which makes `LOGICAL` arrays FORTRAN-80's natural byte buffers.
- The subroutine may change every register and returns with `RET`.

## The subroutines

| Call | Does |
| --- | --- |
| `CALL WSFIND(IST)` | Looks for WSDRV. `IST` = 0 if it's found, -1 if not. Call it before anything else. |
| `CALL WSOPEN(IST)` | Starts connecting to the web UI URL. `IST` = 0 or an error code. |
| `CALL WSSEND(BUF,N,IST)` | Sends `N` bytes of `BUF` as one text message. |
| `CALL WSRECV(BUF,MAX,N,IOP,IFL)` | Copies up to `MAX` (1–255) bytes of the next message into `BUF`. `N` = count, or -1 if nothing waits. `IOP` = 1 for text, 2 for binary. `IFL` = 1 if more of this message follows. |
| `CALL WSSTAT(IS)` | `IS` = 0 down, 1 connecting, 2 up. |
| `CALL WSCLOS(IST)` | Closes the connection. |

---

## WSF80.MAC walkthrough

### Header

```asm
        .Z80
        ENTRY   WSFIND,WSOPEN,WSSEND,WSRECV,WSSTAT,WSCLOS
HIGHM   EQU     4049H           ; HIGH$
```
`.Z80` switches M80 to Zilog mnemonics (its default is Intel 8080). `ENTRY` makes the six names public, so L80 can connect them to the program's `CALL`s. FORTRAN-80 names have at most six characters, which is why the names are short.

### STA: store a result

```asm
STA:    LD      (HL),A
        INC     HL
        LD      (HL),0
        RET
```
Every subroutine ends by writing a small number into an `INTEGER` argument. STA does that: HL holds the variable's address and A holds the value. The high byte is set to 0. Each subroutine finishes with `JP STA`, so STA's `RET` returns straight to the FORTRAN program.

### DRV: call into WSDRV

```asm
DRV:    PUSH    HL
        LD      HL,(BASE)
        LD      D,0
        ADD     HL,DE
        EX      (SP),HL
        RET
```
WSDRV's address is only known at run time, and is kept in `BASE`. The caller puts the jump-table offset in E (0 open, 3 send, 6 recv, 9 status, 12 close) and does `CALL DRV`. DRV adds the offset to `BASE` and swaps the result onto the stack in place of HL, so HL gets back the value the driver needs. Its `RET` then jumps into WSDRV, and when WSDRV returns, it returns to the code after `CALL DRV`. A, BC and HL go through unchanged.

### WSFIND

```asm
WSFIND: PUSH    HL              ; address of IST
        LD      HL,(HIGHM)
        INC     HL
        LD      L,0
```
This keeps `IST`'s address on the stack for later. Then it finds the first page above HIGH$, where WSDRV loads itself on a 256-byte boundary.

```asm
FPAGE:  PUSH    HL
        LD      DE,18           ; signature offset
        ADD     HL,DE
        LD      DE,SIG
        LD      B,5
FCMP:   LD      A,(DE)
        CP      (HL)
        JR      NZ,FNEXT
        INC     HL
        INC     DE
        DJNZ    FCMP
```
This compares 5 bytes at page + 18 with `'WSDRV'`.

```asm
        POP     HL
        LD      (BASE),HL
        POP     HL
        XOR     A
        JP      STA
```
On a match it saves the page as `BASE`, gets `IST`'s address back, and stores 0.

```asm
FNEXT:  POP     HL
        INC     H
        JR      NZ,FPAGE
        POP     HL
        LD      (HL),0FFH       ; -1
        INC     HL
        LD      (HL),0FFH
        RET
```
Otherwise it tries the next page (H + 1 = 256 bytes on). Once H wraps to 0, every page has been checked, and it stores -1 (FFFFH) in `IST`.

### WSOPEN(IST)

```asm
WSOPEN: PUSH    HL
        LD      HL,0            ; configured URL
        LD      E,0
        CALL    DRV
        POP     HL
        JP      STA
```
This saves `IST`'s address. HL = 0 tells WSDRV to use the URL from the web UI. After calling offset 0, it stores the status from A into `IST`.

### WSSEND(BUF,N,IST)

```asm
WSSEND: PUSH    BC              ; address of IST
        EX      DE,HL           ; HL = address of N, DE = BUF
        LD      C,(HL)
        INC     HL
        LD      B,(HL)          ; BC = N
        EX      DE,HL           ; HL = BUF
        LD      A,1             ; text
        LD      E,3
        CALL    DRV
        POP     HL
        JP      STA
```
There are three arguments, so they arrive in HL (`BUF`), DE (`N`) and BC (`IST`). The code saves `IST`'s address. It swaps HL and DE to read the two bytes of `N` into BC, then swaps back so HL points at the data. A = 1 makes it a text frame. WSDRV's send entry (offset 3) wants exactly A = opcode, HL = data and BC = length. The status goes into `IST`.

### WSRECV(BUF,MAX,N,IOP,IFL)

This one has five arguments, so BC points to a list of the addresses of `N`, `IOP` and `IFL`.

```asm
WSRECV: PUSH    BC              ; list: addresses of N, IOP, IFL
        EX      DE,HL
        LD      B,(HL)          ; B = MAX (low byte)
        EX      DE,HL           ; HL = BUF
        LD      A,B
        OR      A
        JR      NZ,RMAX
        DEC     B               ; MAX = 0 means 255
RMAX:   LD      E,6
        CALL    DRV
```
This saves the list pointer and reads the low byte of `MAX` into B. WSDRV takes 1–255, so a 0 is turned into 255. It calls the recv entry with HL = buffer and B = max.

WSDRV doesn't use the network here. It copies from the 2 KB ring that its LDOS task filled in the background, and returns A = 0FFH if nothing is waiting. Otherwise it returns A = 0, C = count, D = opcode and E = flags.

```asm
        EX      (SP),HL         ; HL = list
        INC     A
        JR      Z,RNONE
```
This swaps the list pointer off the stack into HL. Whatever was in HL goes onto the stack, to be dropped later. `INC A` turns 0FFH into 0, which tests for "nothing".

```asm
        PUSH    DE              ; D = opcode, E = flags
        LD      E,(HL)
        INC     HL
        LD      D,(HL)          ; DE = address of N
        INC     HL
        EX      DE,HL
        LD      (HL),C
        INC     HL
        LD      (HL),0
        EX      DE,HL
```
This parks the opcode and flags, reads the first list entry (the address of `N`) and stores the count there as a 2-byte integer. HL is left pointing at the next list entry.

```asm
        POP     BC              ; B = opcode, C = flags
        LD      E,(HL)
        INC     HL
        LD      D,(HL)          ; DE = address of IOP
        INC     HL
        EX      DE,HL
        LD      (HL),B
        INC     HL
        LD      (HL),0
        EX      DE,HL
```
The same steps store the opcode in `IOP`.

```asm
        LD      E,(HL)
        INC     HL
        LD      D,(HL)          ; DE = address of IFL
        EX      DE,HL
        LD      A,C
        POP     DE
        JP      STA
```
This takes the address of `IFL`, puts the flags in A, drops the leftover stack word with `POP DE`, and lets STA store the flags and return.

```asm
RNONE:  LD      E,(HL)
        INC     HL
        LD      D,(HL)
        EX      DE,HL
        LD      (HL),0FFH       ; N = -1
        INC     HL
        LD      (HL),0FFH
        POP     HL
        RET
```
When nothing is waiting, it only sets `N` = -1, then drops the leftover stack word and returns. `IOP` and `IFL` keep their old values, so test `N` first.

### WSSTAT(IS) and WSCLOS(IST)

```asm
WSSTAT: PUSH    HL
        LD      E,9
        CALL    DRV
        POP     HL
        JP      STA
```
Both work like WSOPEN: call the entry and store A. Status asks TRS-IO over port 31 and returns the state in A. Close is offset 12.

### Data

```asm
SIG:    DB      'WSDRV'
BASE:   DW      0
```
`SIG` is the signature to look for. `BASE` holds the driver address once WSFIND has found it.

---

## WSTEST.FOR walkthrough

```fortran
      LOGICAL MSG(32),BUF(255)
      INTEGER IST,IS,N,IOP,IFL,I,J,K,NSENT
```
`MSG` holds the outgoing text and `BUF` the incoming text, one character per `LOGICAL` byte.

```fortran
      DATA MSG/'H','E','L','L','O',' ','F','R','O','M',' ',
     1 'F','O','R','T','R','A','N','-','8','0',' ','#',' ',
     2 8*' '/
```
This fills `MSG` with `HELLO FROM FORTRAN-80 # ` and pads it to 32 with spaces. `8*' '` means eight spaces. The `1` and `2` in column 6 mark continuation lines.

```fortran
      CALL WSFIND(IST)
      IF (IST .EQ. 0) GOTO 10
      WRITE(1,900)
      STOP
```
This finds the driver, or prints "WSDRV IS NOT LOADED" and stops. Logical unit 1 is the console.

```fortran
10    CALL WSOPEN(IST)
      IF (IST .EQ. 0) GOTO 20
      WRITE(1,901) IST
      STOP
```
This starts connecting, or prints the error code (see `doc/websocket.md`).

```fortran
20    CALL WSSTAT(IS)
      IF (IS .EQ. 1) GOTO 20
      IF (IS .EQ. 2) GOTO 30
      WRITE(1,902)
      STOP
```
This polls the state until it stops being 1 (connecting). A value of 2 means up, and anything else means the attempt failed.

```fortran
30    DO 60 NSENT=1,5
      MSG(24)=NSENT+48
      CALL WSSEND(MSG,24,IST)
      IF (IST .NE. 0) WRITE(1,903) IST
```
The loop runs five times. Position 24 (after the `#`) gets the digit for the round: 48 is the ASCII code for `0`, so 1 becomes `1` and so on. Then the first 24 bytes go out as one text message.

```fortran
      DO 50 K=1,2000
      CALL WSRECV(BUF,255,N,IOP,IFL)
      IF (N .LT. 0) GOTO 50
```
This waits up to 2000 tries for the reply. `WSRECV` only copies from TRS-80 memory, so each try is quick. `N` = -1 means nothing has arrived yet, so the loop tries again.

```fortran
      IF (IOP .EQ. 1) WRITE(1,904) (BUF(J),J=1,N)
      IF (IOP .NE. 1) WRITE(1,905) N
```
For text, this prints the `N` characters using the implied DO list `(BUF(J),J=1,N)` with format `255A1`, one character per item. For binary, it prints the size.

```fortran
      IF (IFL .EQ. 0) GOTO 60
50    CONTINUE
60    CONTINUE
```
When the last piece of the reply has arrived (`IFL` = 0), the program goes on to the next message. A reply longer than 255 bytes keeps the inner loop going until all of it has been printed.

```fortran
      CALL WSCLOS(IST)
      WRITE(1,906)
      STOP
```
This closes the connection, says so, and ends. WSDRV stays loaded.

```fortran
900   FORMAT(' WSDRV IS NOT LOADED')
...
904   FORMAT(' ',255A1)
```
The formats start with a space because FORTRAN uses the first character of each line for carriage control, and a space means "normal new line".

## Using the library in your own program

- Call `WSFIND` once at the start and stop if `IST` isn't 0.
- Make receive buffers `LOGICAL` arrays of at least `MAX` elements.
- Pass `MAX` as 255 or less. `N` tells you how many bytes arrived.
- Call `WSRECV` whenever your program has time. Messages that arrive while you compute are kept by WSDRV (2 KB) and TRS-IO (64 KB). If TRS-IO's buffer fills, new messages are dropped.

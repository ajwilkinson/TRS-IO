# Assembly example guide

`wsdemo.asm` is the simplest possible WSDRV client. It:

1. finds the driver,
2. connects to the URL set in the TRS-IO web UI,
3. sends one greeting,
4. prints every message that comes back until you press BREAK.

It calls WSDRV's jump table directly, so it also shows exactly what the BASIC, C and FORTRAN libraries do underneath.

## Building and running

```
make                  # needs z80asm and python3
```

This produces `wsdemo.cmd`. Copy it to an LDOS disk as `WSDEMO/CMD`, then at `LDOS Ready` type `WSDRV`, then `WSDEMO`.

## The WSDRV calls

| Offset | Entry | In | Out |
| --- | --- | --- | --- |
| +0  | open   | HL = URL ending in 00H, or HL = 0 for the web UI URL | A = 0 or error code |
| +3  | send   | A = opcode (1 text, 2 binary), HL = data, BC = length | A = 0 or error code |
| +6  | recv   | HL = buffer, B = max bytes (1–255) | A = 0FFH if nothing waits; otherwise A = 0, C = length, D = opcode, E = flags (bit 0 = more of this message follows) |
| +9  | status | | A = 0 down, 1 connecting, 2 up; B = flags; HL = bytes waiting on the TRS-80 |
| +12 | close  | | A = 0 or error code |

The entries keep IX and IY. Treat every other register as changed, apart from the ones listed as outputs.

---

## Walkthrough

### Constants

```asm
HIGHM:  equ     0x4049          ; HIGH$
DSPLY:  equ     0x4467          ; @DSPLY: HL = text ending in 0DH
DSP:    equ     0x0033          ; ROM: show the character in A
KBD:    equ     0x002b          ; ROM: A = key pressed or 0
EXIT:   equ     0x402d          ; @EXIT
```
- HIGH$ is LDOS's top-of-free-memory pointer. WSDRV lives just above it.
- `@DSPLY` is the LDOS call that prints a whole message, ending at a carriage return (0DH).
- 0033H and 002BH are Level II ROM routines: print one character, and scan the keyboard once without waiting.
- `@EXIT` returns to `LDOS Ready`.

```asm
W_OPEN:   equ   0
W_SEND:   equ   3
...
W_SIG:    equ   18
```
These are the offsets into the driver: one 3-byte `JP` per entry, then the signature at 18.

```asm
        org     0x5200
```
LDOS programs load at 5200H.

### Finding the driver and patching the calls

```asm
start:
        call    find
        jr      z, found
        ld      hl, m_nodrv
        call    DSPLY
        jp      EXIT
```
The `find` routine (described at the end) returns with the Z flag set and HL = the driver's address, or with Z clear if WSDRV isn't loaded.

```asm
found:
        ld      (c_open + 1), hl
        ld      de, W_SEND
        add     hl, de
        ld      (c_send + 1), hl
        ld      de, W_RECV - W_SEND
        add     hl, de
        ld      (c_recv + 1), hl
        ...
```
This is a classic Z80 trick: self-modifying code. Each call into WSDRV is written in the program as `call 0`, with a label on it (`c_open:`, `c_send:` and so on). A `CALL` instruction is the byte CDH followed by a 2-byte address, so `label + 1` is where that address sits. The code stores the real entry points there. HL starts at the driver's base, which is the open entry. Adding the difference between offsets steps HL to each next entry. Status is called from two places (`c_status` and `c_status2`), so both get patched.

After this, every call goes straight to WSDRV at full speed, with no lookup.

### Opening the connection

```asm
        ld      hl, 0                   ; configured URL
c_open: call    0
        or      a
        jr      z, wait_up
        ld      hl, m_operr
        call    DSPLY
        jp      EXIT
```
HL = 0 means "use the web UI URL". To use your own URL, point HL at a string ending in 00H, for example `url: defb "wss://example.com/chat", 0`. `or a` sets Z when A is 0 (success). TRS-IO has then started connecting in the background.

### Waiting for the link

```asm
wait_up:
        ld      hl, m_conn
        call    DSPLY
wu_loop:
        ld      bc, 0                   ; 65536 loops, about 1 s
wu_delay:
        dec     bc
        ld      a, b
        or      c
        jr      nz, wu_delay
```
This prints "Connecting...", then delays. BC starts at 0, so the first `dec` makes it FFFFH and the loop runs 65536 times. At 1.77 MHz that takes about a second. `ld a,b` / `or c` is the usual way to test a 16-bit register for zero, because `dec bc` doesn't set the flags.

```asm
c_status:
        call    0
        cp      1                       ; connecting
        jr      z, wu_loop
        cp      2                       ; up
        jr      z, is_up
        ld      hl, m_fail
        call    DSPLY
        jp      EXIT
```
This asks for the state. 1 means keep waiting, 2 means connected, and 0 means the attempt failed.

### Sending the greeting

```asm
is_up:
        ld      hl, m_up
        call    DSPLY
        ld      a, 1                    ; text
        ld      hl, greet
        ld      bc, greet_end - greet
c_send: call    0
```
A = 1 sends a text frame. HL points at the bytes and BC holds the count. The assembler works out the length from the two labels around the string. The send returns as soon as TRS-IO has the message in its send queue.

### The receive loop

```asm
main_loop:
        ld      hl, buf
        ld      b, 255
c_recv: call    0
        inc     a
        jr      z, no_msg               ; A was 0FFH: nothing waiting
```
This asks WSDRV for up to 255 bytes into `buf`. This call never touches port 31: it copies from the ring that WSDRV's LDOS task fills every 25 ms. `inc a` turns 0FFH into 0, which is a one-byte test for "nothing waiting".

```asm
        ld      a, d                    ; opcode
        cp      1
        jr      nz, binary
```
D holds the opcode. Text (1) is printed, and anything else is reported as binary.

```asm
        ld      b, c                    ; show the text
        ld      a, b
        or      a
        jr      z, msg_end
        ld      hl, buf
show:   ld      a, (hl)
        push    hl
        push    bc
        push    de
        call    DSP
        pop     de
        pop     bc
        pop     hl
        inc     hl
        djnz    show
        jr      msg_end
```
C is the byte count. It moves into B for `djnz`, the Z80's "decrement B and loop" instruction. A zero-length message is skipped, because `djnz` with B = 0 would loop 256 times. The ROM print routine may change DE, so HL (the position), BC (the count) and DE (E holds the flags) are saved around each call.

```asm
binary: push    de
        ld      hl, m_bin
        call    DSPLY
        pop     de
```
For a binary message, this prints a note instead of the bytes. A real program would process `buf` here.

```asm
msg_end:
        bit     0, e                    ; more of this message follows?
        jr      nz, main_loop
        ld      a, 0x0d
        call    DSP
        jr      main_loop
```
E bit 0 set means this was only part of a longer message, so the program goes straight back for the next part without starting a new line. Once the whole message is shown, it prints a carriage return and loops for the next message.

### When nothing is waiting

```asm
no_msg:
        ld      hl, tick
        inc     (hl)
        jr      nz, keys
c_status2:
        call    0
        cp      2
        jr      nz, lost
keys:   call    KBD
        cp      1                       ; BREAK
        jr      nz, main_loop
        jr      done
```
- `tick` is a byte counter. `inc (hl)` wraps to 0 once every 256 passes, and only then does the program call status to check that the link is still up. Status is a port 31 command, so the program doesn't send it on every pass.
- The keyboard is scanned once. BREAK gives 01H and ends the program. Any other key, or none, goes back to receiving.

```asm
lost:
        ld      hl, m_lost
        call    DSPLY
done:
c_close:
        call    0
        ld      hl, m_bye
        call    DSPLY
        jp      EXIT
```
If the link dropped, this says so. Either way it closes the connection, prints "Closed" and returns to LDOS. WSDRV stays loaded.

### find

```asm
find:
        ld      hl, (HIGHM)
        inc     hl
        ld      l, 0
```
This reads HIGH$, adds 1 and clears the low byte, giving the start of the page where WSDRV would be.

```asm
f_page: push    hl
        ld      de, W_SIG
        add     hl, de
        ld      de, sig
        ld      b, 5
f_cmp:  ld      a, (de)
        cp      (hl)
        jr      nz, f_next
        inc     hl
        inc     de
        djnz    f_cmp
        pop     hl
        xor     a                       ; Z
        ret
```
This compares the 5 bytes at page + 18 with `"WSDRV"`. If they all match, it pops the page address back into HL and returns with Z set. `xor a` both zeroes A and sets Z.

```asm
f_next: pop     hl
        inc     h
        jr      nz, f_page
        inc     h                       ; NZ: wrapped past FFxxH
        ret
```
Otherwise it moves to the next page. Incrementing H adds 256. When H wraps from FFH to 00H, every page has been checked. The extra `inc h` clears the Z flag to mean "not found".

### Data

```asm
sig:    defb    "WSDRV"
greet:  defb    "Hello from a TRS-80 Model I"
greet_end:
m_nodrv: defb   "WSDRV is not loaded", 0x0d
...
tick:   defb    0
buf:    defs    255
```
The messages for `@DSPLY` end in 0DH. `greet` needs no terminator, because its length comes from `greet_end - greet`. `defs 255` reserves the receive buffer.

## Makefile

```make
wsdemo.bin: wsdemo.asm
	z80asm -i $< -o $@

wsdemo.cmd: wsdemo.bin
	python3 $(MKCMD) bin $< 0x5200 0x5200 $@
```
`z80asm` writes a raw binary. `mkcmd.py` wraps it as a `/CMD` file that loads at 5200H and starts at 5200H. The same source assembles with other Z80 assemblers (zmac, or EDTASM-style tools) after small syntax changes: `defb`/`defs` may be `DB`/`DS`, and `0x` numbers may need the `H` suffix.

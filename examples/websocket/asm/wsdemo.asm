; WSDEMO/CMD: WebSocket from Z80 assembly, using WSDRV under LDOS 5.3.1
; (Model I). Load WSDRV/CMD first and set the URL in the TRS-IO web UI.
;
; Opens the configured URL, sends a greeting, then shows every message the
; server sends until you press BREAK. While this program waits for a key the
; LDOS task inside WSDRV keeps pulling messages from TRS-IO into its ring,
; so the program only reads from WSDRV when it has time to.
;
; Build: z80asm -i wsdemo.asm -o wsdemo.bin, then mkcmd.py (see Makefile).

HIGHM:  equ     0x4049          ; HIGH$
DSPLY:  equ     0x4467          ; @DSPLY: HL = text ending in 0DH
DSP:    equ     0x0033          ; ROM: show the character in A
KBD:    equ     0x002b          ; ROM: A = key pressed or 0
EXIT:   equ     0x402d          ; @EXIT

; WSDRV jump table offsets (src/trs/wsdrv/resident.asm)
W_OPEN:   equ   0
W_SEND:   equ   3
W_RECV:   equ   6
W_STATUS: equ   9
W_CLOSE:  equ   12
W_SIG:    equ   18

        org     0x5200

start:
        call    find
        jr      z, found
        ld      hl, m_nodrv
        call    DSPLY
        jp      EXIT
found:
        ; Patch the CALL targets below with the driver's address, so the
        ; rest of the program calls WSDRV directly.
        ld      (c_open + 1), hl
        ld      de, W_SEND
        add     hl, de
        ld      (c_send + 1), hl
        ld      de, W_RECV - W_SEND
        add     hl, de
        ld      (c_recv + 1), hl
        ld      de, W_STATUS - W_RECV
        add     hl, de
        ld      (c_status + 1), hl
        ld      (c_status2 + 1), hl
        ld      de, W_CLOSE - W_STATUS
        add     hl, de
        ld      (c_close + 1), hl

        ld      hl, 0                   ; configured URL
c_open: call    0
        or      a
        jr      z, wait_up
        ld      hl, m_operr
        call    DSPLY
        jp      EXIT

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
c_status:
        call    0
        cp      1                       ; connecting
        jr      z, wu_loop
        cp      2                       ; up
        jr      z, is_up
        ld      hl, m_fail
        call    DSPLY
        jp      EXIT

is_up:
        ld      hl, m_up
        call    DSPLY
        ld      a, 1                    ; text
        ld      hl, greet
        ld      bc, greet_end - greet
c_send: call    0

main_loop:
        ld      hl, buf
        ld      b, 255
c_recv: call    0
        inc     a
        jr      z, no_msg               ; A was 0FFH: nothing waiting
        ld      a, d                    ; opcode
        cp      1
        jr      nz, binary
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
binary: push    de
        ld      hl, m_bin
        call    DSPLY
        pop     de
msg_end:
        bit     0, e                    ; more of this message follows?
        jr      nz, main_loop
        ld      a, 0x0d
        call    DSP
        jr      main_loop

no_msg:
        ld      hl, tick                ; ask TRS-IO about the link only
        inc     (hl)                    ; every 256th idle pass, because
        jr      nz, keys                ; status is a port 31 command
c_status2:
        call    0
        cp      2
        jr      nz, lost
keys:   call    KBD
        cp      1                       ; BREAK
        jr      nz, main_loop
        jr      done
lost:
        ld      hl, m_lost
        call    DSPLY
done:
c_close:
        call    0
        ld      hl, m_bye
        call    DSPLY
        jp      EXIT

; Finds WSDRV: "WSDRV" at +18 on a page above HIGH$.
; Out: Z and HL = driver address, or NZ.
find:
        ld      hl, (HIGHM)
        inc     hl
        ld      l, 0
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
f_next: pop     hl
        inc     h
        jr      nz, f_page
        inc     h                       ; NZ: wrapped past FFxxH
        ret

sig:    defb    "WSDRV"
greet:  defb    "Hello from a TRS-80 Model I"
greet_end:
m_nodrv: defb   "WSDRV is not loaded", 0x0d
m_operr: defb   "Open failed", 0x0d
m_conn: defb    "Connecting...", 0x0d
m_fail: defb    "Connection failed", 0x0d
m_up:   defb    "Connected. BREAK quits.", 0x0d
m_bin:  defb    "[binary message]", 0x0d
m_lost: defb    "Connection lost", 0x0d
m_bye:  defb    "Closed", 0x0d
tick:   defb    0
buf:    defs    255

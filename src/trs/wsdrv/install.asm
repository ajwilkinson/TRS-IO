; WSDRV/CMD installer for LDOS 5.3.1 (Model I).
;
; 1. Asks TRS-IO whether a driver is already registered (and checks it).
; 2. Picks LDOS task slot 9, or 8 if 9 is taken.
; 3. Copies the resident part below HIGH$ on a page boundary, relocates it
;    and lowers HIGH$.
; 4. Adds the task, registers the jump table with TRS-IO and turns on
;    "data waiting" notification.

include "consts.inc"

        org     0x5200

entry:
        ; Already loaded?
        ld      a, MODID
        out     (PORT), a
        ld      a, C_GETDRV
        out     (PORT), a
        call    wait_reply
        jp      nz, no_trsio
        in      a, (PORT)
        ld      l, a
        in      a, (PORT)
        ld      h, a
        ld      a, h
        or      l
        jr      z, fresh
        ld      de, OFF_SIG
        add     hl, de
        ld      de, sigtxt
        ld      b, 5
chk_sig:
        ld      a, (de)
        cp      (hl)
        jr      nz, fresh
        inc     hl
        inc     de
        djnz    chk_sig
        ld      hl, msg_loaded
        call    DSPLY
        jp      EXIT

fresh:
        ; Free task slot: 9, else 8
        ld      a, 9
        ld      hl, (TCBTAB + 2 * 9)
        ld      de, EMPTYTCB
        or      a
        sbc     hl, de
        jr      z, got_slot
        ld      hl, (TCBTAB + 2 * 8)
        or      a
        sbc     hl, de
        jp      nz, no_slot
        ld      a, 8
        jr      got_slot2
got_slot:
        ld      a, 9
got_slot2:
        ld      (slot), a

        ; Destination: page-aligned, ending at or below HIGH$
        ld      hl, (HIGHM)
        ld      de, RES_SIZE - 1
        or      a
        sbc     hl, de
        jp      c, no_mem
        ld      l, 0
        ld      a, h
        cp      0x60                    ; leave room for programs
        jp      c, no_mem
        ld      (dest), hl
        dec     hl
        ld      (HIGHM), hl             ; new HIGH$

        ; Copy and relocate
        ld      de, (dest)
        ld      hl, image
        ld      bc, IMAGE_LEN
        ldir
        ld      ix, reltab
        ld      bc, RELCOUNT
reloc:
        ld      a, b
        or      c
        jr      z, reloc_done
        ld      e, (ix + 0)
        ld      d, (ix + 1)
        ld      hl, (dest)
        add     hl, de
        ld      a, (dest + 1)
        add     a, (hl)
        ld      (hl), a
        inc     ix
        inc     ix
        dec     bc
        jr      reloc
reloc_done:

        ; Add the task
        ld      hl, (dest)
        ld      de, OFF_TCB
        add     hl, de
        ex      de, hl
        ld      a, (slot)
        call    ADTSK

        ; Register with TRS-IO and enable notification
        ld      a, MODID
        out     (PORT), a
        ld      a, C_SETDRV
        out     (PORT), a
        ld      a, (dest)
        out     (PORT), a
        ld      a, (dest + 1)
        out     (PORT), a
        call    wait_reply
        ld      a, MODID
        out     (PORT), a
        ld      a, C_SETIRQ
        out     (PORT), a
        ld      a, 1
        out     (PORT), a
        call    wait_reply

        ; Report
        ld      hl, (dest)
        ld      de, msg_at
        call    hex4
        ld      hl, (dest)
        ld      de, OFF_USR
        add     hl, de
        ld      de, msg_usr
        call    hex4
        ld      a, (slot)
        add     a, '0'
        ld      (msg_slot), a
        ld      hl, msg_ok
        call    DSPLY
        jp      EXIT

no_trsio:
        ld      hl, msg_notrsio
        call    DSPLY
        jp      EXIT
no_slot:
        ld      hl, msg_noslot
        call    DSPLY
        jp      EXIT
no_mem:
        ld      hl, msg_nomem
        call    DSPLY
        jp      EXIT

; Waits for the first reply byte. Z if 0.
wait_reply:
        ld      bc, 0
wr_loop:
        in      a, (PORT)
        cp      0xff
        jr      nz, wr_got
        dec     bc
        ld      a, b
        or      c
        jr      nz, wr_loop
        ld      a, 0xff
wr_got:
        or      a
        ret

; Writes HL as four hex digits at DE.
hex4:
        ld      a, h
        call    hex2
        ld      a, l
hex2:
        push    af
        rrca
        rrca
        rrca
        rrca
        call    hex1
        pop     af
hex1:
        and     0x0f
        add     a, '0'
        cp      '9' + 1
        jr      c, hex_put
        add     a, 7
hex_put:
        ld      (de), a
        inc     de
        ret

slot:   defb    0
dest:   defw    0
sigtxt: defb    "WSDRV"

msg_ok:
        defb    "WSDRV loaded at "
msg_at: defb    "XXXX, task slot "
msg_slot:
        defb    "X.", 0x0a
        defb    "BASIC: DEFUSR0=&H"
msg_usr:
        defb    "XXXX", 0x0d
msg_loaded:
        defb    "WSDRV is already loaded.", 0x0d
msg_notrsio:
        defb    "TRS-IO WebSocket firmware not found.", 0x0d
msg_noslot:
        defb    "No free LDOS task slot (8 or 9).", 0x0d
msg_nomem:
        defb    "Not enough memory below HIGH$.", 0x0d

include "reloc.inc"

image:
        incbin  "res0.bin"



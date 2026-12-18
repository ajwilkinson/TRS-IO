; WSDRV resident part.
;
; Assembled twice (res0.asm at 0x0000, res1.asm at 0x0100). mkreloc.py
; compares the two images to find the bytes that hold the high byte of an
; address inside this module; the installer adds the load page to those.
; The installer always loads this on a 256-byte boundary.
;
; Port 31 protocol: doc/websocket.md. A reply is read by polling port 31
; until it returns something other than 0FFH: while the ESP is still working
; on a command, TRS-IO returns 0FFH without consuming anything, and every
; WebSocket reply starts with 00H (OK) or 01H (error).
;
; Concurrency: the LDOS task (every 25 ms tick, interrupts off) and the API
; (called by programs, interrupts on) share port 31. The API sets 'lock'
; around each port 31 transaction. If the task finds the lock taken it sets
; 'rxwait' and the API drains when it releases the lock.

start:
        jp      ws_open         ; +0   HL = URL (NUL-terminated) or 0 for the
                                ;      configured URL. Out: A = 0 or error.
        jp      ws_send         ; +3   A = opcode (1 text, 2 binary),
                                ;      HL = data, BC = length. Out: A.
        jp      ws_recv         ; +6   HL = buffer, B = max (1-255).
                                ;      Out: A = 0, C = length, D = opcode,
                                ;      E = flags (bit 0: more of this
                                ;      message follows) or A = 0FFH (none).
        jp      ws_status       ; +9   Out: A = state (0 down, 1 connecting,
                                ;      2 up), B = flags (bit 0 data
                                ;      waiting, bit 1 dropped), HL = bytes
                                ;      buffered on the TRS-80.
        jp      ws_close        ; +12  Out: A.
        jp      usr_entry       ; +15  BASIC USR entry (see usr_entry)
sig:    defb    "WSDRV", 1      ; +18  signature, API version
tcb:    defw    task            ; +24  LDOS task block
orig_cmd:
        jp      0               ; +26  original CMD vector, set by USR 0

lock:   defb    0
rxwait: defb    0
selfdone:
        defb    0               ; the ready bit may be from our own command
head:   defw    0               ; ring read offset
tail:   defw    0               ; ring write offset
cur_left:
        defb    0               ; bytes left in the record being read
cur_op: defb    0
cur_more:
        defb    0

;------------------------------------------------------------------------
; Port 31 helpers

; A = command. Sends the module ID and the command.
out_cmd:
        push    af
        ld      a, MODID
        out     (PORT), a
        pop     af
        out     (PORT), a
        ret

; Waits for the first reply byte. Out: A = byte, Z if it is 0 (OK).
; Gives up after 65536 tries with A = 0FFH, NZ.
wait_reply:
        push    bc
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
        or      a
        pop     bc
        ret
wr_got:
        or      a
        pop     bc
        ret

;------------------------------------------------------------------------
; Receive ring. Records are [opcode | more << 7][length][data].

; Out: HL = bytes in the ring. Clobbers DE.
ring_used:
        ld      hl, (tail)
        ld      de, (head)
        or      a
        sbc     hl, de
        ld      a, h
        and     RMASKH
        ld      h, a
        ret

; A = byte to append. Clobbers A, DE, HL.
ring_put:
        ld      hl, (tail)
        push    hl
        ld      de, ring
        add     hl, de
        ld      (hl), a
        pop     hl
        inc     hl
        ld      a, h
        and     RMASKH
        ld      h, a
        ld      (tail), hl
        ret

; Out: A = next byte. Clobbers DE, HL.
ring_get:
        ld      hl, (head)
        push    hl
        ld      de, ring
        add     hl, de
        ld      a, (hl)
        pop     hl
        inc     hl
        push    af
        ld      a, h
        and     RMASKH
        ld      h, a
        ld      (head), hl
        pop     af
        ret

;------------------------------------------------------------------------
; Fetch up to 255 bytes from the ESP into the ring.
; Out: Z if a record was stored, NZ if nothing was waiting, the ring was
; full or the ESP reported an error. Clobbers everything but IX, IY.
recv_one:
        call    ring_used
        ld      de, RINGSZ - 1 - 257
        or      a
        sbc     hl, de
        jr      z, ro_room
        jr      nc, ro_nothing          ; less than 257 bytes free
ro_room:
        ld      a, C_RECV
        call    out_cmd
        ld      a, 255
        out     (PORT), a
        xor     a
        out     (PORT), a
        call    wait_reply
        jr      nz, ro_error
        in      a, (PORT)               ; opcode, 0FFH = nothing waiting
        ld      c, a
        in      a, (PORT)               ; flags
        and     1
        rrca
        or      c
        ld      d, a                    ; record header
        in      a, (PORT)               ; length, low byte
        ld      b, a
        in      a, (PORT)               ; length, high byte (always 0)
        ld      a, c
        cp      0xff
        jr      z, ro_nothing
        ld      a, d
        call    ring_put
        ld      a, b
        call    ring_put
        ld      a, b
        or      a
        jr      z, ro_stored
ro_data:
        in      a, (PORT)
        call    ring_put
        djnz    ro_data
ro_stored:
        xor     a                       ; Z
        ret
ro_error:
        cp      1
        jr      nz, ro_nothing          ; timeout
        in      a, (PORT)               ; error code
ro_nothing:
        or      1                       ; NZ
        ret

; Up to four fetches. Clobbers everything but IX, IY.
drain:
        ld      b, 4
dr_loop:
        push    bc
        call    recv_one
        pop     bc
        ret     nz
        djnz    dr_loop
        ret

;------------------------------------------------------------------------
; LDOS task, every tick (task slot 8 or 9).
task:
        push    af
        push    bc
        push    de
        push    hl
        ld      a, (lock)
        or      a
        jr      nz, tk_defer
        ld      a, (rxwait)
        or      a
        jr      nz, tk_drain
        ld      a, (INTIM)              ; 37E0H as read by the LDOS ISR
        bit     5, a                    ; 0 = TRS-IO has signalled
        jr      nz, tk_done
        ; Every completed port 31 command also leaves the ready bit set.
        ; Skip one tick after our own commands; a real notification is
        ; still there on the next tick because nothing touched port 31.
        ld      a, (selfdone)
        or      a
        jr      z, tk_drain
        xor     a
        ld      (selfdone), a
        jr      tk_done
tk_drain:
        xor     a
        ld      (rxwait), a
        inc     a
        ld      (lock), a
        ld      (selfdone), a
        call    drain
        xor     a
        ld      (lock), a
        jr      tk_done
tk_defer:
        ld      a, 1
        ld      (rxwait), a
tk_done:
        pop     hl
        pop     de
        pop     bc
        pop     af
        ret

;------------------------------------------------------------------------
; Lock handling for the API.

lock_take:
        push    af
        ld      a, 1
        ld      (lock), a
        pop     af
        ret

; Releases the lock, then drains if the task was locked out meanwhile.
; Preserves AF, BC, DE, HL.
lock_release:
        push    af
        push    bc
        push    de
        push    hl
        ld      a, 1
        ld      (selfdone), a
        xor     a
        ld      (lock), a
        ld      a, (rxwait)
        or      a
        jr      z, lr_done
        xor     a
        ld      (rxwait), a
        inc     a
        ld      (lock), a
        call    drain
        xor     a
        ld      (lock), a
lr_done:
        pop     hl
        pop     de
        pop     bc
        pop     af
        ret

; Reads the reply status. Out: A = 0, or the error code, or 0FFH on
; timeout. Then releases the lock.
finish_status:
        call    wait_reply
        jr      z, fs_ok
        cp      1
        jr      nz, fs_ret
        in      a, (PORT)
        jr      fs_ret
fs_ok:
        xor     a
fs_ret:
        jp      lock_release

;------------------------------------------------------------------------
; API

ws_open:
        call    lock_take
        ld      a, C_CONNECT
        call    out_cmd
        ld      a, h
        or      l
        jr      z, wo_end
wo_loop:
        ld      a, (hl)
        or      a
        jr      z, wo_end
        out     (PORT), a
        inc     hl
        jr      wo_loop
wo_end:
        xor     a
        out     (PORT), a
        jr      finish_status

; HL = URL, B = length (0 = configured URL).
open_n:
        call    lock_take
        ld      a, C_CONNECT
        call    out_cmd
        ld      a, b
        or      a
        jr      z, wo_end
on_loop:
        ld      a, (hl)
        out     (PORT), a
        inc     hl
        djnz    on_loop
        jr      wo_end

ws_send:
        ld      e, 1
; A = opcode, HL = data, BC = length, E = step between bytes (1 or 2).
send_core:
        call    lock_take
        push    af
        ld      a, C_SEND
        call    out_cmd
        pop     af
        out     (PORT), a               ; opcode
        ld      a, c
        out     (PORT), a               ; length, 4 bytes
        ld      a, b
        out     (PORT), a
        xor     a
        out     (PORT), a
        out     (PORT), a
        ld      d, 0
sd_loop:
        ld      a, b
        or      c
        jr      z, sd_end
        ld      a, (hl)
        out     (PORT), a
        add     hl, de
        dec     bc
        jr      sd_loop
sd_end:
        call    wait_reply
        jr      nz, sd_error
        in      a, (PORT)               ; bytes accepted, 4 bytes
        in      a, (PORT)
        in      a, (PORT)
        in      a, (PORT)
        xor     a
        jp      lock_release
sd_error:
        cp      1
        jr      nz, sd_ret
        in      a, (PORT)
sd_ret:
        jp      lock_release

ws_recv:
        call    lock_take
        push    hl                      ; buffer
        ld      a, (cur_left)
        or      a
        jr      nz, rv_have
        call    ring_used
        ld      a, h
        or      l
        jr      z, rv_none
        call    ring_get                ; header
        ld      c, a
        and     0x7f
        ld      (cur_op), a
        ld      a, c
        rlca
        and     1
        ld      (cur_more), a
        call    ring_get                ; length
        ld      (cur_left), a
        or      a
        jr      nz, rv_have
        pop     hl                      ; empty message
        ld      c, 0
        jr      rv_flags
rv_have:
        ld      a, (cur_left)
        cp      b
        jr      c, rv_n                 ; fewer left than max
        ld      a, b
rv_n:
        ld      c, a                    ; C = bytes to copy
        ld      a, (cur_left)
        sub     c
        ld      (cur_left), a
        pop     hl
        ld      a, c
        or      a
        jr      z, rv_flags
        ld      b, c
rv_copy:
        push    hl
        call    ring_get
        pop     hl
        ld      (hl), a
        inc     hl
        djnz    rv_copy
rv_flags:
        ld      e, 0
        ld      a, (cur_left)
        or      a
        jr      z, rv_f2
        ld      e, 1
rv_f2:
        ld      a, (cur_left)
        or      a
        jr      nz, rv_f3
        ld      a, (cur_more)           ; ESP split the frame
        or      e
        ld      e, a
rv_f3:
        ld      a, (cur_op)
        ld      d, a
        xor     a
        jp      lock_release
rv_none:
        pop     hl
        ld      a, 0xff
        jp      lock_release

ws_status:
        call    lock_take
        ld      a, C_STATUS
        call    out_cmd
        call    wait_reply
        jr      nz, st_error
        in      a, (PORT)               ; state
        ld      c, a
        in      a, (PORT)               ; flags
        ld      b, a
        in      a, (PORT)               ; messages queued, 2 bytes
        in      a, (PORT)
        in      a, (PORT)               ; bytes queued, 4 bytes
        in      a, (PORT)
        in      a, (PORT)
        in      a, (PORT)
        call    ring_used
        ld      a, h
        or      l
        jr      z, st_ok
        set     0, b
st_ok:
        ld      a, c
        jp      lock_release
st_error:
        cp      1
        jr      nz, st_down
        in      a, (PORT)
st_down:
        xor     a
        ld      b, a
        ld      h, a
        ld      l, a
        jp      lock_release

ws_close:
        call    lock_take
        ld      a, C_CLOSE
        call    out_cmd
        jp      finish_status

;------------------------------------------------------------------------
; BASIC USR interface, works in any Level II based BASIC.
;
;   DIM P%(4): P%(0) = command, R = USR0(VARPTR(P%(0)))
;
;   0  install CMD"WS ..." in LDOS Disk BASIC          R = 0
;   1  open, P%(1) = VARPTR(U$) or 0 for configured URL R = status
;   2  status: P%(1) = flags, P%(2) = bytes buffered     R = state
;   3  send text, P%(1) = VARPTR(M$)                    R = status
;   4  receive into M$ (up to LEN(M$)), P%(1) = VARPTR(M$)
;      R = length or -1, P%(3) = opcode, P%(4) = flags
;   5  close                                            R = status
;   6  send binary, P%(1) = VARPTR(B%(0)), P%(2) = count
;      (low byte of each element)                       R = status
;   7  receive into B%(), P%(1) = VARPTR(B%(0)), P%(2) = max
;      (one byte per element)    R = count or -1, P%(3), P%(4) as 4
;
; Status: 0 OK, otherwise the error code from doc/websocket.md, 255 when
; TRS-IO does not answer.

usr_entry:
        call    ROM_GETARG              ; HL = VARPTR(P%(0))
        push    ix
        push    hl
        pop     ix
        ld      a, (ix + 0)
        or      a
        jr      z, u_install
        dec     a
        jr      z, u_open
        dec     a
        jr      z, u_status
        dec     a
        jr      z, u_send
        dec     a
        jp      z, u_recv
        dec     a
        jr      z, u_close
        dec     a
        jr      z, u_sendbin
        dec     a
        jp      z, u_recvarr
        ld      a, 0xff
u_ret_a:
        ld      l, a
        ld      h, 0
u_ret:
        pop     ix
        jp      ROM_RETINT

u_install:
        call    install_cmd
        xor     a
        jr      u_ret_a

u_open:
        ld      l, (ix + 2)
        ld      h, (ix + 3)
        ld      a, h
        or      l
        jr      z, u_open_cfg
        ld      b, (hl)                 ; string length
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        call    open_n
        jr      u_ret_a
u_open_cfg:
        call    ws_open
        jr      u_ret_a

u_status:
        call    ws_status
        ld      (ix + 2), b
        ld      (ix + 3), 0
        ld      (ix + 4), l
        ld      (ix + 5), h
        jr      u_ret_a

u_send:
        call    str_desc                ; HL = data, BC = length
        ld      a, 1
        call    ws_send
        jr      u_ret_a

u_close:
        call    ws_close
        jr      u_ret_a

u_sendbin:
        ld      l, (ix + 2)
        ld      h, (ix + 3)
        ld      c, (ix + 4)
        ld      b, (ix + 5)
        ld      a, 2
        ld      e, 2
        call    send_core
        jr      u_ret_a

u_recv:
        call    str_desc                ; HL = data, BC = LEN(M$)
        ld      a, c
        or      a
        jr      z, u_none
        ld      b, c
        call    ws_recv
        or      a
        jr      nz, u_none
u_recv_ok:
        ld      (ix + 6), d
        ld      (ix + 7), 0
        ld      (ix + 8), e
        ld      (ix + 9), 0
        ld      l, c
        ld      h, 0
        jr      u_ret
u_none:
        ld      hl, 0xffff
        jp      u_ret

u_recvarr:
        ld      a, (ix + 4)             ; max elements
        ld      b, a
        ld      a, (ix + 5)
        or      a
        jr      z, ua_max
        ld      b, 255
ua_max:
        ld      a, b
        or      a
        jr      z, u_none
        ld      hl, tmpbuf
        call    ws_recv
        or      a
        jr      nz, u_none
        push    bc
        push    de
        ld      l, (ix + 2)             ; VARPTR(B%(0))
        ld      h, (ix + 3)
        ld      de, tmpbuf
        ld      a, c
        or      a
        jr      z, ua_done
        ld      b, c
ua_copy:
        ld      a, (de)
        ld      (hl), a
        inc     hl
        ld      (hl), 0
        inc     hl
        inc     de
        djnz    ua_copy
ua_done:
        pop     de
        pop     bc
        jr      u_recv_ok

; P%(1) = VARPTR(string). Out: HL = string data, BC = length.
str_desc:
        ld      l, (ix + 2)
        ld      h, (ix + 3)
        ld      c, (hl)
        ld      b, 0
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        ret

;------------------------------------------------------------------------
; CMD"WS ..." statements for LDOS Disk BASIC. BASIC/CMD sets its vectors
; when it starts, so programs install this with USR command 0.
;
;   CMD"WS OPEN"               CMD"WS OPEN",U$
;   CMD"WS SEND",M$            CMD"WS RECV",M$,L%
;   CMD"WS STATUS",S%          CMD"WS CLOSE"
;
; RECV fills M$ (up to its current length) and sets L% to the length, or -1
; when nothing is waiting. A failed OPEN, SEND or CLOSE raises ?FC ERROR.

install_cmd:
        ld      hl, (CMDVEC + 1)
        ld      de, cmd_hook
        or      a
        sbc     hl, de
        ret     z                       ; already installed
        add     hl, de
        ld      (orig_cmd + 1), hl
        ld      (CMDVEC + 1), de
        ret

cmd_hook:
        push    hl
        push    af
        ld      a, (hl)
        cp      0x22                    ; "
        jr      nz, ch_pass
        inc     hl
        ld      a, (hl)
        cp      'W'
        jr      nz, ch_pass
        inc     hl
        ld      a, (hl)
        cp      'S'
        jr      nz, ch_pass
        inc     hl
        ld      a, (hl)
        cp      ' '
        jr      z, ch_ours
ch_pass:
        pop     af
        pop     hl
        jp      orig_cmd

ch_ours:
        pop     af
        pop     de                      ; drop the saved text pointer
ch_skip:
        inc     hl
        ld      a, (hl)
        cp      ' '
        jr      z, ch_skip
        ld      d, a                    ; first two letters of the word
        inc     hl
        ld      e, (hl)
ch_quote:
        ld      a, (hl)
        or      a
        jp      z, ROM_SNERR
        cp      0x22
        jr      z, ch_end
        inc     hl
        jr      ch_quote
ch_end:
        rst     0x10                    ; A = next character
        push    hl
        ld      hl, 'O' * 256 + 'P'
        call    ch_is
        jr      z, cw_open
        ld      hl, 'S' * 256 + 'E'
        call    ch_is
        jr      z, cw_send
        ld      hl, 'R' * 256 + 'E'
        call    ch_is
        jr      z, cw_recv
        ld      hl, 'S' * 256 + 'T'
        call    ch_is
        jr      z, cw_status
        ld      hl, 'C' * 256 + 'L'
        call    ch_is
        jr      z, cw_close
        pop     hl
        jp      ROM_SNERR

; Z if DE = HL.
ch_is:
        push    de
        or      a
        sbc     hl, de
        pop     de
        ret

cw_open:
        pop     hl
        ld      a, (hl)
        cp      ','
        jr      nz, co_cfg
        rst     0x08
        defb    ','
        call    ROM_FINDVAR             ; DE = string descriptor
        push    hl
        ex      de, hl
        ld      b, (hl)
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        call    open_n
        pop     hl
        jr      cw_check
co_cfg:
        push    hl
        ld      hl, 0
        call    ws_open
        pop     hl
cw_check:
        or      a
        jp      nz, ROM_FCERR
cw_done:
        dec     hl
        rst     0x10
        ret

cw_close:
        pop     hl
        push    hl
        call    ws_close
        pop     hl
        jr      cw_check

cw_send:
        pop     hl
        rst     0x08
        defb    ','
        call    ROM_FINDVAR
        push    hl
        ex      de, hl
        ld      c, (hl)
        ld      b, 0
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        ld      a, 1
        call    ws_send
        pop     hl
        jr      cw_check

cw_status:
        pop     hl
        rst     0x08
        defb    ','
        call    ROM_FINDVAR             ; DE = S%
        push    hl
        push    de
        call    ws_status
        pop     de
        ld      l, a
        ld      h, 0
        call    store_int
        pop     hl
        jr      cw_done

cw_recv:
        pop     hl
        rst     0x08
        defb    ','
        call    ROM_FINDVAR             ; DE = M$ descriptor
        push    de
        rst     0x08
        defb    ','
        call    ROM_FINDVAR             ; DE = L%
        ex      (sp), hl                ; HL = M$ descriptor, text on stack
        push    de
        ld      b, (hl)                 ; LEN(M$)
        inc     hl
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a
        ld      a, b
        or      a
        jr      z, cr_none
        call    ws_recv
        or      a
        jr      nz, cr_none
        ld      l, c
        ld      h, 0
        jr      cr_store
cr_none:
        ld      hl, 0xffff
cr_store:
        pop     de                      ; L%
        call    store_int
        pop     hl
        jr      cw_done

; Stores HL in the integer variable at DE. Other types: ?FC ERROR.
store_int:
        ld      a, (VALTYP)
        cp      2
        jp      nz, ROM_FCERR
        ex      de, hl
        ld      (hl), e
        inc     hl
        ld      (hl), d
        ret

image_end:

ring:   equ     image_end
tmpbuf: equ     ring + RINGSZ
res_end: equ    tmpbuf + TMPSZ

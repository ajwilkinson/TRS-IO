/*
 * ws.c: calls into WSDRV's jump table (see src/trs/wsdrv/resident.asm).
 * The wrappers are naked and read their arguments off the stack, so they
 * rely on SDCC's sdcccall(0) convention, which every parameter here being
 * 16 bits wide keeps simple: first argument at SP+2, second at SP+4, ...
 */
#include "ws.h"

unsigned int ws_base;   /* load address of WSDRV, set by ws_find() */

int ws_find(void) WSCALL
{
    unsigned int a = (*(unsigned int *)0x4049 + 1) & 0xff00;  /* HIGH$+1 */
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
}

/* Jumps to ws_base + DE, keeping A, BC and HL. The driver returns to the
 * caller of ws_jump. */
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

unsigned int ws_open(const char *url) __naked WSCALL
{
    (void)url;
    __asm
        ld      hl, #2
        add     hl, sp
        ld      a, (hl)
        inc     hl
        ld      h, (hl)
        ld      l, a                ; HL = url or 0
        ld      de, #0              ; open
        call    _ws_jump
        ld      l, a
        ld      h, #0
        ret
    __endasm;
}

unsigned int ws_send(unsigned int op, const void *data, unsigned int len)
    __naked WSCALL
{
    (void)op; (void)data; (void)len;
    __asm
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
        ld      l, a
        ld      h, #0
        ret
    __endasm;
}

int ws_recv(void *buf, unsigned int max, unsigned char *op,
            unsigned char *flags) __naked WSCALL
{
    (void)buf; (void)max; (void)op; (void)flags;
    __asm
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
        inc     a
        jr      z, 20101$           ; A was 0FFH: nothing
        push    de                  ; D = opcode, E = flags
        ld      hl, #8
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)             ; DE = op pointer
        pop     hl                  ; H = opcode, L = flags
        ld      a, d
        or      e
        jr      z, 20102$
        ld      a, h
        ld      (de), a
20102$:
        ld      a, l
        ld      hl, #8
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)             ; DE = flags pointer
        ld      l, a
        ld      a, d
        or      e
        jr      z, 20103$
        ld      a, l
        ld      (de), a
20103$:
        ld      l, c                ; return the length
        ld      h, #0
        ret
20101$:
        ld      hl, #-1
        ret
    __endasm;
}

unsigned int ws_status(unsigned char *flags, unsigned int *buffered)
    __naked WSCALL
{
    (void)flags; (void)buffered;
    __asm
        ld      de, #9              ; status
        call    _ws_jump
        push    af                  ; A = state
        push    hl                  ; HL = bytes buffered
        ld      hl, #6
        add     hl, sp
        ld      e, (hl)
        inc     hl
        ld      d, (hl)             ; DE = flags pointer
        ld      a, d
        or      e
        jr      z, 30101$
        ld      a, b
        ld      (de), a
30101$:
        inc     hl
        ld      e, (hl)
        inc     hl
        ld      d, (hl)             ; DE = buffered pointer
        pop     hl
        ld      a, d
        or      e
        jr      z, 30102$
        ex      de, hl
        ld      (hl), e
        inc     hl
        ld      (hl), d
30102$:
        pop     af
        ld      l, a
        ld      h, #0
        ret
    __endasm;
}

unsigned int ws_close(void) __naked WSCALL
{
    __asm
        ld      de, #12             ; close
        call    _ws_jump
        ld      l, a
        ld      h, #0
        ret
    __endasm;
}

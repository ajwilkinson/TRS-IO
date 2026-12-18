; Shared constants for WSDRV. mkreloc.py also reads RINGSZ and TMPSZ.

PORT:       equ 31          ; TRS-IO port
MODID:      equ 2           ; TRS-IO WebSocket module
C_CONNECT:  equ 1
C_STATUS:   equ 2
C_SEND:     equ 3
C_RECV:     equ 4
C_SETIRQ:   equ 5
C_CLOSE:    equ 6
C_SETDRV:   equ 7
C_GETDRV:   equ 8

RINGSZ:     equ 2048        ; receive ring, power of two
RMASKH:     equ 7           ; (RINGSZ-1) >> 8
TMPSZ:      equ 256         ; scratch buffer for array receives

; LDOS 5.3.1 Model I (see trs-80.com LDOS disassembly)
INTIM:      equ 0x404b      ; copy of the 37E0H latch taken by the ISR
HIGHM:      equ 0x4049      ; HIGH$
ADTSK:      equ 0x4410      ; @ADTSK: A = slot, DE = task block
RMTSK:      equ 0x4413      ; @RMTSK: A = slot
DSPLY:      equ 0x4467      ; @DSPLY: HL = text ending in 0DH
EXIT:       equ 0x402d      ; @EXIT
TCBTAB:     equ 0x4500      ; task slot table, 12 words
EMPTYTCB:   equ 0x45b2      ; task block used for an empty slot
CMDVEC:     equ 0x4173      ; LDOS Disk BASIC CMD vector (JP xxxx)

; Level II ROM
ROM_GETARG: equ 0x0a7f      ; USR: integer argument -> HL
ROM_RETINT: equ 0x0a9a      ; USR: return HL as integer
ROM_FINDVAR: equ 0x260d     ; HL -> variable name, returns DE = its address
ROM_SNERR:  equ 0x1997      ; ?SN ERROR
ROM_FCERR:  equ 0x1e4a      ; ?FC ERROR
VALTYP:     equ 0x40af      ; type of last variable (2 = integer)

; Offsets into the resident image (jump table)
OFF_OPEN:   equ 0
OFF_SEND:   equ 3
OFF_RECV:   equ 6
OFF_STATUS: equ 9
OFF_CLOSE:  equ 12
OFF_USR:    equ 15
OFF_SIG:    equ 18
OFF_TCB:    equ 24

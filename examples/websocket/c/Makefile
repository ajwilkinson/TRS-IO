# CHAT/CMD: WebSocket terminal in C for LDOS 5.3.1 (Model I) with WSDRV.
# Needs SDCC 4.x and python3.

CC = sdcc
CFLAGS = -mz80 --sdcccall 0 --opt-code-size
LDFLAGS = -mz80 --no-std-crt0 --code-loc 0x5210 --data-loc 0
MKCMD = ../../../src/trs/wsdrv/mkcmd.py

all: chat.cmd

%.rel: %.c ws.h
	$(CC) $(CFLAGS) -c $<

crt0.rel: crt0.s
	sdasz80 -plosgff $@ $<

chat.ihx: crt0.rel chat.rel ws.rel
	$(CC) $(LDFLAGS) -o $@ crt0.rel chat.rel ws.rel

chat.cmd: chat.ihx
	python3 $(MKCMD) ihx $< 0x5200 $@

clean:
	rm -f *.rel *.ihx *.lk *.lst *.map *.noi *.sym *.asm *.cmd

.PHONY: all clean

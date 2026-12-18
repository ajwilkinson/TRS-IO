# WSDEMO/CMD: WebSocket demo in Z80 assembly for LDOS 5.3.1 with WSDRV.
# Needs z80asm (Debian/Ubuntu package z80asm) and python3.

MKCMD = ../../../src/trs/wsdrv/mkcmd.py

all: wsdemo.cmd

wsdemo.bin: wsdemo.asm
	z80asm -i $< -o $@

wsdemo.cmd: wsdemo.bin
	python3 $(MKCMD) bin $< 0x5200 0x5200 $@

clean:
	rm -f wsdemo.bin wsdemo.cmd

.PHONY: all clean

# WSDRV/CMD: resident WebSocket driver for LDOS 5.3.1 (Model I).
# Needs z80asm (Debian/Ubuntu package z80asm) and python3.

all: wsdrv.cmd

res0.bin: res0.asm resident.asm consts.inc
	z80asm -i res0.asm -o $@

res1.bin: res1.asm resident.asm consts.inc
	z80asm -i res1.asm -o $@

reloc.inc: res0.bin res1.bin mkreloc.py consts.inc
	python3 mkreloc.py res0.bin res1.bin consts.inc > $@

wsdrv.bin: install.asm reloc.inc res0.bin consts.inc
	z80asm -i install.asm -o $@

wsdrv.cmd: wsdrv.bin mkcmd.py
	python3 mkcmd.py bin wsdrv.bin 0x5200 0x5200 $@

clean:
	rm -f *.bin reloc.inc wsdrv.cmd

.PHONY: all clean

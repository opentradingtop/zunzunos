# ===== PC de 32 bits (i686: Asus Eee PC y equipos de su epoca): make i386 -> build/i386/KERNEL32.BIN e INITRD32.BIN =====
# El mismo codigo que el de 64 bits; lo propio de la arquitectura esta en kernel/i386 y user/lib/i386. Se apunta al
# Pentium M (SSE2): lo tienen el Celeron M y el Atom de los Eee PC.
I     := $(B)/i386
I32T  := -target i686-unknown-none-elf -march=pentium-m
I32W  := -std=gnu11 -O2 -g0 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
	-Wno-int-to-pointer-cast -Wno-pointer-to-int-cast -ffreestanding -fno-builtin -nostdinc -fno-stack-protector \
	-fno-pic -fno-pie -fno-unwind-tables -fno-asynchronous-unwind-tables
IKCFLAGS := $(I32T) $(I32W) -mgeneral-regs-only -fno-omit-frame-pointer
IUCFLAGS := $(I32T) $(I32W) -msse2 -mfpmath=sse -fno-math-errno -ffunction-sections -fdata-sections -Iuser/lib

IKOBJ := $(I)/k/start.o $(patsubst kernel/%.c,$(I)/k/%.o,$(filter-out kernel/cpu.c kernel/mm.c,$(wildcard kernel/*.c))) \
	$(patsubst kernel/i386/%.c,$(I)/k/i386_%.o,$(wildcard kernel/i386/*.c)) $(I)/k/divdi3.o
$(I)/k $(I)/u $(I)/a $(I)/rd $(I)/w:
	mkdir -p $@
$(I)/k/start.o: kernel/i386/start.S | $(I)/k
	$(CC) $(I32T) -c $< -o $@
$(I)/k/%.o: kernel/%.c kernel/kernel.h kernel/i386/arch.h user/lib/version.h kernel/usb.h kernel/usbnet.h | $(I)/k
	$(CC) $(IKCFLAGS) -c $< -o $@
$(I)/k/i386_%.o: kernel/i386/%.c kernel/kernel.h kernel/i386/arch.h user/lib/version.h kernel/usb.h | $(I)/k
	$(CC) $(IKCFLAGS) -c $< -o $@
$(I)/k/divdi3.o: user/lib/i386/divdi3.c | $(I)/k
	$(CC) $(IKCFLAGS) -c $< -o $@
$(I)/kernel.elf: $(IKOBJ) kernel/i386/kernel.ld
	$(LD) -m elf_i386 -T kernel/i386/kernel.ld -z noexecstack -o $@ $(IKOBJ)
$(I)/KERNEL32.BIN: $(I)/kernel.elf
	llvm-objcopy -O binary $< $@ 2>/dev/null || /opt/homebrew/opt/llvm/bin/llvm-objcopy -O binary $< $@

# aplicaciones (las mismas fuentes; libz con su parte i686 en user/lib/i386)
ILOBJ := $(I)/u/crt0.o $(patsubst user/lib/%.c,$(I)/u/%.o,$(LSRC)) $(I)/u/i386_divdi3.o
$(I)/u/crt0.o: user/lib/i386/crt0.S | $(I)/u
	$(CC) $(I32T) -c $< -o $@
$(I)/u/i386_%.o: user/lib/i386/%.c | $(I)/u
	$(CC) $(IUCFLAGS) -c $< -o $@
$(I)/u/i18n.o: user/lib/i18n_tab.h
$(I)/u/%.o: user/lib/%.c user/lib/z.h user/lib/version.h | $(I)/u
	$(CC) $(IUCFLAGS) -c $< -o $@
$(I)/a/%.o: user/apps/%.c user/lib/z.h user/lib/version.h | $(I)/a
	$(CC) $(IUCFLAGS) -c $< -o $@
$(I)/a/alquimia.o: $(wildcard user/apps/alquimia/*.c) user/lib/zcrypto.h
$(I)/a/remoto.o: $(wildcard user/apps/remoto/*.c user/apps/remoto/*.h) user/lib/zcrypto.h
$(I)/w/%.o: user/web/%.c user/web/kernel.h user/lib/z.h | $(I)/w
	$(CC) $(IUCFLAGS) -w -Iuser/web -c $< -o $@
IWOBJ := $(patsubst %,$(I)/w/%.o,$(WSRC))
$(I)/rd/apps $(I)/rd/browser: IEXTRA := $(IWOBJ)
$(I)/rd/apps $(I)/rd/browser: $(IWOBJ)
$(I)/rd/%: $(I)/a/%.o $(ILOBJ) user/lib/app.ld | $(I)/rd
	$(LD) -m elf_i386 -T user/lib/app.ld --gc-sections --oformat binary -z noexecstack -o $@ $(ILOBJ) $< $(IEXTRA)
# navjs y jsconsola (Colibri usa long double) y Nectar (programas de Windows) aun no estan en 32 bits
I386_SIN := navjs jsconsola nectar polen
IAPPS := $(filter-out $(patsubst %,$(I)/rd/%,$(I386_SIN)),$(patsubst user/apps/%.c,$(I)/rd/%,$(wildcard user/apps/*.c)))

$(I)/INITRD32.BIN: $(IAPPS) $(RES) tools/mkinitrd.py $(B)/boot.bin $(I)/KERNEL32.BIN
	mkdir -p $(I)/inst && cp $(B)/boot.bin $(I)/KERNEL32.BIN docs/LEEME.TXT $(I)/inst/
	python3 -I tools/mkinitrd.py $@ $(I)/rd user/res $(I)/inst

i386: $(I)/KERNEL32.BIN $(I)/INITRD32.BIN
i386-kernel: $(I)/KERNEL32.BIN
.PHONY: i386 i386-kernel
.SECONDARY: $(ILOBJ) $(IWOBJ) $(patsubst user/apps/%.c,$(I)/a/%.o,$(wildcard user/apps/*.c))

# imagen de prueba con los dos sistemas (en QEMU: -cpu n270 arranca el de 32 bits)
$(I)/zunzun.img: $(B)/boot.bin $(B)/BOOTX64.EFI $(B)/KERNEL.BIN $(B)/INITRD.BIN $(I)/KERNEL32.BIN $(I)/INITRD32.BIN tools/mkimage.py docs/LEEME.TXT
	python3 -I tools/mkimage.py $(B)/boot.bin $(B)/BOOTX64.EFI $(B)/KERNEL.BIN $(B)/INITRD.BIN docs/LEEME.TXT $@ --i386 $(I)/KERNEL32.BIN $(I)/INITRD32.BIN
	@truncate -s 256m $@
i386-img: $(I)/zunzun.img
i386-run: $(I)/zunzun.img
	$(QEMU) -cpu n270 -m 1024 -rtc base=localtime -serial stdio -device VGA,vgamem_mb=32 -drive format=raw,file=$<
.PHONY: i386-img i386-run

# la memoria USB lleva los dos sistemas: el cargador elige el de 32 bits si el procesador no tiene modo de 64
USB_I386 = --i386 $(I)/KERNEL32.BIN $(I)/INITRD32.BIN
usb-img: $(I)/KERNEL32.BIN $(I)/INITRD32.BIN

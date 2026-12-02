# zzremoto: el escritorio remoto de ZunzunOS para Linux (X11). Mismo codigo que en ZunzunOS (user/apps/remoto.c y
# user/lib) mas la capa linux/zlinux.c. Hace falta: gcc, make, libx11-dev, libxext-dev, libxtst-dev, libxfixes-dev y
# libpulse-dev.   make -f linux/Makefile [O=build/linux]
O ?= build/linux
CC ?= gcc
ZCF := -O2 -std=gnu11 -DZ_LINUX -Iuser/lib -w -fno-strict-aliasing -fno-builtin -ffunction-sections -fdata-sections
LIBS := gfx libz i18n zmisc extra zvideo zcrypto zmp3 zmp3d zsel zpick office
OBJ := $(patsubst %,$(O)/obj/%.o,$(LIBS)) $(O)/obj/remoto.o $(O)/obj/zlinux.o
$(O)/zzremoto: $(OBJ)
	$(CC) -o $@ $(OBJ) -Wl,--gc-sections -lX11 -lXext -lXtst -lXfixes -lpulse-simple -lpulse -lpthread -lm
$(O)/obj:
	mkdir -p $@
$(O)/obj/%.o: user/lib/%.c user/lib/z.h | $(O)/obj
	$(CC) $(ZCF) -c $< -o $@
$(O)/obj/i18n.o: user/lib/i18n_tab.h
$(O)/obj/remoto.o: user/apps/remoto.c $(wildcard user/apps/remoto/*.c user/apps/remoto/*.h) user/lib/z.h user/lib/version.h | $(O)/obj
	$(CC) $(ZCF) -Dmain=z_app_main -c $< -o $@
$(O)/obj/zlinux.o: linux/zlinux.c | $(O)/obj
	$(CC) -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-format-truncation -c $< -o $@

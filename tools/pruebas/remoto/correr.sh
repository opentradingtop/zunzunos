#!/bin/bash
# Pruebas en el Mac del escritorio remoto: compresor LZ, codec de pantalla y cifrado Noise XX (con ASan y UBSan).
# Uso: correr.sh DIR
set -e; cd "$(dirname "$0")"; D="${1:-/tmp/zz-remoto}"; mkdir -p "$D"
cc -DZC_HOST -std=gnu11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-sanitize=shift-base -Wall -Wno-unused-function -Wno-sign-compare \
   -o "$D/t" t.c ../../../user/lib/zcrypto.c && "$D/t"

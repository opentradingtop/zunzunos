#!/bin/sh
# Compila zzremoto (linux/Makefile). Uso: linux/compilar.sh [CARPETA_DE_SALIDA]   (por omision build/linux)
set -e; cd "$(dirname "$0")/.."; make -s -f linux/Makefile O="${1:-build/linux}" && echo "${1:-build/linux}/zzremoto"

#!/bin/sh
# Compila los programas de Windows de prueba de Nectar (32 y 64 bits) con clang y lld-link, sin nada de Microsoft:
#   tools/pruebas/nectar/hacer.sh CARPETA     (deja los .exe en CARPETA)
set -e
D=$(cd "$(dirname "$0")" && pwd); O=${1:-/tmp/nectar-exe}; cd "$D"; L=/opt/homebrew/opt/llvm/bin; mkdir -p "$O/lib"
python3 -I defs.py "$O/lib"
for b in 32 64; do
  if [ $b = 32 ]; then T=i686-pc-windows-msvc; M=x86; else T=x86_64-pc-windows-msvc; M=x64; fi
  for dll in kernel32 msvcrt user32 gdi32 ucrtrt ucrtio ucrtstr; do "$L/llvm-dlltool" -m $( [ $b = 32 ] && echo i386 || echo i386:x86-64 ) $( [ $b = 32 ] && echo -k ) -d "$O/lib/$dll$b.def" -l "$O/lib/$dll$b.lib"; done
  CF="-target $T -O1 -fno-builtin -ffreestanding -mno-stack-arg-probe -fno-stack-protector -I."
  clang $CF -c crt0.c -o "$O/lib/crt0$b.obj"; clang $CF -c crt0u.c -o "$O/lib/crt0u$b.obj"
  clang $CF -c hola.c -o "$O/lib/hola$b.obj"; clang $CF -c ucrt.c -o "$O/lib/ucrt$b.obj"; clang $CF -c ventana.c -o "$O/lib/ventana$b.obj"
  "$L/llvm-rc" /fo "$O/lib/ventana.res" ventana.rc
  lld-link /nologo /machine:$M /subsystem:console /entry:mainCRTStartup /nodefaultlib /out:"$O/hola$b.exe" "$O/lib/crt0$b.obj" "$O/lib/hola$b.obj" "$O/lib/kernel32$b.lib" "$O/lib/msvcrt$b.lib" "$O/lib/user32$b.lib"
  lld-link /nologo /machine:$M /subsystem:console /entry:mainCRTStartup /nodefaultlib /out:"$O/ucrt$b.exe" "$O/lib/crt0u$b.obj" "$O/lib/ucrt$b.obj" "$O/lib/kernel32$b.lib" "$O/lib/ucrtrt$b.lib" "$O/lib/ucrtio$b.lib" "$O/lib/ucrtstr$b.lib"
  lld-link /nologo /machine:$M /subsystem:windows /entry:WinMainCRTStartup /nodefaultlib /out:"$O/ventana$b.exe" "$O/lib/ventana$b.obj" "$O/lib/ventana.res" "$O/lib/kernel32$b.lib" "$O/lib/msvcrt$b.lib" "$O/lib/user32$b.lib" "$O/lib/gdi32$b.lib"
done
# un .exe de 32 bits sin reubicaciones en 0x400000 (como los de los compiladores antiguos) y uno de 64 bits que hay que reubicar
U32L="$O/lib/kernel3232.lib $O/lib/ucrtrt32.lib $O/lib/ucrtio32.lib $O/lib/ucrtstr32.lib"; U64L="$O/lib/kernel3264.lib $O/lib/ucrtrt64.lib $O/lib/ucrtio64.lib $O/lib/ucrtstr64.lib"
lld-link /nologo /machine:x86 /subsystem:console /entry:mainCRTStartup /nodefaultlib /fixed /base:0x400000 /out:"$O/fijo32.exe" "$O/lib/crt0u32.obj" "$O/lib/ucrt32.obj" $U32L
lld-link /nologo /machine:x64 /subsystem:console /entry:mainCRTStartup /nodefaultlib /base:0x7C100000 /out:"$O/reubica64.exe" "$O/lib/crt0u64.obj" "$O/lib/ucrt64.obj" $U64L
ls -la "$O"/*.exe

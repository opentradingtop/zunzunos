#!/bin/bash
# Pruebas en el Mac del emparejamiento del iPhone (docs/IPHONE.md):
#   1. RSA propio (claves y firmas PKCS#1 y PSS) contra openssl
#   2. plist XML contra plistlib de Python
#   3. certificados X.509 y claves PEM contra openssl
#   4. TLS con certificado de cliente contra openssl s_server -Verify (TLS 1.3 y 1.2)
#   5. si hay un iPhone enchufado al Mac y un registro ya emparejado (DIR/registro.plist, de t_emparejar):
#      usbmux propio contra falso_usbmux.py, que lo pasa al lockdownd del iPhone de verdad, con sesion TLS
# Emparejar por primera vez (el iPhone pide "Confiar"): t_emparejar DIR, que compila este guion en DIR.
# Uso: correr.sh DIR   (DIR guarda claves privadas: fuera del repositorio)
set -e; cd "$(dirname "$0")"; D="${1:?falta DIR}"; mkdir -p "$D"; chmod 700 "$D"; R=../../../user/lib; O="${OPENSSL:-/opt/homebrew/bin/openssl}"
CC="cc -O1 -g -fsanitize=address,undefined -Wall -Wno-unused-function -std=gnu11 -DZC_HOST -I$R"
$CC -o "$D/t_rsa" t_rsa.c $R/zcrypto.c
$CC -o "$D/t_plist" t_plist.c $R/zplist.c $R/zcert.c $R/zcrypto.c
$CC -o "$D/t_cert" t_cert.c $R/zcert.c $R/zcrypto.c
$CC -o "$D/t_tlscli" t_tlscli.c $R/ztls.c $R/zcert.c $R/zcrypto.c 2>/dev/null
$CC -o "$D/t_usbmux" t_usbmux.c $R/zusbmux.c $R/ziphone.c $R/zplist.c $R/zcert.c $R/ztls.c $R/zcrypto.c 2>/dev/null
cc -O2 -std=gnu11 -DZC_HOST -I$R -w -o "$D/t_emparejar" t_emparejar.c $R/ziphone.c $R/zplist.c $R/zcert.c $R/ztls.c $R/zcrypto.c
mal=0; ub() { grep -v -E 'zcrypto.c:67|SUMMARY: UndefinedBehavior' || true; }   # aviso antiguo de UBSan en X25519, sin efecto
for b in 1024 2048 3072; do "$D/t_rsa" "$D" $b | ub && python3 -I comprueba_rsa.py "$D" "$O" || mal=1; done
python3 -I comprueba_plist.py "$D" "$D/t_plist" || mal=1
"$D/t_cert" "$D" && ./comprueba_cert.sh "$D" "$O" || mal=1
"$D/t_tlscli" "$D" crea
"$O" req -x509 -newkey rsa:2048 -nodes -keyout "$D/srv.key" -out "$D/srv.pem" -days 2 -subj /CN=localhost >/dev/null 2>&1
for v in 1_3 1_2; do
  "$O" s_server -accept 8453 -cert "$D/srv.pem" -key "$D/srv.key" -Verify 1 -verify_return_error -CAfile "$D/cli.pem" -tls$v -www > "$D/srv-$v.log" 2>&1 & S=$!; sleep 0.8
  perl -e 'alarm(20); exec(@ARGV)' "$D/t_tlscli" "$D" 8453 2>&1 | ub; [ "${PIPESTATUS[0]}" = 0 ] || mal=1; kill $S 2>/dev/null || true; wait $S 2>/dev/null || true
done
if [ -f "$D/registro.plist" ] && python3 -I -c "import socket; s=socket.socket(socket.AF_UNIX); s.connect('/var/run/usbmuxd')" 2>/dev/null; then
  for vez in 1 2 3; do python3 -I falso_usbmux.py 8771 > "$D/falso.log" 2>&1 & F=$!; sleep 0.6
    perl -e 'alarm(60); exec(@ARGV)' "$D/t_usbmux" 8771 "$D/registro.plist" 2>&1 | ub | tail -1; [ "${PIPESTATUS[0]}" = 0 ] || mal=1
    sleep 0.3; kill $F 2>/dev/null || true; wait $F 2>/dev/null || true; grep -q 'errores del lado iPhone: ninguno' "$D/falso.log" || { echo "falso iPhone:"; cat "$D/falso.log"; mal=1; }; done
else echo "(sin iPhone emparejado en el Mac: se salta la prueba de usbmux con el iPhone de verdad)"; fi
[ $mal = 0 ] && echo "iphone: OK" || { echo "iphone: FALLO"; exit 1; }

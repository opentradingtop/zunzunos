#!/bin/bash
# openssl verifica lo que deja t_cert: cadena raiz -> equipo y raiz -> iPhone, campos y clave privada. Uso: comprueba_cert.sh DIR OPENSSL
D="$1"; O="$2"; mal=0
ok() { echo "$1: ok"; }; ko() { echo "$1: FALLO"; echo "$2" | head -5; mal=1; }
# Los certificados del emparejamiento de Apple no llevan nombres (emisor y sujeto vacios), asi que openssl verify los toma
# por autofirmados y no busca la raiz: se separa cada certificado (firmasig.py) y se comprueba su firma con la clave de la raiz.
"$O" x509 -in "$D/raiz.pem" -noout -pubkey > "$D/raiz_pub.pem"
for c in raiz equipo movil; do python3 -I "$(dirname "$0")/firmasig.py" "$D/$c.pem" "$D/$c"
  r=$("$O" dgst -sha256 -verify "$D/raiz_pub.pem" -signature "$D/$c.sig" "$D/$c.tbs" 2>&1) && ok "la raiz firma $c (openssl)" || ko "la raiz firma $c" "$r"; done
r=$("$O" verify -x509_strict -CAfile "$D/raiz.pem" -attime 1798000000 "$D/raiz.pem" 2>&1) && ok "raiz valida como CA (openssl verify -x509_strict)" || ko "raiz como CA" "$r"
t=$("$O" x509 -in "$D/raiz.pem" -noout -text 2>&1)
echo "$t" | grep -q 'CA:TRUE' && echo "$t" | grep -q 'sha256WithRSAEncryption' && echo "$t" | grep -q 'Public-Key: (2048 bit)' && ok "campos de la raiz" || ko "campos de la raiz" "$t"
t=$("$O" x509 -in "$D/equipo.pem" -noout -text 2>&1)
echo "$t" | grep -q 'CA:FALSE' && echo "$t" | grep -q 'Digital Signature, Key Encipherment' && echo "$t" | grep -q 'Subject Key Identifier' && ok "campos del equipo" || ko "campos del equipo" "$t"
t=$("$O" x509 -in "$D/movil_2048.pem" -noout -dates 2>&1); echo "$t" | grep -q 'notBefore=Feb 29 00:00:00 2048 GMT' && echo "$t" | grep -q 'notAfter=Feb 28 00:00:00 2051 GMT' && ok "fechas (UTCTime, GeneralizedTime y 29 de febrero)" || ko "fechas" "$t"
a=$("$O" x509 -in "$D/movil.pem" -noout -pubkey | "$O" pkey -pubin -outform DER | shasum); b=$("$O" pkey -pubin -in "$D/movil_pub.pem" -outform DER | shasum)
[ "$a" = "$b" ] && ok "el certificado del iPhone lleva su clave" || ko "el certificado del iPhone lleva su clave" "$a $b"
r=$("$O" pkey -in "$D/equipo_clave.pem" -check -noout 2>&1) && ok "clave privada PEM (openssl pkey -check)" || ko "clave privada PEM" "$r"
a=$("$O" x509 -in "$D/equipo.pem" -noout -pubkey | shasum); b=$("$O" pkey -in "$D/equipo_clave.pem" -pubout | shasum); [ "$a" = "$b" ] && ok "la clave privada es la del certificado" || ko "clave y certificado" "$a $b"
exit $mal

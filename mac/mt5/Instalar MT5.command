#!/bin/bash
# Doble clic en Finder: instala MetaTrader 5 en este Mac con mt5mac.
# (Si macOS no deja abrirlo: botón derecho > Abrir, o Ajustes del Sistema >
# Privacidad y seguridad > Abrir igualmente.)
cd "$(dirname "$0")" || exit 1
/bin/bash ./mt5mac instalar "$@"
codigo=$?
echo
if [ $codigo -eq 0 ]; then
	echo "Terminado. Ya puedes cerrar esta ventana."
else
	echo "Algo ha fallado (código $codigo). Ejecuta en Terminal: bash \"$PWD/mt5mac\" diagnostico"
fi
read -r -p "Pulsa Intro para cerrar..." _

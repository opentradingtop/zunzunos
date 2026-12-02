# Debian 13 (trixie) para compilar y probar la version para Linux del escritorio remoto de ZunzunOS.
# docker build -t zzremoto-debian linux/
FROM debian:trixie
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      gcc libc6-dev make pkg-config dpkg-dev fakeroot \
      libx11-dev libxext-dev libxtst-dev libxfixes-dev libxcursor-dev libpulse-dev \
      xvfb x11-utils x11-xserver-utils xdotool xclip xterm \
      pulseaudio pulseaudio-utils python3 ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src

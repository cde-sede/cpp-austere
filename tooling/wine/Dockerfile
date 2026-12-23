FROM debian:12
RUN apt-get update && apt-get install -y --no-install-recommends wine wine64 && rm -rf /var/lib/apt/lists/*
ENV LANG=C.UTF-8 WINEDEBUG=-all WINEDLLOVERRIDES=winedbg.exe=d WINEPREFIX=/wine
RUN wineboot -i; wineserver -w
WORKDIR /work

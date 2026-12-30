#!/bin/sh
set -e
cd "$(dirname "$0")"
python3 gen.py
zig cc -target x86_64-windows-gnu -O2 -w \
       -Wl,--subsystem,windows \
       -o badNESs.exe badnes.c lua/*.c \
       -lgdi32 -lcomdlg32 -luser32 -lshell32 -lwinmm

#!/bin/bash
# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

# crash_lookup.sh MAIN_EXE ADDRESS...: the functions and lines at a crash report's addresses (crash_log.txt, or the digits on the screen).
# MAIN_EXE is bin/main.exe of the build that crashed. Run it in WSL. A return address is looked up one byte earlier: inside the call.
exe=$1; shift
tool=$(ls /usr/bin/llvm-symbolizer* | tail -1)
for address in "$@"; do
    printf '%s  ' "$address"; "$tool" --obj="$exe" --output-style=GNU -fpCs $(printf '0x%x' $((16#$address - 1)))
done

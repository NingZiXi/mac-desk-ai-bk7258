#!/bin/bash
# build, flash, then run serial commands: bf.sh "cmd1" "cmd2" ...   (log: out/last.txt)
cd "$(dirname "$0")/.."
if [ "$1" != "-n" ]; then
MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash /mnt/f/workspace/mac-desk-ai-bk7258/firmware/scripts/build.sh </dev/null > out/build.log 2>&1
grep -n "error:\|Build failed" out/build.log && exit 1
powershell.exe -ExecutionPolicy Bypass -File 'F:\workspace\mac-desk-ai-bk7258\firmware\scripts\flash.ps1' 2>&1 | tail -1
B=16
else shift; B=20; fi
rm -f out/serial_cmd.txt; n=$(wc -l < out/serial.log)
(timeout $((B + 8 + 8 * $#)) python scripts/serial_monitor.py --all >out/mon.txt 2>&1 &)
if [ $B = 20 ]; then sleep 4; echo reboot > out/serial_cmd.txt; fi
sleep 16
for c in "$@"; do echo "$c" > out/serial_cmd.txt; sleep 7; done
tail -n +$((n + 1)) out/serial.log | LC_ALL=C tr -cd '\11\12\40-\176' > out/last.txt

#!/bin/sh
# Starts CHISEL from the SD card.
#
# With SampleBoot, this folder lives at autorun/mods/CHISEL/ and SampleBoot
# runs this script (autorun/mods/CHISEL/autorun.sh) after you pick CHISEL in its menu. SampleBoot has
# already stopped the stock app; stopping it again is harmless.
#
# CHISEL runs from RAM (/run), because the card is mounted noexec and nothing
# should ever be written to the unit's flash. When CHISEL exits (hold SHIFT +
# STOP for a second), the stock app starts again.
HERE=$(cd "$(dirname -- "$0")" && pwd)
systemctl stop ac50.service 2>/dev/null
if ! cp "$HERE/chisel" /run/chisel || ! chmod 755 /run/chisel; then
    systemctl start ac50.service
    exit 1
fi
/run/chisel > /run/chisel.log 2>&1
cp /run/chisel.log "$HERE/last-run.log" 2>/dev/null
sync
systemctl start ac50.service

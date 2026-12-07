#!/bin/sh
# Run a CHISEL build on an MPC Sample for a limited time, then hand back to stock.
#
#   tools/run-on-device.sh [seconds]        default 600
#
# What it does, in order:
#   1. copies firmware/build/device/chisel to /run on the unit (RAM; the SD card
#      is mounted noexec, and nothing is written to flash)
#   2. asks systemd to stop the stock app (ac50.service), run CHISEL, and ALWAYS
#      start the stock app again when CHISEL exits, crashes or hits the time limit
#
# You need SSH to the unit over USB-C first: on firmware 1.4, Akai's Developer
# Mode (MIDI Config -> Dev Enhancements); on 1.3, the community root SSH
# package. Set MPC_SSH to match your setup, for example:
#   MPC_SSH="ssh -p 2222 -i ~/.ssh/mpc_sample_client_ed25519 root@192.168.155.1"
#
# This is unofficial and can void your warranty. Back up your projects first.
set -eu

SECS="${1:-600}"
BIN="$(dirname "$0")/../firmware/build/device/chisel"
SSH="${MPC_SSH:-ssh root@192.168.155.1}"

case "$SECS" in ''|*[!0-9]*) echo "seconds must be a number" >&2; exit 2;; esac
[ -f "$BIN" ] || { echo "no device build at $BIN; run 'make device' in firmware/" >&2; exit 1; }

echo "copying CHISEL to /run on the unit..."
# no sftp on the device, so stream it through cat
$SSH 'cat > /run/chisel && chmod 755 /run/chisel' < "$BIN"

echo "starting CHISEL for up to ${SECS}s (hold SHIFT + STOP for 1 s to leave sooner)..."
$SSH "systemd-run --unit=chisel --collect --wait -p RuntimeMaxSec=${SECS} \
  -p ExecStartPre='/usr/bin/systemctl stop ac50.service' \
  -p ExecStopPost='/usr/bin/systemctl start ac50.service' \
  /run/chisel"
echo "CHISEL exited; the stock app is starting again."

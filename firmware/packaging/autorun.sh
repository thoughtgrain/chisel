#!/bin/sh
# Starts MAGPIE from the SD card. Three things can run this script:
#
#   - firmware 1.4's stock app, through autorun.sh at the card's root (--from-stock)
#   - firmware 1.3's stock app, which runs autorun/autorun.sh when autorun.check
#     matches this file and autorun.json
#   - SampleBoot, from autorun/mods/<name>/, after it has stopped the stock app
#
# The stock app runs it while it's still starting, so in that case this script
# only queues MAGPIE as its own systemd unit and returns. The unit waits for the
# stock app to finish starting, stops it, runs MAGPIE, and starts the stock app
# again when MAGPIE exits or crashes. Under SampleBoot the stock app is already
# stopped, so MAGPIE runs straight away.
#
# MAGPIE runs from RAM (/run): the card is mounted noexec, and nothing is ever
# written to the unit's flash. Leave MAGPIE with SHIFT + STOP held for a second.
set -u
HERE=$(cd "$(dirname -- "$0")" && pwd)
# launch.log on the card: every step, so a start that goes nowhere says where
TRACE="$HERE/launch.log"
say() { echo "$(date '+%T') $*" >> "$TRACE" 2>/dev/null; sync 2>/dev/null; }
echo "MAGPIE launcher, $(date) · args: $* · as $(id -u) · from $HERE" > "$TRACE" 2>/dev/null

# the card's mount point: the longest mount that contains this folder
CARD=
best=0
while read -r _dev point _rest; do
  point=$(printf '%b' "$point")  # /proc/mounts writes a space as \040
  case "$HERE/" in
    /) ;;  # never the root filesystem
    "$point"/*) if [ ${#point} -gt "$best" ]; then CARD=$point; best=${#point}; fi ;;
  esac
done < /proc/mounts
say "card: ${CARD:-not found} · stock app: $(systemctl is-active ac50.service 2>&1)"

if systemctl is-active --quiet magpie.service 2>/dev/null; then say "already running"; exit 0; fi
[ -f "$HERE/magpie" ] || { say "no program at $HERE/magpie"; exit 1; }
cp "$HERE/magpie" /run/magpie && chmod 755 /run/magpie || { say "couldn't copy MAGPIE to /run"; exit 1; }
say "copied to /run"

cat > /run/magpie-start.sh <<'RUN'
#!/bin/sh
# $1: the folder MAGPIE came from (for its log), $2: the card, $3: "wait" when
# the stock app is still starting
HERE=$1
tries=0
say() { echo "$(date '+%T') $*" >> "$HERE/launch.log" 2>/dev/null; sync 2>/dev/null; }
say "unit started (${3:-now})"
if [ "${3:-}" = wait ]; then
  tries=0
  while [ "$tries" -lt 45 ] && ! systemctl is-active --quiet ac50.service; do
    tries=$((tries + 1)); sleep 1
  done
fi
say "stock app: $(systemctl is-active ac50.service 2>&1) after $tries s; stopping it"
{  # read-only: which names the MIDI ports have, and what might drive SYNC OUT
  echo "--- hardware, for the MIDI and SYNC OUT questions"
  cat /proc/asound/cards
  for f in /proc/asound/card*/midi*; do [ -f "$f" ] && { echo "$f:"; cat "$f"; }; done
  ls /sys/class/gpio /sys/class/pwm /sys/class/leds /sys/class/misc /sys/bus/platform/devices
  cat /sys/kernel/debug/gpio
  echo "--- USB: what the port can be, for audio over USB-C"
  ls /sys/class/udc /sys/kernel/config/usb_gadget /sys/kernel/config/usb_gadget/*/functions
  zcat /proc/config.gz | grep -E 'USB_CONFIGFS|USB_F_UAC|USB_AUDIO'
  find /lib/modules -name '*uac*'
  # the ports the stock app has open, by name: the jacks and USB as it uses them
  for p in $(systemctl show -p MainPID --value ac50.service); do ls -l "/proc/$p/fd" | grep -E 'snd|gpio|tty|spi|i2c'; done
} >> "$HERE/launch.log" 2>&1
systemctl stop ac50.service 2>/dev/null
say "stock app: $(systemctl is-active ac50.service 2>&1); running MAGPIE"
[ -n "${2:-}" ] && export MAGPIE_ROOT="$2"  # otherwise MAGPIE looks for the card itself
/run/magpie > /run/magpie.log 2>&1
code=$?
say "MAGPIE exited with $code; its output is in last-run.log"
cp /run/magpie.log "$HERE/last-run.log" 2>/dev/null
sync
[ "$code" = 42 ] && exit 0  # POWER: the unit is switching off
systemctl start ac50.service
exit "$code"
RUN
chmod 755 /run/magpie-start.sh

state=$(systemctl is-active ac50.service 2>/dev/null)
if [ "${1:-}" = --from-stock ] || [ "$state" = active ] || [ "$state" = activating ]; then
  # the stock app started us: queue MAGPIE and let the boot finish
  say "queueing the magpie unit"
  systemd-run --unit=magpie --collect --no-block /bin/sh /run/magpie-start.sh "$HERE" "$CARD" wait >> "$TRACE" 2>&1
  say "systemd-run returned $?"
  exit 0
fi
say "running now (SampleBoot)"
exec /bin/sh /run/magpie-start.sh "$HERE" "$CARD"  # SampleBoot: the stock app is already stopped

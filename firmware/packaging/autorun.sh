#!/bin/sh
# Starts CHISEL from the SD card. Three things can run this script:
#
#   - firmware 1.4's stock app, through autorun.sh at the card's root (--from-stock)
#   - firmware 1.3's stock app, which runs autorun/autorun.sh when autorun.check
#     matches this file and autorun.json
#   - SampleBoot, from autorun/mods/<name>/, after it has stopped the stock app
#
# The stock app runs it while it's still starting, so in that case this script
# only queues CHISEL as its own systemd unit and returns. The unit waits for the
# stock app to finish starting, stops it, runs CHISEL, and starts the stock app
# again when CHISEL exits or crashes. Under SampleBoot the stock app is already
# stopped, so CHISEL runs straight away.
#
# CHISEL runs from RAM (/run): the card is mounted noexec, and nothing is ever
# written to the unit's flash. Leave CHISEL with SHIFT + STOP held for a second.
set -u
HERE=$(cd "$(dirname -- "$0")" && pwd)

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

if systemctl is-active --quiet chisel.service 2>/dev/null; then exit 0; fi  # already running
[ -f "$HERE/chisel" ] || { echo "chisel: no program at $HERE/chisel" >&2; exit 1; }
cp "$HERE/chisel" /run/chisel && chmod 755 /run/chisel || exit 1

cat > /run/chisel-start.sh <<'RUN'
#!/bin/sh
# $1: the folder CHISEL came from (for its log), $2: the card, $3: "wait" when
# the stock app is still starting
HERE=$1
if [ "${3:-}" = wait ]; then
  tries=0
  while [ "$tries" -lt 45 ] && ! systemctl is-active --quiet ac50.service; do
    tries=$((tries + 1)); sleep 1
  done
fi
systemctl stop ac50.service 2>/dev/null
[ -n "${2:-}" ] && export CHISEL_ROOT="$2"  # otherwise CHISEL looks for the card itself
/run/chisel > /run/chisel.log 2>&1
code=$?
cp /run/chisel.log "$HERE/last-run.log" 2>/dev/null
sync
systemctl start ac50.service
exit "$code"
RUN
chmod 755 /run/chisel-start.sh

state=$(systemctl is-active ac50.service 2>/dev/null)
if [ "${1:-}" = --from-stock ] || [ "$state" = active ] || [ "$state" = activating ]; then
  # the stock app started us: queue CHISEL and let the boot finish
  exec systemd-run --unit=chisel --collect --no-block /bin/sh /run/chisel-start.sh "$HERE" "$CARD" wait
fi
exec /bin/sh /run/chisel-start.sh "$HERE" "$CARD"  # SampleBoot: the stock app is already stopped

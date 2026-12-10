#!/bin/sh
# CHISEL's firmware 1.4 entry: this file sits at the root of the SD card.
#
# On 1.4 with Developer Mode on, the stock app looks for autorun.sh at the root
# of the card, asks once per boot, and on Yes runs it through systemd while it
# carries on starting. All this does is hand over to autorun/autorun.sh, the
# same launcher firmware 1.3 and SampleBoot run, telling it the stock app
# started it.
HERE=$(cd "$(dirname -- "$0")" && pwd)
exec /bin/sh "$HERE/autorun/autorun.sh" --from-stock

#!/bin/sh
# Run tsa on each (SA_RESTART, batch slot) case with a writer 3 sec in.
# Usage: ./tsa.sh        (BATCH_EMUL=1 ./tsa.sh for the emulator)
cd "$(dirname "$0")" || exit 1
make -s tsa || exit 1
d=$(mktemp -d) && trap 'rm -rf "$d"' EXIT
mkfifo "$d/ff" || exit 1
for rs in 0 1; do for slot in 0 1; do
	printf 'RESTART=%s SLOT=%s: ' $rs $slot
	( sleep 3; timeout 2 sh -c "echo >$d/ff" ) &
	timeout 8 ./tsa "$d/ff" $rs $slot
	wait
done; done

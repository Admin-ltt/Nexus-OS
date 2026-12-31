#!/bin/sh
# Verificações que rodam sem o aparelho.
set -eu
cd "$(dirname "$0")/.."
sh -n system/nexus-init; sh -n scripts/nexus-probe.sh
bash -n scripts/assemble-image.sh; bash -n scripts/verify-image.sh
gcc -O2 -Wall -Wextra -Werror -o /tmp/nexus-ui-host ui/nexus-ui.c
for s in 0 1 2 3 4 5 6 7; do /tmp/nexus-ui-host --shot /tmp/nexus-shot-$s.ppm $s; done
echo "check: OK"

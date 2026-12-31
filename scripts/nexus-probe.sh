#!/bin/sh
# NEXUS probe: só lê o sistema. Grava apenas nexus-probe.txt e nexus-stock.dtb em $1 (ou ao lado do script).
OUT_DIR="${1:-$(dirname "$0")}"
REP="$OUT_DIR/nexus-probe.txt"
sec() { printf '\n== %s ==\n' "$1"; }
dump() { for f in "$@"; do [ -r "$f" ] && { printf '%s: ' "$f"; tr '\0' ' ' <"$f"; echo; }; done; }
mask() { sed -E 's/([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}/XX:XX:XX:XX:XX:XX/g; s/((serialno|snum|mac[_a-z0-9]*|SERIAL_NUMBER)=)[^ ]*/\1***/g'; }
{
  sec sistema; uname -a; dump /etc/os-release
  sec device-tree; dump /proc/device-tree/model /proc/device-tree/compatible
  sec memoria; grep -E 'MemTotal|MemAvailable' /proc/meminfo
  sec cpu; grep -c '^processor' /proc/cpuinfo; dump /sys/devices/system/cpu/cpu0/cpufreq/scaling_available_frequencies
  sec cmdline; cat /proc/cmdline
  sec reguladores; for r in /sys/class/regulator/*; do [ -r "$r/microvolts" ] && echo "$(cat "$r/name"): $(cat "$r/microvolts")"; done
  sec tela; dump /sys/class/graphics/fb0/virtual_size /sys/class/graphics/fb0/modes; ls /sys/class/drm /sys/class/backlight
  sec gpio; dump /sys/kernel/debug/gpio
  sec entradas; cat /proc/bus/input/devices
  sec sdio; dump /sys/bus/sdio/devices/*/uevent
  sec modulos; cat /proc/modules
  sec energia; dump /sys/class/power_supply/*/uevent
  sec termica; for z in /sys/class/thermal/thermal_zone*; do dump "$z/type" "$z/temp"; done
  sec particoes; cat /proc/partitions
  sec dmesg; dmesg
} 2>&1 | mask >"$REP"
[ -r /sys/firmware/fdt ] && cp /sys/firmware/fdt "$OUT_DIR/nexus-stock.dtb"
sync
echo "Pronto: $REP"

#!/usr/bin/env bash
# Verifica a imagem gerada. Não prova que ela inicializa no aparelho.
set -euo pipefail
cd "$(dirname "$0")/../output/work"
IMG=../images/NEXUS-OS-M1-RG34XXSP.img
read -r SPL START <layout.txt
fail() { echo "FALHOU: $*"; exit 1; }
ok() { echo "ok: $*"; }
J=$(sfdisk -J "$IMG")
[ "$(jq -r '.partitiontable.label' <<<"$J")" = dos ] && [ "$(jq '.partitiontable.partitions[0].bootable' <<<"$J")" = true ] || fail partição; ok "MBR com partição inicializável"
[ "$(dd if="$IMG" bs=1 skip=$((SPL+4)) count=8 status=none)" = eGON.BT0 ] || fail SPL; ok "bootloader (eGON.BT0) em $SPL"
rm -rf check; mkdir check
for f in KERNEL dtb.img nexus.cpio extlinux/extlinux.conf; do
  mcopy -i "$IMG@@$((START*512))" "::/$f" check/; cmp "check/${f##*/}" "stage/${f##*/}" || fail "$f"; ok "$f íntegro"
done
[ "$(dd if=check/KERNEL bs=1 skip=56 count=4 status=none)" = ARMd ] || fail "kernel não é Image ARM64"; ok "kernel ARM64"
[ "$(head -c4 check/dtb.img | od -An -tx1 | tr -d ' ')" = d00dfeed ] || fail DTB
grep -aqi '34XX' check/dtb.img || fail "DTB não é do RG34XX"; ok "Device Tree do RG34XX SP"
cpio -t --quiet <check/nexus.cpio | sed 's|^\./||' >list.txt
for f in nexus-init usr/bin/nexus-ui bin/sh; do grep -qx "$f" list.txt || fail "rootfs sem $f"; done; ok "rootfs presente"
grep -q 'modules.dep$' list.txt || fail módulos
grep -qi joypad list.txt && ok "driver de controle presente" || echo "AVISO: nenhum módulo joypad (pode ser embutido no kernel)"
[ "$(od -An -tx1 -j18 -N2 root/usr/bin/nexus-ui | tr -d ' ')" = b700 ] || fail "nexus-ui não é AArch64"; ok "nexus-ui AArch64"
(cd ../images && sha256sum NEXUS-OS-M1-RG34XXSP.img | tee NEXUS-OS-M1-RG34XXSP.img.sha256)

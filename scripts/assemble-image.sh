#!/usr/bin/env bash
# Uso: assemble-image.sh [DDR4|DDR3]. Só escreve em arquivos dentro do projeto (sem root, sem discos).
# Reaproveita U-Boot, kernel, DTB, módulos e firmware do ROCKNIX (ver docs/NEXUS.md).
set -euo pipefail
cd "$(dirname "$0")/.."
RAM=${1:-DDR4}
case "$RAM" in DDR3|DDR4) ;; *) echo "ERRO: perfil deve ser DDR3 ou DDR4"; exit 2 ;; esac
TAG=20261202
DTB=sun50i-h700-anbernic-rg34xx-sp
BR=$PWD/output/br; OUT=$PWD/output/images; W=$PWD/output/work
rm -rf "$W"; mkdir -p "$W"/{stage,root} "$OUT"; cd "$W"

# O tag da release e a data embutida no nome do asset podem ser diferentes.
# Descobrir o nome real publicado evita baixar um arquivo inexistente.
echo "== consultando release ROCKNIX $TAG ($RAM)"
RELEASE_JSON=$(curl -fsSL --retry 3 "https://api.github.com/repos/ROCKNIX/distribution/releases/tags/$TAG")
mapfile -t MATCHES < <(jq -r --arg ram "$RAM" '.assets[].name | select(test("^ROCKNIX-H700\\.aarch64-[0-9]{8}-" + $ram + "\\.img\\.gz$"))' <<<"$RELEASE_JSON")
[ "${#MATCHES[@]}" -eq 1 ] || { echo "ERRO: esperava exatamente um asset H700 $RAM na release $TAG; encontrei ${#MATCHES[@]}"; printf '%s\n' "${MATCHES[@]}"; exit 1; }
NAME=${MATCHES[0]}
echo "== base $NAME"
curl -fL --retry 3 -o base.img.gz "https://github.com/ROCKNIX/distribution/releases/download/$TAG/$NAME"
got=sha256:$(sha256sum base.img.gz | cut -d' ' -f1)
want=$(jq -r --arg n "$NAME" '.assets[]|select(.name==$n)|.digest // empty' <<<"$RELEASE_JSON")
echo "baixado $got / publicado ${want:-indisponível}"
[ -z "$want" ] || [ "$want" = "$got" ] || { echo "ERRO: hash da base não confere"; exit 1; }
gunzip base.img.gz

P1S=$(sfdisk -J base.img | jq '.partitiontable.partitions[0].start')
SRC="base.img@@$((P1S*512))"
SPL=
for o in 8192 131072 262144; do
  [ "$(dd if=base.img bs=1 skip=$((o+4)) count=8 status=none | tr -d '\0')" = eGON.BT0 ] && { SPL=$o; break; }
done
[ -n "$SPL" ] || { echo "ERRO: SPL eGON.BT0 não encontrado"; exit 1; }
dd if=base.img of=stage/uboot.bin bs=512 skip=$((SPL/512)) count=$((P1S-SPL/512)) status=none
echo "SPL no deslocamento $SPL; partição 1 no setor $P1S"
mdir -/ -b -i "$SRC" ::/ | tee base-files.txt

mcopy -i "$SRC" ::/KERNEL ::/SYSTEM ::/device_trees/$DTB.dtb ::/device_trees/$DTB-v2-panel.dtb .
mcopy -i "$SRC" ::/extlinux/extlinux.conf base-extlinux.conf || : >base-extlinux.conf
cp KERNEL stage/KERNEL; cp $DTB.dtb stage/dtb.img; cp $DTB-v2-panel.dtb stage/dtb-v2-panel.img

echo "== sistema"
unsquashfs -n -no-xattrs -d sys SYSTEM >unsquash.log 2>&1 || echo "aviso: unsquashfs retornou erro (ver unsquash.log)"
tar -xf "$BR/images/rootfs.tar" -C root --exclude='./dev/*'
for d in bin sbin lib; do   # diretórios reais: convivem com o initramfs embutido no kernel
  if [ -L root/$d ]; then t=$(readlink -f root/$d); rm root/$d; mkdir root/$d; cp -a "$t/." root/$d/; fi
done
MODDEP=$(find sys -name modules.dep -type f | head -n1)
[ -n "$MODDEP" ] || { echo "ERRO: módulos não encontrados no SYSTEM"; exit 1; }
MODDIR=$(dirname "$MODDEP"); mkdir -p root/lib/modules root/lib/firmware
cp -a "$MODDIR" root/lib/modules/
find sys -type d -name firmware -path '*lib/firmware' | while read -r f; do cp -a "$f/." root/lib/firmware/; done
echo "módulos: $(basename "$MODDIR")"; du -sh root/lib/modules root/lib/firmware
"$BR/host/bin/aarch64-linux-gcc" -O2 -Wall -Wextra -o root/usr/bin/nexus-ui ../../ui/nexus-ui.c
install -m755 ../../system/nexus-init root/nexus-init
(cd root && find . | cpio -o -H newc -R 0:0 --quiet) >stage/nexus.cpio

ARGS=
for a in $(sed -nE 's/^[[:space:]]*(append|APPEND)[[:space:]]+//p' base-extlinux.conf | head -n1); do
  case $a in boot=*|disk=*|init=*|rdinit=*|quiet|splash*|ssh|textmode|systemd.*) ;; *) ARGS="$ARGS $a" ;; esac
done
[ -n "$ARGS" ] || ARGS=" console=ttyS0,115200"
printf 'default nexus\ntimeout 1\nlabel nexus\n  kernel /KERNEL\n  fdt /dtb.img\n  initrd /nexus.cpio\n  append%s rdinit=/nexus-init console=tty0 loglevel=7\n' "$ARGS" >stage/extlinux.conf
echo "NEXUS OS M1 $RAM base=$TAG" >stage/nexus.id
cat stage/extlinux.conf

echo "== imagem"
IMG=$OUT/NEXUS-OS-M1-RG34XXSP.img; MB=512
START=$P1S; [ "$START" -ge 32768 ] || START=32768
truncate -s $((START*512 + MB*1048576)) "$IMG"
printf 'label: dos\nlabel-id: 0x4e585553\nstart=%s, size=%s, type=c, bootable\n' "$START" $((MB*2048)) | sfdisk -q "$IMG"
truncate -s ${MB}M fat.img; mkfs.vfat -F 32 -n NEXUS fat.img
mmd -i fat.img ::/extlinux ::/games ::/logs
mcopy -i fat.img stage/KERNEL stage/dtb.img stage/dtb-v2-panel.img stage/nexus.cpio stage/nexus.id ::/
mcopy -i fat.img stage/extlinux.conf ::/extlinux/
dd if=fat.img of="$IMG" bs=512 seek="$START" conv=notrunc status=none
dd if=stage/uboot.bin of="$IMG" bs=512 seek=$((SPL/512)) conv=notrunc status=none
echo "$SPL $START" >layout.txt

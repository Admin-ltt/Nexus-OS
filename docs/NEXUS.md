# NEXUS OS M1

## Como a M1 é montada
| Parte | Origem |
| --- | --- |
| U-Boot, kernel, DTB `rg34xx-sp`, módulos, firmware | ROCKNIX H700, release 20261202 |
| Base do sistema | Buildroot 2026.11 (BusyBox, kmod) |
| Init e interface | NEXUS (`system/`, `ui/`) |

O sistema roda da RAM (initramfs externo, `rdinit=/nexus-init`). O cartão tem uma partição FAT32 com `games/` e `logs/`.

A troca em relação à Fase 1 (kernel oficial, sem tela) foi feita porque o kernel oficial não acende o painel.
Licenças: kernel e U-Boot são GPL-2.0; fontes em https://github.com/ROCKNIX/distribution/tree/20261202.
O firmware tem licenças próprias. Uso pessoal; antes de redistribuir a imagem, revise essas obrigações.

## Compilar
Envie a pasta (com `.github/`) a um repositório: Actions → "NEXUS OS M1" → Run workflow → DDR4.
Em um PC Linux: os mesmos comandos de `.github/workflows/build.yml`.

## Instalar e testar
1. Extraia o artefato e confira o SHA-256.
2. Grave em um **cartão separado** (EtchDroid no Android). Guarde o original sem mexer.
3. Cartão novo no TF1, ligue, espere até 1 minuto.
4. Teste: direcional, A, B, System Information (RAM perto de 1000 MiB), brilho, Terminal → `free -m`, Power → Desligar.

## Se falhar
| Sintoma | O que fazer |
| --- | --- |
| Tela preta e `logs/` vazio | o kernel não chegou ao init: compile com DDR3 |
| Tela preta ou embaralhada, com logs | renomeie `dtb-v2-panel.img` para `dtb.img` (guarde o anterior) |
| Botões sem efeito | envie `logs/boot.log` e `logs/ui.log`; segure Power para desligar |
| A e B trocados | envie `logs/ui.log` |

Recuperação: desligue e volte o cartão original. A imagem não grava na memória de outros discos.

## Implementado (no código; falta validar no aparelho)
Boot por initramfs, detecção de CPU/RAM, tela por DRM/KMS, botões, cartão, menu, Games (lista a pasta),
Settings (brilho), System Information, Terminal com teclado na tela, Power, logs.

## Pendente
Execução de jogos, áudio, Wi-Fi/Bluetooth configurados, suspensão e tampa, saves, atualização e rootfs próprio em partição.

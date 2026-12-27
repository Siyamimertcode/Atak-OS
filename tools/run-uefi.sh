#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
image=Atak-OS-A2-UEFI.img
if [ ! -f "$image" ]; then image="../obj/efi/$image"; fi
if [ ! -f "$image" ]; then
    echo "UEFI image missing. Extract the release or run make uefi." >&2
    exit 1
fi
display=(-display gtk,zoom-to-fit=on)
if [ "${ATAK_HEADLESS:-0}" = 1 ]; then display=(-display none); fi
if [ "${1:-}" = "--persistent" ]; then
    if [ ! -e AtakFS.img ]; then python3 atakfs.py AtakFS.img; fi
    if [ -L AtakFS.img ] || [ ! -f AtakFS.img ]; then exit 1; fi
    echo "Press N in the firmware menu to use AtakFS.img."
    display+=(-drive file=AtakFS.img,format=raw,if=none,id=data -device nvme,drive=data,serial=ATAKFS01)
fi
exec qemu-system-x86_64 -machine pc,vmport=on "${display[@]}" -name 'Atak OS A2 UEFI' -m 512M -nic none -serial stdio \
    -drive if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd \
    -drive if=pflash,format=raw,snapshot=on,file=/usr/share/OVMF/OVMF_VARS_4M.fd \
    -drive "file=$image,format=raw,snapshot=on"

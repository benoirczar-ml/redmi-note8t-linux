#!/bin/bash
# buduj.sh : pobiera Linuksa 7.4, naklada latki, buduje jadro, moduly i obraz boot (wynik w ./wynik)
# OPCJE="-DBEZ_EKRANU"        telefon z dotykiem, ale bez obrazu (ekran jako gladzik)
# OPCJE="-DBEZ_PODSWIETLENIA" uklad podswietlenia nie odpowiada
# OPCJE="-DPANEL_TIANMA"      panel Tianma (w Androidzie: getprop | grep panel, albo msm_drm.dsi_display0 w /proc/cmdline)
# Potrzebne: gcc-aarch64-linux-gnu flex bison libssl-dev libelf-dev bc cpio mkbootimg openssl git python3
set -e
T=$(cd "$(dirname "$0")" && pwd); S=$T/linux; O=$T/out; W=$T/wynik; BAZA=v7.4
export ARCH=arm64 CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
# bez nazwy uzytkownika i komputera w gotowym jadrze
export KBUILD_BUILD_USER=willow KBUILD_BUILD_HOST=build
mkdir -p "$O" "$W"
if [ ! -d "$S" ]; then
  git clone --depth 1 -b $BAZA https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git "$S"
  git -C "$S" -c user.name=willow -c user.email=willow@localhost am "$T"/latki/*.patch
fi
cd "$S"
cp "$T/konfiguracja/willow_defconfig" "$O/.config"
make O="$O" olddefconfig
make O="$O" -j"$(nproc)" Image.gz modules
rm -rf "$W/moduly"; make -s O="$O" INSTALL_MOD_PATH="$W/moduly" INSTALL_MOD_STRIP=1 modules_install
cpp $OPCJE -nostdinc -undef -D__DTS__ -x assembler-with-cpp -I arch/arm64/boot/dts/qcom -I include -I scripts/dtc/include-prefixes "$T/opis/willow-serwer.dts" | "$O/scripts/dtc/dtc" -q -I dts -O dtb -o "$W/willow.dtb" -
# initramfs: jeden skrypt i statyczny busybox dla arm64 (pakiet busybox-static:arm64)
[ -x "$T/initramfs/bin/busybox" ] || { echo "wloz statyczny busybox arm64 do initramfs/bin/busybox"; exit 1; }
(cd "$T/initramfs"; find . | cpio -o -H newc -R 0:0 2>/dev/null | gzip -9 > "$W/initramfs.gz")
C="console=tty0 loglevel=4 clk_ignore_unused pd_ignore_unused panic=10 fw_devlink.sync_state=disabled"
# zaslepka: pakiet mkbootimg z Ubuntu szuka modulu gki, ktorego nie zawiera
PYTHONPATH="$T/zaslepka" mkbootimg --header_version 2 --kernel "$O/arch/arm64/boot/Image.gz" --ramdisk "$W/initramfs.gz" --dtb "$W/willow.dtb" --base 0 --kernel_offset 0x8000 --ramdisk_offset 0x1000000 --second_offset 0 --tags_offset 0x100 --dtb_offset 0x1f00000 --pagesize 4096 --os_version 10.0.0 --os_patch_level 2022-01 --cmdline "$C" -o "$W/b.img"
python3 "$T/avb_stopka.py" "$W/b.img" "$W/willow-boot.img" boot; rm "$W/b.img"
echo "gotowe: $W/willow-boot.img i $W/moduly"

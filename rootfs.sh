#!/bin/bash
# rootfs.sh KLUCZ.pub : Ubuntu 24.04 arm64 dla telefonu -> wynik/rootfs.tar (po wynik z buduj.sh). Potrzebne: mmdebstrap, qemu-user-static, sudo
set -e
[ -f "$1" ] || { echo "podaj swoj klucz publiczny SSH"; exit 1; }
T=$(cd "$(dirname "$0")" && pwd); W=$T/wynik; D=$(mktemp -d); K=$(readlink -f "$1"); mkdir -p "$W"
cp -a "$T/telefon/." "$D/"; mkdir -p "$D/root/.ssh"; cp "$K" "$D/root/.ssh/authorized_keys"; chmod 700 "$D/root/.ssh"; chmod 600 "$D/root/.ssh/authorized_keys"
[ -d "$W/moduly/lib/modules" ] && { mkdir -p "$D/usr/lib"; cp -a "$W/moduly/lib/modules" "$D/usr/lib/"; find "$D/usr/lib/modules" -name build -type l -delete; }
echo 'LABEL=willow-emmc / ext4 noatime,errors=remount-ro 0 1' > "$D/etc/fstab"
echo willow > "$D/etc/hostname"; printf '127.0.0.1 localhost\n127.0.1.1 willow\n' > "$D/etc/hosts"
sudo mmdebstrap --mode=root --arch=arm64 --variant=minbase --components=main,universe \
 --include=systemd,systemd-sysv,systemd-resolved,udev,dbus,kmod,openssh-server,iproute2,iputils-ping,wpasupplicant,iw,wireless-regdb,ca-certificates,curl,nano,less,htop,btop,python3-minimal,python3-numpy,python3-pil,python3-xlib,locales-all,qrtr-tools,rmtfs,tqftpserv,libqmi-utils,e2fsprogs,cloud-guest-utils,sudo,bash-completion,systemd-timesyncd,gcc,libc6-dev,bluez,alsa-utils,v4l-utils,ffmpeg,gstreamer1.0-tools,gstreamer1.0-plugins-good,gstreamer1.0-plugins-bad,xvfb,openbox,tint2,xterm,fonts-dejavu-core,x11-xserver-utils,x11-xkb-utils \
 --customize-hook="sync-in $D /" \
 --customize-hook='chown -R root:root "$1/root" "$1/etc" "$1/usr/local"' \
 --customize-hook='chroot "$1" gcc -O3 -o /usr/local/bin/ekran-h264 /usr/local/src/ekran-h264.c; chroot "$1" gcc -O3 -o /usr/local/bin/ekran-nv12 /usr/local/src/ekran-nv12.c; chroot "$1" gcc -O2 -o /usr/local/bin/ekran-przycisk /usr/local/src/ekran-przycisk.c' \
 --customize-hook='chroot "$1" systemctl enable usb-siec systemd-networkd systemd-resolved ssh serial-getty@ttyGS0 systemd-timesyncd wpa_supplicant@wlan0 willow-radio willow-straznik willow-zegar willow-zegar-zapis.timer willow-dzwiek willow-wejscie willow-przycisk klucze-ssh' \
 --customize-hook='for m in "$1"/usr/lib/modules/*; do chroot "$1" depmod -a "$(basename "$m")"; done' \
 --customize-hook='chroot "$1" passwd -l root; rm -f "$1"/etc/ssh/ssh_host_*' \
 noble "$W/rootfs.tar" "deb http://ports.ubuntu.com/ubuntu-ports noble main universe" "deb http://ports.ubuntu.com/ubuntu-ports noble-updates main universe" "deb http://ports.ubuntu.com/ubuntu-ports noble-security main universe"
sudo chown "$(id -u)" "$W/rootfs.tar"; rm -rf "$D"; echo "gotowe: $W/rootfs.tar"

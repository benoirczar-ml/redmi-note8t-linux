#!/bin/bash
# obraz.sh : gotowy obraz do wgrania przez fastboot (Debian 13), po buduj.sh -> wynik/obraz/
# Debian, bo przerobionego Ubuntu nie wolno rozdawac bez umowy z Canonical. Bez zamknietych plikow Xiaomi.
# Potrzebne: mmdebstrap, qemu-user-static, sudo, img2simg, gcc-aarch64-linux-gnu, debian-archive-keyring
set -e
T=$(cd "$(dirname "$0")" && pwd); W=$T/wynik; X=$W/obraz; D=$(mktemp -d); mkdir -p "$X"; Y=$T/system-obrazu
export SOURCE_DATE_EPOCH=$(git -C "$T" log -1 --format=%ct 2>/dev/null || date +%s)
[ -d "$W/moduly/lib/modules" ] || { echo "najpierw ./buduj.sh"; exit 1; }
cp -a "$T/telefon/." "$D/"; mkdir -p "$D"/{root,usr/lib,etc/default,var/lib/willow,usr/local/bin,usr/local/sbin,etc/systemd/journald.conf.d}
cp -a "$W/moduly/lib/modules" "$D/usr/lib/"; find "$D/usr/lib/modules" -name build -type l -delete
for p in ekran-h264:-O3 ekran-nv12:-O3 ekran-przycisk:-O2; do aarch64-linux-gnu-gcc ${p#*:} -o "$D/usr/local/bin/${p%:*}" "$D/usr/local/src/${p%:*}.c"; done
install -m755 "$Y/willow-first-boot" "$D/usr/local/sbin/"; install -m755 "$Y/willow-wifi" "$Y/willow-fastboot" "$D/usr/local/bin/"; ln -sf willow-wifi "$D/usr/local/bin/willow-setup"; mkdir -p "$D/etc/profile.d"; install -m644 "$Y/profile.sh" "$D/etc/profile.d/willow-setup.sh"
cat > "$D/etc/systemd/system/willow-first-boot.service" <<E
[Unit]
Description=First start: file system size and closed files from this phone
ConditionPathExists=!/var/lib/willow/firmware-done
Wants=systemd-udev-settle.service
After=systemd-udev-settle.service local-fs.target
Before=willow-radio.service willow-dzwiek.service rmtfs.service tqftpserv.service
[Service]
Type=oneshot
ExecStart=/usr/local/sbin/willow-first-boot
TimeoutStartSec=600
[Install]
WantedBy=multi-user.target
E
mkdir -p "$D/etc/sysctl.d"; printf 'kernel.printk = 3 4 1 7\n' > "$D/etc/sysctl.d/90-willow.conf"
echo 'LABEL=willow-emmc / ext4 noatime,errors=remount-ro 0 1' > "$D/etc/fstab"
echo LANG=C.UTF-8 > "$D/etc/default/locale"
echo willow > "$D/etc/hostname"; printf '127.0.0.1 localhost\n127.0.1.1 willow\n' > "$D/etc/hosts"
# haslo dziala tylko po kablu USB i trzeba je zmienic przy pierwszym logowaniu; po WiFi tylko klucze
cat > "$D/etc/ssh/sshd_config.d/willow.conf" <<E
PermitRootLogin prohibit-password
PasswordAuthentication no
Match LocalAddress 192.168.7.2 Address 192.168.7.0/24
    PermitRootLogin yes
    PasswordAuthentication yes
E
printf 'ctrl_interface=DIR=/run/wpa_supplicant\nupdate_config=0\ncountry=US\n' > "$D/etc/wpa_supplicant/wpa_supplicant-wlan0.conf"; chmod 600 "$D/etc/wpa_supplicant/wpa_supplicant-wlan0.conf"
printf '[Journal]\nSystemMaxUse=200M\n' > "$D/etc/systemd/journald.conf.d/willow.conf"
sed -i 's/setxkbmap pl/setxkbmap "${KEYMAP:-us}"/' "$D/usr/local/bin/willow-pulpit"; sed -i 's/Ubuntu na Redmi Note 8T, obraz przez Miracast/Linux on the Redmi Note 8T, picture over Miracast/' "$D/usr/local/bin/pulpit-okna"
install -m644 "$Y/issue" "$D/etc/issue"
# klawiatura na ekranie dla konsoli
aarch64-linux-gnu-gcc -O2 -static -s -o "$D/usr/local/bin/willow-keyboard" "$Y/willow-keyboard.c"
install -m644 "$Y/willow-keyboard.service" "$Y/willow-usb-login.service" "$D/etc/systemd/system/"
mkdir -p "$D/etc/systemd/system/multi-user.target.wants"
ln -sf /etc/systemd/system/willow-keyboard.service "$D/etc/systemd/system/multi-user.target.wants/"
ln -sf /etc/systemd/system/willow-usb-login.service "$D/etc/systemd/system/multi-user.target.wants/"
cat > "$D/etc/motd" <<E

  Linux on the Redmi Note 8T   https://github.com/benoirczar-ml/redmi-note8t-linux
  willow-setup   WiFi, time zone, battery       willow-wifi   another network
  Over WiFi only SSH keys are accepted: ssh-copy-id root@192.168.7.2 on your computer
  willow-fastboot   restart into fastboot       dzwiek kalibruj   tune the speaker once
  First start:  /var/lib/willow/first-boot.log

E
# wpa_supplicant startuje dopiero, gdy jest wlan0 (robi to willow-straznik); wlaczony na stale wstrzymywalby logowanie o 90 s, gdy WiFi nie wstanie
P=systemd,systemd-sysv,systemd-resolved,systemd-timesyncd,udev,dbus,kmod,openssh-server,iproute2,iputils-ping,wpasupplicant,iw,wireless-regdb,ca-certificates,curl,nano,less,htop,btop,python3,python3-numpy,python3-pil,python3-xlib,locales-all,qrtr-tools,rmtfs,tqftpserv,libqmi-utils,e2fsprogs,sudo,bash-completion,bluez,alsa-utils,v4l-utils,ffmpeg,gstreamer1.0-tools,gstreamer1.0-plugins-good,gstreamer1.0-plugins-bad,xvfb,openbox,tint2,xterm,fonts-dejavu-core,x11-xserver-utils,x11-xkb-utils,procps,file,hexagonrpcd
sudo SOURCE_DATE_EPOCH=$SOURCE_DATE_EPOCH mmdebstrap --mode=root --arch=arm64 --variant=minbase --components=main --keyring=/usr/share/keyrings/debian-archive-keyring.gpg --include=$P,tzdata \
 --aptopt='Acquire::Languages "none"' --aptopt='APT::Install-Recommends "false"' \
 --customize-hook="sync-in $D /" \
 --customize-hook='chown -R root:root "$1/root" "$1/etc/ssh" "$1/etc/systemd" "$1/etc/udev" "$1/etc/modprobe.d" "$1/etc/wpa_supplicant" "$1/usr/local" "$1/usr/lib/modules" "$1"/etc/fstab "$1"/etc/host* "$1"/etc/motd; chmod 755 "$1" "$1/etc" "$1/usr" "$1/usr/lib" "$1/var" "$1/var/lib"; chmod 700 "$1/root"; chmod -R g-w "$1/etc" "$1/usr/local" "$1/usr/lib/modules"' \
 --customize-hook='d=$(mktemp -d); (cd $d; curl -sfO http://deb.debian.org/debian/pool/non-free-firmware/f/firmware-nonfree/firmware-qcom-soc_20250410-2_all.deb; dpkg-deb -x *.deb x); mkdir -p "$1/usr/lib/firmware/qcom" "$1/usr/share/doc/a630_sqe"; cp $d/x/usr/lib/firmware/qcom/a630_sqe.fw "$1/usr/lib/firmware/qcom/"; cp $d/x/usr/share/doc/firmware-qcom-soc/copyright "$1/usr/share/doc/a630_sqe/"; rm -rf $d' \
 --customize-hook='chroot "$1" systemctl enable usb-siec systemd-networkd systemd-resolved ssh systemd-timesyncd willow-radio willow-straznik willow-zegar willow-zegar-zapis.timer willow-dzwiek willow-przycisk willow-czujniki klucze-ssh willow-first-boot' \
 --customize-hook='ln -sf /usr/libexec/hexagonrpc/hexagonrpcd "$1/usr/local/bin/hexagonrpcd"; chroot "$1" systemctl mask hexagonrpcd.service hexagonrpcd-suspend.service hexagonrpcd-resume.service' \
 --customize-hook='chroot "$1" systemctl disable wpa_supplicant.service 2>/dev/null; chroot "$1" systemctl set-default multi-user.target' \
 --customize-hook='for m in "$1"/usr/lib/modules/*; do chroot "$1" depmod -a "$(basename "$m")"; done' \
 --customize-hook='echo root:willow | chroot "$1" chpasswd; chroot "$1" chage -d 0 root' \
 --customize-hook='chroot "$1" dpkg-query -W > "'"$X"'/packages.txt"' \
 --customize-hook='rm -f "$1"/etc/ssh/ssh_host_* "$1"/var/lib/systemd/random-seed "$1"/var/lib/dbus/machine-id "$1"/etc/resolv.conf "$1"/var/log/*.log "$1"/var/log/apt/*; : > "$1/etc/machine-id"; ln -s /run/systemd/resolve/stub-resolv.conf "$1/etc/resolv.conf"' \
 trixie "$W/obraz.tar" "deb http://deb.debian.org/debian trixie main" "deb http://deb.debian.org/debian trixie-updates main" "deb http://security.debian.org/debian-security trixie-security main"
R=$(mktemp -d); sudo tar -C "$R" --xattrs --xattrs-include='*' --numeric-owner -xpf "$W/obraz.tar"
sudo rm -rf "$R"/dev/* ; M=$(sudo du -sm "$R" | cut -f1); echo "zawartosc: $M MB"
rm -f "$X/userdata.raw"; truncate -s $((M * 112 / 100 + 300))M "$X/userdata.raw"
sudo mke2fs -q -t ext4 -L willow-emmc -b 4096 -m 1 -E lazy_itable_init=0,resize=33554432 -d "$R" "$X/userdata.raw"; sudo chown "$(id -u)" "$X"/*
e2fsck -fn "$X/userdata.raw" | tail -1; img2simg "$X/userdata.raw" "$X/userdata.img"
sudo rm -rf "$R" "$D"; ls -la "$X"; echo OBRAZ GOTOWY

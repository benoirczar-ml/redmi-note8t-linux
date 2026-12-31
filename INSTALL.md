# Ready-made image for the Redmi Note 8T (willow)

> **Read this first.** Flashing erases Android and all data on the phone. A mistake with the partitions can take cellular service away from the phone for good. You do this at your own risk.
>
> **State of this image:** flashed from scratch to one real Redmi Note 8T (EBBG panel). Screen, touch, WiFi, Bluetooth, speaker, sensors and the rear cameras were checked there. The Tianma boot image has never been tried on a phone.

Only for the **Redmi Note 8T (willow)** with an unlocked bootloader and an **EBBG** or **Tianma** panel. Huaxing panels (FT8719) are not supported.

| File | What it is |
|---|---|
| `boot-ebbg.img`, `boot-tianma.img` | Linux 7.4 with our patches, one per panel type |
| `dtbo-empty.img` | zeros, so that the bootloader does not apply the factory overlays |
| `userdata.img` | Debian 13 with the tools from this repository |
| `packages.txt` | Debian packages in the image and their versions |
| `SHA256SUMS` | check sums |

There are no closed files from Xiaomi or Qualcomm in here except `a630_sqe.fw`, which may be redistributed (license in `/usr/share/doc/a630_sqe`). The rest is copied from **your own phone** at the first start.

## 1. Before you start

1. Unlock the bootloader with Mi Unlock. This erases the phone.
2. Start Android once and find your panel type: `adb shell getprop | grep -i panel`, or look for `dsi_` in `/proc/cmdline`.
3. **Make a full copy of all partitions** with TWRP and keep it off the phone. `fastboot boot twrp.img` does not work on this bootloader, and MIUI puts its own recovery back every time it starts. So run `fastboot flash recovery twrp.img` and go straight from fastboot to TWRP: hold power and volume **up** until it shows up. `modemst1`, `modemst2`, `fsg` and `persist` hold the IMEI and the calibration of this very phone. Never publish them and never write them to another phone.
4. Download the factory ROM for your version, so that you have a way back.
5. Check the files: `sha256sum -c SHA256SUMS`

## 2. Flash

Hold power and volume down until the fastboot logo shows up, connect USB, then:

```
fastboot getvar product                  # must say willow
fastboot flash dtbo dtbo-empty.img
fastboot flash boot boot-ebbg.img        # or boot-tianma.img
fastboot flash userdata userdata.img
fastboot reboot
```

Do **not** use `fastboot erase dtbo`, do not lock the bootloader and do not touch `modem`, `vendor`, `dsp`, `bluetooth` or `persist`: the system reads its closed files from them.

## 3. First start

The phone grows the file system, copies the closed files and restarts once by itself. Give it about two minutes. Then log in

- on the phone, with the on-screen keyboard, or
- from a computer over the USB cable: `ssh root@192.168.7.2`

Login `root`, password `willow`. It asks for the old password again and then twice for a new one. After that a short assistant sets up WiFi, the time zone and the 80 % charge limit; `willow-setup` starts it again.

The password works on the phone and over the USB cable only. Over WiFi the phone accepts SSH keys only: `ssh-copy-id root@192.168.7.2` on your computer.

The speaker is protected by measuring its temperature. Phones without a factory calibration use the value of an average speaker; run `dzwiek kalibruj` once with a cold phone (ten seconds of a quiet tone) and restart.

`willow-fastboot` restarts the phone into fastboot without the buttons.

If WiFi does not come up, look at `/var/lib/willow/first-boot.log`.

`journalctl` shows `[Firmware Bug]: Kernel image misaligned at boot, please fix your bootloader!`. This is harmless and there is nothing to fix: the Xiaomi bootloader has a fixed load address and Linux copes with it.

## Different parts in the same model

Xiaomi built this phone with parts from several makers. Known here: wide camera S5K4H7 or OV8856, macro camera OV02A10 or GC2375H. A camera without a driver is reported as `sensor ... is missing` in `dmesg`, the others keep working. Please open an issue with that line.

## Source code

The kernel is Linux 7.4 from kernel.org with the patches and the configuration from https://github.com/benoirczar-ml/redmi-note8t-linux, built with `buduj.sh`; the system is made by `obraz.sh`. The busybox in the boot image is `busybox-static` 1:1.37.0-6 from Debian 13. The sources of all Debian packages are at https://snapshot.debian.org under the versions listed in `packages.txt`.

This is not an official Debian, Xiaomi or Qualcomm product.

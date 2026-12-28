# Linux on the Redmi Note 8T (willow)

Plain Linux 7.4 from kernel.org and Ubuntu 24.04 running straight from the storage of a Xiaomi Redmi Note 8T. No Android, no vendor kernel, no container.

*Polski: [README.pl.md](README.pl.md)*. Scripts and their comments are in Polish.

> **Warning.** Installing this erases Android and all data, and a mistake with the partitions can take cellular service away from the phone for good. You do this at your own risk. The steps come from notes taken on one phone and **nobody has followed them from scratch yet**.

## What works

Tested on one phone (EBBG panel).

| Part | State |
|---|---|
| CPU, frequency scaling, temperatures | works |
| 5 GHz WiFi | works, about 100 Mbit/s, with PMF |
| Bluetooth, NFC (reading), infrared, flashlight | works |
| USB network and console | works |
| Battery, charging, charge limit | works; above the limit the cable powers the phone and the battery rests |
| Adreno 610 GPU | works |
| Hardware video (H.264, HEVC, VP9) | works; use GStreamer, not ffmpeg's `h264_v4l2m2m` |
| Cameras (5) | take photos with automatic exposure and colors; the main one runs on 2 of its 4 lanes on the test phone (15 fps) |
| Speaker with protection, earpiece, microphones | works |
| Accelerometer, gyroscope, compass, light | works; the compass needs calibration |
| Proximity sensor | readable, but always says "near" on the test phone, just as it did in Android |
| GPS | works (GPS and GLONASS) |
| LTE: registration, USSD, receiving SMS, data | works with limits |
| Desktop on a TV (Miracast) | works, 1080p30 |
| Touch | works, also as a touchpad for the desktop on a TV |
| Display | works; the picture was checked with a flashlight, because the test phone has a broken backlight circuit |
| **Backlight** | driver written, **untested** |
| Vibration, headphone jack, voice calls | not working or untested |
| Fingerprint reader | does not work, needs closed software |

Panels: EBBG and Tianma (both NT36672A). The third variant, Huaxing FT8719, is not supported.

## Size and power use

Measured on the phone, averaged over a minute, running from the battery, WiFi on, cellular radio off.

| State | CPU (whole chip) | Memory in use | Power | On battery (80%, estimate) |
|---|---|---|---|---|
| Server, screen off | 0.2% | 308 MB | 0.29 W | about 42 h |
| Server, screen on | 0.3% | 309 MB | 0.59 W | about 21 h |
| 1080p desktop on a TV, phone screen off | 3.5% | 487 MB | 0.70 W | about 17 h |

- The system has 3.5 GB of memory and 48 GB of storage to work with.
- The figure with the screen on is **without backlight**, which does not work on the test phone. With a working one it will be clearly higher.
- Battery time is calculated for the factory capacity of 4000 mAh. A worn battery lasts less.
- The hottest spot was at 37 °C in all three states.
- **Storage:** 3 GB including tools, desktop and compiler, of which 0.9 GB is the journal and the `apt` cache and can be cleared.
- **Boot:** 27 seconds, 3.5 s of it the kernel. Most of the rest is starting the modem, which WiFi depends on.

## What was done and how it works

Mainline Linux already knew this chip (Snapdragon 665, SM6125) and had a basic description of the phone. Drivers for most of the parts on the board were missing or had bugs. Hence 31 patches, a hardware description (`opis/willow-serwer.dts`) and scripts for Ubuntu.

### Boot
The Xiaomi bootloader starts our kernel from the `boot` partition the way it would start Android. A small init script finds the Ubuntu partition, write-protects all the others and hands over to plain systemd. From there it is ordinary Ubuntu: `apt`, SSH, services.

### WiFi and modem
The WiFi chip has no processor of its own; its firmware runs on the modem. So the modem starts first and WiFi second, and the `willow-straznik` service brings both back after a crash.

Four things were fixed in `ath10k`. The main one: on networks with management frame protection (PMF) the driver did not tell the chip about it. Block ack requests went out unencrypted, the router dropped them, and transmission stopped for 0.3 s in every 1.3 s.

| | Before | After |
|---|---|---|
| Latency to the router | about 10 ms, peaks of 160 ms | 1 ms |
| Sending | 22 Mbit/s | 104 Mbit/s |
| Receiving | 30 Mbit/s | 126 Mbit/s |

Mobile data goes through the IPA block, which gained support for this chip.

### Display and touch
- **Supplies:** a new driver for the LCDB converter in the PMI632 gives the panel +5.5 V and −5.5 V.
- **Panel:** the existing NT36672A driver gained the two panels of this phone, EBBG and Tianma.
- **Black screen:** the display controller fetched the next frame too early and choked the link on the very first one. Turning that head start off gave a steady 60 fps.
- **Touch:** a new SPI driver. The controller has no permanent memory, so it is given its firmware on every power up and comes back together with the panel.
- **Backlight:** a driver for the KTD3136/KTD3137 and the LM3697 used in their place.

`ekran-stan` reads the link registers and tells whether a picture is flowing even when the screen is dark.

### Sound
Sound goes through a separate processor (ADSP), and a MAX98937 amplifier with its own new driver feeds the speaker. The vendor algorithm in the ADSP protects the speaker: it keeps measuring the coil resistance and derives the temperature from it. **Without working protection the driver refuses to play.** At full volume the coil settled at 82 °C against a limit of 95 °C.

### Cameras
Three sensors (S5KGM1, OV13855, S5K4H7) got new drivers and the two OV02A10 a corrected existing one. The capture path was fixed too, because pairs of cameras share one input. The `zdjecie` script turns the raw image into a photo: it picks exposure, focus and colors, averages frames and rotates the result by the accelerometer.

### Video and TV
The Venus encoder and decoder work in hardware. `tv-ekran` is a Miracast sender of our own: it sets up WiFi Direct with the TV and sends the desktop or a film in 1080p. The desktop is processed only when something on it changes, so it takes about 3% of the CPU.

`gladzik` turns the phone screen into a mouse: moving, clicking, dragging, two-finger scrolling and right click.

### Battery
A new PMI632 charging driver matches the current to the source (500 mA from a USB port, up to 1500 mA from a charger) and to the battery temperature. At the limit, 80% for example, the cable powers the phone and no current flows through the battery. When the battery is empty the system shuts itself down.

### The rest
- **Sensors** are handled by the ADSP; the `czujniki` command reads them.
- **GPS** runs in the modem, without internet. The first fix took 6.5 minutes by a window, the next one a second.
- **Power button:** a short press turns the screen off and on, holding it for 5 seconds shuts the phone down.
- **USB** switches by itself between a network link to a computer and host mode for keyboards and card readers.

## Closed files

This repository is **not enough** on its own. The firmware for the modem, WiFi, audio DSP, touch and GPU and the register settings of three cameras belong to Qualcomm and Xiaomi, so they are not here. `willow-firmware` copies it from the partitions of your own phone, read-only. The exception is `qcom/a630_sqe.fw`, which comes from [linux-firmware](https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git).

So leave the `modem`, `vendor`, `dsp`, `bluetooth` and `persist` partitions alone.

## Building

```
./buduj.sh                    # kernel, modules, boot image
./rootfs.sh ~/.ssh/key.pub    # Ubuntu
```

Hardware variants, for example `OPCJE="-DBEZ_EKRANU" ./buduj.sh`:

| Option | For |
|---|---|
| *(none)* | a healthy phone with the EBBG panel |
| `-DPANEL_TIANMA` | the Tianma panel |
| `-DBEZ_PODSWIETLENIA` | the backlight chip does not answer |
| `-DBEZ_EKRANU` | touch works but there is no picture: the screen becomes a touchpad for the desktop on a TV |

## Installing, in short

1. Unlock the bootloader (Mi Unlock) and flash TWRP to `recovery`.
2. **Back up every partition** and keep the copy off the phone. `modemst1`, `modemst2`, `fsg` and `persist` hold the IMEI and calibration of that very phone: do not publish them and do not write them to another one.
3. From TWRP, format `userdata` as ext4 with the label `willow-emmc` and unpack `rootfs.tar` onto it.
4. Put your network into `/etc/wpa_supplicant/wpa_supplicant-wlan0.conf` (there is an example next to it).
5. Zero the `dtbo` partition (back it up first), because the bootloader applies the vendor overlays from it, and flash `willow-boot.img` to `boot`.
6. After it starts, connect USB: `ssh root@192.168.7.2`. Run `willow-firmware`, add `a630_sqe.fw` and reboot.

The init script write-protects every partition except the system one. The modem gets its data through `rmtfs` in read-only mode.

## Commands on the phone

`ladowanie 80` (charge limit), `tv-ekran` (desktop on a TV), `gladzik wlacz` (screen as touchpad), `dzwiek glosnik cicho|normalnie|pelna` (speaker), `zdjecie glowny file.jpg` (photo), `ekran-stan` (display link state), `gps-sprawdz`, `siec-sprawdz`, `czujniki` (sensors).

Sensors also need `hexagonrpcd` from [hexagonrpc](https://github.com/linux-msm/hexagonrpc).

## Credits

- **[Huabin1010, ginkgo-mainline-linux](https://github.com/Huabin1010/ginkgo-mainline-linux)** (GPL-2.0): Linux on the twin Redmi Note 8. Our first attempts started from its image. The base of the kernel configuration, the cause of the black screen and its fix, and one backlight setting come from that work.
- **Barnabas Czeman** and **Gabriel Gonzales**: the Redmi Note 8 and 8T device trees in mainline Linux, which ours builds on.
- **Vladimir Zapolskiy (Linaro)**: the S5KJN1 sensor driver that the three camera drivers are derived from.
- **Xiaomi**: the `ginkgo-q-oss` kernel sources (GPL), which show how to drive touch, charging, display bias and backlight.
- **linux-msm** and the Linux authors: everything else.

## How it was made

The project is run by [benoirczar-ml](https://github.com/benoirczar-ml): the idea, the hardware, the decisions and the testing on a real phone. Most of the code and documentation was written for him by Claude, an AI assistant made by Anthropic.

## License

GPL-2.0, for the kernel patches and the scripts alike.

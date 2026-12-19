<!-- SPDX-License-Identifier: MIT -->
# Xiaomi Mi 10T / Mi 10T Pro (apollo) bring-up notes

**Status: built, never run on a phone.** Everything marked [P] is what another
port reports for the Mi 10T, not something seen here. The Mi 10T Pro is said to
share the board; nobody has confirmed it.

## Sources

- [Clap404/pmos-xiaomi-apollo](https://github.com/Clap404/pmos-xiaomi-apollo)
  (postmarketOS, commit 9984e92): the device tree, panel, touch and modem
  drivers, kernel patches and config (GPL-2.0), and the firmware and audio
  scripts (MIT). Copied into `kernel/` unchanged except `mhi_sahara.c`
  (reads a file as well as a block device) and the DT's SLPI, haptics and
  NFC nodes; our
  options are in `kernel/apollo.config`. The modem userspace, call
  calibration and three ModemManager patches come from there too.
- Omamobile's OnePlus 8T port (PR #1138, MIT): the image packer, display
  hand-over and USB files.
- The kernel tree: postmarketOS's SM8250 fork, tag `sm8250-7.2.0_git20261010`,
  pinned by SHA-512 in `kernel/build`.

## The phone

- One set of boot partitions, no A/B slots. Stock can't stay beside this; the
  way back is fastboot and Xiaomi's fastboot ROM.
- The bootloader [P] takes a header v2 `boot.img` with the DTB at 0x01f00000,
  refuses a kernel that starts with EFI's `MZ` (the build puts a nop there),
  and applies the stock `dtbo` to our DTB, so the DTB carries a dummy for every
  label the overlay names (`sm8250-xiaomi-apollo-abl.dtsi`). **Keep stock's
  dtbo, super and recovery**: firmware is copied from them.
- The other port flashes `vbmeta` with the disable flags [P]. Whether this
  phone's unlocked bootloader takes our `boot` with stock's `vbmeta` is
  untested: try that first.

## Storage guard

The shared init sets every partition but `userdata` read-only. `boot` is
written only from fastboot. `INITRAMFS_USB_RECOVERY=no`: with one slot, the
init's crash when no USB host appears would loop for ever.

## The modem: off until switched on, NV never written

The SDX55M keeps its EFS (radio identity and calibration) in `mdm1m9kefs*`.
On Android its EFS sync writes them back. Here they stay read-only like every
other NV partition, as on Omamobile's S20 FE port: the modem boots from copies
in `/var/lib/omamobile-apollo/modem/efs` (`mhi_sahara` reads a file as well as
a block device), and `apollo-efs-sync` answers the EFS syncs into those
copies, keeping the generation before as `NAME.prev`.

`sdx55m_pon` and `mhi_sahara` stay blacklisted; `apollo-modem start` loads them.
To switch on, after `tools/nv-backup -d apollo DIR` on the computer:

    scp DIR/SHA256SUMS phone:/tmp/ && ssh phone sudo apollo-modem enable /tmp/SHA256SUMS

`enable` refuses unless every `NV_PARTS` partition is in the sums and still
matches them, copies `mdm1m9kefs1-3` and `mdmddr`, checks the copies against
the sums and enables `apollo-modem.service`. That wants `apollo-efs-sync`,
`tqftpserv` (service 4096 version 3, `modem_pr` beside the ADSP firmware),
`msm-modem-uim-selection`, ModemManager, `81voltd` (VoLTE) and `q6voiced`
(call audio). `apollo-modem disable` switches off; the copies stay.

## Prepared, not yet switched on

Each is off in the image and gets switched on one per boot, on the phone.
[P] = works on the other port, not seen here.

| Feature | Pieces | Switch on |
| --- | --- | --- |
| Calls, texts, data [P] | `apollo-modem`, packages `modemmanager` (1.24.2 + Clap404's QRTR/mhi_net patches), `msm-modem-uim-selection`, `81voltd`, `qrtr`, `tqftpserv` | `apollo-modem enable SHA256SUMS` |
| Call audio [P] | `Voice Call` UCM verb, `q6voiced` (card `X10T`, device 2), call calibration from the vendor ACDB (`apollo-voicecal`: `Forte_*` on Global V14.0.4.0, `Tutu_*` on Clap404's EEA phone, same device pairs), callaudiod | comes with the modem |
| Sensors | SLPI enabled in the DT without its firmware; first boot stages the firmware and the vendor sensor configuration; `hexagonrpcd` (tree in `/var/lib/omamobile-apollo/sensors`, registry copied from persist), iio-sensor-proxy with libssc | `apollo-sensors enable` |
| Vibration | AW8697 on i2c11 0x5a (reset gpio 130, irq gpio 129) driven by the pmOS tree's `aw8695-haptics`, as on the OnePlus 8T, with Xiaomi's values; module blacklisted; feedbackd rule | `apollo-vibration enable` |
| NFC (a try) | SN100U on i2c1 0x28 with mainline `nxp-nci` on Xiaomi's pins, as the OnePlus 8T does; module blacklisted; neard | `apollo-nfc enable` |
| GPS | in the SDX55M: GeoClue's modem source reads it through ModemManager while an app wants an exact position; `omamobile-gnss` (the quick settings' Location tile, same commands as Omamobile's) turns that source and the GeoClue agent on and unlocks the modem's GPS engine (QMI LOC Set Engine Lock: none, kept in the EFS copies), at once and at every modem start | the Location tile, or `omamobile-gnss on` (needs the modem on) |
| Clock across restarts | the PM8150 RTC can't be set from Linux; `apollo-rtc` keeps the offset on userdata (saved at network sync, hourly, at shutdown) | `systemctl enable apollo-rtc.service` |

Still missing: proximity (Elliptic Labs ultrasound: proprietary, so the
screen has to go off in a call another way), fingerprint (goodix/fpc) and
camera.

GPS, to check on the phone: ModemManager only offers location while the
modem is enabled, so with no SIM there may be no GPS; the first fix is a cold
start (no assistance data yet: no time injection, XTRA or SUPL), so test it
outdoors and allow several minutes; `omamobile-gnss force` then
`mmcli -m any --location-get` shows the NMEA without an app.

Not yet done against the other port: tqftpserv's "unlink" option. Upstream
ignores it and opens the file for writing instead; if the journal shows the
modem's unlink requests, add Clap404's tqftpserv patch.

## Build

    WORK=DIR device/apollo/kernel/build
    DEVICE=apollo KERNEL_OUT=DIR/out bin/omamobile initramfs
    KERNEL_OUT=DIR/out device/apollo/build-images
    tools/local-key-init apollo
    tools/fetch-published --channel stable PKGS
    tools/build-packages --local apollo --import PKGS packages/omamobile-device-apollo
    KERNEL_OUT=DIR/out tools/build-rootfs --local apollo --allow-missing "mesa vulkan-panfrost"

Take `mesa`, `vulkan-panfrost` and `vulkan-mesa-implicit-layers` out of PKGS
first: Omamobile's Mesa has no Adreno driver, and would win over Arch Linux
ARM's. The device package asks for `mesa>=1:26.3`, so an image with the wrong one
doesn't build.

`device/apollo/personalise ROOT.img.zst OUTDIR` adds the owner's name, PIN and
Wi-Fi and writes `userdata.img`.

## Seen in QEMU (`device/apollo/vm`), never on the phone

The guard holds (persist, EFS and boot read-only). First boot finishes, the
firewall is up and no unit fails. The second boot comes up on the lock screen;
a wrong PIN is refused, the right one opens the home screen. This says nothing
about the panel, touch, GPU, Wi-Fi, sound or the bootloader.

## Checked against Xiaomi's own ROMs, off the phone

V14.0.3.0.SJDEUXM (EEA) and V14.0.4.0.SJDMIXM (Global), each for all of it.
The order of overlays in `dtbo` differs between them; ABL picks by board-id.

- `boot.img`: same header version, page size and addresses as stock's, same OS
  version and patch level, and it fits the 128 MiB partition.
- The one `apollo` overlay in stock's `dtbo` applies to our DTB and changes
  nothing outside `xiaomi-dtbo-dummies`.
- Every partition `device.conf` backs up is in the GPT, once.
- First boot in QEMU with stock's modem, bluetooth, super and recovery: all the
  firmware is copied, the touch firmware by its known SHA-256.
- Lock screen in QEMU: a wrong PIN is refused, the right one opens it. Keys sent
  faster than the loaded VM draws were lost; one every few seconds all land.
- `tools/nv-backup` from `boot-probe.img` in QEMU: copies match byte for byte, a
  write to an EFS stand-in is refused, and so is another phone.

## First time on the phone

With the bootloader unlocked and the phone in fastboot:

1. `fastboot getvar product` must say `apollo`. Anything else: stop.
2. `fastboot boot boot-probe.img` writes nothing. If the bootloader refuses it,
   stop and decide again: the next step would be to flash `boot`.
3. Over USB (172.16.42.1), read the partition list and back up (gate 2).
4. Only then `boot` and `userdata`, each with the owner's yes.

This build replaces Android, by the owner's choice (2026-12-17). If the
bootloader refuses `boot` with stock's `vbmeta`, flash Xiaomi's own `vbmeta`
with `--disable-verity --disable-verification`.

Never written, in any build:
- `persist`, `devinfo`, `modemst*`, `fsg`, `fsc`, `mdm1m9kefs*`: this phone's
  identity and calibration. No ROM has them.
- `abl`, `xbl` and the other bootloader partitions: fastboot lives there, and it
  is the way back.
- `super`, `recovery`, `modem`, `bluetooth`, `dtbo`: first boot copies the
  firmware from them, and fastbootd is in `recovery`.

Way back: Xiaomi's fastboot ROM, the same version or newer, **without** locking
the bootloader (not `flash_all_lock`).

## Before offering this to Omamobile

Its ground rules are stricter than this build:
- only boot images and `userdata` are flashed: `vbmeta` must stay stock's;
- only slot B is written, and this phone has no slots: ask the maintainer;
- Linux never writes the modem's NV: already so (the EFS copies on userdata).

## Gates

1. `boot.img` with `omamobile.initramfs`: SSH over USB, guard holds, partitions listed
2. Backup of every partition but `userdata` and `super`
3. Root on `userdata`: lock screen, touch, GPU
4. Wi-Fi, Bluetooth, sound
5. Modem, after gate 2's backup is checked (`apollo-modem enable`)
6. Sensors, clock

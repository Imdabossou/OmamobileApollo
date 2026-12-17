<!-- SPDX-License-Identifier: MIT -->
# Xiaomi Mi 10T / Mi 10T Pro (apollo) bring-up notes

**Status: built, never run on a phone.** Everything marked [P] is what another
port reports for the Mi 10T, not something seen here. The Mi 10T Pro is said to
share the board; nobody has confirmed it.

## Sources

- [Clap404/pmos-xiaomi-apollo](https://github.com/Clap404/pmos-xiaomi-apollo)
  (postmarketOS, commit 9984e92): the device tree, panel, touch and modem
  drivers, kernel patches and config (GPL-2.0), and the firmware and audio
  scripts (MIT). Copied into `kernel/` unchanged; our options are in
  `kernel/apollo.config`.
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

## The modem is off on purpose

The SDX55M keeps its EFS (radio identity and calibration) in `mdm1m9kefs*`, and
running it means writing them back, which Omamobile's rules forbid. Before `sdx55m_pon` and `mhi_sahara` come
off the blacklist: a checked backup of `NV_PARTS`, kept off the phone.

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
- Linux never writes the modem's NV, which this modem does when it runs.

## Gates

1. `boot.img` with `omamobile.initramfs`: SSH over USB, guard holds, partitions listed
2. Backup of every partition but `userdata` and `super`
3. Root on `userdata`: lock screen, touch, GPU
4. Wi-Fi, Bluetooth, sound
5. Modem, after gate 2's backup is checked

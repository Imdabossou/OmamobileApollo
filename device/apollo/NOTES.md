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
- The other port flashes `vbmeta` with the disable flags [P]. **We don't**:
  `vbmeta` is on Omamobile's never-flash list. Whether this phone's unlocked
  bootloader takes our `boot` with stock's `vbmeta` is untested.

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
    KERNEL_OUT=DIR/out tools/build-rootfs --local apollo --allow-missing "mesa vulkan-panfrost vulkan-freedreno"

Mesa comes from Arch Linux ARM: Omamobile's own build has no Adreno driver.

`device/apollo/personalise ROOT.img.zst OUTDIR` adds the owner's name, PIN and
Wi-Fi and writes `userdata.img`.

## Seen in QEMU (`device/apollo/vm`), never on the phone

The guard holds (persist, EFS and boot read-only). First boot finishes, the
firewall is up and no unit fails. The second boot comes up on the lock screen;
a wrong PIN is refused, the right one opens the home screen. This says nothing
about the panel, touch, GPU, Wi-Fi, sound or the bootloader.

## First time on the phone

With the bootloader unlocked and the phone in fastboot:

1. `fastboot getvar product` must say `apollo`. Anything else: stop.
2. `fastboot boot boot-probe.img` writes nothing. If the bootloader refuses it,
   stop and decide again: the next step would be to flash `boot`.
3. Over USB (172.16.42.1), read the partition list and back up (gate 2).
4. Only then `boot` and `userdata`, each with the owner's yes.

Those two are all we ever flash. Never `vbmeta`, `dtbo`, `super`, `recovery`,
`modem`, `persist`, `devinfo`, the EFS or any bootloader partition. If the
bootloader refuses `boot` because of `vbmeta`, stop and ask the owner.

One of Omamobile's rules can't be met here: it writes only slot B, and this phone has
no slots. `boot` replaces stock's, and the way back is stock's `boot.img` or
Xiaomi's fastboot ROM, so have both at hand before step 4.

## Gates

1. `boot.img` with `omamobile.initramfs`: SSH over USB, guard holds, partitions listed
2. Backup of every partition but `userdata` and `super`
3. Root on `userdata`: lock screen, touch, GPU
4. Wi-Fi, Bluetooth, sound
5. Modem, after gate 2's backup is checked

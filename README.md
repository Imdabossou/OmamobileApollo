# Omamobile for the Xiaomi Mi 10T Pro

**An unofficial port of [Omamobile](https://github.com/omamobile/omamobile) (Arch
Linux ARM, Hyprland and Omarchy) to the Xiaomi Mi 10T and Mi 10T Pro
(`apollo`, Snapdragon 865).** It is not part of the Omamobile project. It has
run on a real Mi 10T Pro since 24 December 2026.

> **Don't rely on it for emergency calls.** None has been tried. Keep another
> phone for that.

> [!CAUTION]
> **Versions up to 0.7.0 overcharge the battery.** Their kernel sets the charge
> limit to 4.93 V instead of 4.48 V, and their images have been removed. If you
> run one, stop charging the phone, switch it off, and check it for swelling.
> Don't charge it again before it runs 0.7.1 or newer, which has the fix
> ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)).

## Where it stands

**28 of 33 parts work** on the phone; the others say what is missing. Each row
links to the notes behind it. Parts with a command in the last column ship
switched off: run it as root, one per boot, so a fault points at one thing.

| Part | Status | Notes | Switch on |
| --- | --- | --- | --- |
| Boot | ✅ Works | Kernel 7.2, a community SM8250 tree with the apollo device tree and 44 patches. The phone has one set of boot partitions, so it replaces Android ([notes](device/apollo/NOTES.md#first-time-on-the-phone)) | |
| Storage | ✅ Works | UFS, behind the read-only partition guard; the Arch root on `userdata` ([notes](device/apollo/NOTES.md#storage-guard)) | |
| Display | ✅ Works | 1080x2400 at 144 Hz (or 120, 90, 60, 50, 48 and 30), brightness, the bar laid out around the camera hole ([notes](device/apollo/NOTES.md#screen-scale)) | |
| GPU | ✅ Works | Adreno 650, with Arch Linux ARM's Mesa | |
| Touch | ✅ Works | Novatek chip in the panel; double tap wakes a dark screen (from sleep: not tried) ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | |
| Buttons | ✅ Works | Power, volume up and volume down | |
| USB networking | ✅ Works | SSH over the cable to a computer | |
| Wi-Fi | ✅ Works | About 100 MB/s each way; power saving on, with the chip on the board's own sleep clock ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | |
| Wi-Fi hotspot | ✅ Works | With the Wi-Fi firmware from the phone's own partition; not yet with mobile data behind it ([notes](device/apollo/NOTES.md#wi-fi-hotspot-2026-12-26)) | |
| Bluetooth | ✅ Works | Low Energy, aptX HD sound and headset calls' LC3-SWB, mSBC and CVSD, measured against a computer; not yet with real headphones ([notes](device/apollo/NOTES.md#bluetooth-on-the-phone-2026-12-25)) | |
| Battery | ✅ Works | Level, a charge limit in Settings; set to power off cleanly at 3 % (not reached yet) ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | |
| Charging | ✅ Works | About 1 A at 5 V, under the battery's limit and stopping by itself at the charge limit. Up to 0.7.0 it went past the battery's limit ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | |
| Fast charging | 🟡 Partly tested | Through the charge pump, with a USB-PD PPS charger. Run once, from 70 %: 2.4 A into the battery instead of 1.5 A, held at the battery's limit. The full 33 W needs an emptier battery and hasn't been tried; off until switched on ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | `apollo-fastcharge enable` |
| Vibration | ✅ Works | AW8697, for typing and alerts ([notes](device/apollo/NOTES.md#vibration)) | `apollo-vibration enable` |
| Torch | ✅ Works | The quick settings tile ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | `apollo-camera enable` |
| Speakers, microphones | ✅ Works | Both speakers with the phone's own calibration, and the microphones, through PipeWire | |
| Sensors | ✅ Works | Through the sensor DSP; auto-rotate ([notes](device/apollo/NOTES.md#sleep-on-the-phone-2026-12-24)) | `apollo-sensors enable` |
| Automatic brightness | ✅ Works | Off until switched on in Settings, Display. It reads the light sensors on the front and the back and learns from the slider ([notes](device/apollo/NOTES.md#automatic-brightness-2026-12-25)) | |
| Proximity in calls | 🟡 Partly | There is no chip: ultrasound in the audio DSP. The sensor reports on the phone; not yet tried at the ear in a call ([notes](device/apollo/NOTES.md#proximity-ultrasound-in-the-adsp)) | `apollo-proximity enable` |
| Fingerprint | ✅ Works | The reader in the power key, with Xiaomi's own software in a small chroot; unlocks the lock screen. Saving a print writes to the storage chip's protected area for good, so it asks first ([notes](device/apollo/NOTES.md#fingerprint-fpc-in-the-power-key-matched-in-the-secure-world)) | `apollo-fingerprint enable` |
| Cameras | ✅ Works | Wide (autofocus), ultrawide, macro and front, processed on the GPU with colour from the stock tuning. The wide takes 27 MP photos, or 108 MP with a button; the lamp lights photos in the dark, and the chip encodes the video, 1080p at up to 60 fps or 4K at 30. They are below stock's ([notes](device/apollo/NOTES.md#cameras-four-sensors-through-camss)) | `apollo-camera enable` |
| Video codec | ✅ Works | H.264, HEVC, VP8 and VP9 decoding, H.264 and HEVC encoding; 4K60 HEVC plays, and so does HDR (fitted to the screen's normal range). Firefox plays H.264 on the chip and asks sites for it ([notes](device/apollo/NOTES.md#the-video-codec-2026-12-25)) | |
| Mobile data | ✅ Works | LTE on Three UK, set up from the SIM ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | `apollo-modem enable` |
| Calls and texts | 🟡 Partly | A call to voicemail over VoLTE works on the earpiece. Still to test: a call with a person, calls in, the loudspeaker and texts ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | `apollo-modem enable` |
| GPS | ✅ Works | In the modem, also without a SIM: outdoors a first position within about a minute, and apps get it ([notes](device/apollo/NOTES.md#prepared-not-yet-switched-on)) | the Location tile |
| NFC | ✅ Works | Finds cards: a contactless bank card read through the driver, beside the cameras on the back. No app uses it yet, and it can't pay ([notes](device/apollo/NOTES.md#nfc-on-the-phone-2026-12-27)) | `apollo-nfc enable` |
| USB host, Type-C | ✅ Works | A USB drive on an adapter gets its power from the phone, opens by itself and reads and writes at 30 to 40 MB/s (the port is USB 2.0). A thick case can keep the plug from seating ([notes](device/apollo/NOTES.md#usb-host-on-the-phone-2026-12-27)) | `apollo-usbc enable` |
| IR blaster | 🧪 Not tested | It sends codes without errors from the Remote app ([Omaremote](https://github.com/Imdabossou/Omaremote)); not yet tried on a TV ([notes](device/apollo/NOTES.md#prepared-not-yet-switched-on)) | |
| Sleep | 🟡 Partly | Sleeps and wakes, also with the modem on and data back after it. The battery's use asleep isn't measured, the chip's deepest states are never reached, and a call waking it isn't tested ([notes](device/apollo/NOTES.md#sleep-on-the-phone-2026-12-24)) | `omarchy-toggle omamobile-sleep on` |
| Clock | ✅ Works | Kept across restarts | |
| Restart on a hang | ✅ Works | The hardware watchdog, with the crash log kept ([notes](device/apollo/NOTES.md#prepared-not-yet-switched-on)) | `apollo-watchdog enable` |
| Camera stabiliser | ✅ Works | Held in one hand, the picture moves about a third as much from frame to frame with it on (0.21 against 0.71 pixels of 640; [notes](device/apollo/NOTES.md#the-wide-cameras-stabiliser-2026-12-25)) | |
| Notification light | ✅ Works | Pulses for what arrived while the screen was off ([notes](device/apollo/NOTES.md#the-notification-light-2026-12-25)) | |

## Device support, and what is extra

This is the owner's own build, so it holds more than the port. The two are
kept apart here because only the first is meant for Omamobile, without the
extras.

**Device support:** what the phone's hardware needs.

- `device/apollo/` (kernel patches, device tree, notes), `fingerprint/`'s apollo
  bridge and `packages/omamobile-device-apollo`.
- New packages: `modemmanager`, `msm-modem-uim-selection`, `81voltd`,
  `q6voiced` (modem and calls) and `ffmpeg` (the video codec).
- Patches to `libcamera` (this phone's sensors) and `omacam` (macro, 108 MP,
  the lamp, video by the chip).
- In `omamobile-shell` and `omamobile-settings`: mobile data through
  NetworkManager, a torch on a flash LED, double tap to wake, the bar around a
  corner camera hole.
- The IR blaster's app, [Omaremote](https://github.com/Imdabossou/Omaremote),
  and its quick settings tile.

**General fixes,** for any phone: among them the bar after a full-screen video,
pop-ups wider than the screen, Back in browsers and in the app drawer, a held
key's bell, and the camera beside Waydroid (`omamobile-waydroid`).

**Extras,** a matter of taste:

- App switching after Android's: the app follows the finger on the home pill,
  sideways (a patch to `hyprland`) and up into recent apps, and the pill is on
  every screen.
- [Squeekboard-Swipe](https://github.com/Imdabossou/Squeekboard-Swipe): slide
  from letter to letter to type a word. Settings, Keyboard turns it off.
- The watts beside the battery, off by default.

What each piece is, where it came from and what is still unknown:
[`device/apollo/NOTES.md`](device/apollo/NOTES.md); the device package:
[`packages/omamobile-device-apollo/`](packages/omamobile-device-apollo).

## Install

Images are on the [releases page](https://github.com/Imdabossou/OmamobileApollo/releases):
take v0.7.1 or newer, because of the charging fault above.

A release carries `boot-probe.img`, `boot.img` and the root image. The steps, the
order of the first boot and the checks between them are in NOTES ("First time
on the phone" and "Gates"). In short:

- It replaces Android: this phone has one set of boot partitions. It writes
  only `boot` and `userdata` (and Xiaomi's own `vbmeta` only if the bootloader
  refuses our `boot`), never the radio, calibration or bootloader partitions.
- `fastboot boot boot-probe.img` first: it writes nothing.
- Install from the computer that built the images: only its SSH keys open the
  rescue shell in `boot-probe.img` and `boot.img`.
- `device/apollo/personalise ROOT.img.zst OUTDIR SSH_KEY.pub` asks for your
  name, PIN and Wi-Fi at your terminal and writes `userdata.img`.
- The way back is Xiaomi's fastboot ROM, V14.0.4.0 or newer, without locking
  the bootloader.

## Upstream

This is a separate build for now; the aim is to offer the device support to
Omamobile, which allows phones without A/B slots (NOTES, "Before offering this
to Omamobile"). Omamobile's changes are merged before every image build.
Everything not named above is Omamobile's own work, and its README follows.

---

# Omamobile

Native Omarchy on mobile devices: Arch Linux ARM, Hyprland and Omarchy's own packages running directly on the device with a mainline kernel, with Android apps in Waydroid as a later goal. The reference device is the Pixel 7 Pro (cheetah, gs201); community ports cover more Pixels, and the first non-Pixel ports are in review ([docs/DEVICES.md](docs/DEVICES.md)).

<p align="center">
  <img src="docs/screenshots/home.png" width="22%" alt="The home screen, with widgets and a dock">
  <img src="docs/screenshots/quick-settings.png" width="22%" alt="Quick settings">
  <img src="docs/screenshots/apps-keyboard.png" width="22%" alt="The app list with the on-screen keyboard and its Mic, Paste and Emoji row">
  <img src="docs/screenshots/terminal-voice.png" width="22%" alt="Voice dictation into an AI agent running in the terminal">
</p>

What works on each phone, and the notes behind it: [docs/DEVICES.md](docs/DEVICES.md). What's next: [docs/ROADMAP.md](docs/ROADMAP.md).

## Quick start

**Installing a release?** Follow [docs/INSTALL.md](docs/INSTALL.md): it installs a downloaded, signed release bundle, with no build and no checkout of this repository. The steps below build everything yourself.

The installer is new: expect rough edges. You need a Pixel 7 Pro with an unlocked bootloader, an Omarchy (Arch) laptop with Docker, `android-tools` and `e2fsprogs`, and Google's factory image for the phone. Stock Android stays on slot A as the way back; installing erases `userdata`. Emergency calls (911, 112) don't work on this phone yet. Keep another phone for emergencies.

```sh
tools/build-packages                 # Omamobile's packages for aarch64 (out/repo)
tools/build-rootfs                   # the root image: Arch Linux ARM, Omarchy, our packages
tools/install-phone --dry-run        # phone in fastboot: checks it, asks for your user, shows every command
tools/install-phone                  # writes only slot B's boot images and userdata
# after the first boot: a read-only backup of the modem's partitions into DIR (below)
tools/phone-provision --first-install --nv-backup DIR FACTORY.zip   # firmware from your own factory image, NV sums from DIR
```

**Back up before you provision.** After the first boot, copy the modem's partitions (`persist`, `modem_a`, `modem_b`, `efs`, `efs_backup`, `modem_userdata`) and `devinfo` off the phone, read-only, into a new directory of your own outside the repository, with a `SHA256SUMS` file. The commands, which check each copy against the phone, are in [REINSTALL-RUNBOOK](device/cheetah/REINSTALL-RUNBOOK.md) section 4a. `tools/phone-provision` doesn't take this backup for you: it holds your IMEI, so you keep it, and never commit, post or attach it. `--nv-backup DIR` puts its six NV checksums on the phone (the modem starts only from copies of its partitions that still match them); the modem's board id is read from the phone's own bootconfig and written on the phone, never printed. A reinstall of your own takes the same steps; only the runbook's reinstall from Phase 0's `phone-config.tar` (a backup of the hand-installed system) restores from that tar instead.

The kernel and boot images come from `bin/omamobile kernel`, `modules`, `initramfs` and `images` (CONTRIBUTING.md §4). Step by step, with what to expect at each point: [device/cheetah/REINSTALL-RUNBOOK.md](device/cheetah/REINSTALL-RUNBOOK.md).

## Layout

| Path | What it is |
| --- | --- |
| `bin/omamobile` | Build and flash tooling: `capture`, `kernel`, `modules`, `initramfs`, `images`, `flash`, `push`, `kexec`, `fastboot` |
| `tools/build-packages`, `tools/build-rootfs`, `tools/install-phone`, `tools/phone-provision`, `tools/make-bundle` | The installer: aarch64 packages and the root image built on the laptop, the narrow fastboot installer, per-phone provisioning, release bundles (`rootfs/` holds the image's package lists; `tests/` their tests) |
| `tools/` | Staged bring-up and capture tools, on-phone probes, firmware extraction from the user's factory image, package and repository helpers |
| `packages/` | pacman packages: `omamobile-shell` (the phone profile for Omarchy's shell), `omamobile-apps` (the mobile apps desktop Omarchy lacks: Camera, Maps, NFC), `omacam` (the camera app, built from its own repository), `omamobile-device-cheetah` (Pixel 7 Pro support), `omamobile-device-felix` (Pixel Fold), `omamobile-sensors` (sensors and auto-rotate through the AoC), `omamobile-gnss` (location on demand), `omamobile-mirror` (the phone's screen and input on a computer over USB, VNC), `omamobile-remote` and a click-patched `wlrctl` (use the phone over ssh from a script or an agent; opt-in, [docs/REMOTE-TESTING.md](docs/REMOTE-TESTING.md)), `omamobile-audio` (PipeWire and speaker protection), `omamobile-speaker-tuning` (stock's speaker tuning, off by default), `omamobile-fingerprint` with a patched `libfprint`, `omamobile-modem` (the modem's vendor chroot profile), `omamobile-modem-sit` (the SIT client daemon; talks to the modem, registration untested), `omamobile-mmd` (ModemManager's D-Bus API in front of it, for GNOME Calls, Chatty and NetworkManager), `neard`, `omamobile-keyring` (the `[omamobile]` repository's signing key), patched `mesa` and `hyprland`. `tools/phone-install-package` builds one on the phone and installs it |
| `patches/omarchy/` | Changes to Omarchy for touch devices, to send upstream (`bridge-*` stopgaps are retained only in the legacy 4.0.6 family); a link to the 4.5 family in `packages/omamobile-omarchy/patches/`. The installed Omarchy version selects the family: phones run 4.5 and `patches/`, where fixes go, and one still on 4.0.6 uses `legacy-4.0.6/` until its next update; the pacman hook re-applies the selected family after upgrades |
| `bin/lineage-ref` | Builds LineageOS for the phone. Used as a rooted reference Android (M0) and, later, for Waydroid images |
| `kernel/configs/` | Our kernel config fragment, merged on top of arm64 `defconfig` |
| `device/cheetah/` | Pixel 7 Pro bring-up notes, one plan per subsystem, overlays, the initramfs and the device descriptor (`device.conf`) |
| `device/<codename>/` | The other devices' descriptors, notes and bring-up plans (`felix`, `oriole`, `flame`, `husky`, `tegu`) |
| `omamobile.conf` | Shared settings (source dir, jobs, container image). Override in `omamobile.local.conf` |
| `docker/` | Ubuntu 24.04 build environment |
| `docs/DEVICES.md` | Supported-devices matrix |
| `docs/ROADMAP.md` | Where things stand and the plan to a working phone |
| `docs/POWER-BASELINES.md` | Battery baselines and full discharges, one row per device and run |
| `docs/DEMO.md` | Fictional demo data, screenshots and screen recordings for the website and videos (`tools/phone-demo`) |
| `docs/RELEASES.md` | How builds and releases work for several devices: device descriptors, the kernel package, release bundles |

Large trees live outside the repo: the Android-side sources, images and captures under `~/android/`, and the kernel under `~/omamobile-kernel/` (`~/android/mainline` on setups from before 2026-10-29; the tools find either):

| Path | Contents |
| --- | --- |
| `~/android/omamobile` | LineageOS 24.0 source. Includes Google's GPL Pixel 7 kernel at `out-kernel/google/gs-6.1` |
| `~/omamobile-kernel/linux` | Our kernel repo: branch `omamobile` on mainline v7.3-rc6 (remote `upstream` is Linus's tree), one commit per subsystem so patches can go upstream. Published to [omamobile/linux-omamobile](https://github.com/omamobile/linux-omamobile) on a squashed upstream base; pull requests and the maintainer's fast-forwards (`tools/publish-kernel`) move it forward, and releases are tags on it |
| `~/omamobile-kernel/pmos-tensor` | postmarketOS Tensor kernel, for reference |
| `~/android/reference` | Captures from the phone. Contains serial numbers and partition backups: never commit |
| `~/android/factory` | Verified stock factory images, used to restore the phone |

## Ground rules

- We only ever flash the boot images and userdata. Never `bootloader`, `radio`, `devinfo`, `persist` or calibration partitions.
- **Licensing:** this repository is MIT ([LICENSE](LICENSE)) except where a file's SPDX header says otherwise. Kernel patches (and the board dtbo source) are GPL-2.0. The port of Google's Apache-2.0 boot-control code keeps that licence and Google's notice (`packages/omamobile-device-cheetah/src/omamobile-bootctl.c`). Every file we write carries an SPDX header.
- Google's proprietary firmware and binaries are never committed: our scripts extract them from the user's own factory image.
- No code from unlicensed sources. Google's GPL kernel, upstream Linux, postmarketOS and Mesa are fine.

## Contributing

Bringing up another device, fixing a driver or improving the phone shell: start with [CONTRIBUTING.md](CONTRIBUTING.md). It covers the safety model (stock Android stays on slot A, the read-only storage guard, backups, dead-man switches), the build and flash loop, a step-by-step guide to bringing up a new device, and how to submit kernel and package changes. AI coding agents should also read [AGENTS.md](AGENTS.md). The status of each device is in [docs/DEVICES.md](docs/DEVICES.md), and what's next in [docs/ROADMAP.md](docs/ROADMAP.md).

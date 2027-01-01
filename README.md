# Omamobile for the Xiaomi Mi 10T Pro

**An unofficial port of [Omamobile](https://github.com/omamobile/omamobile) (Arch
Linux ARM, Hyprland and Omarchy) to the Xiaomi Mi 10T and Mi 10T Pro
(`apollo`, Snapdragon 865).** It is not part of the Omamobile project. It has
run on a real Mi 10T Pro since 24 December 2026.

> **Don't rely on it for emergency calls.** None has been tried. Keep another
> phone for that.

## Where it stands

**32 of 36 parts work** on the phone; the others say what is missing, and [what is next](#what-is-next) lists the rest. Each row
links to the notes behind it. Parts with a command in the last column ship
switched off: run it as root, one per boot, so a fault points at one thing.

| Part | Status | Notes | Switch on |
| --- | --- | --- | --- |
| Boot | ✅ Works | Kernel 7.2, a community SM8250 tree with the apollo device tree and 70 patches. The phone has one set of boot partitions, so it replaces Android ([notes](device/apollo/NOTES.md#first-time-on-the-phone)) | |
| Storage | ✅ Works | UFS, behind the read-only partition guard; the Arch root on `userdata` ([notes](device/apollo/NOTES.md#storage-guard)) | |
| Display | ✅ Works | 1080x2400 at 144 Hz (or 120, 90, 60, 50, 48 and 30), brightness, the bar laid out around the camera hole ([notes](device/apollo/NOTES.md#screen-scale)) | |
| GPU | ✅ Works | Adreno 650, with Arch Linux ARM's Mesa | |
| Touch | ✅ Works | Novatek chip in the panel; double tap wakes a dark screen (from sleep: not tried) ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | |
| Buttons | ✅ Works | Power, volume up and volume down | |
| USB networking | ✅ Works | SSH over the cable to a computer | |
| Wi-Fi | ✅ Works | About 100 MB/s each way; power saving on, with the chip on the board's own sleep clock ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | |
| Wi-Fi hotspot | ✅ Works | Shares mobile data, tried with a Pixel (2026-12-28). Settings sets its name and password and shows a QR code to join it. With the Wi-Fi firmware from the phone's own partition ([notes](device/apollo/NOTES.md#wi-fi-hotspot-2026-12-26)) | |
| Bluetooth | ✅ Works | **Range fixed (2026-12-28):** music used to cut out a room away, because a power supply that Xiaomi's Android switches on with Bluetooth, most likely the antenna's, was missing from our device tree and the kernel driver. With it on, the same walk has no cuts ([notes](device/apollo/NOTES.md#bluetooth-range-2026-12-28)). Sound moves to a headset by itself when it connects, and calls use it with its microphone; the speaker button moves a call to the phone and back. Settings > Sound picks another output or microphone, and the quality of LDAC headphones: adaptive, always highest or furthest reach. Low Energy, aptX HD and the headset calls' LC3-SWB, mSBC and CVSD were measured against a computer ([notes](device/apollo/NOTES.md#bluetooth-on-the-phone-2026-12-25)) | |
| Battery | ✅ Works | Level, a charge limit in Settings; set to power off cleanly at 3 % (not reached yet) ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | |
| Charging | ✅ Works | About 1 A at 5 V, under the battery's limit and stopping by itself at the charge limit ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | |
| Fast charging | ✅ Works | 33 W with a USB-PD PPS charger (10 V, 3 A or more), through the charge pump: about 27 W from the charger and 5 A into the battery, and from 42 % to 67 % in 13 minutes. Held at the battery's limit of 4.45 V, and easing off from 40 °C; off until switched on ([notes](device/apollo/NOTES.md#daily-use-battery-sleep-waking)) | `apollo-fastcharge enable` |
| Vibration | ✅ Works | AW8697, for typing and alerts ([notes](device/apollo/NOTES.md#vibration)) | `apollo-vibration enable` |
| Torch | ✅ Works | The quick settings tile ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | `apollo-camera enable` |
| Speakers, microphones | ✅ Works | Both speakers with the phone's own calibration and the filters of Xiaomi's music tuning, and the microphones, through PipeWire. The loudest setting is held 11 dB lower than the speakers can go, where they started to distort ([notes](device/apollo/NOTES.md#the-speakers-tuning-2026-12-31)) | |
| Sensors | ✅ Works | Through the sensor DSP; auto-rotate ([notes](device/apollo/NOTES.md#sleep-on-the-phone-2026-12-24)) | `apollo-sensors enable` |
| Automatic brightness | ✅ Works | Off until switched on in Settings, Display. It reads the light sensors on the front and the back and learns from the slider ([notes](device/apollo/NOTES.md#automatic-brightness-2026-12-25)) | |
| Proximity in calls | ✅ Works | There is no chip: ultrasound in the audio DSP. The screen goes off at the ear in a call ([notes](device/apollo/NOTES.md#proximity-ultrasound-in-the-adsp)) | `apollo-proximity enable` |
| Fingerprint | ✅ Works | The reader in the power key, with Xiaomi's own software in a small chroot; unlocks the lock screen. Saving a print writes to the storage chip's protected area for good, so it asks first ([notes](device/apollo/NOTES.md#fingerprint-fpc-in-the-power-key-matched-in-the-secure-world)) | `apollo-fingerprint enable` |
| Cameras | ✅ Works | Wide (autofocus), ultrawide, macro and front, processed on the GPU with colour from the stock tuning. The wide takes 27 MP photos, or 108 MP with a button; the lamp lights photos in the dark, and the chip encodes the video, 1080p at up to 60 fps or 4K at 30. They are below stock's ([notes](device/apollo/NOTES.md#cameras-four-sensors-through-camss)) | `apollo-camera enable` |
| Video codec | ✅ Works | H.264, HEVC, VP8 and VP9 decoding, H.264 and HEVC encoding; 4K60 HEVC plays, and so does HDR (fitted to the screen's normal range). Firefox plays H.264 on the chip and asks sites for it ([notes](device/apollo/NOTES.md#the-video-codec-2026-12-25)) | |
| Mobile data | ✅ Works | LTE on Three UK, set up from the SIM ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | `apollo-modem enable` |
| Calls and texts | ✅ Works | Calls over VoLTE on the earpiece, with the screen off at the ear. A call rings with the screen off and wakes the phone from sleep. The ringtone, the loudspeaker, the mute button and texts both ways work, and so do calls on a Bluetooth headset. Not tried: a USB headset, and emergency calls ([notes](device/apollo/NOTES.md#modem-on-the-phone-2026-12-24)) | `apollo-modem enable` |
| Dual SIM | 🟡 Partly | Either slot works. Both at once is built and waits for its test with two SIMs in: calls and texts on each, either one with mobile data. No VoLTE on the second yet, so its calls need 2G or 3G ([notes](device/apollo/NOTES.md#two-sims-2026-12-28)) | `apollo-modem enable` |
| GPS | ✅ Works | In the modem, also without a SIM: outdoors a first position within about a minute, and apps get it ([notes](device/apollo/NOTES.md#prepared-not-yet-switched-on)) | the Location tile |
| NFC | ✅ Works | Finds cards: a contactless bank card read through the driver, beside the cameras on the back. The app for tags is [OmaNFC](https://github.com/Imdabossou/OmaNFC), early and not in the image yet. It can't pay ([notes](device/apollo/NOTES.md#nfc-on-the-phone-2026-12-27)) | `apollo-nfc enable` |
| USB host, Type-C | ✅ Works | A USB drive on an adapter gets its power from the phone, opens by itself and reads and writes at 30 to 40 MB/s (the port is USB 2.0). A thick case can keep the plug from seating ([notes](device/apollo/NOTES.md#usb-host-on-the-phone-2026-12-27)) | `apollo-usbc enable` |
| IR blaster | ✅ Works | A TV switched on and off and its menu opened and closed from the Remote app ([Omaremote](https://github.com/Imdabossou/Omaremote)) | |
| Sleep | 🟡 Partly | Sleeps and wakes, also with the modem on and data back after it. The deepest sleep is implemented and under testing (a release's `boot-deep-sleep.img`); the chip has not been seen to reach it yet. The modem is away for some seconds after waking, and the battery's use asleep isn't measured. A call wakes it ([notes](device/apollo/NOTES.md#what-kept-it-out-of-its-deepest-sleep-2026-12-2728)) | `omarchy-toggle omamobile-sleep on` |
| Compute DSP (CDSP) | 🟡 Partly | A processor in the chip for camera and AI work. It starts since 2026-12-31, and programs can reach it (FastRPC): the secure firmware refused it while its connection to the memory was off. In the next release; nothing uses it yet ([notes](device/apollo/NOTES.md#the-compute-dsp-2026-12-28)) | |
| AI processor (NPU) | 🟡 Partly | A separate block in the chip for neural networks, which Android uses. Linux has no driver for it that we know of, so we wrote one, with its clock driver. On 1 January 2027 it ran its first real neural network on our system: an open one that removes the grain from a photo taken in the dark, in about 3 seconds, right at all six of its speeds. The camera on our own phone uses it for photos taken in the dark. It still needs Qualcomm's closed compiler. Like the fingerprint reader's files, that can be read from the phone's own Android partitions, so it need not be in our image; that works on our phone, and the driver and the rest are to come in a later image, marked as a trial ([notes](device/apollo/NOTES.md#the-npu-2026-12-31)) | |
| Clock | ✅ Works | Kept across restarts | |
| Restart on a hang | ✅ Works | The hardware watchdog, with the crash log kept ([notes](device/apollo/NOTES.md#prepared-not-yet-switched-on)) | `apollo-watchdog enable` |
| Camera stabiliser | ✅ Works | Held in one hand, the picture moves about a third as much from frame to frame with it on (0.21 against 0.71 pixels of 640; [notes](device/apollo/NOTES.md#the-wide-cameras-stabiliser-2026-12-25)) | |
| Notification light | ✅ Works | Pulses for what arrived while the screen was off ([notes](device/apollo/NOTES.md#the-notification-light-2026-12-25)) | |

## Known issues

Seen on the phone and not fixed yet:

- **"No modem"** shows for about a minute after a restart, while the modem starts.
  Now 8 seconds shorter (measured), and the tile says "Starting": in the next release.
- **The sound's switch to a call** was once reported 37 s late. The call itself
  was fine, and nothing waits for it any more; the cause isn't known.
- **A speaker amp that fails to start** stays silent until a restart.
- **The shell** crashed twice on an error from the sound server, once in a call.
  Fixed in the next release: it stayed up through five restarts of the sound
  server ([notes](device/apollo/NOTES.md#the-shells-crash-2026-12-31)).
- **Red dots in dark photos.** Some are pixels of the sensor that glow by themselves:
  a fix for those is being tried. The rest is grain, which "Clean up dark photos" in
  the camera's settings takes out of a second copy
  ([notes](device/apollo/NOTES.md#red-dots-in-the-dark-2026-12-28)).
- **LibreOffice's start window** is cut off at the edge.

## What is next

In this order, as far as it is planned:

- **The [known issues](#known-issues)** above.
- **More of Android's speaker tuning**: its filters are in, for more bass; the
  bass enhancer and the compressor that follow them there aren't
  ([notes](device/apollo/NOTES.md#the-speakers-tuning-2026-12-31)).
- **Both SIMs at once**: calls and texts on either, with the SIM for each
  picked in Settings. Built, to be tried with two SIMs; then VoLTE on the second.
- **The deepest sleep**: implemented, under testing. It is a boot without
  `clk_ignore_unused`, which leaves the bootloader's clocks on: a release's
  `boot-deep-sleep.img`, and on the owner's phone now. It sleeps and wakes,
  but doesn't get all the way down, on the cable or off it; what still holds it
  isn't known ([notes](device/apollo/NOTES.md#three-days-awake-2026-12-31)).
- **Calls** through a USB headset: built, to be tried in a real call. Emergency
  calls stay untried.
- **The battery's use** over a night asleep, still to be tried. In short
  tests it loses 1.7 % an hour asleep, and 5 to 6 % awake with nothing to do,
  which is too much
  ([notes](device/apollo/NOTES.md#three-days-awake-2026-12-31)).
- **Better photos.** Stock's come from Xiaomi's closed software, some of it on
  the CDSP. The CDSP runs now, which alone changes no photo, but our camera could
  use it, for example to join several frames in the dark. The GPU can do that too.
  The noise (the red dots in low light) has its option now, "Clean up dark
  photos", to be tried in real dark scenes. The main camera's raw picture is
  cleaned by a small open neural network on the processor, in about 4 seconds
  ([`photo-clean`](packages/photo-clean), to come with the next image). On our own
  phone the NPU helps with the darkest photos. Next: the same
  for the ultrawide and macro cameras, whose grain has to be measured first
  ([notes](device/apollo/NOTES.md#less-grain-from-the-raw-picture-2027-01-01)).
- **Android apps** without Waydroid, which used a lot of battery. We are
  experimenting with the
  [Android Translation Layer](https://gitlab.com/android_translation_layer/android_translation_layer),
  which runs an app as an ordinary Linux program, with no Android system behind
  it. WhatsApp opens that way and used 0.3 % of a
  processor core when idle, but it can't be used yet: linking it to an account
  was tried twice, and WhatsApp signed it out within seconds.
- **Settings in Omarchy's own menus.** What this build adds is in the Settings
  app for now: all in one place, easy to find and to test. Omarchy has a
  settings menu of its own, and the plan is to move it there later.

## Device support, and what is extra

This is the owner's own build, so it holds more than the port. The two are
kept apart here because only the first is meant for Omamobile, without the
extras.

**Everything changed is listed here**, program by program; what isn't named is
Omamobile's or the distribution's own. *Device* is what the phone's hardware
needs, *general* helps any phone, *extra* is a matter of taste.
[`device/apollo/check-readme`](device/apollo/check-readme) compares this list with the code.

### New here

| What | For | |
| --- | --- | --- |
| [`device/apollo/`](device/apollo) | device | Kernel patches, device tree, boot images, notes |
| [`omamobile-device-apollo`](packages/omamobile-device-apollo) | device | The phone's services and its `apollo-*` switches: modem, sensors, cameras, fingerprint, NFC, fast charging, the partition guard |
| [`fingerprint/`](fingerprint), the apollo bridge | device | The reader in the power key |
| [`q6voiced`](packages/q6voiced) | device | Sound in calls |

### Our own apps

Each has its own repository, and works on other phones too.

| App | In the image | What it does |
| --- | --- | --- |
| [Omaremote](https://github.com/Imdabossou/Omaremote) ([package](packages/omaremote)) | yes | Remote control for TVs and more over the infrared blaster, with a quick settings tile |
| [SqueekboardSwipe](https://github.com/Imdabossou/SqueekboardSwipe), in place of [`squeekboard`](packages/squeekboard) | yes | The on-screen keyboard with swipe typing: slide from letter to letter. Settings, Keyboard turns it off; the right height on a screen scaled by a fraction |
| [OmaNFC](https://github.com/Imdabossou/OmaNFC) | not yet | Reads, writes, erases and checks NFC tags: links, notes, Wi-Fi logins, contacts. Early, no release yet: build it from its repository |

### The kernel

A community SM8250 tree (postmarketOS's, 7.2) with this phone's device tree and
70 patches, all in [`device/apollo/kernel/`](device/apollo/kernel) by number:

| Part | Patches | What they do |
| --- | --- | --- |
| Board and screen | 0001, 0002, 0060, 0062 | The Novatek panel, the chip's vendor name, the display's clock off in sleep and back after it |
| Touch | 0003, 0026 | The touch chip in the panel, and double tap on a dark screen |
| Modem | 0004, 0005, 0008, 0011, 0027, 0054-0056 | The external SDX55M modem behind PCIe: starting it without flash, its link to the audio DSP, and keeping it on in sleep |
| Sound and calls | 0006, 0007, 0025, 0028, 0030, 0051, 0052, 0063-0069 | The speaker amps and microphones, call audio, calls on Bluetooth and USB headsets, calls on a second SIM; amps that start silently, a limit on the earpiece, and no way to reach the amps behind the driver's back, after loud buzzes and booms; an audio DSP that sleeps |
| Proximity | 0009, 0010, 0029 | Ultrasound in the audio DSP, as this phone has no sensor chip |
| Fingerprint | 0012 | The call into the secure firmware that Xiaomi's software needs |
| Battery and charging | 0013, 0020-0022, 0037, 0038, 0041, 0057, 0061 | The charge limit, 33 W through the charge pump, never over the battery's voltage, a full battery shown as 100 %, the coulomb counter |
| Cameras | 0014-0019, 0024, 0031, 0032, 0039, 0040, 0043, 0044, 0059 | Drivers for the sensors, C-PHY, 27 and 108 MP, 120 fps, the focus motor and the camera's bus |
| Video codec | 0034-0036, 0042, 0047 | Hardware decoding and encoding with the phone's own firmware, also upright |
| Vibration | 0023, 0046, 0048, 0049 | Strength that can be set, no rattle, no endless buzz |
| Wi-Fi and Bluetooth | 0033, 0070 | The board's own sleep clock, and **Bluetooth's missing antenna supply, which made the range very short** |
| NFC | 0045 | No lock-up when it is switched off while in use |
| Storage and sleep | 0050, 0053, 0058 | Clocks and power votes that kept the chip awake |

New drivers beside the patches: the camera stabiliser (`apollo-ois.c`), the
fingerprint reader (`fpc1020-tee.c`), the modem's start (`mhi_sahara.c`,
`sdx55m-pon.c`), the panel (`panel-novatek-nt36675.c`), ultrasound
(`q6afe-mius.c`) and the secure firmware's door (`qseecom-user.c`).

### The phone's own services

In [`omamobile-device-apollo`](packages/omamobile-device-apollo); all *device*.

| For | What runs |
| --- | --- |
| First start | [`omamobile-apollo-firmware`](packages/omamobile-device-apollo/bin/omamobile-apollo-firmware) copies the phone's firmware from its own Android partitions, so none is shipped here; [`apollo-addr`](packages/omamobile-device-apollo/bin/apollo-addr) and [`apollo-identity`](packages/omamobile-device-apollo/bin/apollo-identity) give it its own Wi-Fi and Bluetooth addresses and its name; [`omamobile-apollo-display-wait`](packages/omamobile-device-apollo/bin/omamobile-apollo-display-wait) waits for the screen |
| Safety | A read-only guard on every partition but the system's own (`udev/10-omamobile-storage.rules`); [`apollo-watchdog`](packages/omamobile-device-apollo/bin/apollo-watchdog) restarts a hung phone |
| Speakers | [`apollo-speaker-cal`](packages/omamobile-device-apollo/bin/apollo-speaker-cal), [`apollo-amp-tune`](packages/omamobile-device-apollo/bin/apollo-amp-tune), [`apollo-alsa-state`](packages/omamobile-device-apollo/bin/apollo-alsa-state) and [`apollo-sound-wait`](packages/omamobile-device-apollo/bin/apollo-sound-wait): the factory calibration and Cirrus's protection, loaded before any sound; a [speaker filter](packages/omamobile-device-apollo/pipewire/50-apollo-speaker-eq.conf) with Xiaomi's music tuning and a limit on the loudness |
| Calls | [`apollo-voicecal`](packages/omamobile-device-apollo/bin/apollo-voicecal) (Xiaomi's call tuning), [`apollo-call-mute`](packages/omamobile-device-apollo/bin/apollo-call-mute), [`apollo-call-headset`](packages/omamobile-device-apollo/bin/apollo-call-headset) (Bluetooth and USB headsets), [`apollo-call-line`](packages/omamobile-device-apollo/bin/apollo-call-line) (the SIM a call is on); WirePlumber scripts that keep app sound out of a call and move sound to a headset when it connects |
| Modem and SIMs | [`apollo-modem`](packages/omamobile-device-apollo/bin/apollo-modem), [`apollo-efs-sync`](packages/omamobile-device-apollo/bin/apollo-efs-sync), [`apollo-qrtr-seq`](packages/omamobile-device-apollo/bin/apollo-qrtr-seq), [`apollo-mobile-data`](packages/omamobile-device-apollo/bin/apollo-mobile-data) (data set up from the SIM), [`apollo-sim-watch`](packages/omamobile-device-apollo/bin/apollo-sim-watch) (a SIM put in later), [`apollo-sim-main`](packages/omamobile-device-apollo/bin/apollo-sim-main) (which SIM has data); the hotspot |
| Location | [`omamobile-gnss`](packages/omamobile-device-apollo/bin/omamobile-gnss) and [`apollo-gnss-xtra`](packages/omamobile-device-apollo/bin/apollo-gnss-xtra): GPS in the modem, with assistance data for a quick first fix |
| Charging | [`apollo-fastcharge`](packages/omamobile-device-apollo/bin/apollo-fastcharge) and [`apollo-fastchargd`](packages/omamobile-device-apollo/bin/apollo-fastchargd): 33 W, watched by the battery's own gauge; the charge limit |
| Sensors and screen | [`apollo-sensors`](packages/omamobile-device-apollo/bin/apollo-sensors), [`apollo-autobrightness`](packages/omamobile-device-apollo/bin/apollo-autobrightness), [`apollo-proximity`](packages/omamobile-device-apollo/bin/apollo-proximity) and [`apollo-proximityd`](packages/omamobile-device-apollo/bin/apollo-proximityd) (screen off at the ear), [`apollo-touch-boost`](packages/omamobile-device-apollo/bin/apollo-touch-boost) (quick while a finger is on the screen) |
| Other hardware | [`apollo-camera`](packages/omamobile-device-apollo/bin/apollo-camera), [`apollo-fingerprint`](packages/omamobile-device-apollo/bin/apollo-fingerprint), [`apollo-notification-light`](packages/omamobile-device-apollo/bin/apollo-notification-light), [`apollo-usb-gadget`](packages/omamobile-device-apollo/bin/apollo-usb-gadget), [`apollo-rtc`](packages/omamobile-device-apollo/bin/apollo-rtc) (the clock across restarts), [`apollo-driver`](packages/omamobile-device-apollo/bin/apollo-driver) (switches for vibration, NFC, infrared and USB-C) |
| Programs' settings | Firefox and mpv use the video chip, Thunderbird fits the screen, sleep and the power key |

### Programs with patches

| Program | For | What the patches do |
| --- | --- | --- |
| [`libcamera`](packages/libcamera) | device | This phone's four sensors, their colour, 27 and 108 MP; in the dark, less red grain and no glowing (hot) pixels |
| | general | Exposure that knows the lens's dark corners, focus in dim light and again on a new scene, the focus motor off when idle, clean picture edges, no colour cast at the start, 30 fps |
| [`omacam`](packages/omacam) (Camera) | device | Macro, 108 MP, the lamp, less grain in the dark, 60 fps and 4K video, video by the phone's own encoder, QR codes and a scanner, a clean copy of dark photos where a service does that |
| | general | Shorter exposures against hand shake, a sharper preview, focus on what the zoom shows, no photo out of turn |
| [`monologue`](packages/monologue) | general | Omarchy's webcam recorder finds a phone's built-in cameras, turns the picture upright, records with the chip's encoder fits on an upright screen, and mirrors only the front camera |
| [`ffmpeg`](packages/ffmpeg) | device | Video on the chip: decoding without copying (Firefox, mpv), HDR, encoding at any size with every frame kept |
| [`modemmanager`](packages/modemmanager), [`msm-modem-uim-selection`](packages/msm-modem-uim-selection), [`81voltd`](packages/81voltd) | device | The external modem behind PCIe: mobile data beside calls, both SIMs, VoLTE; the call connection stays up in sleep, and the modem no longer wakes the phone every few seconds |
| [`callaudiod`](packages/callaudiod) | device | Speakerphone where the speaker and the earpiece are separate voice profiles; only a call's own output becomes the default in a call |
| [`omaphone`](packages/omaphone) (Phone) | general | A ringing call stays with the shell's Answer and Decline until it is answered |
| [`omatel-agent`](packages/omatel) | general | Texts resent from Google Messages lose the tag it adds; the original is kept. Both SIMs of a dual SIM phone: calls and texts on each, answered on the one they came to. An answered call is announced before its sound switches over, so the card with Answer and Decline goes at once |
| [`omamessages`](packages/omamessages) (Messages) | general | A newer commit than the last release: a number without a country code goes to the country of the time zone, not to +1 |
| [`omamobile-omarchy`](packages/omamobile-omarchy) | general | One more patch to Omarchy's lock screen: a short vibration when a fingerprint unlocks |
| [`hyprland`](packages/hyprland) | general | A window that needs more than the screen, in any app, is drawn smaller so that all of it is there |
| [`quickshell`](packages/quickshell) | general | The shell no longer crashes when the sound server restarts or a speaker fails to start: two fixes proposed to Quickshell ([#1460](https://github.com/quickshell-mirror/quickshell/pull/1460), [#1478](https://github.com/quickshell-mirror/quickshell/pull/1478)) |
| | extra | A workspace that follows the finger, for switching apps |
| [`omamobile-waydroid`](packages/omamobile-waydroid) | general | Android apps through Waydroid. Tested and working on this phone, and our build keeps the cameras working beside it, but it's not in the image at the moment because it drains the battery too fast ([notes](device/apollo/NOTES.md#android-apps-with-waydroid-2026-12-26)) |

### In Omamobile's shell and Settings

In [`omamobile-shell`](packages/omamobile-shell) and [`omamobile-settings`](packages/omamobile-settings).

| What | For |
| --- | --- |
| Mobile data set up from the SIM, through NetworkManager | device |
| A SIM put in while the phone is on works without a restart | device |
| Torch on a flash LED | device |
| Double tap to wake | device |
| The bar and the quick settings clock laid out around a camera hole in the corner | device |
| Settings, Display: 144 to 30 Hz, automatic brightness, backlight saving, the notification light | device |
| Settings, Vibration: on or off, how strong, and whether a cable that is plugged in is felt | general |
| Settings, Sound: the stock phone's equalizer for everything that plays, with its presets | device |
| Settings, Sound: where sound plays and which microphone records | general |
| Settings, Sound: the quality of Bluetooth headphones with LDAC: adaptive, always highest (990 kbit/s) or far reach (330) | general |
| Settings, Sound: volumes of their own for media, ringtone and notifications, and alarms, as on Android; the volume keys change the one that sounds, and a call keeps its own | general |
| Settings, SIM cards: which slot is used; with two SIMs, the one for mobile data and the one for new calls and texts | general |
| The Mobile data tile says "Starting" while the modem comes up after a restart | general |
| Settings, Hotspot: on or off, its name and password, and a QR code to join it | general |
| Settings, Services: also the modem and calls over 4G, on phones whose modem runs with ModemManager: their state, and a way to start them again after a crash | general |
| The call card says which of two SIMs rings | general |
| Settings, Display: windows that fit the screen, on or off | general |
| Settings pages taller than the screen scroll | general |
| Settings, About: the device's name where a device package or the owner gives one | general |
| The watts going in or out beside the battery, as an option | general |
| Music that a call paused waits until a Bluetooth headset is back in its music mode | general |
| A Remote tile on phones with an infrared transmitter | general |
| Apps open at their final size, and the home screen no longer moves under them | general |
| A quick flick closes a card in recent apps | general |
| Settings, Keyboard: how tall it is, upright and on its side | general |
| The bar comes back after a full-screen video; no gap or rounded corners around a full-screen app | general |
| Pop-ups keep their own size, centred, with their buttons in reach | general |
| Recent apps keep their pictures while the keyboard goes away; they were black for a moment | general |
| The Back swipe goes back in browsers, the Files app and the app drawer, and closes a picture, document or video | general |
| A screenshot is felt, and one press takes one; lost pictures in recent apps come back | general |
| The search box on the home screen opens the apps with the keyboard up in one tap, and brings it back after Back | general |
| An app swiped away in recent apps asks "Save changes?" right there, with its own buttons | general |
| Programs built on Electron get a scale that fits the phone | general |
| The keyboard closes on the way home; a held key's bell doesn't pile up | general |
| LibreOffice opens without its welcome and tips windows | general |
| Up from the edge closes the quick settings, also with many notifications | general |
| A pull down anywhere on the open quick settings shows every tile | general |
| "Clean up dark photos" in the camera's settings, off by default: also saves a copy without the grain, a few seconds later. With it on, photos in dim light come from the mode with the larger pixels (6.7 instead of 27 megapixels), and the main camera's raw picture is cleaned by a small neural network on the processor ([`photo-clean`](packages/photo-clean)). On our own phone the NPU helps with very dark ones. The setting shows only where such a service is installed. Comes with the next image | general |
| The camera reads QR codes: join a Wi-Fi network (tried with a Pixel's code, 2026-12-31), open a link or copy text, always asking first; and a quick settings tile that opens it as a scanner. Comes with the next image | general |
| The call chip in the bar brings the Phone app to the front | general |
| A short vibration when a fingerprint unlocks the phone | general |
| Two short vibrations when a cable is plugged in | general |
| Music pauses when a call rings and plays on after it; the ringtone then has its full volume | general |
| A held volume key moves the level one step at a time; its repeats ran over each other and made it jump | general |
| No app's sound can reach the earpiece or speaker of a call, where the amps are turned up for a voice; it plays on headphones or waits | device |
| The volume and brightness display shows on the lock screen too, for a call answered there | general |
| The fingerprint reader works after a sleep that cut a finger check short | device |
| Apps start with the processor at full speed for 4 seconds (Firefox: 1.0 s to its window instead of 2.2 s) | general |
| The keyboard's colours for swipe typing: the finger's trail and the words it may have meant | general |
| App switching after Android's: the app follows the finger on the home pill, sideways and up into recent apps, with a tick of the motor; the pill is on every screen | extra |

### Build tools

| What | For |
| --- | --- |
| [`fingerprint/Makefile.apollo`](fingerprint/Makefile.apollo) and its bridge | device |
| [`device/apollo/check-release`](device/apollo/check-release): no public image holds an owner's keys, networks or addresses | device |
| [`device/apollo/personalise`](device/apollo/personalise): name, PIN, Wi-Fi and SSH key into the owner's own copy | device |
| [`device/apollo/vm`](device/apollo/vm): starts an image in a virtual machine first | device |
| [`device/apollo/check-readme`](device/apollo/check-readme): this list leaves nothing out | device |
| [`tools/`](tools) and [`rootfs/`](rootfs): small changes to `build-packages`, `build-rootfs`, `nv-backup` and `phone-smoke` for this phone, and a mirror to try first | general |
| The watts beside the battery, off by default | extra |

What each piece is, where it came from and what is still unknown:
[`device/apollo/NOTES.md`](device/apollo/NOTES.md); the device package:
[`packages/omamobile-device-apollo/`](packages/omamobile-device-apollo).

## Install

Images are on the [releases page](https://github.com/Imdabossou/OmamobileApollo/releases):
take the newest one.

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

## Updates

`omarchy update` updates Omarchy and Arch Linux ARM as usual and leaves the
programs above alone: the phone's own copy of them
(`/var/lib/omamobile/repo`) comes first in its package sources, so a newer
version elsewhere doesn't replace a patched one. They, and the kernel, change
only with a new release here. The phone doesn't tell you about one yet: watch
the releases page.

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

The installer is new: expect rough edges. You need a Pixel 7 Pro with an unlocked bootloader, an Omarchy (Arch) laptop with Docker, `android-tools` and `e2fsprogs`, and Google's factory image for the phone. Stock Android stays on slot A as the way back; installing erases `userdata`. The data on the phone isn't encrypted yet, and the bootloader stays unlocked, so someone who has the phone and a computer can read it ([docs/INSTALL.md](docs/INSTALL.md)). Emergency calls (911, 112) don't work on this phone yet. Keep another phone for emergencies.

```sh
tools/build-packages                 # Omamobile's packages for aarch64 (out/repo)
tools/build-rootfs                   # the root image: Arch Linux ARM, Omarchy, our packages
tools/install-phone --dry-run        # phone in fastboot: checks it, asks for your user, shows every command
tools/install-phone                  # writes only slot B's boot images and userdata
# after the first boot: a read-only backup of the modem's partitions into DIR (below)
tools/phone-provision --first-install --nv-backup DIR FACTORY.zip   # firmware from your own factory image, NV sums from DIR
```

**Back up before you provision.** After the first boot, copy the modem's partitions (`persist`, `modem_a`, `modem_b`, `efs`, `efs_backup`, `modem_userdata`) and `devinfo` off the phone, read-only, into a new directory of your own outside the repository, with a `SHA256SUMS` file. The commands, which check each copy against the phone, are in [REINSTALL-RUNBOOK](device/cheetah/REINSTALL-RUNBOOK.md) section 4a. [`tools/phone-provision`](tools/phone-provision) doesn't take this backup for you: it holds your IMEI, so you keep it, and never commit, post or attach it. `--nv-backup DIR` puts its six NV checksums on the phone (the modem starts only from copies of its partitions that still match them); the modem's board id is read from the phone's own bootconfig and written on the phone, never printed. A reinstall of your own takes the same steps; only the runbook's reinstall from Phase 0's `phone-config.tar` (a backup of the hand-installed system) restores from that tar instead.

The kernel and boot images come from `bin/omamobile kernel`, `modules`, `initramfs` and `images` (CONTRIBUTING.md §4). Step by step, with what to expect at each point: [device/cheetah/REINSTALL-RUNBOOK.md](device/cheetah/REINSTALL-RUNBOOK.md).

## Layout

| Path | What it is |
| --- | --- |
| [`bin/omamobile`](bin/omamobile) | Build and flash tooling: `capture`, `kernel`, `modules`, `initramfs`, `images`, `flash`, `push`, `kexec`, `fastboot` |
| [`tools/build-packages`](tools/build-packages), [`tools/build-rootfs`](tools/build-rootfs), [`tools/install-phone`](tools/install-phone), [`tools/phone-provision`](tools/phone-provision), [`tools/make-bundle`](tools/make-bundle) | The installer: aarch64 packages and the root image built on the laptop, the narrow fastboot installer, per-phone provisioning, release bundles ([`rootfs/`](rootfs) holds the image's package lists; [`tests/`](tests) their tests) |
| [`tools/`](tools) | Staged bring-up and capture tools, on-phone probes, firmware extraction from the user's factory image, package and repository helpers |
| [`packages/`](packages) | pacman packages: `omamobile-shell` (the phone profile for Omarchy's shell), `omamobile-apps` (the mobile apps desktop Omarchy lacks: Camera, Maps, NFC), `omacam` (the camera app, built from its own repository), `omamobile-device-cheetah` (Pixel 7 Pro support), `omamobile-device-felix` (Pixel Fold), `omamobile-sensors` (sensors and auto-rotate through the AoC), `omamobile-gnss` (location on demand), `omamobile-mirror` (the phone's screen and input on a computer over USB, VNC), `omamobile-remote` and a click-patched `wlrctl` (use the phone over ssh from a script or an agent; opt-in, [docs/REMOTE-TESTING.md](docs/REMOTE-TESTING.md)), `omamobile-audio` (PipeWire and speaker protection), `omamobile-speaker-tuning` (stock's speaker tuning, off by default), `omamobile-fingerprint` with a patched `libfprint`, `omamobile-modem` (the modem's vendor chroot profile), `omamobile-modem-sit` (the SIT client daemon; talks to the modem, registration untested), `omamobile-mmd` (ModemManager's D-Bus API in front of it, for GNOME Calls, Chatty and NetworkManager), `neard`, `omamobile-keyring` (the `[omamobile]` repository's signing key), patched `mesa` and `hyprland`. [`tools/phone-install-package`](tools/phone-install-package) builds one on the phone and installs it |
| [`patches/omarchy/`](patches/omarchy) | Changes to Omarchy for touch devices, to send upstream (`bridge-*` stopgaps are retained only in the legacy 4.0.6 family); a link to the 4.5 family in [`packages/omamobile-omarchy/patches/`](packages/omamobile-omarchy/patches). The installed Omarchy version selects the family: phones run 4.5 and [`patches/`](patches), where fixes go, and one still on 4.0.6 uses `legacy-4.0.6/` until its next update; the pacman hook re-applies the selected family after upgrades |
| [`bin/lineage-ref`](bin/lineage-ref) | Builds LineageOS for the phone. Used as a rooted reference Android (M0) and, later, for Waydroid images |
| [`kernel/configs/`](kernel/configs) | Our kernel config fragment, merged on top of arm64 `defconfig` |
| [`device/cheetah/`](device/cheetah) | Pixel 7 Pro bring-up notes, one plan per subsystem, overlays, the initramfs and the device descriptor (`device.conf`) |
| `device/<codename>/` | The other devices' descriptors, notes and bring-up plans (`felix`, `oriole`, `flame`, `husky`, `tegu`) |
| [`omamobile.conf`](omamobile.conf) | Shared settings (source dir, jobs, container image). Override in `omamobile.local.conf` |
| [`docker/`](docker) | Ubuntu 24.04 build environment |
| [`docs/DEVICES.md`](docs/DEVICES.md) | Supported-devices matrix |
| [`docs/ROADMAP.md`](docs/ROADMAP.md) | Where things stand and the plan to a working phone |
| [`docs/MODEM-HUSKY.md`](docs/MODEM-HUSKY.md) | The Pixel 8 Pro's modem on test builds: what works, what doesn't, and which PR carries what |
| [`docs/POWER-BASELINES.md`](docs/POWER-BASELINES.md) | Battery baselines and full discharges, one row per device and run |
| [`docs/DEMO.md`](docs/DEMO.md) | Fictional demo data, screenshots and screen recordings for the website and videos ([`tools/phone-demo`](tools/phone-demo)) |
| [`docs/RELEASES.md`](docs/RELEASES.md) | How builds and releases work for several devices: device descriptors, the kernel package, release bundles |

Large trees live outside the repo: the Android-side sources, images and captures under `~/android/`, and the kernel under `~/omamobile-kernel/` (`~/android/mainline` on setups from before 2026-10-29; the tools find either):

| Path | Contents |
| --- | --- |
| `~/android/omamobile` | LineageOS 24.0 source. Includes Google's GPL Pixel 7 kernel at `out-kernel/google/gs-6.1` |
| `~/omamobile-kernel/linux` | Our kernel repo: branch `omamobile` on mainline v7.3-rc6 (remote `upstream` is Linus's tree), one commit per subsystem so patches can go upstream. Published to [omamobile/linux-omamobile](https://github.com/omamobile/linux-omamobile) on a squashed upstream base; pull requests and the maintainer's fast-forwards ([`tools/publish-kernel`](tools/publish-kernel)) move it forward, and releases are tags on it |
| `~/omamobile-kernel/pmos-tensor` | postmarketOS Tensor kernel, for reference |
| `~/android/reference` | Captures from the phone. Contains serial numbers and partition backups: never commit |
| `~/android/factory` | Verified stock factory images, used to restore the phone |

## Ground rules

- We only ever flash the boot images and userdata. Never `bootloader`, `radio`, `devinfo`, `persist` or calibration partitions.
- **Licensing:** this repository is MIT ([LICENSE](LICENSE)) except where a file's SPDX header says otherwise. Kernel patches (and the board dtbo source) are GPL-2.0. The port of Google's Apache-2.0 boot-control code keeps that licence and Google's notice ([`packages/omamobile-device-cheetah/src/omamobile-bootctl.c`](packages/omamobile-device-cheetah/src/omamobile-bootctl.c)). Every file we write carries an SPDX header.
- Google's proprietary firmware and binaries are never committed: our scripts extract them from the user's own factory image.
- No code from unlicensed sources. Google's GPL kernel, upstream Linux, postmarketOS and Mesa are fine.

## Contributing

Bringing up another device, fixing a driver or improving the phone shell: start with [CONTRIBUTING.md](CONTRIBUTING.md). It covers the safety model (stock Android stays on slot A, the read-only storage guard, backups, dead-man switches), the build and flash loop, a step-by-step guide to bringing up a new device, and how to submit kernel and package changes. AI coding agents should also read [AGENTS.md](AGENTS.md). The status of each device is in [docs/DEVICES.md](docs/DEVICES.md), and what's next in [docs/ROADMAP.md](docs/ROADMAP.md).

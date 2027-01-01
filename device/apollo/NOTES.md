<!-- SPDX-License-Identifier: MIT -->
# Xiaomi Mi 10T / Mi 10T Pro (apollo) bring-up notes

**Status: runs on a Mi 10T Pro since 2026-12-24.** The repository's README has
the table of what works. Most sections here were written before that, and what
was seen on the phone since is in the dated ones. Everything marked [P] is what
another port reports for the Mi 10T. The plain Mi 10T is said to share the
board; it hasn't been tried.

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
- Xiaomi's GPL kernel for sm8250 (as kept by LineageOS,
  `android_kernel_xiaomi_sm8250`, `techpack/audio` and `drivers/iio/proximity`):
  read for the ultrasound proximity's AFE opcodes, module and parameter ids
  and event format; `q6afe-mius.c` and patch 0009 are written for mainline,
  no code copied.
- royka1's postmarketOS kernel for apollo (gitlab.postmarketos.org/royka1/linux,
  branch `apollo-7.1`, GPL-2.0): the camera drivers, camss C-PHY support and
  camera DT (patches 0014, 0016, 0017 keep royka1 as author; the IMX682 of
  the China SKU and its overlay loader are left out). Patch 0018's S5KHMX
  24 Mpixel table is from royka1's commit e58cdbfe69.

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

Written before the first boot. Each is off in the image and gets switched on one
per boot, on the phone; the README's table says which have worked since.
[P] = works on the other port.

| Feature | Pieces | Switch on |
| --- | --- | --- |
| Calls, texts, data [P] | `apollo-modem`, packages `modemmanager` (1.24.2 + Clap404's QRTR/mhi_net patches), `msm-modem-uim-selection`, `81voltd`, `qrtr`, `tqftpserv` | `apollo-modem enable SHA256SUMS` |
| Call audio [P] | `Voice Call` UCM verb, `q6voiced` (card `X10T`, device 2), call calibration from the vendor ACDB (`apollo-voicecal`: `Forte_*` on Global V14.0.4.0, `Tutu_*` on Clap404's EEA phone, same device pairs), callaudiod | comes with the modem |
| Sensors | SLPI enabled in the DT without its firmware; first boot stages the firmware and the vendor sensor configuration; `hexagonrpcd` (tree in `/var/lib/omamobile-apollo/sensors`, registry copied from persist), iio-sensor-proxy with libssc | `apollo-sensors enable` |
| Vibration | AW8697 on i2c11 0x5a (reset gpio 130, irq gpio 129) driven by the pmOS tree's `aw8695-haptics`, as on the OnePlus 8T, with Xiaomi's values; module blacklisted; feedbackd rule | `apollo-vibration enable` |
| NFC (a try) | SN100U on i2c1 0x28 with mainline `nxp-nci` on Xiaomi's pins, as the OnePlus 8T does; module blacklisted; neard | `apollo-nfc enable` |
| GPS | in the SDX55M: GeoClue's modem source reads it through ModemManager while an app wants an exact position; `omamobile-gnss` (the quick settings' Location tile, same commands as Omamobile's) turns that source and the GeoClue agent on and unlocks the modem's GPS engine (QMI LOC Set Engine Lock: none, kept in the EFS copies), at once and at every modem start; assistance data (`apollo-gnss-xtra`, timer enabled by the switch): Qualcomm's predicted orbits (XTRA, from the servers the modem names, Wi-Fi only unless `XTRA_CELLULAR=1` in `/etc/omamobile-apollo/gnss.conf`) through ModemManager, and the time when the clock is NTP-synced (QMI LOC Inject UTC Time 0x0038); no SUPL | the Location tile, or `omamobile-gnss on` (needs the modem on) |
| Proximity (in calls) | ultrasound, run by Xiaomi's engine (MIUS) in the ADSP firmware: kernel patches 0009 (q6afe: pseudo ports, vendor module parameters, the engine's events) and 0010 (TERT TDM RX_1 in slot 2 and TX_CODEC_DMA_TX_4, both 96 kHz mono), driver `q6afe-mius` (IIO proximity, blacklisted), `apollo-proximityd` (in a call: links + engine on; near: backlight off and touch inhibited) | `apollo-proximity enable`; bring-up: `apollo-proximity test` |
| USB host, Type-C | the port's driver `qcom_pmic_tcpm` (blacklisted) picks the USB role: device to a computer, host to an OTG adapter (5 V to it, USB 2.0); without it USB stays a peripheral (`role-switch-default-mode`). After host mode udev rule 81 binds the USB network gadget again (`apollo-usb-gadget`). Starts at the next restart only | `apollo-usbc enable`, restart |
| IR blaster | an IR LED on SPI 2 (Xiaomi's `ir-spi`), mainline `ir_spi` (on since device package 0.6.13; `apollo-ir disable` stops it), `/dev/lirc0` for the user at the screen; sending with the Remote app (Omaremote, its own repository, `packages/omaremote`) or `ir-ctl` (v4l-utils) | |
| GPU cooling | `CONFIG_DEVFREQ_THERMAL`: without it the GPU's thermal zones (85 °C) had nothing to slow down ("Couldn't register GPU cooling device") | on |
| Restart on a hang | systemd pets the SoC watchdog (`qcom_wdt`): 30 s without it restarts the phone. The kernel reports lockups and restarts on a hard one (`panic=10`); the log survives in ramoops and `systemd-pstore` (on) keeps it in `/var/lib/systemd/pstore`. On 2026-12-31 a restart that got stuck after a driver crash stayed stuck for half an hour: the 2 min set for restarts was refused, as this watchdog counts to 32 s at most. Now 30 s; not yet seen to rescue one | `apollo-watchdog enable`, restart |
| Fast charging (33 W) | kernel patches 0020 (BQ25970 driver safe to drive) and 0021 (PM8150B hands charging to the pump), the pump and a sink-only PD port in the DT, `bq25970_charger` and `qcom_pmic_tcpm` blacklisted, `apollo-fastchargd` (the policy, `apollo-fastcharge.service`); Daily use, below | `apollo-fastcharge enable` |
| Clock across restarts | the PM8150 RTC can't be set from Linux; `apollo-rtc` keeps the offset on userdata (saved at network sync, hourly, at shutdown) | on by default |

Fingerprint and cameras, which both work since, have their own sections below.

## Proximity: ultrasound in the ADSP

There is no proximity chip. Android's sensor HAL (`sensors.mius.proximity.so`,
listed in `etc/sensors/hals.conf`; the Elliptic library is present but not
listed) reads an IIO device that Xiaomi's GPL `us_prox.c` fills from AFE
events; the engine itself is in the ADSP image (`miusound.c`,
`QcUsProximityLib*`), which this port already loads. Its recipe, from the
Global ROM's mixer paths, `audio_platform_info_intcodec.xml` and the vendor
kona machine driver (`techpack/audio` of LineageOS's sm8250 kernel):

- two hostless links, no data from the AP: TERT TDM RX_1 (96 kHz mono, TDM
  slot 2, the earpiece amp's ASPRX2 mixed in by its DSP, "RCV DSP RX2
  Source" ASPRX2) and TX_CODEC_DMA_TX_4 (96 kHz mono; "TX DEC2 MUX" SWR_MIC,
  "TX SMIC MUX2" ADC2, "HDR34 MUX" HDR34, ADC3 = the top mic, volume 12);
- "Mi_Ultrasound Tx Port" On: start pseudo port 0x8002
  (AFE_PSEUDOPORT_CMD_START 0x100cf, timing 1);
- "Mi_Ultrasound Enable" On: AFE set param on port 0xB039, module
  0x1000A211, param 1, `{1, 0, 0, 0}`;
- events: AFE opcode 0x0FF10208, payload module, param, size, value; value
  0 far, 1 near (Xiaomi's kernel driver passes them on as 0 and 5, and its
  sensor HAL turns 0 into 5 cm and the rest into 0 cm; in the firmware the
  label 0 prints "Far!").

Here: `q6afe-mius` does the last three (sysfs `enable`, plus `set_param`
and `last_event` for bring-up); `apollo-proximityd` runs the links with
`aplay`/`arecord` (hw:X10T,3 and 4) only while q6voiced has the call PCM
open. The playback link has a do-nothing codec (`linux,spdif-dit`)
because a DT link without one is taken as a frontend. In a call the daemon
sets the earpiece amp's second input again every second (the call's UCM
sets it back). At the ear it switches the backlight off and inhibits the
touchscreen; away from it, it puts both back as they were, the backlight
only once the display is on. While the earpiece amp is silent it ignores
proximity and puts the screen back: on speakerphone (as Android does, the
call's Speaker device mutes that amp) and with the call volume at 0 (the
same control, `RCV Digital PCM Volume`). The amp plays the ultrasound, so
the engine goes deaf then and would keep its last reading. It tells the
routes apart by the voice calibration the UCM sets (`VoiceMMode1
Calibration`: Handset or Speaker), and when the earpiece plays again it
restarts the engine, which starts at far.
iio-sensor-proxy sees the sensor as well (`in_proximity_raw` 100 near /
0 far, `in_proximity_nearlevel` 50).

Brought up on the phone on 2026-12-25; what it took:
1. 96 kHz on the capture port: q6afe held the rate in 16 bits (patch 0028);
2. the capture port's channel mask is the decimator, 0x4 for decimator 2
   (0029). With 0x1 the DSP accepts the port, no data comes, and its audio
   hangs until a restart;
3. a TDM group for RX_0 and RX_1 (0030, `qcom,tdm-group`): started one by
   one they stop each other, and all sound with them. The group has to go
   off with the last port, or the next start is refused;
4. 24 bit samples on RX_1 (0029), as the vendor's mixer settings have it.
   At 16 bit the engine's pattern comes out as loud noise at 1 to 8 kHz;
   right, it is 20 to 30 kHz only, and the mic doesn't clip;
5. the top mic only reaches decimator 2 while the WCD's own capture link
   runs, and only if its SoundWire port ("ADC3 Switch") was on when that
   link started: the call's UCM Mic device sets it;
6. near and far were the wrong way round in `q6afe-mius`.
The module needs no ACDB topology. The engine reads the gyro and
accelerometer from the SLPI by itself and decides with a network trained
for this phone, so a change of level alone doesn't make it say near.
Switched on, it sends 0 (far) at once, or its last label if that is less
than a second old; after that only changes. Settings Android sends in some
paths (custom settings, mode, "Ultrasound Event" at screen on) weren't
needed for that.

First real calls (2026-12-27); it never came on, for three reasons:
1. the daemon waited for the voice PCM to read RUNNING. q6voiced only prepares
   it, so in a call it reads PREPARED;
2. "ADC3 Switch" was set by the Voice Call verb's Mic only, and a call's audio
   starts before the switch to that verb. HiFi's Mic sets it too now;
3. with the call volume at 100 % (+12 dB) the earpiece amp's digital volume
   raised the ultrasound into a light buzz. The daemon holds it at 0 dB.
After that: near and far ten times in one 40 second call, each within a second,
and touch is off at the ear, so an ear no longer pulls the menu down.
The daemon's wait is `read -t` on a pipe that never has data: starting `sleep`
and `grep` four times a second took 4 % of a core all day, this 0.2 %.

Speakerphone never left the earpiece: callaudiod asks the sink for another
port, and here the speaker is another profile. `packages/callaudiod` selects
the profile. The call's speaker is "Speaker2" in the UCM, so that it has a
volume of its own and not the music's.

To check by hand: `apollo-proximity test`, cover the top of the phone and
uncover it. In a call: the screen goes off at the ear and back away from
it; on speakerphone it stays on with a hand over the top; back on the
earpiece it goes off at the ear again.

GPS, first tried outdoors on 2026-12-26: 8 satellites at 27 to 47 dB-Hz and a
position within about a minute (6 satellites, HDOP 1.4), with no SIM in and no
assistance. GeoClue gives it to an app, and the GPS stops when the app does.
By hand: `omamobile-gnss force`, then `mmcli -m any --location-get`.
Assistance: the modem names its own XTRA servers (`xtra3Mgrbeji.bin`). It
refused that file and the time (error 1) when Location was first switched on,
with the engine unlocked but the GPS not yet run since the modem's start, and
took both minutes later, after it had. So `apollo-gnss-xtra` now runs the GPS
for 10 seconds after a refusal and gives them again. It uses ModemManager's
`gps-raw` for that: checked on the phone, turning it off leaves `gps-nmea`,
which GeoClue uses, running. To do: see the second try succeed after a modem
restart, and compare a cold fix with `ASSISTANCE=0` against one with it.

Not yet done against the other port: tqftpserv's "unlink" option. Upstream
ignores it and opens the file for writing instead; if the journal shows the
modem's unlink requests, add Clap404's tqftpserv patch.

## Fingerprint: FPC in the power key, matched in the secure world

The reader is an FPC sensor in the power key (Xiaomi's DT: `fingerprint_fpc`,
`fpc,fpc1020`; its `fingerprint_goodix` node is shared with other phones and
unused here). Supply L8C at 1.8 V, finger interrupt GPIO 23, reset GPIO 24
(high, low, high). Templates and matching live in Qualcomm's secure world, in
the trusted app `fpcapo` (64-bit, on the modem partition beside the other
TAs), which Xiaomi's HAL `vendor/lib64/hw/fingerprint.fpc.so` (an AOSP
legacy module) loads through `libQSEEComAPI` and drives. The HAL finds the
sensor by looking for "fingerprint_fpc" in `/sys/bus/platform/devices/*/modalias`
and then uses that device's files: `device_prepare`, `request_vreg`, `irq`
(polled), `irq_enable`, `wakeup_enable`, `fingerdown_wait`, `hw_reset`.

What this port adds, all off until `apollo-fingerprint enable`:
- kernel patch 0012: `qcom_scm_qseecom_raw_call()`, one QSEECOM call with
  the lock mainline already holds;
- `qseecom-user` (module `qseecom_user`): `/dev/qseecom` with the uapi
  `libQSEEComAPI` uses (load/query/send/modfd/listeners), for TZ firmware that
  loads apps itself (`qcom,appsbl-qseecom-support`: cmnlib and keymaster are
  in already). RPMB provisioning and erase are refused; the only "service"
  call let through is RPMB's provisioned-status query;
- `fpc1020-tee` (module `fpc1020_tee`): the sensor's power, reset and
  interrupt behind the sysfs files above, on `/fingerprint_fpc` in the DT;
- `apollo-fingerprint` and `apollo-fingerprint.service`: Xiaomi's HAL in a
  small Android root in its own mount and PID namespace. system and vendor are
  mapped read-only from super (device-mapper `--readonly`, the parser
  `omamobile-apollo-firmware --lp` shares with the firmware copy), the runtime
  and VNDK APEXes are loop-mounted in place from system, the TAs come from
  the modem partition mounted read-only, the factory calibration
  (`persist:/data/fpc`) is copied once with debugfs (persist is never
  mounted). Prints and the HAL's files stay in `/var/lib/apollo-fingerprint`.
- `omamobile-fp-bridge-apollo` (in `fingerprint/`): opens the HAL and serves
  fprintd's `omamobile_udfps` driver at `/run/omamobile-fp/sock/bridge.sock`
  (the same protocol as the Pixels' bridge); `omamobile-fp-shim-apollo.so`
  is the S20 FE's preload (properties from files, ION on the CMA heap).

The bridge and the preload link against the phone's own bionic, so they are
built from the stock ROM and never committed:

    simg2img super.img super.raw && lpunpack -p system super.raw .
    debugfs -R 'dump /system/apex/com.android.runtime.apex runtime.apex' system.img
    unzip runtime.apex apex_payload.img
    mkdir bionic && for l in libc libdl; do
      debugfs -R "dump /lib64/bionic/$l.so bionic/$l.so" apex_payload.img; done
    make -C fingerprint -f Makefile.apollo BIONIC=$PWD/bionic

which puts them in `packages/omamobile-device-apollo/prebuilt/` for the
package. Checked off the phone (2026-12-19): the kernel and modules build
with W=1 clean, the DT passes the overlay check with Xiaomi's dtbo, and
under qemu-user the HAL loads in the bridge, asks the sensor files for power
and stops at `/dev/qseecom`, as it must without the phone. The runner's APEX
offsets match the payloads byte for byte, and the calibration copy works on
an ext4 stand-in.

Unknown until the phone: whether the secure world accepts buffers from the
CMA heap without an SHM bridge (mainline runs it in "generic" mode); the
whitelist path; whether `fpcapo` needs qseecomd's listeners or RPMB; whether
enrolment needs a Gatekeeper-signed token (the bridge sends an unsigned one:
Qualcomm's Gatekeeper is HIDL only); the interrupt's polarity and waking; the
CMA size (32 MB now).

Seen on the phone (2026-12-24), steps 1 to 4 below:
- the sensor powers up and raises its interrupt after the reset (it stays up
  until the trusted app reads it, so `irq` is 1 without a finger);
- the secure world takes the CMA buffers and the whitelist, `fpcapo` loads and
  the HAL opens and lists no prints. It needs `/dev/uinput`. persist has only
  an empty `/fpc`, so there is no calibration to copy; the HAL starts without;
- udiskie asked for the password to mount the mapped partitions:
  `80-apollo-fingerprint.rules` hides them;
- enrolling with an unsigned token is refused (`FPC_ERROR_PARAMETER` from
  `fpc_tee_authorize_enrol`). The bridge now asks Gatekeeper for a signed one
  (Qualcomm's class, called directly; `apollo-fingerprint probe` tries it).
  The keymaster app (already loaded, version 4.0) keeps Gatekeeper's failure
  count in RPMB: without qseecomd its enroll returns -30;
- qseecomd, allowed by the owner (step 5): it gets a copy of the `ssd`
  partition, a `/dev/block/bootdevice` link at the UFS controller (librpmb
  picks UFS by the name) and no libsecureui or libops (they abort without
  binder). The secure world refuses a listener whose buffer isn't whole pages,
  so `qseecom_user` passes the buffer's size, not the part in use. With that
  all eight listeners register and Gatekeeper signs the token. They register
  again after a restart of the service, without a reboot;
- a print took 42 touches (`fprintd-enroll`, two to three minutes; the driver
  counts to 20 and then waits for the HAL). The same finger matched 3 of 3
  times, another was refused 2 of 2. The owner unlocks the lock screen with it.
  Not tried yet: after a sleep, and waking the phone with a finger.

On the phone, one step per boot, each read before the next:
1. `modprobe fpc1020_tee`: `/sys/bus/platform/devices/fingerprint_fpc/`,
   `echo enable > device_prepare`, touch the key, `cat irq` goes 1.
2. `modprobe qseecom_user`: dmesg names the QSEE version and whitelist
   support; nothing is loaded yet.
3. `apollo-fingerprint check`, then `apollo-fingerprint probe`: the HAL
   loads `fpcapo` and lists no prints. No qseecomd.
4. `apollo-fingerprint enable`, `fprintd-enroll`: if it fails on the token,
   Gatekeeper through Qualcomm's HIDL library is the next piece.
5. qseecomd (RPMB: real writes to the storage chip) only if step 3 or 4
   shows the TA asking for a listener, and only with the owner's yes after
   gate 2's backup: `/etc/omamobile-apollo/fp-qseecomd`, which
   `apollo-fingerprint enable` creates once the owner says yes to its
   question (or with `--allow-rpmb`), since saving a print needs it.
   The shim reads RPMB's size from `sg1`: check that it is 0:0:0:49476.
6. Asleep: a finger on the key wakes the phone and unlocks.

## Cameras: four sensors through camss

| Camera | Sensor | Bus | Receiver | Focus |
| --- | --- | --- | --- | --- |
| wide (108 MP) | Samsung S5KHMX | CCI0 bus 0, 0x3d | CSIPHY0, three C-PHY trios | AK7375 at 0x0c |
| macro (5 MP) | Samsung S5K5E9 | CCI0 bus 1, 0x2d | CSIPHY1, two lanes | DW9714 at 0x0c |
| ultra-wide (13 MP) | OmniVision OV13B10 | CCI1 bus 0, 0x36 | CSIPHY2, four lanes | fixed |
| front (20 MP) | Samsung S5K3T2 | CCI1 bus 1, 0x10 | CSIPHY4, four lanes | fixed |

Power comes from the PM8008 camera PMIC on i2c16 (L1P..L7P), RPMh L1C (IO),
L2C (front core, 1.08 V as in Xiaomi's overlay, not the 1.2 V of royka1's
tree) and L3C (macro core, exactly 1.2 V), and a discrete 2.8 V
rail for the wide sensor switched by PM8150L GPIO1. The flash LED is the
PM8150L's second flash channel. All of it is royka1's work, reported working
on royka1's 7.1 kernel (main camera with autofocus, macro, front,
ultra-wide); this port moves it to the 7.2 tree:
- patch 0014: camss receives C-PHY (the main camera), with the vendor's
  register sequence corrected against a live dump, and skips endpoints whose
  sensor is disabled; 0015 (ours) refuses C-PHY on SoCs with no sequence;
- patch 0016: dw9714 takes the camera IO rail (the macro motor's pull-ups);
- patch 0017: the S5KHMX (binned 3008x2256), S5K3T2 and S5K5E9 drivers;
  OV13B10 and AK7375 are mainline;
- patch 0018 (ours): three more S5KHMX modes the stock camera uses,
  6016x4512 at 30 fps (2x2 binned, the whole field of view: 27 Mpixel),
  4864x2736 at 60 fps (4K video) and the 5760x4320 full-resolution 2x
  crop at 20.7 fps (24 Mpixel). They are off unless the module is loaded
  with `extra_modes=1` (the device package does, since 0.6.8): they run the link at up to 1.8 Gsym/s per trio,
  and libcamera's simple pipeline takes the largest size as its default,
  which would open the camera zoomed in or at 27 Mpixel through the CPU
  debayer. Also: each mode's crop in the selection API, a mode offered only
  if the DT lists its rate, and frame timing from the pixel array rate
  rather than the link rate (the binned mode is 30.06 fps, not the 10.8
  the link rate implied);
- patch 0019 (ours): camss runs the CSIPHY clocks at their top rate for
  C-PHY, as Xiaomi's DT does (`clock-cntl-level = "turbo"`, 400 and 300 MHz,
  for every rate). Its D-PHY rule, a quarter of the link rate, refused the
  1.8 Gsym/s modes ("Pixel clock is too high for CSIPHY");
- patch 0031 (ours): the camera's memory path (camnoc) ran at its idle
  19.2 MHz whatever the sensor sent, so anything over about 614 MB/s gave no
  frame at all and no error: the front's full 20 Mpixel, and the wide's extra
  modes. At 300 MHz all of them stream (2026-12-25, on the phone, in the
  dark): 5184x3880 at 30 fps; 6016x4512 at 30, 4864x2736 at 60 and 5760x4320
  at 20.7 fps. The 27 Mpixel frames are plain Bayer (see "27 megapixel photos" below). The camera's number in `cam -l` changes from
  boot to boot: name it by its path;
- the DT section "Cameras", the camera options in `kernel/apollo.config`;
- patch 0032 (ours): the wide's focus motor (AK7375) lost autofocus until a
  restart after one unanswered write, stayed powered after each wake from
  sleep, and refused the first position after each start. WirePlumber's
  camera monitor kept both focus motors open, so powered, from boot on:
  libcamera patch 0060 opens them only while their camera is in use;
- libcamera patch 0058: sensor helpers, properties and tuning for the four
  sensors (simple pipeline, software ISP, contrast autofocus on the wide and
  macro); `LIBCAMERA_SOFTISP_MODE=gpu`. The GPU debayer hung the
  same Adreno 650 on the S20 FE, not here (2026-12-25): all four cameras
  opened three times each and 900 frames at 3000x2256 with the shell drawing,
  no hang or fault, 42 °C. Against the CPU path: 30 fps where it fell to 15,
  6 to 9% of the CPU instead of 13 to 18%, and white where it was green;
- libcamera patch 0059: with a `ctCurve`, the simple IPA reads the colour
  temperature off it (it picks the colour matrix); checked off the phone
  against the real Awb class: each reference light reads back as its own
  temperature on all four curves;
- `apollo-camera status | enable | disable`, with every driver blacklisted
  until then (`omamobile-apollo-camera.conf`), the flash LED included.

The sensors' register sequences have no public datasheet behind them: royka1
recovered them from Xiaomi's vendor camera libraries with a script in that
tree. That is common for mainline sensor drivers, but it is the part of this
port with the least clear provenance. Checked 2026-12-19 with that script
against the stock vendor image: every S5KHMX, S5K3T2 and S5K5E9 table in
the drivers (setup and modes) matches Xiaomi's entry for entry. The
ultra-wide uses the mainline OV13B10 driver, whose tables are not
Xiaomi's: the same PLL within 1%, but other frame lengths, a row offset
of 9 rather than 8, and Xiaomi sets analogue registers mainline leaves
alone (0x0325, 0x3502, 0x371a); royka1 reports it working as is. Of the
S5KHMX's ten stock modes, five are not ported: 1080p120 (uneven binning and the sensor's scaler), three
video crops and a 1600x1216 centre crop (7.5x zoom). The vendor blobs stay out of this repo.

Checked off the phone (2026-12-19): the patches apply to the 7.2 tree and
build, the DT passes the overlay check with Xiaomi's dtbo, every PM8008
bound sits on its 8 mV grid (test/all).

Colour starts from the stock tuning, read from each module's Chromatix file
in the vendor image (2026-12-19), not measured by us:
- black level: the stock black level subtraction and linearization add up
  to 1024 at 14 bits on all four (960 + 64, 1021 + 3 on the front, and so
  on in every section), 64 at 10 bits, what the helpers already used;
- colour matrices: the stock normal-light set, one per colour temperature
  band, rows summing to 1. The macro's and ultra-wide's are the wide's but
  for one band, a shared starting point rather than their own; the front's
  were hand-edited (bands of uneven strength). Stock also has a flat
  matrix for the light level its triggers mark as brightest, and one that
  looks like the flash's; we use neither. Automatic white balance picks the
  matrix by the colour temperature it reads off the `ctCurve` below
  (libcamera patch 0059: the curve's point nearest the grey's colour). The
  generic estimate it used before read the wide's D65 grey as 5592 K and
  its A grey as 3217 K; the stock fluorescent TL84 point now reads 3912 K,
  inside stock's own 3600-4200 K band. The matrices
  are strong (diagonals 1.5-2.1): on the CPU debayer, which has no
  denoise, expect more colour noise in low light;
- white balance: the stock reference points (raw grey R/G, B/G under
  horizon, A, D50, D65 and D75) as each tuning's `ctCurve`, which picks
  the matrix and allows setting ColourTemperature;
- lens shading: a radial fit to the stock normal-light meshes (17x13 per
  channel), averaged over their three illuminants. Stock corrects the
  corners by 4.5-4.8x on the wide, 4-4.5x on the macro and ultra-wide and
  about 3x on the front; the fit is within 7% on the wide, 15% on the
  macro and ultra-wide (their falloff isn't radial) and 5% on the front.
  Only the GPU debayer applies it (the default): with the CPU's the
  corners stay dark. Stock has a milder set too (about 2x on the wide),
  by its triggers for low light, against corner noise; ours is one
  strength for all light.
- saturation is 1.0 on all four (it was 1.1 with no matrix): the matrices
  carry it.

The S5KHMX driver offers a mode only if the DT's `link-frequencies` lists
its rate, so the DT lists all four.

On the phone, one step per boot, each read before the next:
1. `modprobe -a qcom_pm8008 qcom_pm8008_regulator`: dmesg shows seven
   regulators; none is on.
2. Step 1's modules (nothing stays loaded across a boot), then `modprobe -a
   i2c_qcom_cci s5khmx s5k5e9 ov13b10 s5k3t2`: each sensor reads its chip id
   (dmesg); a mismatch or no answer names the sensor to look at.
3. `apollo-camera enable`, then `cam -l` lists four cameras; `cam -c 1
   --capture=3 --file=/tmp/f#.ppm`, and so on for each.
4. The wide's extra modes, the first use of the faster C-PHY rates:
   on by `omamobile-apollo.conf` in `/usr/lib/modprobe.d`; one capture per mode, slowest link first, reading dmesg
   for CSID or CSIPHY errors after each: `cam -c 1 -s
   width=5760,height=4320 --capture=3` (880 Msym/s), then 4864x2736 and
   6016x4512 (1.8 Gsym/s). The 24 Mpixel crop is full resolution: check
   its frames are plain Bayer, not the sensor's 2x2 colour pattern. A file
   of that name in `/etc/modprobe.d` turns the modes off again.
5. Autofocus on the wide and macro (the macro's motor is reported not to
   move there: check it with `v4l2-ctl -d` on its subdev); the flash as a
   torch: `/sys/class/leds/white:flash/brightness`.
6. The camera app; then try the GPU debayer (`LIBCAMERA_SOFTISP_MODE=gpu`)
   with a GPU hang watch in dmesg.
7. Colour, against the MIUI reference shots (below): each camera on the
   same scenes, then on the GPU debayer a white wall filling the frame with
   lens shading on and off (`LensShadingCorrectionEnable`): with it on, the
   corners should come within about 10% of the centre, not brighter. Then
   adjust the tuning files, not the stock values in NOTES.

### 27 megapixel photos (2026-12-25)

The camera app takes its wide stills from the 6016x4512 mode, on the phone:
30.0 fps with no driver error, plain Bayer, right colours, a 3.9 MB JPEG in
0.3 s. The preview stays at a quarter of it.

- The outermost rows came out as a pink line: the debayer has no neighbours
  for them. The app's sizes (6000x4500, 2992x2244) leave them out.
  The GPU debayer needs a height in fours: at 3000x2250 every frame fails
  ("debayerGPU failed"), the preview is black and the app aborts on closing.
- The first two photos, from the hand in a moving car, were in focus but
  smeared: libcamera's exposure loop goes to 1/30 s before it adds gain. The
  app now takes the still at 1/100 s and makes up the light with gain, up to
  16 (`still_shutter_us`, `still_max_gain` in `lenses.toml`; our patch in
  `packages/omacam`; "Less hand shake" in its settings).
- Photos came out up to two stops too bright: the exposure was judged before
  the lens shading correction, which on this lens is 4.5x in the corners and
  2.2x on average. libcamera now counts it in (patch 0061): the same scene went
  from a mean of 0.75 to 0.37, with 0.40 the aim.
- Try captures with `cam` as the user, not root: root gets its buffers from
  the small contiguous heap and fails with "dma-heap allocation failure".

### Focus in a dim room (2026-12-25)

The macro camera swept through focus on a tap and then settled out of focus.
Not the motor (DW9714) and not a delay: at full gain the sharpness libcamera
measured, the difference between neighbouring samples, was all grain, within
10% over the whole range, and the scan ended wherever it read highest (1015 on
one tap, 0 on the next). Patch 0062 also compares averages of 4x4 samples;
with it three close-ups in the same room came out in focus. To see a scan:
`LIBCAMERA_LOG_LEVELS=IPASoftAf:0 LIBCAMERA_LOG_FILE=/tmp/af.log omacam`.

Without a tap the lens often stayed where it was when the phone turned to
something else (reported by the owner; seen in the same log). Patch 0064: a scan
near the last position has to find a peak worth having, and a change of the
scene's light starts one over the whole range. Tried with the torch: on, off and
a steady view between give one scan each and none.

Two more faults found while turning on the front camera's 20 megapixel mode
(2026-12-25): every camera's pictures had a tinted first row, as the GPU step
took the wrong neighbour at the frame's edge (patch 0065; the row went from
175/109/49 to the 139/147/123 of the ones below), and the white balance could
start from a black first frame with a red gain of 0.00001, then needed seconds
(patch 0066). The front camera's photos are 5168x3872 since; the last four
columns of the sensor's 5184 are black.

The preview at 5x was in blocks (2026-12-27), which looks like missed focus and
isn't: GTK drew the frame at the screen's logical width, 450, and the app
stretched that. omacam patch 0009 lays it out in screen pixels, so 1x is sharper
too, for a few per cent more of a core.

Autofocus was a second fault. It measured the middle half of the whole frame
whatever the zoom, so at 5x mostly what was out of the picture, and a tap's
window covered three quarters of the view. For a label 1 m away the lens is
sharpest at about 1130, moved by hand; autofocus stopped at 1290 to 1330, or
1064 and 1084 after a tap. omacam patch 0010 makes both windows follow the
zoom: 1054 without a tap, 1111 and 1125 after one.

### Red dots in the dark (2026-12-28)

Three photos of a dark desk with a blue-lit keyboard were full of red dots. The
automatic white balance took the scene for grey and set red to 4.0, its limit,
and blue to 0.33, at a gain of 128: the grain in the red came out four times as
strong, and white keys orange. libcamera patch 0068 keeps the gains within about 22%
of a real light on the tuning's `ctCurve`; for those photos that is red 2.4 and
blue 1.2. omacam patch 0011 takes photos past a gain of 32 from the preview's
mode, a quarter of the pixels with less grain ("Less grain in the dark" in its
settings). Worked out from the photos' logs; to be seen on new ones.

A black armrest had red dots with an ordinary white balance too (2.4 and 1.4):
at a gain of 128 such a picture is only noise, and clipping at black keeps its
upper half, most of it red. libcamera patch 0069 fades the colour of shadows
under a luminance that grows with the gain, before the clipping. A simulation
that gives the photo's numbers without the patch (black at 6.6, 3.4, 3.8 of 255)
gives an even black with it; colours darker than about 25 of 255 pale at that
gain.

**Hot pixels (2027-01-01).** Two more photos of the dark desk still had red dots, and about
200 of them sat in the same places in both (24 would by chance): pixels of the sensor that
glow by themselves. The correction in libcamera's patch 0055 takes only those that stand
out by 82 of 1023, but at the highest gain 15 show already. Patch 0070 also takes weak
ones, if they stand alone: twice as high as all eight of their colour around them, and the
four others right beside them less than half as high, which light would have reached. On
raw frames of a dim room it finds over half of the strong ones, where the old rule found
none, and changes about 20 other samples of 6.8 million. `photo-clean` 0.2.0-2 does the
same in all 10 bits before its network, which took them for detail: of 400 added to a dark
frame 314 were still plain to see without it, and none with it.

On the phone (1280x960 preview, highest gain, averages of 6 frames), dots that stood out by
10 of 255 went from 20 without any correction to 7, those by 40 from 5 to none.

### The 108 megapixel mode (2026-12-25)

The stock full mode (12032x9024) streams: kernel patch 0040 adds it, offered
with `full_mode=1`, and lifts camss's 8191 pixel limit. About 7 to 10 frames a
second on the 1798 MHz link, 135.7 MB a frame as packed raw.

The colour filter covers 2x2 pixels (GG RR / GG RR / BB GG / BB GG), seen in a
frame lit by the torch, and the 5760x4320 full-resolution crop is the same. The
sensor does not rearrange it in either, so an ordinary Bayer debayer gets the
colours wrong, and a frame as RGBA would be 434 MB.

The camera app therefore develops the raw frame itself (`packages/omacam`,
patch 0003), behind a button beside HDR:

- libcamera runs the mode as a raw stream beside a 2992x2244 processed one,
  whose colours are wrong and which is only there for the exposure controls to
  work. Nothing in its exposure loop or white balance can be used (every colour
  averages the same), so the app sets the preview's by hand. At one exposure
  and gain a pixel of this mode reads 0.50 times a pixel of the 27 MP mode or
  the preview's: hence `light = 2.0`.
- Green is interpolated between blocks along the smaller gradient, plus the
  detail of the red and blue samples themselves; then red and blue from
  smoothed colour differences. In a simulation on a photo, with a slightly soft
  lens, that is 2.4 dB nearer the truth than a perfect 27 MP picture enlarged;
  with much noise it is no better, so the mode is for good light.
- No 2x2 or 4x4 pattern is left on a flat surface (under 0.6 of 255 levels in
  the middle, 1.1 in a corner), so the module's own remosaic calibration isn't
  used.
- On the phone: 0.8 s to the frame, 8 s to develop, 1 s to save. The app takes
  1 GB meanwhile, with 2.6 GB still free.

Patch 0063 to libcamera keeps the mode from applications that name no size.

### Video and the flash in the camera app (2026-12-25)

`packages/omacam`, patches 0004 to 0006, tried in the app on the phone:

- Video is encoded by the chip (`v4l2h264enc`, patch 0042 for its bitrate),
  H.264 High at 12 Mb/s for 1080p30, 21 at 60 fps. For the same source it took
  2.1 s of processor time against 7.6 s for x264's fastest setting.
- Frames carry the camera's time, not that of their arrival: at 30 fps 143 of
  151 are 33 ms apart, where they were 20 to 48.
- 60 fps on the ultrawide comes from its preview mode; about one frame in 14 is
  missed in the camera's processing.
- 60 fps on the wide camera has a sensor mode of its own (patch 0043, omacam
  0006, `video60` in the lens table): 1920x1080, 6x6 binned, 96 % of the
  picture's width, at up to 120 fps (120.06 measured through the GPU). The
  preview restarts into it for video at 60 fps. Of 302 frames 295 were 16.7 ms
  apart. The driver's default for it is 30 fps, so that other software asking
  for 1080p doesn't get short, dark frames. It needs its C-PHY rate, 748.8 MHz,
  in the device tree: the next boot image.
- 4K is 3840x2160 at 30 fps, about 45 Mb/s, on the wide camera (its 4864x2736
  mode, scaled on the GPU) and the ultrawide (omacam 0007, `video4k`). The frames
  are still copied by the processor, four of its cores' worth: the ultrawide
  missed 5 frames of 150, the wide camera 23 of 209. Handing the GPU's buffers to
  the encoder is what's left to do; 4K at 60 fps would need it.
- Without a rate asked for, our libcamera now keeps to 30 fps (patch 0067). A
  program that wanted 720p, as for a video call, got the sensors' small modes at
  120 fps, no frame exposed for longer than 8 ms.
- The front and macro sensors' drivers stated the link's rate as the pixel rate
  (patch 0044): the front camera's frames were stated 2.7 times too long, so were
  its exposure times, and the anti-flicker steps missed the lamps' period.
  Stated and measured rates of a mode are quick to compare: `cam` prints the
  frame rate, and libcamera's log the frame durations.
- The flash is the lamp's steady light (`white:flash`, through logind), on for
  about 1.5 s until exposure has settled, then the photo. The rear light sensor
  read 6500 lux beside it. logind refuses callers without a seat, so over SSH
  start the app with `systemd-run --user`.

### The wide camera's stabiliser (2026-12-25)

A ROHM controller of the BU24xxx family at 0x0e on the wide camera's bus, with
its own gyroscope. Nothing answered there before: its supply is the motor rail
L6P, which nothing switched on, and it has to be up before the sensor's reset
is released. `apollo-ois` (ours) does what the stock camera does, taken from
its sensor module file and Xiaomi's published `cam_ois_core.c`:

1. the clock (0x82xx: the PLL, from the sensor's 19.2 MHz);
2. the program, `apollo_ois.prog`, to 0x80, then the coefficients,
   `apollo_ois.coeff`, to 0x88. Both come from the phone's vendor partition
   (`omamobile-apollo-firmware`). Status 0x84f7 goes from 0x0100 to 0x0104 when
   the program is accepted;
3. 0x8c 0x01 starts it; the module's adjustment (38 bytes at 0xba6 of the
   camera EEPROM) goes to the 19 registers of Xiaomi's `OISAddressArray`, then
   18 settings;
4. 0x847f: 0x0d0d stabilises, 0x0c0c holds the lens in the middle.

Values are written low byte first and read high byte first. Two things in the
bus driver were in its way (patch 0039): register reads need a repeated start,
and at 1 MHz the chip stretches the clock.

Tried on the phone with the device tree node added at run time: program version
4, running with the camera and off after it, its gyroscope's readings moving
with the hand. Switch it off with `echo 0 >
/sys/bus/i2c/drivers/apollo-ois/*/stabilise`. The node needs the next boot
image.

Before unlock day, on MIUI (it is gone once we flash): with each of the
four cameras, the stock camera app's Pro mode if it has one, photos of a
white sheet of paper filling the frame (daylight from a window, then under
a warm indoor bulb), a white wall filling the frame, and a colourful
daylight scene from a fixed spot. Copy them off the phone with their EXIF.

Measured on 2026-12-27, held in one hand, the stabiliser off and on in turns of
1.5 s, 640 pixel frames, three runs (14 turns off, 13 on). Medians of the turns,
the chance of such a difference by luck in brackets:

| | off | on |
|---|---|---|
| movement from frame to frame | 0.71 px | 0.21 px (0.006) |
| frames that moved under 0.3 px | 19 % | 57 % (0.006) |
| wobble about the hand's own drift | 2.66 px | 1.19 px (0.18) |

It takes out the tremor. The hand's slow drift is beyond the lens's travel, so
some turns with it on moved as much as those without.

## Carrier: Three UK

Three UK has no 2G and switched 3G off, so every call is VoLTE: no IMS, no
calls. The modem's carrier profiles (MCFG) are in the Global ROM's
`NON-HLOS.bin`, `image/modem_pr/mcfg/configs/mcfg_sw/`; Three UK's is
`generic/EU/H3G/Commercial/UK/mcfg_sw.mbn`, in both Qualcomm's list
(`mbn_sw.txt`) and Xiaomi's (`oem_sw.txt`, the one MIUI loads into the
modem), and it carries Three's IMS settings. MIUI loads the profiles into the
modem's EFS, and the modem picks one by SIM; our build runs from copies of
that EFS, so it inherits what MIUI left.

Before unlock day: put the Three SIM in the Mi 10T Pro on MIUI, make a call
and check VoLTE (Settings, SIM cards: the VoLTE switch, and "4G"/"VoLTE" in
the status bar during the call). That proves Three accepts this phone for
VoLTE and leaves the Three UK profile active in the EFS we copy.

On the phone: `qmicli -d qrtr://3 --pdc-list-configs=software` lists the
loaded profiles and the active one; if Three UK's isn't active,
`--pdc-activate-config` with its id (from the list), then restart the modem.

## Daily use: battery, sleep, waking

- **Power key**: a short press opens the system menu, as on the Pixels
  (`logind.conf.d/10-omamobile-power-key.conf`; before 0.6.0 it powered the
  phone off). A long press is the PMIC's hard reset.
- **Battery and charging**: the PM8150B's own charger and fuel gauge
  (`qcom_pm8150b_charger`, `qcom_fg`, both in the kernel; Clap404's port
  reports both working). The charger's float voltage comes from the DT
  battery's maximum, 4.48 V (the stock battery profile's maximum). Without fast
  charging, expect the PMIC's own rate at 5 V.
  **Never charge with a kernel older than patch 0037** (0.7.0 and before):
  the driver used the PMI8998's voltage scale, so the limit was 4.93 V. On
  2026-12-24 and 25 the battery spent about 93 minutes over 4.48 V and
  reached 4.62 V. 0037 alone isn't enough: by the fuel gauge the charger holds
  the battery 22 mV over the setting and 11 mV more per ampere (set 4.33, 4.36,
  4.39 and 4.45 V, held 4.358 V at 0.59 A, 4.391 at 0.80, 4.424 at 1.02 and
  4.488 at 1.46), so patch 0041 sets 60 mV less than the maximum
  (2026-12-26: 4.454 V at most from 58 to 71 % at up to 1.46 A, 36 °C). The
  limit works when it is set below the present charge: off within 6 s, on
  again once it is raised. On 2026-12-26 it stopped by itself at
  80 % on the way up from 65 % (current 0, 33 °C). The night before, a watch
  script had cut a charge at 71 %. With charging off and the cable in, the
  gauge then rose to 81 % in two hours without any current, correcting itself
  at rest, so its percentage can be 10 points low during a charge. Check:
  register 0x1070 of the PM8150B (USID 2) must read 0x52 (3.6 V + 82 * 10 mV).
  0041 also corrects "Not charging", which the last part of every charge read.
  On the phone (2026-12-24) a plain charger gave 0.9 to 1.15 A at 4.7 V, and
  the battery took about 0.2 to 0.5 A with the screen on. Kernel patch 0022
  corrects the status, which read "Discharging" meanwhile, the input current
  (it read a fifth) and the charger's burst of events every 3 s.
- **Battery percentage**: the gauge itself counts, from its own memory. The
  PM8150B here is revision 2 (0x103 of USID 2 reads 02), whose words are not
  revision 1's: BATT_SOC 455, FULL_SOC 461, MONOTONIC_SOC 469 (the _v2 ones in
  qpnp-fg-gen4.c). The percentage is BATT_SOC over FULL_SOC. Before patch 0038
  a full battery showed 99 %.
- **Fast charging (33 W)**: off until `apollo-usbc enable` (a restart) and
  then `apollo-fastcharge enable`. One TI
  BQ25970 charge pump (I2C 15 at 0x66, IRQ on GPIO 68; the stock DT's SMB1390
  nodes are disabled leftovers) halves a USB-PD PPS supply's voltage into the
  battery. Kernel patch 0020 makes its driver safe to drive (no blind enable
  30 s after plug-in, ADC readings, a read-only `state` file, no sleep while
  it runs); patch 0021 lets the PM8150B charger hand charging over
  (`charge_pump` on `pm8150b-charger`, handed back on unplug, the charge
  limit still wins). The DT adds the pump with stock's limits and the PD
  port as a sink only (5 V and a 3.3–11 V PPS range), apart from the USB
  gadget, which stays as it is. `apollo-fastchargd` is the policy, after
  Xiaomi's: PPS of 10 V and 2 A or more, battery 10–48 °C, 3.5–4.35 V and
  under 95 % to start; bus voltage stepped 20 mV at a time toward at most
  3 A on the bus and 6 A into the battery, battery held under 4.45 V and eased off
  from 40 °C, pump off below 2.2 A for 10 s (the PMIC finishes), at 120 °C on the pump die
  (eased from 90 °C), on any pump fault, at the charge limit or on a stop
  signal; it always leaves the pump off, the PMIC on and 5 V selected. After a
  taper, fault or limit it waits for a replug. Not done: QC3 chargers (5 V
  only), wireless (this model has none). Unknown: whether the stock 33 W
  brick offers PPS (a PD 3.0 PPS charger of 33 W or more does); an SC8551
  pump (some phones) would fail to probe, and a NU2105 one is refused (no
  register map).
  First run (2026-12-27, a 140 W power bank with PPS to 21 V, 70 to 75 %, the
  policy capped at 3 A into the battery): the pump is a BQ25970 (ID 0x16), its
  die reads 34 °C at rest and 38 °C at work, no faults. The battery went from
  1.45 A (PMIC) to 2.75 A before its voltage stopped it. Two things changed
  for it. The gauge reads about 50 mV above the pump's own ADC at 2.8 A (6 mV
  at rest), so the policy now holds 4.45 V by the higher of the two; and it
  closes the gap to the starting voltage at once, as the battery sags 0.2 V
  when the PMIC stands aside (4 s instead of 22). A `faults=0x80` before the
  first switch-on is the chip's power-on battery limit, lower than ours; it
  clears when the pump goes on. This battery drops about 0.14 V per amp, so
  above 70 % it can't take much more than 2.4 A.
  Full run (the same day and power bank, the 6 A cap): from 27 % at 3 A, then
  6 A from 29 %. It climbed to 5.3 A in a minute and there met 4.45 V: 9.2 V
  and 2.7 A on the bus with the phone's own use on top, about 27 W, and 23 W
  into the battery. 42 % to 67 % took 13 minutes. The current falls with the
  voltage held, 4.4 A at 43 %, 3.3 A at 57 %, 2.6 A at 66 %, and at 73 % the
  pump handed over to the PMIC. The gauge's highest reading was 4.454 V, the
  pump 49 °C, no faults. The battery warmed from 38 to 43 °C in three minutes,
  so the current now eases off by 0.6 A for every degree from 40 °C (3 A at
  45 °C, never under 2.4 A), which stock doesn't do: 42 °C was the most from
  then on. Now and then one PMIC reading times out (`Connection timed out`);
  the next one is fine.
- **Flat battery**: at 3 % the phone powers off cleanly
  (`UPower.conf.d/50-omamobile-critical.conf`).
- **Wi-Fi and Bluetooth addresses** (`apollo-addr`, never run on the phone):
  Xiaomi's Bluetooth firmware holds only a placeholder address, so without one
  from us the kernel leaves Bluetooth unconfigured (`btmgmt config`). Android
  reads both from the modem's NV. Write down both from Android's Settings >
  About phone > Status before unlocking, and put them in
  `/etc/omamobile-apollo/addresses` as `WIFI=...` and `BT=...`. Without the
  file, Wi-Fi's comes from persist (`wlan/wlan_mac.bin`, read-only) and
  Bluetooth gets a private one made from the machine ID.
- **Charge limit**: the Settings app's Battery page (50 to 100 %), through
  kernel patch 0013: `charge_control_end_threshold` and
  `charge_control_start_threshold` on `pm8150b-charger`. The PMIC has no
  stop by state of charge, so the driver switches charging off at the limit
  and on again 5 below, by the fuel gauge's capacity (on each of its change
  reports, at plug-in, and every minute while awake on the cable); the phone
  runs from the charger meanwhile, and the status reads "not charging".
  Asleep on the cable the gauge wakes it at every percent (0061). The saved
  limit is applied at boot (`charge-limit.conf`, udev rule 75,
  `omamobile-charge-limit-apply.service`, as on the Pixel 8 Pro).
- **Sleep** is Omamobile's (`omamobile-sleepd`, off until
  `omarchy-toggle omamobile-sleep on`), suspend-to-idle only
  (`sleep.conf.d/10-omamobile-apollo.conf`). The modem goes to M3 with
  its link off and wakes the phone through WAKE# (patch 0056); where that
  can't be, 0011 keeps it in M0 with the link up. ModemManager runs
  with `--test-quick-suspend-resume` (`ModemManager.service.d/10-apollo.conf`):
  by default it drops every modem before sleep and probes again after, which
  would leave nothing to wake the phone; quick mode keeps the modem and puts
  it in "terse" mode instead (registration and signal-strength reports off,
  calls and texts on) and re-reads its state on waking.
- **Alarms**: `WakeSystem=` timers program the PM8150 RTC's alarm through
  the kernel's alarmtimer, which counts from the RTC's own reading, so the
  RTC's wrong time (it can't be set, `apollo-rtc`) doesn't matter.
- **Backlight**: the user may switch it off (`bl_power`, udev rule 20), as
  Omarchy's display off and the sleep path expect.
- **Wi-Fi power save** is on, and needs patch 0033 with the wifi node's
  `qcom,external-sleep-clock`. ath11k has every QCA6390 time its sleep with
  the chip's own clock, as laptops must; here that one is so far off that the
  chip misses its beacons: every broadcast lost (ARP too: the phone fell off
  the network), packets to the phone 0.7 s late on average and 1.6 s at worst.
  On the PMIC's 32 kHz clock: 36 broadcasts of 36, 105 ms on average, 210 ms
  at worst, which is the router's DTIM of 2 (2026-12-25). What the phone starts
  itself was never slow (12 ms more on the first packet). `iw dev wlp1s0
  get power_save`; a conf.d file with `wifi.powersave=2` turns it off.

On the phone, in this order (each with the modem on unless said):
1. `rtcwake -m freeze -s 20` with the modem off, then on: the phone comes
   back, `mmcli -m any` answers, a call goes out.
2. Asleep, call the phone and send it a text: it should ring within a few
   seconds; `/sys/kernel/debug/wakeup_sources` names the MHI device.
   If it doesn't wake: the MSI may not reach a sleeping cluster (it isn't a
   PDC line); try with the cluster idle state off, or wire the PCIe WAKE#
   (GPIO 87) as a wakeup.
3. `tools/alarm-wake-test check`, then `SUSPEND=1 arm`: the alarm wakes it.
4. Plug the charger in while asleep: it charges (the plug-in IRQ wakes).
5. A night asleep: count wakeups and the % lost. `journalctl -u
   ModemManager` shows "terse" before each sleep; wakeups the MHI device
   still causes with terse mode on are mobile data (push messages and the
   like), not reports.
6. Charge limit: Settings, Battery, 80 %; on the cable the charger's
   `status` goes "Not charging" at 80 and charging resumes at 75
   (`dmesg | grep "charge limit"`).
7. Fast charging, its own boot after the Type-C port's (9 under Gates):
   `apollo-fastcharge enable`, then a PPS
   charger at about 30 %. `apollo-fastcharge status`: "pump on", bus about
   9 V and up to 3 A, `faults=0x00`, `tdie_dc` sane (body temperature at the
   start). Unplug: "pump off: unplugged", the PMIC charges again on the next
   plug-in. A plain 5 V charger: "no PPS", ordinary charging. If anything
   looks wrong, `apollo-fastcharge disable`.

### USB host on the phone (2026-12-27)

A USB-C to USB-A adapter with a SATA drive in a USB case (uas): host role and
5 V within half a second of the plug, 300 MB read raw at 29.7 MB/s, 100 MB
written through exFAT at 40 MB/s and read back the same. The plug's first
tries dropped out after two seconds ("CC2: 2 -> 0", the drive never listed):
the phone's case kept it from seating.

The storage guard took the drive for the phone's own: `sdg1` read-only and
hidden from the desktop. Its udev rules now leave a disk with a USB parent
alone (device package 0.6.21). All 122 of the UFS's nodes were the same before
and after. In the initramfs nothing changes: the port's driver is a module, so
no USB disk is there yet.

### Battery check list (on the phone, once it runs itself)

Measured with `tools/power-ab` (on the phone, as root, the cable out; it
alternates A and B so drift cancels out). Screen at 144 Hz throughout: the
owner's choice, and refresh rate barely moved battery life on their laptop.
In this order, each against the one before:
1. `power-ab baseline`: the noise floor.
2. Asleep against awake, screen off. `power-ab s2idle` needs the gauge's
   charge counter, which the PM8150B gauge driver (`qcom_fg`) doesn't offer
   yet (only `current_now` and the %): add it first (the gauge's CC_SOC, as
   Xiaomi's `charge_counter`), or use step 6's night. Asleep should be well
   under awake; if not, `/sys/kernel/debug/wakeup_sources` and
   `/sys/kernel/debug/pm_genpd/pm_genpd_summary` say what stays up.
3. `power-ab units --units ModemManager.service` with the modem on: what
   keeping the modem in M0 for calls costs (kernel patch 0011). If it is a
   lot, try PCIe L1 substates on the modem's link before anything else.
4. `power-ab units --units hexagonrpcd-sdsp.service` with the sensors on.
5. `power-ab ufs-delay --delay-ms 4`: stock Android's Hibern8 delay.
6. A night asleep, modem on: the % lost and the wakeups (step 5 under
   Sleep).
Results go in this file with the date and kernel.

## Build

Before every image build, and before any feature for the whole system
rather than this phone (Android apps, say): `git fetch upstream` and read
what Omamobile has added since our base (`git log HEAD..upstream/main`).
Take what applies; don't build what it already has.

    WORK=DIR device/apollo/kernel/build
    DEVICE=apollo KERNEL_OUT=DIR/out bin/omamobile initramfs
    KERNEL_OUT=DIR/out device/apollo/build-images
    tools/local-key-init apollo
    tools/fetch-published --channel stable PKGS
    tools/build-packages --local apollo --import PKGS packages/libcamera packages/qrtr \
        packages/tqftpserv packages/modemmanager packages/msm-modem-uim-selection \
        packages/81voltd packages/q6voiced packages/hexagonrpc
    make -C fingerprint -f Makefile.apollo BIONIC=DIR_WITH_BIONIC
    tools/build-packages --local apollo --force packages/omamobile-device-apollo
    KERNEL_OUT=DIR/out tools/build-rootfs --local apollo --allow-missing "mesa vulkan-panfrost"

If build-rootfs says a dependency of `aquamarine` or `hyprland` can't be met,
Arch Linux ARM moved a library under Omamobile's build (2026-12-20:
`libdisplay-info` 0.4). Omamobile's pin file is not read for a local build:
take the old package out of PKGS and the local repository, put Arch Linux
ARM's rebuild (its signature checked) into `out/apollo/repo/aarch64`, and run
build-packages, which signs and indexes it.

`build-images` writes `boot.img` and `boot-probe.img` together. Without the
`make` line (Fingerprint, above) the package warns and has no fingerprint.

Name every package of ours: build-packages skips one already built at its
version and rebuilds one whose version moved, but a package left off the line
stays at whatever the repo holds. The device package is forced while its
version doesn't move with its contents (bump `version` for a release, or phones
won't take it as an update). Check the image's MANIFEST against the
tree's versions before calling it done.

Take `mesa`, `vulkan-panfrost` and `vulkan-mesa-implicit-layers` out of PKGS
first: Omamobile's Mesa has no Adreno driver, and would win over Arch Linux
ARM's. Take out Omamobile's `libcamera`, `libcamera-ipa`, `libcamera-tools`,
`gst-plugin-libcamera` and `python-libcamera` too: `--import` replaces a
package of the same name whatever its version, so their build (without our
patches 0058 to 0060) goes over ours (the first 2026-12-20 image went out
with it). The device package asks for `mesa>=1:26.3`, so an image with the wrong one
doesn't build.

**Before anything is published:** `device/apollo/check-readme` (the README names
every change), and `device/apollo/check-release ROOTFS.img.zst.part*
boot.img boot-probe.img` (under a minute). It fails on SSH keys, saved networks, VPN files,
passwords, host or signing keys, and on any term of the owner's private list
(`~/.config/omamobile/private-terms`) anywhere in the images. Never publish what
`personalise` wrote.

`device/apollo/personalise ROOT.img.zst OUTDIR SSH_KEY.pub` adds the owner's
name, PIN, Wi-Fi and SSH key and writes `userdata.img`. Always give the key:
password logins are off, so without it a dead screen or touch leaves no way in.
It needs the public half of the key the image's packages are signed with
(`keys/apollo` here, or `KEY_DIR=` with the release's `public.asc` and
`fingerprint`).

## Seen in QEMU (`device/apollo/vm`), never on the phone

The guard holds (persist, EFS and boot read-only). First boot finishes, the
firewall is up and no unit fails. The second boot comes up on the lock screen;
a wrong PIN is refused, the right one opens the home screen. This says nothing
about the panel, touch, GPU, Wi-Fi, sound or the bootloader.

Last run 2026-12-20, image 2026.12.20 with V14.0.1.0 Global's partitions: the
first boot copies the firmware (modem, bluetooth, vendor, recovery) and
restarts once; Omamobile's own first-boot setup then runs on the next boot
(4.5 min in QEMU) and the phone comes up locked. Only `apollo-speaker-cal`
fails, as it should with no sound card. `apollo-usbc`, `apollo-watchdog` and
`apollo-fastcharge` (refused without `apollo-usbc`) switch as written; the
watchdog file is removed again by disable. In a 3.5 GB VM with software drawing,
zram filled once after the desktop started (two swap write errors); the phone
has 8 GB and a GPU, but look at `free -m` on the first boot there.

2026-12-24, image 2026.12.24 (0.6.2): the same, with `apollo-addr` setting a
test link's address from the owner's file and upower's critical action
`PowerOff`. The Bluetooth half has only run against a stand-in `btmgmt`.

## Checked against Xiaomi's own ROMs, off the phone

V14.0.3.0.SJDEUXM (EEA) and V14.0.4.0.SJDMIXM (Global), each for all of it,
and V14.0.1.0.SJDMIXM (Global), the version on the owner's phone (2026-12-20:
its `apollo` overlay is byte for byte 14.0.4's, same `boot` header, and the
QEMU run above used its partitions). The order of overlays in `dtbo` differs
between them; ABL picks by board-id.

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

Use the computer that built the images: the initramfs of both lets in only the
SSH keys in that computer's `~/.ssh/*.pub`. Before unlock day, check that
`modprobe -n cdc_ncm` works there (after a kernel update it doesn't until a
restart, and then the phone's USB network never appears).

A release's `boot.img` and `boot-probe.img` carry no SSH key at all, so they
let nobody in over USB and step 3's backup can't be made with them. Build your
own two from the release's tag (Build, above) on the computer you install from.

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
the bootloader (not `flash_all_lock`). Our `boot` says security patch 2023-06,
so once it has booted, take V14.0.4.0 Global (2023-06) or newer, not the
V14.0.1.0 (2023-03) the phone came with: Android's key storage can refuse an
older patch level than the last one it saw.

## Before offering this to Omamobile

A separate fork for now (owner, 2026-12-19); the owner talks to the
maintainer first. Phones without slots are allowed: CONTRIBUTING §3.1
"Phones without A/B slots" (the Xiaomi Mi 8 has an entry). Their rules,
against this build:
- an entry in that table first (`boot` only, fastboot by Volume Down +
  Power), written in the device PR, never an exception of its own;
- `boot` and `userdata` only, through `bin/omamobile` and
  `tools/install-phone`: the installer has no single-slot mode yet (it writes
  `<image>_b` or the active slot), so that is shared work, and this build's
  `vbmeta` fallback goes;
- a full backup first (gate 2), the storage guard by name, the no-USB-host
  panic reviewed (`INITRAMFS_USB_RECOVERY=no`): already so.

Also:
- only boot images and `userdata` are flashed: `vbmeta` must stay stock's;
- Linux never writes the modem's NV: already so (the EFS copies on userdata).

## Gates

1. `boot.img` with `omamobile.initramfs`: SSH over USB, guard holds, partitions listed
2. Backup of every partition but `userdata` and `super`
3. Root on `userdata`: lock screen, touch, GPU
4. Wi-Fi, Bluetooth, sound
5. Modem, after gate 2's backup is checked (`apollo-modem enable`)
6. Sensors, clock
7. Fingerprint, one step per boot (Fingerprint, above)
8. Cameras, one step per boot (Cameras, above)
9. Type-C port, its own boot: `apollo-usbc enable`, restart. The computer
   still gets the USB network (`apollo-usbc status`: role device); unplug and
   replug it; then an OTG adapter with a USB stick: `lsusb` lists it, and
   back on the computer the USB network returns (`journalctl -t
   apollo-usb-gadget`). If the USB network is lost: Wi-Fi SSH, `apollo-usbc
   disable`, restart. Then USB-C headphones on the adapter (`aplay -l`)
10. Fast charging (`apollo-fastcharge enable`, check 7 under Sleep)
11. IR blaster: the Remote app, or `ir-ctl -d /dev/lirc0 -S nec:0x40`
    at a TV, or at a phone camera (the IR LED shows as a flash)
12. Restart on a hang: `apollo-watchdog enable`, restart; `apollo-watchdog
    status` shows the watchdog active. Test once: `echo c >
    /proc/sysrq-trigger` (a crash on purpose) restarts the phone in about 10 s,
    and the crash log is in `/var/lib/systemd/pstore`
13. Battery (Battery check list under Daily use)

## Screen scale

- 2.4, so 450x1000 logical. At the shell's usual 3 the 1080 px panel is only
  360 wide and desktop apps run off the right edge. The camera-hole inset in
  `bar-cutout.json` is in logical px: 60 at 2.4 (144 px on the panel).
- Electron apps get `--force-device-scale-factor=0.77` from
  `~/.config/electron-flags.conf` (584 px wide). Vesktop also has a minimum
  window size of its own; `"disableMinSize": true` in its `settings.json`
  turns that off.
- Thunderbird has a system policy, `layout.css.devPixelsPerPx` 1.8 (600 px).

## Vibration

- Kernel patch 0023. When the motor was slow to stop, the driver reset the
  AW8697 and left it with no registers set and no waveform, so every later
  vibration was a loud scratchy noise until a restart (seen 2026-12-24 after
  an hour of typing). It now forces standby, and reloads after any reset.
- The chip ignores a stop now and then when buzzes follow each other closely:
  2 of 300 on the phone with a 2 ms rest before each. Those end after 50 ms.
- Gesture ticks were often not felt (2026-12-27). `fbcli` takes the end of its
  input for "end feedback right away", and the shell's detached commands have no
  input: feedbackd stopped the motor 0.3 to 6 ms after starting it. The shell
  holds the input open now. feedbackd's own tap is 7 ms, of which the motor runs
  3 (it starts 4 ms late): `feedbackd/qcom,kona-mtp.json` makes it 20.
- An incoming call now and then went BZZZT beside the ringtone (2026-12-27).
  Its vibration (feedbackd's periodic effect) fades in over half a second, a
  new level every 50 ms, and the driver stopped and started the motor for each.
  Patch 0048 writes the new gain only: one start a second in a trace of the
  chip's registers, where it was ten.
- Safety for every source of vibration (patch 0049): off and on within 30 ms,
  twice in a row, and the motor runs on through the gaps (16 starts became 3);
  10 s at most at a time; and before each start the driver checks that the
  chip still has its settings and loads them when it lost them (tried with a
  reset of the chip behind the driver's back: the next tap was right).
- Strength (kernel patch 0046, 2026-12-27): the driver knew only on and off. It
  now scales the waveform by the chip's data gain (register 0x39), full from
  the ordinary rumble's level up. Measured with feedbackd's
  `max-haptic-strength`: 1.0 and 0.6 give 0x80 (as before), 0.3 0x4c, 0.1 0x19.
  Settings > Vibration sets it. The key taps in `qcom,kona-mtp.json` ask for the
  default theme's level, so they are as strong as they were.

## The equalizer (2026-12-28)

MIUI's "MiSound" has seven levels, -10 to 10 dB, and eleven presets for all sound.
The levels, presets and band limits are in `MiSound.apk`, and `libmisoundfx.so`
draws the curve: the first level for everything, then a high shelf of slope 1
(Q 0.707) at 75, 175, 350, 900, 1750 and 3500 Hz up or down to the next level.
The sound itself is made in a closed module on the ADSP. Settings, Sound plays
that curve as a PipeWire filter (`omamobile-settings`' `backends/equalizer.sh`),
lowered so that nothing goes past 0 dB. In a private PipeWire and WirePlumber
with this phone's speaker filter it is within 0.2 dB of the curve, for the
speaker, for another output, and while the speaker's sink is gone.

WirePlumber 0.5 has two traps there. Smart filters are only linked in a row when
they have the same target, so the speaker needs an equalizer of its own. And a
filter whose target is gone, as the speaker's is in a call, counts as one without
a target: a general filter must come after it, or it plays into it. The speaker
filter now waits for its sink (`node.dont-fallback`, `node.linger`) and can't end
up on the earpiece.

Switching it off paused the song: WirePlumber's `linking.pause-playback` pauses
a player whose output goes away, meant for headphones pulled out, and the
filter counts as one. The filter is now taken out of the path first (`filters`
metadata, `filter.smart.disabled`), and stopped once nothing plays into it
(omamobile-settings 0.1.19). Checked with a song in Firefox on Bluetooth
headphones: it plays on through both switches. It takes half a second.

## The shell's crash (2026-12-31)

Quickshell crashed on 2026-12-28, as a call came in with dead amps, and on
2026-12-31, as PipeWire was restarted by hand: the same frames in both. It takes
any PipeWire error for a lost connection. It then drops the registry first and the
sound devices one by one, and each one that goes re-evaluates the QML lists of
devices (`PwObjectTracker`), which bind the next one with the registry already gone:
`pw_registry_bind(NULL)`. Others have it too, one with the same package on another
ARM laptop. `packages/quickshell` is Omarchy's with two open pull requests: #1460
doesn't bind without a registry, and #1478 takes only an error of the core for a lost
connection, not one of a single device. With it on the phone, PipeWire was restarted
five times: each gave the shell the error that crashed it (core error -32), and each
time it stayed up and connected again. An amp that fails (#1478) hasn't happened since.

Build it with `JOBS=7` or fewer on a 16 GB machine: with 16 compilers, the memory guard
killed one, and the log's end doesn't say so.

## The speakers' tuning (2026-12-31)

The speakers had no bass and were louder than under Android. The filter in
`50-apollo-speaker-eq.conf` came from the vendor ACDB, app type 69937, which on
Android is the low-latency path: system sounds. Music (69936, deep buffer) has no
filter there; it goes through Xiaomi's closed ADSP module 0x1000a100. That module's
settings are readable, in `vendor/lib/rfsa/adsp/misound_res.bin` (tags stored
backwards, "SPKD" for the speakers):

- `COEF`: biquads (b0 b1 b2 a0 a1 a2) for each sample rate, 25 at 48 kHz, 10 of
  which do nothing; `SCAL`: a gain for each of 25 volume steps, all 1.
- `NORM`, `MOVI`, `GAME`: a gain (`AMP0`, 0.85 for music), then `PBE0`, a bass
  enhancer (130 Hz), `MBC0`, a compressor of five bands (300, 1000, 3000, 6000 and
  18000 Hz; thresholds -6 to -12 dB, ratio 2 to 3), and `LMT0`, a limiter at -0.1 dB.

| Hz | 50 | 100 | 120 | 150 | 200 | 300 | 500 | 1000 | 3000 | 4000 | 10000 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| music on Android, dB | -39.7 | -16.0 | -10.4 | -5.5 | -4.9 | -5.1 | -9.1 | -9.0 | -9.8 | -15.6 | -5.3 |
| ours, bottom speaker | -22.4 | -17.8 | -15.5 | -12.6 | -9.2 | -6.5 | -7.1 | -6.8 | -6.2 | -14.5 | -9.4 |

The same dips at 700 and 4000 Hz in both say that it is read right. Ours filters
the bottom speaker only: the earpiece plays everything, 5 dB down, which is loud and
thin. Android's never amplifies (at most -1.8 dB) and cuts more below 100 Hz, so it is
no harder on the speakers. Its filters in PipeWire's `bq_raw` measure as above in a
private PipeWire and WirePlumber. In the package since omamobile-device-apollo 0.6.38,
without the bass enhancer and the compressor: at 20 % volume the amps' protection
counted no excursion over its limit, and by ear it's better than ours was.

Above 65 % on the volume slider the speakers distort (by ear, not measured), so what
was 65 % is now 100 %: the slider is cubic, and 0.65^3 (-11.2 dB) is in the filter's
gain. It holds for everything that plays through the speaker sink, ringtones too;
Settings' equalizer makes room for its boosts and can't pass it. Headphones, Bluetooth
and calls don't go through the filter.

## The speaker buzz (2026-12-28)

The loud buzz ("BRRR") at the start of a sound, often with a video or a
notification and so taken for the motor, was the speaker. The motor's guards
above are for a fault of its own and stay.

- **Cause:** the CS35L41 amps run a protection firmware (400a4 v0.13.0) that
  takes sound in blocks. The driver started it before it switched the amp on, so
  its first sample could come in the middle of a block, and every block was then
  cut in two until the stream ended: junk every 375 Hz. The firmware's input
  positions (0x024005d0, d4, d8) show it: no multiples of 0x4000.
- **Fix (0064):** the amp first, with its input cut; then the firmware; the
  input is connected once a look at the positions finds whole blocks. Up to
  five tries, else that stream stays silent and the log has "Firmware not in
  step, kept silent". One look per start, nothing while sound plays. 42 starts
  at the amps' lowest volume and 5 quiet beeps were clean. The
  `Enable(0) failed: -110` at each power-down went with it.
- **Never** write to the amps by raw I2C: a test that did made both speakers
  boom. 0065 refuses it for every chip with a driver (i2c-dev is built in, so
  from the next image on). The firmware's REINIT commands (4, 3) kill it until a
  restart.
- **Silent from boot (same day):** after a restart both amps' firmware reported
  an error 1.2 s after its first start and never ran again. The start check kept
  them silent, a call vibrated without ringing, and Quickshell crashed when
  PipeWire reported the output's error (the crash is Quickshell's own and
  open). In that boot PipeWire opened the speakers while `alsactl restore` and
  `apollo-speaker-cal` were still writing to them; in earlier boots the restore
  was mostly long done. alsactl had saved the firmware's insides, 90 controls
  with its command register among them, and put them back at each boot. Which of
  the writes stopped it isn't known. Now `apollo-alsa-state` takes those out of
  the saved state, and PipeWire waits for the calibration
  (`apollo-sound-wait`, at most 20 s).
- An amp whose firmware has failed stays silent until a restart: open.
- Test sound with the amps turned down first (`amixer` numid 2 and 20 to 2),
  for a few seconds.

## Sleep on the phone (2026-12-24)

- s2idle works: 13 of 13 sleeps woken by the RTC alarm, ten of them in a row;
  Wi-Fi back in 3 to 5 s, Bluetooth, sound and touch-panel resume fine. This
  is with `cpu-sleep-0-0` (state1) on, the pair that hangs r8q.
- The sensor DSP crashed on waking (`err_qdi.c:1038 ... frpc_dsp`): it asks
  hexagonrpcd for files, which is frozen meanwhile. `system-sleep/10-apollo-sensors`
  stops hexagonrpcd and iio-sensor-proxy before a sleep and starts them after.
- The SoC's own deep states are never reached (`qcom_stats` aosd and cxsd stay
  0), as on r8q. The draw asleep isn't measured yet.
- `ak7375_vcm_resume I2C failure: -6` on each wake: the main camera's lens has
  no power then. Harmless: the lens wakes with the camera (see patch 0032).

## What kept it out of its deepest sleep (2026-12-27/28)

`/sys/kernel/debug/qcom_stats/{aosd,cxsd,ddr}` stayed at 0: the phone froze,
but the crystal, CX and the DDR never went off. Each of these alone was enough,
and all of them were found on the phone. The patches run on it since
2026-12-28, and it still doesn't get there (see the first run below).

| Held by | Why | Fix |
|---|---|---|
| Every bus and the DDR at full speed, awake too | the crypto engine has no driver, and the interconnect core keeps the boot's maximum votes until every consumer has probed (`state_synced` = 0 for `163d000` and `1700000`) | `&crypto` disabled in the DTS |
| UFS clocks | taken again on every resume, 3,459 votes deep | 0050 |
| UFS PHY: crystal, two supplies, awake too | its power count went between 1 and 2, never 0 | 0058 |
| ADSP | hardware votes never given back: the handle in the reply was thrown away, and the LPASS macros held theirs while suspended | 0051, 0052 |
| CPU to DDR bandwidth | voted for sleep as well | 0053 |
| Wi-Fi and modem links | the root ports advertise hot-plug, so the PCI core kept them in D0 | 0054, 0055 |
| Modem | kept in M0 with its link up | 0056: M3, link off, wakes through WAKE# |
| Camera clock controller | a critical clock with the crystal as parent | 0059 |
| DSI PHY's bus clock | only when it freezes with the screen on | 0060 |
| DSI PHY's bus clock, again | `pm_clk` disables it but leaves it prepared, and on RPMh prepared is what votes for the crystal | 0062 |
| ADSP, again | the amps' TDM bit clock (0x204) was switched on with every speaker stream and never off: awake from the first one until power-off | 0063 |

- **M3 does keep QMI.** The earlier note that it is lost was wrong: six rounds
  in s2idle, same ModemManager modem after each. With the link off, a network
  scan started before the sleep woke the phone after 25 s through GPIO 87.
- `rtcwake -m freeze` skips systemd's sleep hooks, and without
  `10-apollo-sensors` the SLPI crashes on waking. Call the hook around it.
- Which clocks are on at the freeze: the `clk_enable`/`clk_disable` trace events
  applied to a snapshot of `clk_enable_count`.
- 0057 adds the gauge's own coulomb counter as `charge_counter`, which
  `power-ab s2idle` needs.
- **First run on the phone (2026-12-28, 7.2.0-omamobile-apollo3):** the UFS
  clocks and its PHY reach 0 when idle, and 166 reads and writes after idle
  gaps came back right. `aosd`/`cxsd`/`ddr` are still 0. Found on the way:
  `mhi_hwip0` came up with IPv6 and queued six router solicitations the modem
  never takes; with those pending, M3 is refused (-16). `apollo-modem` now
  turns IPv6 off on it, and the modem reaches M3 in each sleep. Setting the
  link down does not clear the queue. ModemManager drops the modem and finds
  it again after each sleep (not so in the six rounds before; no SIM in).
- **Reading `clk_summary` switches the display clocks on**, so it always shows
  them on. Read `/sys/kernel/debug/clk/<clk>/clk_{enable,prepare}_count`
  instead. The display was never the holder: `mmcx` is 0 in sleep.
- **With 0062 and 0063 (2026-12-28):** the CPUs' votes are all 0 in sleep, the
  cluster enters its deepest state, and ADSP and SLPI sleep right through.
  With the phone awake and silent the ADSP now sleeps too (before: never).
  `aosd`/`cxsd`/`ddr` are still 0. Not explained yet; two leads:
  - `clk_ignore_unused` leaves the bootloader's clocks on. Try without it.
  - The CDSP had never run, and may count as awake. It runs since 2026-12-31
    ([below](#the-compute-dsp-2026-12-28)).
- Left for after the first measurement: the regulators stay in high-power mode
  in sleep.

## Three days awake (2026-12-31)

From 2026-12-28 17:54 to 2026-12-31 15:21 the phone lay on a desk with Stay awake on,
so it never tried to sleep: nothing about the deepest sleep to learn from it. UPower's
history has the draw awake, off the charger: 99 to 17 % in 13 h, 95 to 35 % in 8 h and
95 to 18 % in 10 h, so 6 to 8 % an hour. Whether the screen was lit isn't recorded.

Read on the same day, awake, on the boot without `clk_ignore_unused`:

- `pd_ignore_unused` is still on the command line ("Not disabling unused power
  domains").
- `gcc-sm8250` and `sm8250-gpucc` never get their `sync_state`: they wait for
  `3d6a000.gmu`, which has no driver of its own. Power domains the bootloader left on
  stay on with no user, `ufs_card_gdsc` and `pcie_2_gdsc` among them.

Writing 1 (without a newline) to both `state_synced` files releases them while the
phone runs: `ufs_card_gdsc` and the four `hlos1_vote` ones go off, nothing breaks, and
two sleeps on the cable still leave `aosd`/`cxsd`/`ddr` at 0. Off the cable the same:
4 min 25 s asleep by the power key, with the domains released and the CDSP running and
asleep, and all three at 0. So neither the cable, those domains nor the CDSP is what
holds it.

**Measured (2026-12-31)**, off the cable, screen off, no SIM, from the battery's own
gauge: **asleep 83 mA** on average over 15 min (82 over a shorter one), 1.7 % an hour of
5000 mAh. **Awake with nothing to do 249 and 314 mA** over 5 min each, 5 to 6 % an hour.
In the first of those all programs together used about 9 % of one core, so most of it
is hardware. The modem searching for a network without a SIM is the first suspect.

## The compute DSP (2026-12-28)

The Snapdragon 865 has a fourth Hexagon DSP, the CDSP, for number work: on
Android the camera's and other AI models run there. TrustZone refused to start it
(`auth_and_reset` -22) until 2026-12-31.

- **Cause:** its connection to the memory was off. Downstream votes for it before
  the start (`pil-cdsp`, master 154 to `slv-qns-cdsp-mem-noc`); mainline's sm8250
  node has no `interconnects`, though the driver votes for the path if there is one.
  Boards such as elish probably start theirs because their interconnects never reach
  `sync_state` and stay at the boot's maximum votes. Ours do, since `&crypto` is off.
- **Fix:** the path in the device tree, and its firmware copied from the phone's
  `modem` partition. Tried by adding the property at run time: up in 0.1 s,
  `/dev/fastrpc-cdsp` there, and `qcom_stats` shows it asleep when idle.
- **How it was found:** TrustZone's own answer is 0xffcfffe9; the driver turns it
  into -22. The firmware matches its signed hashes, a broken signature is refused
  earlier, by `init_image`, and the memory holds what is written to it (TrustZone
  wipes all 20 MB when it refuses). TrustZone's log (pointer at 0x146bf720) has no
  text on this phone.
- It didn't bring the deepest sleep, on the cable or off it.

No better photos by itself: Xiaomi's camera software is closed, so ours would have
to be written for it, through FastRPC. The GPU, which processes the pictures now, can
also join several frames.

## The NPU (2026-12-31)

The Snapdragon 865 also has an NPU: a block of its own for neural networks, apart
from the CDSP. It runs small test networks here (below), but no app uses it yet. Read from the stock ROM:

- **Its start** goes the CDSP's way: signed firmware (`npu.mdt`, `npu.b00` to `b06`,
  1.6 MB, in the `modem` image), which TrustZone checks and starts, PAS id 0x17,
  in 5 MB at 0x86900000. Mainline's sm8250.dtsi reserves that memory already
  (`npu_mem`), and has the NPU's bus nodes and its `gcc` clocks.
- **Missing in mainline:** its clock controller (`qcom,npucc-kona-v2` at 0x9980000,
  with `npu_core_gdsc` at 0x9981004) and the driver itself (`qcom,msm-npu`: TCM
  0x9900000, core 0x99f0000, four interrupts from SPI 0x16c, SMMU streams 0x1081 to
  0x10c2, GLINK as remote 10, six power levels). Both are in the downstream kernel,
  which is GPL.
- **Above the kernel:** Android's `libnpu.so` turns a network into what the firmware
  runs, and talks to `/dev/msm_npu`. It is closed and built for Android; `libhta.so`
  is its user.

In order: the clock controller and a start of the firmware, then the driver, then one
small network through `libnpu.so`.

**Its firmware runs (31 December 2026, 20:09).** On the phone, with the modules of the
trial: TrustZone took Xiaomi's own firmware and started it, and 20 ms later it said it
was ready (status 0x6b, no error, no watchdog). It stopped when told to and the power
went off. Seen twice, each time from a freshly loaded clock driver; powering up and
down without the firmware worked four times out of four.

**It answers (same evening, 21:05).** Told the lowest power level, it confirmed. A
loopback command with 0x4e505521 came back with the same number, status 0, and it
listed its abilities (property 0x1005: 0x2007, 5; meaning unknown). It refused to give
its version (property 0x1004, status 0x10004). The messages go through queues in its
own memory, with 0x40 written to 0x17c00010 as the doorbell; the answers were polled,
its interrupts weren't used yet.

**A driver of our own runs on the phone** (`/dev/msm_npu`, with the calls of the vendor's;
31 December 2026, 21:41). It maps memory for the NPU (4 KB and 32 MB), starts the firmware,
gets its answers through the interrupt, and after a second without work switches the NPU
off with the firmware kept, then wakes it again: four rounds of that, no error. Tried only
in the first minute after a restart; what it uses in battery isn't measured.

**It runs a neural network** (1 January 2027). A test network of ours, one 3x3 convolution
whose right answer is its own input, came back exact: 32,768 values of 32,768, 0.175 ms by
the firmware's own clock. Then 300 times in a row, and at four other sizes up to
224x224x3 to 32 channels (split in two layers by the compiler), 510 more runs with
no wrong value, no IOMMU fault, and the NPU asleep again a second later. That is one kind
of operation; a real network follows below. The battery is untested.

**Its six speeds work** (same night). The table comes from the stock device tree; the
driver raises the voltage before the clocks, and changes only between runs. 480 runs, all
right, the NPU at 32 to 36 C. The firmware's own time, in microseconds:

| Speed | Calculation cores | 32x32x32 | 128x128, 32 to 64 | 224x224, 3 to 32 |
|---|---|---|---|---|
| 1 | 300 MHz | 158 | 1125 | 1079 |
| 2 | 406 MHz | 169 | 824 | 839 |
| 3 | 533 MHz | 160 | 621 | 760 |
| 4 | 730 MHz | 49 | 455 | 594 |
| 5 | 920 MHz | 41 | 364 | 520 |
| 6 | 1000 MHz | 41 | 338 | 504 |

These are middle values of an even mix: the driver then still had the clock bug below,
so every second run was some fifty times slower and hid behind them. That bug probably also
explains the first evening's 22 ms for the last column.

**Its two cores take turns, and one had no clock** (found and fixed 1 January 2027). With
a longer network every second run took 55 times as long (6.0 s instead of 0.11 s), at
any speed and any size, with the right answer. Both cores' clocks have to change together,
so our clock driver passes each change of `npu_cc_cal_hm0_clk_src` on to
`npu_cc_cal_hm1_clk_src`. But the kernel's shared clock operations only remember a setting
until the clock is enabled, and nobody enabled the second one: it stayed on the 19.2 MHz
crystal. Now enabling, disabling and each change reach both. After that, 60 runs at six
speeds were all alike.

**It cleans a photo** (same night). FFDNet, an open noise remover (12 convolutions of 3x3,
96 channels, MIT licence), in 8 bits with one scale per layer. Done plainly that turns the
picture blue; evening out the weights between neighbouring layers and then correcting each
layer's average brings it to 40 dB of the full-precision result, with no tint to see. The
NPU's answers are the computed ones but for rounding: never more than 3 steps of 255 off.
One piece of 256x256x13, seen from the program, with the NPU at 37 to 40 C:

| Speed | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| ms | 225 | 174 | 140 | 110 | 93 | 88 |

A whole photo taken in the dark, 2250x3000, is 35 overlapping pieces: 4.8 s, of which the
network 3.0 s, without visible joins. The noise has to be as the sensor made it: at the
camera's full 27 megapixels the grain is already smeared into blobs, which the network keeps
as if they were detail, so the photo is halved first. With the program compiled with
optimization, and everything from sending the photo to having it back: 3.3 s.

**In the camera** (on our phone, 1 January 2027; not in the image). The camera's patch 0013
sends a dark, grainy photo to a socket, `/run/photo-clean.sock`, with a strength from the
grain it measures (3.3 times its spread, 15 to 60), and saves what comes back as a copy. Behind the
socket systemd starts the program for one photo, in the small Android folder, with no
network, no capabilities and no device but the NPU and its memory. The 8 bits leave a
slight tint at some strengths; giving each color its own average back removes it. The
driver loads at boot and the NPU stays off until the first photo. If the phone stops while
the NPU is busy, a mark stays behind and the next boot leaves the NPU alone.

- The same network on the GPU (`packages/photo-clean` 0.1.0, since replaced: ncnn on
  Mesa's Vulkan driver, all open) gives the same picture, 46 dB from full precision, in 34 s. One 256x256 piece in
  one go is too long for the kernel: msm takes half a second without progress for a hang
  and resets the GPU. So each layer is sent by itself, 0.1 s at most. ncnn's default method
  (Winograd in blocks of 6) took 67 s, blocks of 2 take 34 s, and a plain convolution
  was a "hang" again. Pieces of 384 were slower. The NPU is ten times as fast.
- The driver has to know the NPU's hardware version before its first use: the compiler asks
  for that first, took our 0 for an unknown chip, and the first network after a boot failed.
  Now the question switches the NPU on once.

Stock's night mode has a noise remover of its own (ArcSoft, in
`libarcsoft_super_night_raw.so`). It has a switch for the NPU, but the one place that
starts it turns that off, and the library holds no code for the NPU that we could find. It
is closed and wants several raw frames.

How: Android's own compiler does the translation, in a small folder with Android's C
library and loader and nothing else of Android (16 MB). The libraries are Qualcomm's and
closed, so they are not in this repository. They need not be: all 11 files are on the
phone's own Android partitions, as the fingerprint reader's are, and a script that reads
them from there, read-only and only in versions that were tried, gave the same answers bit
for bit (1 January 2027). A small library of ours loaded before them
turns `/dev/ion` into `/dev/dma_heap/system`. The calls (`hexagon_hta_nn_*` in
`libhta_hexagon_runtime.so`) have the shape of Qualcomm's published nnlib. Found on the way:

- It keeps the pointers to constants, so those must stay in memory until it has compiled.
- A convolution with one output compiles; with its range as two more outputs, as in
  nnlib, the compiler gives error 5.
- It unmaps a network's memory before it unloads the network, so the driver keeps that
  memory until the network goes.
- Closing within moments of a run can hang: its worker thread misses the signal.

**Hangs at its start.** Two of its first runs hung the phone, and so did one on 1 January,
105 seconds after a restart: the firmware said it was ready, and the first message to it
stopped every bus. Two explanations written here before (the power-down, then the general
interrupt registers) were wrong or not all of it. Android starts and wakes the NPU at its
highest level and slows it down afterwards; our driver started it at the lowest voltage.
The good starts came soon after a restart, when other parts hold the shared CX rail up; on
an idle phone nothing does. Since the driver does as Android, it started on a phone that
had been idle for 16 minutes and woke four times. One cold start, so likely, not proven.

How: a clock driver for mainline, generated
from the downstream one (43 of its 44 clocks: the trace clock has no source here), and
a trial in three stages: ask TrustZone; power up and down; start the firmware and wait
for its ready bit. In a VM with this kernel and stand-in registers the clocks come to
Android's lowest level (core 100 MHz, calculation cores and DSP 300 MHz) and everything
goes off again, also when the power switch doesn't answer. Found on the way:

- Nothing in mainline keeps `GCC_NPU_CFG_AHB_CLK` on, unlike the same clock of the GPU
  or the video codec. The clock driver holds it: without it a register read hangs.
- Its two calculation cores share a PLL and must change rate together. Mainline has no
  dependent clocks, so the first core's clock sets both.
- Writing 3 to 0x99811c8 lets the NPU's processor power itself up without the
  interrupt that Android's driver answers later on.
- Reading core + 0x1010 gives an SError and a restart. The error and watchdog status
  that Android reads are in the clock block, at 0x9010 and 0x9030.
- Five of its clocks have `enable_safe_config` downstream: they move to the crystal
  before their source goes off. With plain `clk_rcg2_ops` the next access to the clock
  block, a reset, hung the CPU for good (three restarts by the watchdog).
  `clk_rcg2_shared_no_init_park_ops` is the same thing in mainline and cured it.
- Stopping the firmware puts the clock block back to its defaults, PLL settings
  included, so a second start fails ("npu_cc_pll0 failed to enable"). Android leaves the
  firmware loaded and only powers it down; the driver has to do that too, or write the
  settings again. Unloading the clock driver after a start is no way out: it crashed.
- Never read the whole register map of `gcc` through debugfs: the phone restarted.

**What sits above it** (from the stock vendor image, 2026-12-31): `libnpu.so` holds the
compiler from a network to NPU code as well as the calls that load and run it, and needs
only Android's C library, its log and `libcdsprpc.so` (two mapping calls). Its one user is
`libhta.so`, which Qualcomm's SNPE uses for its "AIP" runtime.

## Less grain from the raw picture (2027-01-01)

FFDNet, above, cleans the finished photo, whose grain the camera's processing has already
smeared, and wipes fine texture away with it. The raw picture is the better place: there
the grain follows a simple law, and can be measured. Two frames of the same still scene,
one taken from the other, give it. For the main camera's mode with the large pixels
(3008x2256, 10 bits), a value x above black has a variance of

    0.01835 g x + 0.75 + 0.00432 g^2        at analog gain g

(the first part from the pairs, the rest from frames with the lens covered).

**PMRID** (Megvii, 2020, Apache-2.0) is a network for raw pictures, made small enough for a
phone's processor. It was taught the grain of one sensor; multiplying our picture by a
factor and adding a shift gives ours the same grain. It needs 57 times fewer sums a pixel
than FFDNet: 0.7 s for a whole picture on the four fast cores, in 16-bit numbers.
Cleaning the picture a second time, turned upside down, and taking the average adds 1.2
to 1.6 dB, so `packages/photo-clean` does that: 1.4 s in all.

**YOND** (MIT, its small network of 11 million weights) is for even grain of any strength,
and the raw grain can be made even by a square root. It is too slow for the processor here
but not for the NPU: 48 pieces, both ways round, take 2.1 s, and 0.2 s to get ready. Making it run there in 8 bits took a few changes:

- The NPU halves a picture with the padding at the other end, so picture and weights go in
  mirrored.
- Two sets of values with different scales must not be joined in 8 bits: each gets a 1x1
  convolution of its own, and the two are added (4.5 dB).
- Its answer has a slow drift that grain can't have; a wide average of it is taken off.
- The network's strength is fixed when it is compiled. Two are enough (21 and 32 of 255):
  the strongest whose range still covers the picture's bright parts. Where the picture is
  brighter than that, near lamps, the other network's result stays.

The two make different mistakes, so for very dark pictures the answer is two thirds YOND
and one third PMRID. Measured on pictures of known truth (18 averaged frames of a dim
room, darkened, with exact grain added), in dB, higher is better, run on the phone's NPU:

| Gain 32, light | Untouched | PMRID both ways | With the NPU |
|---|---|---|---|
| dim | 47.0 | 58.7 | not used |
| 1/2 of it | 43.0 | 57.2 | not used |
| 1/4 | 38.5 | 54.9 | 55.3 |
| 1/12 | 30.4 | 49.0 | 51.0 |
| 1/40 | 20.6 | 40.3 | 44.1 |

These include a last step against the faint blotches of color that both networks leave in
the darkest parts: where the color, against the green beside it, varies less around a
place than what is left of the grain would, it becomes the average there.

On the phone, start to end, a full picture takes 1.4 s without the NPU and 2.9 s with it.
Beside the running camera the first is 2.5 s, and the copy is saved 4 s after the photo.
The dark scenes are computed ones. Photos of one real dark scene at gain 32 came out
without the grain, with the weave of the cloth kept; more of them are still to be judged,
and no real photo was dark enough for the NPU's part yet.

In the camera (patch 0014) a still at a gain of 8 or more then comes from the large
pixels' mode with its raw picture beside it, and the clean picture gets the same finish as
a merged burst. The GPU shows the raw picture's left 3000 columns and top 2250 rows,
shrunk to 2992x2244, so the clean copy is cut there. Sensors without a measurement go the
old way, if there is a cleaner for that.

The automatic white balance, and the normal photo, see only the upper 8 of the sensor's
10 bits, so 1.5 steps are missing on average. In the dark that is a good part of blue, and
the balance makes up for it; the clean picture has all the bits and came out bluish. Its
gains are lowered so that the brightest tenth keeps the colors of the normal photo.

Still open: of the ultrawide and macro cameras only the grain
in the dark is measured yet, not how it grows with light.

## A call to a sleeping phone (2026-12-28)

First try: the phone slept for 4 minutes, a call got "not available", and
nothing woke it. The modem itself stayed registered. NetworkManager ends mobile
data before a sleep with `Simple.Disconnect("/")`, which means every bearer, so
the `ims` one that 81voltd holds for calls went too. On waking 81voltd tried
once, ModemManager cancelled it as mobile data came back, and it never tried
again: **no call came in after the first sleep, awake or not**, until 81voltd
was restarted. An earlier test with the screen off rang only because the phone
wasn't asleep ("Stay awake" was on).

- modemmanager 1.24.2-2.4 (0006) leaves `ims` alone there.
- 81voltd 1.2.0-2 (0002) tries a failed connection again.

To check: `mmcli -b` shows the `ims` bearer connected after a sleep, and a call
wakes the phone. `modem-wake` in `/proc/interrupts` counts the modem's wakes.

Second try, with both: the phone had gone to sleep 14 times in under 3 minutes,
4 to 9 s each, and the call rang and was answered on the lock screen. It was
awake about half of that time, so this doesn't prove yet that a call wakes it.

**Why the sleeps were short.** Every one ended with `modem-wake`. A probe on
`qrtr_endpoint_post` (headers only) showed the same first messages after each
wake: WDS Event Report indications for the `ims` connection. ModemManager has
the modem report dormancy, channel rates and bearer technology for every
connection, does nothing with them, and its terse mode leaves them on. Before
0006 no connection was left in sleep, so nothing came. Now the modem's radio
went idle a few seconds into each sleep, the report woke the phone, and the
traffic after waking started it again. modemmanager 1.24.2-2.5 (0007) no longer
asks for them.
With it, a 10 minute test on battery, `ims` connected: one modem wake after 28 s,
then asleep for 9 min 26 s until the RTC alarm that ended the test.

**Third try: works.** Asleep without a break for 8 min 12 s, then woken by a
call, ringing in the same second. The caller hung up on purpose and rang again
9 s later; that call was answered on the lock screen.

## The lock screen after a sleep and in a call (2026-12-28)

- **"Fingerprint sensor unavailable".** A sleep in the middle of a finger check
  left fprintd's claim on the reader stuck ("The device is still busy with
  another operation"), and each retry of the lock screen kept fprintd from the
  30 s of rest after which it lets go. `system-sleep/20-apollo-fprintd` starts
  it afresh after each sleep (device package 0.6.33).
- **No volume display.** A lock hides every layer that has no `above_lock` rule.
  `omarchy-osd` has one now, for showing only: touches still go to the lock
  (omamobile-shell 0.2.219).

Both confirmed by the owner in a call that woke the phone.

## Music on headphones, and a call comes in (2026-12-28)

The owner played a song on Bluetooth headphones and rang the phone. No ringtone
was heard, the music played on, and on answering it came out of the earpiece,
loud and badly distorted.

- **The roar.** callaudiod makes `Voice_Call__Earpiece__sink` the default output
  for the volume keys, and the song followed it. That output's volume is the
  amp's digital volume, up to +12 dB for a voice. The call's own sound never
  passes through PipeWire, so nothing belongs there: `apollo-call-guard.lua`
  (device package 0.6.34) sends app sound to Bluetooth or USB instead, or lets
  it wait until the call is over.
- **No ringtone.** It did play, in the headphones, at 32 % of the song's volume:
  the ringtone's was at 20 % after a test, and a sound that starts during media
  is only ever made quieter. Now media pauses first (`omamobile-call-watch`,
  omamobile-shell 0.2.220) and plays on after the call, and the ringtone gets
  its own volume when media stops (`omamobile-volumes.lua`, omamobile-settings
  0.1.19).
- The headphones stayed in music mode (A2DP) throughout: a call's sound wasn't
  routed to a headset. The next section does that.

The guard was checked on the phone with a player of silence: in the call's sound
profile it is linked to nothing, and after it to the speaker again.

## Calls on a headset (2026-12-28)

Built, not yet tried in a real call. The voice runs between the modem and the
audio DSP only, but the DSP has Android's in-call recording and in-call music,
and together they are a headset:

- **Kernel** (patch 0068, two links in the device tree). The voice stream copies
  the other side's voice to AFE port 0x8003, PCM 6, and mixes port 0x8005, PCM 5,
  into ours: mono at 48 kHz. `VoiceMMode1 In-call Record` and `VoiceMMode1 In-call
  Music` switch them. A muted call gets no music: the DSP's own mute may leave it in.
- **`apollo-call-headset`** (device package 0.6.35) runs only during a call. The
  call's sound profile starts it. It makes both PCMs streams in PipeWire, linked
  to the headset; recording from its microphone makes WirePlumber leave music
  mode. Only when both run does it silence the earpiece, so a failure leaves the
  call on the phone. `apollo-call-mute` silences the phone's microphone meanwhile.
- **Which one.** The output chosen before the call, which a headset is from the
  moment it connects. The speaker button leaves it and comes back to it. A USB
  output without a microphone gets the voice, and the phone listens. Bluetooth
  without a microphone is left alone: music mode is too late for talking.
- The two ports are set up like ordinary ones, with a format. The short pseudo port
  start that the ultrasound uses is never answered for them. Checked without a call:
  both run at 48 kHz, and an open voice session takes both switches.
- Each link has a codec stub of its own. DPCM finds a back end by its codec too,
  and one shared with the ultrasound's link could lead it to that one.

## The card that stayed after an answer (2026-12-28)

A call was answered and worked, but the card with Answer and Decline stayed up
until it ended. `omatel-agent` waited for `callaudiod` to answer its mode switch
before it announced the call as answered, and the Phone app's log shows both
changes, answered and ended, arriving together 37 s later. The agent now
announces first, and waits for the switch 3 s at most (`omatel` patch 0003,
0.3.0.8). Why `callaudiod` answered so late isn't known: the sound itself did
switch. Confirmed in a call the same evening.

## A silent call, and where sound plays (2026-12-28)

A call connected with no sound from either speaker, the speaker button did
nothing, and the volume keys jumped back to 68 %. Three causes:

- **Silent.** Both amps logged `Enable(1) failed: -110` as the call began: they
  were switched on before their bit clock ran. Since 0063 that clock stops when
  nothing plays, and since 0064 an amp whose start failed stays silent. Earlier
  calls had neither. 0066 looks for the clock for 10 s and finishes the start,
  with the input cut until then. Tested without sound by a build that skips the
  wait for the clock: both amps started each time, also when stopped early.
  **What starts them early isn't known**: the sound profile, the voice PCM and a
  ringing stream in 26 orders didn't do it without a real call. In the first
  real call with 0066 both amps logged "Started once the clock ran", and the
  owner heard the ringtone and the loudspeaker.
- **The speaker button.** The Phone app only uses callaudiod if it runs, and
  after a restart nothing had started it (`applied: false` in omatel-agent's
  log). callaudiod 3.2 runs from login on.
- **The volume.** `apollo-proximityd` holds the earpiece at 0 dB or less, as the
  ultrasound turns into a buzz above it, and 0 dB was 63 % of the slider. 0067
  makes it 100 %. `snd_soc_limit_volume()` refuses this control (its minimum is
  1231, its number of steps 913), and the scale is split at 0 dB, or PipeWire
  still takes the end for 12 dB.

Headphones on Bluetooth connected, but Firefox stayed on the speakers.
WirePlumber plays on the output chosen last, and callaudiod chose the phone's
own at the start and end of every call. Now it only chooses a call's own, and
`apollo-connected-output.lua` chooses a Bluetooth or USB output as it connects,
once per connection. Settings > Sound picks another, and the microphone; a
headset's is never picked by itself, as its sound drops to call quality.

With a real headset it didn't switch (2026-12-28): the script looked for
`device.bus` on the output, and a Bluetooth output doesn't have it, only its
device does. The test's pretend headset had it on the output, so it passed. The
call guard made the same mistake, on the safe side: what an app played in a call
waited instead of going to the headset. Both ask the device now, and so do the
tests. A song went to the headset by itself on the phone.

**Mute did nothing.** The button reached `VoiceMMode1 Capture Switch`, which has
the kernel send the DSP a mute for the call's stream. The DSP reported no error,
and the other side still heard everything. Why isn't known. `apollo-call-mute`
now also turns the call microphone's decimator to silence, before the DSP
(`TX_DEC0 Volume` 0; proximity uses decimator 2). It waits for changes of the
mixer and polls nothing. Confirmed in a real call. Switching to the speaker while
muted sets the level again: it is silenced again at once, tried without a call.

**Confirmed in a real call (2026-12-28)** with a Bluetooth headset: the music
paused, the call came through the headset and its microphone, and the speaker
button moved it to the phone and back. After the call the music played on too
soon: 1.5 s after it, with the headset in its call mode for 4 s, so it sounded
like a call, and WirePlumber then paused it as the output changed
(`linking.pause-playback`). `omamobile-call-watch` now waits until the headset
is back in its music mode, which takes 1 s instead of 4
(`54-apollo-headset-mode.conf`).

## Two SIMs (2026-12-28)

The phone has two slots, and Android has both SIMs on standby. The modem does
too: asked over QMI with one SIM in, it reports both slots active (slot N is
logical slot N), an IMEI for each and two lines, "Dual SIM Dual Standby". What
was missing is on the phone's side, as ModemManager 1.24 runs one SIM. **Built,
not yet tried with two SIMs in.**

- **A line is a binding.** A QMI client talks about line 1 until it is bound to
  line 2. NAS (0x45), VOICE (0x44) and WMS (0x4C) take TLV 0x01 as one byte, 0
  or 1; DMS (0x54) and WDS (0xAF) take a u32, 1 or 2. Read off this modem: each
  of the first three refuses a 2, and bound to line 2 they report no service
  while line 1 is on the network.
- **Which card gets which line** is decided by the provisioning sessions, not by
  the slot: the primary GW session is line 1. `msm-modem-uim-selection` (0002)
  starts one for each card. `SIM_SLOT` in `/etc/omamobile/sim.conf` names the
  slot whose card gets line 1, so either SIM can be the one with mobile data.
- **ModemManager** (0008) shows line 2 as a second modem, `qcom-soc-line-2` on
  the port `qrtr3-line2`: calls and texts, no data port. It is only there while
  the second session is. NetworkManager leaves it alone, `81voltd` (0003) and
  the scripts here use line 1 (`mmcli -m qcom-soc`, never `any`).
- **omatel** (0002) follows both: both ring, notifications and the call card say
  which SIM, and answers go out on the SIM the conversation is on.
- **Settings, SIM cards** chooses the SIM with mobile data
  (`omamobile-sim-main@N.service`; the modem's service starts anew, refused
  during a call) and the one for new calls and texts.
- **Call sound.** The vendor names the voice sessions of line 1 "11C05000" and
  those of line 2 "11DC5000". Kernel patch 0069 adds `VoiceMMode1 Second Line
  Switch`, and `apollo-call-line` sets it from the line the call is on. That this
  modem uses the second name for line 2 is taken from the vendor's kernel; only
  a call on line 2 can show it.
- **Not there:** VoLTE on line 2. `81voltd` serves one line, so a call on the
  second SIM has to use 2G or 3G, and on a network with neither it may not work.
  Picture messages use line 1.

## Camera start-up and the way up (2026-12-24)

- No cameras at some boots ("waiting for cameras"): the camera I2C controller
  (CCI) jams, the main sensor's first transfer times out, and with one sensor
  missing CAMSS brings up none. The bus pull-ups are on L1C, the cameras' own
  I/O rail. When a camera switches it off while the controller runs, the falling
  lines pass for a START, and the controller waits for the bus for ever: caught
  with all four lines high and its first command not begun. Trying the sensor
  again didn't help enough (4 of 26 boots still lost the cameras), as each try
  switched the rail again. Kernel patch 0024 gives the CCI the rail as
  `vbus-supply`, held while its clocks run, and sends a timed-out first message
  once more. A jam at 15 of 47 boots before; with the rail held none in 16
  (2026-12-25, with the rail taken from a sensor's node, as the phone still had
  the old device tree). With only the resend one boot in 10 jammed, and all four
  cameras came up. It can't be provoked after boot: 700 rail cycles and 77
  re-binds of the controller gave no jam. By hand:
  `echo 20-003d > /sys/bus/i2c/drivers/s5khmx/bind`.
- The camera app turned its labels upside down: the accelerometer's X and Y are
  the other way round. `79-apollo-sensors.rules` sets `ACCEL_MOUNT_MATRIX`.
  iio-sensor-proxy still logs "Mount matrix provided by firmware is all 0":
  that is libssc about the firmware's own matrix, not ours. An app that was
  open before the change has to be reopened. Confirmed upright by the owner.
- One module by itself: name the modules it depends on in the same `make`
  (`drivers/media/v4l2-core/v4l2-cci.ko drivers/media/i2c/s5khmx.ko`), or
  modpost fails and leaves the old `.ko` in place.

## Bluetooth range (2026-12-28)

Music on LDAC headphones cut out in the next room. The same headphones on a
Pixel at LDAC 990 kbit/s kept playing one floor down, so it is this phone.

- Near the phone all is well: link quality 255, transmit power 20 dBm. The
  bitrate stayed at about 404 kbit/s, set by LDAC's own adapting.
- The chip used 21 of the 79 channels, those below 2434 MHz. Wi-Fi was on 5 GHz.
- The firmware and calibration are Xiaomi's own, the same as on the
  `bluetooth` partition, and S5A, S6A and S8C have Xiaomi's voltages.
- **Xiaomi's device tree has one more supply for Bluetooth**,
  `qca,bt-vdd-asd-supply` = PM8150 L16 (3.024 to 3.304 V), and its driver turns
  it on with Bluetooth. We take "asd" to be the antenna's switch. Ours had no
  L16 at all, and the kernel's `pwrseq-qcom-wcn` knows no "asd" for this chip:
  the Xiaomi Pad 6's device tree lists it, and it is ignored there too.
- Now L16 is in the device tree, and kernel patch 0070 has the driver use it.
  **Confirmed by the owner's walk (2026-12-28)**: the music no longer cuts out.

Settings > Sound has the quality for LDAC headphones: adaptive (as before),
always 990 kbit/s, or always 330 (omamobile-settings 0.1.20).

## Bluetooth on the phone (2026-12-25)

- The kernel had neither Bluetooth LE nor RFCOMM: no watches, earbuds' own
  apps or tags, and no headset calls. `BT_LE`, `BT_RFCOMM` and the BNEP
  filters are on now; a scan finds LE devices.
- Sound, against a PC standing in for a headset and measured there: stereo
  over aptX HD with no gap or jump in 4 s. The headset profile carries both
  ways over LC3-SWB, mSBC and CVSD, 133 voice packets a second each way, with
  a few 20 ms drop-outs in some 4 s takes; whose they are isn't known. Not
  tried yet: a real headset, and a phone call over one.

## The video codec (2026-12-25)

H.264, HEVC, VP8 and VP9 decoding and H.264 and HEVC encoding in hardware,
through the `venus` driver (`/dev/video14`, `/dev/video15` for the `video`
group). Its firmware, `venus.*` (VIDEO.VPU.1.0-00094), is copied from the modem
partition with the audio DSP's; TrustZone wants Xiaomi's signature.

What it took, each found by a crash:

- Patch 0034: the content protection ranges. Without them the firmware's first
  access faults in the SMMU, "failed to reset venus core".
- Patch 0035, two upstream patches still in review: the MMCX rail, and a clock
  table three times too high. The codec ran at its top clock on the lowest
  voltage, crashed and took the phone with it.
- Patch 0034 again: how the end of a stream is signalled. An address with no
  length makes the firmware divide by zero for H.264 only, and the last 20
  frames are lost.
- `iris`, the newer driver, starts with the same fixes but signals the end the
  same way, so H.264 hangs. Building it also takes this chip away from `venus`.

- Patch 0036: `venus` set the rates of that table on the wrong one of the
  codec's two clocks, so it never left the lowest speed ("failed to set clock
  rate 366000000 (-34)"). Seen on the flashed kernel; now it goes to 366 MHz
  for an encode and back.

Measured with test modules in the running kernel, before the image was flashed:
1080p60 in all three codecs and 4K60 HEVC give the same frames as the software
decoder, bit for bit, every time; 4K60 costs 0.45 s of processor time for 4 s of
video against 8.9 s in software. Two streams at once, six rounds of sleep and
powering down when idle work. mpv uses it by itself (Omarchy's `hwdec`).
GStreamer has no trouble with the codec; ffmpeg's own `*_v4l2m2m` had, and
`packages/ffmpeg` fixes it (0003 to 0006 there):

- Its decoders didn't hand out DMA-BUFs, which Firefox wants: after the first
  frame it went back to software. Nor could they seek.
- About one H.264 run in 20 lost frames (more with few input buffers): packets
  sent before the decoder knew the picture's format were dropped once every
  input buffer was in use.
- Firefox sets no time base, and every frame then had the time 0: a black
  picture, though its log says the hardware decodes.
- Encoding 3840x2160 crashed: the codec rounds the height up to 2176 and
  ffmpeg read that many lines from the frame. 1280x720 came out as 1280x736.
  Now 4K, 1080p, 720p and 1000x562 have their own size and the right picture.
- 10-bit video (HEVC Main 10, so HDR) always fell back to the processor: the
  driver's P010 wasn't in ffmpeg's table (0005). Now it has the software
  decoder's frames, bit for bit, and a noisy 4K clip decodes at 102 frames a
  second against 32.
- mpv could only copy the frames, out of uncached memory. With 0006 and
  `hwdec=v4l2m2m` it shows them as they are: 4K30 HDR takes 10 % of a core
  instead of 89 %. The device package puts that in a new user's `mpv.conf` and
  into Omarchy's own line for a user who has it.

Firefox 162 then plays 1080p H.264 with a quarter of one core instead of more
than a whole one, no frame dropped, the same picture as in software. VP9 it
always decodes itself (its own ffvpx comes first, no setting changes that),
and the chip has no AV1. So `/etc/firefox/defaults/pref/omamobile-apollo.js`
makes sites that offer a choice, as YouTube does, send H.264: more data, less
battery. `media.mediasource.vp9.enabled` and `media.av1.enabled` in
about:config bring the others back.

- Patch 0042: the encoder paid no heed to the bitrate GStreamer asked for:
  4 Mb/s at 1080p30 came out as 48, 12 as over 130. GStreamer gives a frame's
  number for its timestamp, as whole seconds, and the firmware's rate control
  went by these; ffmpeg gives real times. Now it goes by the frame rate that
  was set: 4.02 and 12.03 Mb/s on the phone, HEVC 8.02 for 8, ffmpeg as before.

- Patch 0047: upright video of about 1080x1920 crashed the firmware
  (`Err_Fatal`, venus_venc_fw_utils.c:146; it recovers), H.264 and HEVC alike,
  as did 1056 to 1088 by 1904 to 1920, 960x2160, 864x2400, 720x2880 and
  608x3424: upright sizes of about 7,700 to 8,160 macroblocks. The same number
  lying down, fewer and more are fine. The scratch 1 buffer is too small for
  them, by up to 256 KiB for H.264 and 2 to 4 MiB for HEVC (found by adding to
  each buffer in turn). Upright video gets 4 MiB more; 13 sizes in both formats
  then encode.
- Other programs record on the chip too (`packages/ffmpeg`, patch 0007): Qt left
  the encoder out because it names no pixel format, and frames were lost when
  the muxer kept packets. Two seconds of 4K at 30 fps take 0.9 s and 1.1 s of
  processor time, against 11 s and 63 s for x264; 1080p for three seconds 0.6 s
  and 0.6 s against 4.8 s and 27 s. Qt still rates x264 the same and takes it
  first, so a program has to leave x264 out (`QT_FFMPEG_EXCLUDE_ENCODERS`), as
  our Monologue does.

Don't unload `venus` and load it again in one session: the second load crashes
in `venus_add_dynamic_nodes` with a lock held, after which nothing hears from
the battery and the phone doesn't shut down by itself. Try a changed module
from `/usr/lib/modules/*/updates` with a restart.

## Hardware not used yet (2026-12-25)

Found by comparing Xiaomi's device tree (V14.0.1.0 `dtbo`, the J3S entry) with
ours. None of it has been tried on the phone:

- A white notification light: `qcom,tri-led` at 0xd000 in the PM8150L, LPG
  channel 3 (red and green are disabled there), below.
- Backlight saving by picture content (CABC), a switch in Settings, Display (off;
  on is the mildest, 1) once the image with the panel's `cabc` attribute is there: DCS 0x55 = 1 (interface),
  2 (still), 3 (video), 0 (off), on page 0x10.
- Refresh rates: Xiaomi lists 144, 120, 90, 60, 50, 48 and 30 Hz, all by the
  length of the front porch. Tried on the phone with modelines in Hyprland
  (415.555 MHz, 1080 1120 1132 1175, 2400 and a longer front porch) and measured
  at the vblanks: 119.85, 89.87, 59.92, 49.93, 47.94 and 29.96 Hz. The next image
  has them as modes of the panel; 144 stays the default. After a modeline only
  the mode `preferred` brings 144 back.
- HDR10: Xiaomi marks the panel `hdr-enabled`, but the link is 8 bits per
  colour (DSC), and the primaries and brightness beside it are the same
  numbers as for an AMOLED panel in the same file, so not this panel's.

- No barometer (BMP285) and no body sensor (ADUX1050): the stock sensor list
  names them for other models, and the sensor hub here offers neither
  (`pressure`, `sar`).

## The notification light (2026-12-25)

`leds-qcom-lpg` drives it as `white:indicator` (max 511). Tried on the phone
before the image that has it, by adding the node at run time: the pattern is in
the lookup table, the channel runs and the output stage is on (0xd046 = 0x20).
Whether it is well seen is still to be looked at.

`apollo-notification-light` (a system service, started by udev when the light is
there) pulses it for notifications that came while the screen was off, until the
screen comes on; not in do not disturb. The PMIC plays the pulse itself
(`hw_pattern`), so it needs no CPU in sleep. Two things about that file:

- only the first and the last step may have a length of their own, and each
  step is followed by one of length 0 with the same brightness;
- `repeat` has to be written first, though it already reads -1: until then the
  trigger hands 0 to the driver, which refuses every pattern with EINVAL.

`/usr/lib/omamobile-apollo/apollo-notification-light test` pulses for 10 s.

## Automatic brightness (2026-12-25)

`apollo-autobrightness` (a user service, `omamobile-autobrightness.service`;
the switch is in Settings, Display) reads both BU27030 light sensors straight
from the sensor hub: QMI service 400 over QRTR, protobuf messages as in libssc.
The one on the back answers to the data type `ambient_light_back`, which libssc
and so iio-sensor-proxy don't know. `apollo-autobrightness --sensors 10` shows
both.

- The torch takes the back sensor from 0 to 1078 lux, over three readings: the
  hub averages. The service leaves the back sensor out while the torch is on.
- The screen's own light doesn't reach the front sensor: 6 lux at 2 % and at
  100 % brightness.
- Light behind the screen counts as the geometric mean with the front's.
- A level set by hand bends the curve, mostly for similar light, and is kept.
  A brightness of 0 is the power key's, just before the panel goes off, and
  teaches nothing.
- Each step of a ramp through logind would be a D-Bus call, so a udev rule lets
  the `video` group write the level.

## The modem's start (2026-12-31)

ModemManager came up 17 s after the modem did. `msm-modem-uim-selection` runs in
between. The modem's UIM service isn't on QRTR yet at its first look, so it tried
`/dev/wwan0qmi0`, which never answers on this modem: qmicli waits 10 s for that. It
now gets 2 s (`0003` in that package): 11.2 s became 3.2 s, and ModemManager
starts 25 s after the kernel, not 35. Letting go of the SIM session the modem
had before takes 5 s more. Meanwhile the Mobile data tile says "Starting": while
ModemManager waits for its turn, and in its first 20 s.

## Wi-Fi hotspot (2026-12-26)

**2026-12-28, over mobile data: works.** At first a Pixel
joined the hotspot but had no internet, and the phone itself loaded no page with
Wi-Fi off. Mobile data was up the whole time; the traffic went elsewhere:

- **IPv4 into the USB cable's network.** `usb0` had a default route at metric 900,
  mobile data's is 1000, and `usb0` can look connected with nothing behind it. It
  is 2000 now (device package 0.6.37).
- **IPv6 into the calls' link.** The IMS bearer announces a default route that
  leads nowhere for pages. `qmapmux*` links take none any more
  (`sysctl/60-apollo-linkdown.conf`).

With Wi-Fi off, Firefox then loaded a page in 3 seconds, and a Pixel on the
hotspot got online. The signal icon also
showed data as off: ModemManager can stay at "registered" with data up, so
`omamobile-cell-watch` asks NetworkManager (shell 0.2.222).

Until Settings has a page for it, `sudo nmcli device wifi show-password` shows the
name, the password and a QR code.

Two faults, both fixed in device package 0.6.15:

- **The chip's firmware.** With linux-firmware's (WLAN.HST.1.0.1-05266, 2021)
  the chip doesn't hear most of what a guest sends: at one packet a second 12
  of 12 were lost, at five a second about half. With Xiaomi's (r1-01134, 2022,
  `image/qca6390/amss20.bin` and `m3.bin` on the modem partition) none of 72
  was. `omamobile-apollo-firmware` copies the pair to
  `/usr/lib/firmware/updates`; without it Wi-Fi still works, the hotspot
  doesn't. As a client nothing changes: 75 MB/s out and 100 in on both,
  measured in turn; it sleeps, wakes and reconnects.
- **The firewall.** ufw refused the guests' requests for an address and for
  names, and every packet of theirs on its way out.
  `NetworkManager/50-omamobile-hotspot` opens that while a hotspot is on, and
  keeps guests out of the phone's VPN (`wg*` and `tun*`).

Guest: an MT7922, 2.4 GHz, 20 MHz wide: an address on each of 6 joins, 20 MB/s
each way, five times on and off without a crash. Not tried: a guest on the
internet over mobile data (no SIM was in), other makes of guest, 5 GHz.

What made no difference with the old firmware: the sleep clock (0033), the
band, Bluetooth off, power saving on either side, and Xiaomi's antenna file.

## NFC on the phone (2026-12-27)

The SN100U works with mainline's `nxp-nci` as it is: `nfctool -d nfc0 -1`, then
`nfctool -d nfc0 -p Initiator` with a contactless bank card on the back, beside
the cameras: "Targets found", ISO-DEP over NFC-A, again and again. The chip still
has the antenna settings Android stored in it, so nothing of
`libnfc-nxp_RF.conf` has to be written. NXP's own activation command (2F 02),
which Xiaomi's software sends and the driver doesn't, makes no difference to
finding a card. The first tries found nothing: the phone was in its case then and
the card's place unsure, so begin with the case off.

Patch 0045: the driver locked up for good when it was unbound or unloaded with
the device up, and the next restart hung at "Rebooting." (hold the power button).
Until the image has it, `nfctool -d nfc0 -0` before `apollo-nfc disable`.

## Keyboard with swipe typing (2026-12-26)

The image installs `packages/squeekboard`: squeekboard 1.43.1 with swipe
typing, from its own repository (github.com/Imdabossou/SqueekboardSwipe).
It is not device support: without the package in `ROOTFS_PACKAGES` the phone
gets Arch's squeekboard, and nothing else changes. On this phone 25 of 26
words swiped by a script came out right, at about 240 ms of CPU a word and
18 MB more memory. `omamobile-osk` starts a crashed squeekboard again.

## Android apps with Waydroid (2026-12-26)

**Not used for now (2026-12-28):** it works, but drained the battery too fast for
daily use. It isn't in the image and has been removed from the test phone. The
package and the notes stay, for whoever wants to try it or pick it up again.

`omamobile-waydroid` (0.1.7) works here with no changes beyond
`LCD_DENSITY=384` in `/etc/omamobile/waydroid.conf`: Android starts in about
20 s on the Adreno 650 (freedreno), has network, and can't make device nodes.
With `MULTI_WINDOWS=true` an app opens in a desktop-sized window (about
three quarters of the width, with a title bar) until `am task resize`;
`MULTI_WINDOWS=false` fills the screen and adds a back button. After a change
run `omamobile-waydroid props`.

WhatsApp beside its web page, both signed out, on the charger:

| | Android app | Web app in Chromium |
| --- | --- | --- |
| Memory (drop in `MemAvailable`) | 1.4 GB, nearly all of it Android itself | 0.45 GB |
| CPU in the background, of one core | 1 to 11 % | about 26 % |
| Storage | 2.7 GB | 0.4 GB |

Neither was signed in, so the CPU figures say little about real use, and
battery draw can't be read on the charger.

## Smooth app switching (2026-12-26)

Counted on the phone from the page flips (`drm_vblank_event_delivered`) over
half a second after each switch, at 144 Hz: 87 % of the frames were shown, the
losses all in the first tenth of a second, with the GPU at 305 MHz and the CPU
clusters at their lowest speeds. `simple_ondemand` looks every 50 ms and
schedutil needs a few busy frames, so the start of each animation is late.
`apollo-touch-boost` raises the lowest speeds (GPU 490 MHz, CPU 1.1/1.4/1.6 GHz)
at the first touch and puts them back 0.7 s after the last: 94 % shown, 36
frames lost over nine switches instead of 82. `/etc/omamobile/no-touch-boost`
keeps it off.

## Windows bigger than the screen (2026-12-28)

LibreOffice's Document Recovery is 738 points wide at its smallest and the
screen 450: GTK ignores the size it is sent, and the buttons were out of
reach. No program needs a rule of its own now. A window says its smallest size
before it is shown, and our Hyprland (patch 0005, `hl.fit_windows`) tells one
that needs too much a larger size and draws it smaller by as much, at most 3
times, with menus and touches where the program expects them. Settings,
Display switches it off. Tried in a private 1080x2400 screen on x86_64 with
GTK 3 and GTK 4 windows, then on the phone: both Document Recovery boxes and
the question over them are whole, and a finger presses their buttons. A program
that says no smallest size isn't covered: LibreOffice's own windows open at the
screen's width, and its start centre is cut off at the right.

## App view going black (2026-12-28)

Foot open, into the app view, halfway to Firefox: both tiles were black for
0.7 s. The keyboard leaves as the app view opens, every window is resized, and
Hyprland ends the copies of all of them. The switcher asked again after 50 ms,
was refused once more by the same resize, and then waited 600 ms. It now asks
again after 50, 100, 200 and 400 ms, and shows the last picture until the new
one is there. Filmed on the phone before and after.

## Volumes (2026-12-28)

One volume served media, ringtones and alarms. A WirePlumber script
(`omamobile-volumes.lua`, omamobile-settings) goes by the stream's media role
(feedbackd's sounds say "event"). While a ringtone sounds and no media plays,
the output has the ringtone's volume, so the volume keys change that one, and
media gets its own back 0.4 s after the last sound. With media playing the
output stays and the ringtone's own stream is made quieter; never louder,
which would distort, so a ringtone set louder than media is as loud as media
then. A call has an output, and so a volume, of its own. Nothing changes until
one is set. Tested with outputs that exist only in PipeWire; not yet by ear.

WirePlumber loads a component marked "optional" in a profile only when another
asks for it: this script didn't start on the phone, and nor had
`apollo-connected-output.lua` before it. "required" would leave no sound at all
if the script failed, so a virtual component is required, and only wants it.

## Starting apps (2026-12-28)

Firefox measured in an invisible compositor (cage, headless) without network,
with the owner's profile, from the command to its first picture:

| | |
| --- | --- |
| As it was, everything in memory | 2.2 s |
| Without extensions, or with an empty profile | 2.3 s, 2.3 s |
| On the fast cores only | 2.0 s |
| With a full utilisation clamp | 1.0 s |

Reading it from storage adds about 0.4 s, so loading it beforehand would gain
little. The time goes in waiting for schedutil to raise the clocks.
`omamobile-launch` now starts apps through `omamobile-boost`: the clamp for the
first 4 seconds, then taken back from every thread that has it.

## Smooth scrolling (2026-12-26)

Pages in Firefox stuttered at 144 Hz. Profiled: now and then Firefox's Renderer
thread, or Hyprland, spent 10 to 15 ms in the kernel, making or freeing one
screen-sized buffer (10 MB) 4 KB at a time. Firefox's EGL drops a third window
buffer it hasn't needed for a while and makes a new one soon after, over and over. With
`transparent_hugepage/shmem_enabled` at `within_size` (graphics memory goes by
this switch, not by the ones per size) the kernel uses the largest pieces that
fit and are free. Ten equal flicks, off and on in turn: 92.8 and 93.6 % of the
frames shown, 39 and 34 stalls of three frames or more, without; 98.3 and
98.0 %, 3 and 4, with. `apollo-large-buffers.conf` (tmpfiles.d) sets it.

## Hyprland's realtime limit (2026-12-26)

On one of eight first starts in QEMU Hyprland died without a core dump 1.7 s
after the lock came up, and `start-hyprland` brought it back in safe mode: no
bar, no keyboard. Hyprland takes SCHED_RR from rtkit and with it a hard
RLIMIT_RTTIME of 200 ms, which is a SIGKILL; its own SIGXCPU handler, at
150 ms, only runs outside the kernel. A test program that stays in one long
read is killed at 200 ms and survives at 2 s. That this is what killed
Hyprland is likely, not proven: ten restarts under load did not repeat it. The
phone logged the 150 ms warning twice in two days. rtkit's limit is 2 s here.

## Kernel options and the module folder (2026-12-25)

Memory that keeps open apps longer (`LRU_GEN`), IPv6 router preferences and
compressed NTFS and ISO files were in the project's other kernels but not
here. BBR paced by fq (Omarchy sets both at boot; the kernel
refused them), IPsec and L2TP for VPNs, USB webcams and a few more USB devices
weren't built either. `LRU_GEN` changes kernel structures, so older modules don't fit: the
release changed to `-omamobile-apollo2` then (`-apollo3` since the sound drivers
are modules, 2026-12-28), and its folder goes on the phone before the
image is flashed (`DEVICE=apollo bin/omamobile modules-push`). The clean-up
timer keeps both. It starts in QEMU with the root image; not on the phone yet.

## Modem on the phone (2026-12-24)

Switched on with a Three UK SIM. The NV partitions matched the backup and
stay read-only; the modem booted from its copies the first time and again by
itself after a restart. Three's own carrier profile was active, with LTE,
then LTE with 5G NR. The first call out (voicemail) connected in a second
over VoLTE, on the earpiece, and the sound went back to normal after it.
Real calls came on 2026-12-27 ("First real calls" above). No emergency call has been
tried: don't rely on this phone for one.

- **Mobile data by itself.** NetworkManager's own APN look-up takes the first
  provider with the SIM's code, for 234/20 a reseller's. `apollo-mobile-data`
  (with the modem) makes the connection "Mobile data" from the same list,
  taking the network's own operator and its handset setting (here
  `three.co.uk`). It only rewrites it for another network's SIM, and it
  doesn't roam unless told to. 10 MB came at about 0.7 MB/s.
- **A SIM put in later** (2026-12-27). The modem saw the card ("present") but
  nobody started its application: `msm-modem-uim-selection` runs once, at
  boot, so ModemManager said `sim-missing` until a restart. `apollo-sim-watch`
  listens to the modem's slot status and does the same for a new card.
- **Leaving Wi-Fi.** The USB network keeps its default route with no cable
  in, ahead of mobile data; `sysctl/60-apollo-linkdown.conf` skips it.
- **Call volume.** The DSP refused the volume step ("command 0x112c2 failed
  with error 1"). The calibration has steps 0 to 10 for each network (GSM to
  LTE) and none for "no network", which is what a session starts with; the
  modem names the network later. Kernel patch 0025 asks again until it is
  taken ("rx volume set at try N"). To confirm in a call.
- **The Mobile data tile and its page** said "No modem": they read only
  `omamobile-modem-sit`. On a phone without it they now use ModemManager's
  modem and NetworkManager's connection (on/off that lasts over a restart,
  roaming, the APN; `omamobile-sim-apn` gives the page the SIM's own APN).
- **ModemManager crashed** twice when mobile data reconnected with other
  settings, and the modem was gone for some seconds: a use after free in its
  netlink code, fixed in its main branch after 1.24.2 and in our package
  (patch 0004, 1.24.2-2.2). Its abort at shutdown is fixed
  too, see Sleep with the modem on.
- **Torch** (2026-12-25). The tile said "No flash LED" because it only looked
  for `white:torch`; `leds-qcom-flash` names ours `white:flash`. The shell now
  takes either. 100% is 300 mA, stock's own torch current. The light was seen
  going on and off from the tile.
- **Double tap to wake** (2026-12-25). The touch chip is the panel's too and
  went off with it. Kernel patch 0026 leaves it in its firmware's gesture mode
  while the panel is dark; `omamobile-doubletap` takes the driver's
  MSC_GESTURE as a double tap. Works with the screen off [V]; waking the phone
  from sleep, and what the mode costs in battery, not measured.
  Off: `options nt36523_ts double_tap=0` in modprobe.d.
- **Sleep with the modem on** (2026-12-25). It failed every time: `qrtr-mhi`
  tore its channels down although patch 0011 keeps the modem in M0 (24 s,
  "Failed to receive RESET channel command completion", then no modem until a
  restart). Patch 0027 fixes it: a 25 s sleep, woken by the RTC, with the same
  ModemManager process, "connected" and data working after it [V].
  ModemManager also aborted before each sleep and at shutdown
  (`mm_iface_modem_count_bearers`): package patch 0005, 1.24.2-2.3.
  Not tested: a call or a text waking it.

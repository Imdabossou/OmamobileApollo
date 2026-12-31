<!-- SPDX-License-Identifier: MIT -->
# Native Settings foundation

A native Qt Quick application with mobile navigation, search, a live Omarchy
palette and a read-only About page. It shows the model, operating system, kernel,
architecture, memory, root-filesystem capacity and installed package versions.
Unknown values remain unavailable. It opens from the desktop launcher.

This package contains the read-only foundation and one settings page, Display
(brightness and, where the monitor lists more than one, the refresh rate; the
refresh rate changes the running session only: turning the phone makes
auto-rotate apply the monitor's preferred mode again, and a session restart or a
reload of Hyprland's config does too), and Double tap to wake (on by default;
shown where omamobile-shell's `omamobile-doubletap` runs). Automatic brightness (off by
default) is there where the phone's own package runs an
`omamobile-autobrightness.service`, as omamobile-device-apollo does. So is the switch for the notification light (on by
default), with an `omamobile-notification-light.service` of the system. Fit windows to the screen (on by default) is there where Hyprland
has `hl.fit_windows`: a window that needs more than the screen is drawn smaller. The page runs
`backends/display.sh` through a fixed-argument runner, with no shell string.
A second page, Battery, sets the charge limit: a "Limit charging" switch turns
it on or off (off is 100 %), and a slider picks where charging stops, from 50
to 100 % in steps of 5, applied when it is let go (dragging it to 100 turns the
limit off; turning it back on starts from 80 %). It does this only
on a phone whose device package declares one in
`/usr/share/omamobile/charge-limit.conf` (a line `supply=NAME`;
omamobile-device-husky ships it for `max77759-charger`) and only while that
supply has `charge_control_end_threshold`. Everywhere else the Battery row is
hidden (the catalog row's `"requires": "charge"`: Settings runs
`backends/charge.sh get` at start and shows the row only on
`{"available":true}`), and the backend and the helper write nothing. The row
appears only if the charger was there when Settings started: a charger that
shows up later needs Settings to be started again. The page
runs `backends/charge.sh`, which starts `omamobile-charge-limit@N.service`; the
polkit rule `50-omamobile-charge-limit.rules` lets the active local user start
those eleven instances only (50 to 100 in steps of 5). The service runs `libexec/charge-limit` as root,
which checks the declaration, writes the charger (start threshold 0, then the
end threshold) and only then saves the value to `/etc/omamobile/charge-limit`.
The device package that declares the limit also ships the udev rule and
`omamobile-charge-limit-apply.service`, which run the same helper without an
argument when the charger appears, to apply the saved value at boot. The
Pixel 9a's limit (`omamobile-device-tegu`, from `/etc/omamobile/charge-limit`
by its own script) is not declared, so Settings leaves it alone. On husky the
row stays hidden today: omamobile-device-husky blacklists `max77759_charger`
(`omamobile-max77759.conf`), so there is no `max77759-charger` power supply
until that blacklist is lifted on a kernel with
omamobile/linux-omamobile#266. omamobile-device-cheetah declares
`max77759-charger` too (0.1.63): the Pixel 7 Pro loads the charger at boot,
so its row appears on the first kernel release with #266.

A third page, Accessibility, sets the text size (12, 14, 16 or 18 px) and turns animations on or off, each through
Omarchy's own command: `omarchy-display-text-size` (the shell's font base-size, GTK's text-scaling-factor and the
terminals' font size) and `omarchy-hyprland-toggle no-animations` (also blur and shadows; Hyprland reloads). The page
runs `backends/accessibility.sh`, which reads the size back from `~/.config/omarchy/shell.toml` and the animations from
the running Hyprland, and puts the flag back when Hyprland didn't take it (with no running Hyprland it keeps the flag for the next start and says so). A control whose command is missing isn't shown.

A Keyboard page sets the on-screen keyboard's height, 80 to 200 %, for the phone held upright and on its side,
with a field to try it. Where the keyboard has swipe typing (squeekboard from github.com/Imdabossou/SqueekboardSwipe)
it also turns that on or off, picks the English spelling a swipe gives and whether the keyboard learns words
(`backends/keyboard.sh`, squeekboard's own GSettings keys). Its row shows where the on-screen keyboard is squeekboard.

A Vibration page sets how strong the motor plays, from off to 100 % (`backends/vibration.sh`, feedbackd's own
cap `max-haptic-strength`), and plays a tick at the new strength. Its row shows only where feedbackd has that key and
the phone has a vibration motor. How finely the steps feel is up to the motor's kernel driver.
It also switches the two ticks as a cable is plugged in, where the shell plays them (`omamobile-plug-tick`).

A Sound page has a volume for media, one for ringtones and notifications, and one for alarms, as on Android
(`backends/volume.sh`; WirePlumber's `omamobile-volumes.lua` gives the output the volume of what rings, and media its own
back afterwards; with media playing the ringtone itself is made quieter instead; a call's output is left alone). It chooses where sound plays and which microphone records (`backends/audio.sh`, PipeWire's defaults),
how good Bluetooth headphones with LDAC sound (`backends/btquality.sh`: adaptive, always 990 kbit/s, or always 330 for the
furthest reach; WirePlumber's `omamobile-bluetooth-quality.lua` applies it at once, without a break in the music), and
is an equalizer for everything the phone plays: seven levels and eleven presets, those of the
equalizer in Xiaomi's MIUI, along the curve its screen draws (MIUI makes the sound itself in a closed module, so it can
differ a little). `backends/equalizer.sh` runs it as a PipeWire filter in front of the output in use, by
`omamobile-equalizer.service`, and only while a level isn't 0. A phone's own speaker filter
comes after it if its `filter.smart.after` names `omamobile-equalizer` and its `filter.smart.target` is a node name on one
line (the Mi 10T Pro's is; the Pixel 7 Pro's isn't yet, so there it only works on other outputs).

An Apps page lists the apps the app drawer shows (the same desktop entries, Hidden/NoDisplay/OnlyShowIn/NotShowIn
filters and Omarchy's `launcher.hides`), and for one app shows its package, version and installed size from pacman
(`pacman -Qo`, `-Qi`, read-only) and an Open button (`omamobile-launch`, `gtk-launch` without it). The page runs
`backends/apps.sh`; the list loads only when the page opens, shows the last saved list
(`~/.cache/omamobile/apps.json`) at once and replaces it with a fresh scan at nice 10 and idle I/O. Uninstalling is not
offered: removing a package can take parts of the phone's system with it.
The hidden rules are copied from Omarchy's `shell/services/hidden-entries.sh` and `shell/services/AppLibrary.qml`
(under `/usr/share/omarchy`); when those change, update `apps.sh` to match.

A Services page shows what runs behind Wi-Fi, Bluetooth, sound and cellular: one line that sums it up, then
each service with its state. One that crashed, or is enabled and not running, gets a "Start again" button; for the
modem's software, which starts once per boot, the page says to restart the phone. A service that isn't installed isn't
listed, and one that is switched off reads "Off". The page runs `backends/services.sh`, which only ever starts a service
that is down (after `reset-failed`, so one that crashed too often isn't refused), waits a second and reads it again. The
polkit rule `50-omamobile-settings-services.rules` lets the active local user in `wheel` start and reset-failed four
system units and nothing else: no stop, no restart. Sound is the user's own systemd and needs no rule.

Omarchy's existing tools continue to provide the other settings changes. Network, wallpaper, app management (beyond the Apps list) and
recording controls are separate future contributions with their own runtime
contracts and tests; this catalog does not offer those routes.

SIM cards chooses the slot of a phone that has two (`backends/sim.sh`, ModemManager's primary SIM slot); one SIM works at a
time. A device package whose phone runs both at once ships `omamobile-sim-main@.service` (the Mi 10T Pro's does): the page
then chooses which SIM has mobile data by starting that unit, and which one new calls and texts use (omatel's
`PreferredSim`). The row is there only when the modem has more than one slot.

Hotspot (`backends/hotspot.sh`) switches NetworkManager's connection `Hotspot`, the one the quick settings tile uses, and
keeps its name and password there. The password is hidden until Show; the QR code (`qrencode`), which holds it, shows only
when asked for. The first start makes a password if there is none. The row is there only when the Wi-Fi chip can be an
access point.

Back (Escape, which the phone shell's edge swipe sends, and the Back button)
leaves a search, then goes up one page. At the top level Escape shows the home
screen through the shell's `omamobile-home` and Settings stays open; it used to
close the app. Without that command nothing happens.

The About page shows the device facts in two columns (the kernel version on a
line of its own), a Credits row, a Disclaimer row and a one-line note. The
Disclaimer page (`app/DisclaimerPage.qml`) states the project's status, that
support differs per phone (docs/DEVICES.md), what installing erases, and the MIT
licence's no-warranty line; each part restates LICENSE, README.md,
docs/INSTALL.md or docs/DEVICES.md, so change it there first. Credits opens a
page listing the people who work on Omamobile by GitHub login only (no names,
no emails), read from `app/credits.json`, which `tools/gen-credits.py` writes
from GitHub's contributor lists of omamobile/omamobile and the family's other
repositories (`FAMILY_REPOS` in the script) and the authors of merged pull
requests to omamobile/linux-omamobile. To refresh it, run `tools/gen-credits.py`
(needs an authenticated `gh`) and commit the file;
`test/credits.py` checks its format. Credits and Disclaimer are also found by search.

Build with `bin/build`, test with `test/all`, and stage with `install DESTDIR`.
Checked-in application sources live in `app/`; `src/` remains makepkg’s
extracted-source directory.
The build and test directories can be selected using
`OMAMOBILE_SETTINGS_BUILD_DIR` and `OMAMOBILE_SETTINGS_TEST_BUILD_DIR`.
`omamobile-settings --check` validates the catalog without opening a window.
`--version` prints the version from the package build.
`--preview` displays neutral fictional device information; `--page about` opens
the implemented detail page directly.

The application reads the current theme's colors.toml and observes atomic theme
replacements. Rounded corners follow Hyprland's read-only decoration:rounding
option. Apart from the Display page's live refresh rate and the Accessibility page's animations switch (Omarchy's own toggle, which reloads Hyprland) it does not change compositor settings. A session D-Bus service handles
repeat launches.

Copyright 2026 Marsel Nenaj, MIT; see LICENSE. Extracted from my own native
Settings worktree, with Codex assistance; the application code is my MIT-licensed
work. Omarchy's theme and desktop APIs
remain the work of their upstream authors, including David Heinemeier Hansson;
this package does not claim authorship of those interfaces.

Tests run the D-Bus entrypoint in a separately compiled fixture which supplies
neutral data through DeviceInfoController's preview constructor. The D-Bus
registration and repeat-launch paths stay unchanged. Tests do not read real
hardware/model paths or run the host's package query.

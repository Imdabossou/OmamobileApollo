#!/bin/sh
# SPDX-License-Identifier: MIT
# Take a full-screen screenshot for Quick Settings only if the display panel is
# still on after the sheet finishes dismissing.
set -u

sys=${OMAMOBILE_KEYS_SYSFS:-/sys}
device=$(omarchy-hw-display 2>/dev/null || true)
if [ -n "$device" ] && [ -r "$sys/class/backlight/$device/bl_power" ] &&
   [ "$(cat "$sys/class/backlight/$device/bl_power")" != 0 ]; then
  exit 0
fi
hyprctl monitors -j 2>/dev/null | jq -e 'any(.[]; .dpmsStatus == false)' >/dev/null && exit 0
omarchy-capture-screenshot fullscreen || exit
# A tap of the motor once it is taken: the notification may be silenced.
command -v fbcli >/dev/null 2>&1 && sleep 1 | fbcli -E button-pressed
exit 0

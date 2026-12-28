#!/bin/bash
# SPDX-License-Identifier: MIT
# How good Bluetooth headphones with LDAC sound, for the Settings app. Prints one line of JSON:
#   btquality.sh get            {"available":true,"quality":"auto"}
#   btquality.sh set QUALITY    the same, or {"error":...}. QUALITY: auto, hq or mq
# It is a setting of WirePlumber's, which omamobile-bluetooth-quality.lua applies. available: the setting is there.
# Tests put a stand-in wpctl first on PATH.
set -euo pipefail
set +x
export LC_ALL=C
SETTING=omamobile.bluetooth-quality
case "$#:${1:-}:${2:-}" in
  1:get: | 2:set:auto | 2:set:hq | 2:set:mq) ;;
  *) echo '{"error":"usage: get | set auto|hq|mq"}'; exit 2 ;;
esac
read_it() { timeout 3 wpctl settings "$SETTING" 2>/dev/null | sed -n 's/^ *Value: *"\{0,1\}\([a-z]*\).*/\1/p' | head -1; }
if [[ $1 == set ]]; then
  timeout 3 wpctl settings --save "$SETTING" "$2" >/dev/null 2>&1 || { echo '{"error":"the sound server did not take it"}'; exit 1; }
fi
now=$(read_it) || now=""
case "$now" in
  auto | hq | mq) echo "{\"available\":true,\"quality\":\"$now\"}" ;;
  *) echo '{"available":false}' ;;
esac

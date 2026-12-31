#!/bin/bash
# SPDX-License-Identifier: MIT
# bin/omamobile-plug-tick with a stand-in fbcli: two ticks, none with the toggle file, no error without fbcli.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
t=$(mktemp -d); trap 'rm -rf -- "$t"' EXIT
mkdir -p "$t/bin" "$t/none" "$t/home"
for tool in sh sleep; do ln -s "$(command -v $tool)" "$t/none/$tool"; done
cat > "$t/bin/fbcli" <<'S'
#!/bin/bash
read -r -t 0.2 && rc=0 || rc=$?
((rc > 128)) && echo "$*" >> "$T/ticks" || echo "input ended" >> "$T/ticks"
S
chmod +x "$t/bin/fbcli"
fail() { echo "plug-tick: $*" >&2; exit 1; }
run() { T="$t" HOME="$t/home" PATH="$1" "$here/../bin/omamobile-plug-tick"; }
run "$t/none" || fail "an error without fbcli"
run "$t/bin:$PATH"
[[ $(cat "$t/ticks") == $'-E button-pressed\n-E button-pressed' ]] || fail "not two ticks: $(cat "$t/ticks")"
mkdir -p "$t/home/.local/state/omarchy/toggles"; : > "$t/home/.local/state/omarchy/toggles/omamobile-no-plug-tick"
rm "$t/ticks"; run "$t/bin:$PATH"
[[ ! -e $t/ticks ]] || fail "a tick though it is switched off"

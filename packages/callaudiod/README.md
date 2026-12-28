<!-- SPDX-License-Identifier: MIT -->
# callaudiod (Omamobile build)

Arch's [callaudiod](https://gitlab.com/mobian1/callaudiod) 0.1.99 with one
patch. It switches a call between the earpiece and the speaker by choosing
another port of the current output. Where the two are separate `Voice Call`
profiles (they conflict in the card's UCM, as on the Mi 10T Pro), there is no
such port: the call stayed on the earpiece while the button said speaker. The
patch selects the voice profile that has the speaker.

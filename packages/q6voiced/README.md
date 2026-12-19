<!-- SPDX-License-Identifier: MIT -->

# q6voiced

[q6voiced](https://gitlab.postmarketos.org/postmarketOS/q6voiced) opens the
QDSP6 voice PCM while a call is up (it listens for ModemManager's and oFono's
call signals), so the audio DSP routes call audio between the modem and the
earpiece, speaker and microphone. Its unit runs only where a device package
ships `/usr/share/q6voiced/q6voiced.conf` with the voice PCM's card and
device (the Mi 10T: `X10T`, 2).

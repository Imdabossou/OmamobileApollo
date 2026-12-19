<!-- SPDX-License-Identifier: MIT -->

# msm-modem-uim-selection

postmarketOS's [msm-modem](https://gitlab.postmarketos.org/postmarketOS/msm-modem)
UIM selection: before ModemManager starts, it activates the SIM's USIM
application on a Qualcomm modem. With Clap404's patch, which finds the modem
on whichever QRTR node publishes the UIM service (an external SDX55M is node
3) and retries while the card starts. Only the script and its systemd unit.

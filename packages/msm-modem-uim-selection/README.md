<!-- SPDX-License-Identifier: MIT -->

# msm-modem-uim-selection

postmarketOS's [msm-modem](https://gitlab.postmarketos.org/postmarketOS/msm-modem)
UIM selection: before ModemManager starts, it activates the SIM's USIM
application on a Qualcomm modem. With Clap404's patch, which finds the modem
on whichever QRTR node publishes the UIM service (an external SDX55M is node
3) and retries while the card starts. Only the script and its systemd unit.

- `0002`: on a modem that runs both SIM slots at once, start the card in the
  other slot as the second line (the secondary GW session). It never fails the
  script: the first line comes first. With one card nothing changes. `SIM_SLOT=2` in
  `/etc/omamobile/sim.conf` gives slot 2's card the first line, which has
  mobile data and VoLTE.
- `0003`: `/dev/wwan0qmi0`, tried while the modem's services aren't on QRTR yet,
  never answers on an SDX55M. Give it 2 seconds rather than the 10 qmicli waits.

`test/all` runs the script against a pretend modem.

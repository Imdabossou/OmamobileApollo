<!-- SPDX-License-Identifier: MIT -->

# 81voltd

[81voltd](https://gitlab.postmarketos.org/modem/81voltd) serves a Qualcomm
modem's IMS Data service: for VoLTE the modem asks the host for the `ims`
PDN, 81voltd brings that bearer up through ModemManager, and IMS registers.
With Clap404's patch it accepts ModemManager's QRTR modem on any node (the
Mi 10T's SDX55M is `qrtr3`). Needed wherever voice calls go over LTE only,
which is most of Europe now that 3G is gone.
Our second patch tries a failed connection again; the modem asks only once.
The third keeps it to the first line of a dual SIM modem, the one with data.

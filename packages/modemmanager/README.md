<!-- SPDX-License-Identifier: MIT -->

# modemmanager

Arch Linux's ModemManager 1.24.2 with two crash fixes (below) and three patches from
[Clap404/pmos-xiaomi-apollo](https://github.com/Clap404/pmos-xiaomi-apollo) for
SoC-attached PCIe modems such as the Xiaomi Mi 10T's SDX55M: control is QMI
over QRTR (the qcom-soc plugin), data goes through `mhi_net`.

- `0001`: the qcom-soc plugin takes an `mhi_net` data port, as it does IPA.
- `0002`: bind the mux data port for a QRTR PCIe modem even without
  multiplexing; the modem refuses Start Network otherwise.
- `0003`: multiplex those bearers, so the internet and IMS (VoLTE) PDNs run
  side by side.

Each of these changes only what happens for an `mhi_net` port driven over QRTR. The
S20 FE notes (device/r8q/MODEM-PLAN.md) record that plain 1.24.2 doesn't
bind the mux data port for `multiplex=none`: `0002` is that fix.

For every modem:

- `0004`: a use after free when mobile data reconnects with other settings,
  from ModemManager's main branch.
- `0005`: no abort before sleep and at shutdown with two bearers connected.
- `0006`: the IMS connection stays when mobile data ends. NetworkManager ends
  every connection before a sleep, and without IMS no call can come in.
- `0007`: no reports about each connection's radio (idle, speed, technology).
  ModemManager did nothing with them, and they woke a sleeping phone every few
  seconds.

Clap404 ran the first three on a 1.25.95 snapshot (commit `7f0bf17a`); here they apply
to 1.24.2 without fuzz. If calls or data misbehave on the phone, that
snapshot is the first thing to try.

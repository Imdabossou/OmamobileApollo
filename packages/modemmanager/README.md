<!-- SPDX-License-Identifier: MIT -->

# modemmanager

Arch Linux's ModemManager 1.24.2 with fixes for every modem and for dual SIM (below) and three patches from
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

For a modem with two SIMs in service at once (Dual SIM Dual Standby):

- `0008`: the second line gets its own modem object on the same QRTR node,
  device `qcom-soc-line-2`: calls and messages, no mobile data. Its QMI clients
  are bound to line 2 and it uses the SIM of the secondary GW session, which
  `msm-modem-uim-selection` starts. Without a second SIM it isn't there. The
  bind requests (NAS 0x45, VOICE 0x44, WMS 0x4C, one byte from 0; DMS 0x54, WDS
  0xAF, four bytes from 1) were tried on the Mi 10T Pro's SDX55M; libqmi only
  knows the last. Scripts name the first line with `mmcli -m qcom-soc`: `any`
  may be either.

Clap404 ran the first three on a 1.25.95 snapshot (commit `7f0bf17a`); here they apply
to 1.24.2 without fuzz. If calls or data misbehave on the phone, that
snapshot is the first thing to try.

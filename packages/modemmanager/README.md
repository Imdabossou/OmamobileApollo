<!-- SPDX-License-Identifier: MIT -->

# modemmanager

Arch Linux's ModemManager 1.24.2 with three patches from
[Clap404/pmos-xiaomi-apollo](https://github.com/Clap404/pmos-xiaomi-apollo) for
SoC-attached PCIe modems such as the Xiaomi Mi 10T's SDX55M: control is QMI
over QRTR (the qcom-soc plugin), data goes through `mhi_net`.

- `0001`: the qcom-soc plugin takes an `mhi_net` data port, as it does IPA.
- `0002`: bind the mux data port for a QRTR PCIe modem even without
  multiplexing; the modem refuses Start Network otherwise.
- `0003`: multiplex those bearers, so the internet and IMS (VoLTE) PDNs run
  side by side.

Each changes only what happens for an `mhi_net` port driven over QRTR. The
S20 FE notes (device/r8q/MODEM-PLAN.md) record that plain 1.24.2 doesn't
bind the mux data port for `multiplex=none`: `0002` is that fix.

Clap404 ran these on a 1.25.95 snapshot (commit `7f0bf17a`); here they apply
to 1.24.2 without fuzz. If calls or data misbehave on the phone, that
snapshot is the first thing to try.

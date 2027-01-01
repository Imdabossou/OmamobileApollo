# omacam

Omamobile's camera app, shown as "Camera": all four cameras on
libcamera directly, one zoom control from the ultrawide to the telephoto,
full-resolution photos, tap to focus ([CAMERA-APP-PLAN](../../docs/CAMERA-APP-PLAN.md)).
It lives in its own repository, [github.com/omamobile/omacam](https://github.com/omamobile/omacam)
(GPL-3.0-or-later); this package builds a release tag from there.
`omamobile-apps` depends on it.

- **A new release:** tag it in omacam (`vX.Y.Z`), set `pkgver` here, put
  the tarball's sha256 in `sha256sums`
  (`curl -sL https://github.com/omamobile/omacam/archive/refs/tags/vX.Y.Z.tar.gz | sha256sum`),
  and run `tools/build-packages packages/omacam`.
- **Build time:** about 18 minutes under qemu-user in `tools/build-packages`
  (0.1.6 on the laptop, 2026-10-14). While developing omacam itself,
  cross-compile with its `bin/cross` (minutes, then seconds) and copy the
  binary to the phone; the package is for releases.
- `check()` runs omacam-core's tests (the camera logic) and omacam-merge's (the
  photo processing) under qemu.
- **Our patches:** `0001` stills with a shorter shutter, `0002` the macro
  camera's button, `0003` a sensor's full mode (108 MP on the Mi 10T Pro)
  behind a button, developed by the app, and lens shading in raw merges, `0004`
  video by a V4L2 encoder and frames at the camera's own pace, `0005` a lamp
  for photos (off, auto, on), `0006` a lens's own sensor mode for 60 fps video
  (`video60` in the lens table), `0007` 4K video (`video4k`), `0008` fixes to
  these from a review, `0009` a preview in screen pixels, `0010` autofocus on
  what the zoom shows, `0011` photos in the dark from the preview's mode, for
  less grain, `0012` QR codes and a scanner (`omacam --scan`), `0013` a clean
  copy of dark photos, where a service on the phone does that, `0014` from the
  raw picture, where the service ([`photo-clean`](../photo-clean)) knows the
  sensor.
  `cargo run --release -p omacam-merge --example tetra_bench 2048 1536` times
  the developing.

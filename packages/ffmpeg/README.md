<!-- SPDX-License-Identifier: MIT -->

# ffmpeg

Arch Linux ARM's ffmpeg with its V4L2 decoders and encoders fixed, so that
Firefox plays H.264 on the video chip of phones whose driver is a "stateful"
V4L2 codec (Qualcomm's `venus`). Named only: no other phone gets it unless its
`ROOTFS_PACKAGES` lists it.

| Patch | From | What |
|---|---|---|
| 0001, 0002 | Arch Linux ARM, unchanged | Chromium's helper; newer Vulkan headers |
| 0003 | here | Decoders hand out DMA-BUFs (`AV_PIX_FMT_DRM_PRIME`) when the program asks, can seek, keep every packet at the start, and work without a time base, as Firefox opens them |
| 0004 | here | Encoders lay frames out the way the driver asks and say how large the picture is: 3840x2160 no longer crashes, 1280x720 no longer comes out as 1280x736 |

The first two are for the version in `pkgver`; everything else in `PKGBUILD`
follows Arch Linux ARM's, so ffmpeg's programs and libraries keep all their
features.

`[omamobile]` comes first in the phone's `pacman.conf`, so this package wins
over a newer one in the distribution. When Arch Linux ARM moves to a new
ffmpeg, take over its `PKGBUILD` and patches, rebase 0003 and 0004 and build
again, or phones stay on this version; a new major version also changes the
library names other packages need.

To check on a phone, compare with the software decoder; the frames must be
the same:

```sh
ffmpeg -v error -i a.mp4 -f md5 -pix_fmt yuv420p -
ffmpeg -v error -c:v h264_v4l2m2m -i a.mp4 -f md5 -pix_fmt yuv420p -
```

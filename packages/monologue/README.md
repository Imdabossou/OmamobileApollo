# monologue

[Monologue](https://github.com/omacom/monologue), Omarchy's webcam recorder
(MIT), with four patches so it works on a phone. Named only: a device gets it
when its `ROOTFS_PACKAGES` lists it; the others keep Omarchy's package.

| Patch | What |
|---|---|
| 0001 | Finds cameras that only PipeWire offers (bare sensors behind libcamera: phones, tablets, recent laptops), turns the picture upright, takes it at up to 1080p. Without it, Monologue says to connect a camera |
| 0002 | Records with the chip's own H.264 encoder, where there is one, instead of x264 on the processor. Needs our `ffmpeg` (its patch 0007) |
| 0003 | Fits the controls on a phone held upright: after a recording, "New recording" covered the time and Save was off the screen |
| 0004 | Leaves the preview of a camera on the back unmirrored; the mirror button is remembered for front and back separately |

Saving an edited clip still encodes on the processor, as Monologue does
everywhere, for quality.

When Omarchy moves to a new Monologue, set `pkgver` and the tarball's sha256
here and rebase the patches; `[omamobile]` comes first in the phone's
`pacman.conf`, so phones stay on this version until then.

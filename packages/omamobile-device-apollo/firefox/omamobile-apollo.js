// SPDX-License-Identifier: MIT
// Video the phone's video chip can play. Firefox decodes H.264 on the chip,
// but always takes its own software decoder for VP9, and the chip has no AV1:
// so sites that offer a choice (YouTube) are told that only H.264 plays.
// VP9 files and pages with nothing else still play, in software.
// To have VP9 or AV1 back (less data, more battery), set these to true in
// about:config; they are only defaults.
pref("media.mediasource.vp9.enabled", false);
pref("media.av1.enabled", false);

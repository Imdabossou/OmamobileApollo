// SPDX-License-Identifier: MIT
.pragma library

// Recent apps, in reach of the finger on the home pill. The pill is the
// launcher's, and a summon through the host is a process: far too slow to
// carry an app with a finger. Both plugins run in the shell's one QML
// engine, where a `.pragma library` script has one instance for every file
// that imports it by the same URL (as omamobile.launcher's DrawerLink.js):
// Switcher.qml publishes itself here, Launcher.qml calls
//   begin(strip)   whether there is an app that can come along; strip is the
//                  height of the pill's strip when the keyboard stands on it
//                  (the keyboard then comes along too), else 0
//   move(dx, dy)   where the finger is, from where it went down
//   end(how)       "home", "recents" (they open) or "back"
// Without recent apps, begin() is false and the pill works as it did.

var recents = null

function publish(item) { recents = item }
function withdraw(item) { if (recents === item) recents = null }

function begin(strip) { return recents !== null && recents.liftBegin(strip || 0) === true }
function move(dx, dy) { if (recents) recents.liftMove(dx, dy) }
function end(how) { if (recents) recents.liftEnd(how) }

// SPDX-License-Identifier: MIT
.pragma library

// Recent apps, in reach of the finger on the home pill. The pill is the
// launcher's, and a summon through the host is a process: far too slow to
// carry an app with a finger. Both plugins run in the shell's one QML
// engine, where a `.pragma library` script has one instance for every file
// that imports it by the same URL (as omamobile.launcher's DrawerLink.js):
// Switcher.qml publishes itself here, Launcher.qml calls
//   begin()        whether there is an app that can come along
//   move(dx, dy)   where the finger is, from where it went down
//   end(how)       "home", "recents" (it still summons them itself) or "back"
// Without recent apps, begin() is false and the pill works as it did.

var recents = null

function publish(item) { recents = item }
function withdraw(item) { if (recents === item) recents = null }

function begin() { return recents !== null && recents.liftBegin() === true }
function move(dx, dy) { if (recents) recents.liftMove(dx, dy) }
function end(how) { if (recents) recents.liftEnd(how) }

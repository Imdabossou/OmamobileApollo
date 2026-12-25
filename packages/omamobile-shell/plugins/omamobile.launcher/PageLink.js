// SPDX-License-Identifier: MIT
.pragma library

// The shell's full-screen pages (Wi-Fi, Bluetooth, Screen record, Mobile
// network, System update), in reach of the home pill. They cover the screen
// down to its bottom edge, and over the home screen there is no pill, so a
// swipe up had nothing to land on. Each page tells here that it shows,
// through PageLinkClient.qml beside this file; the launcher keeps the pill's
// strip under it, and a swipe up closes it. One instance for every plugin,
// as DrawerLink.js.

var pages = []
var watchers = []

function notify() {
  for (var i = 0; i < watchers.length; i++) {
    try { watchers[i].fn(pages.length > 0) } catch (e) { }
  }
}

function show(page) {
  if (pages.indexOf(page) >= 0) return
  pages.push(page)
  notify()
}

function hide(page) {
  var at = pages.indexOf(page)
  if (at < 0) return
  pages.splice(at, 1)
  notify()
}

// Closes every open page; whether there was one. A page's own dismiss()
// tells the host too; one inside another plugin has only close().
function closeAll() {
  var closed = false
  var open = pages.slice()
  for (var i = 0; i < open.length; i++) {
    if (!open[i].opened) continue
    closed = true
    if (typeof open[i].dismiss === "function") open[i].dismiss()
    else open[i].close()
  }
  return closed
}

// fn(whether a page shows) now and at each change, until owner unwatches.
function watch(owner, fn) {
  watchers.push({ owner: owner, fn: fn })
  try { fn(pages.length > 0) } catch (e) { }
}

function unwatch(owner) {
  watchers = watchers.filter(function(w) { return w.owner !== owner })
}

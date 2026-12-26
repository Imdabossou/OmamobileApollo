// SPDX-License-Identifier: MIT
// Node tests for plugins/omamobile.switcher/SwitcherModel.js: the app names
// on recent apps' cards. Run by test/all. The entries stand in for
// Quickshell's DesktopEntry objects.
"use strict"
const assert = require("assert")
const path = require("path")
const M = require(path.join(__dirname, "../plugins/omamobile.switcher/SwitcherModel.js"))

const ENTRIES = [
  { id: "org.omamobile.Phone", name: "Phone", startupClass: "", execString: "omatel" },
  { id: "org.omamobile.Messages", name: "Messages", startupClass: "", execString: "omatel --messages" },
  // Installed from Chromium: the window is chrome-<id>-Default.
  { id: "chrome-cinhimbnkkaeohfgghhklpknlkffjgod-Default", name: "YouTube Music",
    startupClass: "crx_cinhimbnkkaeohfgghhklpknlkffjgod",
    execString: "/usr/bin/chromium --profile-directory=Default --app-id=cinhimbnkkaeohfgghhklpknlkffjgod" },
  // The same kind, but only its Exec names the app id.
  { id: "Some Store App", name: "Store App", startupClass: "",
    command: ["/usr/bin/chromium", "--profile-directory=Default", "--app-id=hlefccemhleoejnejfpmmdcpnhdmpomj"] },
  // Omarchy's web apps: omarchy-launch-webapp URL.
  { id: "Google Messages", name: "Google Messages", startupClass: "", execString: "omarchy-launch-webapp https://messages.google.com/web/conversations" },
  { id: "Google Maps", name: "Google Maps", startupClass: "", execString: "omarchy-launch-webapp https://maps.google.com" },
  { id: "WhatsApp", name: "WhatsApp", startupClass: "", execString: "chromium --app=\"https://web.whatsapp.com/\"" },
  { id: "foot", name: "Foot", startupClass: "foot", execString: "foot" },
  { id: "com.mitchellh.ghostty", name: "Ghostty", startupClass: "", execString: "ghostty" },
  null
]

const tests = []
const test = (name, fn) => tests.push([name, fn])

test("org.omamobile.Phone is Phone", () => {
  assert.strictEqual(M.appName("org.omamobile.Phone", "Phone", ENTRIES), "Phone")
})

test("org.omamobile.Messages is Messages, not 'org.omamobile.Messages  Messages'", () => {
  assert.strictEqual(M.appName("org.omamobile.Messages", "Messages", ENTRIES), "Messages")
})

test("a Chromium app is its desktop entry's name", () => {
  assert.strictEqual(M.appName("chrome-cinhimbnkkaeohfgghhklpknlkffjgod-Default", "YouTube Music - Song", ENTRIES), "YouTube Music")
  assert.strictEqual(M.appName("chrome-hlefccemhleoejnejfpmmdcpnhdmpomj-Default", "x", ENTRIES), "Store App", "by --app-id in Exec")
})

test("an Omarchy web app by its URL", () => {
  assert.strictEqual(M.webAppKey("https://messages.google.com/web/conversations"), "messages.google.com__web_conversations")
  assert.strictEqual(M.webAppKey("https://maps.google.com"), "maps.google.com__")
  assert.strictEqual(M.webAppKey("https://web.whatsapp.com/?x=1#y"), "web.whatsapp.com__")
  assert.strictEqual(M.appName("chrome-messages.google.com__web_conversations-Default", "Messages", ENTRIES), "Google Messages")
  assert.strictEqual(M.appName("chrome-maps.google.com__-Default", "Google Maps", ENTRIES), "Google Maps")
  assert.strictEqual(M.appName("chrome-web.whatsapp.com__-Default", "(3) WhatsApp", ENTRIES), "WhatsApp", "a quoted --app=")
})

test("by StartupWMClass, ignoring case and .desktop", () => {
  assert.strictEqual(M.appName("Foot", "~", ENTRIES), "Foot")
  assert.strictEqual(M.appName("com.mitchellh.ghostty", "~", [{ id: "com.mitchellh.ghostty.desktop", name: "Ghostty" }]), "Ghostty")
})

test("as omamobile-launch: a web app by host, the id's last part, Exec's program", () => {
  assert.strictEqual(M.appName("chrome-maps.google.com__maps_place-Default", "Maps", ENTRIES), "Google Maps", "by host")
  assert.strictEqual(M.appName("Nautilus", "Home", [{ id: "org.gnome.Nautilus", name: "Files" }]), "Files")
  assert.strictEqual(M.appName("imv", "a.png", [{ id: "imv-viewer", name: "Image viewer", execString: "env A=1 /usr/bin/imv %F" }]), "Image viewer")
  assert.strictEqual(M.appName("app", "Title", [{ id: "com.example.App", name: "Example" }]), "Title", "a generic last part is no match")
  assert.strictEqual(M.appName("uwsm-app", "Title", [{ id: "x", name: "X", execString: "uwsm-app -- foo" }]), "Title", "a wrapper is no match")
})

test("no entry: the title, then the class, then App", () => {
  assert.strictEqual(M.appName("chrome-aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa-Default", "Unknown app", ENTRIES), "Unknown app")
  assert.strictEqual(M.appName("org.example.Thing", "  ", ENTRIES), "org.example.Thing")
  assert.strictEqual(M.appName("", "", ENTRIES), "App")
  assert.strictEqual(M.appName("org.omamobile.Phone", "Phone", null), "Phone")
  assert.strictEqual(M.appName("x", "t", [{ id: "x", name: "" }]), "t", "an entry with no name")
})

test("a card closes on a flick or a long pull, not on a tremble or a way back", () => {
  let trail = []
  for (let i = 0; i <= 5; i++) trail = M.trailed(trail, 1000 + i * 8, -i * 8)
  assert.strictEqual(Math.round(M.speed(trail, 1042)), -1000)
  assert.strictEqual(M.speed(trail, 1300), 0, "it stopped before it let go")
  assert.strictEqual(M.speed([], 0), 0)
  assert.strictEqual(M.trailed(trail, 1130, -40).length, 3, "old places go")
  assert.ok(M.closes(-40, -1000, 600), "short and quick")
  assert.ok(M.closes(-160, 0, 600), "long and slow")
  assert.ok(!M.closes(-40, -200, 600), "short and slow")
  assert.ok(!M.closes(-12, -2000, 600), "a tremble")
  assert.ok(!M.closes(-200, 600, 600), "on its way back down")
})

test("the app used last first, then by Hyprland's count, then the newest", () => {
  const w = ["a", "b", "c", "d", "e"]
  assert.deepStrictEqual(M.byUse(w, ["c", "a"], x => ({ d: 4, b: 7 })[x] ?? -1), ["c", "a", "d", "b", "e"])
  assert.deepStrictEqual(M.byUse(w, [], null), ["e", "d", "c", "b", "a"])
  assert.deepStrictEqual(M.byUse([], ["a"], null), [])
})

test("the lift: the app's bottom with the finger, then a third as much, with an end", () => {
  const app = { x: 0, y: 45, w: 450, h: 910 }, card = { x: 63, y: 164, w: 324, h: 652 }
  assert.strictEqual(M.shrinkFor(0, app, card), 0)
  assert.strictEqual(M.shrinkFor(-50, app, card), 0)
  assert.strictEqual(M.shrinkFor(139, app, card), 1)
  const half = M.between(app, card, M.shrinkFor(69.5, app, card))
  assert.ok(Math.abs(half.y + half.h - (955 - 69.5)) < 0.01)
  assert.ok(M.shrinkFor(200, app, card) > 1 && M.shrinkFor(5000, app, card) === 1.5)
  assert.deepStrictEqual(M.between(app, card, 1), card)
  assert.ok(M.between(app, card, 9).w >= 1, "never inside out")
})

let failed = 0
for (const [name, fn] of tests) {
  try { fn(); console.log("ok - switcher model: " + name) } catch (e) { failed++; console.log("not ok - switcher model: " + name + "\n  " + (e.stack || e)) }
}
process.exit(failed ? 1 : 0)

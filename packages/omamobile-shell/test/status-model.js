// SPDX-License-Identifier: MIT
// Node tests for plugins/omamobile.bar/StatusModel.js: the mobile network
// and the call chip. Run by test/all.
"use strict"
const assert = require("assert")
const path = require("path")
const M = require(path.join(__dirname, "../plugins/omamobile.bar/StatusModel.js"))
const cp = (c) => String.fromCodePoint(c)

// The bar's lower edge is on a whole pixel, or a line of wallpaper shows.
assert.strictEqual(M.wholePixels(44, 2.4), 45)
assert.strictEqual(M.wholePixels(44, 2.4000000953674316), 45)
for (const scale of [1, 2, 2.5, 3.5]) assert.strictEqual(M.wholePixels(44, scale), 44)
assert.strictEqual(M.wholePixels(44, 2.625), 48)
for (const scale of [0, undefined, NaN, 2.0083]) assert.strictEqual(M.wholePixels(44, scale), 44)

assert.strictEqual(M.cellGlyph(null), "", "no watcher, no icon")
assert.strictEqual(M.cellGlyph(M.parseCell('{"modem":false,"state":"none"}')), "", "no modem, no icon")
const c = (o) => Object.assign({ modem: true, state: "registered", strength: -1, tech: "LTE", roaming: false }, o)
assert.strictEqual(M.cellGlyph(c({ state: "no-sim" })), cp(0xF0783))
assert.strictEqual(M.cellText(c({ state: "no-sim" })), "No SIM")
assert.strictEqual(M.cellText(c({ state: "locked" })), "SIM locked")
assert.strictEqual(M.cellGlyph(c({ state: "off" })), cp(0xF001D), "radio off is the airplane")
assert.strictEqual(M.cellGlyph(c({ state: "searching" })), cp(0xF08BF))
assert.strictEqual(M.cellText(c({ state: "searching" })), "")
assert.strictEqual(M.cellGlyph(c({})), cp(0xF08BF), "registered with no reading: empty bars, not off")
assert.strictEqual(M.cellGlyph(c({ strength: 90 })), cp(0xF08BE))
assert.strictEqual(M.cellText(c({})), "LTE")
assert.strictEqual(M.cellText(c({ roaming: true })), "LTE R")
assert.strictEqual(M.cellText(c({ tech: "", roaming: true })), "R")
assert.strictEqual(M.parseCell("nope"), null)
assert.strictEqual(M.cellGlyph(c({ state: "connected", strength: 90, data: false })), cp(0xF08BE), "mobile data off: the bars stay, calls still work")
assert.strictEqual(M.cellGlyph(c({ state: "connected", strength: 90, data: true })), cp(0xF08BE))
assert.strictEqual(M.cellGlyph(M.parseCell('{"modem":true,"state":"connected","strength":90,"tech":"LTE"}')), cp(0xF08BE), "a watcher without data: the bars")
assert.strictEqual(M.parseCell('{"modem":true,"state":"connected","data":false}').data, false)
assert.strictEqual(M.cellText(c({ state: "connected", data: false })), "", "and the network type goes")
assert.strictEqual(M.cellText(c({ state: "connected", data: false, roaming: true })), "R")
console.log("ok - status model: the mobile network's icon and words")

const now = 1760000000000
const line = (calls) => JSON.stringify({ agent: true, calls: calls })
assert.strictEqual(M.callChip(line([]), now), "")
assert.strictEqual(M.callChip(line([{ id: "a", state: "ringing-in" }]), now), "", "a ringing call has the card, not the chip")
assert.strictEqual(M.callChip(line([{ id: "a", state: "active", answeredMs: now - 83000 }]), now), "1:23")
assert.strictEqual(M.callChip(line([{ id: "a", state: "dialing" }]), now), "Calling")
assert.strictEqual(M.callChip(line([{ id: "a", state: "held" }]), now), "On hold")
assert.strictEqual(M.callChip(JSON.stringify({ agent: false, calls: [{ id: "a", state: "active", answeredMs: 1 }] }), now), "")
assert.strictEqual(M.callChip("bad", now), null, "a bad line keeps the chip as it was")
assert.strictEqual(M.elapsed(3725000), "1:02:05")
console.log("ok - status model: the call chip")

assert.strictEqual(M.stampOf("1760000000123-4.json"), 1760000000123)
assert.strictEqual(M.stampOf("notes.json"), 0)
assert.strictEqual(M.parseStamp(" 1760000000000\n"), 1760000000000)
assert.strictEqual(M.parseStamp("junk"), 0)
assert.strictEqual(M.parseStamp(undefined), 0)
const files = ["1000-1.json", "2000-2.json", "3000-3.json", "3000-3.json.tmp"]
assert.strictEqual(M.unreadCount(files, 0), 3, "nothing seen yet: every history file")
assert.strictEqual(M.unreadCount(files, "2000"), 1, "only what arrived after the newest one the shade showed")
assert.strictEqual(M.unreadCount(files, 3000), 0)
assert.strictEqual(M.unreadCount([], 0), 0)
// A swipe in the shade forgets one history file: the count follows the
// directory, one fewer if that one was unread, the same if it was seen.
assert.strictEqual(M.unreadCount(files.filter((f) => f !== "3000-3.json"), "2000"), 0, "the unread one forgotten")
assert.strictEqual(M.unreadCount(files.filter((f) => f !== "1000-1.json"), "2000"), 1, "a seen one forgotten")
console.log("ok - status model: unread notifications")

// Omarchy 4.5: history.json, a JSON array of rows with `ts` in seconds (as
// 4.5.0-3's Store.closedEntry writes them); the shade's mark is the newest
// ts it showed, in milliseconds.
const hist45 = JSON.stringify([{ key: "n3", ts: 3, closed_ts: 9, closed_reason: "dismissed" },
                               { key: "n2", ts: 2.0004, closed_ts: 8, closed_reason: "expired" },
                               { key: "n1", ts: 1, closed_ts: 7, closed_reason: "dismissed" }]) + "\n"
assert.strictEqual(M.unreadStored(hist45, 0), 3, "nothing seen yet: every history row")
assert.strictEqual(M.unreadStored(hist45, "2000"), 1, "only what arrived after the newest one the shade showed")
assert.strictEqual(M.unreadStored(hist45, 3000), 0)
assert.strictEqual(M.unreadStored(JSON.stringify([{ ts: 1.9996 }]), 2000), 0, "rounded as the shade rounds")
assert.strictEqual(M.unreadStored("", 0), 0, "the empty file the service creates")
assert.strictEqual(M.unreadStored("[]\n", 0), 0)
assert.strictEqual(M.unreadStored("{\"ts\": 5}", 0), 0, "not an array")
assert.strictEqual(M.unreadStored(JSON.stringify({ length: 1, 0: { ts: 5 } }), 0), 0, "not an array, even one that looks like it")
assert.strictEqual(M.unreadStored("[{\"ts\": 5", 0), 0, "torn")
assert.strictEqual(M.unreadStored(JSON.stringify([null, 4, { ts: "x" }, { ts: -1 }, {}, { ts: 5 }]), 0), 1)
assert.strictEqual(M.unreadStored(undefined, 0), 0)
console.log("ok - status model: unread notifications on Omarchy 4.5")
// shell.json bar.batteryStyle and bar.statusIcons.
assert.strictEqual(M.batteryStyle(undefined), "icon-percent", "no config: icon and number, as before")
assert.strictEqual(M.batteryStyle({}), "icon-percent")
assert.strictEqual(M.batteryStyle({ showBatteryPercent: false }), "icon", "the older switch still counts")
assert.strictEqual(M.batteryStyle({ showBatteryPercent: true }), "icon-percent")
for (const s of ["icon", "percent", "icon-percent", "horizontal", "horizontal-percent"])
  assert.strictEqual(M.batteryStyle({ batteryStyle: s, showBatteryPercent: false }), s, "the style wins over the older switch")
assert.strictEqual(M.batteryStyle({ batteryStyle: "round" }), "icon-percent", "an unknown style is the default")
assert.strictEqual(M.batteryStyle({ batteryStyle: 3, showBatteryPercent: false }), "icon")
assert.strictEqual(M.iconShown(undefined, "bluetooth"), true)
assert.strictEqual(M.iconShown({ statusIcons: { bluetooth: false } }, "bluetooth"), false)
assert.strictEqual(M.iconShown({ statusIcons: { bluetooth: false } }, "wifi"), true)
assert.strictEqual(M.iconShown({ statusIcons: { wifi: "no" } }, "wifi"), true, "only false hides")
assert.strictEqual(M.iconShown({ statusIcons: null }, "cell"), true)
// Every charging glyph differs from the plain one at the same level (it
// carries the bolt), so the icon styles show it without a side bolt.
for (let p = 0; p <= 100; p += 5)
  assert.notStrictEqual(M.batteryIcon(p, true, false), M.batteryIcon(p, false, false), "charging glyph at " + p)
assert.strictEqual(M.boltGlyph(), cp(0xF140B))
// bar.batteryPower: the watts beside the battery.
assert.strictEqual(M.batteryPowerShown(undefined), false, "off by default")
assert.strictEqual(M.batteryPowerShown({ batteryPower: "yes" }), false, "only true shows it")
assert.strictEqual(M.batteryPowerShown({ batteryPower: true }), true)
const uevent = o => Object.keys(o).map(k => "POWER_SUPPLY_" + k + "=" + o[k]).join("\n") + "\n"
const near = (a, b, why) => assert.ok(Math.abs(a - b) < 0.001, why + ": " + a)
near(M.batteryWatts(uevent({ STATUS: "Discharging", VOLTAGE_NOW: 3967030, CURRENT_NOW: -924315 })), -3.6668, "Qualcomm's gauge")
near(M.batteryWatts(uevent({ STATUS: "Discharging", VOLTAGE_NOW: 4000000, CURRENT_NOW: 500000 })), -2, "a driver without a sign")
near(M.batteryWatts(uevent({ STATUS: "Charging", VOLTAGE_NOW: 4000000, CURRENT_NOW: 1000000 })), 4, "charging")
near(M.batteryWatts(uevent({ STATUS: "Charging", VOLTAGE_NOW: 4000000, CURRENT_NOW: -100000 })), -0.4, "a charger too weak for the load")
near(M.batteryWatts(uevent({ STATUS: "Discharging", POWER_NOW: 6200000 })), -6.2, "a laptop's POWER_NOW")
assert.strictEqual(M.batteryWatts(uevent({ STATUS: "Discharging", VOLTAGE_NOW: 4000000 })), null, "no current, no watts")
assert.strictEqual(M.batteryWatts(uevent({ CURRENT_NOW: "", VOLTAGE_NOW: 4000000 })), null, "an empty reading")
assert.strictEqual(M.batteryWatts(undefined), null)
assert.deepStrictEqual(M.addWatts([-1, -2, -3], -4), [-2, -3, -4], "the last three")
assert.deepStrictEqual(M.addWatts([-1, -2], 5), [5], "plugged in: afresh")
assert.deepStrictEqual(M.addWatts([-1], null), [], "no reading: nothing shown")
assert.strictEqual(M.wattsText([]), "")
assert.strictEqual(M.wattsText([-3, -4, -4]), "3.7W")
assert.strictEqual(M.wattsText([4.5]), "+4.5W")
assert.strictEqual(M.wattsText([-9.96]), "10W", "never 10.0")
assert.strictEqual(M.wattsText([0]), "0.0W")
console.log("ok - status model: watts beside the battery")
assert.strictEqual(M.batteryLow(10, false), true)
assert.strictEqual(M.batteryLow(10, true), false, "charging is never the low colour")
assert.strictEqual(M.batteryLow(11, false), false)
assert.strictEqual(M.batteryLow(-1, false), false, "no reading is not low")
assert.deepStrictEqual(M.parseCutout('{"left": 56}'), { left: 56 })
assert.deepStrictEqual(M.parseCutout('{"left": 40, "right": 30}'), { left: 40, right: 30 })
assert.deepStrictEqual(M.parseCutout('{"left": "56", "right": -4}'), {}, "only positive numbers")
assert.deepStrictEqual(M.parseCutout("not json"), {})
assert.deepStrictEqual(M.parseCutout(""), {}, "no device file")
console.log("ok - status model: battery styles, icon switches, the bolt, cutout insets")

const WIFI = 1, WIRED = 2
const awareUnmanaged = { type: WIFI, connected: false, nmManaged: false, name: "aware_nmi0" }
const p2pManaged = { type: WIFI, connected: false, nmManaged: true, name: "p2p-dev-wlan0" }
const wlan0 = { type: WIFI, connected: false, nmManaged: true, name: "wlan0" }
const wiredConn = { type: WIRED, connected: true, name: "eth0" }
assert.strictEqual(M.findDevice([wiredConn, awareUnmanaged, p2pManaged, wlan0], WIFI), wlan0)
assert.strictEqual(M.findDevice([awareUnmanaged], WIFI), awareUnmanaged)
console.log("ok - status model: managed primary Wi-Fi selection")

assert.strictEqual(M.justPlugged(true, 5000, 0), false, "plugged in since before the start")
assert.strictEqual(M.justPlugged(false, 5000, 1000), false)
assert.strictEqual(M.justPlugged(true, 5000, 4500), false, "a charger agreeing on a voltage")
assert.strictEqual(M.justPlugged(true, 5000, 4000), true)
console.log("ok - status model: a cable plugged in")

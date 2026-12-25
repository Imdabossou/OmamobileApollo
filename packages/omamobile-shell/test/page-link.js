// SPDX-License-Identifier: MIT
// PageLink.js: pages show and hide, the launcher hears it, a swipe closes them.
const fs = require("fs"), assert = require("assert")
const src = fs.readFileSync(__dirname + "/../plugins/omamobile.launcher/PageLink.js", "utf8").replace(/^\.pragma library$/m, "")
const L = new Function(src + "; return { show, hide, closeAll, watch, unwatch }")()
const heard = [], me = {}
L.watch(me, open => heard.push(open))
const wifi = { opened: true, close() { this.opened = false } }
const net = { opened: true, dismissed: 0, dismiss() { this.dismissed++; this.opened = false }, close() { throw new Error("dismiss first") } }
assert.strictEqual(L.closeAll(), false)
L.show(wifi); L.show(wifi); L.show(net)
assert.strictEqual(L.closeAll(), true)
assert.ok(!wifi.opened && net.dismissed === 1)
assert.strictEqual(L.closeAll(), false, "still sliding away: nothing open")
L.hide(wifi); L.hide(wifi); L.hide(net)
assert.deepStrictEqual(heard, [false, true, true, true, false])
L.unwatch(me); L.show(wifi)
assert.strictEqual(heard.length, 5)

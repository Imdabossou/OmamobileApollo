// SPDX-License-Identifier: MIT
// SwipePause.js: a finger on its way up that slows down means recent apps.
const fs = require("fs"), assert = require("assert")
const src = fs.readFileSync(__dirname + "/../plugins/omamobile.launcher/SwipePause.js", "utf8").replace(/^\.pragma library$/m, "")
const P = new Function(src + "; return { trailed, slowing, offAgain, speed }")()
// speeds in px/ms, one touch every `step` ms; the index of the first touch that counts, or -1
function first(what, speeds, step) {
  let trail = [], y = 0, t = 1000
  for (let i = 0; i < speeds.length; i++) {
    t += step; y -= speeds[i] * step
    trail = P.trailed(trail, t, y)
    if (P[what](trail)) return i
  }
  return -1
}
const n = (v, k) => Array(k).fill(v)
for (const step of [4, 8, 16]) {
  assert.strictEqual(first("slowing", n(2, 40), step), -1, "a flick")
  assert.strictEqual(first("slowing", n(0.2, 40), step), -1, "slow all the way is no stop")
  const stop = first("slowing", [...n(1.2, 20), ...n(0.05, 20)], step)
  assert.ok(stop >= 20 && (stop - 19) * step <= 50, `a stop is seen within 50 ms: ${(stop - 19) * step} at ${step}`)
  assert.strictEqual(first("slowing", [...n(1.2, 20), ...n(0.9, 20)], step), -1, "a little slower")
  assert.strictEqual(first("slowing", [...n(-1, 20), ...n(-0.1, 20)], step), -1, "on its way down")
  assert.strictEqual(first("offAgain", n(0.5, 40), step), -1)
  assert.ok(first("offAgain", n(1.5, 40), step) >= 0)
}
let up = []
for (let i = 0; i < 20; i++) up = P.trailed(up, i * 8, -i * 16)
assert.ok(Math.abs(P.speed(up, 154) - 2) < 0.01, "the speed it lets go at")
assert.strictEqual(P.speed(up, 400), 0, "none after a rest")
assert.strictEqual(P.speed([], 0), 0)
assert.ok(P.trailed(Array.from({ length: 50 }, (_, i) => ({ t: i * 8, y: 0 })), 400, 0).length < 16, "the trail stays short")

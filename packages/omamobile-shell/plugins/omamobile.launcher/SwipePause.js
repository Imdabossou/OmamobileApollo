// SPDX-License-Identifier: MIT
.pragma library

// When a finger on its way up from the home pill means recent apps: as soon
// as it slows down, as in Android's gesture navigation, not only once it has
// come to rest (the launcher's timer sees to that one). Places are
// { t: ms, y: px }, y growing downwards; speeds are px/ms upwards.

var KEEP_MS = 110    // how far back the trail goes
var LATE_MS = 34     // "now": about four touches at 120 Hz
var SLOW = 0.285     // a hand that is about to stop
var AGAIN = 1.0      // off again after a pause: it wants to go home

function trailed(trail, t, y) {
  var kept = trail.filter(function(p) { return t - p.t <= KEEP_MS })
  kept.push({ t: t, y: y })
  return kept
}

function between(trail, from, to) {
  var last = trail[trail.length - 1], first = null, end = null
  for (var i = 0; i < trail.length; i++) {
    var age = last.t - trail[i].t
    if (age <= from && !first) first = trail[i]
    if (age >= to) end = trail[i]
  }
  return first && end && end.t - first.t >= 12 ? (first.y - end.y) / (end.t - first.t) : null
}

// As the finger lets go at t: nothing if it had come to rest.
function speed(trail, t) {
  if (trail.length < 2 || t - trail[trail.length - 1].t > 60) return 0
  return between(trail, KEEP_MS, 0) || 0
}

// It was on its way, and is now at less than half that speed, and slow.
function slowing(trail) {
  if (trail.length < 4) return false
  var now = between(trail, LATE_MS, 0), before = between(trail, KEEP_MS, LATE_MS)
  return now !== null && before !== null && before > 0 && now >= 0 && now < SLOW && now < before * 0.5
}

function offAgain(trail) {
  if (trail.length < 4) return false
  var now = between(trail, LATE_MS, 0)
  return now !== null && now > AGAIN
}

if (typeof module !== "undefined") module.exports = { trailed: trailed, slowing: slowing, offAgain: offAgain, speed: speed }

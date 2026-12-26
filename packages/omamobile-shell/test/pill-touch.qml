// SPDX-License-Identifier: MIT
// Touches on the home pill and its keyboard strip (test/pill-touch runs
// this). A finger, not a mouse: TapHandler and DragHandler share a touch
// differently from a mouse press.
import QtQuick
import QtTest
import Quickshell
import qs.Commons
import "launcher"

Item {
  id: top
  width: 412
  height: 300

  PillHarness { id: harness }

  TestCase {
    id: test
    name: "PillTouch"
    when: windowShown

    function find(item, name) {
      if (item.objectName === name) return item
      for (var i = 0; i < item.children.length; i++) {
        var hit = find(item.children[i], name)
        if (hit) return hit
      }
      return null
    }

    function init() {
      // Longer than the double-tap interval, so no test's taps count
      // towards the next one's.
      wait(600)
      Quickshell.executed = []
      harness.draws = []
      zones({ app: true })
    }

    // What the drawer was told, its moves as one.
    function draws() { return harness.draws.filter(function(w, i, all) { return w !== "move" || all[i - 1] !== "move" }).join(" ") }

    function calls(fragment) {
      return Quickshell.executed.filter(function(argv) { return argv.join(" ").indexOf(fragment) >= 0 }).length
    }

    function keyboardCalls(method) {
      return Quickshell.executed.filter(function(argv) {
        return argv.indexOf("omamobile.keyboard") >= 0 && argv.indexOf(method) >= 0
      }).length
    }

    function tap(item, x, y) {
      var t = touchEvent(item)
      t.press(0, item, x, y).commit()
      t.release(0, item, x, y).commit()
      wait(30)
    }

    function swipeUp(item, x, y) {
      var t = touchEvent(item)
      t.press(0, item, x, y).commit()
      for (var dy = 6; dy <= 72; dy += 6) {
        t.move(0, item, x, y - dy).commit()
        wait(5)
      }
      t.release(0, item, x, y - 72).commit()
      wait(30)
    }

    // Each case's bottom windows: what each reserves, in all what the app
    // above them loses (squeekboard reserves its own height on top), and
    // how many reserve at once.
    function zones(state) {
      harness.appOnScreen = !!state.app
      harness.opened = !!state.drawer
      harness.oskOpen = !!state.osk
      harness.fullscreenOnScreen = !!state.fullscreen
      harness.sessionLocked = !!state.locked
      harness.pageOpen = !!state.page
      return { dock: harness.dockZone, strip: harness.stripZone,
               total: harness.dockZone + harness.stripZone,
               reserving: (harness.dockZone > 0 ? 1 : 0) + (harness.stripZone > 0 ? 1 : 0) }
    }

    function voiceCalls(method) {
      return Quickshell.executed.filter(function(argv) {
        return argv.indexOf("omamobile.voice") >= 0 && argv.join(" ").indexOf(method) >= 0
      }).length
    }

    // A finger that stays still for ms, then lets go.
    function hold(item, x, y, ms) {
      var t = touchEvent(item)
      t.press(0, item, x, y).commit()
      wait(ms)
      t.release(0, item, x, y).commit()
      wait(30)
    }

    // The pill, as on Android: a tap does nothing, a double tap toggles the
    // keyboard, a hold opens the voice bar (with a tick), a swipe goes home.
    function ticks() {
      return Quickshell.executed.filter(function(argv) { return argv.join(" ").indexOf("fbcli -E button-pressed") >= 0 }).length
    }

    function test_holding_the_pill_opens_the_voice_bar_with_a_tick() {
      var strips = ["pillStrip", "keyboardStrip"]
      for (var i = 0; i < strips.length; i++) {
        Quickshell.executed = []
        var strip = find(harness, strips[i])
        var t = touchEvent(strip)
        t.press(0, strip, strip.width / 2, strip.height / 2).commit()
        wait(300)
        compare(voiceCalls("start"), 0, strips[i] + ": not before the hold takes")
        wait(400)
        compare(voiceCalls("start"), 1, strips[i] + ": " + JSON.stringify(Quickshell.executed))
        compare(ticks(), 1, strips[i] + ": a tick as it takes")
        t.release(0, strip, strip.width / 2, strip.height / 2).commit()
        wait(30)
        compare(keyboardCalls("Keyboard"), 0, strips[i] + ": a hold is no tap")
        compare(calls("hl.dsp.focus"), 0, strips[i] + ": nor a swipe")
        wait(600)
      }
    }

    function test_the_voice_call_goes_through_the_plugins_ipc() {
      var strip = find(harness, "pillStrip")
      hold(strip, strip.width / 2, strip.height / 2, 700)
      var call = Quickshell.executed.filter(function(argv) { return argv.indexOf("omamobile.voice") >= 0 })[0]
      compare(JSON.stringify(call), JSON.stringify(["qs", "ipc", "-p", "/stub/shell", "call", "shell", "call", "omamobile.voice", "start", ""]))
    }

    function test_a_swipe_after_the_hold_is_still_a_swipe() {
      var strip = find(harness, "pillStrip")
      var x = strip.width / 2, y = strip.height / 2
      var t = touchEvent(strip)
      t.press(0, strip, x, y).commit()
      wait(700)
      for (var dy = 6; dy <= 72; dy += 6) {
        t.move(0, strip, x, y - dy).commit()
        wait(5)
      }
      t.release(0, strip, x, y - 72).commit()
      wait(30)
      compare(voiceCalls("start"), 1, "the hold took: " + JSON.stringify(Quickshell.executed))
      compare(calls("hl.dsp.focus"), 1, "and the swipe still goes home")
    }

    function test_a_swipe_cancels_the_hold() {
      var strip = find(harness, "pillStrip")
      var x = strip.width / 2, y = strip.height / 2
      var t = touchEvent(strip)
      t.press(0, strip, x, y).commit()
      wait(100)
      for (var dy = 6; dy <= 72; dy += 6) {
        t.move(0, strip, x, y - dy).commit()
        wait(5)
      }
      wait(600)
      t.release(0, strip, x, y - 72).commit()
      wait(30)
      compare(voiceCalls("start"), 0, "moved past the threshold first: no voice, " + JSON.stringify(Quickshell.executed))
      compare(ticks(), 1, "only recent apps' own")
    }

    function test_a_tap_and_a_double_tap_never_open_voice() {
      var strip = find(harness, "pillStrip")
      tap(strip, strip.width / 2, strip.height / 2)
      tap(strip, strip.width / 2, strip.height / 2)
      wait(700)
      compare(voiceCalls("start"), 0, JSON.stringify(Quickshell.executed))
      compare(keyboardCalls("toggleKeyboard"), 1, "the double tap is the keyboard's")
    }

    function test_a_swipe_over_a_page_closes_it() {
      compare(zones({ page: true }).strip, harness.stripHeight, "over the home screen the page ends above the pill")
      compare(zones({ page: true, drawer: true }).strip, harness.stripHeight)
      var strip = find(harness, "pillStrip")
      zones({ page: true })
      harness.pagesClosed = 0
      swipeUp(strip, strip.width / 2, strip.height / 2)
      compare(harness.pagesClosed, 1)
      compare(calls("hl.dsp.focus"), 0, "the home screen is under it already")
      compare(calls("expand"), 0, "and the drawer stays closed")
      wait(600)
      zones({ page: true, app: true })
      swipeUp(strip, strip.width / 2, strip.height / 2)
      compare(harness.pagesClosed, 2)
      compare(calls("hl.dsp.focus"), 1, "over an app it goes home as well")
      zones({})
    }

    function swipeTo(item, dx, dy) {
      var x = item.width / 2, y = item.height / 2
      var t = touchEvent(item)
      t.press(0, item, x, y).commit()
      for (var i = 1; i <= 12; i++) { t.move(0, item, x + dx * i / 12, y + dy * i / 12).commit(); wait(5) }
      t.release(0, item, x + dx, y + dy).commit()
      wait(30)
    }

    function test_a_swipe_sideways_goes_to_the_next_app() {
      var strips = ["pillStrip", "keyboardStrip"]
      zones({ app: true })
      for (var i = 0; i < strips.length; i++) {
        var strip = find(harness, strips[i])
        Quickshell.executed = []
        swipeTo(strip, 90, -10)
        compare(calls("omamobile_switch_app(1)"), 1, strips[i] + ": " + JSON.stringify(Quickshell.executed))
        swipeTo(strip, -90, 5)
        compare(calls("omamobile_switch_app(-1)"), 1, strips[i])
        compare(calls("omamobile_follow_app()"), 2, "the app comes along, asked for once a swipe")
        compare(Quickshell.executed.length, 4, "and nothing else: no home, no keyboard, no voice")
        wait(400)
      }
      var pill = find(harness, "pillStrip")
      Quickshell.executed = []
      swipeTo(pill, 20, 0)
      compare(calls("omamobile_follow_app()"), 1, "a short one takes the app along")
      compare(Quickshell.executed.length, 1, "and asks for no switch")
      Quickshell.executed = []
      swipeTo(pill, 60, -72)
      compare(calls("hl.dsp.focus"), 1, "one that goes more up than sideways goes home")
      compare(calls("omamobile_switch_app"), 0)
      compare(calls("omamobile_follow_app"), 0)
      zones({})
    }

    function test_a_swipe_sideways_leaves_a_page_and_the_drawer_alone() {
      var strip = find(harness, "pillStrip")
      var states = [{ app: true, page: true }, { app: true, drawer: true, osk: true }, { osk: true }]
      for (var i = 0; i < states.length; i++) {
        zones(states[i])
        harness.pagesClosed = 0
        swipeTo(strip, 90, -30)
        compare(Quickshell.executed.length, 0, JSON.stringify(states[i]))
        compare(harness.pagesClosed, 0)
        wait(400)
      }
      zones({})
    }

    function test_a_swipe_sideways_on_the_dock_goes_back_to_the_last_app() {
      var dock = find(harness, "dock")
      zones({})
      swipeTo(dock, 90, -10)
      compare(calls("omamobile_switch_app(1)"), 1, JSON.stringify(Quickshell.executed))
      compare(calls("omamobile_follow_app()"), 1)
      compare(Quickshell.executed.length, 2, "no drawer, no recent apps")
    }

    function test_the_strip_is_just_the_pill() {
      var strips = ["pillStrip", "keyboardStrip"]
      for (var i = 0; i < strips.length; i++) {
        var strip = find(harness, strips[i])
        verify(!find(strip, "voiceKey") && !find(strip, "keyboardKey") && !find(strip, "hideKeyboard"), strips[i] + ": no buttons")
      }
    }

    // The dock's search pill on the home screen: a tap opens the drawer
    // (with the keyboard), a hold opens the voice bar, a swipe recent apps.
    function test_a_tap_on_the_search_pill_opens_the_drawer() {
      var dock = find(harness, "dock")
      tap(dock, dock.width / 2, dock.height / 2)
      wait(600)
      compare(calls("expand"), 1, JSON.stringify(Quickshell.executed))
      compare(voiceCalls("start"), 0, "a tap is no voice")
    }

    function test_holding_the_search_pill_opens_the_voice_bar() {
      var dock = find(harness, "dock")
      hold(dock, dock.width / 2, dock.height / 2, 700)
      compare(voiceCalls("start"), 1, JSON.stringify(Quickshell.executed))
      compare(ticks(), 1)
      compare(calls("expand"), 0, "a hold doesn't open the drawer")
    }

    // On the home screen the drawer comes up with the finger, from the pill
    // and from the search pill alike.
    function test_up_from_the_home_screen_brings_the_drawer() {
      zones({})
      var strips = ["pillStrip", "dock"]
      for (var i = 0; i < strips.length; i++) {
        harness.draws = []; Quickshell.executed = []
        var strip = find(harness, strips[i])
        swipeUp(strip, strip.width / 2, strip.height / 2)
        compare(draws(), "begin move end", strips[i])
        verify(harness.drawSpeed < -100, "upwards, at the finger's speed: " + harness.drawSpeed)
        compare(Quickshell.executed.length, 0, "and nothing else: " + JSON.stringify(Quickshell.executed))
        wait(600)
      }
    }

    function test_a_pause_on_the_home_screens_pill_opens_recent_apps() {
      zones({})
      var strips = ["pillStrip", "dock"]
      for (var i = 0; i < strips.length; i++) {
        harness.draws = []; Quickshell.executed = []
        var strip = find(harness, strips[i]), x = strip.width / 2, y = strip.height / 2
        var t = touchEvent(strip)
        t.press(0, strip, x, y).commit()
        for (var dy = 6; dy <= 72; dy += 6) { t.move(0, strip, x, y - dy).commit(); wait(5) }
        wait(400)
        t.release(0, strip, x, y - 72).commit()
        wait(30)
        var pill = strips[i] === "pillStrip"
        compare(draws(), pill ? "begin move cancel" : "begin move end", strips[i])
        compare(calls("omamobile.switcher"), pill ? 1 : 0, "the search pill's is the drawer's alone")
        compare(ticks(), pill ? 1 : 0)
        if (!pill) compare(harness.drawSpeed, 0, "at rest")
        wait(600)
      }
    }

    function test_sideways_on_the_home_screens_pill_goes_back_to_the_last_app() {
      zones({})
      var strip = find(harness, "pillStrip")
      swipeTo(strip, 90, -10)
      compare(calls("omamobile_follow_app()"), 1)
      compare(calls("omamobile_switch_app(1)"), 1, JSON.stringify(Quickshell.executed))
      compare(draws(), "", "no drawer")
    }

    function test_over_an_app_the_strip_reserves_its_height() {
      var z = zones({ app: true })
      compare(z.strip, harness.touch, JSON.stringify(z))
      verify(z.strip >= 44, "a whole touch target")
      compare(z.total, z.strip, "nothing else reserves: " + JSON.stringify(z))
    }

    function test_the_keyboard_never_changes_what_the_strip_reserves() {
      var before = zones({ app: true })
      var typing = zones({ app: true, osk: true })
      var after = zones({ app: true })
      compare(typing.total, before.total, "keyboard up: " + JSON.stringify(typing))
      compare(after.total, before.total, "keyboard down: " + JSON.stringify(after))
      verify(harness.keyboardStripShown === false)
      zones({ app: true, osk: true })
      verify(harness.keyboardStripShown, "the strip is the keyboard's while it is up")
    }

    function test_never_two_reserving_bottom_windows_at_once() {
      var keys = ["app", "drawer", "osk", "fullscreen", "locked"]
      for (var bits = 0; bits < 32; bits++) {
        var state = {}
        for (var k = 0; k < keys.length; k++) state[keys[k]] = (bits >> k) & 1
        var z = zones(state)
        verify(z.reserving <= 1, JSON.stringify(state) + " " + JSON.stringify(z))
      }
    }

    function test_an_app_opens_at_its_final_size() {
      // The strip's height is reserved before the app is there, and the
      // drawer, opening over home or an app, changes nothing either.
      var z = zones({})
      compare(z.strip, zones({ app: true }).strip, JSON.stringify(z))
      compare(z.dock, 0, "the dock reserves nothing")
      compare(zones({ drawer: true }).total, z.total, "with the drawer open")
      compare(zones({ app: true, drawer: true }).total, z.total, "the drawer over an app")
      zones({})
      verify(harness.stripShown, "the pill is on the home screen too")
      zones({ app: true, drawer: true })
      verify(harness.stripShown, "and under the drawer")
    }

    function test_the_keyboard_on_home_brings_the_strip() {
      // The keyboard covers the dock (and its swipe) on the home screen and
      // over the drawer's search, so the strip comes back above it there.
      compare(zones({ osk: true }).strip, harness.touch, "the keyboard on home")
      compare(zones({ drawer: true, osk: true }).strip, harness.touch, "the keyboard over the drawer")
      compare(zones({ osk: true }).reserving, 1, "the strip alone")
    }

    function test_a_fullscreen_window_keeps_the_whole_screen() {
      compare(zones({ app: true, fullscreen: true }).total, 0)
      compare(zones({ app: true, fullscreen: true, osk: true }).total, 0)
    }

    function test_nothing_reserves_under_the_locks_keyboard() {
      compare(zones({ app: true, osk: true, locked: true }).total, 0)
      compare(zones({ osk: true, locked: true }).total, 0)
    }

    function test_two_taps_at_the_strips_end_are_a_double_tap() {
      var strip = find(harness, "keyboardStrip")
      tap(strip, 20, strip.height / 2)
      tap(strip, 20, strip.height / 2)
      compare(keyboardCalls("toggleKeyboard"), 1, JSON.stringify(Quickshell.executed))
      compare(voiceCalls("o"), 0)
    }

    function test_single_tap_on_the_pill_does_nothing() {
      var strip = find(harness, "pillStrip")
      tap(strip, strip.width / 2, strip.height / 2)
      wait(500)
      compare(Quickshell.executed.length, 0, JSON.stringify(Quickshell.executed))
    }

    function test_double_tap_on_the_pill_toggles_the_keyboard() {
      var strip = find(harness, "pillStrip")
      tap(strip, strip.width / 2, strip.height / 2)
      tap(strip, strip.width / 2, strip.height / 2)
      compare(keyboardCalls("toggleKeyboard"), 1, JSON.stringify(Quickshell.executed))
      compare(calls("hl.dsp.focus"), 0, "a double tap doesn't go home")
      compare(calls("omamobile.switcher"), 0, "nor to recent apps")
    }

    function test_the_keyboard_call_goes_through_the_plugins_ipc() {
      var strip = find(harness, "pillStrip")
      tap(strip, strip.width / 2, strip.height / 2)
      tap(strip, strip.width / 2, strip.height / 2)
      compare(JSON.stringify(Quickshell.executed[0]),
              JSON.stringify(["qs", "ipc", "-p", "/stub/shell", "call", "shell", "call", "omamobile.keyboard", "toggleKeyboard", ""]))
    }

    function test_swipe_on_the_pill_still_goes_home() {
      var strip = find(harness, "pillStrip")
      swipeUp(strip, strip.width / 2, strip.height / 2)
      compare(calls("hl.dsp.focus"), 1, JSON.stringify(Quickshell.executed))
      compare(keyboardCalls("Keyboard"), 0, "a swipe is no tap")
    }

    function test_a_long_quick_swipe_goes_home_too() {
      var strip = find(harness, "pillStrip")
      var t = touchEvent(strip), x = strip.width / 2, y = strip.height / 2
      t.press(0, strip, x, y).commit()
      for (var dy = 12; dy <= 240; dy += 12) {
        t.move(0, strip, x, y - dy).commit()
        wait(5)
      }
      t.release(0, strip, x, y - 240).commit()
      wait(400)
      compare(calls("omamobile.switcher"), 0, "no recent apps without a hold")
      compare(calls("hl.dsp.focus"), 1, JSON.stringify(Quickshell.executed))
    }

    function test_a_swipe_that_stops_opens_recent_apps() {
      var strip = find(harness, "pillStrip")
      var t = touchEvent(strip), x = strip.width / 2, y = strip.height / 2
      t.press(0, strip, x, y).commit()
      for (var dy = 6; dy <= 72; dy += 6) {
        t.move(0, strip, x, y - dy).commit()
        wait(5)
      }
      // a resting finger trembles
      for (var i = 0; i < 12; i++) {
        t.move(0, strip, x, y - 72 - (i % 2) * 3).commit()
        wait(30)
      }
      compare(calls("omamobile.switcher"), 1, "while the finger is still down")
      t.release(0, strip, x, y - 72).commit()
      wait(30)
      compare(calls("hl.dsp.focus"), 0, "and letting go doesn't go home")
    }

    function test_double_tap_in_the_keyboard_strip_toggles_the_keyboard() {
      var strip = find(harness, "keyboardStrip")
      tap(strip, strip.width / 2, strip.height / 2)
      tap(strip, strip.width / 2, strip.height / 2)
      compare(keyboardCalls("toggleKeyboard"), 1, JSON.stringify(Quickshell.executed))
      compare(calls("hl.dsp.focus"), 0)
    }

    function test_swipe_in_the_keyboard_strip_on_home_opens_the_drawer() {
      zones({ osk: true })
      var strip = find(harness, "keyboardStrip")
      swipeUp(strip, 60, strip.height / 2)
      compare(calls("expand"), 1, JSON.stringify(Quickshell.executed))
      compare(keyboardCalls("hideKeyboard"), 1, "the keyboard goes")
      compare(calls("hl.dsp.focus"), 0, "not home: already there")
      zones({ app: true, osk: true })
    }

    function test_swipe_in_the_keyboard_strip_over_the_drawer_closes_it() {
      zones({ drawer: true, osk: true })
      var strip = find(harness, "keyboardStrip")
      swipeUp(strip, 60, strip.height / 2)
      compare(calls("dismiss"), 1, JSON.stringify(Quickshell.executed))
      compare(keyboardCalls("hideKeyboard"), 1, "the keyboard goes")
      compare(calls("omamobile.switcher"), 0, "no recent apps over the drawer")
      zones({ app: true, osk: true })
    }

    // The app comes up with the finger (recent apps' RecentsLink.js, written
    // down by the harness): dy ends the finger's way up, wait rests there.
    function lift(strip, dx, dy, rest) {
      harness.lifts = []
      Quickshell.executed = []
      var x = strip.width / 2, y = strip.height / 2
      var t = touchEvent(strip)
      t.press(0, strip, x, y).commit()
      for (var i = 1; i <= 12; i++) { t.move(0, strip, x, y - 6 * i).commit(); wait(5) }
      for (var j = 1; j <= 8; j++) { t.move(0, strip, x + dx * j / 8, y - 72 + (72 + dy) * j / 8).commit(); wait(5) }
      wait(rest)
      t.release(0, strip, x + dx, y + dy).commit()
      wait(30)
      return harness.lifts.filter(function(w, i, all) { return w !== "move" || all[i - 1] !== "move" }).join(" ")
    }

    function test_the_app_comes_up_with_the_finger() {
      zones({ app: true })
      harness.liftable = true
      var strip = find(harness, "pillStrip")
      compare(lift(strip, 0, -140, 0), "begin move home", "up and let go")
      compare(calls("hl.dsp.focus"), 1, "goes home")
      wait(400)
      compare(lift(strip, 0, 0, 0), "begin move back", "up and back down")
      compare(calls("hl.dsp.focus"), 0, "stays")
      wait(400)
      compare(calls("fbcli"), 0, "no tick without recent apps")
      compare(lift(strip, 0, -140, 400), "begin move recents", "up and held")
      compare(calls("omamobile.switcher"), 0, "the switcher opens itself")
      compare(calls("fbcli"), 1, "one tick")
      compare(calls("hl.dsp.focus"), 0)
      wait(400)
      compare(lift(strip, 150, -60, 0), "begin move home", "up, then sideways")
      compare(calls("omamobile_switch_app(1)"), 1, "the app before it")
      compare(calls("omamobile_follow_app"), 0, "one finger, one thing")
      wait(400)
      // Nothing to lift: as before.
      harness.liftable = false
      verify(lift(strip, 0, -140, 0).indexOf("move") < 0)
      compare(calls("hl.dsp.focus"), 1)
      harness.liftable = true
      wait(400)
      compare(lift(find(harness, "keyboardStrip"), 0, -140, 0), "begin-keys move home", "from under the keyboard, which comes along")
      harness.liftable = false
      zones({ app: true, page: true })
      wait(400)
      harness.liftable = true
      compare(lift(strip, 0, -140, 0), "", "nor with a page over the app")
      harness.liftable = false
      zones({ app: true })
    }

    // Slowing down is enough, and is only final once the finger lets go.
    function test_a_finger_that_slows_down_means_recent_apps() {
      zones({ app: true })
      harness.liftable = true
      var strip = find(harness, "pillStrip"), x = strip.width / 2, y = strip.height / 2
      function up(speeds) { // px every 10 ms
        harness.lifts = []
        Quickshell.executed = []
        var t = touchEvent(strip), at = y
        t.press(0, strip, x, at).commit()
        for (var i = 0; i < speeds.length; i++) { wait(9); at -= speeds[i]; t.move(0, strip, x, at).commit() }
        t.release(0, strip, x, at).commit()
        wait(30)
        return harness.lifts[harness.lifts.length - 1]
      }
      compare(up([12, 14, 14, 14, 14, 14, 14, 8, 2, 1, 1, 1, 1]), "recents", "slowed down, never stopped")
      compare(calls("fbcli"), 1)
      wait(600)
      compare(up([12, 14, 14, 14, 14, 14, 14, 8, 2, 1, 1, 1, 1, 16, 20, 24, 24, 24, 24]), "home", "and off again")
      compare(calls("fbcli"), 1, "one tick all the same")
      compare(calls("hl.dsp.focus"), 1)
      wait(600)
      compare(up([12, 14, 14, 14, 14, 14, 14, 14, 14]), "home", "a flick")
      compare(calls("fbcli"), 0)
      harness.liftable = false
    }

    function test_swipe_in_the_keyboard_strip_goes_home() {
      var strip = find(harness, "keyboardStrip")
      swipeUp(strip, 60, strip.height / 2)
      compare(calls("hl.dsp.focus"), 1, JSON.stringify(Quickshell.executed))
    }
  }
}

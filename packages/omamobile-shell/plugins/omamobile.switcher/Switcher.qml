// SPDX-License-Identifier: MIT
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Quickshell.Wayland
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Readable.js" as Readable
import "SwitcherModel.js" as SwitcherModel
import "RecentsLink.js" as RecentsLink

// Recent apps, after Android: every open window as a card with a live
// preview. Swipe sideways through them, tap one to switch to it, flick it up
// to close it. Home shows the home screen (an empty workspace) and leaves the
// apps open. Summoned by swiping up on the dock (omamobile.launcher).
//
// Swiping up on the pill over an app brings the app along: the row of cards
// is drawn so large that the app's own card covers the app, and shrinks to
// its place under the finger, its neighbours coming in beside it ("The lift").
//
// Every app has a screen (workspace) of its own (omamobile-launch). Hold a
// card for the two ways to change that: "Show with…" puts the app on another
// app's screen, where the two tile as Omarchy tiles them, and "Move to its
// own screen" gives it one back.
//
// On its side (TOUCH-PLAN 2.4: 1040x480) a card keeps the screen's shape,
// so its preview isn't stretched, and the bottom actions keep their row.
//
// A card is named as the app drawer names the app: its desktop entry's
// name, found by the window's class (SwitcherModel.js, which also knows
// Chromium's and Omarchy's web apps), else the window's title.
//
// Windows come from the Wayland foreign-toplevel list, which gives each one
// activate() and close(). Home and the hold actions need Hyprland: the
// actions find a window's Hyprland address and workspace through
// Quickshell.Hyprland and run omamobile-launch with them.
Item {
  id: root

  // Injected by the host.
  property var shell: null
  property var manifest: null

  readonly property string pluginId: (manifest && manifest.id) || "omamobile.switcher"

  property bool opened: false

  // The app used last first, the ones before it to its left, like Android's
  // recents, and like a sideways swipe on the pill (hypr/phone.lua).
  // The same array as long as it holds the same windows: a new one makes every
  // card anew, and one on its way out would be back with its live copy.
  property var windows: []
  onWindowsNowChanged: {
    var now = windowsNow
    if (now.length !== windows.length || now.some(function(w, i) { return w !== root.windows[i] })) windows = now
  }
  readonly property var windowsNow: SwitcherModel.byUse(asking === null ? ToplevelManager.toplevels.values
    // An app's question is a sheet here, not a card of its own.
    : ToplevelManager.toplevels.values.filter(function(w) { return root.openBefore.indexOf(w) >= 0 }), used, focusOf)

  // As they were focused, latest first. Not while the cards are on screen:
  // they would change places under the finger.
  property var used: []
  readonly property var focused: ToplevelManager.activeToplevel || null
  function noteUse() {
    if (!focused || overlay.visible || used[0] === focused) return
    var open = ToplevelManager.toplevels.values
    used = [focused].concat(used.filter(function(w) { return w !== root.focused && open.indexOf(w) >= 0 }))
  }
  onFocusedChanged: noteUse()

  function focusOf(toplevel) {
    var hypr = hyprlandFor(toplevel)
    var ipc = hypr ? hypr.lastIpcObject : null
    return ipc && ipc.focusHistoryID !== undefined ? Number(ipc.focusHistoryID) : -1
  }

  Component.onCompleted: { noteUse(); RecentsLink.publish(root) }
  Component.onDestruction: RecentsLink.withdraw(root)

  // Host lifecycle (`shell summon` / `shell hide`).
  function open(payloadJson) {
    liftGuard.stop()
    leaving = false
    closingAll = false
    opened = true
    confirmClear = false
    if (!lifting) { settle.stop(); shrink = 1; pullX = 0; appear.restart() }
    if (lifting && !settle.running) { lifting = false; shrink = 1; pullX = 0 }
    if (keysUnder !== null) keysWait.restart()
  }
  function close() {
    opened = false
    confirmClear = false
    closeActions()
    leaveQuestion()
  }

  function dismiss() {
    if (shell && typeof shell.hide === "function") shell.hide(pluginId)
    else close()
  }

  function switchTo(toplevel) {
    if (toplevel) toplevel.activate()
    // The card grows back into the app.
    var from = toplevel === windows[cards.currentIndex] && screenMates(toplevel).length === 0
      && Style.duration(180) > 0 ? rectOf(toplevel) : null
    if (from) {
      appRect = from
      leaving = true
      settleTo(0, 0)
    }
    dismiss()
  }

  // ---------------------------------------------------------------- the lift

  // A finger on the home pill has the app (omamobile.launcher, through
  // RecentsLink.js). shrink: 0 the current card covers the app, 1 it is in
  // its place, more: a little smaller still. leaving: the last of an
  // animation, once recent apps or the finger are gone.
  property bool lifting: false
  property bool leaving: false
  property bool lifted: false       // since the cards were last away
  property real shrink: 1
  property real pullX: 0
  property var appRect: ({ x: 0, y: 0, w: 1, h: 1 })
  // Nothing is drawn before the app's picture is there: the app itself shows.
  readonly property bool pictured: !!cards.currentItem && cards.currentItem.pictured === true
  readonly property var restRect: ({
    x: cards.x + (cards.width - cards.cardWidth) / 2, y: cards.y + cards.cardTop,
    w: Math.max(1, cards.cardWidth), h: Math.max(1, cards.height - cards.cardTop) })
  readonly property var nowRect: SwitcherModel.between(appRect, restRect, shrink)

  // The keyboard was up: the card is the app with the keyboard's picture under
  // it while the finger has it. Once recent apps are open the keyboard slides
  // out of the card, over the app at its full height (keysSlide 0 to 1).
  property var keysUnder: null       // the app it belongs to
  property real keysTop: 0           // where the app ended, on the screen
  property real fullHeight: 1        // of the app without the keyboard
  property real keysSlide: 0
  // Where the keyboard starts, as a part of the card.
  readonly property real keysShare: (keysTop - appRect.y) / Math.max(1, fullHeight)

  // Where an app is on the screen, from Hyprland; null when it doesn't say.
  function rectOf(toplevel) {
    var hypr = hyprlandFor(toplevel)
    var ipc = hypr ? hypr.lastIpcObject : null
    if (!ipc || !ipc.at || !ipc.size || !(ipc.size[0] > 0) || !(ipc.size[1] > 0)) return null
    return { x: ipc.at[0] - (overlay.screen ? overlay.screen.x || 0 : 0), y: ipc.at[1] - (overlay.screen ? overlay.screen.y || 0 : 0),
             w: ipc.size[0], h: ipc.size[1] }
  }

  // Not for apps that share a screen, nor with animations off.
  function liftBegin(strip) {
    if (opened || lifting || leaving || Style.duration(180) <= 0) return false
    var app = focused
    if (!app || windows[0] !== app || screenMates(app).length > 0) return false
    var at = rectOf(app)
    if (!at) return false
    settle.stop()
    closingAll = false
    var bottom = overlay.screen ? overlay.screen.height - strip : 0
    dropKeys()
    if (strip > 0 && bottom > at.y + at.h + 1) {
      keysTop = at.y + at.h
      fullHeight = bottom - at.y
      keysUnder = app
      at = { x: at.x, y: at.y, w: at.w, h: fullHeight }
    }
    appRect = at
    shrink = 0
    pullX = 0
    lifted = true
    lifting = true
    cards.centreOn(0)
    return true
  }

  function dropKeys() {
    keysWait.stop()
    keysOut.stop()
    keysUnder = null
    keysSlide = 0
  }
  function slideKeys() {
    keysWait.stop()
    if (opened && keysUnder !== null && keysSlide === 0 && !keysOut.running) keysOut.start()
  }
  NumberAnimation {
    id: keysOut
    target: root; property: "keysSlide"; to: 1
    duration: Style.duration(200); easing.type: Easing.InOutCubic
  }
  // An app that doesn't grow (its keyboard stayed) is not waited for longer.
  Timer { id: keysWait; interval: 500; onTriggered: root.slideKeys() }

  function liftMove(dx, dy) {
    if (!lifting || opened || settle.running) return
    shrink = SwitcherModel.shrinkFor(-dy, appRect, restRect)
    pullX = dx * 0.4
  }

  function liftEnd(how) {
    if (!lifting || opened) return
    if (how === "recents") {
      settleTo(1, 0)
      liftGuard.restart()
      // Straight away: through the CLI it takes a tenth of a second.
      if (shell && typeof shell.summon === "function") shell.summon(pluginId, "{}")
      else Quickshell.execDetached(["omarchy-shell", "shell", "summon", pluginId, "{}"])
      return
    }
    lifting = false
    if (!pictured) return
    leaving = true
    settleTo(how === "home" ? 1.9 : 0, 0)
  }

  function settleTo(size, x) {
    settle.stop()
    settleShrink.to = size
    settleX.to = x
    settle.start()
  }

  // Opened without a lift (from the dock), they fade in. Hyprland's own fade
  // for the layer is off (hypr/phone.lua): it made the lifted app see-through.
  property real shown: 1
  NumberAnimation { id: appear; target: root; property: "shown"; from: 0; to: 1; duration: Style.duration(140) }

  ParallelAnimation {
    id: settle
    NumberAnimation { id: settleShrink; target: root; property: "shrink"; duration: Style.duration(180); easing.type: Easing.OutCubic }
    NumberAnimation { id: settleX; target: root; property: "pullX"; duration: Style.duration(180); easing.type: Easing.OutCubic }
    onFinished: {
      root.leaving = false
      // Open, or closed again already; else the host is still to answer.
      if (root.opened || !liftGuard.running) root.lifting = false
    }
  }

  // The host was asked for recent apps and nothing came.
  Timer {
    id: liftGuard
    interval: 1500
    onTriggered: if (!root.opened) root.lifting = false
  }

  function goHome() {
    Quickshell.execDetached(["hyprctl", "dispatch", "hl.dsp.focus({ workspace = \"empty\" })"])
    // ...and the home screens (omamobile.home) back on their home page.
    Quickshell.execDetached(["qs", "ipc", "-p", Quickshell.shellDir, "call", "shell", "call", "omamobile.home", "goHome", ""])
    if (windows.length > 0 && Style.duration(180) > 0) {
      appRect = { x: 0, y: 0, w: overlay.width, h: overlay.height }
      leaving = true
      settleTo(1.9, 0)
    }
    dismiss()
  }

  // Clear all: ask every window to close (the Wayland foreign-toplevel
  // close, which Hyprland turns into the app's own close request), then go
  // back to whatever is left, as Android does. A window still open a couple
  // of seconds later gets the same request again through Hyprland, by its
  // address; an app that asks about unsaved work keeps asking.
  function closeAll() {
    confirmClear = false
    var list = ToplevelManager.toplevels.values.slice()
    var pending = []
    for (var i = 0; i < list.length; i++) pending.push({ toplevel: list[i], address: addressOf(list[i]) })
    console.log("omamobile-switcher: clear all, closing " + list.length + (list.length === 1 ? " window" : " windows"))
    // The cards' live copies stop now; the windows are asked a moment later
    // (see the card's ScreencopyView).
    closingAll = true
    clearAllPending = pending
    clearAllSend.restart()
  }

  property var clearAllPending: []
  property bool closingAll: false

  Timer {
    id: clearAllSend
    interval: 120
    onTriggered: {
      for (var i = 0; i < root.clearAllPending.length; i++) root.clearAllPending[i].toplevel.close()
      clearAllCheck.restart()
      // closingAll stays until the cards are next shown: no copy comes back
      // of a window on its way out.
      root.dismiss()
    }
  }

  Timer {
    id: clearAllCheck
    interval: 2000
    onTriggered: {
      var open = ToplevelManager.toplevels.values
      var left = root.clearAllPending.filter(function(item) { return open.indexOf(item.toplevel) >= 0 })
      root.clearAllPending = []
      if (left.length === 0) return
      console.log("omamobile-switcher: clear all, " + left.length + " still open, closing through Hyprland")
      for (var i = 0; i < left.length; i++) {
        if (left[i].address)
          Quickshell.execDetached(["hyprctl", "dispatch", "hl.dsp.window.close({ window = \"address:" + left[i].address + "\" })"])
      }
    }
  }

  // Clear all closes every app, unsaved work included, so it takes two taps:
  // the first turns it into "Close N apps?", which disarms after a few
  // seconds or when the switcher closes. Both taps must reach the button
  // alone: see the bottom actions' TapHandler.
  property bool confirmClear: false

  function clearAll() {
    if (!confirmClear) {
      confirmClear = true
      disarmClear.restart()
      return
    }
    closeAll()
  }

  Timer {
    id: disarmClear
    interval: 4000
    onTriggered: root.confirmClear = false
  }

  // ---------------------------------------------------------------- what an app asks

  // A card flicked up asks its app to close, and the app may answer with a
  // question ("Save changes?"). That used to be a window somewhere else, with
  // a card of its own. Now it is a sheet over the cards with the app's own
  // words and buttons (bin/omamobile-app-question reads and presses them), and
  // only an app that needs more than an answer, a file name say, is gone to.
  property var asking: null          // the window asked to close
  property var askNext: []           // and the ones flicked up meanwhile
  property var openBefore: []        // the windows there were by then
  property var question: null        // { text, detail, buttons }
  property bool answered: false
  property var seen: []              // the app's windows when it was answered
  readonly property bool askingOpen: asking !== null && ToplevelManager.toplevels.values.indexOf(asking) >= 0
  readonly property var newcomers: asking === null ? []
    : ToplevelManager.toplevels.values.filter(function(w) { return root.openBefore.indexOf(w) < 0 })

  function askToClose(toplevel) {
    if (asking === null) openBefore = ToplevelManager.toplevels.values.slice()
    askNext = askNext.concat([toplevel])
    toplevel.close()
    if (asking === null) nextQuestion()
  }
  // Most windows are gone by then, and nothing has to be asked.
  Timer { id: askSoon; interval: 250; onTriggered: root.startAsking() }
  Timer { id: askEnd; interval: 3000; onTriggered: root.nextQuestion() }

  function nextQuestion() {
    askSoon.stop()
    askEnd.stop()
    follow.stop()
    questioner.running = false
    question = null
    answered = false
    var open = ToplevelManager.toplevels.values
    var left = askNext.filter(function(w) { return open.indexOf(w) >= 0 })
    askNext = left.slice(1)
    asking = left.length > 0 ? left[0] : null
    if (asking !== null) {
      Hyprland.refreshToplevels()
      askSoon.restart()
    }
  }
  onAskingOpenChanged: if (asking !== null && !askingOpen) Qt.callLater(root.nextQuestion)

  function startAsking() {
    var hypr = hyprlandFor(asking)
    var pid = hypr && hypr.lastIpcObject ? Number(hypr.lastIpcObject.pid) : 0
    if (!(pid > 0)) { nextQuestion(); return }
    questioner.command = ["omamobile-app-question", String(pid)]
    questioner.running = true
  }

  Process {
    id: questioner
    stdinEnabled: true
    stdout: SplitParser { onRead: function(line) { root.told(line) } }
  }

  function told(line) {
    var said = ({})
    try { said = JSON.parse(line) } catch (e) { said = ({}) }
    if (!askingOpen) return
    if (answered) {
      if (said.pressed === false) goToQuestion()
      return
    }
    if (said.buttons && said.buttons.length > 0) {
      console.log("omamobile-switcher: the app asks before it closes, " + said.buttons.length + " answers")
      question = said
    } else if (newcomers.length > 0) goToQuestion()
    else nextQuestion()
  }

  // The card's copy stops first, as before any close.
  property int answer: -1
  function answerQuestion(index) {
    if (question === null) return
    answer = index
    answered = true
    seen = newcomers.slice()
    question = null
    answerSend.restart()
    askEnd.restart()
  }
  Timer { id: answerSend; interval: 120; onTriggered: questioner.write(root.answer + "\n") }

  // The answer brought another window: where to save, most likely.
  onNewcomersChanged: if (answered && fresh() !== null) follow.restart()
  function fresh() {
    var more = newcomers.filter(function(w) { return root.seen.indexOf(w) < 0 })
    return more.length > 0 ? more[more.length - 1] : null
  }
  Timer { id: follow; interval: 250; onTriggered: if (root.fresh() !== null) root.goToQuestion() }

  // To the app, with its question on the same screen as the app.
  function goToQuestion() {
    var app = asking
    var its = fresh() || newcomers[newcomers.length - 1] || null
    asking = null
    askNext = []
    nextQuestion()
    var workspace = workspaceOf(app)
    var address = its ? addressOf(its).replace(/^0x/, "") : ""
    if (address && workspace !== null && workspace !== undefined) {
      Quickshell.execDetached(["sh", "-c", 'hyprctl dispatch "$1"; hyprctl dispatch "$2"', "sh",
        'hl.dsp.window.move({ window = "address:0x' + address + '", workspace = "' + workspace + '" })',
        'hl.dsp.focus({ window = "address:0x' + address + '" })'])
      dismiss()
    } else switchTo(its || app)
  }

  // Left without an answer: the app stays, and its question goes, as with the
  // question's own close button. One drawn inside the app's window stays there.
  function leaveQuestion() {
    if (asking === null) return
    var open = question !== null ? newcomers.slice() : []
    asking = null
    askNext = []
    nextQuestion()
    for (var i = 0; i < open.length; i++) open[i].close()
  }

  // ---------------------------------------------------------------- hold actions

  // The window whose actions are open, and which page: "menu" or "pick"
  // (the apps it can share a screen with).
  property var actionTarget: null
  property string actionPage: "menu"
  readonly property bool actionsOpen: actionTarget !== null && windows.indexOf(actionTarget) >= 0

  // Hyprland's view of a Wayland toplevel: its address and workspace. By the
  // toplevel mapping when Hyprland offers it, else by class and title.
  function hyprlandFor(toplevel) {
    if (!toplevel) return null
    var list = Hyprland.toplevels.values
    var fallback = null
    for (var i = 0; i < list.length; i++) {
      const candidate = list[i]
      if (candidate.wayland === toplevel) return candidate
      const ipc = candidate.lastIpcObject || ({})
      if (!fallback && candidate.title === toplevel.title && ipc["class"] === toplevel.appId) fallback = candidate
    }
    return fallback
  }

  function addressOf(toplevel) {
    var hypr = hyprlandFor(toplevel)
    return hypr && hypr.address ? String(hypr.address) : ""
  }

  function workspaceOf(toplevel) {
    var hypr = hyprlandFor(toplevel)
    return hypr && hypr.workspace ? hypr.workspace.id : null
  }

  // Other open windows on the same screen.
  function screenMates(toplevel) {
    var ws = workspaceOf(toplevel)
    if (ws === null || ws === undefined) return []
    return windows.filter(function(other) { return other !== toplevel && workspaceOf(other) === ws })
  }

  // Windows on other screens, which this one can join.
  function partners(toplevel) {
    var ws = workspaceOf(toplevel)
    return windows.filter(function(other) {
      return other !== toplevel && (ws === null || ws === undefined || workspaceOf(other) !== ws)
    })
  }

  function openActions(toplevel) {
    if (!toplevel) return
    Hyprland.refreshToplevels()
    actionPage = "menu"
    actionTarget = toplevel
  }

  function closeActions() {
    actionTarget = null
    actionPage = "menu"
  }

  // This window onto other's screen: omamobile-launch moves it there by
  // address and tiles the two.
  function showWith(toplevel, other) {
    var a = addressOf(toplevel)
    var b = addressOf(other)
    if (a && b) Quickshell.execDetached(["omamobile-launch", "show-with", a, b])
    closeActions()
    dismiss()
  }

  function moveToOwnScreen(toplevel) {
    var a = addressOf(toplevel)
    if (a) Quickshell.execDetached(["omamobile-launch", "own-screen", a])
    closeActions()
    dismiss()
  }

  // The app's name: its desktop entry's, else the window's title, else its
  // class. Re-evaluated when the desktop entries change.
  function appName(toplevel) {
    if (!toplevel) return ""
    return SwitcherModel.appName(toplevel.appId, toplevel.title, DesktopEntries.applications.values || [])
  }

  function windowLabel(toplevel) {
    return appName(toplevel)
  }

  readonly property color foreground: Commons.Color.menu.text
  readonly property int touch: Math.max(44, Style.space(44))

  PanelWindow {
    id: overlay

    visible: root.opened || root.lifting || root.leaving
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.namespace: "omamobile-switcher"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: root.opened ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None

    onVisibleChanged: {
      if (visible) { if (!root.lifting) cards.centreOn(0); return }
      root.lifted = false
      root.dropKeys()
      root.shrink = 1
      root.pullX = 0
      root.noteUse()
    }

    // Behind the cards: the whole screen, and during the lift only the app's
    // place, so the bar and the pill's strip stay until recent apps open. It
    // hides the app, whose card is in the finger's hand.
    Rectangle {
      id: backdrop
      objectName: "backdrop"
      property real cover: root.opened ? 1 : 0
      Behavior on cover { enabled: root.lifted || root.leaving; NumberAnimation { duration: Style.duration(180); easing.type: Easing.OutCubic } }
      readonly property var at: SwitcherModel.between(root.appRect, { x: 0, y: 0, w: overlay.width, h: overlay.height },
                                                      root.lifted || root.leaving ? cover : 1)
      x: at.x
      y: at.y
      width: at.w
      height: at.h
      color: Commons.Color.menu.background
      opacity: root.lifting && !root.pictured ? 0
        : root.leaving && !root.opened ? Math.max(0, root.shrink > 1 ? 1 - (root.shrink - 1) / 0.9 : 1)
        : root.lifted ? 1 : 0.94 * root.shown
    }

    // Tapping empty space goes back to whatever was on screen.
    MouseArea {
      anchors.fill: parent
      enabled: root.opened
      onClicked: root.dismiss()
    }

    Item {
      anchors.fill: parent
      focus: root.opened
      Keys.onEscapePressed: {
        // One level: "Show with…" back to the window's menu, as its Back row.
        if (root.question !== null) root.leaveQuestion()
        else if (root.actionsOpen && root.actionPage === "pick") root.actionPage = "menu"
        else if (root.actionsOpen) root.closeActions()
        else root.dismiss()
      }
    }

    Text {
      anchors.centerIn: parent
      visible: root.windows.length === 0
      textFormat: Text.PlainText
      text: "No recent apps"
      color: Qt.darker(root.foreground, 1.4)
      font.family: Style.font.family
      font.pixelSize: Style.font.subtitle
    }

    ListView {
      id: cards

      anchors.left: parent.left
      anchors.right: parent.right
      anchors.verticalCenter: parent.verticalCenter
      anchors.verticalCenterOffset: -Style.space(24)
      height: Math.round(parent.height * 0.68)

      orientation: ListView.Horizontal
      layoutDirection: Qt.RightToLeft
      interactive: root.opened
      spacing: Style.space(18)

      // The lift: the whole row, scaled and moved so that the current card is
      // where nowRect says.
      readonly property real cardTop: currentItem ? currentItem.cardTop : 0
      opacity: root.lifting && !root.pictured ? 0
        : root.leaving && root.shrink > 1 ? Math.max(0, 1 - (root.shrink - 1) / 0.9) : root.shown
      transform: [
        Scale {
          origin.x: root.restRect.x - cards.x
          origin.y: root.restRect.y - cards.y
          xScale: root.nowRect.w / root.restRect.w
          yScale: root.nowRect.h / root.restRect.h
        },
        Translate {
          x: root.nowRect.x - root.restRect.x + root.pullX
          y: root.nowRect.y - root.restRect.y
        }
      ]
      snapMode: ListView.SnapToItem
      highlightRangeMode: ListView.StrictlyEnforceRange
      preferredHighlightBegin: (width - cardWidth) / 2
      preferredHighlightEnd: (width + cardWidth) / 2
      boundsBehavior: Flickable.StopAtBounds
      highlightMoveDuration: 180
      model: root.windows

      // A card is always centred, its neighbours peeking in at the sides: a
      // swipe ends on the nearest card (SnapToItem in the strictly enforced
      // centre range), and the newest card is centred when recent apps open.
      // Centring runs again once the window has its size (a layer surface is
      // sized after it is shown, and a range worked out from width 0 left
      // the first card cut off at the left edge) and when the window list
      // changes under the view.
      function centreOn(index) {
        if (count === 0) return
        var i = Math.max(0, Math.min(count - 1, index))
        currentIndex = i
        positionViewAtIndex(i, ListView.Center)
        keep()
      }

      // The card the user is on, by its window and by its place.
      // root.windows is a new array whenever a window opens or closes, and a
      // new model puts currentIndex back to 0: closing a card jumped back to
      // the newest one. Come back to the same window, or, when that window
      // is the one that closed, to the card that took its place.
      property var keptWindow: null
      property int keptIndex: 0
      function keep() {
        keptIndex = currentIndex
        keptWindow = root.windows[currentIndex] || null
      }
      function restore() {
        var i = keptWindow ? root.windows.indexOf(keptWindow) : -1
        centreOn(i >= 0 ? i : keptIndex)
      }
      onMovementEnded: keep()
      onWidthChanged: Qt.callLater(cards.restore)
      onCountChanged: Qt.callLater(cards.restore)
      onModelChanged: Qt.callLater(cards.restore)

      // 72% of the width upright; on its side, no wider than the screen's
      // shape gives the card's height (the title sits above the card).
      readonly property real previewAspect: overlay.height > 0 ? overlay.width / overlay.height : 1
      readonly property int cardWidth: overlay.width > overlay.height
        ? Math.round(Math.min(width * 0.72, (height - Style.font.body * 1.4 - Style.space(8)) * previewAspect))
        : Math.round(width * 0.72)

      delegate: Item {
        id: slot
        required property var modelData
        required property int index

        width: cards.cardWidth
        height: cards.height
        readonly property real cardTop: title.height + Style.space(8)
        readonly property bool withKeys: root.keysUnder !== null && root.keysUnder === modelData
        readonly property bool pictured: copy.hasContent && (!withKeys || keysCopy.hasContent)
        // How much of the card the app's own picture takes.
        readonly property real share: !withKeys ? 1
          : copy.sourceSize.width > 0 ? Math.min(1, copy.sourceSize.height / copy.sourceSize.width * root.appRect.w / root.fullHeight)
          : root.keysShare
        // The app has its full height back: the keyboard can go.
        readonly property bool grown: withKeys && root.opened && copy.sourceSize.width > 0 && share > 0.99
        onGrownChanged: if (grown) root.slideKeys()

        // The app's name, one line, centred over the card.
        Text {
          id: title
          objectName: "cardTitle"
          anchors.left: card.left
          anchors.right: card.right
          anchors.bottom: card.top
          anchors.bottomMargin: Style.space(8)
          opacity: card.opacity * Math.max(0, Math.min(1, root.shrink * 2 - 1))
          textFormat: Text.PlainText
          text: root.appName(slot.modelData)
          horizontalAlignment: Text.AlignHCenter
          maximumLineCount: 1
          wrapMode: Text.NoWrap
          elide: Text.ElideRight
          color: root.foreground
          font.family: Style.font.family
          font.pixelSize: Style.font.body
        }

        Rectangle {
          id: card

          width: parent.width
          height: parent.height - title.height - Style.space(8)
          y: title.height + Style.space(8) + drag.lift
          radius: Style.cornerRadius
          clip: true
          color: Commons.Color.background
          border.width: root.lifting || root.leaving ? 0 : 2
          border.color: Qt.rgba(root.foreground.r, root.foreground.g, root.foreground.b, 0.25)
          opacity: 1 - Math.min(0.8, Math.abs(drag.lift) / height)

          // The last picture stays, at its own height, until the next one is
          // there: this stops following the copy the moment it is lost.
          ShaderEffectSource {
            id: kept
            objectName: "keptPicture"
            x: copy.x
            y: copy.y
            width: copy.width
            sourceItem: copy
            live: copy.hasContent
          }

          ScreencopyView {
            id: copy
            objectName: "appPicture"
            x: card.border.width
            y: card.border.width
            width: parent.width - 2 * card.border.width
            height: (parent.height - 2 * card.border.width) * slot.share
            // The lifted app's picture first, alone: all of them at once made
            // it wait.
            // No live copy of a window that is about to be closed: with the copy
            // still running, the compositor ended it with the window and the
            // shell's next request was a protocol error, which took the whole
            // shell down (it restarted, home screen and all).
            captureSource: overlay.visible && !root.closingAll && !card.closing && !again
              && (!root.lifting || root.opened || root.pictured || slot.ListView.isCurrentItem) ? slot.modelData : null
            live: true

            // The compositor ends a copy when its window changes size between
            // two frames, as every app does when the keyboard goes, and
            // Quickshell doesn't start it again: the card stayed empty. So ask
            // again, soon for a picture that was lost, later for one that has
            // yet to come (asking again would only put it off).
            // Asking again is not a new start: a picture still lost after the
            // first time is asked for again soon, less often each time, and
            // not only after 600 ms (both cards stayed empty for that long).
            property bool lost: false
            property bool again: false
            property bool asking: false
            property int asked: 0
            onHasContentChanged: {
              if (!hasContent) { lost = true; return }
              asked = 0
              kept.height = height
              if (!card.closing) still.source = ""
            }
            onHeightChanged: if (hasContent) kept.height = height
            onCaptureSourceChanged: if (!asking) { lost = false; asked = 0 }
            Timer {
              interval: copy.lost ? 50 << Math.min(3, copy.asked) : 600
              repeat: true
              running: copy.captureSource !== null && !copy.hasContent
              onTriggered: {
                copy.asked++
                copy.asking = true
                copy.again = true
                copy.again = false
                copy.asking = false
              }
            }
          }

          Image {
            id: still
            anchors.fill: copy
            visible: card.closing || !copy.hasContent
          }

          // The keyboard, cut out of one picture of the screen, taken while
          // nothing is drawn here yet.
          Item {
            objectName: "keysPicture"
            visible: slot.withKeys && root.keysSlide < 1
            clip: true
            readonly property real inner: parent.height - 2 * card.border.width
            x: copy.x
            y: copy.y + inner * root.keysShare + height * root.keysSlide
            width: copy.width
            height: inner * (1 - root.keysShare)
            readonly property real scaleX: copy.width / Math.max(1, root.appRect.w)
            readonly property real scaleY: (parent.height - 2 * card.border.width) / Math.max(1, root.fullHeight)

            ScreencopyView {
              id: keysCopy
              x: -root.appRect.x * parent.scaleX
              y: -root.keysTop * parent.scaleY
              width: overlay.width * parent.scaleX
              height: overlay.height * parent.scaleY
              captureSource: slot.withKeys && overlay.visible ? overlay.screen : null
              live: false
            }
          }

          // Tap to switch; hold for "Show with…" and "Move to its own screen".
          TapHandler {
            onTapped: root.switchTo(slot.modelData)
            onLongPressed: root.openActions(slot.modelData)
          }

          // Up to close, as on Android: a quarter of the card at any speed, or
          // a quick flick however short (SwitcherModel.closes). Anything else
          // springs back.
          DragHandler {
            id: drag
            target: null
            xAxis.enabled: false
            property real lift: 0
            // The finger's last places, for its speed as it lets go.
            property var trail: []
            onActiveTranslationChanged: {
              lift = Math.min(0, activeTranslation.y)
              trail = SwitcherModel.trailed(trail, Date.now(), activeTranslation.y)
            }
            onActiveChanged: {
              if (active) { trail = []; return }
              var speed = SwitcherModel.speed(trail, Date.now())
              var closes = SwitcherModel.closes(lift, speed, card.height)
              console.log("omamobile-switcher: card up", Math.round(-lift), "of", Math.round(card.height), "at", Math.round(-speed), "px/s", closes ? "closes" : "stays")
              if (closes) {
                closeOut.start()
              } else {
                springBack.start()
              }
            }
          }

          NumberAnimation {
            id: springBack
            target: drag; property: "lift"; to: 0
            duration: Style.duration(160); easing.type: Easing.OutCubic
          }

          // The card's copy stops first and the window is asked to close after
          // the card has flown off, 160 ms later. A window that stays comes
          // back with its copy: at once when the app asks something, which is
          // then shown over it.
          property bool closing: false
          SequentialAnimation {
            id: closeOut
            ScriptAction { script: card.closing = true }
            NumberAnimation { target: drag; property: "lift"; to: -card.height * 1.2; duration: Style.duration(160); easing.type: Easing.InCubic }
            ScriptAction { script: { stillThere.restart(); root.askToClose(slot.modelData) } }
          }
          Timer {
            id: stillThere
            interval: 1500
            onTriggered: card.comeBack()
          }
          function comeBack() {
            stillThere.stop()
            closing = false
            if (drag.lift !== 0) springBack.restart()
          }
          readonly property bool asks: root.question !== null && root.asking === slot.modelData
          onAsksChanged: {
            if (asks) comeBack()
            else if (root.answered && root.asking === slot.modelData) {
              // Its last picture stays while the app makes up its mind.
              if (!copy.grabToImage(function(shot) { still.source = shot.url; card.closing = true })) closing = true
              stillThere.restart()
            }
          }
        }
      }
    }

    // Bottom actions: clear everything (urgent colour, two taps), or go
    // home. Set well apart, so a near miss on Home doesn't arm Clear all.
    //
    // The band they sit in is the switcher's own: it swallows touches, so a
    // tap on or between the buttons never reaches the tap-to-dismiss area
    // underneath. That area is a MouseArea filling the window, and a touch
    // tap reached it as well as the button's TapHandler (a DragThreshold
    // TapHandler only grabs passively, so the press went on down; with a
    // mouse it doesn't). The MouseArea fired first: dismiss() closed the
    // switcher and disarmed Clear all, and the TapHandler then armed it
    // again instead of closing anything. Hyprland saw the switcher close and
    // the app take the focus back, and no window close.
    Item {
      id: actionBand
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.bottom: parent.bottom
      height: actionRow.height + Style.space(28) * 2
      z: 1
      visible: root.opened

      MouseArea { anchors.fill: parent }
    }

    Row {
      id: actionRow
      z: 2
      opacity: root.opened ? root.shown : 0
      visible: root.opened
      Behavior on opacity { enabled: root.lifted; NumberAnimation { duration: Style.duration(180) } }
      anchors.horizontalCenter: parent.horizontalCenter
      anchors.bottom: parent.bottom
      anchors.bottomMargin: Style.space(28)
      spacing: Style.space(40)

      Repeater {
        // A fixed model: one that read root.windows rebuilt both buttons
        // whenever a window opened or closed, under a finger too.
        model: [
          { label: "Clear all", action: "clear" },
          { label: "Home", action: "home" }
        ]

        delegate: BorderSurface {
          id: bottomButton
          required property var modelData
          readonly property bool danger: modelData.action === "clear"
          readonly property bool armed: danger && root.confirmClear
          // Opaque over the cards, so the pressed fill is tinted onto it.
          readonly property color base: armed ? Commons.Color.urgent
            : danger ? Qt.tint(Commons.Color.background, Util.alpha(Commons.Color.urgent, 0.18))
            : Commons.Color.background
          visible: !danger || root.windows.length > 0
          width: Math.max(root.touch * 2.6, label.implicitWidth + Style.space(32))
          height: root.touch
          radius: Style.cornerRadius
          color: tap.pressed ? Qt.tint(base, Style.pressedFillFor(root.foreground, Commons.Color.accent)) : base

          Text {
            id: label
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: !bottomButton.armed ? bottomButton.modelData.label
              : root.windows.length === 1 ? "Close 1 app?" : "Close " + root.windows.length + " apps?"
            color: bottomButton.armed ? Commons.Color.background
              : bottomButton.danger ? Commons.Color.urgent : root.foreground
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            font.bold: bottomButton.armed
          }

          // Exclusive: the press stops here, so nothing under the button
          // sees the tap (a release off the button is no tap).
          TapHandler {
            id: tap
            gesturePolicy: TapHandler.ReleaseWithinBounds
            onTapped: bottomButton.modelData.action === "home" ? root.goHome() : root.clearAll()
          }
        }
      }
    }

    // Hold actions: a sheet over the cards. Tapping outside it closes it.
    Item {
      id: actionLayer
      anchors.fill: parent
      visible: root.actionsOpen
      z: 3

      Rectangle {
        anchors.fill: parent
        color: Commons.Color.menu.background
        opacity: 0.6
      }

      MouseArea {
        anchors.fill: parent
        onClicked: root.closeActions()
      }

      BorderSurface {
        id: actionCard
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Style.space(16)
        anchors.bottomMargin: Style.space(28)
        height: actionColumn.implicitHeight + Style.space(24)
        radius: Style.cornerRadius
        color: Commons.Color.background

        // Swallows taps between the rows, so they don't close the sheet.
        MouseArea { anchors.fill: parent }

        Column {
          id: actionColumn
          anchors.left: parent.left
          anchors.right: parent.right
          anchors.top: parent.top
          anchors.margins: Style.space(12)
          spacing: Style.space(6)

          Text {
            width: parent.width
            textFormat: Text.PlainText
            text: root.actionPage === "pick" ? "Show with…" : root.windowLabel(root.actionTarget)
            elide: Text.ElideRight
            color: Qt.darker(root.foreground, 1.3)
            font.family: Style.font.family
            font.pixelSize: Style.font.body
            bottomPadding: Style.space(6)
          }

          // The menu.
          SheetRow {
            visible: root.actionPage === "menu"
            enabled: root.actionsOpen && root.partners(root.actionTarget).length > 0
            text: "Show with…"
            hint: enabled ? "Share the screen with another open app" : "No other app is open"
            onActivated: root.actionPage = "pick"
          }

          SheetRow {
            visible: root.actionPage === "menu" && root.actionsOpen && root.screenMates(root.actionTarget).length > 0
            text: "Move to its own screen"
            hint: "Stop sharing the screen"
            onActivated: root.moveToOwnScreen(root.actionTarget)
          }

          // The apps to share a screen with.
          Repeater {
            model: root.actionPage === "pick" && root.actionsOpen ? root.partners(root.actionTarget) : []

            delegate: SheetRow {
              required property var modelData
              text: root.appName(modelData)
              hint: modelData.title || ""
              onActivated: root.showWith(root.actionTarget, modelData)
            }
          }

          SheetRow {
            text: root.actionPage === "pick" ? "Back" : "Cancel"
            onActivated: {
              if (root.actionPage === "pick") root.actionPage = "menu"
              else root.closeActions()
            }
          }
        }
      }
    }

    // What an app asks before it closes, with the app's own buttons. Tapping
    // outside it leaves the app open.
    Item {
      id: questionLayer
      objectName: "question"
      anchors.fill: parent
      visible: root.question !== null
      z: 3

      Rectangle {
        anchors.fill: parent
        color: Commons.Color.menu.background
        opacity: 0.6
      }

      MouseArea {
        anchors.fill: parent
        onClicked: root.leaveQuestion()
      }

      BorderSurface {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Style.space(16)
        anchors.bottomMargin: Style.space(28)
        height: questionColumn.implicitHeight + Style.space(24)
        radius: Style.cornerRadius
        color: Commons.Color.background

        MouseArea { anchors.fill: parent }

        Column {
          id: questionColumn
          anchors.left: parent.left
          anchors.right: parent.right
          anchors.top: parent.top
          anchors.margins: Style.space(12)
          spacing: Style.space(6)

          Text {
            width: parent.width
            leftPadding: Style.space(12)
            rightPadding: Style.space(12)
            textFormat: Text.PlainText
            text: root.question ? root.question.text || root.appName(root.asking) : ""
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
            color: root.foreground
            font.family: Style.font.family
            font.pixelSize: Style.font.subtitle
            font.bold: true
          }

          Text {
            width: parent.width
            visible: text.length > 0
            leftPadding: Style.space(12)
            rightPadding: Style.space(12)
            bottomPadding: Style.space(6)
            textFormat: Text.PlainText
            text: root.question ? root.question.detail || "" : ""
            wrapMode: Text.Wrap
            maximumLineCount: 6
            elide: Text.ElideRight
            color: Qt.darker(root.foreground, 1.3)
            font.family: Style.font.family
            font.pixelSize: Style.font.body
          }

          Repeater {
            model: root.question ? root.question.buttons : []

            delegate: SheetRow {
              required property string modelData
              required property int index
              text: modelData
              onActivated: root.answerQuestion(index)
            }
          }
        }
      }
    }
  }

  // One row of a sheet: a label over a hint.
  component SheetRow: Rectangle {
    id: sheetRow

    property string text: ""
    property string hint: ""
    signal activated()

    width: parent ? parent.width : 0
    height: Math.max(root.touch, rowText.implicitHeight + (rowHint.visible ? rowHint.implicitHeight : 0) + Style.space(16))
    radius: Style.cornerRadius
    color: rowTap.pressed ? Style.pressedFillFor(root.foreground, Commons.Color.accent) : "transparent"
    opacity: enabled ? 1 : 0.45

    Column {
      anchors.left: parent.left
      anchors.right: parent.right
      anchors.verticalCenter: parent.verticalCenter
      anchors.leftMargin: Style.space(12)
      anchors.rightMargin: Style.space(12)

      Text {
        id: rowText
        width: parent.width
        textFormat: Text.PlainText
        text: sheetRow.text
        elide: Text.ElideRight
        color: root.foreground
        font.family: Style.font.family
        font.pixelSize: Style.font.subtitle
      }

      Text {
        id: rowHint
        width: parent.width
        visible: sheetRow.hint.length > 0
        textFormat: Text.PlainText
        text: sheetRow.hint
        elide: Text.ElideRight
        color: Qt.darker(root.foreground, 1.4)
        font.family: Style.font.family
        font.pixelSize: Readable.px(Style.font.caption)
      }
    }

    MouseArea {
      id: rowTap
      anchors.fill: parent
      enabled: sheetRow.enabled
      onClicked: sheetRow.activated()
    }
  }
}

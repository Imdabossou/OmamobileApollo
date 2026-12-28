// SPDX-License-Identifier: MIT
import QtQuick

// A finger on the menu that belongs to no tile: down opens the rest of the
// tiles, up carries the menu away, a touch that stays is a tap. The menu
// itself, its handle and the notifications' card all use it, so the pull
// works wherever it starts.
MouseArea {
  id: pull
  // How far the finger has carried the menu up (never positive).
  property real offset: 0
  property real openDistance: 24
  property real shutDistance: 60
  signal pulledDown()
  signal shut()
  signal tapped()

  property real startY: 0
  property bool moved: false
  property bool down: false
  // The finger's place on the screen: the menu moves and grows under it.
  function screenY(mouse) { return mapToItem(null, 0, mouse.y).y }

  function follow(y) {
    var by = y - startY
    if (Math.abs(by) >= 10) moved = true
    offset = Math.min(0, by)
    if (by > openDistance && !down) { down = true; pulledDown() }
  }

  onPressed: function(mouse) { startY = screenY(mouse); offset = 0; moved = false; down = false }
  onPositionChanged: function(mouse) { follow(screenY(mouse)) }
  onCanceled: offset = 0
  onReleased: function(mouse) {
    // A quick flick may end before its last move was told.
    follow(screenY(mouse))
    var up = offset < -shutDistance
    offset = 0
    if (up) shut()
    else if (!moved) tapped()
  }
}

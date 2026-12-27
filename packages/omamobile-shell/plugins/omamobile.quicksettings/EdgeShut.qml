// SPDX-License-Identifier: MIT
import QtQuick

// The screen's bottom edge under Quick Settings: a swipe up from it closes
// the menu, as the home pill closes a page, and so does a tap, as beside the
// menu. The shade ends above it: its list takes every swipe to scroll, and
// with many notifications it reached down to the edge.
MouseArea {
  id: edge
  // How far the finger has carried the menu up (never positive).
  property real offset: 0
  property real distance: 40
  signal shut()

  property real startY: 0
  // The finger's place on the screen, which the moving menu doesn't change.
  function screenY(mouse) { return mapToItem(null, 0, mouse.y).y }

  preventStealing: true
  onPressed: function(mouse) { startY = screenY(mouse); offset = 0 }
  onPositionChanged: function(mouse) { offset = Math.min(0, screenY(mouse) - startY) }
  onCanceled: offset = 0
  onReleased: function(mouse) {
    var moved = screenY(mouse) - startY
    offset = 0
    if (moved < -distance || Math.abs(moved) < 10) shut()
  }

  // The home pill's own bar, in its place (Launcher.qml's HomePill): over the
  // home screen there is none, elsewhere the one under the scrim is covered.
  Rectangle {
    anchors.centerIn: parent
    width: 126
    height: 12
    radius: height / 2
    color: Qt.rgba(0, 0, 0, 0.22)
  }
  Rectangle {
    anchors.centerIn: parent
    width: 120
    height: 6
    radius: height / 2
    color: Qt.rgba(1, 1, 1, 0.9)
    border.width: 1
    border.color: Qt.rgba(0, 0, 0, 0.55)
  }
}

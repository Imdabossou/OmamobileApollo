// SPDX-License-Identifier: MIT
import QtQuick

Item {
  property var captureSource: null
  property bool live: false
  property size sourceSize: Qt.size(0, 0)
  property bool hasContent: captureSource !== null
}

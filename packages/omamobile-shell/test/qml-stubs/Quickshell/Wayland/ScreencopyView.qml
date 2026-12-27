// SPDX-License-Identifier: MIT
import QtQuick

Item {
  property var captureSource: null
  property bool live: false
  property size sourceSize: Qt.size(0, 0)
  // failed: the compositor ended the copy; only a new source starts one.
  property bool failed: false
  property int starts: 0
  property bool hasContent: captureSource !== null && !failed
  onCaptureSourceChanged: if (captureSource !== null) { starts++; failed = false }
}

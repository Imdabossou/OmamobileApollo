// SPDX-License-Identifier: MIT
import QtQuick

Item {
  property var captureSource: null
  property bool live: false
  property size sourceSize: Qt.size(0, 0)
  // failed: the compositor ended the copy; only a new source starts one.
  property bool failed: false
  property int starts: 0
  // How many more starts the compositor ends again (the window still resizes).
  property int refuse: 0
  property bool hasContent: captureSource !== null && !failed
  onCaptureSourceChanged: if (captureSource !== null) { starts++; failed = refuse > 0; if (refuse > 0) refuse-- }
}

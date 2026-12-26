// SPDX-License-Identifier: MIT
import QtQuick

Item {
  property var captureSource: null
  property bool live: false
  property bool hasContent: captureSource !== null
}

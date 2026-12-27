// SPDX-License-Identifier: MIT
import QtQuick

// Never runs anything: a test sees the command and what was written, and
// says a line itself (stdout.read).
QtObject {
  property var command: []
  property bool running: false
  property bool stdinEnabled: false
  property var stdout: null
  property string written: ""
  signal exited(int exitCode, int exitStatus)
  function write(text) { written += text }
}

// SPDX-License-Identifier: MIT
import QtQuick

// Never runs anything: a test sees the command and what was written, and
// says a line itself (stdout.read, emitStdout).
QtObject {
  property var command: []
  property bool running: false
  property bool stdinEnabled: false
  property string written: ""
  property QtObject stdout: null
  property QtObject stderr: null
  signal exited(int exitCode, int exitStatus)
  function write(text) { written += text }
  function emitStdout(line) {
    if (stdout && typeof stdout.feed === "function") stdout.feed(line)
  }
  function finish(code) {
    if (stdout && typeof stdout.finish === "function") stdout.finish()
    running = false
    exited(code, 0)
  }
}

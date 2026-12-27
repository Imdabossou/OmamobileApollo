#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""bin/omamobile-app-question on stand-in windows: what counts as a question,
its words and its buttons. The trees are as LibreOffice (a dialog window of
its own) and Monologue (one drawn in its window) answered on the phone."""
import importlib.machinery
import importlib.util
import pathlib
import sys
import types

here = pathlib.Path(__file__).resolve().parent
try:
    import gi.repository  # noqa: F401
except ImportError:
    stub = types.ModuleType("gi.repository")
    stub.Gio = stub.GLib = types.SimpleNamespace(Error=Exception)
    sys.modules.update({"gi": types.ModuleType("gi"), "gi.repository": stub})
sys.dont_write_bytecode = True
loader = importlib.machinery.SourceFileLoader("question", str(here.parent / "bin/omamobile-app-question"))
q = importlib.util.module_from_spec(importlib.util.spec_from_loader("question", loader))
loader.exec_module(q)

FRAME, PANEL, DOCUMENT, ENTRY = 23, 39, 82, 79


class Fake:
    def __init__(self, role, name="", *kids, off=()):
        self.role, self.text, self.kids = role, name, list(kids)
        self.states = {q.SHOWING, q.VISIBLE, q.SENSITIVE} - set(off)
        self.pressed = 0

    def has(self, state):
        return state in self.states

    def label(self):
        return self.text

    def children(self):
        return self.kids

    def press(self):
        self.pressed += 1
        return True


def ask(*windows):
    q.Node = lambda bus, name, path: Fake(75, "app", *windows)
    return q.find(types.SimpleNamespace(names_of=lambda pid: [":1.1"]), 1)


def button(name, **more):
    return Fake(q.BUTTON, name, **more)


save = Fake(q.ALERT, "Save Document?", Fake(PANEL, "",
            Fake(PANEL, "", Fake(q.LABEL, "Save Document?"), Fake(q.LABEL, "Lost if you don’t save.")),
            Fake(PANEL, "", button("Don’t Save"), button("Cancel"), button("Save"))))
writer = Fake(FRAME, "Untitled", Fake(DOCUMENT, "", *[Fake(q.LABEL, "text")] * 5000), button("Bold"))
said, buttons = ask(writer, save)
assert said == {"text": "Save Document?", "detail": "Lost if you don’t save.", "buttons": ["Don’t Save", "Cancel", "Save"]}, said
assert [b.text for b in buttons] == said["buttons"]

inside = Fake(FRAME, "Monologue", button("Record"), Fake(PANEL, "", Fake(q.DIALOG, "Discard this take?",
              button(""), button("Save…"), button("Cancel"), button("Off", off=(q.SENSITIVE,)))))
assert ask(inside)[0] == {"text": "Discard this take?", "detail": "", "buttons": ["Save…", "Cancel"]}

assert ask(writer) is None, "a window with no dialog"
assert ask(Fake(FRAME, "", Fake(q.DIALOG, "", button("OK"), off=(q.SHOWING,)))) is None, "a dialog not on show"
assert ask(Fake(q.DIALOG, "Save As", Fake(ENTRY, "Name"), button("Save"), button("Cancel"))) is None, "something to fill in"
assert ask(Fake(q.DIALOG, "Wait")) is None, "nothing to answer"
assert ask(Fake(q.DIALOG, "Tools", *[button(str(i)) for i in range(6)])) is None, "too many buttons for a question"
print("ok - an app's question, read from the accessibility bus")

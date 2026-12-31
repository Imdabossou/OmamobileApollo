#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A property or handler set twice in one QML object. The engine refuses the
whole file ("Property value set multiple times"), the shell falls back to
Omarchy's own plugin, and qmllint says nothing.
  qml-twice.py FILE..."""
import re, sys

# strings, comments and regular expressions out, their newlines kept
TOKENS = re.compile(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|`(?:\\.|[^`\\])*`|//[^\n]*|/\*.*?\*/|(?<=[(,=:])\s*/(?:\\.|\[(?:\\.|[^\]\n])*\]|[^/\\\n*])+/', re.S)
OBJECT = re.compile(r"(?:^|[\s:\[,])(?:[\w]+\.)*[A-Z]\w*(?:\s+on\s+[\w.]+)?\s*$")
SETS = re.compile(r"\s*(?:(?:readonly\s+|default\s+|required\s+)*property\s+[\w.<>]+\s+)?([A-Za-z_][\w.]*)\s*:")

def twice(text):
    text = TOKENS.sub(lambda m: "\n" * m.group().count("\n") or " ", text)
    scopes, found, line = [], [], 1
    start = 0  # of the current line
    for at, char in enumerate(text):
        if at == start and scopes and scopes[-1] is not None:
            named = SETS.match(text[at:].split("\n", 1)[0])
            if named and named[1] in scopes[-1]:
                found.append((line, named[1], scopes[-1][named[1]]))
            elif named:
                scopes[-1][named[1]] = line
        if char == "{":
            scopes.append({} if OBJECT.search(text[start:at]) else None)
        elif char == "}" and scopes:
            scopes.pop()
        elif char == "\n":
            line, start = line + 1, at + 1
    return found

assert twice("Item {\n  onA: x()\n  Item {\n    onA: 1\n  }\n  onA: {\n  }\n}") == [(6, "onA", 2)]
assert twice("Item {\n  property int a: 1\n  // a: 2\n  function f() {\n    a: 1\n    a: 2\n  }\n}") == []
wrong = [f"{name}:{line}: {what} is set in line {first} already"
         for name in sys.argv[1:] for line, what, first in twice(open(name).read())]
print("\n".join(wrong) or f"ok - {len(sys.argv) - 1} QML files set nothing twice")
sys.exit(bool(wrong))

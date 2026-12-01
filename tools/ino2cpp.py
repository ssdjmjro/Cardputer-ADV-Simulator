#!/usr/bin/env python3
"""Turn WaveOS.ino into a .cpp the way the Arduino builder does: add a prototype for every top-level
function, placed just before the first function definition."""
import re, sys

src, dst = sys.argv[1], sys.argv[2]
text = open(src, encoding="utf-8").read()

def strip(t):
    # blank out comments / strings / chars, keeping offsets
    out, i, n = list(t), 0, len(t)
    while i < n:
        c = t[i]
        if t.startswith("//", i):
            j = t.find("\n", i); j = n if j < 0 else j
            for k in range(i, j): out[k] = " "
            i = j
        elif t.startswith("/*", i):
            j = t.find("*/", i + 2); j = n if j < 0 else j + 2
            for k in range(i, j):
                if out[k] != "\n": out[k] = " "
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and t[j] != c:
                j += 2 if t[j] == "\\" else 1
            for k in range(i + 1, min(j, n)): out[k] = " "
            i = j + 1
        else:
            i += 1
    return "".join(out)

s = strip(text)
protos, first = [], None
depth, i, n = 0, 0, len(s)
stmt_start = 0
while i < n:
    c = s[i]
    if c == "#" and depth == 0 and (i == 0 or s[i - 1] == "\n"):
        j = s.find("\n", i)
        while j > 0 and s[j - 1] == "\\": j = s.find("\n", j + 1)
        i = (n if j < 0 else j) + 1; stmt_start = i; continue
    if c == "{":
        if depth == 0:
            head = s[stmt_start:i].strip()
            m = re.match(r"^((?:static\s+|inline\s+)*[A-Za-z_][\w:<>,\s\*&]*?[\s\*&]+)([A-Za-z_]\w*)\s*\((.*)\)\s*(const)?$", head, re.S)
            if m and not re.match(r"^(struct|class|namespace|enum|union|if|for|while|switch|else|do|return|template)\b", head) \
               and "=" not in m.group(1) and m.group(2) not in ("if", "for", "while", "switch"):
                params = re.sub(r"=[^,()]*(\([^()]*\))?[^,()]*", "", m.group(3))  # drop default values
                protos.append(f"{' '.join(m.group(1).split())} {m.group(2)}({' '.join(params.split())});")
                if first is None: first = stmt_start
        depth += 1
    elif c == "}":
        depth -= 1
        if depth == 0: stmt_start = i + 1
    elif c == ";" and depth == 0:
        stmt_start = i + 1
    i += 1

if first is None: first = 0
# don't redeclare functions that have default arguments in their definition (C++ forbids repeating them,
# and the definition itself comes before most uses anyway)
line = text.count("\n", 0, first) + 1
# start the insertion at the beginning of a line
first = text.rfind("\n", 0, first) + 1
out = text[:first] + "\n".join(protos) + f"\n#line {line} \"WaveOS.ino\"\n" + text[first:]
open(dst, "w", encoding="utf-8").write('#include <Arduino.h>\n#line 1 "WaveOS.ino"\n' + out)
print(f"ino2cpp: {len(protos)} prototypes")

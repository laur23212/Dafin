"""A small structural checker for the theme QML (no Qt in this workspace).

Checks: balanced brackets outside strings/comments, unique ids, ids and globals that are used
exist, Theme.<name> and Theme.c.<group>.<token> exist, only known element types, required
index in Repeater delegates that use index, no template leftovers.
"""
import json
import os
import re
import sys

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
_THEME_QML = open(os.path.join(REPO, 'src/qml/Theme.qml')).read()
THEME_PROPS = set(re.findall(r'^\s+(?:readonly )?property \S+ ([A-Za-z0-9_]+)', _THEME_QML, re.M)) | \
    set(re.findall(r'^\s+function ([A-Za-z0-9_]+)', _THEME_QML, re.M))
COMPONENTS = json.load(open(os.path.join(REPO, 'resources/themes/dark.json')))['components']

TYPES = {'Rectangle', 'Item', 'Repeater', 'Row', 'Column', 'Text', 'Gradient', 'GradientStop', 'Behavior',
         'NumberAnimation', 'ColorAnimation', 'SequentialAnimation', 'ParallelAnimation', 'PauseAnimation',
         'RotationAnimation', 'MouseArea', 'Rotation', 'Scale', 'Translate'}
GLOBALS = {'Theme', 'ThemeManager', 'EditorState', 'Qt', 'Math', 'Easing', 'Gradient', 'Animation', 'Item',
           'RotationAnimation', 'Accessible', 'parent', 'control', 'index', 'mouse', 'Number', 'String',
           'Text', 'Font', 'Row', 'modelData'}


def strip_code(src):
    """Remove comments and string contents, keep structure."""
    out = []
    i = 0
    n = len(src)
    while i < n:
        c = src[i]
        if src.startswith('//', i):
            j = src.find('\n', i)
            i = n if j < 0 else j
            continue
        if src.startswith('/*', i):
            j = src.find('*/', i)
            i = n if j < 0 else j + 2
            continue
        if c in '"\'':
            q = c
            j = i + 1
            while j < n and src[j] != q:
                if src[j] == '\\':
                    j += 1
                if src[j] == '\n':
                    raise SyntaxError('newline in string at %d' % i)
                j += 1
            out.append('""')
            i = j + 1
            continue
        out.append(c)
        i += 1
    return ''.join(out)


def check(path):
    errs = []
    src = open(path).read()
    if '{{' in src or '%(' in src or '%%' in src:
        errs.append('template leftover')
    try:
        code = strip_code(src)
    except SyntaxError as e:
        return [str(e)]
    stack = []
    pairs = {')': '(', ']': '[', '}': '{'}
    for k, ch in enumerate(code):
        if ch in '([{':
            stack.append((ch, k))
        elif ch in ')]}':
            if not stack or stack[-1][0] != pairs[ch]:
                errs.append('unbalanced %s at line %d' % (ch, code[:k].count('\n') + 1))
                break
            stack.pop()
    if stack:
        errs.append('unclosed %s at line %d' % (stack[-1][0], code[:stack[-1][1]].count('\n') + 1))
    if not src.startswith('import QtQuick\n'):
        errs.append('missing import QtQuick')
    ids = re.findall(r'\bid:\s*([A-Za-z_]\w*)', code)
    dup = {i for i in ids if ids.count(i) > 1}
    if dup:
        errs.append('duplicate ids %s' % dup)
    idset = set(ids)
    # Element types: a capitalised word followed by {
    for t in re.findall(r'(?<![\w.])([A-Z]\w*)\s*\{', code):
        if t not in TYPES:
            errs.append('unknown type %s' % t)
    # Member access roots.
    props = set(re.findall(r'\bproperty\s+\w+\s+(\w+)', code))
    for m in re.finditer(r'(?<![\w.])([A-Za-z_]\w*)\.([A-Za-z_]\w*)', code):
        root, member = m.group(1), m.group(2)
        if root in idset or root in GLOBALS or root in props:
            pass
        elif root in ('anchors', 'border', 'easing', 'origin', 'font', 'gradient'):
            pass
        else:
            errs.append('unknown reference %s.%s at line %d' % (root, member, code[:m.start()].count('\n') + 1))
        if root == 'Theme' and member != 'c' and member not in THEME_PROPS:
            errs.append('Theme.%s does not exist' % member)
    for g, t in re.findall(r'Theme\.c\.(\w+)\.(\w+)', code):
        if g not in COMPONENTS or t not in COMPONENTS[g]:
            errs.append('Theme.c.%s.%s not in dark.json components' % (g, t))
    # Repeater delegates that read index must declare it.
    for m in re.finditer(r'delegate:\s*(\w+)\s*\{', code):
        start = m.end()
        depth = 1
        j = start
        while depth and j < len(code):
            if code[j] == '{':
                depth += 1
            elif code[j] == '}':
                depth -= 1
            j += 1
        body = code[start:j]
        top = re.sub(r'\{[^{}]*\}', '', body)
        if re.search(r'(?<![\w.])index\b', body) and 'required property int index' not in body:
            errs.append('delegate uses index without required property (line %d)' % (code[:start].count('\n') + 1))
    # Property declarations that are malformed.
    for line in code.split('\n'):
        s = line.strip()
        if s.startswith('property ') or s.startswith('readonly property '):
            if not re.match(r'(readonly )?property (bool|real|int|string|color|var|url|list<\w+>|Item|Component)\s+\w+(\s*:.*)?$', s):
                errs.append('odd property line: ' + s)
    return errs


def main():
    files = []
    for a in sys.argv[1:]:
        if os.path.isdir(a):
            for dp, _, fs in os.walk(a):
                files += [os.path.join(dp, f) for f in fs if f.endswith('.qml')]
        else:
            files.append(a)
    bad = 0
    for f in sorted(files):
        e = check(f)
        if e:
            bad += 1
            print(f)
            for x in e:
                print('   ', x)
    print('%d files, %d with problems' % (len(files), bad))


main()

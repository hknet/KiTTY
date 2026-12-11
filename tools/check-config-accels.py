#!/usr/bin/env python3
"""Check the configuration box's access keys against their table.

The access keys (Alt+letter) of every control of the configuration box
come from one table, kitty/kitty_config_accels.h. The controls themselves
exist only at run time, so this reads the list a TEST build writes:

    KITTY_ACCEL_DUMP=<file> kitty.exe        (no window; exits)

The list holds every control of the box and of the box in a session (one
per protocol), with the table line each control took and its letters
after the pass in kitty/kitty_config_accels.c.

Fails (exit 1) on:
  - a control without a table line (the line to add is printed, with the
    letter the pass would pick)
  - a table line that does not fit its control (radio set: too few
    button letters)
  - a table line no control takes (label changed, control removed)
  - a table letter the pass dropped: the letter twice on one panel, or a
    letter of the button row, or U/D on a panel with a drag list
  - a letter that does not occur in its label

Usage: check-config-accels.py <dump> <kitty/kitty_config_accels.h>
"""
import collections
import re
import sys


def pick(label, used):
    """The letter the pass picks: a letter starting a word first, then any
    letter or digit; always at its first place in the label."""
    for word_start in (True, False):
        for i, ch in enumerate(label):
            c = ch.lower()
            if not (c.isascii() and c.isalnum()) or c in used:
                continue
            if word_start and i > 0 and label[i - 1].isascii() and \
                    label[i - 1].isalnum():
                continue
            if label.lower().index(c) != i:
                continue
            return c
    return '-'


def cstr(t):
    """The list holds labels as C string bodies already."""
    return '"' + t + '"'


def plain(t):
    return t.replace('\\n', '\n').replace('\\t', '\t').replace('\\"', '"') \
        .replace('\\\\', '\\')


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    dump, table = argv[1], argv[2]
    lines = [l for l in open(table, encoding='utf-8', errors='surrogateescape')
             if l.startswith('A(')]
    rows = []
    ntable = None
    for l in open(dump, encoding='utf-8', errors='surrogateescape'):
        l = l.rstrip('\n')
        if l.startswith('#table\t'):
            ntable = int(l.split('\t')[1])
            continue
        f = l.split('\t')
        if len(f) < 12:
            continue
        rows.append(dict(v=f[0], path=f[1], box=f[2], nth=int(f[3]),
                         typ=f[4], ov=f[5] == '1', label=f[6], idx=int(f[7]),
                         tkeys=f[8], src=f[9], eff=f[10],
                         btns=f[11].split(' | ') if f[11] else []))
    errors = []
    if ntable is None or not rows:
        print('check-config-accels: %s holds no list' % dump)
        return 1
    if ntable != len(lines):
        errors.append('the build holds %d table lines, %s holds %d: '
                      'the kitty.exe is older than the table'
                      % (ntable, table, len(lines)))

    used_lines = set()
    missing = collections.OrderedDict()
    for r in rows:
        if r['idx'] >= 0:
            used_lines.add(r['idx'])
        key = (r['path'], r['box'], r['label'], r['nth'])
        if r['idx'] == -1 and key not in missing:
            missing[key] = r
        elif r['idx'] == -2:
            errors.append('%s: %s %s: the table line does not fit the '
                          'control (%s)' % (r['v'], r['path'] or '(button row)',
                                            cstr(r['label']), r['tkeys']))
    for key, r in missing.items():
        errors.append('no table line for %s %s (%s), add:\n    '
                      'A(%s, %s, %s, %d, "%s")'
                      % (r['path'] or '(button row)', cstr(r['label']), r['typ'],
                         cstr(r['path']), cstr(r['box']), cstr(r['label']),
                         r['nth'], r['eff']))
    for i, l in enumerate(lines):
        if i not in used_lines:
            errors.append('table line without a control, remove: %s' % l.strip())

    # per variant and panel: letters once, not reserved, in the label
    for v in sorted(set(r['v'] for r in rows)):
        vr = [r for r in rows if r['v'] == v]
        reserved = {r['eff'][0] for r in vr
                            if r['path'] == '' and r['eff'][0] != '-'}
        panels = collections.OrderedDict()
        for r in vr:
            if r['path']:
                panels.setdefault(r['path'], []).append(r)
        for path, pr in panels.items():
            used = set(reserved)
            if any('+drag' in r['typ'] for r in pr):
                used |= {'u', 'd'}
            for r in pr:
                if r['typ'] == 'radio':
                    pairs = [(r['eff'][0], r['label'])] + \
                        list(zip(r['eff'][2:], r['btns']))
                    want = r['tkeys'][:2 + len(r['btns'])] if r['idx'] >= 0 else None
                else:
                    pairs = [(r['eff'][0], r['label'])]
                    want = r['tkeys'] if r['idx'] >= 0 else None
                if want is not None and not r['ov'] and want != r['eff']:
                    errors.append('%s: %s %s: table letters %s, in use %s - '
                                  'dropped: taken on the panel or reserved'
                                  % (v, path, cstr(r['label']), want, r['eff']))
                for k, text in pairs:
                    if k == '-':
                        continue
                    # an empty label: the letter is drawn by a text above
                    if text and k not in plain(text).lower():
                        errors.append('%s: %s %s: letter %s not in the label'
                                      % (v, path, cstr(text), k.upper()))
                    if r['ov']:
                        continue
                    if k in used:
                        errors.append('%s: %s: letter %s twice or reserved (%s)'
                                      % (v, path, k.upper(), cstr(text)))
                    used.add(k)

    controls = len(set((r['path'], r['box'], r['label'], r['nth']) for r in rows))
    if errors:
        for e in errors:
            print('check-config-accels: ' + e)
        print('check-config-accels: %d problem(s) - %d controls, %d table lines'
              % (len(errors), controls, len(lines)))
        return 1
    print('check-config-accels: %d controls, %d table lines, %d box variants: clean'
          % (controls, len(lines), len(set(r['v'] for r in rows))))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))

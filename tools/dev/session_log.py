#!/usr/bin/env python3
"""Reads VitaPlay's session logs, every line of them, and says first what it read.

    python3 tools/dev/session_log.py LOG...                  # a report on the screen
    python3 tools/dev/session_log.py --kinds LOG...          # and every kind of line, with its count
    python3 tools/dev/session_log.py --json out.json LOG...  # the figures, for another tool
    python3 tools/dev/session_log.py --keep "name" LOG...    # the best game read joins the references

Give every part of every log at once, in any order, twice the same if need be. Nothing is sent or changed.

The report begins with what was read, what was left aside and what is missing, and a figure that rests on
something missing says so. The rules are the same for every game, so two games can be compared:

- a moment with VitaPlay's own menu open is not play (from 0.3 s before to 1.5 s after), nor are the first
  4 seconds of a stream;
- a game and a still menu of the console are told apart by the size of the pictures over ten seconds;
- the delay goes from the first packet of a picture to its first line on the screen (logs of format 3 and
  later), and it is also given "over every alignment": where the console's pictures fall between two
  refreshes of the Vita is luck, and moves the delay by up to 16.7 ms from one connection to the next;
- a pause is a refresh, or more, that should have had a picture of its own and had not;
- a picture lost whole has no record: it is found by the console's own numbers (format 5), or by the lines
  of the core (older logs).

What a line may look like is read in the sources of the version that wrote it (the git tag of that version
when it is there, the current tree otherwise): a line that no source writes is shown, never skipped.
"""
import argparse
import collections
import io
import json
import math
import os
import re
import subprocess
import sys
import tarfile

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
REFERENCES = os.path.join(ROOT, 'tools', 'dev', 'session_references.json')
REFRESH_MS = 16.6834           # a refresh of the Vita's screen
MENU_BEFORE_US, MENU_AFTER_US = 300_000, 1_500_000
START_US = 4_000_000           # the first seconds of a stream
GAME_KB, STILL_KB = 4.0, 2.0   # a picture of a game, of a still menu (median over ten seconds)
AROUND = 300                   # pictures on each side for that median
LEAST_PICTURES = 1500          # less than this is not judged
MARK_US = 15_000_000           # looked at before a marked moment
CLAIM_MS, LAST_CALL_MS = 6.0, 1.5  # Smooth's queue: when it takes a picture before the refresh, and its last call
QUEUE_PATIENCE = 60            # refreshes with two pictures waiting before one is left out
ALIGNMENTS = 12
MENU_OVER = ('MENU/CLOSE', 'MENU/QUIT', 'MENU/MEASURE', 'MENU/PRESS', 'MENU/RESTORE', 'MENU/MARK')
LETTERS = 'RDVSTH'
LEAST_FIELDS = {'R': 9, 'D': 8, 'V': 7}   # with the letter, in the oldest format
USED_TEXT = ('MENU/', 'PIPE/CONSOLE ', 'CONGESTION/LOSS ', 'PIPE/NETRTT ', 'PIPE/SOUND ', 'PIPE/AUDIO ',
             'Detected missing or corrupt', 'DECODE/T12 totals')


# --- what the sources can write -------------------------------------------------------------------------

STRING = r'"(?:\\.|[^"\\\n])*"'
TOKENS = re.compile(r'//[^\n]*|/\*.*?\*/|\'(?:\\.|[^\'\\])\'|(' + STRING + r'(?:\s*(?:[A-Za-z_]\w*\s*)?' + STRING + r')*)', re.S)
SPEC = re.compile(r'%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+)?)?(?:hh|h|ll|l|j|z|t|L)?([diouxXcsfFeEgGpaA%])')
ESCAPES = {'n': '\n', 't': '\t', 'r': '\r', '0': '\0', '"': '"', '\\': '\\', "'": "'", 'a': '\a', '?': '?'}


def unescape(s):
    return re.sub(r'\\(x[0-9a-fA-F]+|.)', lambda m: ESCAPES.get(m[1], chr(int(m[1][1:], 16)) if m[1][0] == 'x' and len(m[1]) > 1 else m[1]), s, flags=re.S)


def strings_of(source):
    """Every string of a C file, pieces joined; a macro between two pieces (PRIu64, a name) is a %s."""
    for m in TOKENS.finditer(source):
        if not m[1]:
            continue
        out, at = [], 0
        for p in re.finditer(STRING, m[1]):
            between = m[1][at:p.start()].strip()
            if between:
                last = out[-1] if out else ''
                if between.startswith('PRI') and last.endswith('%'):
                    out[-1] = last + 's'
                else:
                    out.append('%s')
            out.append(unescape(p[0][1:-1]))
            at = p.end()
        if re.match(r'\s*[A-Z][A-Z0-9_]+\s*[,)]', source[m.end():m.end() + 80]):
            out.append('%s')                  # "recv failed: " CHIAKI_SOCKET_ERROR_FMT, value
        yield ''.join(out)


class Shape:
    """A format string as the lines it can write."""

    def __init__(self, text):
        self.text = text
        parts, at, plain = [], 0, []
        for m in SPEC.finditer(text):
            plain.append(text[at:m.start()])
            parts.append(re.escape(text[at:m.start()]))
            parts.append('%' if m[1] == '%' else '.*?' if m[1] == 's' else r'\s*-?[\w.+-]*?')
            at = m.end()
        plain.append(text[at:])
        parts.append(re.escape(text[at:]))
        self.longest = max(plain, key=len)
        self.weight = sum(1 for c in ''.join(plain) if c.isalnum())
        self.regex = re.compile(''.join(parts) + r'\s*$', re.S)

    def writes(self, line):
        return self.longest in line and self.regex.match(line) is not None


class Sources:
    """The lines and the kinds of H records the sources of one version can write."""

    def __init__(self, files, where):
        self.where = where
        self.kinds = set()
        self.keys = set()
        seen, thin = {}, {}
        self.plain = set()
        for source in files:
            for s in strings_of(source):
                self.kinds.update(re.findall(r'kind=(\w+)', s))
                self.keys.update(re.findall(r'(?:^|[| ])(\w+)=', s))
                if re.fullmatch(r'[a-z]\w*', s):
                    self.keys.add(s)          # the names of the threads, written by one "%s=%u"
                for line in [s] + (s.split('\n') if '\n' in s.strip('\n') else []):
                    line = line.strip('\n')
                    if line and '%' not in line:
                        self.plain.add(line.strip())
                    if line and line not in seen:
                        shape = Shape(line)
                        if shape.weight >= 4:
                            seen[line] = shape
                        elif shape.weight and '%' in line and '%s' not in line and '%c' not in line:
                            thin[line] = shape   # "%d: %dx%d": believed only when nothing else fits
        # The most precise first: what a line is called must not depend on the order of the files.
        self.shapes = sorted(seen.values(), key=lambda x: (-x.weight, x.text)) + sorted(thin.values(), key=lambda x: (-x.weight, x.text))
        self.known = {}

    def name(self, text):
        if text.strip() in self.plain:
            return text.strip()
        key = re.sub(r'0x[0-9a-fA-F]+|-?\d+(?:\.\d+)?', '#', text)[:90]
        if key not in self.known:
            self.known[key] = next((s.text for s in self.shapes if s.writes(text)), None)
        if self.known[key] is None:   # the same beginning may belong to another shape further on
            self.known[key] = next((s.text for s in self.shapes if s.writes(text)), None)
        return self.known[key]


def sources_of(version, cache={}):
    tag = 'vitaplay-v' + version
    if tag in cache:
        return cache[tag]
    files = None
    try:
        tar = subprocess.run(['git', '-C', ROOT, 'archive', tag, 'vita/src', 'vita/include', 'lib/src', 'lib/include'],
                             capture_output=True, check=True).stdout
        with tarfile.open(fileobj=io.BytesIO(tar)) as t:
            files = [t.extractfile(m).read().decode('utf-8', 'replace') for m in t if m.name.endswith(('.c', '.h'))]
        where = tag
    except (OSError, subprocess.CalledProcessError, tarfile.TarError):
        files, where = [], 'the current tree'
        for top in ('vita/src', 'vita/include', 'lib/src', 'lib/include'):
            for folder, _, names in os.walk(os.path.join(ROOT, top)):
                for n in sorted(names):
                    if n.endswith(('.c', '.h')):
                        with open(os.path.join(folder, n), encoding='utf-8', errors='replace') as f:
                            files.append(f.read())
    cache[tag] = Sources(files, where)
    return cache[tag]


# --- reading ----------------------------------------------------------------------------------------------

def numbers(line):
    return dict(re.findall(r'(\w+)=(-?[\d.]+)', line))


def fields(line):
    return dict(x.split('=', 1) for x in line.split('|')[2:] if '=' in x)


class Game:
    """One stream: from its stream_start to its stream_end."""

    def __init__(self, start, us):
        self.cfg, self.us = start, us
        self.R, self.D, self.V = {}, {}, {}
        self.S, self.T, self.H = [], [], []
        self.menu, self.sets = [], []
        self.target, self.loss, self.rtt, self.gone, self.sound, self.faults = [], [], [], [], [], []
        self.t12 = {}
        self.end, self.end_us, self.last_us, self.quitting = None, None, us, False
        self.repeated_numbers = 0


class Launch:
    def __init__(self, key):
        self.key = key
        self.parts = {}
        self.version, self.format, self.speed = '?', 0, None
        self.count = collections.Counter()
        self.kinds = collections.Counter()
        self.unknown = collections.OrderedDict()
        self.faults = collections.Counter()
        self.longer = collections.Counter()
        self.levels = {}
        self.broken = []               # what is missing or does not add up
        self.games = []
        self.dropped = 0
        self.counts_checked = self.counts_wrong = 0
        self.keys_unknown = set()


def head_of(path):
    """What the file says of itself: (launch, part, version, format, number of fields per letter)."""
    launched, part, version, form, shape = None, 1, '?', 0, {}
    with open(path, encoding='utf-8', errors='replace') as f:
        for i, line in enumerate(f):
            if i > 40 or not line.startswith('#'):
                break
            m = re.match(r'# VitaPlay session log, format (\d+), part (\d+)', line)
            if m:
                form, part = int(m[1]), int(m[2])
            m = re.match(r'# app=\S+ version=(\S+)', line)
            if m:
                version = m[1]
            m = re.match(r'# launched=(.+?) \(', line)
            if m:
                launched = m[1]
            m = re.match(r'# ([RDV])\|((?:<\w+>\|?)+)', line)
            if m:
                shape[m[1]] = [x.strip('<>') for x in m[2].strip('|').split('|')]
    return launched or os.path.basename(path), part, version, form, shape


def gather(paths):
    """The files by launch, each part once. Returns (launches, what to say about the files)."""
    notes, launches = [], collections.OrderedDict()
    for path in sorted(set(paths), key=os.path.basename):
        launched, part, version, form, shape = head_of(path)
        if form == 0:
            notes.append('%s: no header of VitaPlay, read all the same' % os.path.basename(path))
        key = (launched, version)
        launch = launches.setdefault(key, Launch(key))
        launch.version = version
        launch.format = max(launch.format, form)
        if part in launch.parts:
            old = launch.parts[part][0]
            small, big = sorted((old, path), key=os.path.getsize)
            with open(small, 'rb') as a, open(big, 'rb') as b:
                same = True
                while same:
                    x = a.read(1 << 20)
                    if not x:
                        break
                    same = b.read(len(x)) == x
            notes.append('%s: %s' % (os.path.basename(path), 'the same part twice, read once' if same else
                                     'THE SAME PART AS ANOTHER FILE, BUT NOT THE SAME LINES: the longer one is read'))
            path = big
        launch.parts[part] = (path, shape)
    for launch in launches.values():
        have = sorted(launch.parts)
        for n in range(1, have[-1] + 1):
            if n not in launch.parts:
                launch.broken.append('part %d of %d is not here' % (n, have[-1]))
    return sorted(launches.values(), key=lambda l: l.key), notes


def read(launch):
    src = sources_of(launch.version)
    launch.sources = src.where
    count, kinds = launch.count, launch.kinds
    game = None
    last_second = None
    hole = 0
    record_end = None
    for part in sorted(launch.parts):
        path, shape = launch.parts[part]
        want = {k: len(v) + 1 for k, v in shape.items()}
        line = ''
        with open(path, encoding='utf-8', errors='replace', newline='\n') as f:
            for line in f:
                s = line.rstrip('\n')
                c = s[:1] if s[1:2] == '|' else ''
                if c and c in 'RDV':
                    count[c] += 1
                    p = s.split('|')
                    try:
                        v = [int(x) for x in p[1:]]
                    except ValueError:
                        launch.faults['%s record with something else than numbers' % c] += 1
                        continue
                    if want.get(c, len(p)) > len(p) or len(p) < LEAST_FIELDS[c]:
                        launch.faults['%s record of %d fields, %d expected' % (c, len(p), want.get(c, LEAST_FIELDS[c]))] += 1
                        continue
                    if want.get(c, len(p)) < len(p):   # read, but said: 0.1.32's header forgot one
                        launch.longer[c, len(p) - want[c]] += 1
                    if game is not None:
                        table = getattr(game, c)
                        if v[0] in table:
                            game.repeated_numbers += 1
                        table[v[0]] = v[1:]
                        if c == 'R':
                            game.last_us = v[1]
                    continue
                if c and c in 'STH':
                    count_before = dict(count)
                    count[c] += 1
                    p = s.split('|')
                    if len(p) < 3 or not p[1].isdigit():
                        launch.faults['%s record without its time' % c] += 1
                        continue
                    us, d = int(p[1]), fields(s)
                    d['us'] = us
                    if c == 'H':
                        kind = d.get('kind', '?')
                        if kind in src.kinds:
                            kinds['H| ' + kind] += 1
                        else:
                            launch.unknown.setdefault('H| kind=' + kind, [0, s])[0] += 1
                        if kind == 'stream_start':
                            if game is not None and game.end is None:
                                launch.broken.append('a stream has no end line (the next one starts at %.0f s)' % (us / 1e6))
                            game = Game(d, us)
                            last_second = None
                            launch.games.append(game)
                        elif kind == 'log_counts':
                            launch.counts_checked += 1
                            said = {x: int(d.get(x.lower(), -1)) for x in LETTERS}
                            said['text'] = int(d.get('text', -1))
                            wrong = {x: (n, count_before.get(x, 0)) for x, n in said.items() if n != count_before.get(x, 0)}
                            if wrong:
                                launch.counts_wrong += 1
                                if launch.counts_wrong == 1:
                                    launch.broken.append('the Vita wrote %s by %.0f s' % (', '.join(
                                        '%d %s lines, %d are here' % (a, x, b) for x, (a, b) in wrong.items()), us / 1e6))
                        elif kind in ('sleep', 'pause'):
                            last_second = None
                        if game is not None and kind != 'stream_start':
                            game.H.append(d)
                            if kind == 'stream_end':
                                game.end, game.end_us = d, us
                                last_second = None
                                record_end = game
                                game = None
                    else:
                        kinds[c + '| record'] += 1
                        unknown = set(d) - src.keys - {'us'}
                        if unknown:
                            launch.keys_unknown |= unknown
                        if c == 'S':
                            launch.dropped = max(launch.dropped, int(d.get('log_dropped', 0) or 0))
                            if last_second is not None and us - last_second > 1_600_000:
                                hole += 1
                            last_second = us if game is not None else None
                        if game is not None:
                            (game.S if c == 'S' else game.T).append(d)
                    continue
                if s.startswith('#'):
                    continue                      # the header, written by the writer itself: not counted
                count['text'] += 1
                if not s:
                    kinds['(empty)'] += 1
                    continue
                m = re.match(r'\[([^\]]+)\] (\d+) ?(.*)', s, re.S)
                if not m:
                    name = src.name(s)
                    if name:
                        kinds[name[:110]] += 1
                    elif re.match(r'\s*(?:[0-9a-f]+ )?\s*(?:[0-9a-f]{2} ){2,}', s):
                        kinds['(hex dump)'] += 1
                    else:
                        launch.unknown.setdefault('(no level) ' + re.sub(r'\d+', '#', s)[:60], [0, s])[0] += 1
                    continue
                level, us, text = m[1], int(m[2]), m[3]
                if level == 'CHIAKI':
                    level, text = text[:1], text[2:]
                elif level not in ('DEBUG', 'INFO', 'ERROR', 'WARN', 'WARNING'):
                    text = '[%s] %s' % (level, text)
                name = src.name(text)
                if name is None and text.startswith('['):   # a line with its own level and time
                    name = src.name(text.split('] ', 1)[-1]) or src.name(s)
                if name is None and re.match(r'\s*(?:[0-9a-fA-F]+ )?\s*(?:[0-9a-fA-F]{2} ){2,}|offset ', text):
                    name = '(hex dump)'
                if name is None:
                    launch.unknown.setdefault(re.sub(r'\d+', '#', text)[:60], [0, text])[0] += 1
                else:
                    kinds[name[:110]] += 1
                    if level in ('E', 'W', 'ERROR', 'WARN', 'WARNING'):
                        launch.levels[name[:110]] = 'error' if level[0] == 'E' else 'warning'
                if game is not None or record_end is not None:
                    take_text(game or record_end, us, level, text, game is not None)
        if line and not line.endswith('\n'):
            last = part == max(launch.parts)
            launch.broken.append('part %d stops inside a line%s' % (part, ' (the app was closed or cut)' if last else ''))
    if game is not None:
        launch.broken.append('the last stream has no end line: the log stops in the middle of a game')
    if hole:
        launch.broken.append('%d times more than 1.6 s between two lines of the second' % hole)
    if launch.dropped:
        launch.broken.append('the Vita itself left out %d lines (log_dropped)' % launch.dropped)
    for name, n in launch.faults.items():
        launch.broken.append('%d times: %s' % (n, name))
    return launch


def take_text(g, us, level, text, live):
    if text.startswith('DECODE/T12 totals'):
        g.t12 = {k: int(float(v)) for k, v in numbers(text).items()}
    if not live:
        return
    if level in ('E', 'W', 'ERROR', 'WARN', 'WARNING'):
        g.faults.append((us, text))
    if text.startswith('MENU/'):
        g.menu.append((us, text))
        g.quitting = g.quitting or text.startswith('MENU/QUIT')
        if text.startswith('MENU/SET'):
            g.sets.append((us, text[9:]))
    elif text.startswith('PIPE/CONSOLE '):
        m = re.search(r'target_bitrate=(\d+)', text)
        if m and int(m[1]):
            g.target.append((us, int(m[1]) // 1000))
    elif text.startswith('CONGESTION/LOSS'):
        d = numbers(text)
        g.loss.append((us, int(d.get('received', 0)), int(d.get('raw_lost', 0)), int(d.get('reported', 0))))
    elif text.startswith('PIPE/NETRTT'):
        m = re.search(r'win_us=\[([\d,]*)\]', text)
        g.rtt.append((us, int(numbers(text).get('win_n', 0)), [int(x) for x in m[1].split(',') if x] if m else []))
    elif text.startswith('PIPE/SOUND'):
        d = numbers(text)
        g.sound.append((us, int(d.get('gaps', 0)), int(d.get('wait_max_ms', 0))))
    elif text.startswith('PIPE/AUDIO '):
        d = numbers(text)
        if int(d.get('frames_missing', 0)):
            g.sound.append((us, int(d['frames_missing']), 0))
    elif text.startswith('Detected missing or corrupt') and not g.quitting:
        m = re.search(r'from (\d+) to (\d+)', text)
        if m and 0 <= int(m[2]) - int(m[1]) < 3000:
            g.gone.append((us, int(m[1]), int(m[2])))


# --- figures ----------------------------------------------------------------------------------------------

def mean(v):
    v = list(v)
    return sum(v) / len(v) if v else float('nan')


def quantile(v, q):
    v = sorted(v)
    return v[min(len(v) - 1, int(q * len(v)))] if v else float('nan')


def menu_windows(g):
    out, opened = [], None
    for us, text in g.menu:
        if text.startswith('MENU/OPEN'):
            if opened is None:
                opened = us
        elif opened is not None and text.startswith(MENU_OVER):
            out.append((opened - MENU_BEFORE_US, us + MENU_AFTER_US))
            opened = None
    if opened is not None:
        out.append((opened - MENU_BEFORE_US, float('inf')))
    return out


def lost_pictures(g):
    """(pictures that never came, pictures that came damaged, how it is known, [(us, how many)])"""
    damaged = sum(1 for r in g.R.values() if r[3])
    when = []
    names = [(n, r) for n, r in sorted(g.R.items()) if len(r) > 9]
    if names:
        before = None
        for n, r in names:
            number = r[9]
            if number < 0:
                continue
            if before is not None:
                step = (number - before) % 65536
                if 1 < step < 3000:
                    when.append((r[0], step - 1))
            before = number
        return sum(x[1] for x in when), damaged, "the console's numbers", when
    frames = set()
    for us, a, b in g.gone:
        new = set(range(a, b + 1)) - frames
        frames |= new
        when.append((us, len(new)))
    return max(0, len(frames) - damaged), damaged, 'the lines of the core', when


def table(g):
    """One row per picture handed to the decoder: ms, in the order of the console."""
    rows = []
    for n in sorted(g.D):
        r = g.R.get(n)
        if r is None:
            continue
        d, v = g.D[n], g.V.get(n)
        shown = (v[0] + v[6]) / 1e3 if v and len(v) > 6 else None
        rows.append((n, r[1] / 1e3, r[0] / 1e3, d[0] / 1e3, d[1] / 1e3, r[2] / 1024.0, shown,
                     v[5] if v and len(v) > 5 else None, r[3]))
    return rows


def parts_of(g, rows):
    """For each row: 'game', 'still', 'between' or '' (VitaPlay's menu, the first seconds)."""
    sizes = [x[5] for x in rows]
    windows = menu_windows(g)
    out, at, level = [], 0, 0.0
    for i, x in enumerate(rows):
        if i % 60 == 0:
            s = sorted(sizes[max(0, i - AROUND):i + AROUND + 1])
            level = s[len(s) // 2]
        us = x[2] * 1e3
        while at < len(windows) and us > windows[at][1]:
            at += 1
        if us < g.us + START_US or (at < len(windows) and us >= windows[at][0]):
            out.append('')
        else:
            out.append('game' if level >= GAME_KB else 'still' if level < STILL_KB else 'between')
    return out


def straight(pairs):
    """Least squares, then once more without what is more than 1 ms away. Returns (slope, start)."""
    for _ in range(2):
        n = len(pairs)
        mx, my = mean(p[0] for p in pairs), mean(p[1] for p in pairs)
        sxx = sum((p[0] - mx) ** 2 for p in pairs)
        slope = sum((p[0] - mx) * (p[1] - my) for p in pairs) / sxx if sxx else REFRESH_MS
        start = my - slope * mx
        near = [p for p in pairs if abs(p[1] - start - slope * p[0]) < 1.0]
        if len(near) < 300 or len(near) == n:
            break
        pairs = near
    return slope, start


def replay(first, ready, start, per, refreshes):
    """Smooth's queue, one picture a refresh, in order. Returns (sum of the delays, shown, pauses)."""
    n = len(first)
    q0 = q1 = passes = empty = shown = 0
    total = 0.0
    begun = False
    for x in range(refreshes):
        t = start + x * per
        while q1 < n and ready[q1] <= t - CLAIM_MS:
            q1 += 1
        if q1 == q0 and q1 < n and ready[q1] <= t - LAST_CALL_MS:
            q1 += 1
        if q1 == q0:
            passes = 0
            empty += 1 if begun else 0
            continue
        begun = True
        if q1 - q0 >= 2:
            passes += 1
            if passes >= QUEUE_PATIENCE:
                q0 += 1
                passes = 0
        else:
            passes = 0
        delay = t - first[q0]
        if delay < 150:
            total += delay
            shown += 1
        q0 += 1
    return total, shown, empty


def every_alignment(g, runs, rate):
    """The delay the same arrivals would have had over every alignment, and how well the same replay finds
    what really happened. Only for Smooth's queue on the Direct path, at 60 pictures a second."""
    cfg = g.cfg
    if cfg.get('fps') != '60' or rate < 55 or cfg.get('display_mode', '1') != '1' or cfg.get('fast_display') == '1' or cfg.get('direct') != '1':
        return None
    sums = [[0.0, 0] for _ in range(ALIGNMENTS)]
    real, again, pauses, refreshes = [0.0, 0], [0.0, 0], 0, 0
    for run in runs:
        first = next((i for i, x in enumerate(run) if x[6] is not None and x[7] is not None), None)
        if first is None:
            continue
        run = run[first:]
        pairs, before, turn = [], None, 0
        for x in run:
            if x[6] is None or x[7] is None:
                continue
            if before is not None and x[7] < before - 30000:
                turn += 65536
            before = x[7]
            pairs.append((x[7] + turn - run[0][7], x[6]))
        if len(pairs) < 300:
            continue
        per, start = straight(pairs)
        count = pairs[-1][0] + 1
        come, ready = [x[1] for x in run], [x[3] + x[4] for x in run]
        for x in run:
            if x[6] is not None and x[6] - x[1] < 150:
                real[0] += x[6] - x[1]
                real[1] += 1
        total, shown, _ = replay(come, ready, start, per, count)
        again[0] += total
        again[1] += shown
        for k in range(ALIGNMENTS):
            shift = k * per / ALIGNMENTS
            total, shown, empty = replay([t + shift for t in come], [t + shift for t in ready], start, per, count)
            sums[k][0] += total
            sums[k][1] += shown
            pauses += empty
        refreshes += count
    if not real[1] or not again[1] or any(s[1] == 0 for s in sums):
        return None
    each = [s[0] / s[1] for s in sums]
    return {'delay': mean(each), 'least': min(each), 'most': max(each),
            'pauses': pauses / ALIGNMENTS / (refreshes * REFRESH_MS / 60000.0),
            'off_by': again[0] / again[1] - real[0] / real[1]}


def figures(rows, labels, which, g):
    """What is said of the pictures of one kind ('game' or 'still')."""
    runs, run = [], []
    for x, k in zip(rows, labels):
        if k == which:
            run.append(x)
        elif run:
            runs.append(run)
            run = []
    if run:
        runs.append(run)
    mine = [x for r in runs for x in r]
    if len(mine) < LEAST_PICTURES:
        return None
    minutes = sum((r[-1][2] - r[0][2]) / 6e4 for r in runs)
    rate = len(mine) / (60.0 * minutes)
    out = {'rate': rate, 'pictures': len(mine), 'minutes': minutes, 'kb': mean(x[5] for x in mine),
           'damaged': sum(1 for x in mine if x[8])}
    seen = [x for x in mine if x[6] is not None and 0 < x[6] - x[1] < 150]
    if len(seen) >= LEAST_PICTURES:
        delay = [x[6] - x[1] for x in seen]
        out.update(delay=mean(delay), median=quantile(delay, 0.5), p95=quantile(delay, 0.95))
        out['arrive'] = mean(x[2] - x[1] for x in seen)
        out['queue'] = mean(x[3] - x[2] for x in seen)
        out['decode'] = mean(x[4] for x in seen)
        rest, behind, late = 0.0, 0.0, 0
        for x in seen:
            ready = x[3] + x[4]
            more = max(0, int((x[6] - ready - LAST_CALL_MS) // REFRESH_MS))
            rest += x[6] - ready - more * REFRESH_MS
            behind += more * REFRESH_MS
            late += more > 0
        out.update(refresh=rest / len(seen), behind=behind / len(seen), behind_share=late / len(seen))
    pauses = missed = gaps = pairs = 0
    for r in runs:
        for a, b in zip(r, r[1:]):
            pairs += 1
            if b[1] - a[1] > 33.3 and b[0] - a[0] == 1:
                gaps += 1
        drawn = [x for x in r if x[7] is not None]
        for a, b in zip(drawn, drawn[1:]):
            dv, dn = (b[7] - a[7]) % 65536, b[0] - a[0]
            if 2 <= dv < 8 and dn <= 3:
                pauses += 1
            if dn == 2 and dv == 1:
                missed += 1
    if any(x[7] is not None for x in mine):
        out.update(pauses=pauses / minutes, skipped=missed / minutes)
    out['gaps'] = gaps / minutes
    long_runs = [r for r in runs if len(r) >= 900]
    if long_runs and 'delay' in out:
        out['same'] = every_alignment(g, long_runs, rate)
    return out


def ratchet(g):
    """What the console did with its bitrate."""
    if len(g.target) < 20:
        return None
    start = g.target[0][1]
    falls, told, held = [], 0, True
    for (ta, a), (tb, b) in zip(g.target, g.target[1:]):
        if b < a:
            near = [x for x in g.loss if tb - 3_500_000 <= x[0] <= tb]
            share = max((100.0 * x[3] / (x[1] + x[2]) for x in near if x[1] + x[2]), default=0.0)
            falls.append((tb, a, b, share))
            told += share >= 1.0
            held = False
    worst = 0.0
    seconds = [x for x in g.loss if x[1] + x[2] > 20]
    for i in range(0, max(0, len(seconds) - 9)):
        ten = seconds[i:i + 10]
        worst = max(worst, 100.0 * sum(x[2] for x in ten) / max(200, sum(x[1] + x[2] for x in ten)))
    return {'start': start, 'end': g.target[-1][1], 'least': min(x[1] for x in g.target), 'falls': len(falls),
            'after_reports': told, 'first_fall_s': (falls[0][0] - g.us) / 1e6 if falls else None,
            'first_share': falls[0][3] if falls else None, 'held': held,
            'lost': sum(x[2] for x in g.loss), 'reported': sum(x[3] for x in g.loss), 'worst_10s': worst,
            'packets': sum(x[1] + x[2] for x in g.loss)}


def hardware(g, rows, labels):
    out = {}
    play = [(x[2] * 1e3) for x, k in zip(rows, labels) if k in ('game', 'between', 'still')]
    span = (play[0], play[-1]) if play else (g.us, g.last_us)
    windows = menu_windows(g)
    inside = [t for t in g.T if span[0] <= t['us'] <= span[1] and not any(a <= t['us'] <= b for a, b in windows)]
    if len(inside) >= 20:
        threads = collections.Counter()
        cores = [0.0] * 4
        for t in inside:
            us = float(t.get('span_us', 0) or 0)
            if not us:
                continue
            for k, v in t.items():
                if k not in ('us', 'span_us', 'cores', 'refused') and v.isdigit():
                    threads[k] += 100.0 * int(v) / us
            for i, v in enumerate(t.get('cores', '').split(',')[:4]):
                cores[i] += 100.0 * int(v) / us if v.isdigit() else 0
        out['points'] = sum(threads.values()) / len(inside)
        out['threads'] = {k: v / len(inside) for k, v in threads.most_common()}
        out['cores'] = [c / len(inside) for c in cores]
    clocks = collections.Counter((s.get('arm_mhz'), s.get('gpu_mhz')) for s in g.S if s.get('arm_mhz'))
    if clocks:
        out['clocks'] = ' then '.join('%s/%s' % (a, b or '?') for (a, b), n in clocks.most_common(3) if n > 5)
    level = [(s['us'], int(s['battery'])) for s in g.S if s.get('battery', '').isdigit()]
    steps = [b for a, b in zip(level, level[1:]) if b[1] < a[1]]
    if len(steps) >= 4:
        out['battery'] = (steps[0][1] - steps[-1][1]) / ((steps[-1][0] - steps[0][0]) / 3.6e9)
    signal = [int(s['rssi']) for s in g.S if s.get('rssi', '').lstrip('-').isdigit() and int(s['rssi']) > 0]
    if signal:
        out['signal'], out['signal_least'] = mean(signal), min(signal)
    return out


def last_of(g, name):
    for s in reversed(g.S):
        if s.get(name, '').isdigit():
            return int(s[name])
    return None


def moments(g, rows, when):
    """What happened in the 15 s before each marked moment."""
    out = []
    for mark in (h for h in g.H if h.get('kind') == 'mark'):
        end = mark['us'] - int(mark.get('menu_open_ms', 0)) * 1000
        a = end - MARK_US
        near = [x for x in rows if a <= x[2] * 1e3 <= end]
        drawn = [x for x in near if x[7] is not None]
        what = {'n': mark.get('n'), 's': (end - g.us) / 1e6,
                'pauses': sum(1 for p, q in zip(drawn, drawn[1:]) if 2 <= (q[7] - p[7]) % 65536 < 200),
                'longest_refreshes': max(((q[7] - p[7]) % 65536 for p, q in zip(drawn, drawn[1:])), default=0),
                'worst_delay': max((x[6] - x[1] for x in near if x[6] is not None), default=float('nan')),
                'damaged': sum(1 for x in near if x[8]),
                'lost': sum(n for us, n in when if a <= us <= end),
                'green': sum(1 for h in g.H if h.get('kind') == 'picture_green' and a <= h['us'] <= end),
                'sound_cuts': sum(x[1] for x in g.sound if a <= x[0] <= end),
                'packets_lost': sum(x[2] for x in g.loss if a <= x[0] <= end),
                'signal_least': min((int(s['rssi']) for s in g.S if a <= s['us'] <= end and s.get('rssi', '').isdigit()), default=None),
                'target': [x[1] for x in g.target if a <= x[0] <= end][:1] + [x[1] for x in g.target if a <= x[0] <= end][-1:],
                'lines': [t for us, t in g.faults if a <= us <= end][:6]}
        out.append(what)
    return out


def judge(g, launch):
    rows = table(g)
    labels = parts_of(g, rows) if rows else []
    lost, damaged, how, when = lost_pictures(g)
    rtt = [v for _, _, w in g.rtt for v in w]
    end_s = ((g.end_us or g.last_us) - g.us) / 1e6
    out = {'version': launch.version, 'launched': launch.key[0], 'seconds': end_s, 'cfg': g.cfg, 'sets': g.sets,
           'end': (g.end or {}).get('reason', 'no end line'), 'pictures': len(g.R), 'lost': lost, 'damaged': damaged, 'lost_how': how,
           'longest_cut': max((n for _, n in when), default=0),
           'game': figures(rows, labels, 'game', g), 'still': figures(rows, labels, 'still', g),
           'aside': collections.Counter(labels).get('', 0), 'between': collections.Counter(labels).get('between', 0),
           'ratchet': ratchet(g), 'hardware': hardware(g, rows, labels), 'marks': moments(g, rows, when),
           'measures': [h for h in g.H if h.get('kind') == 'press_measure'],
           'rtt_ms': quantile(rtt, 0.5) / 1e3 if rtt else None, 'rtt_p95_ms': quantile(rtt, 0.95) / 1e3 if rtt else None,
           'sound_cuts': sum(x[1] for x in g.sound), 'decoder': g.t12, 'faults': len(g.faults),
           'acks_more': last_of(g, 'acks_more'), 'acks_refused': last_of(g, 'acks_refused'), 'told': last_of(g, 'told'),
           'green': last_of(g, 'green'), 'odd': []}
    # What the Vita added up against what the lines add up to.
    if g.end:
        said, here = int(g.end.get('rtt_n', 0) or 0), sum(x[1] for x in g.rtt)
        if said and abs(said - here) > 12:
            out['odd'].append('%d round trips said at the end, %d in the lines' % (said, here))
        if 'pictures' in g.end and abs(int(g.end['pictures']) - len(g.R)) > 2:
            out['odd'].append('%s pictures said at the end, %d records' % (g.end['pictures'], len(g.R)))
        if 'marks' in g.end and len(out['marks']) == 0 and int(g.end['marks']) > 0 and launch.games[0] is g:
            out['odd'].append('%s moments marked, none in the lines' % g.end['marks'])
    if g.R:
        names = sorted(g.R)
        holes = names[-1] - names[0] + 1 - len(names)
        if holes:
            out['odd'].append('%d numbers of pictures without their line' % holes)
        nodraw = len(names) - sum(1 for n in names if n in g.D)
        if nodraw > 0.02 * len(names) + 5:
            out['odd'].append('%d pictures received have no line of the decoder' % nodraw)
    if g.repeated_numbers:
        out['odd'].append('%d records twice' % g.repeated_numbers)
    for part in ('game', 'still'):
        rate, asked = (out[part] or {}).get('rate'), float(g.cfg.get('fps', 60) or 60)
        if rate and rate < 0.92 * asked:
            out['odd'].append('%.0f pictures a second in the %s part, %.0f asked: not to be compared with another game' % (rate, part, asked))
        same = (out[part] or {}).get('same')
        if same and abs(same['off_by']) > 1.5:
            out['odd'].append('the replay is %.1f ms off in the %s part: its "every alignment" figure proves nothing' % (same['off_by'], part))
    return out


# --- the report -------------------------------------------------------------------------------------------

def show(v, form='%.1f', none='-'):
    return none if v is None or (isinstance(v, float) and math.isnan(v)) else form % v


def coverage(launches, notes, all_kinds, out):
    lines = collections.Counter()
    kinds, unknown, levels = collections.Counter(), collections.OrderedDict(), {}
    for l in launches:
        lines.update(l.count)
        kinds.update(l.kinds)
        levels.update(l.levels)
        for k, (n, ex) in l.unknown.items():
            unknown.setdefault(k, [0, ex, l.version])[0] += n
    used = sum(n for k, n in kinds.items() if k.startswith(USED_TEXT) or k[1:2] == '|')
    used += sum(lines[c] for c in 'RDV')
    total = sum(lines.values())
    strange = sum(x[0] for x in unknown.values())
    out('READ')
    out('  %d launches, %d parts, %d games, %d lines: %s' % (
        len(launches), sum(len(l.parts) for l in launches), sum(len(l.games) for l in launches), total,
        ', '.join('%d %s' % (lines[k], k) for k in list(LETTERS) + ['text'])))
    for l in launches:
        if l.sources == 'the current tree':
            out('  %s: no git tag, its lines are compared with the current sources' % l.version)
        for (c, more), n in l.longer.items():
            out('  %s: the header forgets the last %d field%s of its %d %s records, read all the same' % (
                l.version, more, 's' if more > 1 else '', n, c))
    for n in notes:
        out('  ' + n)
    out('  %d lines give the figures below; %d lines of %d other kinds are known and counted (--kinds lists them)' % (
        used, total - used - strange, sum(1 for k in kinds if not k.startswith(USED_TEXT) and k[1:2] != '|')))
    out('NOT KNOWN: %s' % ('nothing' if not unknown else '%d kinds, %d lines. To be read before concluding:' % (len(unknown), strange)))
    for k, (n, ex, v) in sorted(unknown.items(), key=lambda x: -x[1][0])[:40]:
        out('  %6d  %s  %s' % (n, v, ex[:150]))
    strange_keys = sorted({k for l in launches for k in l.keys_unknown})
    if strange_keys:
        out('  fields that no source writes: ' + ', '.join(strange_keys))
    missing = [(l, b) for l in launches for b in l.broken]
    checked = sum(l.counts_checked for l in launches)
    out('MISSING: %s' % ('nothing found' if not missing else ''))
    for l, b in missing:
        out('  %s (%s): %s' % (l.key[0], l.version, b))
    old = sum(1 for l in launches if not l.counts_checked)
    out("  the Vita's own count of its lines: %d checked, %d wrong%s" % (
        checked, sum(l.counts_wrong for l in launches),
        '; %d launches have none (before 0.1.38)' % old if old else ''))
    faults = [(n, k) for k, n in kinds.items() if k in levels]
    out('ERRORS AND WARNINGS: %d kinds, %d lines' % (len(faults), sum(n for n, _ in faults)))
    for n, k in sorted(faults, reverse=True)[:None if all_kinds else 25]:
        out('  %6d  %-7s  %s' % (n, levels[k], k))
    if all_kinds:
        out('EVERY KIND')
        for k, n in kinds.most_common():
            out('  %7d  %s' % (n, k))


def name_of(x):
    c = x['cfg']
    return '%s %s %s, %s fps, %s Mbit/s' % (x['version'], c.get('path', ''), c.get('res', ''), c.get('fps', ''),
                                            show(int(c.get('bitrate_kbps', 0) or 0) / 1000.0, '%g'))


def report(x, number, out):
    out('')
    out('GAME %d  %s  launched %s, %.1f min, ended by: %s' % (number, name_of(x), x['launched'], x['seconds'] / 60, x['end']))
    for odd in x['odd']:
        out('  DOES NOT ADD UP: ' + odd)
    for part in ('game', 'still'):
        f = x[part]
        if not f:
            continue
        out('  %s: %d pictures, %.1f min, %.1f a second, %.1f KB each' % (
            'in play' if part == 'game' else 'a still menu of the console', f['pictures'], f['minutes'], f['rate'], f['kb']))
        if 'delay' in f:
            out('    delay %.1f ms on average, %.1f median, %.1f for one in twenty' % (f['delay'], f['median'], f['p95']))
            out('      = arrival %.1f + queue %.1f + decoder %.1f + refresh %.1f + behind another picture %.1f (%.0f %% of them)' % (
                f['arrive'], f['queue'], f['decode'], f['refresh'], f['behind'], 100 * f['behind_share']))
            s = f.get('same')
            if s:
                out('    over every alignment %.1f ms (%.1f to %.1f), %.1f pauses a minute (the replay is %+.1f ms from the real one)' % (
                    s['delay'], s['least'], s['most'], s['pauses'], s['off_by']))
        else:
            out('    no delay: this log has no time of the screen')
        out('    a minute: %s pauses, %s pictures not shown, %.1f gaps above 33 ms between two arrivals' % (
            show(f.get('pauses')), show(f.get('skipped')), f['gaps']))
    if not x['game'] and not x['still']:
        out('  too short to be judged (%d pictures)' % x['pictures'])
    out('  pictures: %d never came, %d came damaged (from %s), longest cut %d%s' % (
        x['lost'], x['damaged'], x['lost_how'], x['longest_cut'],
        '' if x['green'] is None else '; %d seen green' % x['green']))
    r = x['ratchet']
    if r:
        text = '  bitrate asked by the console: %d kbit/s at the start, %d at the end, %d at the least; ' % (r['start'], r['end'], r['least'])
        if r['falls']:
            text += '%d falls, %d of them with 1 %% or more reported lost just before; the first after %.0f s (%.1f %% reported)' % (
                r['falls'], r['after_reports'], r['first_fall_s'], r['first_share'])
        else:
            text += 'no fall'
        out(text)
        out('  packets: %d, %d lost, %d reported; worst ten seconds %.1f %%' % (r['packets'], r['lost'], r['reported'], r['worst_10s']))
    h = x['hardware']
    out('  link: signal %s %% (least %s), round trip %s ms (one in twenty %s), %d cuts of the sound' % (
        show(h.get('signal'), '%.0f'), show(h.get('signal_least'), '%d'), show(x['rtt_ms']), show(x['rtt_p95_ms']), x['sound_cuts']))
    if x['acks_more'] is not None:
        out('  answers of the console: %d with more than a number, %d refused, %d messages known to be there by them' % (
            x['acks_more'], x['acks_refused'] or 0, x['told'] or 0))
    if 'points' in h:
        out('  processor: %.0f points of a core (%s); cores %s' % (
            h['points'], ', '.join('%s %.0f' % (k, v) for k, v in list(h['threads'].items())[:7]), ' '.join('%.0f' % c for c in h['cores'])))
    out('  clocks %s, battery %s %%/h' % (h.get('clocks', '-'), show(h.get('battery'))))
    t = x['decoder']
    if t.get('foretold'):
        out('  foretold decoder: %d waits, %s there at the first question, %.1f questions a picture' % (
            t['foretold'], show(100.0 * t['at_first'] / t['foretold'], '%.0f %%') if 'at_first' in t else '?',
            t.get('polls', 0) / max(1, t.get('polled', 1))))
    for m in x['measures']:
        out('  Measure delay: %s, %s presses, median %s ms, average %s, %s to %s (PS5 and network %s, Vita %s)' % (
            m.get('result'), m.get('n'), m.get('total_ms'), m.get('mean_ms', '-'), m.get('min_ms'), m.get('max_ms'),
            m.get('ps5_net_ms'), m.get('vita_ms')))
    for us, s in x['sets']:
        out('  changed at %.0f s: %s' % ((us - x['cfg']['us']) / 1e6, s))
    for m in x['marks']:
        out('  MOMENT %s, at %.0f s; in the 15 s before: %d pauses (longest %d refreshes), worst delay %s ms, %d pictures lost, '
            '%d damaged, %d green, %d cuts of the sound, %d packets lost, signal %s, target %s' % (
                m['n'], m['s'], m['pauses'], m['longest_refreshes'], show(m['worst_delay'], '%.0f'), m['lost'], m['damaged'],
                m['green'], m['sound_cuts'], m['packets_lost'], show(m['signal_least'], '%d'), ' to '.join(map(str, m['target'])) or '-'))
        for line in m['lines']:
            out('      ' + line[:150])


def summary(x, name):
    """What is kept of a game as a reference: figures, no date, no name."""
    f = x['game']
    keep = {'name': name, 'version': x['version'], 'mbit': int(x['cfg'].get('bitrate_kbps', 0)) / 1000.0,
            'res': x['cfg'].get('res'), 'fps': x['cfg'].get('fps'), 'minutes': round(f['minutes'], 1), 'kb': round(f['kb'], 1)}
    for k in ('delay', 'arrive', 'queue', 'decode', 'behind', 'pauses', 'gaps'):
        if f.get(k) is not None:
            keep[k] = round(f[k], 1)
    if f.get('same') and abs(f['same']['off_by']) <= 1.5:   # else the replay does not hold: no figure
        keep['same'] = round(f['same']['delay'], 1)
    return keep


def compare(games, references, out):
    lines = [summary(x, 'game %d' % (i + 1)) for i, x in enumerate(games)
             if x['game'] and 'delay' in x['game'] and x['game']['rate'] >= 0.92 * float(x['cfg'].get('fps', 60) or 60)]
    if not lines:
        return
    out('')
    out('IN PLAY, THE SAME RULES FOR ALL (ms; the best first, by the delay over every alignment: the one to compare)')
    out('  %-34s %-7s %5s %5s %5s | %5s %6s | %6s %5s %6s %6s | %6s %5s' % (
        '', 'version', 'Mbit', 'min', 'KB', 'every', 'played', 'arrive', 'queue', 'decode', 'behind', 'pauses', 'gaps'))
    for s in sorted(lines + references, key=lambda s: s.get('same', 999)):
        out('  %-34s %-7s %5s %5s %5s | %5s %6s | %6s %5s %6s %6s | %6s %5s' % (
            s['name'][:34], s['version'], show(s['mbit'], '%g'), s['minutes'], s['kb'], s.get('same', '-'), s.get('delay', '-'),
            s.get('arrive', '-'), s.get('queue', '-'), s.get('decode', '-'), s.get('behind', '-'), s.get('pauses', '-'), s.get('gaps', '-')))
    differing = collections.defaultdict(set)
    for x in games:
        for k, v in x['cfg'].items():
            if k not in ('us', 'kind', 'gen', 'start_cause'):
                differing[k].add(v)
    differing = [k for k, v in differing.items() if len(v) > 1]
    if differing:
        usual = {k: collections.Counter(x['cfg'].get(k, '-') for x in games).most_common(1)[0][0] for k in differing}
        out('')
        out('SETTINGS. Most games: ' + ' '.join('%s=%s' % kv for kv in usual.items()))
        for i, x in enumerate(games):
            own = ['%s=%s' % (k, x['cfg'].get(k, '-')) for k in differing if x['cfg'].get(k, '-') != usual[k]]
            out('  game %d: %s' % (i + 1, ' '.join(own) or 'the same'))


def main(argv=None, out=print):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('logs', nargs='+')
    ap.add_argument('--kinds', action='store_true', help='list every kind of line')
    ap.add_argument('--json', help='write the figures there')
    ap.add_argument('--keep', metavar='NAME', help='keep the longest game read as a reference (no date, no name of a place)')
    ap.add_argument('--references', default=REFERENCES)
    args = ap.parse_args(argv)
    launches, notes = gather(args.logs)
    games = []
    for l in launches:
        read(l)
        for g in l.games:
            if g.R or g.end is None:
                games.append(judge(g, l))
        for g in l.games:       # a day of logs does not fit in memory
            g.R = g.D = g.V = {}
            g.S = g.T = []
    coverage(launches, notes, args.kinds, out)
    for i, x in enumerate(games):
        report(x, i + 1, out)
    references = []
    if os.path.exists(args.references):
        with open(args.references, encoding='utf-8') as f:
            references = json.load(f)
    if args.keep:
        best = max((x for x in games if x['game'] and 'delay' in x['game']), key=lambda x: x['game']['minutes'], default=None)
        if best is None:
            out('no game long enough to be kept')
            return 1
        references = [r for r in references if r['name'] != args.keep] + [summary(best, args.keep)]
        with open(args.references, 'w', encoding='utf-8') as f:
            json.dump(references, f, indent=1)
            f.write('\n')
    compare(games, references, out)
    if args.json:
        with open(args.json, 'w', encoding='utf-8') as f:
            json.dump(games, f, indent=1, default=list)
    return 0


if __name__ == '__main__':
    sys.exit(main())

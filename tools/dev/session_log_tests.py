#!/usr/bin/env python3
"""Tests of session_log.py, on logs made up here: figures known in advance, then a line taken out, a line
nobody writes, parts in disorder. Run by every build.

    python3 tools/dev/session_log_tests.py
"""
import json
import os
import random
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import session_log as sl  # noqa: E402

T = 16683.4          # a refresh, in us
FIRST = 100          # the first refresh of the stream
SECONDS = 150
LOST, TORN, LATE = 3000, 4000, 5000   # a picture that never comes, a damaged one, one shown a refresh late
MENU = (5400, 5700)  # VitaPlay's menu is open between these two pictures
MARK = 6000

HEADER = """# VitaPlay session log, format 5, part %d
# app=VitaPlay version=0.1.0 commit=000000000000 branch=none dirty=0 built=2000-01-01T00:00:00Z title=VPLY00001
# launched=2000-01-01 00:00:00 (Vita local time). Times are the process clock in microseconds.
# R|<seq>|<us>|<first_packet_us>|<bytes>|<corrupt>|<queued>|<wait_us>|<dropped>|<qp>|<deblock>|<number>  frame
# D|<seq>|<start_us>|<dur_us>|<since_prev_us>|<outputs>|<out_seq>|<held>|<pulled>  decoder call
# V|<seq>|<us>|<fresh>|<draw_us>|<gpu_wait_us>|<swap_us>|<vcount>|<scan_us>|<direct>  picture put on screen
"""


def made_up():
    """The lines of a launch with one game of 150 s: every picture takes 5 ms to arrive, waits 0.2 ms, is
    decoded in 10 ms and is on the screen 31.4 ms after its first packet."""
    timed = []

    def add(us, line):
        timed.append((us, len(timed), line))
    add(1000, 'H|1000|kind=launch|app=VitaPlay|title=VPLY00001|version=0.1.0|log_profile=full|import=not_needed|import_bytes=0')
    add(2000, '[DEBUG] 2000 Starting to draw UI')
    start = int(FIRST * T) - 50000
    add(start, 'H|%d|kind=stream_start|gen=1|path=lan|console=ps5|res=960x540|fps=60|bitrate_kbps=10000|display_mode=1|'
        'fast_display=0|direct=1|loss_reports=0' % start)
    vcount = 65000   # wraps during the game
    seq = 0
    for k in range(SECONDS * 60):
        if k == LOST:
            continue
        seq += 1
        first = (FIRST + k) * T + 2000
        size = 10240 if k % 2 else 12288
        add(first + 5000, 'R|%d|%d|%d|%d|%d|0|0|0|30|-1|%d' % (seq, first + 5000, first, size, k == TORN, (65530 + k) % 65536))
        add(first + 15200, 'D|%d|%d|10000|16683|1|%d|0|0' % (seq, first + 5200, seq))
        late = 1 if k == LATE else 0
        if k == LATE + 1:     # the one after is shown in its place: nothing waits behind
            continue
        shown = (FIRST + k + 2 + late) * T
        add(shown - 500, 'V|%d|%d|1|300|0|20|%d|500|1' % (seq, shown - 500, (vcount + k + 2 + late) % 65536))
    target = 9708
    for s in range(SECONDS):
        us = start + 900000 + s * 1000000
        lost = 20 if s == 100 else 0
        if s == 102:
            target = 9500
        add(us, '[CHIAKI] %d D CONGESTION/LOSS received=%d raw_lost=%d fec_recovered=0 reported_precap=%d reported=%d '
            'hidden=0 mode=all win10s_pm=0 max_gap_ms=201' % (us, 980, lost, lost, lost))
        add(us + 10, '[DEBUG] %d PIPE/CONSOLE quality_win=1 quality_total=%d quality_last_ms=3 rtt_msgs_win=0 rtt_range_n=0 '
            'rtt=0 rtt_min=0 rtt_max=0 target_bitrate=%d upstream_bitrate=0 upstream_loss=0 loss=0 ignored_win=0 '
            'ignored_total=0 types=[] ts_win=0 ts_total=0 ts_gap_ms=-' % (us + 10, s, target * 1000))
        add(us + 20, '[DEBUG] %d PIPE/NETRTT win_n=5 skipped=0 total=%d win_us=[4000,4100,4200,4300,9000] recent_med_us=4200 '
            'senkusha_us=4000' % (us + 20, 5 * s + 5))
        add(us + 30, 'S|%d|in_fps=60|disp_fps=60|rssi=%d|battery=80|arm_mhz=333|gpu_mhz=111|log_dropped=0|green=0|acks_more=2|'
            'acks_refused=0|told=1' % (us + 30, 50 if s == 99 else 90))
        add(us + 40, 'T|%d|span_us=1000000|cores=200000,100000,100000,300000|receive=100000|decode=50000' % (us + 40))

    def at(k):
        return int((FIRST + k) * T)
    add(at(MENU[0]), '[DEBUG] %d MENU/OPEN' % at(MENU[0]))
    add(at(MENU[1]), '[DEBUG] %d MENU/PRESS ps' % at(MENU[1]))
    add(at(MARK), '[DEBUG] %d MENU/OPEN' % at(MARK))
    add(at(MARK) + 2000000, '[DEBUG] %d MENU/MARK n=1' % (at(MARK) + 2000000))
    add(at(MARK) + 2000010, 'H|%d|kind=mark|n=1|menu_open_ms=2000|target_kbps=9708|rssi=90' % (at(MARK) + 2000010))
    end = start + SECONDS * 1000000 + 100000
    timed = [x for x in timed if x[0] < end]
    add(end, 'H|%d|kind=stream_end|gen=1|reason=User stopped|code=1|streamed=1|user_stop=1|duration_s=%d|rtt_n=%d|'
        'pictures=%d|green=0|marks=1' % (end, SECONDS, 5 * SECONDS, sum(1 for x in timed if x[2][0] == 'R')))
    lines = [x[2] for x in sorted(timed)]
    count = {c: sum(1 for x in lines if x.startswith(c + '|')) for c in 'RDVSTH'}
    lines.append('H|%d|kind=log_counts|when=stream_end|r=%d|d=%d|v=%d|s=%d|t=%d|h=%d|text=%d|dropped=0' % (
        end + 10, *(count[c] for c in 'RDVSTH'), sum(1 for x in lines if x[1:2] != '|')))
    return lines


def write(folder, name, lines, part=1, last=True):
    path = os.path.join(folder, name)
    with open(path, 'w', encoding='utf-8') as f:
        f.write(HEADER % part + '\n'.join(lines) + ('\n' if last else ''))
    return path


def run(*args):
    out = []
    code = sl.main(['--references', '/nonexistent'] + list(args), out=out.append)
    return code, '\n'.join(out)


def near(a, b, within, what):
    assert abs(a - b) <= within, '%s: %r, %r expected' % (what, a, b)


def test_figures(folder, lines):
    path, js = write(folder, 'a.txt', lines), os.path.join(folder, 'o.json')
    code, text = run('--json', js, path)
    assert code == 0
    assert 'NOT KNOWN: nothing' in text and 'MISSING: nothing found' in text, text
    assert '1 checked, 0 wrong' in text and 'DOES NOT ADD UP' not in text, text
    with open(js, encoding='utf-8') as f:
        x, = json.load(f)
    g = x['game']
    near(g['delay'], 31.37, 0.05, 'delay')
    near(g['arrive'], 5.0, 0.01, 'arrival')
    near(g['queue'], 0.2, 0.01, 'queue')
    near(g['decode'], 10.0, 0.01, 'decoder')
    near(g['refresh'], 16.17, 0.05, 'refresh')
    near(g['behind'], 0.0, 0.01, 'behind another')
    near(g['arrive'] + g['queue'] + g['decode'] + g['refresh'] + g['behind'], g['delay'], 0.02, 'the parts make the whole')
    near(g['same']['delay'], 15.2 + 1.5 + T / 2000, 1.0, 'over every alignment')
    near(g['same']['most'] - g['same']['least'], T / 1000 * 11 / 12, 0.3, 'best and worst alignment')
    near(g['rate'], 60, 0.5, 'pictures a second')
    assert x['lost'] == 1 and x['damaged'] == 1 and x['lost_how'] == "the console's numbers", x
    near(g['pauses'] * g['minutes'], 2, 0.01, 'pauses: the lost one and the late one')
    # The two menus are left out: 5 s + 1.8 s, 2 s + 1.8 s, and the first 4 s.
    near(x['aside'] / 59.94, 6.8 + 3.8 + 4.0, 0.4, 'seconds left aside')
    r = x['ratchet']
    assert r['falls'] == 1 and r['after_reports'] == 1 and r['start'] == 9708 and r['end'] == 9500, r
    near(r['first_share'], 2.0, 0.01, 'share reported')
    assert x['rtt_ms'] == 4.2 and x['hardware']['signal_least'] == 50
    near(x['hardware']['points'], 15, 0.01, 'processor')
    mark, = x['marks']
    assert mark['n'] == '1' and mark['lost'] == 0 and mark['damaged'] == 0 and mark['pauses'] == 0, mark
    near(mark['s'], MARK * T / 1e6, 0.1, 'moment')
    assert mark['signal_least'] == 50 and mark['longest_refreshes'] == 1, mark
    return text


def test_parts(folder, lines):
    half = len(lines) // 2
    b = write(folder, 'b-part2.txt', lines[half:], 2)
    a = write(folder, 'z.txt', lines[:half])
    again = write(folder, 'again.txt', lines[:half])
    _, text = run(b, a, again, a)
    assert '1 launches, 2 parts, 1 games' in text and 'MISSING: nothing found' in text, text
    assert 'the same part twice, read once' in text, text
    _, text = run(b)
    assert 'part 1 of 2 is not here' in text and 'the Vita wrote' in text, text
    other = write(folder, 'other.txt', lines[:10] + ['[DEBUG] 1 Starting to draw UI'] + lines[10:half])
    _, text = run(a, other)
    assert 'NOT THE SAME LINES' in text, text


def test_nothing_goes_unseen(folder, lines):
    rng = random.Random(3)
    for letter in 'RDVST[':
        k = rng.choice([i for i, x in enumerate(lines) if x.startswith(letter) and 'kind=' not in x and 'MENU' not in x])
        _, text = run(write(folder, 'c.txt', lines[:k] + lines[k + 1:]))
        assert 'the Vita wrote' in text and '1 checked, 1 wrong' in text, (letter, text)
    odd = lines[:50] + ['[DEBUG] 1700000 ZORGLUB/NEW something=1', 'H|1700001|kind=zorglub|a=1', 'hello',
                        'S|1700002|zorglub=1'] + lines[50:]
    _, text = run(write(folder, 'd.txt', odd))
    assert 'NOT KNOWN: 3 kinds, 3 lines' in text and text.count('ZORGLUB') == 1 and 'fields that no source writes: zorglub' in text, text
    first = next(i for i, x in enumerate(lines) if x.startswith('R|'))
    broken = lines[:first] + ['R|x|1|2', 'R|1|2', 'S|no time'] + lines[first:]
    _, text = run(write(folder, 'e.txt', broken))
    assert 'something else than numbers' in text and 'R record of' in text and 'S record without its time' in text, text
    k = len(lines) // 2
    _, text = run(write(folder, 'f.txt', lines[:k], last=False))
    assert 'stops inside a line' in text and 'the last stream has no end line' in text, text
    hole = [x for x in lines if not (x.startswith('S|') and 60e6 < int(x.split('|')[1]) < 65e6)]
    _, text = run(write(folder, 'g.txt', hole))
    assert '1 times more than 1.6 s' in text, text
    dropped = [x.replace('log_dropped=0', 'log_dropped=7') if x.startswith('S|') else x for x in lines]
    _, text = run(write(folder, 'h.txt', dropped))
    assert 'left out 7 lines' in text, text


def test_same_rules(folder, lines):
    slow = [x for x in lines if x[:2] not in ('R|', 'D|', 'V|') or int(x.split('|')[1]) % 2]
    _, text = run(write(folder, 'i.txt', slow))
    assert 'not to be compared with another game' in text and 'IN PLAY, THE SAME RULES' not in text, text
    path, kept = write(folder, 'a.txt', lines), os.path.join(folder, 'kept.json')
    out = []
    assert sl.main(['--references', kept, '--keep', 'a good link', path], out=out.append) == 0
    out = []
    sl.main(['--references', kept, path], out=out.append)
    table = [x for x in out if 'a good link' in x]
    with open(kept, encoding='utf-8') as f:
        saved = f.read()
    assert len(table) == 1 and '2000-01-01' not in saved, (table, saved)


def test_shapes():
    names = list(sl.strings_of('a("x %d" PRIu64 " y", 1); /* "no" */ // "no"\nb("recv failed: " SOME_FMT, e); c(\'"\', "k\\n%" PRIu64 "|");'))
    assert names == ['x %d%s y', 'recv failed: %s', 'k\n%s|'], names
    shape = sl.Shape('WIFI rssi=%3d, %u %% of %s (0x%08x)')
    assert shape.writes('WIFI rssi= 42, 5 % of it (0xdeadbeef)') and not shape.writes('WIFI rssi=42')


def main():
    lines = made_up()
    with tempfile.TemporaryDirectory() as folder:
        test_shapes()
        test_figures(folder, lines)
        test_parts(folder, lines)
        test_nothing_goes_unseen(folder, lines)
        test_same_rules(folder, lines)
    print('session_log_tests: all passed')


if __name__ == '__main__':
    main()

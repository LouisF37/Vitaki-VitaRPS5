#!/usr/bin/env python3
"""Keeps the Releases page of GitHub as docs/history/versions.json and CHANGELOG.md say it: one page per
version, each with why it was made, what it brought, what its tests showed, the same in French, links to the
versions around it, its full notes and how to install it.

    python3 tools/dev/release_pages.py                  # says what would change, changes nothing
    python3 tools/dev/release_pages.py --apply          # changes it
    python3 tools/dev/release_pages.py --title 0.1.28   # for the automatic build: the title of a version,
    python3 tools/dev/release_pages.py --body 0.1.28    # and its text (exit 1 when it has no entry yet)

The builds publish the files; this only writes titles and texts. No version, tag or file is ever deleted.
Needs the GitHub CLI (`gh`). After VitaMoon's script of the same name.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import history

# The card of the Vita has seven lines of about 65 characters.
VITA_LINE_MAX = 440
DOCS = history.WEB + '/blob/HEAD/docs/'


def gh(*args):
    out = subprocess.run(['gh'] + list(args), capture_output=True, text=True, encoding='utf-8')
    if out.returncode != 0:
        sys.exit('gh %s: %s' % (' '.join(args)[:200], out.stderr.strip()))
    return out.stdout


def releases(repo):
    pages, page = [], 1
    while True:
        got = json.loads(gh('api', 'repos/%s/releases?per_page=100&page=%d' % (repo, page)))
        pages += got
        if len(got) < 100:
            return {r['tag_name']: r for r in pages}
        page += 1


def patch(repo, release, fields):
    with tempfile.NamedTemporaryFile('w', suffix='.json', encoding='utf-8', delete=False) as f:
        json.dump(fields, f)
    try:
        gh('api', '-X', 'PATCH', 'repos/%s/releases/%d' % (repo, release['id']), '--input', f.name)
    finally:
        os.unlink(f.name)


def same_text(text):
    """GitHub may give a text back with other line ends."""
    return (text or '').replace('\r\n', '\n').strip()


def unwrap(text):
    """One line per paragraph or list item: GitHub shows every line break of a release's text."""
    out, code = [], False
    for line in text.split('\n'):
        if line.startswith('```'):
            code = not code
        starts = re.match(r'\s*([-*|>#]\s|\*\*|\d+\.|```|<)', line) or not line.strip()
        if code or starts or not out or not out[-1].strip() or re.match(r'\s*(#|\||```)', out[-1]):
            out.append(line)
        else:
            out[-1] += ' ' + line.strip()
    return '\n'.join(out)


def absolute(section):
    """The links of the changelog to the repository's files, from the Releases page."""
    base = history.WEB + '/blob/HEAD/'
    return re.sub(r'\]\((?!https?://|#)([^)]+)\)', lambda m: '](' + base + m.group(1) + ')', section)


def title(entry):
    return 'VitaPlay %s \u00b7 %s' % (entry['version'], entry['title']['en'])


def beta_after(entries, i):
    """The version that holds this step whole."""
    return next((e for e in entries[i:] if e['status'] in ('beta', 'current')), entries[-1])


def advice(entries, i):
    e, newest = entries[i], entries[-1]
    link = lambda x: '[%s](%s)' % (x['version'], history.release_link(x['version']))
    if e['status'] == 'broken':
        return '> [!WARNING]\n> This version crashes after connecting. To play, take the newest one, %s.' % link(newest)
    if e['status'] == 'step':
        whole = beta_after(entries, i)
        if e['stage'] == 'foundations':
            return '> [!NOTE]\n> Kept for the record. To play, take the newest version, %s.' % link(newest)
        more = '' if whole is newest else ' To play, take the newest version, %s.' % link(newest)
        return '> [!NOTE]\n> A step: %s holds all of it.%s' % (link(whole), more)
    if e is not newest:
        return '> [!NOTE]\n> Kept for the record. To play, take the newest version, %s.' % link(newest)
    return None


def vita_line(entry):
    """What the app shows under "What's new" (vita/src/update_info.c): plain text on one line, invisible on
    the page."""
    text = '%s. %s' % (entry['title']['en'].rstrip('.'), entry['brought']['en'])
    text = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', text)
    text = re.sub(r'[*`]', '', text)
    text = re.sub(r'\s+', ' ', text).replace('-->', '').strip()
    if len(text.encode('utf-8')) > VITA_LINE_MAX:
        cut = text.encode('utf-8')[:VITA_LINE_MAX].decode('utf-8', 'ignore')
        end = max(cut.rfind('. '), cut.rfind('; '))
        text = cut[:end + 1].rstrip(';') if end > VITA_LINE_MAX // 2 else cut[:cut.rfind(' ')] + '...'
    return '<!-- vita: %s -->' % text


def body(entries, i):
    e = entries[i]
    link = lambda v, text: '[%s](%s)' % (text, history.release_link(v))
    around = []
    if i > 0:
        around.append(link(entries[i - 1]['version'], '\u2190 ' + entries[i - 1]['version']))
    if i + 1 < len(entries):
        around.append(link(entries[i + 1]['version'], entries[i + 1]['version'] + ' \u2192'))
    around.append('[The whole journey](%sHISTORY.md)' % DOCS)
    around.append('[The guide](%sGUIDE.md)' % DOCS)
    parts = ['%s \u00b7 %s' % (history.date_text(e['date'], 'en'), ' \u00b7 '.join(around))]
    if advice(entries, i):
        parts.append(advice(entries, i))
    parts += history.paragraphs(e, 'en')
    parts.append('**To install it:** copy `VitaPlay-%s.vpk` to the Vita and open it with VitaShell. It installs next to '
                 'VitaRPS5 without changing it.%s' % (e['version'], '' if e['version'] in ('0.1.1', '0.1.2') else
                                                      ' The `-symbols.elf` file only serves to read a crash report.'))
    parts.append('<details>\n<summary>En fran\u00e7ais : %s</summary>\n\n%s\n\n[Tout le parcours](%sHISTORIQUE.md) \u00b7 '
                 '[Le guide](%sGUIDE-FR.md)\n\n</details>'
                 % (e['title']['fr'], '\n\n'.join(history.paragraphs(e, 'fr')), DOCS, DOCS))
    parts.append('<details%s>\n<summary>Full notes</summary>\n\n%s\n\n</details>'
                 % (' open' if i + 1 == len(entries) else '', unwrap(absolute(history.changelog_section(e['version'])))))
    parts.append(vita_line(e))
    return '\n\n'.join(parts) + '\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--repo', default=history.REPO)
    ap.add_argument('--apply', action='store_true', help='change GitHub (otherwise only say what would change)')
    ap.add_argument('--title', metavar='VERSION')
    ap.add_argument('--body', metavar='VERSION')
    args = ap.parse_args()

    entries = history.load()
    asked = args.title or args.body
    if asked:
        i = next((i for i, e in enumerate(entries) if e['version'] == asked), None)
        if i is None:
            return 1
        print(title(entries[i]) if args.title else body(entries, i))
        return 0

    pages = releases(args.repo)
    for i, e in enumerate(entries):
        page = pages.pop(history.TAG + e['version'], None)
        if page is None:
            print('%s: not published yet' % e['version'])
            continue
        wanted = {'name': title(e), 'body': body(entries, i)}
        if (page['name'], same_text(page['body'])) != (wanted['name'], same_text(wanted['body'])):
            print('%s: page rewritten' % e['version'])
            if args.apply:
                patch(args.repo, page, wanted)
    for tag in pages:
        print('%s: a page without an entry in versions.json' % tag)
    print('done' if args.apply else 'nothing changed on GitHub (add --apply)')
    return 0


if __name__ == '__main__':
    sys.exit(main())

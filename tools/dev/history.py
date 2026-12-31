#!/usr/bin/env python3
"""Keeps the history of every version in one place (docs/history/versions.json) and writes the pages
made from it:

    python3 tools/dev/history.py            # writes docs/HISTORY.md, docs/HISTORIQUE.md and the list
                                            # at the top of CHANGELOG.md
    python3 tools/dev/history.py --check    # changes nothing; an error when a page is not up to date, a
                                            # version lacks its entry or its changelog section, or a link
                                            # between the documents is broken

The pages under Releases are made from the same entries by release_pages.py. After VitaMoon's script of
the same name.
"""
import json
import os
import re
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
REPO = 'LouisF37/VitaPlay'
WEB = 'https://github.com/' + REPO
TAG = 'vitaplay-v'
FIRST = 'e0a2fe8'   # VitaRPS5 4.2.2, the commit VitaPlay starts from
MONTHS = {
    'en': ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October',
           'November', 'December'],
    'fr': ['janvier', 'février', 'mars', 'avril', 'mai', 'juin', 'juillet', 'août', 'septembre', 'octobre',
           'novembre', 'décembre'],
}
WORDS = {
    'en': {'head': '| Version | Date | In a word | |', 'why': 'Why', 'brought': 'What it brought',
           'showed': 'What it showed', 'notes': 'full notes', 'get': 'download', 'code': 'code changes', 'colon': ':'},
    'fr': {'head': '| Version | Date | En un mot | |', 'why': 'La réflexion', 'brought': 'Ce qu\'elle apporte',
           'showed': 'Ce qu\'elle a montré', 'notes': 'notes complètes', 'get': 'télécharger',
           'code': 'changements du code', 'colon': ' :'},
}
# What a version is worth to someone who would install it.
STATUS = {
    'broken': {'en': 'do not install', 'fr': 'ne pas installer'},
    'step': {'en': 'step', 'fr': 'étape'},
    'beta': {'en': 'beta', 'fr': 'bêta'},
    'current': {'en': 'the one to try', 'fr': 'celle à essayer'},
}
STAGES = {
    'beta3': {'en': 'Beta 3 and after: a bitrate that lasts, and the real screen',
              'fr': 'Bêta 3 et la suite : un débit qui tient, et le vrai écran'},
    'redesign': {'en': 'The redesign: new measures, new menus', 'fr': 'La refonte : nouvelles mesures, nouveaux menus'},
    'beta2': {'en': 'Beta 2: talking to the PS5', 'fr': 'Bêta 2 : parler à la PS5'},
    'beta1': {'en': 'Beta 1: the way to the screen', 'fr': 'Bêta 1 : le chemin jusqu\'à l\'écran'},
    'foundations': {'en': 'The foundations: an app of its own', 'fr': 'Les fondations : une appli à part'},
}


def path(*parts):
    return os.path.join(ROOT, *parts)


def read(name):
    with open(path(name), encoding='utf-8') as f:
        return f.read()


def load():
    """Every published version, the oldest first."""
    return json.loads(read('docs/history/versions.json'))


def date_text(iso, lang):
    y, m, d = (int(p) for p in iso.split('-'))
    return '%d%s %s %d' % (d, 'er' if lang == 'fr' and d == 1 else '', MONTHS[lang][m - 1], y)


def heading(entry):
    return '%s (%s)' % (entry['version'], entry['date'])


def anchor(text):
    """The anchor GitHub gives to a heading."""
    return re.sub(r'[^\w\- ]', '', text.lower()).replace(' ', '-')


def changelog_section(version):
    m = re.search(r'^## %s(?=[ \t]|$)[^\n]*\n(.*?)(?=^## |\Z)' % re.escape(version), read('CHANGELOG.md'), re.M | re.S)
    return m.group(1).strip() if m else None


def release_link(version):
    return '%s/releases/tag/%s%s' % (WEB, TAG, version)


def compare_link(entries, i):
    before = TAG + entries[i - 1]['version'] if i else FIRST
    return '%s/compare/%s...%s%s' % (WEB, before, TAG, entries[i]['version'])


def entry_title(e, lang):
    return '%s%s %s' % (e['version'], WORDS[lang]['colon'], e['title'][lang])


def table(entries, lang):
    lines = [WORDS[lang]['head'], '|---|---|---|---|']
    for e in reversed(entries):
        strong = '**' if e['status'] in ('beta', 'current') else ''
        lines.append('| [%s%s%s](#%s) | %s | %s | %s |' % (
            strong, e['version'], strong, anchor(entry_title(e, lang)), date_text(e['date'], lang), e['title'][lang],
            STATUS[e['status']][lang]))
    return '\n'.join(lines)


def paragraphs(e, lang):
    w = WORDS[lang]
    return ['**%s%s** %s' % (w[field], w['colon'], e[field][lang]) for field in ('why', 'brought', 'showed')
            if e[field][lang]]


def versions(entries, lang):
    w = WORDS[lang]
    out, last = [], None
    for i in reversed(range(len(entries))):
        e = entries[i]
        if e['stage'] != last:
            last = e['stage']
            out.append('### %s\n' % STAGES[last][lang])
        out.append('#### %s\n' % entry_title(e, lang))
        links = ['[%s](%s)' % (w['get'], release_link(e['version'])),
                 '[%s](../CHANGELOG.md#%s)' % (w['notes'], anchor(heading(e))),
                 '[%s](%s)' % (w['code'], compare_link(entries, i))]
        out.append('%s · **%s** · %s\n' % (date_text(e['date'], lang), STATUS[e['status']][lang], ' · '.join(links)))
        out += [p + '\n' for p in paragraphs(e, lang)]
    return '\n'.join(out).rstrip('\n')


def changelog_list(entries):
    """One line per stage, every version a link to its section."""
    lines, last = [], None
    for e in reversed(entries):
        link = '[%s](#%s)' % (e['version'], anchor(heading(e)))
        if e['stage'] != last:
            last = e['stage']
            lines.append('- **%s**: %s' % (STAGES[last]['en'].split(':')[0], link))
        else:
            lines[-1] += ', ' + link
    return '\n'.join(lines)


def between(text, mark, content, where):
    pattern = re.compile(r'(<!-- %s -->\n).*?(<!-- /%s -->)' % (mark, mark), re.S)
    if len(pattern.findall(text)) != 1:
        sys.exit('%s: the marks <!-- %s --> are missing' % (where, mark))
    return pattern.sub(lambda m: m.group(1) + content + '\n' + m.group(2), text)


def inline(text, content, where):
    mark = r'(<!-- current -->).*?(<!-- /current -->)'
    if len(re.findall(mark, text)) != 1:
        raise SystemExit('%s: the marks of the current version are missing' % where)
    return re.sub(mark, lambda m: m.group(1) + content + m.group(2), text)


def pages(entries):
    out = {}
    for name, lang in (('docs/HISTORY.md', 'en'), ('docs/HISTORIQUE.md', 'fr')):
        text = between(read(name), 'table', table(entries, lang), name)
        out[name] = between(text, 'versions', versions(entries, lang), name)
    out['CHANGELOG.md'] = between(read('CHANGELOG.md'), 'versions', changelog_list(entries), 'CHANGELOG.md')
    # The version to try, where the front page and the guides name it: it stayed at 0.1.30 for six versions.
    now = next(e for e in entries if e['status'] == 'current')
    out['README.md'] = inline(read('README.md'), '[%s](../../releases/tag/vitaplay-v%s)' % (now['version'], now['version']),
                              'README.md')
    for name, lang in (('docs/GUIDE.md', 'en'), ('docs/GUIDE-FR.md', 'fr')):
        out[name] = inline(read(name), '**%s** (%s)' % (now['version'], date_text(now['date'], lang)), name)
    return out


def version_tags():
    """The versions already published, when this copy of the repository has their tags."""
    got = subprocess.run(['git', '-C', ROOT, 'tag', '-l', TAG + '*'], capture_output=True, text=True)
    return [t[len(TAG):] for t in got.stdout.split()] if got.returncode == 0 else []


def problems(entries):
    known = [e['version'] for e in entries]
    changelog = read('CHANGELOG.md')
    out = ['%s: in versions.json twice' % v for v in set(known) if known.count(v) > 1]
    out += ['%s: published, but no entry in docs/history/versions.json' % v for v in version_tags() if v not in known]
    for i, e in enumerate(entries):
        if e['stage'] not in STAGES or e['status'] not in STATUS:
            out.append('%s: unknown stage or status' % e['version'])
        if '\n## %s\n' % heading(e) not in changelog:
            out.append('%s: no "## %s" in CHANGELOG.md' % (e['version'], heading(e)))
        for field in ('title', 'why', 'brought', 'showed'):
            # What a version showed is only known once it has been played.
            if field == 'showed' and i == len(entries) - 1:
                continue
            out += ['%s: "%s" is empty (%s)' % (e['version'], field, lang) for lang in ('en', 'fr')
                    if not e[field].get(lang)]
    out += ['%s: in CHANGELOG.md but not in versions.json' % m.group(1)
            for m in re.finditer(r'^## (\d\S+) \(', changelog, re.M) if m.group(1) not in known]
    return out


def anchors(name):
    out = set()
    for m in re.finditer(r'^#{1,6} (.+)$', read(name), re.M):
        out.add(anchor(re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', m.group(1)).replace('*', '').replace('`', '').strip()))
    return out


def broken_links():
    """The links between the documents that lead nowhere: a file, or a heading, that is not there."""
    names = [n for n in os.listdir(ROOT) if n.endswith('.md')]
    for base, _, files in os.walk(path('docs')):
        names += [os.path.relpath(os.path.join(base, f), ROOT) for f in files if f.endswith('.md')]
    out = []
    for name in sorted(names):
        text = read(name)
        links = re.findall(r'\]\(([^)\s]+)\)', text) + re.findall(r'(?:src|srcset|href)="([^"]+)"', text)
        for link in links:
            # Pages of GitHub itself, written from the front page.
            if re.match(r'(https?:|mailto:|\.\./\.\./(releases|issues|actions|tree))', link):
                continue
            file, _, part = link.partition('#')
            target = os.path.normpath(os.path.join(os.path.dirname(name), file)) if file else name
            if not os.path.exists(path(target)):
                out.append('%s: %s does not exist' % (name, link))
            elif part and target.endswith('.md') and part not in anchors(target):
                out.append('%s: no heading for %s' % (name, link))
    return out


def main():
    entries = load()
    errors = problems(entries)
    made = pages(entries)
    if '--check' in sys.argv:
        errors += ['%s: not up to date, run python3 tools/dev/history.py' % name
                   for name, text in made.items() if text != read(name)]
        errors += broken_links()
    else:
        for name, text in made.items():
            with open(path(name), 'w', encoding='utf-8') as f:
                f.write(text)
    for e in errors:
        print(e)
    print('history: %d versions, %d errors' % (len(entries), len(errors)))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())

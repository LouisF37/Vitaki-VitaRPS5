#!/usr/bin/env python3
"""Refuses what could tell where, or on what, someone plays: a real Internet address, a network card's
address, a PC's name as Windows makes them, a mail, a dynamic DNS name, a Windows user folder, a console's
default name (PS5-123).

    python3 tools/dev/private_check.py      # run by every build (.github/workflows/vitaplay-build.yml)

The logs people send hold such things. Tests, documents and screenshots use made-up values: the addresses
kept for documentation (192.0.2.x, 198.51.100.x, 203.0.113.x), example.org, PS5-000. A value that is
nobody's is added to ALLOWED, with what it is. After VitaMoon's script of the same name.
"""
import ipaddress
import os
import re
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
# Code of other projects, kept as it is, with its authors' addresses.
SKIPPED = ('third-party/', 'lib/', 'vita/third_party/', 'cmake/', 'LICENSES/', 'COPYING', 'test/munit/',
           'tools/dev/private_check.py', 'ci-')   # ci-: the logs a build is writing
ALLOWED = {
    '1.2.3.4', '81.2.3.4', '9.9.9.9', '8.8.0.1', '7.12.12.2', '2a01:e0a:1f2::5', '2A01:E0A:1F2::5',
    '1.0.0.0', '9.0.0.1', '126.255.255.255', '128.0.0.1', '223.255.255.255',    # bounds of the ranges, in the tests
    '11.0.0.1', '100.63.1.1', '100.128.0.1', '172.15.0.1', '172.32.0.1', '192.169.0.1',
    '8.8.8.8',                                                                   # a public DNS server
    'github.com@evil.net',                                                       # a false address, in a test
    'aa:bb:cc:dd:ee:ff',
    'PS5-204',                                                                   # VitaRPS5's mock-ups
}
RULES = {
    'Internet address': r'(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?![\d.])',
    'Internet address (IPv6)': r'(?<![0-9A-Fa-f:])2[0-9A-Fa-f]{3}(?::[0-9A-Fa-f]{0,4}){3,7}(?![0-9A-Fa-f:])',
    'network card': r'(?<![0-9A-Fa-f:-])(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}(?![0-9A-Fa-f:-])',
    'name of a PC': r'\b(?:DESKTOP|LAPTOP)-(?=[A-Z0-9]*\d)[A-Z0-9]{7,8}\b',
    'name of a console': r'\bPS[45]-(?!000)\d{3}\b',
    'mail': r'\b[\w.+-]+@[\w-]+\.[a-z]{2,}\b',
    'dynamic DNS name': r'\b[\w-]+\.(?:ddns\.net|duckdns\.org|no-ip\.\w+|hopto\.org|zapto\.org|dyndns\.\w+)\b',
    'Windows user folder': r'[A-Za-z]:[\\/]+Users[\\/]+\w+',
}


def suspicious(rule, value):
    if value in ALLOWED:
        return False
    if rule.startswith('Internet address'):
        try:
            address = ipaddress.ip_address(value)
            return address.is_global and not address.is_multicast
        except ValueError:
            return False
    return True


def findings(text):
    for rule, pattern in RULES.items():
        for match in re.finditer(pattern, text):
            if suspicious(rule, match.group(0)):
                yield rule, text.count('\n', 0, match.start()) + 1


def main():
    names = subprocess.run(['git', '-C', ROOT, 'ls-files', '-z', '--cached', '--others', '--exclude-standard'],
                           capture_output=True, check=True).stdout
    count = errors = 0
    for name in names.decode().split('\0'):
        if not name or name.startswith(SKIPPED) or not os.path.isfile(os.path.join(ROOT, name)):
            continue
        with open(os.path.join(ROOT, name), 'rb') as f:
            data = f.read()
        if b'\0' in data:
            continue   # a picture, a font
        count += 1
        for rule, line in findings(data.decode('utf-8', 'replace')):
            # the value itself is not repeated: the logs of the builds are public
            print('%s:%d: %s that looks real' % (name, line, rule))
            errors += 1
    # the rules themselves, on values made for them
    for rule, sample in (('Internet address', '93.184.1.2'), ('Internet address (IPv6)', '2a01:e0a:1:2:3:4:5:6'),
                         ('network card', '10:20:30:40:50:60'), ('name of a PC', 'DESKTOP-A1B2C3D'),
                         ('name of a console', 'PS5-321'), ('mail', 'someone@example.com'),
                         ('dynamic DNS name', 'someone.ddns.net'), ('Windows user folder', 'C:\\Users\\someone')):
        if [r for r, _ in findings('x ' + sample + ' x')] != [rule]:
            print('the rule "%s" does not work' % rule)
            errors += 1
    print('private details: %d files, %d errors' % (count, errors))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())

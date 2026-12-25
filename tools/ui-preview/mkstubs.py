#!/usr/bin/env python3
"""Writes a stub for every function the preview's objects ask for and nobody gives: the network, the
threads, the console. They all answer 0, or an empty text where a text is expected.

    python3 mkstubs.py <folder of objects> <stubs.c> <flags of the linker>...
"""
import glob
import re
import subprocess
import sys

folder, out, flags = sys.argv[1], sys.argv[2], sys.argv[3:]
objects = [o for o in sorted(glob.glob(folder + '/*.o')) if not o.endswith('/stubs.o')]
link = subprocess.run(['gcc', '-o', folder + '/try', *objects, *flags], capture_output=True, text=True)
wanted = sorted(set(re.findall(r"undefined reference to `([^']+)'", link.stderr)))
TEXTS = ('string', 'label', '_url', 'user_code', 'last_error', '_name')
lines = ['/* Written by mkstubs.py. */']
for name in wanted:
    if any(t in name for t in TEXTS):
        lines.append('const char *%s() { return ""; }' % name)
    else:
        lines.append('long %s() { return 0; }' % name)
with open(out, 'w') as f:
    f.write('\n'.join(lines) + '\n')
print('%d functions replaced by a stub' % len(wanted))

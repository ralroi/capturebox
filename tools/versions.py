#!/usr/bin/env python3
# File version: 1
"""
CaptureBox — tools/versions.py
Every source file carries a line "File version: N". When you change a file,
raise its number by one, and add a line to CHANGELOG.md.

  python3 tools/versions.py list            show all files and their versions
  python3 tools/versions.py check           fail if a file has no version line
  python3 tools/versions.py bump FILE...    raise the version of the given files by 1
  python3 tools/versions.py changed         bump every file that git says has changed
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXTS = ('.ino', '.h', '.py', '.sh', '.service', '.html', '.js', '.css', '.txt')
SKIP_DIRS = {'.git', '__pycache__', 'venv', 'node_modules'}
PAT = re.compile(r'File version:\s*(\d+)')


def source_files():
    for d, dirs, files in os.walk(ROOT):
        dirs[:] = [x for x in dirs if x not in SKIP_DIRS]
        for f in sorted(files):
            if f.endswith(EXTS) and f not in ('cb_config.py', 'config.h'):
                yield os.path.relpath(os.path.join(d, f), ROOT)


def get_version(rel):
    with open(os.path.join(ROOT, rel), encoding='utf-8') as fh:
        for _ in range(6):
            m = PAT.search(fh.readline())
            if m:
                return int(m.group(1))
    return None


def bump(rel):
    path = os.path.join(ROOT, rel)
    text = open(path, encoding='utf-8').read()
    new, n = PAT.subn(lambda m: f"File version: {int(m.group(1)) + 1}", text, count=1)
    if n:
        open(path, 'w', encoding='utf-8').write(new)
        print(f"{rel}: {get_version(rel) - 1} -> {get_version(rel)}")
    else:
        print(f"{rel}: no version line found")


def main(argv):
    cmd = argv[1] if len(argv) > 1 else 'list'
    if cmd == 'list':
        for rel in source_files():
            print(f"{get_version(rel) or '-':>3}  {rel}")
    elif cmd == 'check':
        bad = [r for r in source_files() if get_version(r) is None]
        for r in bad:
            print("missing version line:", r)
        sys.exit(1 if bad else 0)
    elif cmd == 'bump':
        for rel in argv[2:]:
            bump(rel)
    elif cmd == 'changed':
        out = subprocess.run(['git', '-C', ROOT, 'diff', '--name-only', 'HEAD'],
                             capture_output=True, text=True).stdout.split()
        for rel in out:
            if rel.endswith(EXTS) and os.path.exists(os.path.join(ROOT, rel)):
                bump(rel)
    else:
        print(__doc__)

main(sys.argv)

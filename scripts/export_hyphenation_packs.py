#!/usr/bin/env python3
"""Turn the built-in generated tries (lib/Epub/Epub/hyphenation/generated/hyph-<tag>.trie.h) into SD-card packs.

One-off helper used when a language moved out of the firmware image: the header embeds the hypher trie without its
4-byte root prefix plus the root offset, so the original `.bin` is rebuilt as  root+4 (big endian)  +  data,  and wrapped
with scripts/make_hyphenation_pack.py's header. The results are kept in lib/Epub/Epub/hyphenation/packs/ and shipped as
release assets by scripts/build_hyphenation_release.py.

Usage: export_hyphenation_packs.py fr es it pl sv
       export_hyphenation_packs.py de@71ff1f7^        (a header that is only in git history)
"""
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
GENERATED = ROOT / 'lib/Epub/Epub/hyphenation/generated'
PACKS = ROOT / 'lib/Epub/Epub/hyphenation/packs'
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from make_hyphenation_pack import build  # noqa: E402


def read_header(tag: str, rev: str = '') -> bytes:
    if rev:  # a header that was removed from the tree: take it from git history
        text = subprocess.run(['git', 'show', f'{rev}:lib/Epub/Epub/hyphenation/generated/hyph-{tag}.trie.h'],
                              cwd=ROOT, check=True, capture_output=True, text=True).stdout
    else:
        text = (GENERATED / f'hyph-{tag}.trie.h').read_text()
    body = re.search(r'\{(.*?)\};', text, re.S).group(1)
    data = bytes(int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})', body))
    root = int(re.search(rf'{tag}_patterns = \{{\s*0x([0-9A-Fa-f]+)u', text).group(1), 16)
    return (root + 4).to_bytes(4, 'big') + data


def main() -> None:
    PACKS.mkdir(parents=True, exist_ok=True)
    for arg in sys.argv[1:]:
        tag, _, rev = arg.partition('@')
        pack = build(read_header(tag, rev), 'latin', 0, 0)
        (PACKS / f'hyph-{tag}.trie').write_bytes(pack)
        print(f'hyph-{tag}.trie  {len(pack)} bytes')


if __name__ == '__main__':
    main()

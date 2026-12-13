#!/usr/bin/env python3
"""Collect the SD hyphenation packs for a firmware release.

Reads every lib/Epub/Epub/hyphenation/packs/hyph-<tag>.trie, validates it the way the firmware does (IHYP header, root
address inside the file, size limit) and writes them to --output together with hyph-manifest.json:

  {"version": 1, "packs": [{"tag": "fr", "name": "Français", "file": "hyph-fr.trie", "size": 6996, "crc32": "1a2b3c4d"}]}

The release workflow attaches the output to the GitHub release; the firmware (Settings > Language > Hyphenation packs)
downloads  <releases/latest/download>/hyph-manifest.json  and then the listed files, checking size and CRC32 (zlib).
Adding a language = dropping another hyph-<tag>.trie (see make_hyphenation_pack.py) into the packs folder.
"""
import argparse
import json
import pathlib
import shutil
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
PACKS = ROOT / 'lib/Epub/Epub/hyphenation/packs'
MAX_FILE = 256 * 1024
MANIFEST_VERSION = 1
NAMES = {
    'fr': 'Français', 'es': 'Español', 'it': 'Italiano', 'pl': 'Polski', 'sv': 'Svenska', 'de': 'Deutsch',
    'pt': 'Português', 'nl': 'Nederlands', 'da': 'Dansk', 'nb': 'Norsk bokmål', 'fi': 'Suomi', 'cs': 'Čeština',
    'uk': 'Українська', 'bg': 'Български', 'tr': 'Türkçe', 'ro': 'Română', 'hu': 'Magyar', 'ca': 'Català',
}


def validate(path: pathlib.Path) -> bytes:
    data = path.read_bytes()
    if len(data) > MAX_FILE or len(data) < 13 or data[:4] != b'IHYP' or data[4] > 1:
        raise SystemExit(f'{path.name}: not a valid IHYP pack')
    root = int.from_bytes(data[8:12], 'big')
    if root < 4 or root >= len(data) - 8:
        raise SystemExit(f'{path.name}: bad root address')
    return data


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument('--output', required=True)
    a = p.parse_args()
    out = pathlib.Path(a.output)
    out.mkdir(parents=True, exist_ok=True)
    packs = []
    for f in sorted(PACKS.glob('hyph-*.trie')):
        tag = f.stem[len('hyph-'):]
        if not (2 <= len(tag) <= 3 and tag.isalpha() and tag.islower()):
            raise SystemExit(f'{f.name}: bad language tag')
        data = validate(f)
        shutil.copyfile(f, out / f.name)
        packs.append({'tag': tag, 'name': NAMES.get(tag, tag), 'file': f.name, 'size': len(data),
                      'crc32': f'{zlib.crc32(data) & 0xFFFFFFFF:08x}'})
    (out / 'hyph-manifest.json').write_text(
        json.dumps({'version': MANIFEST_VERSION, 'packs': packs}, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print(f'{len(packs)} packs -> {out}')


if __name__ == '__main__':
    main()

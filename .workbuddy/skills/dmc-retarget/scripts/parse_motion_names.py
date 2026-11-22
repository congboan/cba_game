"""Parse `motnames` raw dumps into the index -> motion-name table used by import_anim.py.

`dump_motion_names.sh` writes one `<motlist stem>.txt` per motlist containing lines of
`index|motNumber|name|frames|fps`. This turns them into:

    { "<motlist stem>": { "<motion index>": {mot_number, name, frames, fps} } }

`motionNNN` in a baked FBX / glb name is that index (`idNN` is motNumber), so the table is what
lets `pl0000_br_008.fbx` become `AS_Nero_BR_Reload_Auto` instead of a numbered asset.

Usage: python parse_motion_names.py <raw dir> <out json>
"""

import glob
import json
import os
import re
import sys

LINE = re.compile(r'^(\d+)\|(\d+)\|([^|]*)\|(-?\d+)\|(-?[\d.]+)\s*$')


def parse_dir(raw_dir):
    table = {}
    for path in sorted(glob.glob(os.path.join(raw_dir, '*.txt'))):
        stem = os.path.basename(path)[:-4]
        entries = {}
        with open(path, 'r', encoding='utf-8', errors='replace') as handle:
            for line in handle:
                match = LINE.match(line.strip())
                if not match:
                    continue
                entries[match.group(1)] = {'mot_number': int(match.group(2)),
                                           'name': match.group(3),
                                           'frames': int(match.group(4)),
                                           'fps': float(match.group(5))}
        if entries:
            table[stem] = entries
    return table


def main():
    raw_dir = sys.argv[1]
    out = sys.argv[2]
    table = parse_dir(raw_dir)
    with open(out, 'w', encoding='utf-8') as handle:
        json.dump(table, handle, ensure_ascii=False, indent=1)
    total = sum(len(v) for v in table.values())
    print('motlists=%d motions=%d -> %s' % (len(table), total, out))
    unnamed = [k for k, v in table.items()
               if any(e.get('name') in ('', '?') for e in v.values())]
    if unnamed:
        print('motlists with unnamed motions: %s' % unnamed)


if __name__ == '__main__':
    main()

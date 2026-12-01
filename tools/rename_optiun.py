#!/usr/bin/env python3
"""
Prepares the repository's mod.json (and optionally about.md) for the personal Android build:

  * adds  "android": <same version as "win">  to "gd"            (so Geode loads the mod on Android)
  * renames the mod to "optiun": id = <developer>.optiun, name = optiun
  * keeps the upstream credit: developers = [<you>, "IliasHDZ"], and appends a credit note to about.md
  * leaves settings, resources, dependencies, links and the LICENSE untouched

Renaming does NOT change the licence terms: optiun is a derivative of Bismuth (GPLv3 + additional terms),
and it was modified with AI, so its binaries must not be distributed. Personal use only.

Usage:  python3 rename_optiun.py path/to/mod.json --developer YourName [--about path/to/about.md] [--name optiun] [--no-rename]
Idempotent: running it twice gives the same result.
"""
import argparse, json, re, sys

CREDIT = ("\n\n---\n\n**{name}** is a personal Android build based on **Bismuth** by IliasHDZ "
          "(https://github.com/IliasHDZ/Bismuth), which is licensed under GPLv3 with additional terms. "
          "This version was modified with AI; as the upstream terms require, its binaries are not redistributed.\n")

def slug(text):
    return re.sub(r'[^a-z0-9_-]', '', text.lower())

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('mod_json')
    ap.add_argument('--developer', required=True, help='your developer name (the mod id becomes <developer>.<name>)')
    ap.add_argument('--name', default='optiun')
    ap.add_argument('--about', help='about.md: a credit note to the original author is appended (once)')
    ap.add_argument('--no-rename', action='store_true', help='only add Android support, keep the original id/name')
    a = ap.parse_args()

    with open(a.mod_json, newline='', encoding='utf-8') as f:
        raw = f.read()
    nl = '\r\n' if '\r\n' in raw else '\n'
    indent = '\t' if re.search(r'^\t', raw, re.M) else 4
    try:
        data = json.loads(raw)
    except json.JSONDecodeError as e:
        sys.exit(f'{a.mod_json} is not plain JSON ({e}). Make the edits by hand: gd.android, id, name, developers.')

    gd = data.setdefault('gd', {})
    if 'win' not in gd: sys.exit('mod.json has no gd.win entry; add "android" to "gd" by hand.')
    gd['android'] = gd['win']

    if not a.no_rename:
        dev, nm = slug(a.developer), slug(a.name)
        if not dev or not nm: sys.exit('developer and name must contain letters or digits')
        data['id'] = f'{dev}.{nm}'
        data['name'] = a.name
        data.pop('developer', None)
        data['developers'] = [a.developer, 'IliasHDZ']

    out = json.dumps(data, indent=indent, ensure_ascii=False).replace('\n', nl)
    if raw.endswith(('\n', '\r\n')): out += nl
    with open(a.mod_json, 'w', newline='', encoding='utf-8') as f:
        f.write(out)
    print(f"{a.mod_json}: gd.android = {gd['android']}" + ('' if a.no_rename else f", id = {data['id']}, name = {data['name']}, developers = {data['developers']}"))

    if a.about and not a.no_rename:
        with open(a.about, newline='', encoding='utf-8') as f: text = f.read()
        if 'IliasHDZ/Bismuth' not in text.split('---')[-1] or 'personal Android build' not in text:
            text = text.rstrip() + CREDIT.format(name=a.name).replace('\n', '\r\n' if '\r\n' in text else '\n')
            with open(a.about, 'w', newline='', encoding='utf-8') as f: f.write(text)
            print(f'{a.about}: credit note appended')
        else:
            print(f'{a.about}: credit note already present')

if __name__ == '__main__':
    main()

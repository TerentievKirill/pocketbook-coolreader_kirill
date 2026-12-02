#!/usr/bin/env python3
"""Validate gettext catalogs and check coverage for the current PocketBook UI."""
import ast
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent

def entries(path):
    result, entry, field = [], {}, None
    for line in path.read_text().splitlines() + ['']:
        if not line.strip():
            if 'msgid' in entry:
                result.append(entry)
            entry, field = {}, None
        elif line.startswith('#,'):
            entry['flags'] = line
        elif line.startswith(('msgid ', 'msgstr ', 'msgctxt ')):
            field, value = line.split(' ', 1)
            entry[field] = ast.literal_eval(value)
        elif line.startswith('"') and field:
            entry[field] += ast.literal_eval(line)
    return result


def coverage_errors(required, catalog):
    translated = {(e.get('msgctxt', ''), e['msgid']): e for e in entries(catalog)}
    for context, text in sorted(required):
        value = translated.get((context, text))
        if value is None and context:
            value = translated.get(('', context + '\004' + text))
        if not value or not value.get('msgstr', '').strip() or 'fuzzy' in value.get('flags', ''):
            yield f'{catalog.name}: missing translation for {text!r}'
        elif sorted(re.findall(r'\$[1-9]\d*', text)) != sorted(re.findall(r'\$[1-9]\d*', value['msgstr'])):
            yield f'{catalog.name}: changed substitution tokens for {text!r}'


def main():
    sources = sorted((ROOT / 'cr3gui/src').glob('*.cpp')) + sorted((ROOT / 'cr3gui/src').glob('*.h'))
    sources += [ROOT / 'crengine/src' / name for name in
                ('crgui.cpp', 'hyphman.cpp', 'pocketbook_compat.cpp')]
    cmake = (ROOT / 'cr3gui/CMakeLists.txt').read_text()
    locales = re.search(r'(?m)^set\(LANGUAGES\s+([^)]*)\)', cmake).group(1).split()
    catalogs = [ROOT / 'cr3gui/po' / f'cr3_{locale}.po' for locale in locales]
    with tempfile.TemporaryDirectory() as directory:
        template = Path(directory) / 'current.pot'
        subprocess.run(['xgettext', '--language=C++', '--from-code=UTF-8', '--keyword=_',
                        '--flag=_:1:pass-c-format',
                        '--keyword=_8', '--keyword=_32', '--keyword=N_', '--keyword=C_:1c,2',
                        '-o', str(template)] + [str(p) for p in sources], check=True)
        current = {(e.get('msgctxt', ''), e['msgid']) for e in entries(template) if e['msgid']}
        errors = []
        for catalog in catalogs:
            missing = list(coverage_errors(current, catalog))
            if missing:
                errors.extend(missing)
                continue
            merged = Path(directory) / catalog.name
            subprocess.run(['msgmerge', '--quiet', '-o', str(merged), str(catalog),
                            str(template)], check=True)
            errors.extend(coverage_errors(current, merged))
            subprocess.run(['msgfmt', '--check', '--check-format', '-o',
                            str(merged.with_suffix('.mo')), str(merged)], check=True)
        if errors:
            raise SystemExit('\n'.join(errors))
        print(f'PASS: all {len(catalogs)} shipped catalogs cover {len(current)} current UI keys after merging')


if __name__ == '__main__':
    main()

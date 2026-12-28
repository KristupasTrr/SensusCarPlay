"""Prepares a GitHub release for the current version in spappstore.json.

usage: release_notes.py <notes file>
Prints version, package and prerelease as key=value lines, for GITHUB_OUTPUT.
Stops when README.md has no section for the version, or the package is not the one in the index.
"""
import hashlib
import json
import re
import sys
import zipfile
from pathlib import Path

apps = json.loads(Path('spappstore.json').read_text(encoding='utf-8'))['apps']
if len(apps) != 1 or apps[0]['id'] != '0x000000D7' or apps[0]['name'] != 'Aster CarPlay':
    sys.exit('Expected a single Aster CarPlay entry (0x000000D7)')
app = apps[0]
version, package = app['version'], Path(app['url'])
if not re.fullmatch(r'\d+\.\d+\.\d+(-[a-z0-9.]+)?', version):
    sys.exit(f'unexpected version: {version!r}')
if app['url'] != f"packages/{app['id']}-{version}.zip":
    sys.exit(f'unexpected package: {app["url"]!r}')
if hashlib.sha256(package.read_bytes()).hexdigest() != app['sha256']:
    sys.exit(f'{package} does not match its sha256 in spappstore.json')

if package.stat().st_size != app['size']:
    sys.exit(f'{package} has the wrong size')
with zipfile.ZipFile(package) as archive:
    if archive.testzip() is not None:
        sys.exit(f'{package} is corrupt')
    metadata = json.loads(archive.read('store.json'))
    for field in ('version', 'summary', 'author', 'ihu'):
        if metadata[field] != app[field]:
            sys.exit(f'{package} has the wrong {field}')
    manifest = archive.read('ManifestFile.ini').decode('utf-16').splitlines()
    for key, value in [('PackageID', app['id']), ('ApplicationName', '"Aster CarPlay"'),
                       ('ApplicationVersion', app['versionCode']), ('BuildVersion', f'"v{version}"')]:
        if f'{key} = {value}' not in manifest:
            sys.exit(f'{package} has the wrong {key}')
    for file in ('qml/main.qml', 'qml/devices.png'):
        if archive.read(file) != (Path('source')/file).read_bytes():
            sys.exit(f'{file} differs from the packaged source')

section = re.search(rf'^## {re.escape(version)}(?: • ([^\n]+))?\n(.*?)(?=^## |^Source code: |\Z)',
                    Path('README.md').read_text(encoding='utf-8'), re.M | re.S)
if not section or not section[2].strip():
    sys.exit(f'README.md has no notes for {version}')
title, body = section[1], section[2].strip()
notes = (f'## {title}\n\n' if title else '') + body + (
    '\n\n## Install\n\nIn Homebrew on the car, add `KristupasTrr/SensusCarPlay`. The attached package is the same one. '
    'For Volvo Sensus IHU 3.2 only.\n')
Path(sys.argv[1]).write_text(notes, encoding='utf-8')
print(f'version={version}\npackage={package}\nprerelease={str("-" in version).lower()}')

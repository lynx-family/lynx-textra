#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Relocatable, checksummed benchmark pairs shared by measurement jobs."""
import argparse
import copy
import json
from pathlib import Path
import shutil
import subprocess
import tarfile

from gate import benchmark_digest, digest

HERE = Path(__file__).resolve().parent


def export(config, destination):
    destination.mkdir(parents=True, exist_ok=False)
    (destination/'assets').mkdir()
    sources = sorted({record['path'] for version in ('baseline', 'candidate')
                      for record in config[version]['artifacts']})
    paths = {}
    for index, source in enumerate(sources):
        target = destination/'assets'/f'{index:03d}-{Path(source).name}'
        shutil.copyfile(source, target)
        shutil.copymode(source, target)
        paths[source] = target.relative_to(destination).as_posix()
    result = copy.deepcopy(config)
    for version in ('baseline', 'candidate'):
        item = result[version]
        item.pop('command', None)
        for field in ('metadata', 'executable', 'app'):
            if field in item:
                item[field] = paths[item[field]]
        if config['platform'] == 'macos':
            executable = destination/item['executable']
            for source, relative in paths.items():
                if '.framework/' not in source:
                    continue
                identity = subprocess.check_output(['otool', '-D', source], text=True).splitlines()[-1].strip()
                subprocess.run(['install_name_tool', '-change', identity,
                                '@loader_path/'+Path(relative).name, str(executable)], check=True)
            subprocess.run(['codesign', '--force', '--sign', '-', str(executable)], check=True)
        item['artifacts'] = [dict(path=paths[a['path']], sha256=digest(destination/paths[a['path']]))
                             for a in item['artifacts']]
    result['fonts'] = [paths.get(font, font) for font in result.get('fonts', [])]
    shutil.copy2(HERE/'cases.json', destination/'cases.json')
    result['cases_sha256'] = digest(destination/'cases.json')
    # Scripts/command paths always come from the measuring checkout, never the archive.
    data = dict(schema=1, platform=config['platform'], architecture=config['architecture'],
                config=result, files={p.relative_to(destination).as_posix(): digest(p)
                                      for p in destination.rglob('*') if p.is_file()})
    (destination/'bundle.json').write_text(json.dumps(data, indent=2))
    archive = destination.with_suffix('.tar.gz')
    with tarfile.open(archive, 'w:gz') as package:
        for path in sorted(destination.rglob('*')):
            package.add(path, arcname=path.relative_to(destination), recursive=False)
    return archive


def unpack(archive, destination):
    destination.mkdir(parents=True, exist_ok=False)
    with tarfile.open(archive) as package:
        for member in package.getmembers():
            name = Path(member.name)
            if name.is_absolute() or '..' in name.parts or not (member.isfile() or member.isdir()):
                raise ValueError('unsafe benchmark archive member')
        package.extractall(destination)
    return destination


def load(directory, baseline, candidate):
    data = json.loads((directory/'bundle.json').read_text())
    config = data['config']
    if (data.get('schema') != 1 or data.get('platform') != config.get('platform')
            or config['baseline']['revision'] != baseline or config['candidate']['revision'] != candidate
            or config['benchmark_sha256'] != benchmark_digest(HERE)
            or config['cases_sha256'] != digest(HERE/'cases.json')):
        raise ValueError('benchmark bundle source/protocol mismatch')
    if not data.get('files'):
        raise ValueError('empty benchmark bundle')
    for name, checksum in data['files'].items():
        path = directory/name
        if not path.resolve().is_relative_to(directory.resolve()) or digest(path) != checksum:
            raise ValueError('benchmark bundle checksum/path mismatch: '+name)
    def path(name):
        if name not in data['files']:
            raise ValueError('undeclared benchmark file: '+name)
        return str((directory/name).resolve())
    for version in ('baseline', 'candidate'):
        item = config[version]
        for field in ('metadata', 'executable', 'app'):
            if field in item:
                item[field] = path(item[field])
        item['artifacts'] = [dict(a, path=path(a['path'])) for a in item['artifacts']]
    config['fonts'] = [path(name) if name in data['files'] else name for name in config.get('fonts', [])]
    config['bundle_architecture'] = data['architecture']
    return config


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    unpack(args.archive, args.destination)


if __name__ == '__main__':
    main()

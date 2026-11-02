"""Configure vendor resources supplied separately by the owner."""
import argparse
import json
import os
from pathlib import Path
import shutil


def data_dir():
    if os.name == 'nt':
        return Path(os.environ.get('LOCALAPPDATA', Path.home())) / 'MiniTela'
    return Path(os.environ.get('XDG_DATA_HOME', Path.home() / '.local/share'))


def configure(resources, ide, workspace=None, wineprefix=None):
    resources, ide = Path(resources).resolve(), Path(ide).resolve()
    required = [resources / 'ACF/file.zip'] + [resources / f'gifs_imagens/img{i}.jpg' for i in (1, 2, 3)]
    required += [ide / 'Gen/AHMISimGenDemo_og.exe']
    for file in required:
        if not file.is_file():
            raise ValueError(f'Arquivo necessário ausente: {file}')
    import zipfile
    with zipfile.ZipFile(required[0]) as project:
        expected = {'1i1h1e37393671471.gif', '1h1k1e37393671464.gif', '1h1m1e37393671466.gif'}
        if not expected.issubset(project.namelist()):
            raise ValueError('O projeto do fabricante não corresponde aos três slots suportados.')
    root = data_dir() / 'minitela-images'
    root.mkdir(parents=True, exist_ok=True)
    work = Path(workspace).resolve() if workspace else root / 'workspace'
    target = work / 'IDE_utils'
    if ide != target.resolve():
        shutil.copytree(ide, target, dirs_exist_ok=True)
    settings = {'resources': str(resources), 'workspace': str(work),
                'wineprefix': str(Path(wineprefix).resolve() if wineprefix else root / 'wineprefix')}
    temporary = root / '.settings.tmp'
    temporary.write_text(json.dumps(settings, indent=2), encoding='utf-8')
    temporary.replace(root / 'settings.json')
    return settings


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--resources', required=True, help='Pasta resources do aplicativo original')
    parser.add_argument('--ide', required=True, help='Pasta IDE_utils original (contém Gen)')
    parser.add_argument('--workspace')
    parser.add_argument('--wineprefix')
    args = parser.parse_args()
    print(json.dumps(configure(**vars(args)), indent=2))

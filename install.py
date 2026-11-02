"""Install a user-owned portable app and optionally enable login startup."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import venv
from configure import data_dir


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--autostart',action='store_true')
    args=parser.parse_args()
    source=Path(__file__).resolve().parent
    target=data_dir()/'minitela-app'
    target.mkdir(parents=True,exist_ok=True)
    for name in ('app.py','configure.py','compile-images.py','requirements.txt','README.md','VALIDACAO.md','LICENSE'):
        if (source/name).resolve() != (target/name).resolve():shutil.copy2(source/name,target/name)
    if (source/'tools').resolve() != (target/'tools').resolve():
        shutil.copytree(source/'tools',target/'tools',dirs_exist_ok=True,ignore=shutil.ignore_patterns('__pycache__'))
    environment=target/'.venv'
    venv.EnvBuilder(with_pip=True).create(environment)
    python=environment/('Scripts/python.exe' if os.name=='nt' else 'bin/python')
    subprocess.run([str(python),'-m','pip','install','-r',str(target/'requirements.txt')],check=True)
    if os.name=='nt':
        python_gui=environment/'Scripts/pythonw.exe'
        launcher=target/'MiniTela.cmd'
        launcher.write_text(f'@echo off\r\nstart "" "{python_gui}" "{target / "app.py"}" %*\r\n')
        if args.autostart:
            startup=Path(os.environ['APPDATA'])/'Microsoft/Windows/Start Menu/Programs/Startup'
            startup.mkdir(parents=True,exist_ok=True)
            (startup/'MiniTela.cmd').write_text(f'@echo off\r\nstart "" "{python_gui}" "{target / "app.py"}" --background\r\n')
        print(f'Abra: {launcher}')
    else:
        def quote(value):
            return '"'+str(value).replace('\\','\\\\').replace('"','\\"').replace('`','\\`').replace('$','\\$').replace('%','%%')+'"'
        content='[Desktop Entry]\nType=Application\nName=MiniTela Imagens e GIFs\nTerminal=false\nExec='+quote(python)+' '+quote(target/'app.py')+'\nCategories=Utility;\n'
        applications=data_dir()/'applications';applications.mkdir(parents=True,exist_ok=True)
        (applications/'minitela-media.desktop').write_text(content)
        if args.autostart:
            startup=Path(os.environ.get('XDG_CONFIG_HOME',Path.home()/'.config'))/'autostart'
            startup.mkdir(parents=True,exist_ok=True)
            (startup/'minitela-media.desktop').write_text(content.replace('\nCategories=', ' --background\nCategories='))
        print('Abra MiniTela Imagens e GIFs pelo menu. Instale o pacote tkinter da sua distribuição se necessário.')
    print(f'Configure os recursos com: "{python}" "{target / "configure.py"}" --resources CAMINHO --ide CAMINHO')


if __name__=='__main__':main()

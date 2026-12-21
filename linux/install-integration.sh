#!/bin/sh
# Linux only: extend an existing MiniTela 1.0.20 installation.
set -eu
cd -- "$(dirname -- "$0")/.."
test -x /usr/share/minitela/minitela || { echo 'Instale o aplicativo original 1.0.20 primeiro.' >&2; exit 1; }
target="${XDG_DATA_HOME:-$HOME/.local/share}/minitela-images"
mkdir -p "$target/tools" "$HOME/.local/bin" "${XDG_DATA_HOME:-$HOME/.local/share}/applications"
for tool in cc pkg-config python3 ffmpeg ffprobe; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Falta o programa: $tool (veja Requisitos no README)." >&2; exit 1; }
done
cc -shared -fPIC -Wall -Wextra -Werror -O2 -o "$target/.extension-new.so" \
    linux/images.c linux/ui.c linux/media.c linux/slideshow.c $(pkg-config --cflags --libs gtk+-3.0) -ldl -lm
mv "$target/.extension-new.so" "$target/libminitela-images.so"
cp compile-images.py linux/supervisor.py "$target/"
cp tools/acf_codec.py tools/minitela_build.py tools/minitela_media.py "$target/tools/"
# Window layout: stylesheet and the icon the vendor package lacks (Vídeos).
cp linux/theme.css linux/ui_theme.py "$target/"
if python3 -c 'import PIL' >/dev/null 2>&1; then
    python3 "$target/ui_theme.py" --output "$target"
else
    printf '%s\n' 'Pillow ausente: o item Vídeos fica sem ícone (instale python-pillow e reinstale).'
fi
install -m 755 linux/minitela-positivo "$HOME/.local/bin/minitela-positivo"
python3 - <<'PY'
from pathlib import Path
import os
path=Path(os.environ.get('XDG_DATA_HOME',Path.home()/'.local/share'))/'applications/minitela.desktop'
launcher=str(Path.home()/'.local/bin/minitela-positivo').replace('\\','\\\\').replace('"','\\"').replace('$','\\$').replace('`','\\`').replace('%','%%')
# Same name, comment and logo as the vendor's own entry, which this one replaces.
icon='/usr/share/minitela/resources/minitelaIcon.png'
path.write_text('[Desktop Entry]\nType=Application\nName=Minitela\nComment=Aplicação Minitela para controle\nExec="'+launcher+'"\n'
                'Icon='+icon+'\nStartupWMClass=Minitela\nTerminal=false\nCategories=Utility;\n')
PY
# Optional user-service integration: systemd/logind and system Python GI.
if command -v systemctl >/dev/null 2>&1 && python3 -c 'import gi; gi.require_version("Gio", "2.0")' >/dev/null 2>&1 && systemctl --user show-environment >/dev/null 2>&1; then
python3 - <<'PY_SERVICE'
from pathlib import Path
import os
root=Path(os.environ.get('XDG_DATA_HOME',Path.home()/'.local/share'))/'minitela-images'
config=Path(os.environ.get('XDG_CONFIG_HOME',Path.home()/'.config'))
units=config/'systemd/user';units.mkdir(parents=True,exist_ok=True)
script=str(root/'supervisor.py').replace('\\','\\\\').replace('"','\\"').replace('%','%%')
content=Path('linux/minitela.service').read_text().replace('%h/.local/share/minitela-images/supervisor.py','"'+script+'"')
(units/'minitela.service').write_text(content)
autostart=config/'autostart';autostart.mkdir(parents=True,exist_ok=True)
launcher=str(Path.home()/'.local/bin/minitela-positivo').replace('\\','\\\\').replace('"','\\"').replace('$','\\$').replace('`','\\`').replace('%','%%')
(autostart/'minitela.desktop').write_text('[Desktop Entry]\nType=Application\nName=Minitela\nExec="'+launcher+'" --background\n'
                                         'Icon=/usr/share/minitela/resources/minitelaIcon.png\nTerminal=false\n')
PY_SERVICE
systemctl --user daemon-reload
systemctl --user enable minitela.service
if systemctl --user is-active --quiet minitela.service; then systemctl --user restart minitela.service; fi
else
    printf '%s\n' 'Reconexão automática requer systemd/logind e PyGObject; a extensão continua disponível pelo menu.'
fi
printf '%s\n' 'Integração instalada. Execute configure.py para apontar os recursos e o IDE; reinicie a MiniTela.'

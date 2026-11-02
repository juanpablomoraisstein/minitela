#!/usr/bin/env python3
"""Compile all current previews into the ACF the vendor sender actually reads."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from types import SimpleNamespace

data = Path(os.environ.get("LOCALAPPDATA", Path.home())) / "MiniTela" if os.name == "nt" else Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share"))
destination = data / "minitela-images/Texture.acf"
parser = argparse.ArgumentParser()
parser.add_argument("--output", type=Path, default=destination)
parser.add_argument("--gif", type=Path, help="Use an animated GIF in the first image position")
args = parser.parse_args()
tools = Path(__file__).resolve().parent / "tools"
if not tools.exists():
    raise SystemExit("Pasta tools ausente: reinstale o pacote completo.")
sys.path.insert(0, str(tools))
import minitela_build as build
import acf_codec

os.environ.pop("LD_PRELOAD", None)
settings_path = data / "minitela-images/settings.json"
settings = json.loads(settings_path.read_text()) if settings_path.exists() else {}
build.WORK = os.environ.get("MINITELA_WORKSPACE", settings.get("workspace", str(data / "minitela-images/workspace")))
build.WINEPREFIX = os.environ.get("MINITELA_WINEPREFIX", settings.get("wineprefix", str(data / "minitela-images/wineprefix")))
resources = Path(os.environ.get("MINITELA_RESOURCES", settings.get("resources", "/usr/share/minitela/resources")))
build.PROJETO = str(resources / "ACF/file.zip")
build.PADRAO = {i: str(resources / f"gifs_imagens/img{i}.jpg") for i in (1, 2, 3)}
Path(build.WORK).mkdir(parents=True, exist_ok=True)

@contextmanager
def compile_lock():
    with open(Path(build.WORK) / "compile.lock", "a+b") as lock:
        if os.name == "nt":
            import msvcrt
            lock.seek(0); lock.write(b"0"); lock.flush(); lock.seek(0)
            try: msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError: raise SystemExit("Outra compilação está em andamento. Aguarde.")
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX)
        try: yield
        finally:
            if os.name == "nt":
                lock.seek(0); msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)

args.output.parent.mkdir(parents=True, exist_ok=True)
with compile_lock(), tempfile.TemporaryDirectory(prefix="minitela-gif-") as staging:
    sources = []
    for slot in (1, 2, 3):
        custom = data / f"minitela/images/img{slot}.jpg"
        sources.append(str(custom if custom.is_file() else build.PADRAO[slot]))
    animation = None
    if args.gif:
        if args.gif.stat().st_size > 50 * 1024 * 1024:
            raise SystemExit("Escolha um GIF de até 50 MB.")
        probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0",
            "-show_entries", "stream=codec_name", "-of", "json", str(args.gif)],
            capture_output=True, text=True, check=True, timeout=15)
        streams = json.loads(probe.stdout).get("streams", [])
        if not streams or streams[0].get("codec_name") != "gif":
            raise SystemExit("O arquivo selecionado não é um GIF.")
        animation = Path(staging) / "animation.gif"
        filters = ("fps=6,scale=240:240:force_original_aspect_ratio=decrease,"
            "pad=240:240:(ow-iw)/2:(oh-ih)/2:color=white,split[a][b];"
            "[a]palettegen=max_colors=128:reserve_transparent=0[p];[b][p]paletteuse=dither=none")
        subprocess.run(["ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-i", str(args.gif), "-t", "5", "-vf", filters, "-frames:v", "30",
            "-gifflags", "0", "-loop", "0", str(animation)], check=True, timeout=30)
        probe = subprocess.run(["ffprobe", "-v", "error", "-count_frames",
            "-select_streams", "v:0", "-show_entries", "stream=nb_read_frames",
            "-of", "json", str(animation)], capture_output=True, text=True,
            check=True, timeout=15)
        if int(json.loads(probe.stdout)["streams"][0]["nb_read_frames"]) < 2:
            raise SystemExit("Este GIF não contém animação. Use o seletor de imagens.")
        static_to_gif = build.to_gif
        def to_gif(source, target):
            if source == str(animation):
                shutil.copyfile(source, target)
                return target
            return static_to_gif(source, target)
        build.to_gif = to_gif
        sources[0] = str(animation)
    # Other positions always remain static, limiting total animation resources.
    build.cmd_build(SimpleNamespace(imagens=sources, dither=True, send=False))
    compiled = Path(build.WORK) / "out/minitela.acf"
    if compiled.stat().st_size > 4 * 1024 * 1024:
        raise SystemExit("O GIF excedeu o espaço de imagens da MiniTela; nada foi enviado.")
    if not acf_codec.verify_checksum(compiled.read_bytes()):
        raise SystemExit("Compiler produced an invalid ACF checksum; previous file preserved")
    if animation:
        # Save the preview before committing the ACF: a preview write failure must
        # not replace the device file and then report that preparation failed.
        preview_handle, preview_temporary = tempfile.mkstemp(prefix=".custom-", dir=args.output.parent)
        try:
            with os.fdopen(preview_handle, "wb") as preview:
                preview.write(animation.read_bytes())
            os.replace(preview_temporary, args.output.parent / "custom.gif")
        finally:
            if os.path.exists(preview_temporary):
                os.unlink(preview_temporary)
    handle, temporary = tempfile.mkstemp(prefix=".Texture-", dir=args.output.parent)
    try:
        with os.fdopen(handle, "wb") as output, compiled.open("rb") as source:
            shutil.copyfileobj(source, output)
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, args.output)
    finally:
        if os.path.exists(temporary):
            os.unlink(temporary)
print(f"ACF ready: {args.output}")

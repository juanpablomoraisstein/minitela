#!/usr/bin/env python3
"""Compile all current previews into the ACF the vendor sender actually reads."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
from types import SimpleNamespace

data = Path(os.environ.get("LOCALAPPDATA", Path.home())) / "MiniTela" if os.name == "nt" else Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local/share"))
destination = data / "minitela-images/Texture.acf"
parser = argparse.ArgumentParser()
parser.add_argument("--output", type=Path, default=destination)
media_source = parser.add_mutually_exclusive_group()
media_source.add_argument("--gif", type=Path, help="Use an animated GIF in the first image position")
media_source.add_argument("--video", type=Path, help="Convert a video (up to 50 MB) for the first image position")
parser.add_argument("--prepare-only", action="store_true",
    help="Only convert --gif/--video into the GIF at --output and print a JSON summary")
args = parser.parse_args()
tools = Path(__file__).resolve().parent / "tools"
if not tools.exists():
    raise SystemExit("Pasta tools ausente: reinstale o pacote completo.")
sys.path.insert(0, str(tools))
import minitela_build as build
import acf_codec
import minitela_media as media

if args.prepare_only:
    if not (args.gif or args.video):
        raise SystemExit("--prepare-only requer --gif ou --video.")
    try:
        summary = media.prepare(args.gif or args.video, args.output, "gif" if args.gif else "video")
    except media.MediaError as error:
        raise SystemExit(str(error))
    print(json.dumps(summary, ensure_ascii=False))
    raise SystemExit(0)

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
    if args.gif or args.video:
        animation = Path(staging) / "animation.gif"
        try:
            media.prepare(args.gif or args.video, animation, "gif" if args.gif else "video")
        except media.MediaError as error:
            raise SystemExit(str(error))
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

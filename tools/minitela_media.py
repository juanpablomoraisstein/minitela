"""Prepare animations (GIF or video) for the MiniTela image position 1.

The device does not decode video: it plays an animated GIF that the vendor compiler
turns into texture frames (240x240, ~56 KB each, inside a 4 MB texture region shared
with the two other still images). Every source is therefore converted to a short
240x240 GIF with a fixed frame rate and a bounded number of frames.

Used by compile-images.py; no GUI and no device access here.
"""
import json
from pathlib import Path
import shutil
import subprocess

SIZE = 240
FPS = 6
MAX_BYTES = 50 * 1024 * 1024

# GIF limits are the ones already validated on the device (5 s, 30 frames).
GIF_SECONDS, GIF_FRAMES = 5, 30
VIDEO_SECONDS, VIDEO_FRAMES = 5, 30

VIDEO_EXTENSIONS = {".mp4", ".m4v", ".mkv", ".webm", ".mov", ".avi", ".mpg", ".mpeg",
                    ".wmv", ".flv", ".3gp", ".ogv", ".ts"}
# Containers that may hold a still picture or audio only are rejected by the probe.


class MediaError(Exception):
    """Message meant for the user (Portuguese)."""


def _run(command, timeout):
    try:
        return subprocess.run(command, capture_output=True, text=True, timeout=timeout)
    except FileNotFoundError:
        raise MediaError("ffmpeg/ffprobe não encontrado. Instale o pacote ffmpeg.") from None
    except subprocess.TimeoutExpired:
        raise MediaError("O processamento demorou demais e foi interrompido.") from None


def check_size(path):
    path = Path(path)
    if not path.is_file():
        raise MediaError("Arquivo não encontrado.")
    size = path.stat().st_size
    if size == 0:
        raise MediaError("O arquivo está vazio.")
    if size > MAX_BYTES:
        raise MediaError(f"O arquivo tem {size / 1024 / 1024:.1f} MB; o limite é 50 MB.")
    return size


def probe(path):
    """First video stream: codec, size, duration (s), frame count when known."""
    result = _run(["ffprobe", "-v", "error", "-select_streams", "v:0",
                   "-show_entries", "stream=codec_name,codec_type,width,height,nb_frames,duration"
                   ":format=duration,format_name", "-of", "json", str(path)], 30)
    if result.returncode != 0:
        raise MediaError("Formato não reconhecido ou arquivo corrompido.")
    data = json.loads(result.stdout or "{}")
    streams = data.get("streams") or []
    if not streams or streams[0].get("codec_type") != "video":
        raise MediaError("O arquivo não contém imagem em movimento.")
    stream = streams[0]
    duration = stream.get("duration") or data.get("format", {}).get("duration")
    try:
        duration = float(duration)
    except (TypeError, ValueError):
        duration = 0.0
    return {
        "codec": stream.get("codec_name", ""),
        "width": int(stream.get("width") or 0),
        "height": int(stream.get("height") or 0),
        "duration": duration,
        "format": data.get("format", {}).get("format_name", ""),
    }


def count_frames(path):
    result = _run(["ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0",
                   "-show_entries", "stream=nb_read_frames", "-of", "json", str(path)], 60)
    try:
        return int(json.loads(result.stdout)["streams"][0]["nb_read_frames"])
    except (KeyError, IndexError, ValueError, json.JSONDecodeError):
        return 0


def _filters(background, seconds):
    # Fit inside 240x240 keeping the aspect ratio, then flatten onto a solid background:
    # transparent GIF pixels must not keep the hidden palette colour. The background has
    # a fixed duration: palettegen waits for the end of the stream, so an endless source
    # would never finish when the input has a single picture.
    return (f"color=c={background}:s={SIZE}x{SIZE}:r={FPS}:d={seconds}[bg];"
            f"[0:v]fps={FPS},scale={SIZE}:{SIZE}:force_original_aspect_ratio=decrease,"
            "format=rgba[fg];"
            "[bg][fg]overlay=(W-w)/2:(H-h)/2:shortest=1,format=rgb24,split[a][b];"
            "[a]palettegen=max_colors=128:reserve_transparent=0:stats_mode=full[p];"
            "[b][p]paletteuse=dither=none[out]")


def prepare(source, target, kind):
    """Convert `source` into the device animation at `target`.

    kind: "gif" (white margins, as before) or "video" (black margins).
    Returns a summary dict; raises MediaError with a user message.
    """
    source, target = Path(source), Path(target)
    check_size(source)
    info = probe(source)
    if kind == "gif":
        if info["codec"] != "gif":
            raise MediaError("O arquivo selecionado não é um GIF.")
        seconds, frames, background = GIF_SECONDS, GIF_FRAMES, "white"
    elif kind == "video":
        if info["codec"] == "gif":
            raise MediaError("Este arquivo é um GIF: use a opção de GIFs.")
        if info["format"] == "image2" or info["format"].endswith("_pipe"):
            raise MediaError("Este arquivo é uma imagem parada: use a página Imagens.")
        if info["width"] <= 0 or info["height"] <= 0:
            raise MediaError("Não foi possível ler as dimensões do vídeo.")
        seconds, frames, background = VIDEO_SECONDS, VIDEO_FRAMES, "black"
    else:
        raise ValueError(kind)
    target.parent.mkdir(parents=True, exist_ok=True)
    temporary = target.with_name(target.name + ".part.gif")
    command = ["ffmpeg", "-y", "-hide_banner", "-loglevel", "error", "-nostdin",
               "-t", str(seconds), "-i", str(source), "-an", "-sn",
               "-filter_complex", _filters(background, seconds), "-map", "[out]",
               "-frames:v", str(frames), "-gifflags", "0", "-loop", "0", str(temporary)]
    try:
        result = _run(command, 120)
    except MediaError:
        temporary.unlink(missing_ok=True)
        raise
    if result.returncode != 0 or not temporary.is_file() or temporary.stat().st_size == 0:
        temporary.unlink(missing_ok=True)
        detail = (result.stderr or "").strip().splitlines()[-1:] or [""]
        raise MediaError("Não foi possível converter o arquivo. " + detail[0])
    produced = count_frames(temporary)
    if produced < 2:
        temporary.unlink(missing_ok=True)
        if kind == "gif":
            raise MediaError("Este GIF não contém animação. Use o seletor de imagens.")
        raise MediaError("O vídeo é curto demais ou não tem quadros legíveis.")
    shutil.move(str(temporary), str(target))
    return {
        "kind": kind,
        "frames": produced,
        "fps": FPS,
        "seconds": round(produced / FPS, 2),
        "source_seconds": round(info["duration"], 2),
        "truncated": info["duration"] > seconds + 0.05,
        "source_size": [info["width"], info["height"]],
        "output": str(target),
    }

"""Conversion of GIFs and videos for the device (tools/minitela_media.py).

Each frame of the generated sources has its own colour, so frame order, timing,
colours, transparency and margins can be read back from the converted GIF.
Requires ffmpeg/ffprobe and Pillow; skipped otherwise.
"""
import math
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    Image = None

import minitela_media as media  # noqa: E402

HAVE_TOOLS = Image is not None and shutil.which("ffmpeg") and shutil.which("ffprobe")


def palette(index):
    """Distinct, well separated colour for frame `index` (robust to 128-colour quantisation)."""
    return ((index * 53) % 256, (index * 97 + 40) % 256, (index * 151 + 80) % 256)


def nearest(colour, count):
    return min(range(count), key=lambda i: sum((a - b) ** 2 for a, b in zip(palette(i), colour)))


def frames_of(path):
    result = []
    with Image.open(path) as image:
        for index in range(image.n_frames):
            image.seek(index)
            result.append((image.convert("RGBA"), image.info.get("duration", 0)))
    return result


def make_gif(path, count, size, delay_ms, transparent=False):
    frames = []
    for index in range(count):
        frame = Image.new("RGBA", size, palette(index) + (255,))
        if transparent:
            # left half transparent, right half coloured
            frame.paste((0, 0, 0, 0), (0, 0, size[0] // 2, size[1]))
        frames.append(frame)
    options = dict(save_all=True, append_images=frames[1:], duration=delay_ms, loop=0, disposal=2)
    if transparent:
        frames = [f.convert("RGBA") for f in frames]
    frames[0].save(path, **options)


def make_video(path, count, size, fps, codec=("-c:v", "libx264", "-pix_fmt", "yuv420p")):
    with tempfile.TemporaryDirectory() as folder:
        for index in range(count):
            Image.new("RGB", size, palette(index)).save(Path(folder) / f"{index:04d}.png")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", str(fps), "-i",
                        str(Path(folder) / "%04d.png"), *codec, str(path)], check=True)


@unittest.skipUnless(HAVE_TOOLS, "ffmpeg/ffprobe/Pillow ausentes")
class Conversion(unittest.TestCase):
    def setUp(self):
        self.folder = Path(tempfile.mkdtemp(prefix="minitela-media-"))
        self.output = self.folder / "out.gif"

    def tearDown(self):
        shutil.rmtree(self.folder, ignore_errors=True)

    def convert(self, source, kind):
        started = time.monotonic()
        summary = media.prepare(source, self.output, kind)
        self.elapsed = time.monotonic() - started
        frames = frames_of(self.output)
        self.assertEqual(len(frames), summary["frames"])
        for frame, delay in frames:
            self.assertEqual(frame.size, (240, 240))
            self.assertIn(delay, (160, 170))       # 6 fps, in GIF centiseconds
        self.assertFalse(any(self.folder.glob("*.part.gif")))
        return summary, frames

    def assert_order(self, frames, count, source_fps):
        """Frame k (time k/6 s) must show source frame floor(k/6 * source_fps)."""
        # Sampling picks the nearest source frame: allow one output frame (1/6 s) of offset.
        tolerance = max(1, math.ceil(source_fps / 6))
        previous = -1
        for k, (frame, _) in enumerate(frames):
            colour = frame.getpixel((120, 120))[:3]
            found = nearest(colour, count)
            expected = min(count - 1, int(k / 6 * source_fps + 1e-6))
            self.assertLessEqual(abs(found - expected), tolerance,
                                 f"quadro {k}: cor {colour}, esperado quadro de origem {expected}")
            self.assertGreaterEqual(found, previous, f"quadro {k} voltou no tempo")
            previous = found

    # ------------------------------------------------------------------ GIF

    def test_gif_square_keeps_order_speed_and_colours(self):
        source = self.folder / "a.gif"
        make_gif(source, 12, (240, 240), 250)               # 4 fps, 3 s
        summary, frames = self.convert(source, "gif")
        self.assertEqual(summary["frames"], 18)              # 3 s at 6 fps
        self.assert_order(frames, 12, 4)
        for k, (frame, _) in enumerate(frames):
            expected = palette(min(11, int(k / 6 * 4 + 1e-6)))
            colour = frame.getpixel((120, 120))[:3]
            self.assertLess(max(abs(a - b) for a, b in zip(colour, expected)), 24)

    def test_gif_fast_and_slow(self):
        fast = self.folder / "fast.gif"
        make_gif(fast, 40, (100, 100), 50)                  # 20 fps, 2 s
        summary, frames = self.convert(fast, "gif")
        self.assertEqual(summary["frames"], 12)
        self.assert_order(frames, 40, 20)
        slow = self.folder / "slow.gif"
        make_gif(slow, 3, (100, 100), 1000)                 # 1 fps, 3 s
        summary, frames = self.convert(slow, "gif")
        self.assertEqual(summary["frames"], 18)
        self.assert_order(frames, 3, 1)

    def test_long_gif_is_cut_at_5_seconds(self):
        source = self.folder / "long.gif"
        make_gif(source, 300, (160, 120), 100)              # 30 s
        summary, frames = self.convert(source, "gif")
        self.assertEqual(summary["frames"], 30)
        self.assertTrue(summary["truncated"])
        self.assert_order(frames, 300, 10)

    def test_gif_aspect_ratio_white_margins(self):
        for size, horizontal in (((400, 100), True), ((90, 360), False), ((1920, 1080), True)):
            source = self.folder / f"r{size[0]}x{size[1]}.gif"
            make_gif(source, 4, size, 200)
            _, frames = self.convert(source, "gif")
            frame = frames[0][0]
            ratio = size[0] / size[1]
            if horizontal:
                height = round(240 / ratio)
                margin = (240 - height) // 2
                self.assertEqual(frame.getpixel((120, max(0, margin - 3)))[:3], (255, 255, 255))
                self.assertNotEqual(frame.getpixel((120, 120))[:3], (255, 255, 255))
            else:
                width = round(240 * ratio)
                margin = (240 - width) // 2
                self.assertEqual(frame.getpixel((max(0, margin - 3), 120))[:3], (255, 255, 255))

    def test_tiny_gif_is_enlarged(self):
        source = self.folder / "tiny.gif"
        make_gif(source, 3, (16, 16), 300)
        _, frames = self.convert(source, "gif")
        self.assertEqual(nearest(frames[0][0].getpixel((5, 5))[:3], 3), 0)     # fills the screen

    def test_gif_transparency_becomes_white(self):
        source = self.folder / "alpha.gif"
        make_gif(source, 4, (240, 240), 250, transparent=True)
        _, frames = self.convert(source, "gif")
        for frame, _ in frames:
            self.assertEqual(frame.getpixel((40, 120))[:3], (255, 255, 255))
            self.assertNotEqual(frame.getpixel((200, 120))[:3], (255, 255, 255))

    def test_static_gif_is_refused(self):
        source = self.folder / "still.gif"
        Image.new("RGB", (50, 50), (10, 200, 10)).save(source)
        with self.assertRaisesRegex(media.MediaError, "não contém animação"):
            media.prepare(source, self.output, "gif")

    # ---------------------------------------------------------------- video

    def test_video_order_and_cut(self):
        source = self.folder / "v.mp4"
        make_video(source, 96, (320, 240), 12)              # 8 s at 12 fps
        summary, frames = self.convert(source, "video")
        self.assertEqual(summary["frames"], 30)
        self.assertTrue(summary["truncated"])
        self.assert_order(frames, 96, 12)

    def test_video_formats_and_letterbox(self):
        cases = [
            ("wide.webm", (640, 360), ("-c:v", "libvpx-vp9", "-b:v", "1M")),
            ("tall.mkv", (360, 640), ("-c:v", "libx264", "-pix_fmt", "yuv420p")),
            ("old.avi", (640, 480), ("-c:v", "mpeg4", "-q:v", "4")),
        ]
        for name, size, codec in cases:
            source = self.folder / name
            make_video(source, 12, size, 6, codec)
            summary, frames = self.convert(source, "video")
            self.assertEqual(summary["frames"], 12)
            frame = frames[0][0]
            if size[0] > size[1]:
                self.assertEqual(frame.getpixel((120, 2))[:3], (0, 0, 0))
            elif size[0] < size[1]:
                self.assertEqual(frame.getpixel((2, 120))[:3], (0, 0, 0))
            self.assertEqual(nearest(frame.getpixel((120, 120))[:3], 12), 0)

    def test_errors_are_clear(self):
        big = self.folder / "big.mp4"
        with open(big, "wb") as handle:
            handle.truncate(51 * 1024 * 1024)
        with self.assertRaisesRegex(media.MediaError, "limite é 50 MB"):
            media.prepare(big, self.output, "video")
        empty = self.folder / "empty.mp4"
        empty.touch()
        with self.assertRaisesRegex(media.MediaError, "vazio"):
            media.prepare(empty, self.output, "video")
        garbage = self.folder / "garbage.mp4"
        garbage.write_bytes(bytes(range(256)) * 400)
        with self.assertRaisesRegex(media.MediaError, "corrompido|não contém"):
            media.prepare(garbage, self.output, "video")
        audio = self.folder / "audio.m4a"
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "sine=d=1", str(audio)], check=True)
        with self.assertRaisesRegex(media.MediaError, "imagem em movimento"):
            media.prepare(audio, self.output, "video")
        picture = self.folder / "photo.mp4"
        Image.new("RGB", (60, 40), (1, 2, 3)).save(picture, format="PNG")
        with self.assertRaisesRegex(media.MediaError, "imagem parada"):
            media.prepare(picture, self.output, "video")
        animation = self.folder / "anim.gif"
        make_gif(animation, 3, (40, 40), 200)
        with self.assertRaisesRegex(media.MediaError, "opção de GIFs"):
            media.prepare(animation, self.output, "video")
        video = self.folder / "clip.mp4"
        make_video(video, 6, (64, 64), 6)
        with self.assertRaisesRegex(media.MediaError, "não é um GIF"):
            media.prepare(video, self.output, "gif")
        self.assertFalse(self.output.exists())
        self.assertFalse(any(self.folder.glob("*.part.gif")))


if __name__ == "__main__":
    unittest.main()

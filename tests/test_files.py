# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>

"""Exercise the real CLI and ctui interface in a pseudo-terminal."""

import contextlib
import fcntl
import os
import pty
import re
import select
import shutil
import signal
import struct
import subprocess
import sys
import tarfile
import tempfile
import termios
import time
import tomllib
import unittest
import wave
import zlib
import zipfile
from pathlib import Path

from screen import Screen

BINARY = os.path.abspath(sys.argv.pop(1))
POWERLINE = "".encode()
FOLDER_ICON = "".encode()
DOWN, RIGHT, F1, ESC, TAB = b"\x1bOB", b"\x1bOC", b"\x1bOP", b"\x1b", b"\t"


class FilesTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.root = Path(self.directory.name) / "project"
        (self.root / "alpha_dir").mkdir(parents=True)
        (self.root / "alpha_dir" / "gamma.py").write_text("")
        (self.root / "beta.txt").write_text("")
        self.config = Path(self.directory.name) / "config"
        self.screens = {}
        self.output = {}

    def tearDown(self):
        self.directory.cleanup()

    def write_config(self, text):
        (self.config / "files").mkdir(parents=True, exist_ok=True)
        (self.config / "files" / "config.toml").write_text(text)

    def environment(self, **extra):
        env = dict(os.environ, TERM="xterm-256color", LC_ALL="C", CTUI_ASCII="1",
                   HOME=self.directory.name, XDG_CONFIG_HOME=str(self.config))
        env.update(extra)
        return {key: value for key, value in env.items() if value is not None}

    def cli(self, *args):
        return subprocess.run([BINARY, *args], capture_output=True, env=self.environment())

    def observe(self, master, data):
        self.screens.setdefault(master, Screen()).feed(data)
        self.output[master] = self.output.get(master, b"") + data

    def read_until(self, master, needle, raw=False):
        deadline = time.monotonic() + 10

        def visible():
            return self.output.get(master, b"") if raw else self.screens[master].text()

        while needle not in visible() and time.monotonic() < deadline:
            if select.select([master], [], [], 0.1)[0]:
                self.observe(master, os.read(master, 65536))
        self.assertIn(needle, visible())
        return visible()

    def settle(self, master):
        deadline = time.monotonic() + 1
        while time.monotonic() < deadline and select.select([master], [], [], 0.15)[0]:
            self.observe(master, os.read(master, 65536))

    def wait_absent(self, master, needle):
        deadline = time.monotonic() + 10
        while needle in self.screens[master].text() and time.monotonic() < deadline:
            if select.select([master], [], [], 0.1)[0]:
                self.observe(master, os.read(master, 65536))
        self.assertNotIn(needle, self.screens[master].text())

    def resize(self, slave, rows, columns):
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))

    @contextlib.contextmanager
    def session(self, *args, exit_key=b"q", **env):
        master, slave = pty.openpty()
        self.screens[master] = Screen()
        self.output[master] = b""
        self.resize(slave, 24, 80)
        before = termios.tcgetattr(slave)
        process = subprocess.Popen([BINARY, *args], cwd=self.root, stdin=slave, stdout=slave,
                                   stderr=slave, env=self.environment(**env))
        try:
            yield master, slave, process
            os.write(master, exit_key)
            self.assertEqual(process.wait(timeout=10), 0)
            self.assertEqual(termios.tcgetattr(slave), before)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            os.close(master)
            os.close(slave)

    def footer(self, master):
        return self.screens[master].text().splitlines()[-1]

    def test_install_includes_the_manual_page(self):
        source = Path(__file__).resolve().parent.parent
        build = Path(self.directory.name) / "build"
        stage = Path(self.directory.name) / "stage"
        build.mkdir()
        shutil.copy2(BINARY, build / "files")
        result = subprocess.run(["make", "--no-print-directory", "-o", "all", "install", "BUILD=" + str(build),
                                 "DESTDIR=" + str(stage), "PREFIX=/usr"], cwd=source, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual((stage / "usr/bin/files").read_bytes(), Path(BINARY).read_bytes())
        page = (stage / "usr/share/man/man1/files.1").read_text()
        self.assertIn('.TH FILES 1 ', page)
        self.assertIn('.SH "NAME"', page)

    def test_version(self):
        result = self.cli("--version")
        self.assertRegex(result.stdout, rb"^\d+\.\d+\.\d+\n$")
        self.assertEqual(result.stderr, b"")

    def test_help(self):
        for option in ("--help", "-h"):
            with self.subTest(option=option):
                result = self.cli(option)
                self.assertEqual(result.returncode, 0)
                self.assertIn(b"Usage: files", result.stdout)
                self.assertIn(b"Ctrl+Q", result.stdout)
                self.assertEqual(result.stderr, b"")

    def test_invalid_arguments(self):
        for args in (["--unknown"], ["--version", "extra"], ["a", "b"]):
            with self.subTest(args=args):
                result = self.cli(*args)
                self.assertEqual(result.returncode, 2)
                self.assertIn(b"Usage: files", result.stderr)
                self.assertEqual(result.stdout, b"")

    def test_requires_terminal(self):
        result = subprocess.run([BINARY], input=b"", capture_output=True, env=self.environment())
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"interactive terminal is required", result.stderr)

    def test_not_a_folder(self):
        master, slave = pty.openpty()
        try:
            process = subprocess.run([BINARY, str(self.root / "beta.txt")], stdin=slave,
                                     stdout=slave, stderr=subprocess.PIPE, env=self.environment())
        finally:
            os.close(master)
            os.close(slave)
        self.assertEqual(process.returncode, 1)
        self.assertIn(b"files: ", process.stderr)

    def test_header_tree_and_footer(self):
        with self.session() as (master, _, _):
            screen = self.read_until(master, b"beta.txt")
            self.assertIn(b"[F]", screen.splitlines()[0])
            self.assertIn(b"project", screen.splitlines()[0])
            self.assertIn(b"alpha_dir", screen)
            self.assertNotIn(b"gamma.py", screen)
            self.read_until(master, b"~/project")
            self.read_until(master, b"1/3")
            self.assertIn(b"1/3", self.footer(master))

    def test_footer_frames_the_segments_with_the_name_and_the_version(self):
        version = self.cli("--version").stdout.strip()
        with self.session() as (master, _, _):
            footer = self.read_until(master, b"1/3 < " + version).splitlines()[-1]
            self.assertRegex(footer, rb"^ files > ~/project > \. > +< 1/3 < " + re.escape(version) + rb"$")

    def test_narrow_footer_gives_up_the_version_before_the_position(self):
        version = self.cli("--version").stdout.strip()
        with self.session() as (master, slave, process):
            self.read_until(master, version)
            # 24 columns of left run, 6 of position, 8 of version: the
            # version needs 39 columns, the position 31.
            for columns, kept, dropped in ((39, [b"1/3", version], []), (38, [b"1/3"], [version]),
                                           (31, [b"1/3"], [version]), (30, [], [b"1/3", version])):
                self.resize(slave, 24, columns)
                os.kill(process.pid, signal.SIGWINCH)
                self.settle(master)
                footer = self.footer(master)
                self.assertTrue(footer.startswith(b" files > ~/project > . >"), footer)
                for text in kept:
                    self.assertIn(text, footer)
                for text in dropped:
                    self.assertNotIn(text, footer)

    def test_navigate_and_expand(self):
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, DOWN)
            self.read_until(master, b"2/3")
            self.assertIn(b"alpha_dir", self.footer(master))
            os.write(master, RIGHT)
            self.read_until(master, b"gamma.py")
            os.write(master, b"j")
            self.read_until(master, b"alpha_dir/gamma.py")
            self.read_until(master, b"3/4")
            self.assertIn(b"3/4", self.footer(master))

    def test_folder_argument(self):
        with self.session(str(self.root / "alpha_dir")) as (master, _, _):
            self.read_until(master, b"gamma.py")
            self.assertNotIn(b"beta.txt", self.screens[master].text())

    def test_info_panel(self):
        (self.root / "beta.txt").write_bytes(b"x" * 1234)
        with self.session() as (master, _, _):
            screen = self.read_until(master, b"Permissions")
            self.assertIn(b"Folder", screen)
            self.assertRegex(screen, rb"Items +2")
            os.write(master, DOWN)
            self.read_until(master, b"2/3")
            self.assertRegex(self.read_until(master, b"Items"), rb"Name +alpha_dir")
            self.assertRegex(self.read_until(master, b"Items"), rb"Items +1")
            os.write(master, DOWN)
            screen = self.read_until(master, b"1.2 KiB (1234 B)")
            self.assertRegex(screen, rb"Kind +File")
            self.assertRegex(screen, rb"MIME +text/plain")
            self.assertRegex(screen, rb"Name +beta.txt")
            self.assertNotIn(b"Items", screen)
            self.click(master, 2, 70)
            self.settle(master)
            self.assertIn(b"3/3", self.footer(master))

    def test_preview_tab(self):
        (self.root / "beta.txt").write_text("first line\n\tindented\n")
        with self.session() as (master, _, _):
            self.read_until(master, b"Permissions")
            os.write(master, TAB)
            self.read_until(master, b"alpha_dir/")
            self.wait_absent(master, b"Permissions")
            screen = self.screens[master].text()
            self.assertRegex(screen, rb"Info +Preview")
            self.assertRegex(screen, rb"\n +beta.txt\n")
            self.assertNotIn(b"Permissions", screen)
            os.write(master, DOWN + RIGHT + b"j")
            self.read_until(master, b"alpha_dir/gamma.py")
            self.read_until(master, b"(empty file)")
            os.write(master, b"j")
            rows = self.read_until(master, b"indented").splitlines()
            first = next(i for i, row in enumerate(rows) if b"first line" in rows[i])
            # The tab is expanded to the next four-column stop.
            self.assertEqual(rows[first + 1].index(b"indented"), rows[first].index(b"first line") + 4)
            os.write(master, TAB)
            self.read_until(master, b"Permissions")
            self.wait_absent(master, b"first line")

    def test_click_on_the_tabs(self):
        with self.session() as (master, _, _):
            labels = self.read_until(master, b"Permissions").splitlines()[1]
            self.click(master, 1, labels.index(b"Preview"))
            self.read_until(master, b"alpha_dir/")
            self.wait_absent(master, b"Permissions")
            self.click(master, 1, labels.index(b"Info"))
            self.read_until(master, b"Permissions")
            self.assertIn(b"1/3", self.footer(master))

    def test_binary_preview(self):
        (self.root / "beta.txt").write_bytes(b"\x7fELF\x02\x01\x01\x00" + bytes(56))
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jj" + TAB)
            self.read_until(master, b"00000000  7f 45 4c 46")

    def test_archive_preview(self):
        for name in ("beta.tar.gz", "beta.zip"):
            with self.subTest(archive=name):
                (self.root / "beta.txt").unlink(missing_ok=True)
                for old in self.root.glob("beta.*"):
                    old.unlink()
                archive = self.root / name
                if name.endswith(".zip"):
                    with zipfile.ZipFile(archive, "w") as z:
                        z.writestr("docs/readme.md", "x" * 1234)
                else:
                    with tarfile.open(archive, "w:gz") as t:
                        t.add(self.root / "alpha_dir", arcname="docs")
                with self.session() as (master, _, _):
                    self.read_until(master, name.encode())
                    os.write(master, b"jj" + TAB)
                    screen = self.read_until(master, b"docs/")
                    self.assertRegex(screen, rb"\n +[0-9]+ entr(y|ies)\n")

    @staticmethod
    def png(width, height, rgb):
        def chunk(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        raw = b"".join(b"\x00" + bytes(rgb) * width for _ in range(height))
        header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
        return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")

    def test_image_preview(self):
        (self.root / "beta.txt").unlink()
        (self.root / "beta.png").write_bytes(self.png(16, 8, (255, 0, 0)))
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.png")
            os.write(master, b"jj" + TAB)
            self.read_until(master, b"png image, 16x8")

    def test_syntax_colors(self):
        (self.root / "beta.txt").unlink()
        (self.root / "beta.c").write_text("/* note */\nint main(void) { return 7; }\n")
        self.write_config("[syntax]\nkeyword = 200\ncomment = 201\n")
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.c")
            os.write(master, b"jj" + TAB)
            self.read_until(master, b"return 7;")
            self.settle(master)
            output = self.output[master]
            self.assertRegex(output, rb"\x1b\[38;5;200mint\b")
            self.assertRegex(output, rb"\x1b\[38;5;201m/\* note \*/")

    def test_graphics_setting(self):
        (self.root / "beta.txt").unlink()
        (self.root / "beta.png").write_bytes(self.png(16, 8, (255, 0, 0)))
        sixel = re.compile(rb"\x1bP[0-9;]*q")
        for graphics, pixels in (("sixel", True), ("none", False)):
            with self.subTest(graphics=graphics):
                self.write_config(f'[preview]\ngraphics = "{graphics}"\n')
                with self.session(TERM="xterm-256color", CTUI_IMAGE_PROTOCOL="kitty") as (master, _, _):
                    self.read_until(master, b"beta.png")
                    os.write(master, b"jj" + TAB)
                    self.read_until(master, b"png image, 16x8")
                    self.settle(master)
                    self.assertEqual(bool(sixel.search(self.output[master])), pixels)
                    self.assertNotIn(b"\x1b_G", self.output[master])

    @unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
    def test_video_preview(self):
        (self.root / "beta.txt").unlink()
        subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc=size=64x48:rate=10",
                        "-t", "2", "-c:v", "mpeg4", str(self.root / "beta.mp4")], check=True)
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.mp4")
            os.write(master, b"jj" + TAB)
            self.read_until(master, b"Duration 00:00:02")
            self.read_until(master, b"Video mpeg4 64x48, 10.00 fps")

    def test_audio_preview(self):
        (self.root / "beta.txt").unlink()
        self.write_wav(self.root / "beta.wav")
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.wav")
            os.write(master, b"jj" + TAB)
            self.read_until(master, b"WAV / WAVE (Waveform Audio)")
            self.read_until(master, b"Duration 00:00:03")
            self.read_until(master, b"Audio pcm_s16le, 8000 Hz, 2 channe...")
            self.read_until(master, b"*" * 30)

    def write_wav(self, path, seconds=3, channels=2):
        with wave.open(str(path), "wb") as w:
            w.setnchannels(channels)
            w.setsampwidth(2)
            w.setframerate(8000)
            w.writeframes(b"\x00\x10" * channels * 8000 * seconds)

    def cover_drawn(self, name, caption):
        """Whether the preview of name draws a picture above caption."""
        sixel = re.compile(rb"\x1bP[0-9;]*q")
        self.write_config('[preview]\ngraphics = "sixel"\n')
        with self.session(TERM="xterm-256color") as (master, _, _):
            self.read_until(master, name.encode())
            os.write(master, b"jj" + TAB)
            self.read_until(master, caption)
            self.settle(master)
            return bool(sixel.search(self.output[master]))

    def test_sound_cover_beside_it(self):
        (self.root / "beta.txt").unlink()
        self.write_wav(self.root / "beta.wav")
        self.assertFalse(self.cover_drawn("beta.wav", b"WAV / WAVE"))
        (self.root / "Cover.PNG").write_bytes(self.png(16, 16, (0, 0, 255)))
        self.assertTrue(self.cover_drawn("beta.wav", b"WAV / WAVE"))

    @unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
    def test_sound_cover_inside_it(self):
        (self.root / "beta.txt").unlink()
        (self.root / "alpha_dir" / "red.png").write_bytes(self.png(16, 16, (255, 0, 0)))
        subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "sine=duration=1",
                        "-i", str(self.root / "alpha_dir" / "red.png"), "-map", "0", "-map", "1",
                        "-c:a", "flac", "-c:v", "png", "-disposition:v", "attached_pic",
                        "-metadata", "title=Song", str(self.root / "beta.flac")], check=True)
        self.assertTrue(self.cover_drawn("beta.flac", b"Title        Song"))

    def test_configured_panel_key(self):
        self.write_config('[keybindings]\nswitch_panel = "p"\n')
        with self.session() as (master, _, _):
            self.read_until(master, b"Permissions")
            os.write(master, TAB)
            self.settle(master)
            self.assertIn(b"Permissions", self.screens[master].text())
            os.write(master, b"p")
            self.read_until(master, b"alpha_dir/")

    def test_scroll_the_preview(self):
        (self.root / "beta.txt").write_text("".join(f"row {n:03}\n" for n in range(1, 201)))
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jj" + TAB)
            screen = self.read_until(master, b"row 001")
            self.assertNotIn(b"row 030", screen)
            self.read_until(master, b"#")
            os.write(master, b"\x04")
            self.read_until(master, b"row 030")
            self.wait_absent(master, b"row 001")
            os.write(master, b"\x15")
            self.read_until(master, b"row 001")
            os.write(master, b"\x04" * 30)
            self.read_until(master, b"row 200")
            os.write(master, b"k")
            self.read_until(master, b"gamma.py")
            self.wait_absent(master, b"row 200")
            os.write(master, b"j")
            self.read_until(master, b"row 001")

    def test_preview_scrollbar(self):
        (self.root / "beta.txt").write_text("".join(f"row {n:03}\n" for n in range(1, 201)))
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jj" + TAB)
            self.read_until(master, b"row 001")
            self.read_until(master, b"#")
            # The thumb, at the top of the track (rows 3 to 22 of the last
            # column), dragged to its bottom shows the last rows.
            self.drag(master, [3, 10, 22], 79)
            self.read_until(master, b"row 200")
            self.wait_absent(master, b"row 001")
            # Above the thumb: a page up.
            self.click(master, 3, 79)
            self.wait_absent(master, b"row 200")
            self.assertIn(b"beta.txt", self.footer(master))

    def test_info_panel_needs_80_columns(self):
        with self.session() as (master, slave, process):
            self.read_until(master, b"Permissions")
            self.resize(slave, 24, 79)
            os.kill(process.pid, signal.SIGWINCH)
            self.wait_absent(master, b"Permissions")
            self.read_until(master, b"beta.txt")

    def test_ctrl_q_quits(self):
        with self.session(exit_key=b"\x11") as (master, _, _):
            self.read_until(master, b"beta.txt")

    def test_resize(self):
        with self.session() as (master, slave, process):
            self.read_until(master, b"beta.txt")
            for rows, columns in ((1, 1), (3, 20), (30, 100)):
                self.settle(master)
                self.resize(slave, rows, columns)
                os.kill(process.pid, signal.SIGWINCH)
                self.settle(master)
                self.assertIsNone(process.poll())
            self.read_until(master, b"beta.txt")

    def test_unicode_glyphs(self):
        with self.session(LC_ALL="C.UTF-8", CTUI_ASCII=None) as (master, _, _):
            self.read_until(master, POWERLINE, raw=True)
            self.read_until(master, FOLDER_ICON, raw=True)

    def test_dump_config_round_trips(self):
        result = self.cli("--dump-config")
        self.assertEqual(result.returncode, 0)
        settings = tomllib.loads(result.stdout.decode())
        self.assertEqual(settings["keybindings"]["quit"], ["q", "Ctrl+Q"])
        self.assertEqual(settings["keybindings"]["help"], ["F1", "?"])
        self.assertIn("bar", settings["theme"])
        self.write_config(result.stdout.decode())
        check = self.cli("--check-config")
        self.assertEqual(check.returncode, 0)
        self.assertIn(b"config.toml", check.stdout)

    def test_check_config(self):
        result = self.cli("--check-config")
        self.assertEqual((result.returncode, result.stdout, result.stderr),
                         (0, b"Configuration valid: defaults\n", b""))
        self.write_config('[keybindings]\nquit = "Hyper+Q"\n')
        result = self.cli("--check-config")
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"quit: invalid shortcut", result.stderr)

    def test_invalid_config_stops_before_the_interface(self):
        self.write_config("[keybindings]\nup = \"q\"\n")
        master, slave = pty.openpty()
        try:
            process = subprocess.run([BINARY], cwd=self.root, stdin=slave, stdout=slave,
                                     stderr=subprocess.PIPE, env=self.environment())
        finally:
            os.close(master)
            os.close(slave)
        self.assertEqual(process.returncode, 1)
        self.assertIn(b"conflict between up and quit", process.stderr)

    def test_configured_keybindings(self):
        self.write_config('[keybindings]\nquit = "x"\ndown = "n"\nopen = "o"\n')
        with self.session(exit_key=b"x") as (master, _, process):
            self.read_until(master, b"beta.txt")
            os.write(master, b"qj")
            self.settle(master)
            self.assertIsNone(process.poll())
            self.assertIn(b"1/3", self.footer(master))
            os.write(master, b"no")
            self.read_until(master, b"gamma.py")

    def test_configured_theme(self):
        self.write_config('[theme]\nbar = "#ff0000"\n')
        with self.session() as (master, _, _):
            self.read_until(master, b"48;5;196", raw=True)

    def test_help_overlay(self):
        with self.session() as (master, _, process):
            self.read_until(master, b"beta.txt")
            os.write(master, F1)
            screen = self.read_until(master, b"Close the shortcuts")
            self.assertIn(b"Keyboard shortcuts", screen)
            self.assertIn(b"Navigation", screen)
            self.assertIn(b"q / Ctrl+Q", screen)
            self.assertIn(b"Close the shortcuts", screen)
            os.write(master, ESC)
            self.wait_absent(master, b"Keyboard shortcuts")
            os.write(master, b"?")
            self.read_until(master, b"Keyboard shortcuts")
            os.write(master, b"q")
            self.wait_absent(master, b"Keyboard shortcuts")
            self.assertIsNone(process.poll())

    def click(self, master, row, column):
        """A left press and its release at a cell of the screen, counted from 0."""
        cell = b"%d;%d" % (column + 1, row + 1)
        os.write(master, b"\x1b[<0;" + cell + b"M\x1b[<0;" + cell + b"m")

    def test_tree_click(self):
        with self.session() as (master, _, process):
            self.read_until(master, b"beta.txt")
            rows = self.screens[master].text().splitlines()
            beta = next(row for row, line in enumerate(rows) if b"beta.txt" in line)
            alpha = next(row for row, line in enumerate(rows) if b"alpha_dir" in line)
            self.click(master, beta, 10)
            self.read_until(master, b"3/3")
            self.click(master, alpha, 10)
            self.read_until(master, b"2/3")
            self.assertNotIn(b"gamma.py", self.screens[master].text())
            self.click(master, alpha, 10)
            self.read_until(master, b"gamma.py")
            self.read_until(master, b"2/4")
            self.click(master, 20, 10)
            self.settle(master)
            self.assertIn(b"2/4", self.footer(master))
            self.assertIsNone(process.poll())

    def drag(self, master, rows, column):
        """A left press on the first of rows, moves to the others with the
        button held, and the release on the last, counted from 0."""
        cell = lambda row: b"%d;%d" % (column + 1, row + 1)
        os.write(master, b"\x1b[<0;" + cell(rows[0]) + b"M")
        for row in rows[1:]:
            os.write(master, b"\x1b[<32;" + cell(row) + b"M")
        os.write(master, b"\x1b[<0;" + cell(rows[-1]) + b"m")

    def test_tree_scrollbar(self):
        (self.root / "beta.txt").unlink()
        for i in range(1, 41):
            (self.root / "alpha_dir" / ("f%02d" % i)).write_text("")
        with self.session() as (master, _, _):
            self.read_until(master, b"alpha_dir")
            # Drags need the moves with a button held, which ncurses does
            # not ask for.
            self.read_until(master, b"\x1b[?1002h", raw=True)
            os.write(master, b"jl")
            self.read_until(master, b"f20")
            # The bar is the last column of the tree, its thumb at the top.
            column = self.read_until(master, b"2/43").splitlines()[1].index(b"#")
            # Below the thumb: a page down; the selection stays on alpha_dir.
            self.click(master, 22, column)
            self.read_until(master, b"f40")
            self.wait_absent(master, b"f01")
            self.assertIn(b"alpha_dir > ", self.footer(master))
            self.assertIn(b" 2/43", self.footer(master))
            # The thumb, now at the bottom, dragged back to the top.
            self.drag(master, [20, 15, 8, 1], column)
            self.read_until(master, b"f01")
            self.wait_absent(master, b"f40")
            # Scrolled off again, a key brings the selection back into view.
            self.click(master, 22, column)
            self.wait_absent(master, b"[D] alpha_dir")
            os.write(master, b"j")
            self.read_until(master, b"alpha_dir/f01")
            self.read_until(master, b"[F] f01")
    def test_rename(self):
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jjr")
            self.read_until(master, b"Rename to")
            os.write(master, b"\x7f" * 8 + b"delta.md\r")
            self.wait_absent(master, b"Rename to")
            self.read_until(master, b"delta.md")
            self.assertTrue((self.root / "delta.md").exists())
            self.assertFalse((self.root / "beta.txt").exists())
            self.read_until(master, b"> delta.md")
            os.write(master, b"r" + b"\x7f" * 8 + b"alpha_dir\r")
            self.read_until(master, b"alpha_dir: already exists")
            self.assertTrue((self.root / "delta.md").exists())
            os.write(master, b"r")
            self.read_until(master, b"Rename to")
            os.write(master, b"x" + ESC)
            self.wait_absent(master, b"Rename to")
            self.assertTrue((self.root / "delta.md").exists())
            os.write(master, b"kkr")
            self.read_until(master, b"project: the root of the tree")
            self.assertNotIn(b"Rename to", self.screens[master].text())

    def test_rename_keeps_the_open_folders(self):
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jlj")
            self.read_until(master, b"alpha_dir/gamma.py")
            os.write(master, b"r" + b"\x7f" * 8 + b"delta.py\r")
            self.read_until(master, b"alpha_dir/delta.py")
            self.assertTrue((self.root / "alpha_dir" / "delta.py").exists())
            self.read_until(master, b"3/4")

    def wheel(self, master, row, column, notches):
        """Notches of the wheel at a cell, down when positive, up else."""
        button = 65 if notches > 0 else 64
        for _ in range(abs(notches)):
            os.write(master, b"\x1b[<%d;%d;%dM" % (button, column + 1, row + 1))

    def test_wheel(self):
        (self.root / "beta.txt").write_text("".join(f"row {n:03}\n" for n in range(1, 201)))
        for i in range(1, 41):
            (self.root / "alpha_dir" / ("f%02d" % i)).write_text("")
        with self.session() as (master, _, _):
            self.read_until(master, b"alpha_dir")
            os.write(master, b"jl")
            self.read_until(master, b"f20")
            # Over the tree: its rows move, not the selection.
            self.wheel(master, 5, 5, 10)
            self.read_until(master, b"f40")
            self.wait_absent(master, b"[F] f01")
            self.assertIn(b" 2/44", self.footer(master))
            self.wheel(master, 5, 5, -10)
            self.read_until(master, b"[F] f01")
            # Over the preview of beta.txt, the last entry.
            os.write(master, b"\x1bOF" + TAB)
            self.read_until(master, b"row 001")
            # Two notches of three rows.
            self.wheel(master, 10, 60, 2)
            self.read_until(master, b"row 026")
            self.wait_absent(master, b"row 001")
            self.wheel(master, 10, 60, -2)
            self.read_until(master, b"row 001")
            self.assertIn(b"beta.txt", self.footer(master))
    def test_delete(self):
        (self.root / "alpha_dir" / "inner").mkdir()
        (self.root / "alpha_dir" / "inner" / "deep.txt").write_text("deep")
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jjd")
            self.read_until(master, b"Confirm")
            os.write(master, b"n")
            self.wait_absent(master, b"Confirm")
            self.assertTrue((self.root / "beta.txt").exists())
            os.write(master, b"\x1b[3~")
            self.read_until(master, b"Confirm")
            os.write(master, b"y")
            self.wait_absent(master, b"beta.txt")
            self.assertFalse((self.root / "beta.txt").exists())
            self.read_until(master, b"2/2")
            os.write(master, b"d")
            self.read_until(master, b"Confirm")
            os.write(master, b"y")
            self.wait_absent(master, b"alpha_dir")
            self.assertEqual(list(self.root.iterdir()), [])
            self.read_until(master, b"1/1")
            os.write(master, b"d")
            self.read_until(master, b"project: the root of the tree")

    def pick_folder(self, master, steps, key=b" "):
        """Moves steps rows down the open folder picker, then chooses."""
        self.read_until(master, b"Select folder")
        os.write(master, b"j" * steps + key)
        self.wait_absent(master, b"Select folder")

    def test_copy(self):
        (self.root / "beta.txt").write_text("beta")
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jjc")
            self.read_until(master, b"Select folder")
            os.write(master, ESC)
            self.wait_absent(master, b"Select folder")
            self.assertNotIn(b"Copy into", self.screens[master].text())
            # Into alpha_dir, the row after ".", where the picker starts.
            os.write(master, b"c")
            self.pick_folder(master, 1)
            self.read_until(master, b"Copy into")
            os.write(master, b"\r")
            self.wait_absent(master, b"Copy into")
            self.assertEqual((self.root / "alpha_dir" / "beta.txt").read_text(), "beta")
            self.assertEqual((self.root / "beta.txt").read_text(), "beta")
            os.write(master, b"c")
            self.pick_folder(master, 1)
            os.write(master, b"\r")
            self.read_until(master, b"alpha_dir/beta.txt: already exists")
            # Beside it under another name: "." with Enter.
            os.write(master, b"c")
            self.pick_folder(master, 0, b"\r")
            self.read_until(master, b"Copy into")
            os.write(master, b"\x7f" * 8 + b"delta.txt\r")
            self.read_until(master, b"> delta.txt")
            self.assertEqual((self.root / "delta.txt").read_text(), "beta")
            os.write(master, b"kkc")
            self.pick_folder(master, 1)
            os.write(master, b"\r")
            self.read_until(master, b"alpha_dir: cannot go inside itself")
            self.assertFalse((self.root / "alpha_dir" / "alpha_dir").exists())

    def test_move(self):
        (self.root / "beta.txt").write_text("beta")
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, b"jjm")
            self.pick_folder(master, 1)
            self.read_until(master, b"Move into")
            os.write(master, b"\r")
            self.wait_absent(master, b"Move into")
            self.wait_absent(master, b"beta.txt")
            self.assertEqual((self.root / "alpha_dir" / "beta.txt").read_text(), "beta")
            self.assertFalse((self.root / "beta.txt").exists())
            os.write(master, b"l")
            self.read_until(master, b"beta.txt")
            # Up from alpha_dir with "..", which selects alpha_dir, then
            # "." above it with Enter.
            os.write(master, b"jm")
            self.read_until(master, b"Select folder")
            os.write(master, b"k\r")
            self.read_until(master, b"[D] alpha_dir")
            os.write(master, b"k\r")
            self.wait_absent(master, b"Select folder")
            self.read_until(master, b"Move into")
            os.write(master, b"\x7f" * 8 + b"delta.txt\r")
            self.read_until(master, b"> delta.txt")
            self.assertEqual((self.root / "delta.txt").read_text(), "beta")
            self.assertFalse((self.root / "alpha_dir" / "beta.txt").exists())

    def test_help_close_button(self):
        with self.session() as (master, _, process):
            self.read_until(master, b"beta.txt")
            os.write(master, F1)
            screen = self.read_until(master, b"Close the shortcuts")
            row, line = next((row, line) for row, line in enumerate(screen.splitlines())
                             if b"Keyboard shortcuts" in line)
            self.click(master, row, line.index(b"Keyboard"))
            self.settle(master)
            self.assertIn(b"Keyboard shortcuts", self.screens[master].text())
            self.click(master, row, line.rindex(b"x"))
            self.wait_absent(master, b"Keyboard shortcuts")
            self.assertIsNone(process.poll())

    def test_configured_help_key(self):
        self.write_config('[keybindings]\nhelp = "F2"\n')
        with self.session() as (master, _, _):
            self.read_until(master, b"beta.txt")
            os.write(master, F1)
            self.settle(master)
            self.assertNotIn(b"Keyboard shortcuts", self.screens[master].text())
            os.write(master, b"\x1bOQ")
            screen = self.read_until(master, b"Close the shortcuts")
            self.assertIn(b"F2", screen)
            os.write(master, b"\x1bOQ")
            self.wait_absent(master, b"Keyboard shortcuts")


if __name__ == "__main__":
    unittest.main()

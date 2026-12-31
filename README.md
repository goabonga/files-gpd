# files

[![ci](https://github.com/goabonga/files-gpd/actions/workflows/ci.yml/badge.svg)](https://github.com/goabonga/files-gpd/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/goabonga/files-gpd)](https://github.com/goabonga/files-gpd/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A terminal file manager built with [ctui](https://github.com/goabonga/ctui):
it shows a folder as a tree with file icons, between a powerline tab bar and
a status bar.

## Requirements

A C11 compiler (gcc or clang), a C++11 compiler (g++ or clang++), GNU
`make`, `pkg-config`, `ncursesw`, `json-c`, `toml11`, libmagic (from `file`),
`libarchive`, `ffmpeg`, GNU `source-highlight` (with the Boost headers to
build) and [ctui](https://github.com/goabonga/ctui) >= 0.2.0,
whose installation must provide `ctui.pc` (set `PKG_CONFIG_PATH` for a custom
prefix). The terminal tests need Python 3.

## Build

```bash
make
./build/files [folder]
./build/files --version
```

`make install` installs the binary under `$(PREFIX)/bin` (default
`/usr/local`) and the manual page under `$(PREFIX)/share/man/man1`, honouring
`DESTDIR`; `man ./doc/files.1` reads it from the sources.
`make uninstall` removes the files `make install` put there.

`make help` lists the targets and the build options.

## Usage

```bash
files [folder]
```

files opens `folder` (default: the current one) as a tree: the tab bar shows
its name, the tree lists its entries (folders first) with icons coloured by
file type, and the status bar shows the name of the program, the folder, the
selected path, the position of the selection and the version of files. On a
terminal of 80 columns or more, the right half holds two tabs about the
selected entry:

- **Info**: its name and kind, its MIME type and charset as detected by
  libmagic, its size (the number of entries for a folder), the target of a
  symbolic link, its permissions and owner, and when it was last modified,
  accessed and changed.
- **Preview**: the start of a file, as text, or as a hex dump when libmagic
  finds it binary. Source code is coloured by GNU source-highlight, in the
  colours editor gives comments, strings, keywords, numbers and
  preprocessor lines; its language comes from the name of the file (about
  110 languages: C, Python, shell, Rust, Go, JavaScript, Makefile...), else
  from its first line (`#!/usr/bin/env python3`, a mode line, `<?xml`).
  files adds YAML (`.yaml`, `.yml`, `.clang-format`, `.clang-tidy`) and TOML
  (`.toml`) with definitions of its own, installed in `PREFIX/share/files`
  and found beside the program (`../share/files`, or `../data` when run from
  the build folder); `FILES_DATADIR` names another folder.
  Other files show the entries of an archive read by libarchive (zip, tar
  and its compressed forms, 7z, rar, cpio, ISO images...) with their sizes,
  or an image or a frame taken at a tenth of a video, decoded by ffmpeg, with
  its format, size, duration and streams. A sound (MP3, FLAC, Ogg Vorbis,
  Opus, AAC, WAV...) shows its format, its tags (title, artist, album, date,
  genre, track...), its duration, and its codec, rate, channels, depth and
  bit rate, under its cover: the picture it holds (mp3, FLAC, MP4...), else
  `cover`, `folder`, `front` or `album` `.jpg`, `.jpeg`, `.png` or `.webp`
  in its folder, whatever their case, and above its waveform, drawn in
  Braille dots by ctui (`*` in ASCII) from the lowest and the highest
  samples of 128 stretches, a twentieth of a second read at the start of
  each so that an hour costs no more than a song. A folder shows its
  entries, folders first. Pictures use the terminal's own pixels (Kitty
  graphics or Sixel) when it has them, and half blocks elsewhere, inside tmux
  for instance (see `graphics` in the [configuration](#configuration));
  ffmpeg only ever reads them as local files. Only regular files are read, at
  most 16 KiB of them, so a pipe or a device never blocks the preview.

A tab longer than the screen shows a scrollbar; it scrolls by half a page and
starts again at the top when another entry is selected. A click on its
scrollbar moves it a page, and its thumb follows a drag. The wheel scrolls
the tab or the tree under the pointer three rows a notch, and the shortcuts
when they are open.

The icons and the powerline dividers need a UTF-8 locale and a
[Nerd Font](https://www.nerdfonts.com/); elsewhere, or with `CTUI_ASCII` set,
ctui draws ASCII stand-ins such as `[D]` and `>`.

| Default keys | Action |
| --- | --- |
| `Up` / `k`, `Down` / `j` | Select the previous or next entry |
| `PageUp`, `PageDown` | Move one page up or down |
| `Home`, `End` | Select the first or last entry |
| `Enter`, `Right` / `l` | Expand or collapse the selected folder |
| `Left` / `h` | Collapse the folder or select its parent |
| `c` | Copy the selected entry |
| `m` | Move the selected entry |
| `r` | Rename the selected entry |
| `d`, `Delete` | Delete the selected entry |
| `Tab` | Switch between the Info and Preview tabs |
| `Ctrl+D`, `Ctrl+U` | Scroll the tab down or up half a page |
| `F1`, `?` | Show the keyboard shortcuts |
| `q`, `Ctrl+Q` | Quit |

The shortcuts dialog lists the keys of the current configuration; `Esc`,
`Enter`, `q` or a click on its close button closes it. A click on an
entry of the tree selects it, and a click on the selected folder expands or
collapses it; a click on `Info` or `Preview` shows that tab. A click on the
scrollbar of the tree moves it a page, and its thumb follows a drag; the
selection stays where it is until a key moves it. The keys and the colours
can be changed in the
[configuration](#configuration).

Copying and moving open a folder picker on the folder of the entry: `Enter`
opens a folder, `Space` chooses the highlighted one and `Enter` on `.` the
one being browsed, `Backspace` goes up and `Esc` cancels. A prompt then asks
for the name of the entry there, its own by default. A folder is copied with
everything it holds, links as links and modes kept, but never inside itself;
moving to another file system copies, then deletes.
Renaming asks for the new name of the selected entry, in the same folder.
Deleting asks for a confirmation (`y` or `n`) and removes a folder with
everything it holds; symbolic links are removed, never followed.
files never overwrites an entry that exists and leaves the root of the tree
as it is; an operation that fails says why in the status bar. The tree is
read again afterwards, with the same folders expanded.

## Configuration

files reads `$XDG_CONFIG_HOME/files/config.toml` (by default
`~/.config/files/config.toml`) when it exists. Values left out keep their
defaults; an invalid file stops files with a message before the interface
starts.

```bash
mkdir -p ~/.config/files
files --dump-config > ~/.config/files/config.toml   # start from the defaults
files --check-config                                 # validate the file
```

`[keybindings]` binds each action (`up`, `down`, `page_up`, `page_down`,
`first`, `last`, `open`, `close`, `switch_panel`, `scroll_down`, `scroll_up`,
`copy`, `move`, `rename`, `delete`, `help`, `quit`) to a shortcut or to a list of up to four: a printable
character (`q`, `?`), `Ctrl+A` to `Ctrl+Z`, `F1` to `F24`, `Up`, `Down`,
`Left`, `Right`, `Home`, `End`, `PageUp`, `PageDown`, `Enter`, `Tab`, `Space`,
`Backspace` or `Delete`. An empty list disables an action, except `quit`; a
key cannot be bound to two actions.

`[theme]` sets the ctui palette (`bar`, `dark`, `soft`, `inactive`, `text`,
`green`, `red`, `yellow`, `info`, `green_bright`, `yellow_bright`,
`red_bright`, `accent`, `cyan`, `black`), the icon colours (`icon_blue`,
`icon_cyan`, `icon_green`, `icon_yellow`, `icon_orange`, `icon_purple`,
`icon_gray`) and the `foreground` and `background` of the tree, each as an
xterm-256 index (`-1` is the terminal default), a colour name (`red`,
`bright_blue`, `default`) or `#RRGGBB`.

`[syntax]` colours the source code of the preview like editor does:
`comment`, `string`, `keyword`, `number` and `preprocessor`, in the same
forms. Left out, they follow the theme (`soft`, `yellow`, `info`, `green`
and `cyan`).

`[preview]` sets `graphics`, how pictures are drawn:

| Value | Pictures |
|---|---|
| `"auto"` (default) | Kitty graphics in kitty, WezTerm and ghostty, Sixel in foot, mlterm, contour and iTerm2, half blocks elsewhere and inside tmux or screen; `CTUI_IMAGE_PROTOCOL=kitty`, `sixel` or `none` overrides the detection |
| `"kitty"` | the Kitty graphics protocol |
| `"sixel"` | Sixel, for a terminal that has it under a generic `TERM` (xterm `-ti vt340`, Konsole, Windows Terminal) or a multiplexer that passes it through |
| `"none"` | half blocks only |

A value other than `"auto"` wins over `CTUI_IMAGE_PROTOCOL`.

[examples/config.toml](examples/config.toml) lists every setting with its
default value.

## Tests

```bash
make test
```

`make test` runs the unit tests and the terminal tests, which drive the real
interface in a pseudo-terminal with Python 3. Both are built with
AddressSanitizer and UndefinedBehaviorSanitizer; pass `SANITIZE=` to disable
them on platforms that reject them.

## Code quality

```bash
make format-check   # clang-format
make lint           # clang-tidy
make format         # apply clang-format
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[MIT](LICENSE)

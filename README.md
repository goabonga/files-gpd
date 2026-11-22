# files

[![ci](https://github.com/goabonga/files/actions/workflows/ci.yml/badge.svg)](https://github.com/goabonga/files/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/goabonga/files)](https://github.com/goabonga/files/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

A terminal file manager built with [ctui](https://github.com/goabonga/ctui):
it shows a folder as a tree with file icons, between a powerline tab bar and
a status bar.

## Requirements

A C11 compiler (gcc or clang), GNU `make`, `pkg-config`, `ncursesw` and
[ctui](https://github.com/goabonga/ctui) >= 0.2.0, whose installation must
provide `ctui.pc` (set `PKG_CONFIG_PATH` for a custom prefix). The terminal
tests need Python 3.

## Build

```bash
make
./build/files [folder]
./build/files --version
```

`make install` installs the binary under `$(PREFIX)/bin` (default
`/usr/local`) and the manual page under `$(PREFIX)/share/man/man1`, honouring
`DESTDIR`; `man ./doc/files.1` reads it from the sources.

`make help` lists the targets and the build options.

## Usage

```bash
files [folder]
```

files opens `folder` (default: the current one) as a tree: the tab bar shows
its name, the tree lists its entries (folders first) with icons coloured by
file type, and the status bar shows the folder, the selected path and the
position of the selection. The icons and the powerline dividers need a UTF-8
locale and a [Nerd Font](https://www.nerdfonts.com/); elsewhere, or with
`CTUI_ASCII` set, ctui draws ASCII stand-ins such as `[D]` and `>`.

| Keys | Action |
| --- | --- |
| `Up` / `k`, `Down` / `j` | Select the previous or next entry |
| `PageUp`, `PageDown` | Move one page up or down |
| `Home`, `End` | Select the first or last entry |
| `Enter`, `Right` / `l` | Expand or collapse the selected folder |
| `Left` / `h` | Collapse the folder or select its parent |
| `q`, `Ctrl+Q` | Quit |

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

<p align="center"><img src="assets/logo.svg" width="96" alt="FastDoc logo"></p>

<h1 align="center">FastDoc</h1>

[English](README.md) | [Türkçe](README.tr.md)

[![CI](https://github.com/barlasardic/fastdoc/actions/workflows/ci.yml/badge.svg)](https://github.com/barlasardic/fastdoc/actions/workflows/ci.yml)

A very lightweight PDF viewer (C++17 + Qt Widgets + Poppler), built for smart boards and low-end machines running Pardus and other Debian-based systems.

- **Continuous scrolling** with a collapsible page thumbnail sidebar
- **Zoom** with buttons, touch pinch, or Ctrl+wheel
- **Jump to page** by typing a page number
- **Continues where you left off**: a PDF reopens at the spot where you closed it (last 50 files, stored only on this computer in `~/.local/share/fastdoc/recent.ini`)
- **Recent files**: started without a file, it lists the PDFs you opened last; tap one to open it
- **Pen and eraser**: write on the page with a black pen (drawings are not saved, the PDF is not changed)
- **Table of contents links**: tap a link inside the PDF to jump to that chapter
- Pages are prepared on a background thread: **the window never freezes**, the next page is ready before you turn to it
- **New version notice**: shown in the toolbar when a new version is out; nothing is installed on its own
- Works without internet, **0% CPU when idle**

## Why

Every PDF viewer we tried on our Pardus smart board lagged, even the ones that are supposed to be lightweight. FastDoc exists to fix that: it does only what a board needs (read, scroll, zoom, jump to a page, write on it) and nothing more.

## Install

```sh
curl -fsSL https://raw.githubusercontent.com/barlasardic/fastdoc/main/install.sh | sh
```

The script:
- Installs the build packages with `apt` if missing (asks for sudo): `build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev`.
- Builds FastDoc in Release mode and installs it as `~/.local/bin/fastdoc`, with a menu entry, logo and an "Open with" entry for PDFs.
- Does **not** change your default PDF application. If the build fails, the existing installation is left untouched.

Options (`... | sh -s -- <option>`):

| Option | Effect |
|---|---|
| `--default` | Also make FastDoc the default PDF viewer |
| `--python` | Install the old Python/GTK version instead (for comparison or fallback) |

## Command-line options

| Command | Effect |
|---|---|
| `fastdoc file.pdf` | Open a PDF |
| `fastdoc --update` | Check GitHub for a newer version and reinstall only if there is one |
| `fastdoc --set-default` | Make FastDoc the default PDF viewer (`xdg-mime`) |
| `fastdoc --version` | Print the version |
| `fastdoc --help` | Print usage |

The network is used only for the version check and `--update`: after startup, at most once a day, the version number on GitHub is read in the background (with `curl`). Without internet it is silently skipped. If FastDoc was installed as a system package (`/usr/bin`), `--update` only reports the new version and asks you to update the package. Old Python installs move to the C++ version with `fastdoc --update`.

## Uninstall

```sh
curl -fsSL https://raw.githubusercontent.com/barlasardic/fastdoc/main/uninstall.sh | sh
```

## Usage

| Action | How |
|---|---|
| Scroll | Pages flow continuously: mouse wheel, touch scrolling, `↑` `↓`, space |
| Page sidebar (left) | Toggle with the button or `F9`; tap a thumbnail to jump to that page |
| Go to page | Type a number in the box + Enter, arrow buttons, `PgUp`/`PgDn`, `←`/`→`, `Home`/`End` |
| Zoom in / out | `+` / `-` buttons, `+` `-` keys, Ctrl+wheel, touch pinch |
| Fit to width | Button or `0` |
| Go to a chapter | Tap its line in the table of contents (if the PDF has links; web addresses are not opened) |
| Pen / eraser | Buttons or `K` / `S`; press again or `Esc` to put it down. While active, a finger writes instead of scrolling. The eraser removes only what it touches |
| Open file | Button or Ctrl+O |

## Building (Release)

Dependencies (Debian / Pardus package names):

- Build: `build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev`
- Runtime: `libqt6widgets6 libpoppler-qt6-3`

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/fastdoc file.pdf
```

Requirements: CMake ≥ 3.13, a C++17 compiler, Qt ≥ 6.4 (Widgets), poppler-qt6.

## Pardus package (.deb)

For installing on many boards (school IT, ETAP), build a `.deb` **on the oldest target release** (e.g. Pardus 23) and install that on the boards:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j"$(nproc)"
(cd build && cpack)                       # -> build/fastdoc_0.5.0_amd64.deb
sudo apt install ./build/fastdoc_0.5.0_amd64.deb
```

Ready-made packages: CI builds the `.deb` on Debian 12 (same packages as Pardus 23) for every push (Actions → artifact `fastdoc-deb`), and attaches it to the GitHub release for tags like `v0.5.0`.

CPack fills the dependencies from the binary (`dpkg-shlibdeps`). The package installs `/usr/bin/fastdoc`, the menu entry and the icon. It does not change the default PDF viewer; run `fastdoc --set-default` per user if wanted.

### Compatibility

| | Pardus 23 "yirmiuc" (Debian 12) | Pardus 25 "yirmibes" (Debian 13) |
|---|---|---|
| Qt 6 / poppler-qt6 | 6.4.2 / 22.12 | 6.8.2 / 25.03 |
| CMake | 3.25 | 3.31 |

- **Verified:** package versions from the official Pardus repository indexes (`depo.pardus.org.tr`, `*-deb` suites, amd64). On Pardus 25 the `t64` libraries `Provide` the old names (`libqt6core6`, `libpoppler-qt6-3`), so a package built on Pardus 23 has satisfiable dependencies on Pardus 25 too.
- **Verified:** builds without warnings against Qt 6.10 + poppler-qt6 26.01; the `.deb` builds with CPack (Ubuntu 26.04).
- **Verified by CI:** build and an offscreen smoke test on Debian 12 (Qt 6.4.2, poppler 22.12) and Debian 13 (Qt 6.8.2, poppler 25.03), and installing the Debian 12 `.deb` on both.
- **Not verified:** building or running on an actual Pardus/ETAP system and touch pinch / kinetic touch scrolling on real board hardware. The ETAP release and Qt libraries preinstalled on the target boards are unknown. Do not assume a recent Qt version is on the boards.

## Performance

Measured with `tools/bench.cpp` (C++) and `tools/bench_python.py` (Python 0.2.0, unmodified). Both run the same scenarios under the same conditions: a 1000×700 window, fit-to-width, X11 (XWayland) with an Xfce-like environment and no KDE integration. The machine was a 16-core desktop with a warm file cache, **not a smart board**. Absolute numbers on a board will be higher; the comparison is what matters.

Test files: a small text PDF (3 pages), a scanned book (163 pages, 8 MB), a large vector PDF (230 pages, 16 MB) and a large scanned book (451 pages, 66 MB).

| | Python (GTK3) | C++ Qt 6 |
|---|---|---|
| Launch → first page, small PDF (median of 5) | 576 ms | 305 ms |
| Launch → first page, 451-page scan | 1011 ms | 318 ms |
| Next page, scanned 163 p (median) | 131–137 ms, UI frozen | 2–3 ms (prepared in advance) |
| Next page, scanned 451 p (median) | 311 ms, UI frozen | 2–4 ms |
| Longest UI freeze, 10 fast page turns (451 p scan) | 722 ms | 4 ms |
| Longest UI freeze, 4-step zoom (451 p scan) | 204 ms | 5 ms |

### Memory (MB)

Each cell: PSS after opening / PSS after viewing every page / peak RSS. Same conditions as above.

| File | Python (GTK3) | C++ Qt 6 |
|---|---|---|
| Small text PDF (3 p) | 60 / 78 / 123 | 31 / 39 / 89 |
| Scanned book (163 p) | 78 / 158 / 197 | 32 / 88 / 160 |
| Large vector PDF (230 p) | 60 / 154 / 192 | 32 / 92 / 152 |
| Large scanned book (451 p) | 70 / 164 / 204 | 35 / 91 / 201 |

C++ numbers are from the final code (with the allocator settings in `src/common.h`); Python numbers are from the unmodified `fastdoc.py`. The peak is about the same as Python; the steady-state memory is clearly lower.

Notes:
- "Next page" was measured with 300 ms of reading time between pages, so C++ shows the page prefetched in the background. If you jump ahead faster than a page can be rendered, you briefly see a blurred preview (if a thumbnail exists) or a white page. The UI stays responsive either way.
- In C++ the sharp image after zooming arrives 120–470 ms after the last zoom step: 150 ms of that is a deliberate wait until the movement stops. Meanwhile the existing image is shown scaled.
- PSS splits shared library pages between processes; RSS counts them fully.
- A Qt 5 build was measured as well: same speed, but more memory (PSS about 50 MB after opening, peak RSS up to 250 MB). FastDoc therefore targets Qt 6 only.

## How it works

- Poppler is opened and used **only** on one background render thread; the UI thread never touches the document, so it is never used concurrently.
- Opening a document reads only page sizes; the visible page is rendered first, then the visible thumbnails, then the next page (low priority).
- Each scroll/page turn/zoom **replaces** the render queue, so stale requests never pile up. A render that is no longer needed (or is blocking a more urgent page) is aborted via Poppler's abort callback. Results are tagged with a document id and page index, so old results cannot be drawn on the wrong document or page.
- Bitmap size follows the zoom and the screen's device pixel ratio. When a whole page would be too large (high zoom, 4K boards), only the visible area plus a margin is rendered.
- Rendered pages go into an LRU cache capped by bytes: at least 64 MB, or about 4 screens on large displays; thumbnails 8 MB.
- When switching documents, the new one is opened in the background; the old one stays usable until the new one is ready (or if it fails to open).

## Old Python version

`fastdoc.py` (Python + GTK3 + Poppler) is kept for comparison and as a fallback: `./install.sh --python`.

> The interface is currently in Turkish.

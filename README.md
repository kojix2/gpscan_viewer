# GPScan Viewer

[![Build](https://github.com/kojix2/gpscan_viewer/actions/workflows/build.yml/badge.svg)](https://github.com/kojix2/gpscan_viewer/actions/workflows/build.yml)
[![Lines of Code](https://img.shields.io/endpoint?url=https%3A%2F%2Ftokei.kojix2.net%2Fbadge%2Fgithub%2Fkojix2%2Fgpscan_viewer%2Flines)](https://tokei.kojix2.net/github/kojix2/gpscan_viewer)

A viewer for GrandPerspective-compatible scans on Linux and Windows.
On macOS, I recommend the original [GrandPerspective](https://grandperspectiv.sourceforge.net/).
Scans folders with [gpscan](https://github.com/kojix2/gpscan) and opens saved
GrandPerspective-compatible scans.

| Ubuntu | Windows |
| --- | --- |
| ![Ubuntu screenshot](https://raw.githubusercontent.com/kojix2/gpscan_viewer/screenshot/root.png) | ![Windows screenshot](https://raw.githubusercontent.com/kojix2/gpscan_viewer/screenshot/windows.png) |

## Installation

Download a prebuilt package from [GitHub Releases](https://github.com/kojix2/gpscan_viewer/releases).
Release packages include `gpscan`.

To build from source, see [BUILD.md](BUILD.md).

## Scan a folder

Choose **File → Scan Folder…**, then select a folder. The viewer shows the
treemap when scanning finishes. Use **Reload** to scan the same folder again.
If `gpscan` reports skipped entries, the viewer shows the available results
and a warning with details.

## License

This project is released under the GNU General Public License.
See [COPYING.txt](COPYING.txt).

## Acknowledgements

This is an independent, unofficial derivative work of GrandPerspective (macOS) by Erwin Bonsma.
It is not affiliated with or endorsed by Erwin Bonsma or the GrandPerspective project.

Copyright (C) 2005-2025, Erwin Bonsma.

This project was developed primarily with the assistance of AI tools.

GrandPerspective is distributed under the GNU General Public License (GPL), and this project is
distributed under GPL-2.0-or-later accordingly.

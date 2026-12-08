# GPScan Viewer

[![Build](https://github.com/kojix2/gpscan_viewer/actions/workflows/build.yml/badge.svg)](https://github.com/kojix2/gpscan_viewer/actions/workflows/build.yml)
[![Lines of Code](https://img.shields.io/endpoint?url=https%3A%2F%2Ftokei.kojix2.net%2Fbadge%2Fgithub%2Fkojix2%2Fgpscan_viewer%2Flines)](https://tokei.kojix2.net/github/kojix2/gpscan_viewer)

![Screenshot](https://raw.githubusercontent.com/kojix2/gpscan_viewer/screenshot/root.png)

- Unofficial Qt viewer for [GrandPerspective](https://grandperspectiv.sourceforge.net/) compatible scan XML files
- Works with XML produced by [gpscan](https://github.com/kojix2/gpscan)
- License: GPL (see [COPYING.txt](COPYING.txt))

The viewer accepts plain XML and gzip-compressed scan files. For UTF-8 files
with an XML 1.1 declaration (as emitted by gpscan), the contents must also be
valid XML 1.0.

## View a Linux scan on Windows

On 64-bit Windows, download `gpscan_viewer-windows-setup.exe` from [Releases](https://github.com/kojix2/gpscan_viewer/releases),
run it, then open **GPScan Viewer** from the Start menu. For a portable copy,
extract the entire `gpscan_viewer-windows.zip` and run `bin\gpscan_viewer.exe`.
Both packages are also available as artifacts from a successful [Build run](https://github.com/kojix2/gpscan_viewer/actions/workflows/build.yml).

Drop a `.gpscan` or `.xml` file onto the window, use **File → Open**, or pass
the scan file as an argument to the executable. The treemap shows the original
Linux paths, and file actions for those paths are disabled on Windows.

## Dependencies

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install -y cmake g++ qt6-base-dev zlib1g-dev
```

### Fedora

```bash
sudo dnf install -y cmake gcc-c++ qt6-qtbase-devel zlib-devel
```

### openSUSE

```bash
sudo zypper install -y cmake gcc-c++ qt6-base-devel zlib-devel
```

### macOS

First, get [GrandPerspective](https://grandperspectiv.sourceforge.net/). That's enough.
If you're still curious about this viewer, install build dependencies via Homebrew:

```bash
brew install cmake qt@6 zlib
```

### Windows (build from source)

Install Visual Studio 2022 with **Desktop development with C++**, CMake,
Qt 6 for MSVC 2022 64-bit, and vcpkg. In PowerShell, set `$qt` and `$vcpkg`
to your installation directories.

```powershell
$qt = 'C:/Qt/6.8.3/msvc2022_64'
$vcpkg = 'C:/vcpkg'
& "$vcpkg/vcpkg.exe" install zlib:x64-windows-static-md
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DCMAKE_TOOLCHAIN_FILE=$vcpkg/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build --config Release
$env:Path = "$qt/bin;$env:Path"
ctest --test-dir build -C Release --output-on-failure
cmake --install build --prefix "$PWD/build/install" --config Release
.\build\install\bin\gpscan_viewer.exe
```

## Build

```bash
cmake -S . -B build
cmake --build build
```

## Run

```bash
./build/gpscan_viewer
```

On macOS, use `open build/gpscan_viewer.app`.

## Test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

## Package (DEB/RPM)

```bash
cmake -S . -B build
cmake --build build
cpack --config build/CPackConfig.cmake -B build
```

Packages are created under `build/` (e.g., `build/*.deb`, `build/*.rpm`).
Building the DEB needs `dpkg-shlibdeps` (from `dpkg-dev` on Debian/Ubuntu).
The RPM needs `rpmbuild`.

Update metadata in [CMakeLists.txt](CMakeLists.txt):

- `CPACK_PACKAGE_CONTACT`
- `CPACK_DEBIAN_PACKAGE_MAINTAINER`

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

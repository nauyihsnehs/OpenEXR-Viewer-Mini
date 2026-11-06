# OpenEXR Viewer Mini

A Qt desktop viewer for OpenEXR and Radiance RGBE images, source channels,
metadata and HDR values. Derived from
[Alban Fichet's OpenEXR Viewer](https://github.com/afichet/openexr-viewer).

## Start

Open `.exr` or `.hdr` files with **File > Open**, drag and drop, or command-line
paths. In **View > Show > Inspector**, select an item to inspect it; double-click
a layer or channel to open its preview. Hover over the image for source values.

- Wheel: zoom. **0**: fit. **1**: 100%. Drag: pan.
- **Ctrl+wheel**: adjust the current display parameter. Right-click: reset it.
- Double-click the image: switch between workspace and minimal view.
- **C**: crop. **M**: mask. **Ctrl+S**: export.

## Capabilities

| Area | Features |
|---|---|
| Inspect | Scanline/Tiled EXR, Multipart, RGBE, layers, channels, attributes, source samples and NaN/Inf |
| Display | Exposure, five tone curves, seven colormaps, scalar ranges, crop, PNG/EXR masks and transparent-color picking |
| Advanced views | Stored Mipmap/Ripmap levels, stereo, Deep Scanline depth ranges and environment projections |
| Output | Clipboard, PNG/JPEG previews, active/layered source EXR, RGBE HDR, exposure brackets and projection conversion |
| Windows | Floating-point HDR; optional file associations, EXR thumbnails and Explorer preview pane |

Deep Tiled, ZBack volumes, XYZE, full OCIO color management, sequences and stdin
are unsupported. Source EXR export is selective, not an archival copy of every
attribute, tile or resolution level. See the [User Guide](docs/user-guide.md).

## Install or build

When available, download this fork's packages from
[Releases](https://github.com/nauyihsnehs/OpenEXR-Viewer-Mini/releases).
Extract the portable ZIP and run `openexr-viewer.exe` with its DLLs and plugin
folders intact. The NSIS installer installs for the current user. Explorer
integration starts disabled in both formats.

With Git, CMake, Visual Studio C++ x64 tools and Qt installed:

```powershell
.\build_windows.ps1 -Configuration Release -QtPath 'C:/Qt/6.11.1/msvc2022_64' -Portable
```

Use `-Package` for NSIS or add `-WithoutShell` for the viewer alone.
See [Development](docs/development.md) for prerequisites, incremental builds and
Linux/macOS commands.

## Platform status

| Platform | Implementation | Verification |
|---|---|---|
| Windows x64 | Main target; viewer, HDR, optional Shell, ZIP and NSIS | Static review only; build, hardware and package acceptance pending |
| Linux | SDR viewer, native window frame, desktop/MIME metadata | Native build and runtime unverified |
| macOS | SDR viewer, native window frame, bundle and Qt deployment rules | Native build, dependency deployment, signing and notarization unverified |

**Before moving or deleting a portable copy with Explorer integration enabled,
use Undo all and retain its rollback journal until undo succeeds.**
See [Windows integration](docs/user-guide.md#windows-integration).

## Documentation

- [User Guide](docs/user-guide.md): operation, formats, exports and recovery.
- [Development](docs/development.md): build, deployment and maintenance.
- [功能与跨平台评估](docs/release-readiness.md): Chinese feature audit, risks and verification limits.

## License and credits

The viewer is distributed under the [BSD 3-Clause license](LICENSE). Preserve the
original notices when redistributing source or binaries.

- Magma, Inferno, Plasma and Viridis come from the
  [BIDS colormaps](https://bids.github.io/colormap/) by Nathaniel J. Smith,
  Stefan van der Walt and, for Viridis, Eric Firing, under CC0.
- [Turbo](https://gist.github.com/mikhailov-work/ee72ba4191942acecc03fe6da94fc73f)
  by Anton Mikhailov is licensed under Apache-2.0.
- Original icons include work by DinosoftLabs from [Flaticon](https://www.flaticon.com/).
- Qt, OpenEXR, Imath, zlib and the bundled CMake deployment helpers retain their
  own licenses and notices. Shell dependency notices are packaged in `shell-licenses`.

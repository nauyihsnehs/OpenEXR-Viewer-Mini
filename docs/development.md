# Development

[Overview](../README.md) · [User Guide](user-guide.md) · [中文评估](release-readiness.md)

## Prerequisites

Windows x64 is the release target. The configured Qt baseline is 6.11/MSVC x64;
Qt 5 branches remain in source. No build or runtime validation was performed for
this refactor. Use a compiler, Qt kit and dependency architectures that match.

| Dependency | Configuration |
|---|---|
| CMake | Project minimum 3.18; the generator/dependencies can require newer versions |
| C++ | Project requests C++11; imported Qt targets can require a newer standard |
| Qt | Widgets and Concurrent |
| OpenEXR / Imath | New Windows dependency checkouts use v3.0.1 |
| zlib | New checkouts use `f9dd6009be3ed32415edf1e89d1bc38380ecb95d` |
| OpenMP | Optional |
| Windows Shell | MSVC x64, separate static dependencies and `/MT` runtime |
| NSIS | Needed only for the Windows installer |

Versions describe the script, not a support/security certification. Existing
checkouts are reused without pull, reset or revision changes. Release dependencies
are built by the script; Debug needs matching Debug dependencies.

## Windows build

Install Git, CMake, Visual Studio C++ x64 tools and Qt. From the repository:

```powershell
.\build_windows.ps1
.\build_windows.ps1 -Configuration Release -QtPath 'C:/Qt/6.11.1/msvc2022_64' -Portable
.\build_windows.ps1 -Configuration Release -Package
```

Choose one packaging switch. The script acquires missing sources, incrementally
builds dependencies and the viewer, deploys Qt/runtime files, and optionally packages.
External command failures stop the operation. It does not install development tools.

| Option | Meaning |
|---|---|
| `-Configuration` | Default `RelWithDebInfo`; use `Release` for release artifacts |
| `-QtPath` | Qt prefix; defaults to `QT_ROOT_DIR`, then `C:/ProgramData/Qt/6.11.1/msvc2022_64` |
| `-Generator` | Select a compatible installed CMake generator |
| `-WithoutShell` | Skip Shell components, static dependencies and Shell cache checks |
| `-Portable` | Create ZIP in `build` |
| `-Package` | Create per-user NSIS installer in `build`; needs `makensis` on PATH |

The current version is 0.6.1. ZIP output is
`build/openexr-viewer-0.6.1-windows-x64.zip`. Both distributions start with Shell
integration disabled. The installer uses `LocalAppData/Programs`.

| Directory | Contents |
|---|---|
| `dependencies/{zlib,Imath,openexr}` | Ignored source checkouts; preserved when build output is removed |
| `build/depends/shared-build` / `shell-build` | Dependency build trees |
| `build/depends/lib` / `shell` | Shared viewer / static Shell dependency prefixes |
| `build` | Viewer/Shell outputs, deployment, staging and packages |
| `local` | Ignored reference material; not part of source or packages |

Normal script runs do not delete build directories. Existing caches retain their
generator, toolset, VS instance and platform field, including an empty platform.
Conflicts report the affected directory. New builds select the newest installed
stable Visual Studio with C++ x64 tools supported by CMake, or use `-Generator`.
Configuration checks MSVC and 64-bit pointers. Reconfigure related build trees
together when changing toolchains; preserve any output artifacts first.

## Linux and macOS

With matching Qt, Imath and OpenEXR packages installed:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="/path/to/qt;/path/to/dependencies" \
  -DBUILD_WINDOWS_SHELL=OFF
cmake --build build --parallel
cmake --install build --prefix /chosen/install/prefix
```

These are instructions, not verified build results. Both platforms use native
window frames and SDR presentation. Qt 5.15+ uses `QWindow::startSystemMove` for
minimal-view image dragging when supported. Older versions retain position-based
fallback; Wayland may require native title-bar dragging. The compositor controls
placement; exact saved positions and zoom centering are not guaranteed there.

Linux installs desktop, MIME, AppStream and icon files. Its desktop entry accepts
multiple files and declares EXR and Radiance HDR. Distribution integration and
shared-library discovery still require native validation.

macOS packages the icon as a target resource and uses application bundle ID
`io.github.nauyihsnehs.OpenEXRViewerMini`. The Qt deploy tool is required and receives
the actual target bundle path. Install RPATH refers to `Contents/Frameworks`;
that setting does not copy libraries. CPack's Bundle plist is copied from the built
target, including with multi-configuration generators. Check all OpenEXR/Imath/zlib dependencies,
Qt plugins and install-name/RPATH changes on macOS. Choose the deployment target
supported by the actual Qt kit; universal builds, signing and notarization remain
unverified. The Windows script does not provision Linux/macOS.

Build switches: `BUILD_WINDOWS_SHELL` defaults on for Windows; `CMAKE_PREFIX_PATH`
locates dependencies; `CMAKE_BUILD_TYPE` applies to single-configuration generators.
For Visual Studio, use `--config Release` with build/install. Dependency linkage is
selected with `BUILD_SHARED_LIBS` in the dependency builds.

## Shell commands and recovery

The native Shell DLL is isolated from Qt and dynamically linked viewer dependencies.
OpenEXR, Imath, zlib and the MSVC runtime are linked statically; preserve packaged
`shell-licenses`. The manager and DLL must remain beside the viewer.

```powershell
.\openexr-shell-config.exe --status
.\openexr-shell-config.exe --enable thumbnails
.\openexr-shell-config.exe --enable preview
.\openexr-shell-config.exe --enable icons
.\openexr-shell-config.exe --disable all
```

`--enable`/`--disable` accept `icons`, `thumbnails`, `preview` or `all`. `icons`
registers EXR/HDR; it neither launches Settings nor chooses a default application.
`--prepare-uninstall` undoes all recorded changes and checks whether files can be
replaced. `--quiet` suppresses messages for installers. For reliable GUI-process
exit codes in PowerShell, use `Start-Process -Wait -PassThru`.

| Exit code | Meaning |
|---|---|
| 0 | Success |
| 1 | Error |
| 2 | Undo completed, but files/settings remain in use during `--prepare-uninstall` |

Registration is per user and does not write HKLM/UserChoice. Before mutations,
the manager records original values/types/absence in hidden
`.openexr-shell-<SID>.state` files in its directory. Keep the journal until undo
completes. Undo compares current values with this copy's writes and preserves
unrelated changes; only recorded empty keys are removed. Existing EXR-only journals
can be extended with HDR associations. Uninstall must stop when recovery is
incomplete. See [user recovery steps](user-guide.md#windows-integration).

Shell decoding limits: 16 million source pixels, 256 MiB decoder buffers, 16 MiB
headers, 256 Parts, 1024 attributes per Part, 1,048,576 pixels per decoded tile,
2048-pixel output edge; deadlines are two seconds for thumbnails and five for the
pane. These are cooperative checks, not a hard limit on host/OpenEXR memory or a
way to interrupt a blocked stream/decompressor. Workers retain their stream through
COM marshaling, own cancellation/results, and pin the DLL until return.

## Code responsibilities

| Area | Responsibility |
|---|---|
| `src/model` | File snapshots, EXR/RGBE reading, metadata and source lifetime |
| `src/model/framebuffer` | RGB/scalar models, decoding, diagnostics, rendering and asynchronous generations |
| `src/view` | Document transactions, shared FramebufferWidget, preview controls, Inspector and window behavior |
| `src/io` | Captured export sources/options, conversion, conflict planning and atomic output |
| `src/util` | Color math, geometry, masks, projections and lookup data |
| `src/shell/windows` | COM handlers, bounded decoding, registry journal and integration manager |

`FramebufferWidget` takes Color/Scalar kind and binds a `FramebufferModel`.
RGB and scalar models stay separate. The widget owns controls/state, exposes its
model and GraphicsView, and can adopt a fully prepared model without writing saved
controls back into either model during rebinding. Preview information controls live
in PreviewInfo; shared widget behavior lives in WorkspaceWidgets.

Preserve these invariants:

- Workers retain source snapshots and serialize mutable input bindings. Closing
  cancels without a UI-thread wait; generation checks reject stale completions.
- Refresh/level changes prepare all replacements, validate destinations, then
  commit. Failure keeps the old document. Old models survive minimal-view rebinding.
- Crop and mask belong to the document. A successful level commit clears crop;
  refresh/failure retains it. Mask imports commit only valid current candidates.
- Raw samples/statistics remain separate from display conversion and mask opacity.
  Deep source export retains native sample types/order; preview depth is not a raw filter.
- Preview/conversion exports require full-quality captured state. Source exports
  use the committed level. HALF output owns converted HALF samples matching slices.
- QSaveFile disables direct-write fallback. OpenEXR writers are destroyed before
  stream commit. Brackets commit per file and report earlier successes on failure.
- Path planning is not a cross-process reservation. Shell journals remain until
  undo finishes. Retain command/exit-code contracts and the `afichet` /
  `OpenEXR Viewer` settings namespace.

## Verification and release

This change uses static review only: source/diff inspection, include/CMake/resource
references, UI/XML and PowerShell syntax, documentation links, and source metrics.
No configure/build, executable, runtime test, benchmark, registration or installer
was run.

The [Chinese assessment](release-readiness.md#待验证场景) records remaining cases:
state restoration, boundary data, crop/mask/export combinations, cancellation,
HDR hardware, Shell rollback and native packages. Reference images are not shipped.
Validate in the intended environments before claiming a working release. Do not
publish, sign, tag or change the project version as part of this refactor.

# User Guide

[Overview](../README.md) · [Development](development.md) · [中文评估](release-readiness.md)

This manual describes source implementation. Runtime, visual and hardware
acceptance remain pending.

## Open and inspect

1. Choose **File > Open**, drop files, or run `openexr-viewer image.exr lighting.hdr`.
   `.exr` and `.hdr` extensions are case-insensitive; file content selects the reader.
2. Open **View > Show > Inspector**. Select a file, Part, layer or channel for details.
   Double-click a layer/channel or press Enter to open its preview. Double-click
   a group to expand/collapse it. A single preview hides its tab bar.
3. Search layers/channels by name and attributes by name/value. Select an attribute
   to read its complete value; use the copy button, context menu or Ctrl+C to copy.
   Copy the source path beside **Path** or from the filename's context menu.

A Part is an independent image with its own windows, channels and metadata.
Single-part files omit the extra Part level. Eye icons identify the active preview
independently of the inspected selection. Header dimensions always describe the
source. Embedded `preview` attributes show dimensions; the viewer does not open
those bytes as a separate image. Explorer can use embedded previews.

Each file loads in a background tab. Progress appears after one second; errors
appear immediately with copyable details. Closing cancels pending work. **F5**
refreshes; failure retains the last committed source and previews. Successful
refresh preserves preview order, selection and applicable display settings.

Theme, normal window geometry, Inspector/splitter settings and last folder are
saved. Each launch opens a normal window. Preview/export settings are session
state; there are no saved projects, recent-files menu, sequence playback or stdin.
**File > Help** opens the in-app reference and documentation links.

## Controls

| Input | Action |
|---|---|
| Ctrl+O / Ctrl+S / Ctrl+W | Open / export / close file |
| F5 / Esc | Refresh / quit, except during crop or masking |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous file |
| Ctrl+C / Ctrl+Shift+C | Copy preview up to 1024 pixels wide / full size |
| Wheel; + / - | Zoom |
| 0 / 1; zoom percentage button | Fit / 100%; toggle Fit and 100% |
| Left or middle drag | Pan; move the window in minimal view |
| Ctrl+wheel | Adjust exposure, first tone parameter or scalar upper bound |
| Right-click image | Reset current display mode; tone mapping returns to Reinhard; minimal view also returns to 100% |
| Double-click image | Enter / leave minimal view |
| C; Enter / Esc while cropping | Edit crop; apply / cancel |
| M | Open / close Mask controls |
| Esc while masking | Cancel a color pick, otherwise close the controls |

Projection gestures override pan/zoom as described below. Numeric fields accept
scientific notation where appropriate; Enter or leaving the field commits edits.
**View > Theme** selects Light/Dark; **View > Show** controls Inspector and advanced views.

Minimal view keeps the image and compact footer. Wheel zoom scales the image and
window within the available screen. Returning restores the workspace and view.
Linux/macOS retain native window decorations and global menus; window placement can differ,
especially on Wayland. Older Qt builds may require dragging the native title bar.

## Display and source values

| Mode | Operation |
|---|---|
| Exposure | Apply EV to display-linear RGB, then SDR encoding |
| Tone Mapping | Reinhard, ACES, Filmic/Hable, Log or Clamp |
| Scalar Mapping | Map RGB luminance or an original single channel through a range and colormap |
| HDR | Windows floating-point display; see below |

Scalar Mapping offers Grayscale, BBGR, Turbo, Magma, Inferno, Plasma and Viridis.
RGB defaults to Turbo; individual channels, including pure Y, default to Grayscale
with range 0–1 and Auto off. Individual channels disable Exposure, Tone Mapping
and HDR. The color-scale button toggles the legend.

**Auto** follows the finite range; disabling it restores the manual range.
Editing a bound disables Auto. With no finite samples, Auto cannot be enabled;
an already active Auto retains its range. Constant ranges map to the lower end.
Clamp uses finite display-linear RGB, excluding alpha/NaN/Inf; its default upper
bound is `min(1, positive RGB maximum)`. Source Max may differ after color conversion
or Deep composition. With no positive RGB, Clamp controls are disabled.

Readouts retain file coordinates, including negative origins. Subsampled channels
show actual sample coordinates. Statistics count stored samples, including real
alpha, before display conversion; synthesized components do not contribute.

Combined color previews are opaque over black unless masked. Premultiplied RGB
is not multiplied/divided by stored alpha again, preserving zero-alpha emission.
Missing pixels remain transparent. The A channel and source export retain alpha.

Chromaticities convert source RGB to linear Rec.709 without white-point adaptation.
YC/YCA supports direct 1×1 chroma and OpenEXR 2×2 reconstruction; other layouts
remain individually inspectable. ACES is a tone curve, not an ACES/OCIO pipeline.

The native canvas is the Display Window: outside data is cropped, missing pixels
show a checkerboard. The crop indicator explains hidden data. Pixel aspect scales
width; full output is `round(display width × pixel aspect)` by display height.
Checkerboards, crop handles and control icons are never output pixels.

### NaN/Inf

Click the footer indicator, or focus it and press Space, to toggle markers.
Hollow gray means unavailable statistics, solid gray means no anomalies, and red
means anomalies exist. Marker settings are per preview and start off.

NaN is magenta, +Inf cyan and −Inf yellow, in that priority order. Isolated values
use circles; connected areas use outlines. Outlines can enclose normal values;
check the readout. Markers remain visible when zoomed out and appear in copies
and Preview exports. Raw EXR and projection-conversion EXR omit them. Finite
negatives and values above one are not anomalies.

## Crop

Choose **View > Crop** or press **C** in native view. Drag the frame to move it;
drag its edges/corners to resize. Coordinates snap to image pixels, with a 1×1
minimum inside the current Display Window. Enter applies; Esc cancels and restores
the previous view. While editing, the full canvas stays centered, pan/window drag
is blocked, and copy/export, reset and double-click switching are suspended.

All Parts/layers/channels in a file share the rectangle in absolute coordinates.
Different Part windows can leave transparent gaps. **View > Reset Crop** restores
the complete canvas. Projection temporarily ignores the crop. Refresh preserves it;
a successful stored-level change clears it, while failure retains it. Changing file,
preview or view mode cancels unfinished edits. Export effects are listed below.

## Mask

Press **M** or choose **View > Mask**. Settings affect all previews of the current
file. **Done** closes controls and retains the mask; **Clear** removes it.

- **Load Mask** imports PNG or flat EXR in the background. Select Part/channel
  when offered. Failure retains the previous mask. Replacement, closing controls,
  closing the file and refresh cancel pending imports.
- PNG defaults to luminance; R/G/B/A are also available. Samples, including 16-bit
  PNG, are normalized without gamma conversion. EXR uses level 0 and prefers
  Y, A, R, then the first channel. Values clamp to 0–1; NaN/−Inf become 0, +Inf 1.
- Mask and source level-0 Display Windows must have equal width/height ratios
  before pixel-aspect correction. Resolutions may differ; interpolation is bilinear.
  Zero hides, one keeps. **Invert** applies `1 − mask`. Incompatible Parts display
  **Mask not applied** and block masked exports until corrected or disabled.
- **Pick Transparent Color**: click a valid source pixel. RGB compares linear
  Rec.709 before display transforms; scalar channels compare source values.
  **Tolerance** is an inclusive absolute per-component difference, initially 0.
  Deep uses its composite; Anaglyph uses combined linear color; projections pick
  the nearest source sample. File masks do not use tolerance.
- Esc/right-click cancels a pending pick. Picking excludes crop/pan/reset gestures.
  Source/view changes cancel it. New picks/imports reset inversion; Clear resets
  tolerance. RGB and scalar targets are retained separately within the document.

Masks survive refresh and level/view changes. They affect opacity, not source
readouts, stored alpha, statistics or Auto ranges. Crop clips the masked canvas;
projection maps the opacity with the image. See export restrictions below.

## Advanced views

| Feature | Entry and use | Limits |
|---|---|---|
| Stored levels | **View > Show > Resolution**; Mipmap `(L,L)`, Ripmap `(X,Y)`; sliders load on release | Only levels valid across every Part are offered; no generated pyramid |
| Stereo | **View > Show > Stereo**; Default, Left Eye, Right Eye, Anaglyph 3D | Requires an unambiguous compatible pair; disabled choices explain why |
| Deep | **Depth Range**; endpoints included; double-click resets | Base RGBA/Z point samples, Deep Scanline `(0,0)` only |
| Environment | **View > Show > Projection**; LatLong, Cube, Pers-view, Sphere; **Reset View** | Requires a complete supported environment at the selected level |

Level changes prepare all previews before committing. Failure preserves old images.
Auto recomputes; Fit refits; manual zoom keeps scale and relative center. Readouts
refer to the selected level. Layer headers retain original dimensions.

Stereo uses `multiView`/`view` metadata, not Part-name guesses. Anaglyph takes left
red and right green/blue, aligns by file coordinates and reports both eyes' source
samples. New Anaglyphs inherit current color-preview settings and then keep their
own. Single Y eyes are scalar; their Anaglyph treats Y as linear gray. No eye swap,
optimized stereo matrix or frame playback is provided.

Deep composites near-to-far premultiplied point samples, preserving file order
at equal depth. Readouts show Composite or nearest selected Z; empty pixels are
transparent. Nonfinite Z does not compose but remains in statistics/raw data.
Auto uses the composite; source statistics include all stored samples. The shared
native cache is limited to 1 GiB per Part. Raw EXR preserves all samples within
exported pixels regardless of Depth Range. Deep Tiled, ZBack volumes, cross-file
composition and per-pixel sample tables are unsupported.

Environment metadata takes precedence; otherwise complete 2:1 color EXR/HDR with
square pixels is inferred as LatLong. Cube uses the vertical +X/−X/+Y/−Y/+Z/−Z
strip. Channels of recognized environments can also project.

**Yaw** controls horizontal rotation in complete and minimal views. Enter an angle
from −180° to 180° in 0.1° increments, or drag the slider. The default is 0°; positive
yaw turns the viewing direction from +Z toward +X, matching a rightward drag in
Pers-view/Sphere. The angle carries across projection switches and is retained by
the existing preview state within the session. Yaw applies to LatLong, Cube,
Pers-view and Sphere; pitch applies only to Pers-view/Sphere. These controls require
a complete supported environment; ordinary images, Deep and Anaglyph are excluded.

Nonzero yaw uses the projection canvas and temporarily ignores the native crop.
Returning to the source layout with yaw 0° restores native display and its crop.
Masks, source-coordinate readouts and anomaly markers follow the rotated preview.
Pers-view left-drag still rotates and wheel over the image changes horizontal FOV
(10°–150°, default 90°). Sphere left-drag rotates; wheel zooms. Middle-drag
pans/moves the window. LatLong/Cube image dragging keeps its existing pan behavior.
Reset View restores +Z forward/+Y up and 90° FOV without resetting color/zoom.
Slider interaction uses a reduced raster; release requests full quality. Keyboard
adjustments and submitted numeric input request full quality directly. View dragging
also uses a reduced raster; release or 150 ms wheel idle requests full quality.
Copy/preview/conversion export waits for full quality. Converted readouts
are interpolated; source statistics remain independent of orientation.

## Windows HDR

Enable HDR in Windows Display Settings, then select **View > Mode > HDR**.
At 0 EV, linear RGB=1 follows Windows' SDR white level (80 nits if unavailable).
Exposure remains adjustable. Incompatible displays disable HDR with an explanation.
Disabling system HDR or moving to SDR returns to Exposure at the same EV; select
HDR again to resume. GPU failure falls back to SDR. Copy/PNG/JPEG remain SDR at
the selected EV. The viewer never changes the system HDR setting.

## Radiance RGBE

Import supports flat, modern RLE and legacy RLE, either scan axis and all directions.
XYZE is rejected. RGBE has no alpha/pyramid. Valid PRIMARIES control display
conversion; absent/all-zero primaries use linear sRGB. Malformed/singular primaries
are rejected. EXPOSURE/COLORCORR are descriptive, not reapplied. Radiance PIXASPECT
is height/width and is inverted for display. Source EXR export creates one RGB Part.

## Export and copy

Choose **File > Export**. Select target, format and options, then save. Session
choices are remembered. Preview, Exposure Bracket and flat Active Source EXR/HDR
offer Original, 2048w, 1024w, 512w and Custom sizes. Width presets only shrink and
keep the aspect ratio. Custom accepts exact pixel width and height, including
enlargement. Lock aspect ratio is on by default; changing either dimension updates
the other. Unlock it to stretch the image. Relocking keeps the custom width and
restores the source ratio. With aspect locked, switching target/format or receiving
updated source dimensions does the same. The dialog shows base and output
dimensions. Size mode, custom dimensions,
aspect lock and resampling are remembered within the session.

Smooth is the default resampling method: Qt smooth scaling for PNG/JPEG, bilinear
interpolation of floating-point values for EXR/HDR. Nearest neighbor selects source
samples and is useful for depth, IDs and other numeric channels. EXR resizing does
not remove NaN/Inf; positive-weight samples can propagate them with Smooth. Source
EXR/HDR resizing never passes through an 8-bit preview. Brackets resize after the
existing exposure/color conversion, using the same size for every output.
Layered Source and Deep Active Source keep their original size; a Deep Preview can
be resized. Projection retains its separate size controls and projection constraints.

JPEG offers quality and Black/White background. Export uses the committed source;
pending work does not substitute an unfinished image.

| Target | Content | Native crop | Mask |
|---|---|---|---|
| Clipboard / Preview PNG/JPEG | Display canvas, pixel aspect, current projection/depth, enabled markers; HDR becomes SDR | Yes in native view | Yes; JPEG composites background |
| Active Source EXR | Active channels and selected level; source values before display transforms | Yes | Flat sources only |
| Layered Source EXR | Source Parts/channels at selected level; Preserve multipart keeps names/order/windows | No | No |
| Active Source HDR | Display-linear RGB/current Deep composite before exposure/tone mapping; black gaps | Yes | No |
| Exposure Bracket | 3/5/7/9 PNG/JPEG files around a center EV and step | No | No |
| Projection | Independent projection, size and orientation; PNG/JPEG display colors or EXR/HDR linear values | No | No |

Flat EXR is Scanline HALF/FLOAT with None/RLE/ZIP/PIZ/DWAA/DWAB. Use FLOAT+ZIP for
value comparisons; HALF/lossy compression can change values. Tile layout and the
complete pyramid are not preserved. RGBE cannot preserve arbitrary channels,
alpha, negatives or nonfinite values. Anaglyph permits Preview and Layered Source;
select a source eye for Active Source/HDR/brackets.

At Original size, Active EXR uses the crop as Display Window and its source overlap
as Data Window; no source overlap is an error. Crops retain absolute coordinates. Misaligned sampled
channels expand to 1×1; aligned/unmodified source sampling is retained. Partial
environment crops omit `envmap`. Native crop is captured even when exporting from
a projected view. Layered Source keeps full windows.

Resized Active EXR dimensions describe the Display Window or applied crop, without
baking in pixel aspect. The output Display Window starts at (0,0); the Data Window
is scaled relative to that canvas with outward-rounded boundaries. Missing areas
and uncropped data outside the display canvas are retained. All resized channels
use 1×1 sampling, after existing channel selection and masking. Pixel aspect,
chromaticities and view metadata still follow Basic/None; resized outputs omit
`envmap`. Use Projection when converting environment maps. Original keeps existing
coordinates and sampling. Active HDR dimensions describe the crop, or the Data
Window when no crop is applied, with missing pixels black. Preview dimensions
include display pixel aspect; Exposure Bracket dimensions use the source data size.

Masked flat Active EXR multiplies color and alpha, adding same-layer A when needed;
fully hidden colors become zero even for NaN/Inf. Custom non-color channels stay
unchanged. Affected sampled color/alpha expands to 1×1; combined YC becomes
source-gamut RGB(A). Individual RY/BY retains values and receives alpha.
Masked Deep Active EXR is blocked: Clear masking or export Preview.

**RGB/YC** includes RGB/Y/RY/BY/A and skips noncolor Parts; empty selections fail.
**Basic** retains supported chromaticities, pixel aspect, view and environment
metadata; **None** omits optional metadata. Neither archives every source attribute.
Deep retains required structure and uses Deep Scanline/ZIPS. Deep/multiview flattening
is rejected; ordinary flattened Parts need matching geometry/aspect and, with Basic,
chromaticities. Depth Range never filters native Deep exports.

Projection export starts with the committed view orientation and allows independent
Yaw adjustment for every projection. Copy and Preview include the displayed
rotation; Active Source, Layered Source and Exposure Bracket still use source data.
To save a rotated linear environment, choose Projection with EXR or HDR. Projection
does not apply the preview mask or native crop.

Projection export defaults to cube face N, or `max(1, round(LatLong width/4))`:
LatLong 4N×2N, Cube N×6N, perspective/sphere 2N×2N. Perspective size/FOV is independent;
other projections retain aspect constraints. EXR defaults to FLOAT+ZIP, one Part,
origin (0,0), aspect 1, Rec.709 RGB(A) or the scalar's original name/value. Sphere
adds coverage alpha if needed (`coverage.A` for scalar A). Only LatLong/Cube writes
`envmap` in EXR. HDR writes the projected floating-point RGB before exposure/tone
mapping, discards alpha and makes sphere coverage gaps black. Single R/G/B channels
retain their color component; other scalar channels become grayscale RGB, matching
Active Source HDR. Existing RGBE limits on negative/nonfinite values still apply;
HDR carries no `envmap` tag. Export options do not alter the current view.

Existing files offer Overwrite, Auto Rename or Cancel. Single outputs use temporary
files and commit after successful writes. Brackets commit individually; a later
failure lists earlier completed files. Separate processes writing the same path
are not coordinated. Opening a source never modifies it; explicitly overwriting
that path during export does.

## Windows integration

Open **File > Windows integration...** or run `openexr-shell-config.exe` beside the
viewer and Shell DLL. Features start off and apply to the current Windows user:

| Option | Result |
|---|---|
| File icons and Open with registration | Register EXR/HDR; choose defaults in Windows Settings |
| Explorer thumbnails | EXR thumbnails |
| Explorer preview pane | EXR preview; open the pane with Alt+P |

**Set default for EXR / HDR...** registers associations and opens Windows Settings;
confirm each default there. It does not apply thumbnail/preview checkbox changes.
If Settings cannot open, registration remains and the manager reports the failure.
**Apply** enables checked features and undoes unchecked recorded features. Disable
and enable are separate transactions: a later enable failure leaves disabled
features off. **Undo all** reverses recorded integration.

**Keep the executable directory and hidden `.openexr-shell-<SID>.state` journal
until Undo all succeeds. Undo before moving or deleting a portable copy.** The
directory must be writable to enable integration. Conflicting handlers/copies are
not overwritten; undo from the original copy first. Undo restores only values still
matching this copy's writes, preserving subsequent changes by other software.
A moved copy retaining its journal can undo old paths before enabling new ones.

Upgrades/uninstalls call the same manager. Failed rollback or files in use pauses
the operation. Close the viewer, manager and preview windows, then retry; sign out
if Shell hosts retain the DLL. Upgrades turn integration off. Windows owns default
choices and icon/thumbnail caches: select another default in Settings when removing
the viewer; cached images may remain temporarily.

Shell original decoding accepts one flat Scanline/ONE_LEVEL Tiled Part containing
only 1×1 R/G/B and optional A. Thumbnails prefer embedded previews; the pane prefers
supported originals and falls back to embedded previews. Other layouts require an
embedded preview. Output is 0 EV SDR, capped at 2048 pixels on the longest edge;
original decoding is limited to 16 million pixels and a 256 MiB decoder budget.
Cancellation/deadlines end requests, but an active I/O/decompression call is not
forcibly interrupted. HDR files have associations only, not Shell image previews.

If previews are absent, check Explorer options/policies, format limits and whether
Windows blocks the file's origin. The manager does not change those policies or
remove origin marks. Use **Refresh** for status. See
[Shell commands and recovery](development.md#shell-commands-and-recovery) for CLI use.

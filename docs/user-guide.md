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

Numeric controls in the viewer and Export normally show a borderless value with
up/down arrows. Clicking or holding an arrow steps the value without entering
edit mode. Click the number, focus it with Tab, or start typing to edit; the
numeric part is selected, a border appears, and the arrows disappear. Enter or
leaving the field commits and returns to browse mode. Enter keeps keyboard focus
on the value and does not activate Export. Existing live updates and Esc
shortcuts are unchanged.

Browse width fits the displayed text, including signs, decimals and units, with
left-aligned text and a common height. Editing keeps that outer size and gives
the arrow space to the text. Long input scrolls horizontally without reducing
precision. Scientific toolbar values expand from a short readout to full
precision only in edit mode. After committing, the control fits its final
readout again. Font and display-scale changes remeasure the text; while editing,
they use the readout from before the edit instead of the full-precision input.
Narrow preview toolbars keep their existing horizontal scrolling.

**View > Theme** selects Light/Dark; **View > Show** controls Inspector and advanced views.

UI text follows the system font and display scaling, including color-scale
labels. Section headings, the welcome title and monospaced metadata retain their
distinct roles. Secondary descriptions use opaque theme colors; disabled
controls remain visually separate. Title-bar, toolbar and footer icons are drawn
as vectors at the requested display resolution, with thin straight strokes
aligned to the device pixel grid. Spin arrows and dropdown arrows use geometry
designed for their respective sizes. Theme and screen changes redraw the UI;
image zoom does not scale its text or icons. Curves, diagonals and text retain
normal antialiasing, so their appearance can differ between display scale factors.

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
and Current View PNG/JPEG exports. EXR/HDR exports omit them. Finite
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

**Horizontal Flip**, between Reset and Yaw, mirrors the original environment
across its fixed left/right axis before applying the current view. It starts off;
click again to undo. Yaw, pitch and FOV values do not change, but with nonzero yaw
the center content can change. With flip on, positive yaw looks toward the original
source's −X instead of +X; mouse dragging keeps its existing direction. The setting
is shared by complete/minimal views and retained with the session's preview state
across projection switches and refresh. Cube faces are reprojected into a valid
layout; this does not simply reverse each row of the cube strip or alter channel
values. Ordinary images, Deep, Anaglyph and incomplete environments cannot flip.

Nonzero yaw or an enabled flip uses the projection canvas and temporarily ignores
the native crop. Returning to the source layout with yaw 0° and flip off restores
native display and its crop. Masks, source-coordinate readouts and anomaly markers
follow the rotated/flipped preview.
Pers-view left-drag still rotates and wheel over the image changes horizontal FOV
(10°–150°, default 90°). Sphere left-drag rotates; wheel zooms. Middle-drag
pans/moves the window. LatLong/Cube image dragging keeps its existing pan behavior.
Reset View restores +Z forward/+Y up and 90° FOV, and turns flip off, without
resetting color/zoom.
Slider interaction uses a reduced raster; release requests full quality. Keyboard
adjustments, submitted numeric input and flip changes request full quality
directly. View dragging also uses a reduced raster; release or 150 ms wheel idle
requests full quality.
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

Choose **File > Export** and select **Content → Processing → Format**. Content
and Format use segmented buttons; Processing uses mutually exclusive radio buttons:

| Content | Processing | Formats |
|---|---|---|
| **Current View** | — | PNG, JPEG, EXR, HDR |
| **Active Layer** | **None** | EXR, HDR |
| **Active Layer** | **Projection** | PNG, JPEG, EXR, HDR |
| **Active Layer** | **Exposure Bracket** | PNG, JPEG |
| **All Layers** | — | EXR |

Current View saves the committed canvas, including rotation and horizontal flip.
PNG/JPEG include display effects; EXR/HDR save floating-point values with the active
EV, without tone mapping, false color or anomaly markers. Active Layer means the
selected source layer or channel group, before
display transforms; its processing starts from source data. All Layers means all
source layers and Parts at the selected resolution level. Projection and Exposure
Bracket are separate processing choices and cannot be combined.

The export dialog has no dropdowns. Content, format, size presets, projection type
and bracket count use segmented buttons; only formats supported by the selected
content/processing combination are shown. Processing, interpolation, JPEG
background and EXR options use radio buttons. Compression offers two rows of three
choices. **Lock aspect ratio**, **Preserve basic metadata** and numeric processing
options are checkboxes. The
metadata checkbox selects Basic when checked and None when unchecked.

The common controls contain processing parameters, dimensions, JPEG quality and
background, and the destination path. Expand **Advanced** for resampling, EXR
compression/pixel type, channel scope, metadata, multipart and numeric processing options. Only relevant
controls are shown. Current View EXR has compression, Float/Half and numeric processing;
source channel scope, source metadata and multipart controls are hidden. Segmented
choices stay in one full-width row; radio choices
wrap when space is limited. Tab moves between groups and fields, arrow keys move
between enabled choices, and Space selects the focused choice. Enter on a choice
selects it without triggering Export. Clicking the selected choice keeps it selected.

The summary reports dimensions, file count, value encoding and whether crop and
mask are applied; Current View EXR/HDR also reports the effective EV. Hover for
ignored crop/mask details and bracket filenames. Each
Part retains its own dimensions for All Layers. Parameters scroll while the summary,
status and Export/Cancel buttons remain visible.

Unavailable content/processing choices are disabled with an explanation. A selected
choice is retained while waiting for a full-quality preview or when the source
becomes unavailable; Export stays disabled until that choice is valid.

The initial choice is Current View with PNG and Original size. Each content/processing
combination remembers its own format and encoding parameters for the session. Direct
Active Layer and All Layers initially use EXR; Projection and Exposure Bracket use
PNG. Current View's initial EXR settings are Smooth, PIZ, Half, with all three numeric
processing options enabled. These are initial preferences, not forced settings;
manual changes remain remembered for the session. Current View HDR uses the same
remembered repair preference; PNG/JPEG ignore numeric processing.
Brackets initially contain 5 images, 2 EV apart, centered on 0 EV. Projection
orientation starts from the committed view each time the dialog opens. Switching
processing within the dialog retains edited projection parameters, and preview
completion does not overwrite edits. Projection dimensions are remembered separately;
a changed initial projection layout uses its default dimensions. Advanced starts
collapsed and remembers its expanded state for the session. No export settings are
written to disk.

Current View, Exposure Bracket and flat Active Layer exports offer Original, 2048w,
1024w, 512w and Custom sizes. Width presets only shrink and keep the aspect ratio.
Custom accepts exact pixel width and height, including enlargement. Lock aspect
ratio is on by default; changing either dimension updates the other. Unlock it to
stretch the image. Relocking keeps the custom width and restores the source ratio.
With aspect locked, switching content/processing/format or receiving updated source
dimensions does the same. The dialog shows base and output dimensions. Ordinary
exports share the session's size mode, custom dimensions and aspect lock.

Smooth is the default resampling method: Qt smooth scaling for PNG/JPEG, bilinear
interpolation of floating-point values for EXR/HDR. Nearest neighbor selects source
samples and is useful for depth, IDs and other numeric channels. Resizing itself does
not remove NaN/Inf; positive-weight samples can propagate them with Smooth. Optional
numeric repair runs on the resulting output samples, after resizing or projection. Source
EXR/HDR resizing never passes through an 8-bit preview. Brackets resize after the
existing exposure/color conversion, using the same size for every output.
All Layers and Deep Active Layer keep their original size; a Deep Current View can
be resized. Projection retains its separate size controls and projection constraints.

JPEG offers quality and Black/White background. Export uses the committed source;
pending work does not substitute an unfinished image.

| Content / processing | Output | Native crop | Mask |
|---|---|---|---|
| Clipboard / Current View PNG/JPEG | Display canvas, pixel aspect, current projection/depth, enabled markers; HDR becomes SDR | Yes in native view | Yes; JPEG composites background |
| Current View EXR/HDR | Float canvas with current projection/flip/depth and active EV; no display mapping or markers | Yes in native view | Yes; EXR coverage alpha, HDR black background |
| Active Layer / None / EXR | Active channels and selected level; source values before display transforms | Yes | Flat sources only |
| All Layers / EXR | Source Parts/channels at selected level; Preserve multipart keeps names/order/windows | No | No |
| Active Layer / None / HDR | Display-linear RGB/current Deep composite before exposure/tone mapping; black gaps | Yes | No |
| Active Layer / Exposure Bracket | 3/5/7/9 PNG/JPEG files around a center EV and step | No | No |
| Active Layer / Projection | Independent projection, size and orientation; PNG/JPEG display colors or EXR/HDR linear values | No | No |

Flat EXR is Scanline HALF/FLOAT with None/RLE/ZIP/PIZ/DWAA/DWAB. Use FLOAT+ZIP for
value comparisons; HALF/lossy compression can change values. Tile layout and the
complete pyramid are not preserved. RGBE cannot preserve arbitrary channels,
alpha, negatives or nonfinite values. Anaglyph permits Current View and All Layers;
select a source eye for Active Layer or brackets. Current View supports all four
formats for Anaglyph, taking left-eye R and right-eye G/B in linear exports, with
missing eye components black.

**Current View EXR/HDR** reads the committed floating-point frame, never the 8-bit
preview. Exposure and HDR modes multiply linear RGB by `2^EV` (for example, +1 EV
doubles values). Tone Mapping, false color and individual scalar channels use 0 EV,
even if an older EV is remembered. No sRGB encoding, tone curve, range normalization,
marker overlay or display brightness is baked in. Deep uses the current depth-range
composite and writes a flat image, not Deep samples. Pending or failed rendering
cannot replace the captured full-quality frame.

RGB/YC groups export linear Rec.709 RGB. Current View keeps the preview's existing
black-backed RGB, without multiplying/dividing stored source alpha again. EXR
multiplies RGB by the mask and adds coverage alpha for masks or gaps. Scalar EXR
keeps the selected channel name and values; its mask is expressed by coverage alpha,
with completely hidden pixels zero. A selected channel named `A` uses `coverage.A`
for the additional coverage channel. HDR maps single R/G/B to that RGB component
and other scalars to grayscale, multiplies by opacity and writes transparent areas
as black. Missing canvas pixels and sphere exteriors stay zero.

Current View dimensions include display pixel aspect, the native crop when active,
and any custom resize. They describe the full canvas, independent of viewport zoom
or pan. EXR writes one Part with matching Data/Display Windows starting at (0,0),
pixel aspect 1 and 1×1 channel sampling. Color output includes Rec.709 chromaticities;
source window coordinates, multiview and `envmap` tags are not copied. Interpolation
is also available at Original size, since pixel-aspect correction can resample.
EV, opacity and geometry are applied before optional numeric processing. Finite
overflow is limited to the FLOAT range; source NaN/Inf follows the selected repair
and output-format rules. Neither the source nor the displayed preview is modified.

**Numeric processing** in Advanced offers three independent options. Current View
initially enables all three for EXR; other content/processing combinations start off:

- **Clamp to HALF range (±65504)** appears for flat EXR with Half selected. It limits
  finite values in every output HALF channel, including alpha and numeric channels.
  Small-value rounding/underflow stays unchanged; this option does not repair NaN/Inf.
- **Clamp negative colors to zero** appears for flat EXR and affects finite negative
  color values only. NaN and either sign of infinity remain unchanged unless repaired.
- **Repair NaN/Inf colors (3×3)** replaces each nonfinite color sample with the mean
  of its finite neighbors, excluding the center. No finite neighbors means zero.
  Only the original, unrepaired samples contribute, so results do not depend on
  traversal order. Boundaries use available neighbors without wrapping environment seams.

EXR color processing recognizes R/G/B/Y/RY/BY, including layer prefixes. Alpha,
depth and complete same-prefix XYZ vector groups are excluded; the full original
Part channel list is used even when only Y is selected. The neighborhood is the
final output channel's sample grid, including its retained subsampling. Channels
and Parts are processed independently. Missing areas and sphere coverage gaps stay black.

Processing order is existing crop/mask/resize/projection, then nonfinite repair,
negative clamping, HALF range clamping and encoding. Smooth interpolation can
enlarge invalid regions before repair. These options affect export buffers only,
not the source or preview. With all options off, existing export behavior is retained.

HDR offers repair on the final linear RGB channels, including a Deep composite.
Its encoder always maps negative values to zero; nonfinite values also become zero
when repair is off. HALF and optional negative clamping are not HDR controls.
Native Deep EXR samples and types are never processed. In mixed multipart exports,
pixel type, compression and numeric processing apply only to flat Parts; Deep keeps
its existing native encoding. Settings are remembered per content/processing
combination for the session, including choices temporarily hidden by another format
or pixel type. PNG/JPEG and Exposure Bracket do not use these options.

At Original size, Active EXR uses the crop as Display Window and its source overlap
as Data Window; no source overlap is an error. Crops retain absolute coordinates. Misaligned sampled
channels expand to 1×1; aligned/unmodified source sampling is retained. Partial
environment crops omit `envmap`. Native crop is captured even when exporting from
a projected view. All Layers keeps full windows.

Resized Active EXR dimensions describe the Display Window or applied crop, without
baking in pixel aspect. The output Display Window starts at (0,0); the Data Window
is scaled relative to that canvas with outward-rounded boundaries. Missing areas
and uncropped data outside the display canvas are retained. All resized channels
use 1×1 sampling, after existing channel selection and masking. Pixel aspect,
chromaticities and view metadata still follow Basic/None; resized outputs omit
`envmap`. Use Projection when converting environment maps. Original keeps existing
coordinates and sampling. Active HDR dimensions describe the crop, or the Data
Window when no crop is applied, with missing pixels black. Current View dimensions
include display pixel aspect; Exposure Bracket dimensions use the source data size.

Masked flat Active EXR multiplies color and alpha, adding same-layer A when needed;
fully hidden colors become zero even for NaN/Inf. Custom non-color channels stay
unchanged. Affected sampled color/alpha expands to 1×1; combined YC becomes
source-gamut RGB(A). Individual RY/BY retains values and receives alpha.
Masked Deep Active EXR is blocked: Clear masking or export Current View.

**RGB/YC** includes RGB/Y/RY/BY/A and skips noncolor Parts; empty selections fail.
**Basic** retains supported chromaticities, pixel aspect, view and environment
metadata; **None** omits optional metadata. Neither archives every source attribute.
Deep retains required structure and uses Deep Scanline/ZIPS. Deep/multiview flattening
is rejected; ordinary flattened Parts need matching geometry/aspect and, with Basic,
chromaticities. Depth Range never filters native Deep exports.

Projection export starts with the committed view orientation and flip setting on
each opening, and allows independent Yaw and **Horizontal flip** adjustment for
every projection. Changing processing/format or an asynchronous readiness refresh
does not overwrite projection edits made in the dialog. Copy and Current View
include the displayed rotation and flip; direct Active Layer, All Layers and
Exposure Bracket still use source data. Current View EXR/HDR saves the committed
linear canvas with its active EV and mask. Active Layer → Projection instead offers
independent orientation and dimensions before exposure; PNG/JPEG use display
colors. Projection does not apply the preview mask or native crop. Copy, Current
View and Projection export wait for a full-quality committed view, including
after changing flip in the viewer. The export checkbox changes only the exported
projection; it does not modify the viewer.

Projection export defaults to cube face N, or `max(1, round(LatLong width/4))`:
LatLong 4N×2N, Cube N×6N, perspective/sphere 2N×2N. Perspective size/FOV is independent;
other projections retain aspect constraints. EXR defaults to FLOAT+ZIP, one Part,
origin (0,0), aspect 1, Rec.709 RGB(A) or the scalar's original name/value. Sphere
adds coverage alpha if needed (`coverage.A` for scalar A). Only LatLong/Cube writes
`envmap` in EXR. HDR writes the projected floating-point RGB before exposure/tone
mapping, discards alpha and makes sphere coverage gaps black. Single R/G/B channels
retain their color component; other scalar channels become grayscale RGB, matching
Active Layer HDR. Existing RGBE limits on negative/nonfinite values still apply;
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

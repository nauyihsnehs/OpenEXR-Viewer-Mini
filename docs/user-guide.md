# User Guide

[Overview](../README.md) · [Release assessment and sample checks](release-readiness.md)

This guide describes implemented behavior. Visual, hardware and runtime acceptance
are still pending; source review alone does not establish a successful release.

## Open and navigate

Open one or more `.exr`/`.hdr` files with **File > Open**, drag and drop, or
`openexr-viewer.exe image.exr lighting.hdr`. File content determines the reader;
menu/drop filters accept both extensions, including uppercase. Standard input
(`--`) is unsupported. The last folder is remembered; there is no recent-files menu.

Each file gets a tab while its header and pixels load in the background. Progress
appears after one second of continuous work; errors appear immediately in a tab
with copyable details. Percentages refer to the current stage. Closing a tab
cancels its work. Failed refreshes retain the last committed source and image.

Open **View > Show > Inspector** to browse parts, layers, channels and metadata.
Single-click an object (or use the arrow keys) to inspect its details without
changing the image. Double-click a layer/channel or press Enter to open or activate
its preview tab; double-click a part/group to expand or collapse it. A single
preview hides its tab bar. **View > Theme** selects Light or Dark. Window geometry,
Inspector visibility and splitters, theme and last folder are saved. Per-preview
display settings and export choices are preserved within the applicable
document/session, not as a saved project.

Each launch starts in a normal window at the saved normal size and position,
even if the previous session closed maximized or minimized. Opening another image
in the same session keeps the current window state. On Windows, double-clicking
the title bar or clicking the maximize/restore button switches between normal and
maximized windows; the restored window can be resized from its edges and corners.

The Inspector selection identifies the object being inspected. An eye icon at
the right marks the current preview independently; a paired-eye icon marks both
sources of an anaglyph. Monochrome object icons distinguish files, Parts, layers,
groups and channels; hover for the object type, preview status and available action.
Switching preview tabs follows that preview, while background pixel loading does
not replace your inspection selection. Click the filename to inspect the file;
use the copy icon beside **Path** in the file details, or right-click the filename,
to copy the full path. Path copying is disabled for streams.

A Part is an independent image inside an EXR, with its own dimensions, channels,
compression and attributes. For example, left and right eyes can occupy separate
Parts, with layers and channels inside each. Single-part files omit the redundant
Part level, count and ID. Multipart files retain Part names, or **Part N** when
unnamed; Part tooltips explain the term.

The navigation starts fully expanded, including all Parts, groups, layers and
channels. Fold branches as needed. Search by full layer/channel name; matching
ancestors remain visible. Clearing the search and refreshing the file restore
your previous expansion state. Details
include source dimensions/windows, pixel format, channel sampling and view when
applicable. **Image info** / **Part N info** and **Attributes** / **All attributes** /
**Part N attributes** expand on demand. Attributes belong to the source image or
Part and are shared by its layers and channels.
Search attributes by name or value; selecting one reveals its type and complete
value, including multiline text and matrices. Use the copy icon beside the
selected attribute's title to copy the full value. Right-click to copy the name
or full value, or press Ctrl+C in the attribute list. The raw `channels` attribute is
read-only; open channel previews from the navigation instead. Source header
dimensions remain unchanged by preview resolution levels or projections.

| Input | Action |
| --- | --- |
| Ctrl+O / Ctrl+S / Ctrl+W | Open / export / close file |
| F5 / Esc | Refresh / quit |
| Ctrl+Tab / Ctrl+Shift+Tab | Next / previous file tab |
| Ctrl+C / Ctrl+Shift+C | Copy at up to 1024 pixels wide / full-size copy |
| C | Edit the shared crop with the mouse |
| M | Show or close the Mask controls |
| Enter / Esc during Crop | Apply / cancel the crop |
| Wheel; + / - | Zoom |
| 0 / 1; zoom percentage button | Fit / 100%; toggle Fit and 100% |
| Left or middle drag | Pan in the complete workspace; see projection exceptions below |
| Ctrl+wheel | Exposure, first tone parameter or Scalar Mapping upper bound, including single channels |
| Right-click image | Reset current color mode; tone mapping also returns to Reinhard |
| Double-click image | Enter or leave minimal view |

### Minimal view

Minimal view shows the image and a compact footer. Drag moves the window; wheel
scales image and window together, capped to the available screen. Returning to the
workspace restores its window geometry and normal/maximized state, as well as its
view position. Reset also returns minimal view to 100%,
capped to fit. The footer prioritizes pixel values at narrow widths; hover to see
full text. Projection, depth, resolution and anomaly controls remain linked to the
active preview. Small resolution levels reserve footer space without stretching pixels.

## Source data and display

EXR Scanline, single-level Tiled and stored Mipmap/Ripmap data are supported,
including Multipart. Combined RGB/RGBA/YA/YC/YCA use color controls; individual
R/G/B/A/Y/RY/BY and custom channels use the shared Scalar Mapping controls. Pure Y normally
opens as scalar grayscale, with range 0–1 and no exposure or sRGB transform.

Pixel readouts use file coordinates, including negative/nonzero data-window
origins. Source statistics count actual channel samples before display conversion,
including stored alpha, and exclude synthesized components. Subsampled readouts
identify the actual source sample coordinates with `@ (x, y)`.

### Color modes and ranges

- **Exposure** applies EV to linear display colors and encodes an SDR preview.
- **Tone mapping** offers Reinhard, ACES, Filmic/Hable, Log and Clamp. ACES here names
  the available tone curve, not a complete color-management pipeline.
- **Scalar Mapping** maps RGB luminance or original single-channel values through
  a range and colormap. Source identifies the mapped quantity. Single-channel
  framebuffers select this mode automatically and disable Exposure, Tone Mapping
  and HDR; returning to a color framebuffer restores the selected RGB mode.
- **HDR** is the Windows display mode described below.
- Scalar Mapping maps: Grayscale, BBGR, Turbo, Magma, Inferno, Plasma,
  Viridis. Manual ranges accept scientific notation and finite FLOAT extremes;
  Auto follows the full finite range; turning it off restores the previous manual
  range. Editing a bound or dragging the range slider turns Auto off. Without
  finite values, Auto cannot be enabled; an active Auto keeps its last range and
  can still be turned off. Constant ranges map finite values to the lower end.
  Each preview keeps its own range, colormap, Auto state and color-scale visibility.
  RGB defaults to Turbo; single channels default to Grayscale. Both start at 0–1
  with Auto off. Right-click reset restores those defaults and shows the scale.

Clamp Min/Max accept scientific notation and stay between zero and the maximum
finite display-linear RGB component, excluding alpha, NaN and Inf. Its default
white point is the smaller of 1 and that maximum. Deep uses the current composite;
stereo uses a common bound for both eyes. With no positive finite RGB values the
range is zero and its controls are disabled. Source Max in the footer uses stored
channel samples, so color conversion and Deep composition can give a different
maximum from Clamp.

Preview number fields keep their compact width when editing and have up/down
arrows for fine adjustments. Toolbar scientific fields
show six significant digits at rest and full precision while editing. Number
fields do not show hover tooltips. Merely focusing or leaving a field preserves
its stored value. Long values scroll inside the editor. Footer readouts use fixed
columns: RGB values are red, green and blue, and finite values above 1 are bold.
Hover for full precision and source-channel details; narrow windows clip the
readout without wrapping it.

Without masking, combined color data is shown opaque over black. Premultiplied RGB is not multiplied
or divided by alpha again, preserving zero-alpha emission. Missing pixels remain
transparent. Original alpha remains inspectable in the A channel and raw export.

Missing/standard chromaticities use linear Rec.709. Other chromaticities convert
source RGB to linear Rec.709 for display, without white-point adaptation. XYZ
basis coordinates with zero primary y are valid EXR metadata; source channels
keep their original names and values. YC/YCA first reconstruct source RGB, then
convert chromaticities. Standard 2×2 chroma uses OpenEXR reconstruction and
saturation correction; 1×1 chroma converts directly. Other sampling layouts can
be inspected channel by channel but cannot form a combined YC preview.

### Canvas, aspect and transparency

Native previews use the Display Window as their canvas. Data outside it is
cropped from previews; missing areas show a checkerboard and have no readout.
The crop icon indicates data outside the canvas, with directions in its tooltip;
padding alone does not show it. This icon is not part of output pixels.

Pixel aspect scales horizontally. At full output size, height equals display-window
height and width is `round(display width × pixel aspect)`, at least one pixel.
Copy/PNG retain transparent padding. JPEG offers Black (0, default) or White (1)
background, remembered for the application session. The checkerboard is never
exported. Active Source EXR/HDR follows the applied crop; Layered Source EXR retains
the full source windows.

### Crop

**View > Crop** or the toolbar crop button (C) shows the crop frame on the
complete native canvas. Drag inside the rectangle with the left mouse button
to move it; drag a border or one of the eight handles to resize it. Resizing
fixes the opposite edge or corner. Changes immediately update the rectangle
and shaded outside area.
The image stays centered while editing, including in minimal view. Dragging
outside the frame, middle-button dragging and keyboard scrolling cannot pan it
or move the minimal window. The wheel and zoom commands scale around the complete
canvas center. Normal preview navigation returns when editing ends.
The first rectangle covers the full canvas;
an existing crop is restricted to the current canvas for editing. If it has no
intersection, editing starts with the full current canvas.

Coordinates are absolute image pixels, including negative/nonzero origins.
Mouse edits snap to integer pixels and keep the rectangle inside the current
Display Window, with a minimum size of 1×1. Dragging past the opposite edge stops
at that minimum; dragging outside the canvas stops at its boundary.
Shrink a full-canvas rectangle before moving it. Only the displayed frame is
adjusted; dragging outside it does not create another selection.
Enter commits; Esc restores the previous crop and view.
Esc does not quit while editing. Copy/export, right-click color reset and
double-click mode switching pause during editing. The editor border, handles and
shading are never output pixels.

All layers, channels and Parts in the same file share the same pixel rectangle;
each keeps its own pixel aspect. Missing data or areas outside a Part's original
Display Window remain transparent (checkerboard in the viewer). Pixel readouts
keep their original file coordinates. Copies, PNG/JPEG **Preview**, and **Active
Source** EXR/HDR exports follow the crop; full-size copy means the cropped preview
at full output size. **Layered Source**, Exposure Bracket and Projection exports
keep their existing ranges. Reset Crop before Active Source export to save the
complete source. The open source data remains intact.

**View > Reset Crop** restores complete previews. Crop is available only in the
native view; projected views temporarily ignore it, and returning to native
restores it. Color/depth changes and refresh preserve the applied crop. Switching
file, preview or view mode, or starting refresh/level preparation, cancels pending
edits. A successful Mipmap/Ripmap level change clears the applied crop; failure
keeps it. Each file has its own crop, retained only for the current session.

### Masking and transparent colors

Press **M**, choose **View > Mask**, or click the half-filled circle in the
workspace toolbar. A compact row appears below the preview parameters and above
the image (directly above the image in minimal view): **Load Mask**,
**Pick Transparent Color**, **Tolerance**, **Invert**, **Clear**, **Done**.
Changes apply to every preview in the current file and last for this session.
Done (or M) closes the row and keeps the applied effect; Clear removes masking.

**Pick Transparent Color** changes the cursor to a crosshair. Click one source
pixel to make matching values transparent, then return to ordinary
navigation. **Tolerance** defaults to 0 for exact matches; increase it to include
nearby values. This is an absolute difference in the linear RGB or scalar source
units: every RGB component must be within the tolerance, including the boundary.
The field accepts scientific notation; press Enter or leave the field to apply an
edit. It does not affect file masks. There is no palette or manual color entry.
Esc or right-click cancels a pending pick and retains the previous mask. Outside picking,
Esc closes the Mask row. Crop and picking are mutually exclusive; file, preview,
view and refresh changes cancel pending picks. Invalid/nonfinite pixels and areas
without source data cannot be selected. Picking does not pan, move the window,
reset color parameters or double-click into another view.

RGB picks use linear Rec.709 before exposure, tone mapping or colormaps; single
channels use their actual scalar value. Each updates the corresponding shared
RGB/scalar target, retaining the other target (initially black / 0) and tolerance.
Tolerance can be set before picking or adjusted afterwards; Clear resets it to 0.
At zero, matching is exact at source FLOAT precision. Deep picks use the current
composite; Anaglyph picks use the combined linear red/cyan image. Projected picks select the nearest
source pixel. New picks and imported files start without inversion.

**Load Mask** opens the file chooser and reads a PNG or flat EXR in the background.
Part/channel selectors appear only when needed for the loaded or failed candidate.
Replacement, closing the row or file, and refresh cancel pending imports; failures
retain the previous mask. Import tasks belong to the original document and cannot
apply to a different file after navigation.

PNG defaults to Luminance (0.2126 R + 0.7152 G + 0.0722 B); R/G/B/A can also be
selected. Samples are normalized without a gamma or color-space conversion,
including 16-bit PNG. EXR reads level 0, defaults to the first Part and prefers
Y, then A, then R, then the first channel. Select another Part/channel when needed;
Deep mask Parts are unsupported. EXR floats are clamped to 0–1, with NaN/−Inf
treated as 0 and +Inf as 1.

The mask's Display Window must have exactly the same pixel width/height ratio as
the source Part's level-0 Display Window, before cropping, projection or pixel
aspect correction. Different resolutions are resampled bilinearly. Zero hides,
one keeps, and intermediate values give partial opacity. **Invert** uses 1−mask.
Each Part is checked independently: an incompatible Part shows **Mask not applied**,
and Preview / Active Source EXR export is blocked until masking is disabled or a
compatible mask is selected. A failed candidate remains selectable in the row
so another EXR Part can be chosen without replacing the active mask.

Crop clips the masked canvas; level changes resample against the complete native
Display Window. Projected views carry the mask through the same projection sampler.
Settings survive refresh, level changes and complete/minimal view switches. Source
values, stored alpha, statistics, Auto ranges and diagnostic overlays remain
unchanged; the additional mask controls preview opacity independently of stored
source alpha.

Copies and **Preview PNG** retain mask transparency; **Preview JPEG** composites
the selected black/white background. HDR uses the same mask for checkerboard
compositing, while copies remain SDR. **Active Source EXR** multiplies color and
existing alpha by the mask, adding a same-layer A channel when absent. Fully hidden
colors are written as zero, even for NaN/Inf. Custom non-color channel values stay
unchanged. Affected sampled color/alpha channels expand to 1×1; combined YC/YCA
exports become source-gamut RGB(A), retaining chromaticities under Basic metadata.
Individual RY/BY ratio channels retain their source values and receive an alpha channel.

Masked Deep Active Source EXR export is blocked: Clear masking to preserve its
original samples, or save a Preview. Layered Source, Active Source HDR, Exposure
Bracket and Projection Conversion do not apply masking. The Export dialog states
whether the selected target applies the mask. None of these operations edits the
opened source file's pixels.

### NaN/Inf diagnostics

Click the bottom indicator to toggle markers; keyboard focus and Space also work.
Hollow gray means statistics unavailable, solid gray means no anomalies, and a red
exclamation means anomalies exist. Selected background indicates markers enabled.
Markers start off, remain independent per preview, and survive refresh, level
changes, minimal view and color resets. Loading disables the indicator; ordinary
rendering keeps it available. A loaded anomaly-free image still permits toggling.

NaN is magenta, +Inf cyan and -Inf yellow, in that priority order. Isolated samples
use 12-pixel circles; eight-connected regions use outlines, and overlapping screen
markers merge. Outlines can enclose normal values: use readouts for exact samples.
Strokes remain opaque and independent of exposure/alpha. Copies and preview
exports draw them after resizing. Raw EXR and projection-conversion EXR omit them.
Finite negatives and values above one are not anomalies. With markers off, normal
SDR component mapping sends NaN/-Inf to black and +Inf to full brightness;
Scalar Mapping sends NaN to black and infinities to the range ends.

## Stored resolution levels

**View > Show > Resolution** selects a stored `(X,Y)` pair for the file.
Mipmap uses `(L,L)`; Ripmap has X then Y submenus. The available set is the
intersection of actual valid pairs across parts. Scanline/ONE_LEVEL restrict it
to `(0,0)`; mixed Mipmap/Ripmap can restrict it to diagonal pairs.

Preview/footer sliders show target dimensions while dragging and load on release.
Only the sliders disable during loading; the menu, copying and exporting refer
to the committed level. Arrow keys and Home/End select levels; slider wheel input
does not zoom. All open source and Anaglyph previews commit together. Failure or
cancellation retains the old level and complete images; controls, views, focus and
toolbar scroll survive successful switches. Single-level files hide the sliders.

Each file starts at `(0,0)`. Refresh and minimal-view changes preserve selection,
manual parameters and anomaly settings. Auto recomputes, Fit refits, and manual
zoom keeps its scale and relative center. Data-window origins follow OpenEXR;
display-window origins stay fixed while width/height shrink with the source
rounding mode. Readouts describe the selected level, not level-zero coordinates.
Ripmap keeps its native shape without compensating for different X/Y reductions.
`wrapmodes`, `ilut` and `xDensity` are descriptive metadata, not extra transforms.

## Multiview and stereo

Singlepart `multiView` preserves the original default-view order; Multipart uses
`view`, not part names. Unassigned channels display **No view**, and mixed-view
groups do not receive a single-eye label. Combined layers never cross part or eye
boundaries. Default prefers that view's color layer.

**View > Show > Stereo** offers Default, Left Eye, Right Eye and
Anaglyph 3D. Choices are per file and session. Eye shortcuts keep the layer tree
and other tabs available. Anaglyph requires one unambiguous pair in the default
color-layer family, equal display windows and equal pixel aspect; disabled items
explain incompatibility. Manually opening a source layer leaves shortcut mode.

Anaglyph uses left red and right green/blue after applying the same display
parameters to both eyes. Newly created composites inherit the current preview's
settings, then retain independent settings. Data windows align by file coordinates;
a missing eye contributes zero, and two missing eyes give transparency. Readouts
show both eyes' original samples; statistics include both sources. Pure Y eyes
use scalar controls independently, while their Anaglyph treats Y as linear gray,
so default brightness can differ. There is no eye swap or optimized stereo matrix.

Copies and PNG/JPEG capture Anaglyph. Active Source, HDR and brackets require a
source eye instead. Layered Source remains available for the source document.
Refresh preserves the stereo state; missing pairs or failed loads retain the old
committed document. Beachball frames are opened individually, without playback.

## Deep Scanline

Supported previews use base RGBA/Z point samples at `(0,0)`. **Depth Range**
includes its endpoints, initially spanning all finite Z. Double-click resets it;
constant depths disable dragging. RGB, independent RGBA/Z, stereo and minimal
view share the control behavior. Equal-depth samples retain file order while
near-to-far premultiplied Over produces the composite.

Readouts show **Composite** linear colors or the nearest selected Z. Empty pixels
show **No samples** and remain transparent. Auto uses finite composed values;
source statistics include all stored channels/samples before filtering. Nonfinite
Z never contributes to composition or bounds, but remains in raw data, statistics
and Z markers. Other markers follow selected samples. An empty interval can thus
still show invalid-Z markers.

Samples are shared by previews of a part, with a checked 1 GiB native-cache cap
per part. Range changes recompose without rereading; only a coherent latest result
is committed. Refresh clamps a manual interval to new bounds and recomputes a
full-range selection. Color reset does not reset depth. A new Anaglyph inherits
the interval and applies it to both eyes without changing existing eye pages.

Preview, HDR and bracket outputs use the selected composite. Raw EXR retains all
native samples, types and file order within exported pixels using Deep Scanline/ZIPS;
Active Source follows the native crop, while Layered Source keeps full source
windows. Depth Range never filters raw samples. Selected color exports include
required A/Z. Deep Multipart requires the Preserve multipart option.
Deep Tiled, ZBack volumes, cross-file composition and a per-pixel sample table
are unsupported.

## Environment projections

EXR `envmap` metadata takes precedence. Without it, complete 2:1 color EXR/HDR
images with square pixels are inferred as LatLong. Cropped/padded, scalar, Deep
and stereo-derived inputs are not inferred. Channels of a recognized source can
still use projections. New previews show the source layout.

**View > Show > Projection** offers LatLong, Cube, Pers-view and Sphere. Each
samples the original selected source level; switching never loses the hidden
hemisphere or repeatedly resamples a prior preview. Cube is the OpenEXR vertical
+X/-X/+Y/-Y/+Z/-Z strip. Interpolation joins duplicated longitude endpoints/poles
and neighboring cube edges/corners.

- Pers-view: left-drag rotates; wheel inside the displayed canvas adjusts horizontal
  FOV (90° initially, 10°–150°), wheel outside zooms.
- Sphere: an unlit orthographic textured sphere; left-drag rotates and wheel zooms.
  Outside the sphere is transparent and has no readout.
- Middle-drag retains panning/window movement. Ctrl+wheel retains color adjustment.
  Yaw/pitch are shared; **Reset View** restores +Z forward, +Y up and
  90° FOV, leaving color and zoom alone. Refresh/minimal view retain orientation.
- Native readouts remain source-exact; converted readouts say **Interpolated linear**
  and identify source sample coordinates. Statistics and Auto cover the entire
  selected source level, independent of orientation.

During interaction, a temporary raster is capped at 512 pixels on its longest
edge while retaining the logical canvas. Release requests full quality; FOV wheel
input restores it after 150 ms idle. Copy and preview/conversion saving wait for
full quality. Raw export remains available. Incomplete cube-tail levels allow
native viewing/raw export only, with an explanation. Already rendered perspective
or sphere images cannot reconstruct an environment.

## Windows HDR

Enable HDR in Windows Display Settings, then choose **View > Mode > HDR**. Exposure
remains available. At 0 EV, linear RGB=1 follows Windows' SDR content white level;
if querying it fails, the baseline is 80 nits. Finite highlights above one and
negative components remain in the float pipeline. Scalar layers keep colormaps.

The HDR menu item and toolbar icon are disabled while Windows HDR is off or the
current display does not support HDR; their tooltip explains why. Turning HDR
off or moving to an SDR display switches the viewer to Exposure at the same EV.
The entry becomes available again when HDR is enabled; select it to resume HDR.
Display availability is checked even outside HDR mode. Moving between displays
and changing system HDR/SDR brightness refreshes presentation. GPU failures
fall back to SDR; select HDR again to retry. Copy and PNG/JPEG use
SDR Exposure at the same EV, independent of the Windows white level. HDR works
in complete and minimal views; actual hardware, device-loss and mixed-DPI checks
remain pending. The viewer does not change the system HDR setting.

## Radiance RGBE

Both `#?RADIANCE` and `#?RGBE` are accepted, including flat, modern channel RLE,
legacy RLE, either scan axis and all directions. Linear RGB has alpha one;
RGB/R/G/B views are available. XYZE reports an error. There is no source alpha or
resolution pyramid. Attributes retain original header fields and resolution.
Valid `PRIMARIES` drive display conversion; absent or all-zero primaries use
linear sRGB. Other malformed or singular primaries are rejected.
`EXPOSURE`/`COLORCORR` are descriptive and are not reapplied. Cumulative Radiance
`PIXASPECT` is height/width and is inverted for display. Source EXR export produces
one RGB part. Explorer integration remains EXR-only.

## Export

**File > Export** captures a completed preview and its parameters; pending renders
must finish before preview/conversion saving becomes available. Refresh or level
preparation does not substitute an uncommitted source. Options are remembered
for the application session. Full size, 2048w, 1024w and 512w are available where
applicable; JPEG quality and preview transparency background are adjustable.

| Target | Content and limits |
| --- | --- |
| Preview (PNG/JPEG) | Display canvas or applied native crop, aspect correction, selected projection/depth and enabled markers; HDR display becomes SDR Exposure at the same EV |
| Active Source (EXR) | Active source channels and selected stored level, restricted to the applied native crop; no crop exports full source windows |
| Layered Source (EXR) | Selected source level across parts/channels; the Preserve multipart option keeps order, names and windows |
| Active Source (HDR) | Display-linear source colors/current Deep composite inside the applied native crop, before exposure and tone mapping; missing pixels are black, and RGBE cannot preserve negative/nonfinite values or arbitrary channels/alpha |
| Exposure Bracket | 3/5/7/9 PNG/JPEG exposures around a center EV, with configurable step, from source-linear colors |
| Projection | Independent output projection, dimensions and camera; PNG/JPEG apply captured display settings, EXR writes linear converted values |

Flat EXR supports HALF/FLOAT and None/RLE/ZIP/PIZ/DWAA/DWAB compression. Use
FLOAT+ZIP for source-value comparisons; HALF and lossy compression can change
values. Flat output uses scanlines and does not preserve tiles or the full pyramid.
Active Source EXR keeps absolute coordinates: its Display Window is the crop and
its Data Window contains the overlapping source pixels. Missing areas remain
transparent. A crop with no source pixels fails explicitly; Preview can export
an empty transparent region. YC/custom subsampling is preserved when the output
data window is aligned; otherwise affected channels use the loader's expanded
source samples at full resolution. Uncropped/Layered Source keeps source sampling.
Partial source crops omit full-environment `envmap` metadata.
The native crop is captured when Export opens, including for source exports from
a projected view. Projection conversion and Exposure Bracket retain their own ranges.
**RGB/YC** includes RGB/Y/RY/BY/A and skips noncolor parts;
an empty selection fails. **Basic** preserves supported chromaticities, pixel
aspect, view and environment metadata; **None** removes optional metadata.
These are selective metadata policies, not an archive of every source attribute.
Deep required structure is always written. Flattening multiview or Deep Multipart
is rejected; ordinary parts must have compatible windows/aspect, and Basic mode
also requires matching chromaticities.

Projection conversion defaults to cube face size N, or `max(1, round(LatLong width/4))`.
Outputs are LatLong 4N×2N, Cube N×6N, perspective/sphere 2N×2N. LatLong/Cube/Sphere
retain their aspect constraints; perspective dimensions and FOV are independent.
Editing save options does not change the view. Conversion EXR defaults to FLOAT+ZIP,
linear Rec.709 RGB/RGBA or the scalar's original name/value, one scanline part,
origin `(0,0)` and pixel aspect one. Sphere adds coverage alpha if needed; scalar
A uses `coverage.A` for the extra mask. LatLong/Cube write target `envmap`;
perspective/sphere omit it. Source layout and values remain available through
Active/Layered Source. HDR/brackets continue to use source layout.

Existing files prompt for Overwrite, Auto Rename or Cancel. Auto Rename fails
clearly if no candidate name is available. Each output is written to a temporary
file and committed only after successful completion; errors retain the original.
An exposure bracket is a series of individual commits: if a later image fails,
the error lists the files already saved. Simultaneous writers to the same output
path are not coordinated across processes.

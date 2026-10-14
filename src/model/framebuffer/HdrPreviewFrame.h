#pragma once

#include "FramebufferData.h"

struct MaskPlane;

// Published together with the SDR preview, after the render generation commits.
// The data is already linear sRGB, including gamut conversion and projection.
struct HdrPreviewFrame {
    std::shared_ptr<const FramebufferData> data;
    std::shared_ptr<const MaskPlane> opacity;
    double exposure = 0.; // EV; the display's white level is applied by the viewport.
};

#pragma once

#include <QImage>
#include <QColor>
#include <QRectF>
#include <QTransform>
#include <QRegion>
#include <model/framebuffer/FramebufferData.h>

class FramebufferModel;
struct MaskPlane;

namespace PreviewImage
{
    // Pixel rectangles are relative to the data-window origin, with exclusive ends.
    struct Geometry {
        Geometry(const QRect& data, const QRect& display, double aspect);
        explicit Geometry(const FramebufferModel& model, bool applyCrop = true);
        QRectF displayPixels;
        QRectF visiblePixels;
        QTransform imageToScene;

        QRectF sceneWindow() const;
        QSize outputSize(int maxWidth = 0) const;
        QTransform imageToOutput(const QSize& size) const;
    };

    struct LinearSnapshot {
        std::shared_ptr<const FramebufferData> data;
        std::shared_ptr<const MaskPlane> opacity;
        std::vector<std::string> names;
        std::vector<std::string> sourceNames; // Original Part list, including unselected XYZ components.
        std::array<int, 3> rgb = {{0, 0, 0}};
        int stride = 0;
        double exposure = 0.; // Only the EV active in the committed preview mode.
    };

    struct Snapshot {
        QImage image;
        LinearSnapshot linear;
        Geometry geometry {QRect(), QRect(), 1.};
        std::vector<FramebufferData::AnomalyRegion> anomalies;
        QRegion coverage;
        bool projected = false;
    };
    Snapshot capture(const FramebufferModel& model);
    QString linearError(const Snapshot& snapshot);
    QImage render(const Snapshot& snapshot, int maxWidth = 0,
                  const QColor& background = Qt::transparent);
    QImage render(const Snapshot& snapshot, const QSize& size,
                  Qt::TransformationMode transformation = Qt::SmoothTransformation,
                  const QColor& background = Qt::transparent);

    // Allocate only the final output size. Null means unavailable or too large.
    QImage render(const FramebufferModel& model, int maxWidth = 0,
                  const QColor& background = Qt::transparent);
}

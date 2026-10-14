#pragma once

#include <model/framebuffer/FramebufferData.h>
#include <QImage>
#include <QSize>
#include <QStringList>

struct MaskPlane {
    QRect window;
    std::vector<float> values;
};

struct MaskFile {
    QString path;
    QStringList parts;
    QStringList channels;
    int part = 0;
    QString channel;
    QSize displaySize;
    QRect displayWindow;
    MaskPlane plane;
};

struct MaskState {
    enum Mode { Off, File, ColorKey };
    Mode mode = Off;
    std::shared_ptr<const MaskFile> file;
    bool inverted = false;
    std::array<float, 3> color = {{0.f, 0.f, 0.f}};
    float scalar = 0.f;
    double tolerance = 0.;
};

namespace Masking {
struct Sample {
    bool valid = false;
    bool scalar = false;
    QPoint position;
    std::array<float, 3> values = {{0.f, 0.f, 0.f}};
};
struct LoadResult {
    LoadResult(std::shared_ptr<const MaskFile> loaded = {}, QString message = {},
               std::shared_ptr<const MaskFile> selection = {})
      : file(loaded), error(message), candidate(selection) {}
    std::shared_ptr<const MaskFile> file;
    QString error;
    std::shared_ptr<const MaskFile> candidate;
};
struct Snapshot {
    MaskState state;
    std::shared_ptr<const MaskPlane> opacity;
    QString error;
};
bool sameAspect(QSize first, QSize second);
Sample sampleKey(const FramebufferData& data, int stride, int x, int y);
QString unavailable(const MaskState& state, QSize referenceSize);
LoadResult load(const QString& path, int part, const QString& channel,
                const Cancellation& cancel);
std::shared_ptr<const Snapshot> evaluate(const MaskState& state, QSize referenceSize,
    const FramebufferData& data, int stride, const Cancellation& cancel);
void apply(QImage& image, const MaskPlane& opacity, const Cancellation& cancel);
}

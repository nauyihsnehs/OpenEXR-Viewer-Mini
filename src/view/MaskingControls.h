#pragma once

#include <QPointer>
#include <QWidget>
#include <memory>

class ImageFileWidget;
class GraphicsView;
class QComboBox;
class QLabel;
class QHideEvent;
class QAction;
class ScientificDoubleSpinBox;
struct MaskFile;

class MaskingControls : public QWidget
{
    Q_OBJECT
public:
    explicit MaskingControls(QWidget* parent = nullptr);
    void setContext(ImageFileWidget* document, GraphicsView* view);
    void cancelPicking();
    void closeControls();
    bool picking() const;

signals:
    void finished();
    void interactionChanged();

protected:
    void hideEvent(QHideEvent* event) override;

private:
    void sync();
    void browse();
    QPointer<ImageFileWidget> m_document;
    QPointer<GraphicsView> m_view;
    QAction* m_load;
    QAction* m_pick;
    ScientificDoubleSpinBox* m_tolerance;
    QAction* m_invert;
    QAction* m_clear;
    QComboBox* m_part;
    QComboBox* m_channel;
    QLabel* m_status;
    std::shared_ptr<const MaskFile> m_displayedFile;
    bool m_pickPending = false;
};

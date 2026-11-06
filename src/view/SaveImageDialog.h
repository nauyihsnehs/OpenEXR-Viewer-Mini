#pragma once

#include <io/ImageSave.h>

#include <QDialog>

class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QLabel;

namespace Ui
{
    class SaveImageDialog;
}

class SaveImageDialog: public QDialog
{
    Q_OBJECT

  public:
    explicit SaveImageDialog(const QString& path, QWidget* parent = nullptr);
    ~SaveImageDialog();

    ImageSave::Options options() const;
    void               setStatus(const QString& message, bool error);
    void setResolutionLevelInfo(ResolutionLevel level, bool multilevel);
    void setDeepSourceInfo(bool activeDeep, bool fileDeep);
    void setHdrDisplayPreview(bool enabled);
    void setMaskInfo(bool active, bool ready, const QString& error);
    void setEnvironmentSource(const EnvironmentProjection::Snapshot& source);
    void setSourceSizes(const ImageSave::Source& source);
    void setSourceState(bool available, bool previewReady, const QString& error = QString(), bool derived = false);

  public slots:
    void reject() override;

  signals:
    void saveRequested();

  private:
    void setupOptions();
    void restoreLastOptions();
    void rememberOptions();
    void updateOptions();
    void updateSaveAvailability();
    void updatePathExtension();
    void requestSave();
    void browse();
    void updateProjectionControls(bool defaults);
    void updateSizeControls(bool heightEdited = false);
    bool canResize() const;
    QSize baseSize() const;
    QSize outputSize() const;

    ImageSave::Target target() const;
    ImageSave::Format format() const;

    Ui::SaveImageDialog* ui;
    bool m_sourceAvailable = false;
    bool m_previewReady = false;
    bool m_derived = false;
    bool m_activeDeep = false;
    bool m_fileDeep = false;
    bool m_hdrDisplayPreview = false;
    bool m_maskActive = false;
    bool m_maskReady = true;
    QString m_maskError;
    QLabel* m_maskNotice = nullptr;
    bool m_readinessStatus = true;
    QString m_previewError;
    QSize m_previewSize;
    QSize m_exrSize;
    QSize m_hdrSize;
    QSize m_bracketSize;
    QSize m_customSize;
    EnvironmentProjection::Snapshot m_environment;
    QWidget* m_projectionPanel = nullptr;
    QComboBox* m_projectionType = nullptr;
    QSpinBox* m_projectionWidth = nullptr;
    QSpinBox* m_projectionHeight = nullptr;
    QDoubleSpinBox* m_yaw = nullptr;
    QDoubleSpinBox* m_pitch = nullptr;
    QDoubleSpinBox* m_fov = nullptr;
};

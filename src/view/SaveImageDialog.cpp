#include "SaveImageDialog.h"
#include "ui_SaveImageDialog.h"
#include "ViewerIcons.h"
#include "WorkspaceWidgets.h"

#include <model/framebuffer/FramebufferModel.h>
#include <QCheckBox>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QRadioButton>
#include <QStyle>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

namespace
{
    // Radio choices wrap naturally; compression uses a fixed three-column grid.
    class ChoiceRadioLayout : public QLayout
    {
      public:
        ChoiceRadioLayout(QWidget* parent, int columns) : QLayout(parent), m_columns(columns)
        { setContentsMargins(0, 0, 0, 0); }
        ~ChoiceRadioLayout() override { while (auto* item = takeAt(0)) delete item; }
        void addItem(QLayoutItem* item) override { m_items.append(item); }
        int count() const override { return m_items.size(); }
        QLayoutItem* itemAt(int index) const override { return m_items.value(index); }
        QLayoutItem* takeAt(int index) override
        { return index >= 0 && index < count() ? m_items.takeAt(index) : nullptr; }
        Qt::Orientations expandingDirections() const override { return Qt::Horizontal; }
        bool hasHeightForWidth() const override { return true; }
        int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), false); }
        QSize minimumSize() const override
        {
            QSize size(0, 0);
            for (auto* item : m_items) size = size.expandedTo(item->sizeHint());
            if (m_columns) size.setWidth(size.width() * m_columns + 12 * (m_columns - 1));
            return size;
        }
        QSize sizeHint() const override
        {
            int width = minimumSize().width();
            if (!m_columns) {
                width = 0;
                for (auto* item : m_items) width += item->sizeHint().width() + 12;
                width = std::max(0, width - 12);
            }
            return QSize(width, heightForWidth(width));
        }
        void setGeometry(const QRect& rect) override
        { QLayout::setGeometry(rect); arrange(rect, true); }
      private:
        int arrange(const QRect& rect, bool apply) const
        {
            int x = 0, y = 0, rowHeight = 0, column = 0;
            const int cell = m_columns ? std::max(1, (rect.width() - 12 * (m_columns - 1)) / m_columns) : 0;
            for (auto* item : m_items) {
                const QSize hint = item->sizeHint();
                const int width = m_columns ? cell : hint.width();
                if (column && (m_columns ? column == m_columns : x + width > rect.width())) {
                    x = 0; y += rowHeight + 6; rowHeight = 0; column = 0;
                }
                if (apply) item->setGeometry(QStyle::visualRect(parentWidget()->layoutDirection(), rect,
                  QRect(rect.x() + x, rect.y() + y, width, hint.height())));
                x += width + 12; rowHeight = std::max(rowHeight, hint.height()); ++column;
            }
            return y + rowHeight;
        }
        QList<QLayoutItem*> m_items;
        int m_columns;
    };
}

// Private to the export dialog; business values are stable, nonnegative group IDs.
class ExportChoiceGroup : public QWidget
{
  public:
    ExportChoiceGroup(QWidget* host, bool segmented, int columns = 0)
      : QWidget(host), m_group(new QButtonGroup(this)), m_segmented(segmented), m_columns(columns)
    {
        auto* hostLayout = new QVBoxLayout(host);
        hostLayout->setContentsMargins(0, 0, 0, 0);
        hostLayout->addWidget(this);
        host->setFocusProxy(this);
        m_group->setExclusive(true);
        if (segmented) {
            auto* row = new QHBoxLayout(this);
            row->setContentsMargins(0, 0, 0, 0); row->setSpacing(0);
            setStyleSheet(QStringLiteral(
              "QToolButton { border: 1px solid palette(mid); border-left-width: 0px; border-radius: 0px;"
              " padding: 5px 6px; background: palette(button); color: palette(button-text); }"
              "QToolButton[segmentEdge=first], QToolButton[segmentEdge=only] { border-left-width: 1px;"
              " border-top-left-radius: 5px; border-bottom-left-radius: 5px; }"
              "QToolButton[segmentEdge=last], QToolButton[segmentEdge=only] {"
              " border-top-right-radius: 5px; border-bottom-right-radius: 5px; }"
              "QToolButton:hover { background: palette(alternate-base); }"
              "QToolButton:checked { background: palette(highlight); color: palette(highlighted-text); }"
              "QToolButton:disabled { color: palette(mid); }"
              "QToolButton:checked:disabled { background: palette(mid); color: palette(button-text); }"
              "QToolButton:focus { border-color: palette(highlight); }"
              "QToolButton:checked:focus { border-color: palette(button-text); }"));
        } else {
            new ChoiceRadioLayout(this, columns);
            // Both indicator states occupy 16 x 16 pixels, including their borders.
            setStyleSheet(QStringLiteral(
              "QRadioButton { background: transparent; spacing: 6px; }"
              "QRadioButton::indicator { width: 14px; height: 14px; border: 1px solid palette(mid);"
              " border-radius: 8px; background: palette(base); }"
              "QRadioButton::indicator:hover { border-color: palette(highlight); }"
              "QRadioButton::indicator:checked { width: 6px; height: 6px; border: 5px solid palette(highlight); }"
              "QRadioButton::indicator:disabled { border-color: palette(mid); }"
              "QRadioButton:focus { color: palette(highlight); }"));
        }
        QSizePolicy policy(QSizePolicy::Preferred, segmented ? QSizePolicy::Fixed : QSizePolicy::Preferred);
        policy.setHeightForWidth(!segmented);
        setSizePolicy(policy);
    }

    void addChoice(const QString& text, int id)
    {
        Q_ASSERT(id >= 0 && !m_group->button(id));
        QAbstractButton* button = m_segmented ? static_cast<QAbstractButton*>(new QToolButton(this))
                                             : static_cast<QAbstractButton*>(new QRadioButton(this));
        if (m_segmented) static_cast<QToolButton*>(button)->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setText(text); button->setCheckable(true);
        button->setAutoExclusive(false);
        button->setObjectName(parentWidget()->objectName() + QStringLiteral("_%1").arg(id));
        button->setAccessibleName(text);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        m_group->addButton(button, id); m_buttons.append(button);
        if (m_segmented) static_cast<QHBoxLayout*>(layout())->addWidget(button, 1);
        else layout()->addWidget(button);
        button->installEventFilter(this);
        button->show();
        connect(button, &QAbstractButton::toggled, this, [this](bool checked) {
            if (!checked) return;
            updateFocus();
            if (changed) changed();
        });
        if (m_group->checkedId() < 0) setValue(id);
        updateSegments(); updateFocus();
    }

    int value() const { return m_group->checkedId(); }
    const QList<QAbstractButton*>& buttons() const { return m_buttons; }
    void setValue(int id)
    {
        auto* button = m_group->button(id);
        if (!button) return;
        const QSignalBlocker groupBlock(m_group), buttonBlock(button);
        button->setChecked(true);
        updateFocus();
    }
    void setAllowedValues(const QList<int>& allowed, int preferred)
    {
        for (auto* button : m_buttons) button->setVisible(allowed.contains(m_group->id(button)));
        if (!allowed.isEmpty()) setValue(allowed.contains(preferred) ? preferred : allowed.front());
        updateSegments(); updateFocus();
        layout()->invalidate(); updateGeometry();
    }
    void setAvailable(int id, const QString& reason)
    {
        auto* button = m_group->button(id);
        if (!button) return;
        button->setEnabled(reason.isEmpty());
        button->setToolTip(reason); button->setAccessibleDescription(reason);
        updateFocus();
    }
    std::function<void()> changed;

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::FontChange) updateSegments();
        auto* button = qobject_cast<QAbstractButton*>(watched);
        if (!button || event->type() != QEvent::KeyPress) return QWidget::eventFilter(watched, event);
        auto* key = static_cast<QKeyEvent*>(event);
        int step = 0;
        switch (key->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter: button->click(); return true;
        case Qt::Key_Left: step = layoutDirection() == Qt::RightToLeft ? 1 : -1; break;
        case Qt::Key_Right: step = layoutDirection() == Qt::RightToLeft ? -1 : 1; break;
        case Qt::Key_Up: step = m_columns ? -m_columns : -1; break;
        case Qt::Key_Down: step = m_columns ? m_columns : 1; break;
        default: return QWidget::eventFilter(watched, event);
        }
        const int count = m_buttons.size();
        int index = m_buttons.indexOf(button);
        for (int i = 0; i < count; ++i) {
            index = (index + step + count) % count;
            auto* next = m_buttons[index];
            if (next->isHidden() || !next->isEnabled()) continue;
            next->setFocus(Qt::OtherFocusReason); next->click(); break;
        }
        return true;
    }
    void changeEvent(QEvent* event) override
    {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) updateSegments();
    }

  private:
    void updateFocus()
    {
        auto* tab = m_group->checkedButton();
        if (!tab || tab->isHidden() || !tab->isEnabledTo(this)) {
            tab = nullptr;
            for (auto* button : m_buttons)
                if (!button->isHidden() && button->isEnabledTo(this)) { tab = button; break; }
        }
        for (auto* button : m_buttons) button->setFocusPolicy(button == tab ? Qt::StrongFocus : Qt::ClickFocus);
        setFocusProxy(tab);
    }
    void updateSegments()
    {
        if (!m_segmented || m_styling) return;
        m_styling = true;
        QList<QAbstractButton*> visible;
        for (auto* button : m_buttons) if (!button->isHidden()) visible.append(button);
        int width = 0;
        for (int i = 0; i < visible.size(); ++i) {
            auto* button = visible[i];
            const QString edge = visible.size() == 1 ? QStringLiteral("only") : i == 0 ? QStringLiteral("first")
              : i == visible.size() - 1 ? QStringLiteral("last") : QStringLiteral("middle");
            if (button->property("segmentEdge").toString() != edge) {
                button->setProperty("segmentEdge", edge);
                button->style()->unpolish(button); button->style()->polish(button);
            }
            width = std::max(width, button->sizeHint().width());
        }
        for (auto* button : visible) button->setMinimumWidth(width);
        m_styling = false;
        updateGeometry();
    }
    QButtonGroup* m_group;
    QList<QAbstractButton*> m_buttons;
    bool m_segmented;
    int m_columns;
    bool m_styling = false;
};

namespace
{
    const int CustomSizeChoice = 1;
    using PresetKey = std::pair<ImageSave::Content, ImageSave::Processing>;
    std::map<PresetKey, ImageSave::Options> s_presets;
    ImageSave::Content s_content = ImageSave::CurrentView;
    ImageSave::Processing s_activeProcessing = ImageSave::NoProcessing;
    int s_sizeMode = 0;
    QSize s_customSize;
    bool s_aspectLocked = true;
    bool s_advanced = false;

    template<class Spin, class Value>
    void setValue(Spin* spin, Value value)
    {
        const QSignalBlocker blocker(spin);
        spin->setValue(value);
    }

    void setChecked(QCheckBox* checkBox, bool checked)
    {
        const QSignalBlocker blocker(checkBox);
        checkBox->setChecked(checked);
    }

    void setStatusTone(QLabel* label, const char* tone)
    {
        const QString status = QString::fromLatin1(tone);
        if (label->property("exportStatus").toString() == status) return;
        label->setProperty("exportStatus", status);
        label->style()->unpolish(label);
        label->style()->polish(label);
        label->update();
    }

    QString formatName(ImageSave::Format format)
    {
        switch (format) {
        case ImageSave::FormatPng: return QStringLiteral("PNG");
        case ImageSave::FormatJpeg: return QStringLiteral("JPEG");
        case ImageSave::FormatExr: return QStringLiteral("EXR");
        case ImageSave::FormatHdr: return QStringLiteral("HDR");
        }
        return {};
    }
}

SaveImageDialog::SaveImageDialog(const QString& path, QWidget* parent)
  : QDialog(parent), ui(new Ui::SaveImageDialog)
{
    ui->setupUi(this);
    setMinimumSize(520, 420);
    ViewerIcons::setupButton(ui->browseButton, ViewerIcons::Open,
      tr("Choose Export Path"), tr("Choose export path"));
    setupOptions();
    setupPresentation();
    ui->pathEdit->setText(path);
    m_presets = s_presets;
    m_content = s_content;
    m_activeProcessing = s_activeProcessing;
    m_processing = m_content == ImageSave::ActiveLayer ? m_activeProcessing : ImageSave::NoProcessing;
    m_customSize = s_customSize;
    m_contentChoices->setValue(m_content);
    m_processingChoices->setValue(m_processing);
    m_sizeChoices->setValue(s_sizeMode < 0 ? CustomSizeChoice : s_sizeMode);
    ui->lockAspectCheckBox->setChecked(s_aspectLocked);
    ui->advancedButton->setChecked(s_advanced);
    restorePreset();
    updateOptions();
    updatePathExtension();

    m_contentChoices->changed = [this] { changeSelection(true); };
    m_processingChoices->changed = [this] { changeSelection(false); };
    m_formatChoices->changed = [this] {
        m_resultStatus = false;
        updateOptions();
        updatePathExtension();
    };
    m_sizeChoices->changed = [this] { m_resultStatus = false; updateSizeControls(); };
    connect(ui->sizeWidth, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int value) {
        m_customSize.setWidth(value); m_resultStatus = false; updateSizeControls();
    });
    connect(ui->sizeHeight, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int value) {
        m_customSize.setHeight(value); m_resultStatus = false; updateSizeControls(true);
    });
    connect(ui->lockAspectCheckBox, &QCheckBox::toggled, this, [this] {
        m_resultStatus = false; updateSizeControls();
    });
    connect(ui->advancedButton, &QToolButton::toggled, this, [this] { updateAdvanced(); });
    const auto changed = [this] { m_resultStatus = false; updateAvailability(); };
    for (auto* choices : {m_resamplingChoices, m_jpegBackgroundChoices, m_compressionChoices,
          m_channelScopeChoices, m_multipartChoices, m_bracketCountChoices})
        choices->changed = changed;
    m_pixelTypeChoices->changed = [this] { m_resultStatus = false; updateOptions(); };
    for (auto* checkBox : {ui->clampHalfCheckBox, ui->clampNegativeCheckBox, ui->repairNonFiniteCheckBox})
        connect(checkBox, &QCheckBox::toggled, this, changed);
    connect(ui->metadataCheckBox, &QCheckBox::toggled, this, changed);
    connect(ui->qualitySpinBox, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, changed);
    for (auto* spin : {ui->bracketStepSpinBox, ui->bracketCenterSpinBox})
        connect(spin, static_cast<void(QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, changed);
    connect(ui->pathEdit, &QLineEdit::textChanged, this, changed);
    connect(ui->browseButton, &QPushButton::clicked, this, &SaveImageDialog::browse);
    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &SaveImageDialog::requestSave);
    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &SaveImageDialog::reject);
}

SaveImageDialog::~SaveImageDialog() { delete ui; }

void SaveImageDialog::setupOptions()
{
    using namespace ImageSave;
    m_contentChoices = new ExportChoiceGroup(ui->contentChoices, true);
    m_processingChoices = new ExportChoiceGroup(ui->processingChoices, false);
    m_formatChoices = new ExportChoiceGroup(ui->formatChoices, true);
    m_sizeChoices = new ExportChoiceGroup(ui->sizeChoices, true);
    m_resamplingChoices = new ExportChoiceGroup(ui->resamplingChoices, false);
    m_jpegBackgroundChoices = new ExportChoiceGroup(ui->jpegBackgroundChoices, false);
    m_compressionChoices = new ExportChoiceGroup(ui->compressionChoices, false, 3);
    m_pixelTypeChoices = new ExportChoiceGroup(ui->pixelTypeChoices, false);
    m_channelScopeChoices = new ExportChoiceGroup(ui->channelScopeChoices, false);
    m_multipartChoices = new ExportChoiceGroup(ui->multipartChoices, false);
    m_bracketCountChoices = new ExportChoiceGroup(ui->bracketCountChoices, true);
    m_contentChoices->addChoice(tr("Current View"), CurrentView);
    m_contentChoices->addChoice(tr("Active Layer"), ActiveLayer);
    m_contentChoices->addChoice(tr("All Layers"), AllLayers);
    m_processingChoices->addChoice(tr("None"), NoProcessing);
    m_processingChoices->addChoice(tr("Projection"), Projection);
    m_processingChoices->addChoice(tr("Exposure Bracket"), ExposureBracket);
    for (auto value : {FormatPng, FormatJpeg, FormatExr, FormatHdr})
        m_formatChoices->addChoice(formatName(value), value);

    m_projectionPanel = new QWidget(ui->processingPanel);
    m_projectionPanel->setObjectName("projectionPanel");
    auto* form = new QFormLayout(m_projectionPanel);
    form->setContentsMargins(0, 0, 0, 0);
    ui->processingLayout->insertWidget(0, m_projectionPanel);
    auto* projectionTypePanel = new QWidget(m_projectionPanel);
    auto* projectionTypeLayout = new QVBoxLayout(projectionTypePanel);
    projectionTypeLayout->setContentsMargins(0, 0, 0, 0);
    projectionTypeLayout->setSpacing(6);
    auto* projectionLabel = new QLabel(tr("Projection:"), projectionTypePanel);
    projectionLabel->setProperty("exportTextRole", "section");
    projectionLabel->setWordWrap(true);
    projectionTypeLayout->addWidget(projectionLabel);
    auto* projectionChoices = new QWidget(projectionTypePanel);
    projectionChoices->setObjectName("projectionTypeChoices");
    m_projectionType = new ExportChoiceGroup(projectionChoices, true);
    for (int i = EnvironmentProjection::LatLong; i <= EnvironmentProjection::Sphere; ++i)
        m_projectionType->addChoice(EnvironmentProjection::name(EnvironmentProjection::Type(i)), i);
    projectionTypeLayout->addWidget(projectionChoices);
    form->addRow(projectionTypePanel);
    m_yaw = new QDoubleSpinBox(m_projectionPanel);
    m_pitch = new QDoubleSpinBox(m_projectionPanel);
    m_fov = new QDoubleSpinBox(m_projectionPanel);
    m_yaw->setObjectName("projectionYaw");
    m_pitch->setObjectName("projectionPitch");
    m_fov->setObjectName("projectionFov");
    m_yaw->setRange(-180., 180.); m_pitch->setRange(-90., 90.);
    m_fov->setRange(10., 150.); m_fov->setValue(90.);
    for (auto* spin : {m_yaw, m_pitch, m_fov}) {
        spin->setDecimals(2); spin->setSuffix(QString::fromUtf8("°")); spin->setKeyboardTracking(false);
    }
    m_yaw->setDecimals(1);
    form->addRow(tr("Yaw:"), m_yaw); form->addRow(tr("Pitch:"), m_pitch); form->addRow(tr("FOV:"), m_fov);
    m_flipHorizontal = new QCheckBox(tr("Horizontal flip"), m_projectionPanel);
    m_flipHorizontal->setObjectName("projectionFlipHorizontal");
    m_flipHorizontal->setToolTip(tr("Mirror the original environment left/right before applying the current view.\n"
      "Yaw, pitch and FOV stay unchanged; the center content can change."));
    m_flipHorizontal->setAccessibleDescription(m_flipHorizontal->toolTip());
    form->addRow(m_flipHorizontal);
    m_yaw->setAccessibleDescription(tr("Yaw: 0° faces +Z; positive angles turn toward source +X, or source -X with Horizontal flip. Applies to every projection."));
    m_pitch->setAccessibleDescription(tr("Pitch: +Y is up."));
    m_fov->setAccessibleDescription(tr("Horizontal field of view"));
    m_projectionWidth = new QSpinBox(ui->projectionSizePanel);
    m_projectionHeight = new QSpinBox(ui->projectionSizePanel);
    m_projectionWidth->setObjectName("projectionWidth"); m_projectionHeight->setObjectName("projectionHeight");
    for (auto* spin : {m_projectionWidth, m_projectionHeight}) {
        spin->setRange(1, 1000000); spin->setSuffix(tr(" px")); spin->setKeyboardTracking(false);
    }
    ui->projectionSizeLayout->addRow(tr("Width:"), m_projectionWidth);
    ui->projectionSizeLayout->addRow(tr("Height:"), m_projectionHeight);
    m_projectionWidth->setAccessibleDescription(tr("Cube: width is the face edge; the strip is six faces high."));
    const auto edited = [this] {
        if (m_updating) return;
        m_projectionEdited = true; m_resultStatus = false;
        updateProjectionControls(false); updateAvailability();
    };
    m_projectionType->changed = [this] {
        if (m_updating) return;
        m_projectionEdited = true; m_resultStatus = false;
        updateProjectionControls(true); updateAvailability();
    };
    for (auto* spin : {m_projectionWidth, m_projectionHeight})
        connect(spin, static_cast<void(QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, edited);
    for (auto* spin : {m_yaw, m_pitch, m_fov})
        connect(spin, static_cast<void(QDoubleSpinBox::*)(double)>(&QDoubleSpinBox::valueChanged), this, edited);
    connect(m_flipHorizontal, &QCheckBox::toggled, this, edited);

    m_sizeChoices->addChoice(tr("Original"), 0);
    for (int width : {2048, 1024, 512}) m_sizeChoices->addChoice(tr("%1w").arg(width), width);
    m_sizeChoices->addChoice(tr("Custom"), CustomSizeChoice);
    m_resamplingChoices->addChoice(tr("Smooth"), Smooth);
    m_resamplingChoices->addChoice(tr("Nearest neighbor"), Nearest);
    m_resamplingChoices->setToolTip(tr("Smooth interpolates values. Nearest neighbor selects existing values for depth, IDs and other numeric channels."));
    ui->qualitySpinBox->setRange(1, 100);
    m_jpegBackgroundChoices->addChoice(tr("Black"), BackgroundBlack);
    m_jpegBackgroundChoices->addChoice(tr("White"), BackgroundWhite);
    for (int count : {3, 5, 7, 9}) m_bracketCountChoices->addChoice(QString::number(count), count);
    ui->bracketStepSpinBox->setRange(0.5, 4.); ui->bracketStepSpinBox->setSingleStep(0.5);
    ui->bracketCenterSpinBox->setRange(-20., 20.); ui->bracketCenterSpinBox->setSingleStep(0.5);
    for (auto* spin : {ui->bracketStepSpinBox, ui->bracketCenterSpinBox}) {
        spin->setDecimals(1); spin->setSuffix(tr(" EV")); spin->setKeyboardTracking(false);
    }
    m_compressionChoices->addChoice(tr("ZIP"), CompressionZip);
    m_compressionChoices->addChoice(tr("None"), CompressionNone);
    m_compressionChoices->addChoice(tr("RLE"), CompressionRle);
    m_compressionChoices->addChoice(tr("PIZ"), CompressionPiz);
    m_compressionChoices->addChoice(tr("DWAA"), CompressionDwaa);
    m_compressionChoices->addChoice(tr("DWAB"), CompressionDwab);
    m_pixelTypeChoices->addChoice(tr("Float"), PixelFloat);
    m_pixelTypeChoices->addChoice(tr("Half"), PixelHalf);
    m_channelScopeChoices->addChoice(tr("All"), ChannelsAll);
    m_channelScopeChoices->addChoice(tr("RGB/YC"), ChannelsRgb);
    m_channelScopeChoices->setToolTip(tr("All exports the active selection or all source channels, according to Content. RGB/YC keeps color channels. Deep includes A and Z."));
    ui->metadataCheckBox->setToolTip(tr("Basic retains supported source metadata, not every source attribute."));
    m_multipartChoices->addChoice(tr("Preserve"), MultipartPreserve);
    m_multipartChoices->addChoice(tr("Flatten"), MultipartFlatten);
    ui->buttonBox->button(QDialogButtonBox::Save)->setText(tr("Export"));

    // Dynamic choices join the focus chain in their visual order, including hidden choices.
    QWidget* previous = nullptr;
    const auto tab = [&previous](QWidget* widget) {
        if (previous) QWidget::setTabOrder(previous, widget);
        previous = widget;
    };
    const auto choices = [&tab](ExportChoiceGroup* group) {
        for (auto* button : group->buttons()) tab(button);
    };
    choices(m_contentChoices); choices(m_processingChoices); choices(m_formatChoices);
    choices(m_projectionType); tab(m_yaw); tab(m_pitch); tab(m_fov);
    choices(m_bracketCountChoices); tab(ui->bracketStepSpinBox); tab(ui->bracketCenterSpinBox);
    choices(m_sizeChoices); tab(ui->sizeWidth); tab(ui->sizeHeight); tab(ui->lockAspectCheckBox);
    tab(m_projectionWidth); tab(m_projectionHeight);
    tab(ui->qualitySpinBox); choices(m_jpegBackgroundChoices);
    tab(ui->pathEdit); tab(ui->browseButton); tab(ui->advancedButton);
    choices(m_resamplingChoices); choices(m_compressionChoices); choices(m_pixelTypeChoices);
    choices(m_channelScopeChoices); tab(ui->metadataCheckBox); choices(m_multipartChoices);
    tab(ui->clampHalfCheckBox); tab(ui->clampNegativeCheckBox); tab(ui->repairNonFiniteCheckBox);
    tab(ui->buttonBox->button(QDialogButtonBox::Save)); tab(ui->buttonBox->button(QDialogButtonBox::Cancel));
}

void SaveImageDialog::setupPresentation()
{
    applySpinBoxPresentation(this);
    for (auto* form : findChildren<QFormLayout*>()) {
        form->setHorizontalSpacing(6);
        form->setVerticalSpacing(8);
        for (int i = 0; i < form->count(); ++i) {
            auto* field = form->itemAt(i)->widget();
            if (qobject_cast<QAbstractSpinBox*>(field))
                form->setAlignment(field, Qt::AlignLeft | Qt::AlignVCenter);
        }
    }
    const auto labels = findChildren<QLabel*>();
    for (auto* label : labels) {
        if (!label->property("exportTextRole").isValid())
            label->setProperty("exportTextRole", "field");
        label->setTextFormat(Qt::PlainText);
    }
    for (auto* label : {ui->contentLabel, ui->processingLabel, ui->formatLabel,
          ui->sizeLabel, ui->pathLabel, ui->compressionLabel, ui->numericProcessingLabel}) {
        label->setProperty("exportTextRole", "section");
        label->setWordWrap(true);
    }
    for (auto* label : {ui->contentInfoLabel, ui->sizeInfoLabel, ui->hdrInfoLabel,
          ui->hdrDisplayNotice, ui->deepInfoLabel, ui->resolutionLevelLabel,
          ui->deepMultipartLabel, ui->mixedProcessingLabel, ui->summaryDetailsLabel}) {
        label->setProperty("exportTextRole", "hint");
        label->setWordWrap(true);
    }
    ui->summaryLabel->setProperty("exportTextRole", "summary");
    ui->statusLabel->setProperty("exportTextRole", "status");
    ui->statusLabel->setProperty("exportStatus", "ready");
    // Choice sizing can polish widgets before their text roles are assigned.
    for (auto* label : labels) {
        label->style()->unpolish(label);
        label->style()->polish(label);
        label->updateGeometry();
    }
}

ImageSave::Options SaveImageDialog::options() const
{
    using namespace ImageSave;
    Options result;
    result.content = m_content; result.processing = m_processing; result.format = format();
    result.path = ui->pathEdit->text().trimmed();
    result.outputSize = outputSize();
    result.resampling = Resampling(m_resamplingChoices->value());
    result.quality = ui->qualitySpinBox->value();
    result.jpegBackground = JpegBackground(m_jpegBackgroundChoices->value());
    result.compression = ExrCompression(m_compressionChoices->value());
    result.pixelType = ExrPixelType(m_pixelTypeChoices->value());
    result.clampHalfRange = m_capabilities.flatExr && result.pixelType == PixelHalf && ui->clampHalfCheckBox->isChecked();
    result.clampNegativeColors = m_capabilities.flatExr && ui->clampNegativeCheckBox->isChecked();
    result.repairNonFiniteColors = m_capabilities.colorProcessing && ui->repairNonFiniteCheckBox->isChecked();
    result.channelScope = ChannelScope(m_channelScopeChoices->value());
    result.metadata = ui->metadataCheckBox->isChecked() ? MetadataBasic : MetadataNone;
    result.multipart = m_capabilities.preserveParts ? MultipartPreserve : MultipartPolicy(m_multipartChoices->value());
    if (m_content == CurrentView) {
        result.channelScope = ChannelsAll;
        result.metadata = MetadataBasic;
        result.multipart = MultipartPreserve;
    }
    result.bracketCount = m_bracketCountChoices->value();
    result.bracketStepEv = ui->bracketStepSpinBox->value();
    result.bracketCenterEv = ui->bracketCenterSpinBox->value();
    result.projection.type = EnvironmentProjection::Type(m_projectionType->value());
    result.projection.yaw = m_yaw->value(); result.projection.pitch = m_pitch->value();
    result.projection.fieldOfView = m_fov->value();
    result.projection.flipHorizontal = m_processing == Projection && m_flipHorizontal->isChecked();
    if (m_processing == Projection) result.projectionSize = QSize(m_projectionWidth->value(), m_projectionHeight->value());
    return result;
}

void SaveImageDialog::rememberPreset()
{
    auto saved = options();
    saved.path.clear();
    saved.multipart = ImageSave::MultipartPolicy(m_multipartChoices->value());
    saved.clampHalfRange = ui->clampHalfCheckBox->isChecked();
    saved.clampNegativeColors = ui->clampNegativeCheckBox->isChecked();
    saved.repairNonFiniteColors = ui->repairNonFiniteCheckBox->isChecked();
    m_presets[{m_content, m_processing}] = saved;
}

void SaveImageDialog::restorePreset()
{
    using namespace ImageSave;
    Options saved;
    saved.format = m_content != CurrentView && m_processing == NoProcessing ? FormatExr : FormatPng;
    if (m_content == CurrentView) {
        saved.resampling = Smooth;
        saved.compression = CompressionPiz;
        saved.pixelType = PixelHalf;
        saved.clampHalfRange = true;
        saved.clampNegativeColors = true;
        saved.repairNonFiniteColors = true;
    }
    const auto found = m_presets.find({m_content, m_processing});
    if (found != m_presets.end()) saved = found->second;
    const auto caps = capabilities(m_source, m_content, m_processing, saved.format);
    QList<int> formats;
    for (auto value : caps.formats) formats.append(value);
    m_formatChoices->setAllowedValues(formats, saved.format);
    m_resamplingChoices->setValue(saved.resampling);
    setValue(ui->qualitySpinBox, saved.quality);
    m_jpegBackgroundChoices->setValue(saved.jpegBackground);
    m_compressionChoices->setValue(saved.compression);
    m_pixelTypeChoices->setValue(saved.pixelType);
    setChecked(ui->clampHalfCheckBox, saved.clampHalfRange);
    setChecked(ui->clampNegativeCheckBox, saved.clampNegativeColors);
    setChecked(ui->repairNonFiniteCheckBox, saved.repairNonFiniteColors);
    m_channelScopeChoices->setValue(saved.channelScope);
    setChecked(ui->metadataCheckBox, saved.metadata == MetadataBasic);
    m_multipartChoices->setValue(saved.multipart);
    m_bracketCountChoices->setValue(saved.bracketCount);
    setValue(ui->bracketStepSpinBox, saved.bracketStepEv);
    setValue(ui->bracketCenterSpinBox, saved.bracketCenterEv);
}

void SaveImageDialog::changeSelection(bool contentChanged)
{
    rememberPreset();
    if (contentChanged) {
        m_content = ImageSave::Content(m_contentChoices->value());
        m_processing = m_content == ImageSave::ActiveLayer ? m_activeProcessing : ImageSave::NoProcessing;
        m_processingChoices->setValue(m_processing);
    } else {
        m_processing = ImageSave::Processing(m_processingChoices->value());
        m_activeProcessing = m_processing;
    }
    m_resultStatus = false;
    restorePreset(); updateOptions(); updatePathExtension();
}

void SaveImageDialog::rememberOptions()
{
    rememberPreset();
    s_presets = m_presets; s_content = m_content; s_activeProcessing = m_activeProcessing;
    s_sizeMode = sizeMode(); s_customSize = m_customSize;
    s_aspectLocked = ui->lockAspectCheckBox->isChecked(); s_advanced = ui->advancedButton->isChecked();
}

void SaveImageDialog::reject() { rememberOptions(); QDialog::reject(); }

void SaveImageDialog::setSource(const ImageSave::Source& source)
{
    m_source = source;
    const auto environment = source.environment;
    if (!m_projectionInitialized && !m_projectionEdited && environment && environment->source
        && EnvironmentProjection::describe(*environment->source).available()) {
        const auto state = EnvironmentProjection::resolve(environment->state, *environment->source);
        m_projectionType->setValue(state.type);
        setValue(m_yaw, std::remainder(state.yaw, 360.)); setValue(m_pitch, state.pitch); setValue(m_fov, state.fieldOfView);
        setChecked(m_flipHorizontal, state.flipHorizontal);
        updateProjectionControls(true);
        const auto preset = m_presets.find({ImageSave::ActiveLayer, ImageSave::Projection});
        if (preset != m_presets.end() && preset->second.projection.type == state.type
            && !preset->second.projectionSize.isEmpty()) {
            setValue(m_projectionWidth, preset->second.projectionSize.width());
            setValue(m_projectionHeight, preset->second.projectionSize.height());
            updateProjectionControls(false);
        }
        m_projectionInitialized = environment->complete && !environment->interactive;
    }
    updateOptions();
}

void SaveImageDialog::updateOptions()
{
    using namespace ImageSave;
    m_updating = true;
    m_capabilities = capabilities(m_source, m_content, m_processing, format());
    for (auto value : {CurrentView, ActiveLayer, AllLayers})
        m_contentChoices->setAvailable(value, capabilities(m_source, value, NoProcessing, format()).unavailableReason);
    for (auto value : {NoProcessing, Projection, ExposureBracket})
        m_processingChoices->setAvailable(value, capabilities(m_source, ActiveLayer, value, format()).unavailableReason);
    const bool conversion = m_processing == Projection;
    const bool bracket = m_processing == ExposureBracket;
    const bool layered = m_content == AllLayers;
    const bool exr = format() == FormatExr;
    const bool jpeg = format() == FormatJpeg;
    const bool deep = exr && m_capabilities.deep && !conversion;
    const bool currentLinear = m_content == CurrentView && (exr || format() == FormatHdr);
    const bool sourceOptions = exr && !conversion && m_content != CurrentView;
    ui->processingSelectionPanel->setVisible(m_content == ActiveLayer);
    ui->contentInfoLabel->setText(m_content == CurrentView
      ? currentLinear
        ? tr("The committed canvas as linear values, including rotation, horizontal flip, crop, mask and active EV. No tone mapping, false color or anomaly markers. Scalar channels keep their values without display mapping or EV.")
        : tr("The current display canvas, including committed rotation, horizontal flip and display effects.")
      : layered ? tr("All source layers and Parts at the selected resolution level, before display transforms.")
      : tr("The selected source layer or channel group. Processing starts from source data, not the displayed image."));
    ui->processingPanel->setVisible(conversion || bracket);
    m_projectionPanel->setVisible(conversion);
    m_projectionPanel->setEnabled(m_capabilities.unavailableReason.isEmpty());
    ui->bracketPanel->setVisible(bracket);
    ui->projectionSizePanel->setVisible(conversion);
    ui->projectionSizePanel->setEnabled(m_capabilities.unavailableReason.isEmpty());
    ui->jpegPanel->setVisible(jpeg);
    ui->jpegBackgroundLabel->setVisible(jpeg && !bracket);
    ui->jpegBackgroundChoices->setVisible(jpeg && !bracket);
    ui->compressionPanel->setVisible(m_capabilities.flatExr);
    ui->pixelTypeLabel->setVisible(m_capabilities.flatExr); ui->pixelTypeChoices->setVisible(m_capabilities.flatExr);
    ui->channelScopeLabel->setVisible(sourceOptions); ui->channelScopeChoices->setVisible(sourceOptions);
    ui->metadataLabel->setVisible(sourceOptions); ui->metadataCheckBox->setVisible(sourceOptions);
    ui->multipartLabel->setVisible(layered);
    ui->multipartChoices->setVisible(layered && !m_capabilities.preserveParts);
    ui->deepMultipartLabel->setVisible(layered && m_capabilities.preserveParts);
    ui->deepInfoLabel->setVisible(deep);
    ui->numericProcessingPanel->setVisible(m_capabilities.colorProcessing);
    ui->clampHalfCheckBox->setVisible(m_capabilities.flatExr && m_pixelTypeChoices->value() == PixelHalf);
    ui->clampNegativeCheckBox->setVisible(m_capabilities.flatExr);
    ui->mixedProcessingLabel->setVisible(deep && m_capabilities.flatExr);
    ui->hdrInfoLabel->setVisible(format() == FormatHdr);
    ui->hdrDisplayNotice->setVisible(m_source.activeModel && bool(m_source.activeModel->hdrPreview())
      && (m_content == CurrentView || conversion) && (format() == FormatPng || jpeg));
    ui->resolutionLevelLabel->setVisible(m_capabilities.multilevel);
    ui->resolutionLevelLabel->setText(tr("Level %1 — selected level only").arg(QString::fromStdString(m_source.resolutionLevel.toString())));
    updateProjectionControls(false);
    m_updating = false;
    updateSizeControls();
}

QSize SaveImageDialog::baseSize() const
{
    ImageSave::Options choice;
    choice.content = m_content; choice.processing = m_processing; choice.format = format();
    choice.projection.type = EnvironmentProjection::Type(m_projectionType->value());
    return ImageSave::baseSize(m_source, choice);
}

QSize SaveImageDialog::outputSize() const
{
    const int mode = sizeMode();
    if (!m_capabilities.resize || mode == 0) return {};
    if (mode < 0) return m_customSize.isEmpty() ? QSize(0, 0) : m_customSize;
    const QSize base = baseSize();
    if (base.isEmpty()) return QSize(0, 0);
    if (base.width() <= mode) return {};
    return QSize(mode, std::max(1, int(std::round(double(base.height()) * mode / base.width()))));
}

void SaveImageDialog::updateSizeControls(bool heightEdited)
{
    const bool supported = m_capabilities.resize;
    const int mode = sizeMode();
    const bool custom = supported && mode < 0;
    const QSize base = baseSize();
    ui->sizePanel->setVisible(m_processing != ImageSave::Projection);
    ui->sizePresetPanel->setVisible(supported);
    ui->sizeWidthLabel->setVisible(custom); ui->sizeWidth->setVisible(custom);
    ui->sizeHeightLabel->setVisible(custom); ui->sizeHeight->setVisible(custom);
    ui->lockAspectCheckBox->setVisible(custom);
    if (custom && !base.isEmpty()) {
        if (m_customSize.isEmpty()) m_customSize = base;
        if (ui->lockAspectCheckBox->isChecked()) {
            const double value = heightEdited
              ? double(m_customSize.height()) * base.width() / base.height()
              : double(m_customSize.width()) * base.height() / base.width();
            const int rounded = int(std::max(1., std::min(double(std::numeric_limits<int>::max()), std::round(value))));
            if (heightEdited) m_customSize.setWidth(rounded);
            else m_customSize.setHeight(rounded);
        }
        setValue(ui->sizeWidth, m_customSize.width()); setValue(ui->sizeHeight, m_customSize.height());
    }
    const QSize requested = outputSize();
    const QSize output = requested == QSize() ? base : requested;
    QString info = base.isEmpty() ? tr("Dimensions unavailable.")
      : tr("Base: %1 × %2 px → Output: %3 × %4 px")
          .arg(base.width()).arg(base.height()).arg(output.width()).arg(output.height());
    if (m_content == ImageSave::AllLayers)
        info = tr("Original size: each source Part keeps its own windows.");
    else if (m_content == ImageSave::ActiveLayer && m_processing == ImageSave::NoProcessing) {
        if (m_capabilities.deep) info += tr("\nDeep sources keep their original size. Choose Current View to resize.");
        else if (format() == ImageSave::FormatExr && requested != QSize())
            info += tr("\nDimensions describe the display canvas or crop; the output canvas starts at (0, 0).");
    }
    ui->sizeInfoLabel->setText(info);
    updateAdvanced(); updateAvailability();
}

void SaveImageDialog::updateAdvanced()
{
    const bool currentLinear = m_content == ImageSave::CurrentView
      && (format() == ImageSave::FormatExr || format() == ImageSave::FormatHdr);
    const bool resampling = m_capabilities.resize && (sizeMode() != 0 || currentLinear);
    const bool available = resampling || format() == ImageSave::FormatExr || m_capabilities.colorProcessing;
    ui->resamplingLabel->setVisible(resampling); ui->resamplingChoices->setVisible(resampling);
    ui->advancedButton->setVisible(available);
    ui->advancedButton->setArrowType(ui->advancedButton->isChecked() ? Qt::DownArrow : Qt::RightArrow);
    ui->advancedPanel->setVisible(available && ui->advancedButton->isChecked());
}

void SaveImageDialog::updateProjectionControls(bool defaults)
{
    using namespace EnvironmentProjection;
    const auto type = Type(m_projectionType->value());
    const QSignalBlocker widthBlock(m_projectionWidth), heightBlock(m_projectionHeight);
    if (defaults && m_source.environment && m_source.environment->source) {
        const QSize size = defaultSize(*m_source.environment->source, type);
        m_projectionWidth->setValue(size.width()); m_projectionHeight->setValue(size.height());
    }
    int width = m_projectionWidth->value();
    if (type == LatLong) {
        width = std::max(2, width - width % 2);
        m_projectionWidth->setValue(width); m_projectionHeight->setValue(width / 2);
    } else if (type == Cube) {
        width = std::min(width, m_projectionHeight->maximum() / 6);
        m_projectionWidth->setValue(width); m_projectionHeight->setValue(width * 6);
    } else if (type == Sphere) m_projectionHeight->setValue(width);
    m_projectionWidth->setSingleStep(type == LatLong ? 2 : 1);
    m_projectionHeight->setEnabled(type == Perspective);
    for (auto* control : {m_yaw, m_pitch, m_fov}) {
        const bool visible = control == m_yaw || (control == m_fov ? type == Perspective : type == Perspective || type == Sphere);
        control->setVisible(visible);
        static_cast<QFormLayout*>(m_projectionPanel->layout())->labelForField(control)->setVisible(visible);
    }
}

void SaveImageDialog::updateSummary()
{
    using namespace ImageSave;
    const auto selected = options();
    const QSize size = m_processing == Projection ? selected.projectionSize
      : selected.outputSize == QSize() ? baseSize() : selected.outputSize;
    QStringList summary;
    summary << (m_content == AllLayers ? tr("Original windows per Part")
      : size.isEmpty() ? tr("Dimensions unavailable") : tr("%1 × %2 px").arg(size.width()).arg(size.height()));
    summary << tr("%1 file(s)").arg(m_processing == ExposureBracket ? selected.bracketCount : 1);
    ui->summaryLabel->setText(summary.join(QStringLiteral(" · ")));
    QStringList details;
    details << (format() == FormatPng || format() == FormatJpeg ? tr("Display colors")
      : format() == FormatExr && m_processing == NoProcessing && m_content != CurrentView
        ? tr("Source values") : tr("Linear values"));
    if (m_content == CurrentView && (format() == FormatExr || format() == FormatHdr)) {
        const auto linear = m_source.preview ? m_source.preview->linear
          : m_source.activeModel ? m_source.activeModel->linearPreviewSnapshot() : PreviewImage::LinearSnapshot();
        if (linear.data) {
            details << tr("EV %1").arg(QString::number(linear.exposure, 'g', 6));
            if (linear.stride == 1) details << tr("Scalar values; no display mapping");
        } else details << tr("EV pending preview");
    }
    bool crop = m_capabilities.crop && !m_source.activeCrop.isEmpty();
    if (m_content == CurrentView && (m_source.preview ? m_source.preview->projected
        : m_source.activeModel && m_source.activeModel->isProjected())) crop = false;
    const bool masking = m_source.mask && m_source.mask->state.mode != MaskState::Off;
    const bool appliedMask = masking && m_capabilities.mask && !(m_content == ActiveLayer && m_capabilities.deep);
    details << (crop ? tr("Crop applied") : tr("No crop"));
    details << (appliedMask ? tr("Mask applied") : tr("No mask"));
    ui->summaryDetailsLabel->setText(details.join(QStringLiteral(" · ")));
    QStringList hints;
    if (masking && !appliedMask) hints << tr("The current mask is not applied to this export.");
    if (!m_source.activeCrop.isEmpty() && !crop) hints << tr("The native crop is not applied to this export.");
    if (m_processing == ExposureBracket) hints << ImageSave::outputPaths(m_source, selected).join("\n");
    ui->summaryLabel->setToolTip(hints.join("\n"));
    ui->summaryDetailsLabel->setToolTip(hints.join("\n"));
}

void SaveImageDialog::updateAvailability()
{
    if (m_updating) return;
    const QString error = ImageSave::validate(m_source, options());
    ui->buttonBox->button(QDialogButtonBox::Save)->setEnabled(error.isEmpty());
    if (!error.isEmpty() || !m_resultStatus) {
        ui->statusLabel->setText(error.isEmpty() ? tr("Ready") : error);
        setStatusTone(ui->statusLabel, error.isEmpty() ? "ready" : "error");
        m_resultStatus = false;
    }
    updateSummary();
}

void SaveImageDialog::setStatus(const QString& message, bool error)
{
    m_resultStatus = true;
    ui->statusLabel->setText(message);
    setStatusTone(ui->statusLabel, error ? "error" : "success");
}

void SaveImageDialog::updatePathExtension()
{
    const QString path = ui->pathEdit->text().trimmed();
    if (path.isEmpty()) return;
    const QFileInfo info(path);
    ui->pathEdit->setText(info.path() + "/" + info.completeBaseName() + "." + ImageSave::extension(format()));
}

void SaveImageDialog::requestSave()
{
    updatePathExtension(); updateAvailability();
    if (!ui->buttonBox->button(QDialogButtonBox::Save)->isEnabled()) return;
    rememberOptions(); emit saveRequested();
}

void SaveImageDialog::browse()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Export"), ui->pathEdit->text().trimmed(), ImageSave::filter(format()));
    if (path.isEmpty()) return;
    ui->pathEdit->setText(path); updatePathExtension();
}

int SaveImageDialog::sizeMode() const
{
    const int selected = m_sizeChoices->value();
    return selected == CustomSizeChoice ? -1 : selected;
}

ImageSave::Format SaveImageDialog::format() const
{
    return ImageSave::Format(m_formatChoices->value());
}

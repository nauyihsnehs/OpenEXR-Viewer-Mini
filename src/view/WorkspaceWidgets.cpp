#include "WorkspaceWidgets.h"
#include <QAbstractItemView>
#include <QList>
#include <QObject>
#include <QSizePolicy>
#include <QVariant>
#include <QWidget>
#include "ViewerIcons.h"

#include <QAction>
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QBoxLayout>
#include <QComboBox>
#include <QEvent>
#include <QFocusEvent>
#include <QFontMetricsF>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPolygonF>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QResizeEvent>
#include <QStyle>
#include <QStyleOptionSpinBox>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVariantAnimation>
#include <QtMath>

namespace {

class SpinBoxPresentation : public QObject
{
  public:
    SpinBoxPresentation(QAbstractSpinBox* spinBox, QLineEdit* editor)
      : QObject(spinBox), m_spinBox(spinBox), m_editor(editor),
        m_displayText(editor->displayText())
    {
        spinBox->setFrame(true);
        spinBox->setButtonSymbols(QAbstractSpinBox::UpDownArrows);
        spinBox->setAlignment(Qt::AlignLeft);
        spinBox->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        spinBox->setProperty("numericEditing", false);
        editor->setFrame(false);
        editor->setTextMargins(0, 0, 0, 0);
        // An embedded editor needs its own stylesheet to override native text
        // insets. A global descendant selector is not sufficient on all styles.
        editor->setStyleSheet(QStringLiteral(
          "QLineEdit { background: transparent; border: none; border-radius: 0;"
          " margin: 0; padding: 0; min-height: 0; }"));
        spinBox->ensurePolished();
        spinBox->installEventFilter(this);
        editor->installEventFilter(this);
        connect(editor, &QLineEdit::textChanged, this, [this] { checkText(); });
        connect(spinBox, &QAbstractSpinBox::editingFinished, this, [this] {
            // Native focus-out handling has already interpreted pending input.
            finishEditing();
        });
        updatePresentation();
        updateSize();
    }

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        switch (event->type()) {
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonDblClick: {
                const auto* mouse = static_cast<QMouseEvent*>(event);
                if (!m_editing && mouse->button() == Qt::LeftButton
                    && !isArrow(watched, mouse->pos()) && beginEditing()) {
                    m_spinBox->setFocus(Qt::MouseFocusReason);
                    // Do not let the entry click replace the numeric selection.
                    return true;
                }
                break;
            }
            case QEvent::FocusIn: {
                const auto reason = static_cast<QFocusEvent*>(event)->reason();
                if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason
                    || reason == Qt::ShortcutFocusReason)
                    beginEditing();
                break;
            }
            case QEvent::ShortcutOverride: {
                const auto* key = static_cast<QKeyEvent*>(event);
                if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                    event->accept();
                    return true;
                }
                break;
            }
            case QEvent::KeyPress: {
                const auto* key = static_cast<QKeyEvent*>(event);
                if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                    if (m_editing) {
                        m_spinBox->interpretText();
                        finishEditing();
                        emit m_spinBox->editingFinished();
                    }
                    // Keep focus in browse mode, including key repeats. Native
                    // Enter handling propagates to a dialog's default button.
                    event->accept();
                    return true;
                }
                if ((!key->text().isEmpty() && key->text().at(0).isPrint())
                    || key->matches(QKeySequence::Paste) || key->matches(QKeySequence::Cut)
                    || key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)
                    || key->matches(QKeySequence::SelectAll)
                    || key->key() == Qt::Key_Backspace || key->key() == Qt::Key_Delete
                    || key->key() == Qt::Key_Left || key->key() == Qt::Key_Right
                    || key->key() == Qt::Key_Home || key->key() == Qt::Key_End)
                    beginEditing();
                break;
            }
            case QEvent::InputMethod:
            case QEvent::ContextMenu:
                beginEditing();
                break;
            case QEvent::FontChange:
            case QEvent::ApplicationFontChange:
            case QEvent::StyleChange:
            case QEvent::LanguageChange:
            case QEvent::LocaleChange:
            case QEvent::ScreenChangeInternal:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            case QEvent::DevicePixelRatioChange:
#endif
            case QEvent::FocusOut:
            case QEvent::Hide:
            case QEvent::EnabledChange:
            case QEvent::Show:
                queueUpdate();
                break;
            case QEvent::Paint:
                // Programmatic refreshes can block the editor's text signals.
                checkText();
                break;
            default:
                break;
        }
        return false;
    }

  private:
    bool isArrow(QObject* watched, const QPoint& position) const
    {
        if (watched != m_spinBox) return false;
        QStyleOptionSpinBox option;
        option.initFrom(m_spinBox);
        option.frame = m_spinBox->hasFrame();
        option.buttonSymbols = m_spinBox->buttonSymbols();
        option.subControls = QStyle::SC_SpinBoxFrame | QStyle::SC_SpinBoxEditField
                             | QStyle::SC_SpinBoxUp | QStyle::SC_SpinBoxDown;
        const auto control = m_spinBox->style()->hitTestComplexControl(
          QStyle::CC_SpinBox, &option, position, m_spinBox);
        return control == QStyle::SC_SpinBoxUp || control == QStyle::SC_SpinBoxDown;
    }

    bool beginEditing()
    {
        if (m_editing || !m_spinBox->isEnabled() || m_spinBox->isReadOnly()) return false;
        m_editing = true;
        updatePresentation();
        m_spinBox->selectAll();
        return true;
    }

    void finishEditing()
    {
        if (!m_editing) return;
        m_editing = false;
        updatePresentation();
        m_editor->deselect();
        m_editor->setCursorPosition(0);
        queueUpdate();
    }

    void updatePresentation()
    {
        // Scientific readouts use this same state, independent of focus gained
        // by stepping. Change it only before editing or after native commit.
        m_spinBox->setProperty("numericEditing", m_editing);
        m_spinBox->setButtonSymbols(m_editing ? QAbstractSpinBox::NoButtons
                                            : QAbstractSpinBox::UpDownArrows);
        m_spinBox->style()->unpolish(m_spinBox);
        m_spinBox->style()->polish(m_spinBox);
        m_spinBox->update();
    }

    void checkText()
    {
        if (!m_editing && m_editor->displayText() != m_displayText)
            queueUpdate();
    }

    void queueUpdate()
    {
        if (m_updatePending) return;
        m_updatePending = true;
        // Let commits, scientific readout changes and font/style events finish.
        // Never change geometry from a paint event.
        QTimer::singleShot(0, this, [this] {
            // Also finish after focus loss/hiding when editingFinished was
            // blocked. Qt has committed by the time this callback runs.
            if ((!m_spinBox->hasFocus() && !m_editor->hasFocus())
                || !m_spinBox->isVisible() || !m_spinBox->isEnabled())
                finishEditing();
            updateSize();
            m_updatePending = false;
        });
    }

    void updateSize()
    {
        // Keep the last fitted readout while editing, even with hidden arrows.
        // Font changes still remeasure that readout, not the expanded edit text.
        if (!m_editing) m_displayText = m_editor->displayText();
        const QFontMetricsF metrics(m_editor->font(), m_editor);
        const int textWidth = qCeil(metrics.horizontalAdvance(m_displayText)) + 1;
        // Qt reserves the 20 px button column separately from CSS padding.
        // Add left padding, the right gap, buttons, borders and text margins
        // once each. Height includes 3 px vertical padding and a 1 px border.
        const QSize size(textWidth + 6 + 4 + 20 + 2 + 4, qMax(28, qCeil(metrics.height()) + 8));
        if (m_spinBox->minimumSize() != size || m_spinBox->maximumSize() != size)
            m_spinBox->setFixedSize(size);
    }

    QAbstractSpinBox* m_spinBox;
    QLineEdit* m_editor;
    QString m_displayText;
    bool m_editing = false;
    bool m_updatePending = false;
};

void initializeSpinBox(QAbstractSpinBox* spinBox)
{
    if (!spinBox || spinBox->property("spinBoxPresentationInstalled").toBool()) return;
    auto* editor = spinBox->findChild<QLineEdit*>();
    if (!editor) return;
    spinBox->setProperty("spinBoxPresentationInstalled", true);
    new SpinBoxPresentation(spinBox, editor);
}

class WelcomeMark : public QWidget
{
  public:
    explicit WelcomeMark(QWidget* parent) : QWidget(parent)
    {
        setFixedSize(64, 64);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.drawRoundedRect(QRectF(8, 10, 48, 44), 6, 6);
        painter.drawEllipse(QPointF(23, 24), 4, 4);
        QPolygonF mountains;
        mountains << QPointF(13, 46) << QPointF(28, 32)
                  << QPointF(36, 39) << QPointF(43, 30) << QPointF(52, 42);
        painter.drawPolyline(mountains);
    }
};

class WelcomePage : public QWidget
{
  public:
    WelcomePage(QAction* openAction, QWidget* parent) : QWidget(parent)
    {
        setObjectName("welcomePage");
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(24, 24, 24, 24);
        layout->addStretch();
        auto* content = new QWidget(this);
        content->setObjectName("welcomeContent");
        auto* items = new QVBoxLayout(content);
        items->setSpacing(16);
        items->addWidget(new WelcomeMark(content), 0, Qt::AlignHCenter);
        auto* title = new QLabel(tr("OpenEXR Viewer"), content);
        title->setObjectName("welcomeTitle");
        items->addWidget(title, 0, Qt::AlignHCenter);
        auto* hint = new QLabel(tr("Drop EXR files here"), content);
        hint->setObjectName("welcomeHint");
        hint->setWordWrap(true);
        hint->setAlignment(Qt::AlignCenter);
        items->addWidget(hint);
        auto* open = new QPushButton(content);
        open->setObjectName("welcomeOpenButton");
        ViewerIcons::setupButton(open, ViewerIcons::Open, tr("Open Image"),
                                 openAction->toolTip(), 40, 22);
        open->setCursor(Qt::PointingHandCursor);
        connect(open, &QPushButton::clicked, openAction, &QAction::trigger);
        items->addWidget(open, 0, Qt::AlignHCenter);
        auto* shortcut = new QLabel(openAction->shortcut().toString(QKeySequence::NativeText), content);
        shortcut->setObjectName("welcomeHint");
        shortcut->setWordWrap(true);
        shortcut->setAlignment(Qt::AlignCenter);
        items->addWidget(shortcut);
        layout->addWidget(content, 0, Qt::AlignHCenter);
        layout->addStretch();

        auto* opacity = new QGraphicsOpacityEffect(content);
        content->setGraphicsEffect(opacity);
        m_fade = new QPropertyAnimation(opacity, "opacity", this);
        m_fade->setDuration(180);
        m_fade->setStartValue(0.);
        m_fade->setEndValue(1.);
        m_fade->setEasingCurve(QEasingCurve::OutCubic);
    }

  protected:
    void showEvent(QShowEvent*) override { m_fade->start(); }
    void hideEvent(QHideEvent*) override { m_fade->stop(); }

  private:
    QPropertyAnimation* m_fade;
};

class ButtonHover : public QObject
{
  public:
    explicit ButtonHover(QToolButton* button) : QObject(button), m_button(button)
    {
        m_animation = new QVariantAnimation(this);
        m_animation->setDuration(120);
        m_animation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_animation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant& value) {
                    m_amount = value.toReal();
                    updateColor();
                });
        button->installEventFilter(this);
        button->setProperty("keyboardFocus", false);
        updateColor();
    }

  protected:
    bool eventFilter(QObject*, QEvent* event) override
    {
        switch (event->type()) {
            case QEvent::FocusIn: {
                const auto reason = static_cast<QFocusEvent*>(event)->reason();
                if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason
                    || reason == Qt::ShortcutFocusReason)
                    setKeyboardFocus(true);
                else if (reason != Qt::PopupFocusReason
                         && reason != Qt::ActiveWindowFocusReason)
                    setKeyboardFocus(false);
                break;
            }
            case QEvent::MouseButtonPress:
                setKeyboardFocus(false);
                break;
            case QEvent::Enter:
            case QEvent::Leave:
                m_animation->stop();
                m_animation->setStartValue(m_amount);
                m_animation->setEndValue(
                  event->type() == QEvent::Enter && m_button->isEnabled() ? 1. : 0.);
                m_animation->start();
                break;
            case QEvent::Hide:
            case QEvent::EnabledChange:
                m_animation->stop();
                m_amount = 0.;
                updateColor();
                break;
            default:
                break;
        }
        return false;
    }

  private:
    void setKeyboardFocus(bool visible)
    {
        if (m_button->property("keyboardFocus").toBool() == visible) return;
        m_button->setProperty("keyboardFocus", visible);
        m_button->style()->unpolish(m_button);
        m_button->style()->polish(m_button);
        m_button->update();
    }

    void updateColor()
    {
        // Alpha interpolation works in both themes without copying theme colors.
        const int alpha = qRound(26 * m_amount);
        m_button->setStyleSheet(QStringLiteral(
          "QToolButton { background-color: rgba(115,150,190,%1); }"
          "QToolButton:checked, QToolButton:pressed {"
          " background-color: rgba(115,150,190,48); }"
          "QToolButton:disabled { background-color: transparent; }").arg(alpha));
    }

    QToolButton* m_button;
    QVariantAnimation* m_animation;
    qreal m_amount = 0.;
};

void compactToolbarLayout(QLayout* layout)
{
    layout->setSpacing(6);
    for (int i = 0; i < layout->count(); ++i) {
        auto* item = layout->itemAt(i);
        if (item->layout()) {
            compactToolbarLayout(item->layout());
            continue;
        }
        auto* widget = item->widget();
        if (!widget) continue;
        if (qobject_cast<QComboBox*>(widget) || qobject_cast<QAbstractButton*>(widget))
            widget->setMinimumHeight(28);
        else if (qobject_cast<QSlider*>(widget))
            widget->setFixedHeight(28);
        if (widget->layout()) compactToolbarLayout(widget->layout());
    }
}

class PreviewControls : public QScrollArea
{
  public:
    PreviewControls(QLayout* controls, QWidget* parent) : QScrollArea(parent)
    {
        setObjectName("previewControlsScroll");
        viewport()->setObjectName("previewControlsViewport");
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        auto* content = new QWidget;
        content->setObjectName("previewControls");
        controls->setContentsMargins(8, 4, 8, 4);
        controls->setSizeConstraint(QLayout::SetMinAndMaxSize);
        content->setLayout(controls);
        // Keep all parameter controls aligned without changing footer or dialog
        // widgets or the private layouts of combo popups.
        compactToolbarLayout(controls);
        setWidget(content);
        applySpinBoxPresentation(content);
        content->installEventFilter(this);
        connect(horizontalScrollBar(), &QScrollBar::rangeChanged, this,
                [this](int, int) { updateHeight(); });
        updateHeight();
    }

  protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QScrollArea::resizeEvent(event);
        updateHeight();
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == widget() && event->type() == QEvent::LayoutRequest)
            updateHeight();
        return QScrollArea::eventFilter(watched, event);
    }

  private:
    void updateHeight()
    {
        if (!widget()) return;
        const bool overflow = horizontalScrollBar()->maximum()
                              > horizontalScrollBar()->minimum();
        const int height = widget()->sizeHint().height()
                           + (overflow ? horizontalScrollBar()->sizeHint().height() : 0);
        if (minimumHeight() != height || maximumHeight() != height)
            setFixedHeight(height);
    }
};

} // namespace

void applySpinBoxPresentation(QWidget* root)
{
    if (!root) return;
    initializeSpinBox(qobject_cast<QAbstractSpinBox*>(root));
    for (auto* spinBox : root->findChildren<QAbstractSpinBox*>())
        initializeSpinBox(spinBox);
}

QWidget* createWelcomePage(QAction* openAction, QWidget* parent)
{
    return new WelcomePage(openAction, parent);
}

void animateToolbarButtons(QToolBar* toolbar)
{
    for (QAction* action : toolbar->actions()) {
        auto* button = qobject_cast<QToolButton*>(toolbar->widgetForAction(action));
        if (!button) continue;
        // Keep keyboard activation after clicks, but only paint a keyboard focus ring.
        button->setFocusPolicy(Qt::StrongFocus);
        new ButtonHover(button);
    }
}

void wrapPreviewControls(QBoxLayout* layout)
{
    QLayoutItem* item = layout->takeAt(0);
    QLayout* controls = item->layout();
    // A layout is its own QLayoutItem; ownership moves to the scroll content.
    controls->setParent(nullptr);
    layout->insertWidget(0, new PreviewControls(controls, layout->parentWidget()));
    layout->setContentsMargins(0, 0, 0, 8);
    layout->setSpacing(0);
}

QWidget* createToolbarSeparator(QWidget* parent)
{
    auto* line = new QFrame(parent);
    line->setObjectName("toolbarGroupSeparator");
    line->setFixedSize(1, 16);
    return line;
}

namespace
{
    static const char* s_installedProperty = "openexrViewerComboBehaviorInstalled";
    static const int s_defaultMaximumWidth = 200;


    class ComboBoxWheelFilter: public QObject
    {
      public:
        bool eventFilter(QObject* watched, QEvent* event) override
        {
            if (event->type() != QEvent::Wheel) {
                return QObject::eventFilter(watched, event);
            }

            QComboBox* combo = qobject_cast<QComboBox*>(watched);
            if (!combo) return QObject::eventFilter(watched, event);

            QAbstractItemView* view = combo->view();
            if (view && view->isVisible()) {
                return QObject::eventFilter(watched, event);
            }

            event->accept();
            return true;
        }
    };


    ComboBoxWheelFilter* wheelFilter()
    {
        static ComboBoxWheelFilter filter;
        return &filter;
    }


    void applyComboBoxBehavior(QComboBox* combo)
    {
        if (!combo) return;

        combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        combo->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);

        if (combo->maximumWidth() == QWIDGETSIZE_MAX) {
            combo->setMaximumWidth(s_defaultMaximumWidth);
        }

        if (combo->property(s_installedProperty).toBool()) return;

        combo->installEventFilter(wheelFilter());
        combo->setProperty(s_installedProperty, true);
    }
}


void applyComboBoxBehavior(QWidget* root)
{
    if (!root) return;

    applyComboBoxBehavior(qobject_cast<QComboBox*>(root));

    const QList<QComboBox*> combos = root->findChildren<QComboBox*>();
    for (QComboBox* combo : combos) {
        applyComboBoxBehavior(combo);
    }
}

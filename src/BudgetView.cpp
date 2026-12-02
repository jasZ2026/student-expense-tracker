#include "BudgetView.h"
#include "AnalyticsView.h"

#include "ExpenseTagRules.h"
#include "ExpenseTagStrip.h"

#include <QApplication>
#include <QBitmap>
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QEvent>
#include <QFileDialog>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImage>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRegion>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleHints>
#include <QStyledItemDelegate>
#include <QStyleOptionTab>
#include <QStyleOptionToolButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWindow>

#include <cmath>
#include <limits>
#include <utility>

#ifdef Q_OS_MACOS
bool macOSPrefersReducedMotion();
#endif

namespace {
const QString kDateFormat = QStringLiteral("MMM d, yyyy");
const QString kAnimateTabChanges = QStringLiteral("navigation/animateTabChanges");
const QString kAppearance = QStringLiteral("appearance/colorScheme");
constexpr int kNavigationFadeDuration = 140;
constexpr int kBudgetEntranceDuration = 280;
constexpr int kExpenseHistoryRowHeight = 54;
constexpr int kSheetRadius = 20;

QSettings navigationSettings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope,
                     QStringLiteral("SCU"), QStringLiteral("Student Budget"));
}

bool allowsNavigationAnimation(const QWidget &widget) {
#ifdef Q_OS_MACOS
    if (macOSPrefersReducedMotion()) return false;
#endif
    return widget.style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, &widget) > 0;
}

void applyColorScheme(const QString &mode) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0) && (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    const auto scheme = mode == "light" ? Qt::ColorScheme::Light
        : mode == "dark" ? Qt::ColorScheme::Dark : Qt::ColorScheme::Unknown;
    QApplication::styleHints()->setColorScheme(scheme);
#else
    if (mode != "light" && mode != "dark") {
        QApplication::setPalette(QPalette());
        return;
    }
    const bool dark = mode == "dark";
    const QColor window(dark ? "#1e1e1e" : "#ffffff");
    const QColor text(dark ? "#eeeeee" : "#202124");
    const QColor base(dark ? "#252528" : "#ffffff");
    const QColor button(dark ? "#303034" : "#f4f4f6");
    QPalette palette(button, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::AlternateBase, button);
    palette.setColor(QPalette::PlaceholderText, dark ? QColor("#afb3ba") : QColor("#5b6169"));
    const QColor accent("#0868df");
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, Qt::white);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    palette.setColor(QPalette::Accent, accent);
#endif
    palette.setColor(QPalette::Disabled, QPalette::Text, dark ? QColor("#888888") : QColor("#767676"));
    QApplication::setPalette(palette);
#endif
}

void setInlineMessage(QLabel *label, const QString &text, bool isError) {
    label->setProperty("error", isError);
    label->style()->unpolish(label);
    label->style()->polish(label);
    label->setText(text);
    label->setVisible(!text.isEmpty());
}

bool confirmDeletion(QWidget *parent, const QString &title, const QString &message,
                     const QString &buttonText) {
    QMessageBox box(parent);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(title);
    box.setText(message);
    auto *remove = box.addButton(buttonText, QMessageBox::DestructiveRole);
    auto *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    return box.clickedButton() == remove;
}

class ExpenseHistoryDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        QStyleOptionViewItem cell(option);
        initStyleOption(&cell, index);
        const QString category = std::exchange(cell.text, QString());
        const QStyle *style = cell.widget ? cell.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);

        QFont categoryFont = cell.font;
        categoryFont.setBold(true);
        QFont dateFont = cell.font;
        dateFont.setPointSizeF(qMax<qreal>(9, dateFont.pointSizeF() - 1));
        const QFontMetrics categoryMetrics(categoryFont);
        const QFontMetrics dateMetrics(dateFont);
        const auto bounds = cell.rect.adjusted(6, 0, -6, 0);
        const int top = bounds.top() + (bounds.height() - categoryMetrics.height() - dateMetrics.height()) / 2;
        const QRect categoryLine(bounds.left(), top, bounds.width(), categoryMetrics.height());
        const QRect dateLine(bounds.left(), top + categoryMetrics.height(), bounds.width(), dateMetrics.height());

        painter->save();
        painter->setClipRect(cell.rect, Qt::IntersectClip);
        painter->setFont(categoryFont);
        painter->setPen(cell.palette.color(QPalette::Text));
        painter->drawText(categoryLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          categoryMetrics.elidedText(category, Qt::ElideRight, bounds.width()));
        painter->setFont(dateFont);
        painter->setPen(cell.palette.color(QPalette::PlaceholderText));
        painter->drawText(dateLine, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                          dateMetrics.elidedText(index.data(Qt::UserRole).toString(), Qt::ElideRight, bounds.width()));
        painter->restore();
    }
};

class CircularToolButton : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent *) override {
        QStyleOptionToolButton chrome;
        initStyleOption(&chrome);
        chrome.icon = QIcon();
        chrome.text.clear();
        QPainter painter(this);
        style()->drawComplexControl(QStyle::CC_ToolButton, &chrome, &painter, this);

        // Align the visible symbol to the circle, independent of font baselines
        // and the transparent padding in a platform icon.
        const QPointF center = QRectF(rect()).center();
        if (!icon().isNull()) {
            const QPixmap glyph = icon().pixmap(iconSize(), devicePixelRatioF(),
                                                isEnabled() ? QIcon::Normal : QIcon::Disabled);
            const QRect ink = QRegion(glyph.mask()).boundingRect();
            const QRectF bounds(ink.isEmpty() ? glyph.rect() : ink);
            painter.drawPixmap(center - bounds.center() / glyph.devicePixelRatio(), glyph);
            return;
        }

        QPainterPath glyph;
        glyph.setFillRule(Qt::WindingFill);
        glyph.addText(QPointF(), font(), text());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(center - glyph.boundingRect().center());
        painter.fillPath(glyph, palette().brush(QPalette::ButtonText));
    }
};

class NavigationTabBar : public QTabBar {
public:
    NavigationTabBar() {
        selectionFade_.setDuration(kNavigationFadeDuration);
        selectionFade_.setStartValue(1.0);
        selectionFade_.setEndValue(0.0);
        selectionFade_.setEasingCurve(QEasingCurve::OutQuad);
        connect(&selectionFade_, &QVariantAnimation::valueChanged, this, [this] { update(); });
        connect(&selectionFade_, &QVariantAnimation::finished, this, [this] {
            outgoingFrame_ = QImage();
            update();
        });
        connect(this, &QTabBar::currentChanged, this, &NavigationTabBar::fadeSelection);
    }

    void setSelectionFadeEnabled(bool enabled) {
        selectionFadeEnabled_ = enabled;
    }

    void setCapsuleColors(const QColor &surface, const QColor &border) {
        capsuleSurface_ = surface;
        capsuleBorder_ = border;
        update();
    }

    QToolButton *addExpenseButton(int slot) {
        expenseSlot_ = slot;
        auto *button = new CircularToolButton(this);
        button->setObjectName(QStringLiteral("quickExpenseButton"));
        button->setText(QStringLiteral("+"));
        button->setToolTip(QStringLiteral("Log expense"));
        button->setAccessibleName(QStringLiteral("Log expense"));
        button->setFocusPolicy(Qt::StrongFocus);
        button->setFixedSize(44, 44);
        expenseButton_ = button;
        button->show();
        return button;
    }

protected:
    bool event(QEvent *event) override {
        switch (event->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::HoverLeave:
            update();
            break;
        case QEvent::Hide:
        case QEvent::Resize:
        case QEvent::StyleChange:
        case QEvent::PaletteChange:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        case QEvent::DevicePixelRatioChange:
#endif
            stopFade();
            break;
        default:
            break;
        }
        return QTabBar::event(event);
    }

    void paintEvent(QPaintEvent *) override {
        // Qt may scroll the tabs again after layout when the selected page changes.
        if (expenseButton_) {
            const QRect slot = tabRect(expenseSlot_);
            expenseButton_->move(slot.center() - expenseButton_->rect().center());
        }
        const qreal scale = devicePixelRatioF();
        QImage frame(size() * scale, QImage::Format_ARGB32_Premultiplied);
        frame.setDevicePixelRatio(scale);
        frame.fill(Qt::transparent);
        {
            QPainter painter(&frame);
            const QRectF capsule = QRectF(tabRect(0).united(tabRect(count() - 1))).adjusted(0.5, 0.5, -0.5, -0.5);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(capsuleBorder_);
            painter.setBrush(capsuleSurface_);
            painter.drawRoundedRect(capsule, capsule.height() / 2, capsule.height() / 2);
            paintTabs(painter);
        }
        if (!outgoingFrame_.isNull() && frame.size() == outgoingFrame_.size()) {
            blendWithOutgoingFrame(frame);
        }
        displayedFrame_ = std::move(frame);
        QPainter painter(this);
        painter.drawImage(0, 0, displayedFrame_);
    }

private:
    void fadeSelection() {
        if (currentIndex() < 0 || !isVisible() || displayedFrame_.isNull() ||
            !selectionFadeEnabled_ || !allowsNavigationAnimation(*this)) {
            stopFade();
            update();
            return;
        }

        // A quick reversal starts from the last painted blend.
        selectionFade_.stop();
        outgoingFrame_ = displayedFrame_;
        selectionFade_.start();
        update();
    }

    void blendWithOutgoingFrame(QImage &incomingFrame) const {
        // Blend premultiplied pixels so opaque tabs stay opaque over the pane border.
        constexpr int total = 256;
        const int outgoingWeight = qRound(selectionFade_.currentValue().toReal() * total);
        const int incomingWeight = total - outgoingWeight;
        const auto blend = [=](int outgoing, int incoming) {
            return (outgoing * outgoingWeight + incoming * incomingWeight + total / 2) / total;
        };
        for (int y = 0; y < incomingFrame.height(); ++y) {
            const auto *outgoing = reinterpret_cast<const QRgb *>(outgoingFrame_.constScanLine(y));
            auto *incoming = reinterpret_cast<QRgb *>(incomingFrame.scanLine(y));
            for (int x = 0; x < incomingFrame.width(); ++x) {
                const QRgb from = outgoing[x];
                const QRgb to = incoming[x];
                incoming[x] = qRgba(blend(qRed(from), qRed(to)), blend(qGreen(from), qGreen(to)),
                                    blend(qBlue(from), qBlue(to)), blend(qAlpha(from), qAlpha(to)));
            }
        }
    }

    void stopFade() {
        selectionFade_.stop();
        outgoingFrame_ = QImage();
        displayedFrame_ = QImage();
    }

    void paintTabs(QPainter &painter) {
        for (int index = 0; index < count(); ++index) {
            if (index == expenseSlot_) continue;  // Its + button paints itself.
            QStyleOptionTab tab;
            initStyleOption(&tab, index);
            style()->drawControl(QStyle::CE_TabBarTab, &tab, &painter, this);
        }
    }

    QVariantAnimation selectionFade_;
    QImage outgoingFrame_;
    QImage displayedFrame_;
    bool selectionFadeEnabled_ = true;
    QColor capsuleSurface_;
    QColor capsuleBorder_;
    QToolButton *expenseButton_ = nullptr;
    int expenseSlot_ = -1;
};

class NavigationTabs : public QTabWidget {
public:
    NavigationTabs() {
        auto *bar = new NavigationTabBar;
        bar->setDrawBase(false);
        setTabBar(bar);
        setTabPosition(QTabWidget::South);
    }

    QToolButton *addExpenseButton(int slot) {
        return static_cast<NavigationTabBar *>(tabBar())->addExpenseButton(slot);
    }

    QToolButton *makeSettingsButton(BudgetController &controller) {
        auto *gear = new CircularToolButton;
        gear->setObjectName(QStringLiteral("settingsGear"));
        const QIcon gearIcon = QIcon::fromTheme(QStringLiteral("gearshape"));
        if (gearIcon.isNull()) {
            gear->setText(QStringLiteral("⚙︎"));
        } else {
            gear->setIcon(gearIcon);
            gear->setIconSize(QSize(20, 20));
        }
        gear->setAccessibleName(QStringLiteral("Settings"));
        gear->setToolTip(QStringLiteral("Settings"));
        gear->setFocusPolicy(Qt::StrongFocus);
        gear->setFixedSize(44, 44);

        auto *sheet = makeSettingsSheet(static_cast<NavigationTabBar *>(tabBar()), controller);
        connect(gear, &QToolButton::clicked, sheet, &QDialog::open);
        return gear;
    }

private:
    QDialog *makeSettingsSheet(NavigationTabBar *bar, BudgetController &controller) {
#ifdef Q_OS_MACOS
        auto *sheet = new QDialog(this, Qt::Sheet);
#else
        auto *sheet = new QDialog(this);
#endif
        sheet->setObjectName(QStringLiteral("settingsSheet"));
        sheet->setWindowTitle(QStringLiteral("Settings"));
        sheet->setMinimumWidth(340);
        auto *layout = new QVBoxLayout(sheet);
        layout->setContentsMargins(20, 18, 20, 20);
        layout->setSpacing(14);

        auto *heading = new QLabel(QStringLiteral("Settings"));
        QFont headingFont = heading->font();
        headingFont.setPointSize(22);
        headingFont.setBold(true);
        heading->setFont(headingFont);
        auto *header = new QHBoxLayout;
        header->addWidget(heading, 1);
        auto *done = new QPushButton(QStringLiteral("Done"));
        done->setProperty("primary", true);
        done->setMinimumHeight(38);
        done->setDefault(true);
        connect(done, &QPushButton::clicked, sheet, &QDialog::accept);
        header->addWidget(done);
        layout->addLayout(header);

        auto *appearance = new QComboBox;
        appearance->setObjectName(QStringLiteral("settingsAppearance"));
        appearance->setAccessibleName(QStringLiteral("Appearance"));
        appearance->setMinimumHeight(38);
        appearance->setMinimumWidth(130);
        appearance->addItem(QStringLiteral("Follow System"), QStringLiteral("system"));
        appearance->addItem(QStringLiteral("Light"), QStringLiteral("light"));
        appearance->addItem(QStringLiteral("Dark"), QStringLiteral("dark"));
        const auto currentMode = settings_.value(kAppearance, QStringLiteral("system")).toString();
        appearance->setCurrentIndex(qMax(0, appearance->findData(currentMode)));
        applyColorScheme(appearance->currentData().toString());
        connect(appearance, &QComboBox::currentIndexChanged, sheet, [this, appearance] {
            const auto mode = appearance->currentData().toString();
            settings_.setValue(kAppearance, mode);
            applyColorScheme(mode);
        });
        auto *appearanceRow = new QHBoxLayout;
        auto *appearanceLabel = new QLabel(QStringLiteral("Appearance"));
        appearanceLabel->setBuddy(appearance);
        appearanceRow->addWidget(appearanceLabel, 1);
        appearanceRow->addWidget(appearance);
        auto *preferences = new QWidget;
        preferences->setProperty("pageCard", true);
        auto *preferenceRows = new QVBoxLayout(preferences);
        preferenceRows->setContentsMargins(14, 10, 14, 10);
        preferenceRows->setSpacing(8);
        preferenceRows->addLayout(appearanceRow);
        auto *divider = new QFrame;
        divider->setObjectName(QStringLiteral("settingsDivider"));
        divider->setFixedHeight(1);
        preferenceRows->addWidget(divider);

        auto *animate = new QCheckBox(QStringLiteral("Animate navigation"));
        animate->setChecked(settings_.value(kAnimateTabChanges, true).toBool());
        bar->setSelectionFadeEnabled(animate->isChecked());
        connect(animate, &QCheckBox::toggled, bar, [this, bar](bool enabled) {
            settings_.setValue(kAnimateTabChanges, enabled);
            bar->setSelectionFadeEnabled(enabled);
        });
        animate->setMinimumHeight(32);
        preferenceRows->addWidget(animate);
        layout->addWidget(preferences);

        auto *status = new QLabel;
        status->setObjectName(QStringLiteral("settingsStatus"));
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->hide();
        connect(sheet, &QDialog::finished, status, [status] { setInlineMessage(status, {}, false); });

        auto *exportButton = new QPushButton(QStringLiteral("Export CSV"));
        exportButton->setObjectName(QStringLiteral("exportCsvAction"));
        exportButton->setMinimumHeight(44);
        exportButton->setAutoDefault(false);
        layout->addWidget(exportButton);
        connect(exportButton, &QPushButton::clicked, sheet, [sheet, status, &controller] {
            QFileDialog dialog(sheet, QStringLiteral("Export CSV"));
            dialog.setAcceptMode(QFileDialog::AcceptSave);
            dialog.setNameFilter(QStringLiteral("CSV files (*.csv)"));
            dialog.setDefaultSuffix(QStringLiteral("csv"));
            dialog.setDirectory(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
            dialog.selectFile(QStringLiteral("student-budget.csv"));
            if (dialog.exec() != QDialog::Accepted) return;

            QString error;
            if (controller.exportCsv(dialog.selectedFiles().constFirst(), &error))
                setInlineMessage(status, QStringLiteral("CSV exported."), false);
            else
                setInlineMessage(status, QStringLiteral("CSV could not be exported: ") + error, true);
        });
        layout->addWidget(status);

        auto *remove = new QPushButton(QStringLiteral("Delete Data"));
        remove->setObjectName(QStringLiteral("deleteDataAction"));
        remove->setMinimumHeight(44);
        remove->setAutoDefault(false);
        layout->addWidget(remove);
        connect(remove, &QPushButton::clicked, sheet, [sheet, status, &controller] {
            if (!confirmDeletion(sheet, QStringLiteral("Delete all data?"),
                                 QStringLiteral("Delete all budgets and expenses in the app? "
                                                "This cannot be undone."),
                                 QStringLiteral("Delete Data")))
                return;
            QString error;
            if (controller.deleteAllData(&error))
                setInlineMessage(status, QStringLiteral("All budgets and expenses deleted."), false);
            else
                setInlineMessage(status, QStringLiteral("Data could not be deleted: ") + error, true);
        });
        return sheet;
    }

    QSettings settings_ = navigationSettings();
};

QString textOnAccent(const QColor &accent) {
    const auto linear = [](qreal channel) {
        return channel <= 0.04045 ? channel / 12.92
                                  : std::pow((channel + 0.055) / 1.055, 2.4);
    };
    const qreal luminance = 0.2126 * linear(accent.redF()) +
                            0.7152 * linear(accent.greenF()) +
                            0.0722 * linear(accent.blueF());
    // Choose the stronger contrast for the user's accent, including pale colors.
    return luminance > 0.179 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
}

QLabel *makeLabel(const QString &text, int size, bool bold = false, bool muted = false) {
    auto *label = new QLabel(text);
    QFont font = label->font();
    font.setPointSize(size);
    font.setBold(bold);
    label->setFont(font);
    label->setProperty("muted", muted);
    return label;
}

// A single keyboard and accessibility target for the whole card.
class BudgetCard : public QPushButton {
public:
    QSize sizeHint() const override { return layout()->sizeHint(); }
    QSize minimumSizeHint() const override { return layout()->minimumSize(); }

protected:
    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            click();
            event->accept();
            return;
        }
        QPushButton::keyPressEvent(event);
    }
};

QProgressBar *makeSpendingProgress(const QString &accessibleName, int height) {
    auto *progress = new QProgressBar;
    progress->setObjectName(QStringLiteral("homeSpendingProgress"));
    progress->setAccessibleName(accessibleName);
    progress->setTextVisible(false);
    progress->setFixedHeight(height);
    progress->setValue(0);
    return progress;
}

QFormLayout *makeForm() {
    auto *form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

void addField(QFormLayout *form, const QString &text, QWidget *field) {
    auto *label = new QLabel(text);
    label->setMinimumWidth(72);
    label->setBuddy(field);
    field->setMinimumHeight(38);
    field->setAccessibleName(text);
    form->addRow(label, field);
}

QPushButton *makeButton(const QString &text, bool primary = false) {
    auto *button = new QPushButton(text);
    button->setMinimumHeight(36);
    button->setProperty("primary", primary);
    return button;
}

QDateEdit *makeDateEdit(const QDate &date) {
    auto *edit = new QDateEdit(date);
    edit->setCalendarPopup(true);
    edit->setDisplayFormat(kDateFormat);
    return edit;
}

// One category list for both pickers, so a budget and an expense always offer the same names.
QComboBox *makeCategoryPicker() {
    auto *picker = new QComboBox;
    picker->addItem(QIcon::fromTheme(QStringLiteral("fork.knife")), QStringLiteral("Meal plan"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("basket")), QStringLiteral("Groceries"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("takeoutbag.and.cup.and.straw")), QStringLiteral("Dining out"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("bus")), QStringLiteral("Transport"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("pencil.and.ruler")), QStringLiteral("School supplies"));
    picker->addItem(QIcon::fromTheme(QStringLiteral("tag")), QStringLiteral("Other"));
    return picker;
}

QTableWidget *makeTable(const QStringList &headers) {
    auto *table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setMinimumSectionSize(100);
    table->horizontalHeader()->setHighlightSections(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(40);
    table->setShowGrid(false);
    table->setMinimumHeight(108);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    return table;
}

// The hint lives in the empty viewport, so it stays centered when the window resizes.
QWidget *makeEmptyState(QTableWidget *table, const QString &title, const QString &hint) {
    auto *empty = new QWidget(table->viewport());
    empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *content = new QVBoxLayout(empty);
    content->setSpacing(4);
    content->setAlignment(Qt::AlignCenter);
    auto *titleLabel = makeLabel(title, 12, true);
    auto *hintLabel = makeLabel(hint, 11, false, true);
    titleLabel->setAlignment(Qt::AlignCenter);
    hintLabel->setWordWrap(true);
    hintLabel->setAlignment(Qt::AlignCenter);
    content->addWidget(titleLabel);
    content->addWidget(hintLabel);
    auto *viewportLayout = new QVBoxLayout(table->viewport());
    viewportLayout->setContentsMargins(0, 0, 0, 0);
    viewportLayout->addWidget(empty);
    return empty;
}

// The highlighted row, or -1. currentRow() can be set by keyboard focus or a Ctrl+click
// deselect with nothing highlighted, so a destructive action must use the selection instead.
int selectedRow(const QTableWidget *table) {
    const QModelIndexList rows = table->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.first().row();
}

void fillRow(QTableWidget *table, int row, const QStringList &values) {
    for (int col = 0; col < values.size(); ++col) {
        auto *item = new QTableWidgetItem(values.at(col));
        item->setTextAlignment(Qt::Alignment(table->horizontalHeaderItem(col)->textAlignment()));
        table->setItem(row, col, item);
    }
}

void setExpenseTags(QTableWidget *table, int row, const ExpenseRow &expense) {
    if (expense.tags.isEmpty()) {
        table->removeCellWidget(row, 2);
        return;
    }
    auto *strip = new ExpenseTagStrip;
    strip->setExpense(expense);
    table->setCellWidget(row, 2, strip);
}

void fillDatedExpenses(QTableWidget *table, const QVector<ExpenseRow> &expenses) {
    table->setRowCount(expenses.size());
    for (int index = 0; index < expenses.size(); ++index) {
        const auto &expense = expenses.at(index);
        fillRow(table, index, {expense.date, expense.amount});
        setExpenseTags(table, index, expense);
    }
}

void alignColumns(QTableWidget *table, const QList<int> &moneyColumns) {
    for (int col = 0; col < table->columnCount(); ++col) {
        const auto alignment = moneyColumns.contains(col) ? Qt::AlignRight : Qt::AlignLeft;
        table->horizontalHeaderItem(col)->setTextAlignment(alignment | Qt::AlignVCenter);
    }
}

// The stylesheet's negative color, for table cells that a stylesheet property cannot reach.
QColor negativeColor() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return QColor(dark ? QStringLiteral("#ff8a80") : QStringLiteral("#b3261e"));
}

// The stylesheet's near-limit color, for the same reason.
QColor warningColor() {
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    return QColor(dark ? QStringLiteral("#ffb74d") : QStringLiteral("#8a5300"));
}

QVBoxLayout *makePageLayout(QWidget *page) {
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(6, 6, 6, 12);
    layout->setSpacing(14);
    return layout;
}
}  // namespace

// Keep the category symbol decorative. Its neighboring label supplies the text.
class CategoryGlyph : public QFrame {
public:
    CategoryGlyph() {
        setFixedSize(32, 32);
        setObjectName(QStringLiteral("categoryGlyph"));
    }

    void setIcon(const QIcon &icon) {
        icon_ = icon;
        setVisible(!icon_.isNull());
        update();
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        QFrame::paintEvent(event);
        QPainter painter(this);
        icon_.paint(&painter, rect().adjusted(7, 7, -7, -7));
    }

private:
    QIcon icon_;
};

class WeeklySpendingPlot : public QWidget {
public:
    WeeklySpendingPlot() {
        setObjectName(QStringLiteral("weeklySpendingPlot"));
        setAccessibleName(QStringLiteral("Weekly spending chart, oldest week first"));
        setFixedHeight(142);
    }

    void setSpending(const WeeklySpending &spending) {
        spending_ = spending;
        QStringList weeks;
        for (const auto &week : spending_.weeks)
            weeks.append(QStringLiteral("%1, %2").arg(week.period, week.amount));
        setAccessibleDescription(weeks.join(QStringLiteral(". ")));
        update();
    }

    void setColors(const QColor &accent, const QColor &grid, const QColor &muted) {
        accent_ = accent;
        grid_ = grid;
        muted_ = muted;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        const QFont labels = labelFont();
        const QFontMetrics metrics(labels, this);
        const QRectF plot = plotBounds(metrics);
        const qreal columnWidth = plot.width() / WeeklySpending::weekCount;
        const qreal labelHeight = metrics.height();

        QPainter painter(this);
        painter.setFont(labels);
        const std::array<QString, 3> ticks{spending_.topTick, spending_.middleTick, QStringLiteral("$0")};
        for (size_t index = 0; index < ticks.size(); ++index) {
            const qreal y = plot.top() + index * plot.height() / 2;
            painter.setPen(QPen(grid_, 1, index == ticks.size() - 1 ? Qt::SolidLine : Qt::DashLine));
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(muted_);
            const QRectF label(0, y - labelHeight / 2, plot.left() - 8, labelHeight);
            painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                             metrics.elidedText(ticks.at(index), Qt::ElideRight, int(label.width())));
        }

        painter.setRenderHint(QPainter::Antialiasing);
        const qreal barWidth = qMin(38.0, columnWidth * 0.52);
        QFont values = labels;
        values.setBold(true);
        const QFontMetrics valueMetrics(values, this);
        const int available = int(columnWidth) - 4;
        for (int index = 0; index < WeeklySpending::weekCount; ++index) {
            const auto &week = spending_.weeks.at(index);
            const qreal x = plot.left() + index * columnWidth;
            const qreal barHeight = week.fraction * plot.height();
            const qreal barTop = plot.bottom() - barHeight;
            if (barHeight > 0) {
                painter.setBrush(accent_);
                painter.setPen(Qt::NoPen);
                const QRectF bar(x + (columnWidth - barWidth) / 2, barTop, barWidth, barHeight);
                const qreal bottomRadius = qMin(3.0, qMin(bar.width(), bar.height()) / 2);
                const qreal topRadius = qMin(7.0, qMin(bar.width() / 2, bar.height() - bottomRadius));
                const qreal topDiameter = 2 * topRadius;
                const qreal bottomDiameter = 2 * bottomRadius;

                QPainterPath shape(QPointF(bar.left() + topRadius, bar.top()));
                shape.arcTo(bar.right() - topDiameter, bar.top(), topDiameter, topDiameter, 90, -90);
                shape.arcTo(bar.right() - bottomDiameter, bar.bottom() - bottomDiameter,
                            bottomDiameter, bottomDiameter, 0, -90);
                shape.arcTo(bar.left(), bar.bottom() - bottomDiameter,
                            bottomDiameter, bottomDiameter, -90, -90);
                shape.arcTo(bar.left(), bar.top(), topDiameter, topDiameter, 180, -90);
                shape.closeSubpath();
                painter.drawPath(shape);
            }
            painter.setPen(palette().color(QPalette::WindowText));
            painter.setFont(values);
            const QRectF amountRect(x, barTop - labelHeight - 3, columnWidth, labelHeight);
            painter.drawText(amountRect, Qt::AlignCenter,
                             valueMetrics.elidedText(week.amount, Qt::ElideRight, available));
            painter.setFont(labels);
            painter.setPen(muted_);
            const QRectF dateRect(x, plot.bottom() + 5, columnWidth, labelHeight);
            painter.drawText(dateRect, Qt::AlignCenter,
                             metrics.elidedText(week.startLabel, Qt::ElideRight, available));
        }
    }

    bool event(QEvent *event) override {
        if (event->type() != QEvent::ToolTip) return QWidget::event(event);

        auto *help = static_cast<QHelpEvent *>(event);
        const QRectF plot = plotBounds(QFontMetrics(labelFont(), this));
        const int x = help->pos().x();
        if (x < plot.left() || x >= plot.right()) {
            QToolTip::hideText();
            event->ignore();
            return true;
        }
        const int index = int((x - plot.left()) * WeeklySpending::weekCount / plot.width());
        const auto &week = spending_.weeks.at(index);
        QToolTip::showText(help->globalPos(), QStringLiteral("%1\n%2 spent").arg(week.period, week.amount), this);
        return true;
    }

private:
    QFont labelFont() const {
        QFont labels = font();
        labels.setPointSize(11);
        return labels;
    }

    QRectF plotBounds(const QFontMetrics &metrics) const {
        const int tickWidth = qMax(metrics.horizontalAdvance(spending_.topTick),
                                   metrics.horizontalAdvance(spending_.middleTick));
        const int left = qMin(width() / 4, tickWidth + 12);
        const int top = metrics.height() + 4;
        const int bottom = height() - metrics.height() - 6;
        return QRectF(left, top, width() - left, bottom - top);
    }

    WeeklySpending spending_;
    QColor accent_;
    QColor grid_;
    QColor muted_;
};

class BudgetPageStack : public QStackedWidget {
public:
    BudgetPageStack() : outgoing_(new QLabel(this)), opacity_(new QGraphicsOpacityEffect(outgoing_)) {
        outgoing_->setObjectName(QStringLiteral("budgetPageFade"));
        outgoing_->setAttribute(Qt::WA_TransparentForMouseEvents);
        outgoing_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        outgoing_->setGraphicsEffect(opacity_);
        outgoing_->hide();

        fade_.setStartValue(1.0);
        fade_.setEndValue(0.0);
        fade_.setEasingCurve(QEasingCurve::OutQuad);
        connect(&fade_, &QVariantAnimation::valueChanged, opacity_, [this](const QVariant &value) {
            opacity_->setOpacity(value.toReal());
        });
        connect(&fade_, &QVariantAnimation::finished, this, &BudgetPageStack::stopFade);
    }

    void showPage(QWidget *page, int duration = kNavigationFadeDuration) {
        if (page == currentWidget()) return;

        QPixmap frame;
        if (isVisible() && settings_.value(kAnimateTabChanges, true).toBool() &&
            allowsNavigationAnimation(*this)) {
            // Capture the visible blend when Back is pressed partway through a fade.
            frame = grab();
        }
        stopFade();
        setCurrentWidget(page);
        if (frame.isNull()) return;

        outgoing_->setGeometry(rect());
        outgoing_->setPixmap(frame);
        opacity_->setOpacity(1.0);
        outgoing_->raise();
        outgoing_->show();
        fade_.setDuration(duration);
        fade_.start();
    }

protected:
    bool event(QEvent *event) override {
        switch (event->type()) {
        case QEvent::Hide:
        case QEvent::Resize:
        case QEvent::StyleChange:
        case QEvent::PaletteChange:
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        case QEvent::DevicePixelRatioChange:
#endif
            stopFade();
            break;
        default:
            break;
        }
        return QStackedWidget::event(event);
    }

private:
    void stopFade() {
        fade_.stop();
        outgoing_->hide();
        outgoing_->clear();
    }

    QSettings settings_ = navigationSettings();
    QLabel *outgoing_;
    QGraphicsOpacityEffect *opacity_;
    QVariantAnimation fade_;
};

class ExpenseSheet : public QWidget {
public:
    ExpenseSheet(QWidget *background, QWidget *form, QWidget *parent)
        : QWidget(parent), background_(background), panel_(new QScrollArea(this)), form_(form) {
        setObjectName(QStringLiteral("expenseSheet"));
        setAccessibleName(QStringLiteral("Log an expense"));
        panel_->setObjectName(QStringLiteral("expenseSheetPanel"));
        panel_->setWidgetResizable(true);
        panel_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        panel_->setWidget(form_);
        hide();

        connect(&slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            progress_ = value.toReal();
            positionPanel();
        });
        connect(&slide_, &QVariantAnimation::finished, this, [this] {
            if (closing_) finishDismissal();
        });
        auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
        escape->setContext(Qt::WidgetWithChildrenShortcut);
        connect(escape, &QShortcut::activated, this, &ExpenseSheet::dismiss);
    }

    bool acceptsInput() const { return isVisible() && !closing_; }

    void open(QWidget *source, QWidget *firstField) {
        if (isVisible()) return;
        source_ = source;
        closing_ = false;
        progress_ = 0;
        panel_->setEnabled(true);
        positionPanel();
        raise();
        show();
        background_->setEnabled(false);
        firstField->setFocus();
        animateTo(1);
    }

    void dismiss() {
        if (!acceptsInput()) return;
        closing_ = true;
        panel_->setEnabled(false);
        animateTo(0);
    }

    void positionPanel() {
        constexpr int inset = 14;
        const int panelWidth = qMax(0, qMin(460, width() - 2 * inset));
        const int desiredHeight = form_->layout()->hasHeightForWidth()
            ? form_->layout()->totalHeightForWidth(panelWidth - 2) : form_->sizeHint().height();
        const int panelHeight = qMax(0, qMin(height() - 2 * inset, desiredHeight + 2));
        const int distance = panelHeight + inset;
        const QRect bounds((width() - panelWidth) / 2, height() - qRound(progress_ * distance),
                           panelWidth, panelHeight);
        const bool sizeChanged = bounds.size() != panel_->size();
        panel_->setGeometry(bounds);
        if (sizeChanged) {
            // The scroll area's child viewport also needs to be clipped to the rounded panel.
            QPainterPath outline;
            outline.addRoundedRect(QRectF(panel_->rect()), kSheetRadius, kSheetRadius);
            panel_->setMask(QRegion(outline.toFillPolygon().toPolygon()));
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(0, 0, 0, qRound(102 * progress_)));
    }

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        positionPanel();
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && !panel_->geometry().contains(event->pos()))
            dismiss();
        event->accept();
    }

private:
    void animateTo(qreal position) {
        slide_.stop();
        if (!settings_.value(kAnimateTabChanges, true).toBool() || !allowsNavigationAnimation(*this)) {
            progress_ = position;
            positionPanel();
            if (closing_) finishDismissal();
            return;
        }
        slide_.setStartValue(progress_);
        slide_.setEndValue(position);
        slide_.setEasingCurve(closing_ ? QEasingCurve::OutCubic : QEasingCurve::InOutSine);
        slide_.setDuration(closing_ ? 150 : 450);
        slide_.start();
    }

    void finishDismissal() {
        hide();
        background_->setEnabled(true);
        if (source_) source_->setFocus();
        source_.clear();
    }

    QSettings settings_ = navigationSettings();
    QWidget *background_;
    QScrollArea *panel_;
    QWidget *form_;
    QPointer<QWidget> source_;
    QVariantAnimation slide_;
    qreal progress_ = 0;
    bool closing_ = false;
};

BudgetView::BudgetView(BudgetController &controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("SCU Student Budget"));
    QFont bodyFont = font();
    bodyFont.setPointSize(12);
    setFont(bodyFont);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 10, 14, 12);
    layout->setSpacing(12);

    pages_ = new BudgetPageStack;
    mainPage_ = new QWidget;
    auto *mainLayout = new QVBoxLayout(mainPage_);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(6);
    pages_->addWidget(mainPage_);
    budgetOverviewPage_ = makeBudgetOverviewPage();
    pages_->addWidget(budgetOverviewPage_);
    budgetEditorPage_ = makeBudgetEditor();
    pages_->addWidget(budgetEditorPage_);
    expenseHistoryPage_ = makeExpenseHistoryPage();
    pages_->addWidget(expenseHistoryPage_);
    layout->addWidget(pages_, 1);

    auto *navigation = new NavigationTabs;
    tabs_ = navigation;
    tabs_->setObjectName(QStringLiteral("navigationTabs"));
    tabs_->setAccessibleName(QStringLiteral("Main navigation"));
    tabs_->tabBar()->setObjectName(QStringLiteral("mainNavigation"));
    tabs_->setIconSize(QSize(16, 16));
    const int homeTab = tabs_->addTab(makeHomePage(), QIcon::fromTheme(QStringLiteral("house")),
                                      QStringLiteral("Home"));
    // Keep the + expense sheet accessible from each page.
    const int expenseSlot = tabs_->addTab(new QWidget, QString());
    tabs_->setTabEnabled(expenseSlot, false);
    connect(recentExpensesAction_, &QPushButton::clicked, this, [this] {
        if (expensesTable_->rowCount() == 0) {
            openExpenseSheet(recentExpensesAction_);
            return;
        }
        pages_->showPage(expenseHistoryPage_);
        expensesTable_->setFocus();
    });
    const int budgetsTab = tabs_->addTab(makeBudgetsPage(), QIcon::fromTheme(QStringLiteral("wallet.bifold")),
                                         QStringLiteral("Budgets"));
    analytics_ = new AnalyticsView;
    analytics_->setObjectName(QStringLiteral("analyticsPage"));
    tabs_->addTab(analytics_, QIcon::fromTheme(QStringLiteral("chart.bar")), QStringLiteral("Analytics"));
    auto *expenseButton = navigation->addExpenseButton(expenseSlot);
    connect(expenseButton, &QToolButton::clicked, this, [this, expenseButton] {
        openExpenseSheet(expenseButton);
    });
    connect(addBudgetAction_, &QPushButton::clicked, this, [this, budgetsTab] {
        tabs_->setCurrentIndex(budgetsTab);
        openBudgetEditor(-1);
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, homeTab](int tab) {
        if (tab == homeTab) showHome(controller_.screen());
    });
    feedback_ = new QLabel;
    feedback_->setAccessibleDescription(QStringLiteral("Status"));
    feedback_->setWordWrap(true);
    feedback_->hide();
    auto *header = new QHBoxLayout;
    header->setContentsMargins(8, 0, 8, 0);
    auto *pageTitle = makeLabel(tabs_->tabText(homeTab), 28, true);
    connect(tabs_, &QTabWidget::currentChanged, pageTitle, [pageTitle, navigation](int index) {
        pageTitle->setText(navigation->tabText(index));
    });
    header->addWidget(pageTitle);
    header->addStretch();
    newBudgetAction_ = makeButton(QStringLiteral("Add budget"));
    newBudgetAction_->setObjectName(QStringLiteral("newBudgetAction"));
    newBudgetAction_->hide();
    connect(newBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(-1); });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, budgetsTab](int tab) {
        newBudgetAction_->setVisible(tab == budgetsTab);
    });
    header->addWidget(newBudgetAction_);
    header->addWidget(navigation->makeSettingsButton(controller_), 0, Qt::AlignTop);
    mainLayout->addLayout(header);
    mainLayout->addWidget(feedback_);
    mainLayout->addWidget(tabs_, 1);
    expenseSheet_ = new ExpenseSheet(pages_, makeExpenseForm(), this);
    // Detect midnight while running and date changes while the laptop was asleep.
    auto *dateTimer = new QTimer(this);
    connect(dateTimer, &QTimer::timeout, this, [this] { controller_.refreshDailyAllowances(); });
    dateTimer->start(30000);
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) controller_.refreshDailyAllowances();
    });
    const QSize startupSize(500, 700);
    updateResponsiveLayout(startupSize.width());
    applyAppearance();
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    if (isWindow()) {
        setWindowFlags(windowFlags() | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
        // Initialize the native title bar before setting the full window size.
        create();
    }
#endif
    resize(startupSize);
}

QWidget *BudgetView::makeHomePage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("homeScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("homePage"));
    auto *layout = makePageLayout(page);

    auto *balanceCard = new QWidget;
    balanceCard->setObjectName(QStringLiteral("balanceCard"));
    homeSummary_ = new QHBoxLayout(balanceCard);
    homeSummary_->setContentsMargins(20, 16, 20, 17);
    homeSummary_->setSpacing(12);

    auto *balance = new QVBoxLayout;
    balance->setSpacing(3);
    balance->addWidget(makeLabel(QStringLiteral("Remaining budget"), 12, true));
    remaining_ = makeLabel(QStringLiteral("$0.00"), 42, true);
    remaining_->setAccessibleDescription(QStringLiteral("Remaining budget"));
    balance->addWidget(remaining_);
    dailyAllowance_ = makeLabel(QString(), 12, false, true);
    dailyAllowance_->setTextFormat(Qt::PlainText);
    dailyAllowance_->setWordWrap(true);
    balance->addWidget(dailyAllowance_);
    homeSummary_->addLayout(balance, 1);

    auto *spending = new QVBoxLayout;
    spending->setSpacing(7);
    spending->addStretch();
    auto *totals = new QHBoxLayout;
    totalSpending_ = makeLabel(QString(), 11, true);
    totalBudget_ = makeLabel(QString(), 11, true);
    totals->addWidget(totalSpending_);
    totals->addStretch();
    totals->addWidget(totalBudget_);
    spending->addLayout(totals);
    spendingProgress_ = makeSpendingProgress(QStringLiteral("Overall budget used"), 6);
    spending->addWidget(spendingProgress_);
    spending->addSpacing(2);
    homeSummary_->addLayout(spending, 1);
    layout->addWidget(balanceCard);

    homeColumns_ = new QHBoxLayout;
    homeColumns_->setSpacing(12);
    auto *budgetPanel = new QWidget;
    budgetPanel->setProperty("pageCard", true);
    auto *budgets = new QVBoxLayout(budgetPanel);
    budgets->setContentsMargins(16, 14, 16, 12);
    budgets->setSpacing(6);
    budgets->addWidget(makeLabel(QStringLiteral("Active budgets"), 17, true));
    activeBudgetRows_ = new QVBoxLayout;
    activeBudgetRows_->setSpacing(0);
    budgets->addLayout(activeBudgetRows_);

    activeBudgetsEmpty_ = new QWidget;
    auto *empty = new QHBoxLayout(activeBudgetsEmpty_);
    empty->setContentsMargins(0, 5, 0, 4);
    empty->setSpacing(10);
    homeMascot_ = new QLabel;
    homeMascot_->setPixmap(QPixmap(QStringLiteral(":/ui/student-mascot.png")));
    homeMascot_->setScaledContents(true);
    homeMascot_->setFixedSize(54, 54);
    empty->addWidget(homeMascot_);
    auto *emptyContent = new QVBoxLayout;
    emptyContent->setSpacing(5);
    activeBudgetsEmptyTitle_ = makeLabel(QString(), 12, true);
    emptyContent->addWidget(activeBudgetsEmptyTitle_);
    addBudgetAction_ = makeButton(QStringLiteral("Add a budget"), true);
    emptyContent->addWidget(addBudgetAction_, 0, Qt::AlignLeft);
    empty->addLayout(emptyContent);
    empty->addStretch();
    budgets->addWidget(activeBudgetsEmpty_);

    auto *budgetColumn = new QWidget;
    auto *budgetCards = new QVBoxLayout(budgetColumn);
    budgetCards->setContentsMargins(0, 0, 0, 0);
    budgetCards->setSpacing(12);
    budgetCards->addWidget(budgetPanel);
    homeColumns_->addWidget(budgetColumn, 6, Qt::AlignTop);

    auto *weeklySpending = new QWidget;
    weeklySpending->setObjectName(QStringLiteral("weeklySpending"));
    weeklySpending->setProperty("pageCard", true);
    auto *weeklyLayout = new QVBoxLayout(weeklySpending);
    weeklyLayout->setContentsMargins(16, 14, 16, 14);
    weeklyLayout->setSpacing(5);

    auto *weeklyHeader = new QHBoxLayout;
    auto *weeklyHeading = new QVBoxLayout;
    weeklyHeading->setSpacing(2);
    weeklyHeading->addWidget(makeLabel(QStringLiteral("Weekly spending"), 17, true));
    weeklySpendingPeriod_ = makeLabel(QString(), 11, false, true);
    weeklySpendingPeriod_->setObjectName(QStringLiteral("weeklySpendingPeriod"));
    weeklySpendingPeriod_->setWordWrap(true);
    weeklyHeading->addWidget(weeklySpendingPeriod_);
    weeklyHeader->addLayout(weeklyHeading);
    weeklySpendingTotal_ = makeLabel(QString(), 11, false, true);
    weeklySpendingTotal_->setObjectName(QStringLiteral("weeklySpendingTotal"));
    weeklySpendingTotal_->setWordWrap(true);
    weeklySpendingTotal_->setAlignment(Qt::AlignRight | Qt::AlignTop);
    weeklyHeader->addWidget(weeklySpendingTotal_, 1, Qt::AlignTop);
    weeklyLayout->addLayout(weeklyHeader);

    weeklySpendingPlot_ = new WeeklySpendingPlot;
    weeklyLayout->addWidget(weeklySpendingPlot_);
    weeklySpendingEmpty_ = makeLabel(QStringLiteral("No spending in the past four weeks."),
                                    11, false, true);
    weeklySpendingEmpty_->setWordWrap(true);
    weeklyLayout->addWidget(weeklySpendingEmpty_);
    budgetCards->addWidget(weeklySpending);

    auto *activityPanel = new QWidget;
    activityPanel->setProperty("pageCard", true);
    auto *activity = new QVBoxLayout(activityPanel);
    activity->setContentsMargins(16, 12, 16, 14);
    activity->setSpacing(0);
    auto *heading = new QHBoxLayout;
    auto *recentTitle = makeLabel(QStringLiteral("Recent transactions"), 17, true);
    recentTitle->setWordWrap(true);
    heading->addWidget(recentTitle);
    heading->addStretch();
    recentExpensesAction_ = new QPushButton;
    recentExpensesAction_->setObjectName(QStringLiteral("recentExpensesAction"));
    recentExpensesAction_->setFlat(true);
    heading->addWidget(recentExpensesAction_);
    activity->addLayout(heading);

    for (auto &expense : recentExpenses_) {
        expense.container = new QWidget;
        expense.container->setProperty("recentExpenseRow", true);
        auto *row = new QHBoxLayout(expense.container);
        row->setContentsMargins(0, 9, 0, 9);
        row->setSpacing(10);
        expense.glyph = new CategoryGlyph;
        row->addWidget(expense.glyph);
        expense.category = makeLabel(QString(), 12);
        expense.category->setTextFormat(Qt::PlainText);
        expense.date = makeLabel(QString(), 11, false, true);
        expense.amount = makeLabel(QString(), 12, true);
        auto *details = new QVBoxLayout;
        details->setSpacing(2);
        details->addWidget(expense.category);
        details->addWidget(expense.date);
        expense.tags = new ExpenseTagStrip;
        expense.tags->setFixedHeight(24);
        details->addWidget(expense.tags);
        row->addLayout(details, 1);
        row->addWidget(expense.amount);
        activity->addWidget(expense.container);
    }
    recentExpensesEmpty_ = makeLabel(QStringLiteral("No expenses yet."), 12, false, true);
    activity->addWidget(recentExpensesEmpty_);
    homeColumns_->addWidget(activityPanel, 5, Qt::AlignTop);
    layout->addLayout(homeColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    return scroll;
}

QWidget *BudgetView::makeBudgetOverviewPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetOverviewPage"));
    auto *layout = makePageLayout(page);

    budgetOverviewBack_ = makeButton(QStringLiteral("← Home"));
    budgetOverviewBack_->setObjectName(QStringLiteral("budgetOverviewBack"));
    budgetOverviewBack_->setAccessibleName(QStringLiteral("Back to Home"));
    budgetOverviewBack_->setFlat(true);
    layout->addWidget(budgetOverviewBack_, 0, Qt::AlignLeft);
    connect(budgetOverviewBack_, &QPushButton::clicked, this, &BudgetView::closeBudgetOverview);
    auto *backShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    backShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(backShortcut, &QShortcut::activated, this, &BudgetView::closeBudgetOverview);

    auto *heading = new QVBoxLayout;
    heading->setSpacing(4);
    budgetOverviewTitle_ = makeLabel(QString(), 23, true);
    budgetOverviewTitle_->setObjectName(QStringLiteral("budgetOverviewTitle"));
    budgetOverviewTitle_->setTextFormat(Qt::PlainText);
    budgetOverviewTitle_->setWordWrap(true);
    heading->addWidget(budgetOverviewTitle_);
    budgetOverviewPeriod_ = makeLabel(QString(), 11, false, true);
    budgetOverviewPeriod_->setWordWrap(true);
    heading->addWidget(budgetOverviewPeriod_);
    layout->addLayout(heading);

    auto *summary = new QWidget;
    summary->setObjectName(QStringLiteral("budgetOverviewSummary"));
    auto *amounts = new QVBoxLayout(summary);
    amounts->setContentsMargins(18, 14, 18, 14);
    amounts->setSpacing(8);
    amounts->addWidget(makeLabel(QStringLiteral("Budget amount"), 12, true));
    budgetOverviewAmount_ = makeLabel(QString(), 30, true);
    budgetOverviewAmount_->setObjectName(QStringLiteral("budgetOverviewAmount"));
    budgetOverviewAmount_->setWordWrap(true);
    amounts->addWidget(budgetOverviewAmount_);

    auto *totals = new QHBoxLayout;
    budgetOverviewSpent_ = makeLabel(QString(), 12, true);
    budgetOverviewSpent_->setObjectName(QStringLiteral("budgetOverviewSpent"));
    budgetOverviewSpent_->setWordWrap(true);
    totals->addWidget(budgetOverviewSpent_);
    budgetOverviewBalance_ = makeLabel(QString(), 12, true);
    budgetOverviewBalance_->setWordWrap(true);
    budgetOverviewBalance_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    totals->addWidget(budgetOverviewBalance_);
    amounts->addLayout(totals);
    layout->addWidget(summary);

    budgetManagement_ = new QWidget;
    auto *actions = new QHBoxLayout(budgetManagement_);
    actions->setContentsMargins(0, 0, 0, 0);
    editBudgetAction_ = makeButton(QStringLiteral("Edit budget"));
    auto *remove = makeButton(QStringLiteral("Delete budget"));
    remove->setProperty("destructive", true);
    actions->addWidget(editBudgetAction_);
    actions->addWidget(remove);
    connect(editBudgetAction_, &QPushButton::clicked, this, [this] { openBudgetEditor(overviewRow_); });
    connect(remove, &QPushButton::clicked, this, [this] { controller_.requestDeleteBudget(overviewRow_); });
    layout->addWidget(budgetManagement_);
    overviewFeedback_ = makeLabel(QString(), 12);
    overviewFeedback_->setWordWrap(true);
    overviewFeedback_->hide();
    layout->addWidget(overviewFeedback_);

    layout->addWidget(makeLabel(QStringLiteral("Transactions"), 17, true));
    budgetOverviewTransactions_ = makeTable(
        {QStringLiteral("Date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    budgetOverviewTransactions_->setObjectName(QStringLiteral("budgetOverviewTransactions"));
    budgetOverviewTransactions_->setAccessibleName(QStringLiteral("Budget transactions"));
    budgetOverviewTransactions_->setAccessibleDescription(QStringLiteral("Newest first."));
    budgetOverviewTransactions_->setSelectionMode(QAbstractItemView::NoSelection);
    alignColumns(budgetOverviewTransactions_, {1});
    auto *columns = budgetOverviewTransactions_->horizontalHeader();
    columns->setMinimumSectionSize(0);
    columns->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    columns->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    columns->moveSection(2, 1);
    budgetOverviewEmpty_ = makeEmptyState(budgetOverviewTransactions_,
        QStringLiteral("No transactions yet"),
        QStringLiteral("Expenses must match the category and dates."));
    layout->addWidget(budgetOverviewTransactions_, 1);
    return page;
}

void BudgetView::openBudgetOverview(int row, QPushButton *source, bool fromBudgets) {
    const auto budget = controller_.budgetDetails(row);
    if (!budget) return;

    overviewRow_ = row;
    budgetManagement_->setVisible(fromBudgets);
    budgetOverviewBack_->setText(fromBudgets ? QStringLiteral("← Budgets") : QStringLiteral("← Home"));
    budgetOverviewBack_->setAccessibleName(fromBudgets ? QStringLiteral("Back to Budgets")
                                                 : QStringLiteral("Back to Home"));
    setInlineMessage(overviewFeedback_, {}, false);
    budgetOverviewSource_ = source;
    budgetOverviewTitle_->setText(budget->category);
    budgetOverviewPeriod_->setText(fromBudgets ? QStringLiteral("%1 · %2 planned per day")
                                               .arg(budget->period, budget->plannedPerDay)
                                         : budget->period);
    budgetOverviewAmount_->setText(budget->totalBudget);
    budgetOverviewSpent_->setText(QStringLiteral("%1 spent").arg(budget->totalSpent));
    budgetOverviewBalance_->setText(budget->balance);
    budgetOverviewBalance_->setProperty("negative", budget->overBudget);
    budgetOverviewBalance_->style()->unpolish(budgetOverviewBalance_);
    budgetOverviewBalance_->style()->polish(budgetOverviewBalance_);
    fillDatedExpenses(budgetOverviewTransactions_, budget->expenses);
    budgetOverviewEmpty_->setVisible(budget->expenses.isEmpty());
    pages_->showPage(budgetOverviewPage_, fromBudgets ? kBudgetEntranceDuration : kNavigationFadeDuration);
    budgetOverviewTransactions_->scrollToTop();
    budgetOverviewBack_->setFocus();
}

void BudgetView::closeBudgetOverview() {
    pages_->showPage(mainPage_);
    if (budgetOverviewSource_) budgetOverviewSource_->setFocus();
    budgetOverviewSource_.clear();
    overviewRow_ = -1;
}

QWidget *BudgetView::makeActiveBudgetRow(const ActiveBudgetRow &budget) {
    auto *widget = new QWidget;
    widget->setProperty("homeBudgetRow", true);
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(0, 6, 0, 8);
    layout->setSpacing(4);

    auto *heading = new QHBoxLayout;
    QString categoryText = budget.category;
    categoryText.replace(QStringLiteral("&"), QStringLiteral("&&"));
    auto *category = new QPushButton(categoryText);
    category->setObjectName(QStringLiteral("homeBudgetLink"));
    category->setFlat(true);
    category->setIcon(category_->itemIcon(category_->findText(budget.category)));
    category->setIconSize(QSize(16, 16));
    category->setAccessibleName(QStringLiteral("View budget overview for %1").arg(budget.category));
    connect(category, &QPushButton::clicked, this, [this, category, row = budget.shownRow] {
        openBudgetOverview(row, category, false);
    });
    heading->addWidget(category, 0, Qt::AlignLeft);
    heading->addStretch();
    auto *amount = makeLabel(budget.balance, 12, true);
    amount->setProperty("negative", budget.overBudget);
    amount->setProperty("warning", budget.nearLimit);
    if (budget.nearLimit) amount->setToolTip(QStringLiteral("Near this budget's limit."));
    heading->addWidget(amount);
    layout->addLayout(heading);

    auto *details = new QHBoxLayout;
    auto *timing = makeLabel(QStringLiteral("%1 · %2").arg(budget.endDate, budget.dailyAllowance),
                             11, false, true);
    timing->setToolTip(QStringLiteral("What is left, spread over the days left including today."));
    details->addWidget(timing);
    details->addStretch();
    details->addWidget(makeLabel(budget.spending, 11, false, true));
    layout->addLayout(details);

    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 4);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    progress->setValue(budget.spendingPercent);
    layout->addWidget(progress);
    return widget;
}

QWidget *BudgetView::makeBudgetsPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("budgetsScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    // Fade only the visible list. Cards stay clickable and keep their scroll position.
    auto *opacity = new QGraphicsOpacityEffect(scroll);
    opacity->setEnabled(false);
    scroll->viewport()->setGraphicsEffect(opacity);
    auto *entrance = new QPropertyAnimation(opacity, "opacity", scroll);
    entrance->setDuration(kBudgetEntranceDuration);
    entrance->setStartValue(0.15);
    entrance->setEndValue(1.0);
    entrance->setEasingCurve(QEasingCurve::OutQuad);
    connect(entrance, &QAbstractAnimation::stateChanged, opacity,
            [opacity](QAbstractAnimation::State state) {
                opacity->setEnabled(state == QAbstractAnimation::Running);
            });
    connect(tabs_, &QTabWidget::currentChanged, scroll, [this, scroll, entrance](int tab) {
        entrance->stop();
        if (tabs_->widget(tab) == scroll && scroll->isVisible() &&
            navigationSettings().value(kAnimateTabChanges, true).toBool() &&
            allowsNavigationAnimation(*scroll))
            entrance->start();
    });
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetsPage"));
    auto *layout = makePageLayout(page);
    layout->setSizeConstraint(QLayout::SetMinimumSize);
    layout->setSpacing(12);
    budgetCards_ = new QVBoxLayout;
    budgetCards_->setSpacing(12);
    layout->addLayout(budgetCards_);
    budgetsEmpty_ = new QWidget;
    budgetsEmpty_->setProperty("pageCard", true);
    auto *empty = new QVBoxLayout(budgetsEmpty_);
    empty->setContentsMargins(20, 20, 20, 20);
    empty->addWidget(makeLabel(QStringLiteral("No budgets yet"), 17, true));
    auto *hint = makeLabel(QStringLiteral("Choose Add budget to set a spending limit."), 12, false, true);
    hint->setWordWrap(true);
    empty->addWidget(hint);
    layout->addWidget(budgetsEmpty_);
    layout->addStretch();
    scroll->setWidget(page);
    return scroll;
}

QPushButton *BudgetView::makeBudgetCard(const BudgetRow &budget, int row, bool showPeriod) {
    auto *card = new BudgetCard;
    card->setObjectName(QStringLiteral("budgetCard"));
    card->setFocusPolicy(Qt::StrongFocus);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    card->setCursor(Qt::PointingHandCursor);
    card->setAccessibleName(budget.category);
    const QString spending = QStringLiteral("%1 of %2 spent").arg(budget.spent, budget.total);
    card->setAccessibleDescription(QStringLiteral("%1. %2. %3. Open budget details.")
                                       .arg(budget.balance, spending, budget.period));
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(17, 13, 17, 14);
    content->setSpacing(7);
    auto *heading = new QHBoxLayout;
    heading->setSpacing(9);
    auto *glyph = new CategoryGlyph;
    glyph->setIcon(category_->itemIcon(category_->findText(budget.category)));
    heading->addWidget(glyph);
    auto *title = makeLabel(budget.category, 15, true);
    title->setTextFormat(Qt::PlainText);
    title->setWordWrap(true);
    heading->addWidget(title, 1);
    heading->addWidget(makeLabel(QStringLiteral("›"), 20, false, true));
    content->addLayout(heading);
    if (showPeriod) content->addWidget(makeLabel(budget.period, 11, false, true));
    auto *balance = makeLabel(budget.balance, 24, true);
    balance->setWordWrap(true);
    balance->setProperty("negative", budget.overBudget);
    balance->setProperty("warning", budget.nearLimit);
    content->addWidget(balance);
    auto *progress = makeSpendingProgress(QStringLiteral("%1 budget used").arg(budget.category), 7);
    progress->setValue(budget.spendingPercent);
    progress->setProperty("negative", budget.overBudget);
    progress->setProperty("warning", budget.nearLimit);
    content->addWidget(progress);
    auto *caption = makeLabel(spending, 12, false, true);
    caption->setWordWrap(true);
    content->addWidget(caption);
    for (auto *child : card->findChildren<QWidget *>())
        child->setAttribute(Qt::WA_TransparentForMouseEvents);
    connect(card, &QPushButton::clicked, this, [this, card, row] { openBudgetOverview(row, card, true); });
    return card;
}

QWidget *BudgetView::makeBudgetEditor() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("budgetEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::cancelBudgetEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::cancelBudgetEditor);
    editorTitle_ = makeLabel(QString(), 23, true);
    layout->addWidget(editorTitle_);
    auto *box = new QWidget;
    box->setProperty("pageCard", true);
    auto *fields = new QVBoxLayout(box);
    fields->setContentsMargins(16, 16, 16, 16);
    fields->setSpacing(12);
    auto *form = makeForm();
    category_ = makeCategoryPicker();
    budgetAmount_ = new QLineEdit;
    budgetAmount_->setProperty("amountField", true);
    budgetAmount_->setPlaceholderText(QStringLiteral("250.00"));
    startDate_ = makeDateEdit(QDate::currentDate());
    endDate_ = makeDateEdit(QDate::currentDate().addMonths(1));
    addField(form, QStringLiteral("Category"), category_);
    addField(form, QStringLiteral("Amount ($)"), budgetAmount_);
    addField(form, QStringLiteral("Start date"), startDate_);
    addField(form, QStringLiteral("End date"), endDate_);
    fields->addLayout(form);
    editorFeedback_ = makeLabel(QString(), 12);
    editorFeedback_->setWordWrap(true);
    fields->addWidget(editorFeedback_);
    saveBudgetAction_ = makeButton(QString(), true);
    fields->addWidget(saveBudgetAction_);
    connect(saveBudgetAction_, &QPushButton::clicked, this, &BudgetView::saveBudget);
    layout->addWidget(box);
    layout->addStretch();
    return page;
}

void BudgetView::openBudgetEditor(int row) {
    const auto form = controller_.budgetForm(row);
    if (row >= 0 && !form) return;
    editingRow_ = row;
    // Some older files have a category outside the current picker.
    const int previous = category_->findData(true);
    if (previous >= 0) category_->removeItem(previous);
    if (form && category_->findText(form->category) < 0)
        category_->addItem(form->category, true);
    category_->setCurrentIndex(form ? category_->findText(form->category) : 0);
    budgetAmount_->setText(form ? form->amount : QString());
    const QDate today = QDate::currentDate();
    startDate_->setDate(form ? form->startDate : today);
    endDate_->setDate(form ? form->endDate : today.addMonths(1));
    editorTitle_->setText(form ? QStringLiteral("Edit budget") : QStringLiteral("Add budget"));
    saveBudgetAction_->setText(form ? QStringLiteral("Save changes") : QStringLiteral("Add budget"));
    setInlineMessage(editorFeedback_, {}, false);
    pages_->showPage(budgetEditorPage_);
    budgetAmount_->setFocus();
    budgetAmount_->selectAll();
}

void BudgetView::cancelBudgetEditor() {
    if (editingRow_ >= 0) {
        pages_->showPage(budgetOverviewPage_);
        editBudgetAction_->setFocus();
    } else {
        pages_->showPage(mainPage_);
        newBudgetAction_->setFocus();
    }
    editingRow_ = -1;
}

QWidget *BudgetView::makeExpenseForm() {
    auto *expenseBox = new QWidget;
    expenseBox->setObjectName(QStringLiteral("expenseSheetForm"));
    auto *expenseLayout = new QVBoxLayout(expenseBox);
    expenseLayout->setContentsMargins(18, 14, 18, 18);
    expenseLayout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Log an expense"), 20, true), 1);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setObjectName(QStringLiteral("cancelExpense"));
    cancel->setFlat(true);
    heading->addWidget(cancel);
    expenseLayout->addLayout(heading);
    connect(cancel, &QPushButton::clicked, this, [this] { expenseSheet_->dismiss(); });

    auto *amountCard = new QWidget;
    amountCard->setObjectName(QStringLiteral("quickExpenseAmountCard"));
    auto *amountLayout = new QVBoxLayout(amountCard);
    amountLayout->setContentsMargins(14, 12, 14, 12);
    amountLayout->setSpacing(3);
    auto *amountLabel = makeLabel(QStringLiteral("Amount"), 11, false, true);
    amountLayout->addWidget(amountLabel);
    auto *amountRow = new QHBoxLayout;
    amountRow->setSpacing(4);
    amountRow->addWidget(makeLabel(QStringLiteral("$"), 29, true, true));
    expenseAmount_ = new QLineEdit;
    expenseAmount_->setObjectName(QStringLiteral("quickExpenseAmount"));
    expenseAmount_->setAccessibleName(QStringLiteral("Amount ($)"));
    expenseAmount_->setPlaceholderText(QStringLiteral("0.00"));
    expenseAmount_->setFixedHeight(44);
    QFont amountFont = expenseAmount_->font();
    amountFont.setPointSize(29);
    amountFont.setBold(true);
    expenseAmount_->setFont(amountFont);
    amountLabel->setBuddy(expenseAmount_);
    amountRow->addWidget(expenseAmount_, 1);
    amountLayout->addLayout(amountRow);
    expenseLayout->addWidget(amountCard);

    expenseCategory_ = makeCategoryPicker();
    expenseDate_ = makeDateEdit(QDate::currentDate());
    auto *fields = makeForm();
    addField(fields, QStringLiteral("Category"), expenseCategory_);
    addField(fields, QStringLiteral("Date"), expenseDate_);
    expenseLayout->addLayout(fields);
    auto *tagsHeading = new QHBoxLayout;
    tagsHeading->addWidget(makeLabel(QStringLiteral("Tags"), 12, true), 1);
    auto *addTag = makeButton(QStringLiteral("Add tag"));
    addTag->setObjectName(QStringLiteral("addExpenseTag"));
    connect(addTag, &QPushButton::clicked, this, &BudgetView::addExpenseTag);
    tagsHeading->addWidget(addTag);
    expenseLayout->addLayout(tagsHeading);
    auto *tagScroll = new QScrollArea;
    tagScroll->setObjectName(QStringLiteral("expenseTagsScroll"));
    tagScroll->setFrameShape(QFrame::NoFrame);
    tagScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    tagScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tagScroll->setWidgetResizable(true);
    tagScroll->setFixedHeight(44);
    expenseTags_ = new QWidget;
    expenseTags_->setObjectName(QStringLiteral("expenseTags"));
    expenseTags_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    expenseTagsLayout_ = new QHBoxLayout(expenseTags_);
    expenseTagsLayout_->setContentsMargins(2, 3, 2, 3);
    expenseTagsLayout_->setSpacing(6);
    tagScroll->setWidget(expenseTags_);
    expenseLayout->addWidget(tagScroll);
    refreshExpenseTags();
    expenseFeedback_ = makeLabel(QString(), 11);
    expenseFeedback_->setObjectName(QStringLiteral("expenseFeedback"));
    expenseFeedback_->setAccessibleDescription(QStringLiteral("Expense status"));
    expenseFeedback_->setWordWrap(true);
    expenseFeedback_->hide();
    expenseLayout->addWidget(expenseFeedback_);

    auto *saveExpenseButton = makeButton(QStringLiteral("Save expense"), true);
    saveExpenseButton->setObjectName(QStringLiteral("saveExpense"));
    saveExpenseButton->setMinimumHeight(44);
    connect(saveExpenseButton, &QPushButton::clicked, this, &BudgetView::saveExpense);
    connect(expenseAmount_, &QLineEdit::returnPressed, this, &BudgetView::saveExpense);
    expenseLayout->addWidget(saveExpenseButton);
    QWidget::setTabOrder(expenseAmount_, expenseCategory_);
    QWidget::setTabOrder(expenseCategory_, expenseDate_);
    QWidget::setTabOrder(expenseDate_, addTag);
    QWidget::setTabOrder(addTag, saveExpenseButton);
    return expenseBox;
}

QWidget *BudgetView::makeExpenseHistoryPage() {
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expenseHistoryPage"));
    auto *layout = makePageLayout(page);

    auto *back = makeButton(QStringLiteral("← Home"));
    back->setProperty("pageBack", true);
    back->setAccessibleName(QStringLiteral("Back to Home"));
    back->setFlat(true);
    layout->addWidget(back, 0, Qt::AlignLeft);
    connect(back, &QPushButton::clicked, this, &BudgetView::closeExpenseHistory);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeExpenseHistory);

    auto *historyBox = new QWidget;
    historyBox->setProperty("pageCard", true);
    auto *history = new QVBoxLayout(historyBox);
    history->setContentsMargins(15, 12, 15, 12);
    history->setSpacing(6);
    history->addWidget(makeLabel(QStringLiteral("Expense history"), 20, true));
    auto *hint = makeLabel(QStringLiteral("Select an expense to edit or delete it."), 11, false, true);
    hint->setWordWrap(true);
    history->addWidget(hint);
    auto *editExpense = makeButton(QStringLiteral("Edit expense"));
    editExpense->setObjectName(QStringLiteral("editExpenseAction"));
    editExpense->setEnabled(false);
    auto *deleteExpense = makeButton(QStringLiteral("Delete expense"));
    deleteExpense->setObjectName(QStringLiteral("deleteExpenseAction"));
    deleteExpense->setProperty("destructive", true);
    deleteExpense->setEnabled(false);
    auto *actions = new QHBoxLayout;
    actions->addWidget(editExpense);
    actions->addWidget(deleteExpense);
    history->addLayout(actions);
    connect(editExpense, &QPushButton::clicked, this, &BudgetView::editSelectedExpense);
    connect(deleteExpense, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteExpense(selectedRow(expensesTable_));
    });

    expensesTable_ = makeTable(
        {QStringLiteral("Category and date"), QStringLiteral("Amount"), QStringLiteral("Tags")});
    expensesTable_->setObjectName(QStringLiteral("expenseHistory"));
    expensesTable_->setAccessibleName(QStringLiteral("Expense history"));
    expensesTable_->horizontalHeader()->hide();
    expensesTable_->horizontalHeader()->setMinimumSectionSize(0);
    expensesTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expensesTable_->verticalHeader()->setDefaultSectionSize(kExpenseHistoryRowHeight);
    alignColumns(expensesTable_, {1});
    expensesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    expensesTable_->horizontalHeader()->moveSection(2, 1);
    expensesTable_->setItemDelegateForColumn(0, new ExpenseHistoryDelegate(expensesTable_));
    expensesEmpty_ = makeEmptyState(expensesTable_, QStringLiteral("No expenses yet"),
                                    QStringLiteral("Save an expense to see it here."));
    history->addWidget(expensesTable_, 1);
    connect(expensesTable_, &QTableWidget::itemSelectionChanged, this,
            [this, editExpense, deleteExpense] {
                const bool selected = selectedRow(expensesTable_) >= 0;
                editExpense->setEnabled(selected);
                deleteExpense->setEnabled(selected);
            });
    connect(expensesTable_, &QTableWidget::cellDoubleClicked, this, &BudgetView::editSelectedExpense);
    layout->addWidget(historyBox, 1);
    historyFeedback_ = new QLabel;
    historyFeedback_->setAccessibleDescription(QStringLiteral("Status"));
    historyFeedback_->setWordWrap(true);
    historyFeedback_->hide();
    layout->addWidget(historyFeedback_);
    QWidget::setTabOrder(back, expensesTable_);
    QWidget::setTabOrder(expensesTable_, editExpense);
    QWidget::setTabOrder(editExpense, deleteExpense);
    return page;
}

void BudgetView::closeExpenseHistory() {
    pages_->showPage(mainPage_);
    recentExpensesAction_->setFocus();
}

void BudgetView::editSelectedExpense() {
    const int row = selectedRow(expensesTable_);
    const auto form = controller_.expenseForm(row);
    if (!form || expenseEditorPage_) return;

    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expenseEditor"));
    auto *layout = makePageLayout(page);
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    cancel->setProperty("pageBack", true);
    layout->addWidget(cancel, 0, Qt::AlignLeft);
    connect(cancel, &QPushButton::clicked, this, &BudgetView::closeExpenseEditor);
    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), page);
    escape->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escape, &QShortcut::activated, this, &BudgetView::closeExpenseEditor);
    layout->addWidget(makeLabel(QStringLiteral("Edit expense"), 23, true));

    auto *card = new QWidget;
    card->setProperty("pageCard", true);
    auto *content = new QVBoxLayout(card);
    content->setContentsMargins(16, 16, 16, 16);
    content->setSpacing(12);
    auto *fields = makeForm();
    auto *amount = new QLineEdit;
    amount->setProperty("amountField", true);
    amount->setMaxLength(std::numeric_limits<int>::max());
    amount->setText(form->amount);
    auto *category = makeCategoryPicker();
    category->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (int i = 0; i < category->count(); ++i) category->setItemData(i, category->itemText(i));
    // Preserve stored categories outside the picker, including the empty legacy value.
    if (!form->category.isEmpty() && category->findData(form->category) < 0)
        category->addItem(form->category, form->category);
    category->addItem(form->category == QStringLiteral("Uncategorized") ? QStringLiteral("No category")
                                                                        : QStringLiteral("Uncategorized"),
                      QStringLiteral(""));
    category->setCurrentIndex(category->findData(form->category));
    auto *date = makeDateEdit(form->date);
    date->setDateRange(qMin(date->minimumDate(), form->date), qMax(date->maximumDate(), form->date));
    date->setDate(form->date);
    addField(fields, QStringLiteral("Amount ($)"), amount);
    addField(fields, QStringLiteral("Category"), category);
    addField(fields, QStringLiteral("Date"), date);
    content->addLayout(fields);
    expenseEditFeedback_ = makeLabel(QString(), 12);
    expenseEditFeedback_->setWordWrap(true);
    expenseEditFeedback_->hide();
    content->addWidget(expenseEditFeedback_);
    auto *save = makeButton(QStringLiteral("Save changes"), true);
    content->addWidget(save);
    connect(save, &QPushButton::clicked, page, [this, row, amount, date, category] {
        controller_.updateExpense(row, amount->text(), date->date(), category->currentData().toString());
    });
    connect(amount, &QLineEdit::returnPressed, save, &QPushButton::click);
    layout->addWidget(card);
    layout->addStretch();
    expenseEditorPage_ = page;
    pages_->addWidget(page);
    pages_->showPage(page);
    amount->setFocus();
    amount->selectAll();
}

void BudgetView::closeExpenseEditor() {
    pages_->showPage(expenseHistoryPage_);
    pages_->removeWidget(expenseEditorPage_);
    expenseEditorPage_->deleteLater();
    expenseEditorPage_ = nullptr;
    expenseEditFeedback_ = nullptr;
    expensesTable_->setFocus();
}

void BudgetView::openExpenseSheet(QWidget *source) {
    setInlineMessage(expenseFeedback_, {}, false);
    QRect bounds = rect();
    bounds.setTop(pages_->y());
    expenseSheet_->setGeometry(bounds);
    expenseSheet_->open(source, expenseAmount_);
}

void BudgetView::applyAppearance() {
    const QPalette colors = QApplication::palette();
    appearancePalette_ = colors;
    // Drop resolved stylesheet colors before applying a changed system palette.
    setStyleSheet(QString());
    const bool dark = colors.color(QPalette::Window).lightness() < 128;
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    const QColor accent = colors.color(QPalette::Active, QPalette::Accent);
#else
    const QColor accent = colors.color(QPalette::Active, QPalette::Highlight);
#endif
    const QColor canvas(dark ? "#151518" : "#f2f2f7");
    const QColor card(dark ? "#222226" : "#ffffff");
    const QColor grid(dark ? "#414148" : "#dcdce3");
    const QColor muted(dark ? "#b5b5bf" : "#60606b");
    QPalette windowPalette = colors;
    windowPalette.setColor(QPalette::Window, canvas);
    setPalette(windowPalette);
    weeklySpendingPlot_->setColors(accent, grid, muted);
    static_cast<NavigationTabBar *>(tabs_->tabBar())->setCapsuleColors(card, grid);

    QString style = QStringLiteral(R"(
        QLabel[muted="true"] { color: @muted; }
        QLabel[negative="true"], QLabel[error="true"] { color: @negative; }
        QLabel[warning="true"] { color: @warning; }
        QTabWidget#navigationTabs::pane { background: @canvas; border: none; }
        QTabWidget#navigationTabs::tab-bar { alignment: center; }
        QScrollArea#homeScroll, QScrollArea#budgetsScroll, QWidget#homePage, QWidget#budgetsPage,
        QScrollArea#analyticsScroll, QWidget#analyticsContent, QDialog#settingsSheet { background: @canvas; border: none; }
        QScrollArea#homeScroll QScrollBar:vertical, QScrollArea#budgetsScroll QScrollBar:vertical {
            background: @canvas; width: 7px; margin: 2px 0; border: none;
        }
        QScrollArea#homeScroll QScrollBar::handle:vertical, QScrollArea#budgetsScroll QScrollBar::handle:vertical {
            background: @scrollThumb; min-height: 26px; border-radius: 3px;
        }
        QScrollArea#homeScroll QScrollBar::add-line:vertical, QScrollArea#homeScroll QScrollBar::sub-line:vertical,
        QScrollArea#budgetsScroll QScrollBar::add-line:vertical, QScrollArea#budgetsScroll QScrollBar::sub-line:vertical {
            height: 0;
        }
        QScrollArea#homeScroll QScrollBar::add-page:vertical, QScrollArea#homeScroll QScrollBar::sub-page:vertical,
        QScrollArea#budgetsScroll QScrollBar::add-page:vertical, QScrollArea#budgetsScroll QScrollBar::sub-page:vertical {
            background: @canvas;
        }
        QFrame#categoryGlyph { background: @fill; border: none; border-radius: 10px; }
        QScrollArea#expenseSheetPanel {
            background: @card; border: 1px solid @grid; border-radius: @sheetRadius;
        }
        QWidget#expenseSheetForm { background: @card; }
        QScrollArea#expenseTagsScroll { background: transparent; border: none; }
        QLabel#expenseTagBubble, QPushButton#expenseTagPill {
            background: @tagFill; color: @tagInk; border: 1px solid transparent;
            border-radius: 10px; padding: 0 5px; min-height: 0;
        }
        QPushButton#expenseTagPill:hover { border-color: @tagInk; }
        QPushButton#expenseTagPill:focus { border-color: @link; }
        QPushButton#budgetCard {
            background: @card; border: 1px solid @grid; border-radius: 15px; padding: 0;
        }
        QPushButton#budgetCard:hover { border-color: @scrollThumb; }
        QPushButton#budgetCard:focus { border: 2px solid @link; }
        QPushButton#budgetCard:pressed { background: @fill; }
        QPushButton#budgetCard QFrame#categoryGlyph { background: transparent; }
        QPushButton#budgetCard QProgressBar { border-radius: 3px; }
        QPushButton#newBudgetAction {
            color: @link; background: transparent; border: 1px solid transparent;
            font-weight: 600; padding: 0 6px;
        }
        QPushButton#newBudgetAction:hover { text-decoration: underline; }
        QPushButton#newBudgetAction:focus { border-color: @link; }
        QWidget[pageCard="true"] { background: @card; border-radius: 16px; }
        QWidget#balanceCard, QWidget#budgetOverviewSummary { background: @hero; border-radius: 18px; }
        QWidget#balanceCard QLabel, QWidget#budgetOverviewSummary QLabel { color: #ffffff; }
        QWidget#balanceCard QLabel[muted="true"] { color: #cbd6e8; }
        QWidget#balanceCard QLabel[negative="true"], QWidget#budgetOverviewSummary QLabel[negative="true"] {
            color: #ffa8a3;
        }
        QWidget#quickExpenseAmountCard { background: @fill; border-radius: 12px; }
        QWidget[recentExpenseRow="true"] { border-bottom: 1px solid @grid; }
        QProgressBar#homeSpendingProgress { background: @fill; border: none; border-radius: 2px; }
        QProgressBar#homeSpendingProgress::chunk { background: @accent; border-radius: 2px; }
        QWidget#balanceCard QProgressBar { background: #465670; border-radius: 3px; }
        QWidget#balanceCard QProgressBar::chunk { background: #8bbaff; border-radius: 3px; }
        QProgressBar#homeSpendingProgress[negative="true"]::chunk { background: @negative; }
        QWidget#balanceCard QProgressBar[negative="true"]::chunk { background: #ffa8a3; }
        QProgressBar#homeSpendingProgress[warning="true"]::chunk { background: @warning; }
        QTabBar#mainNavigation::tab {
            height: 34px; padding: 0 14px; margin: 9px 0;
            color: @muted; background: transparent; font-weight: 600;
            border: 1px solid transparent; border-radius: 18px;
        }
        QTabBar#mainNavigation::tab:first { margin-left: 8px; margin-right: 6px; }
        QTabBar#mainNavigation::tab:last { margin-left: 6px; margin-right: 8px; }
        QTabBar#mainNavigation::tab:disabled { width: 44px; height: 44px; padding: 0; margin: 4px 0; }
        QTabBar#mainNavigation::tab:hover:!selected { background: @fill; }
        QTabBar#mainNavigation::tab:selected { background: @tint; color: @link; }
        QTabBar#mainNavigation::tab:selected:focus { border-color: @link; }
        QToolButton#settingsGear {
            background: @card; color: palette(text); padding: 0; font-size: 23px;
            border: 1px solid @grid; border-radius: 22px;
        }
        QToolButton#settingsGear:hover { background: @fill; }
        QToolButton#settingsGear:focus { border: 2px solid @accent; }
        QToolButton#settingsGear:pressed { background: @grid; }
        QToolButton#quickExpenseButton {
            font-size: 26px; font-weight: 500; padding: 0;
            background: @accent; color: @onAccent; border: 2px solid @accent; border-radius: 22px;
        }
        QToolButton#quickExpenseButton:hover { background: @hover; }
        QToolButton#quickExpenseButton:focus { border-color: @onAccent; }
        QToolButton#quickExpenseButton:pressed { background: @pressed; }
        QLineEdit[amountField="true"], QComboBox, QDateEdit {
            background: @fill; color: palette(text);
            border: 1px solid @fill; border-radius: 9px; padding: 0 10px;
        }
        QComboBox, QDateEdit { padding-right: 25px; }
        QComboBox::drop-down, QDateEdit::drop-down {
            subcontrol-origin: padding; subcontrol-position: top right; width: 25px; border: none;
        }
        QComboBox::down-arrow, QDateEdit::down-arrow {
            image: url(:/ui/chevron-down.png); width: 12px; height: 12px;
        }
        QLineEdit[amountField="true"]:focus, QComboBox:focus, QDateEdit:focus { border-color: @accent; }
        QLineEdit#quickExpenseAmount {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 6px; padding: 0 3px;
        }
        QLineEdit#quickExpenseAmount:focus { border-color: @accent; }
        QPushButton {
            background: @fill; color: palette(text); border: 1px solid @fill;
            border-radius: 9px; padding: 0 10px;
        }
        QPushButton:hover { border-color: @grid; }
        QPushButton:focus { border: 2px solid @accent; }
        QPushButton:pressed { background: @grid; }
        QPushButton[primary="true"] {
            background: @accent; color: @onAccent; border-color: @accent; font-weight: 600;
        }
        QPushButton[primary="true"]:hover { background: @hover; }
        QPushButton[primary="true"]:pressed { background: @pressed; }
        QPushButton[primary="true"]:focus { border: 2px solid @onAccent; }
        QPushButton:disabled { color: @disabled; background: @fill; border-color: @fill; }
        QPushButton#recentExpensesAction, QPushButton#homeBudgetLink, QPushButton#budgetOverviewBack,
        QPushButton[pageBack="true"], QPushButton#cancelExpense {
            min-height: 28px; color: @link; background: none; border: 1px solid transparent; padding: 0 2px;
        }
        QPushButton#homeBudgetLink { font-size: 13pt; font-weight: 600; text-align: left; }
        QPushButton#recentExpensesAction:hover, QPushButton#homeBudgetLink:hover,
        QPushButton#budgetOverviewBack:hover, QPushButton[pageBack="true"]:hover,
        QPushButton#cancelExpense:hover { text-decoration: underline; }
        QPushButton#recentExpensesAction:focus, QPushButton#homeBudgetLink:focus,
        QPushButton#budgetOverviewBack:focus, QPushButton[pageBack="true"]:focus,
        QPushButton#cancelExpense:focus { border-color: @accent; }
        QFrame#settingsDivider { background: @grid; border: none; }
        QPushButton#exportCsvAction, QPushButton#deleteDataAction {
            background: @card; text-align: left; padding: 0 15px; border-radius: 12px;
        }
        QPushButton#exportCsvAction { color: @link; }
        QPushButton#deleteDataAction, QPushButton[destructive="true"]:enabled { color: @negative; }
        QPushButton#exportCsvAction:pressed, QPushButton#deleteDataAction:pressed { background: @fill; }
        QTableWidget {
            border: 1px solid @grid; border-radius: 10px; background: @card;
            selection-background-color: @tint; selection-color: palette(text);
        }
        QTableWidget::item { padding: 5px 6px; border: none; border-bottom: 1px solid @grid; }
        QTableWidget#expenseHistory { border: none; }
        QTableWidget#expenseHistory::item { padding: 0 6px; }
        QHeaderView::section {
            background: @card; color: @muted;
            border: none; border-bottom: 1px solid @grid; padding: 7px 6px;
        }
    )");
    style.replace("@tagFill", dark ? "#2d3948" : "#eaf0f6");
    style.replace("@tagInk", dark ? "#c0d1e2" : "#425b72");
    style.replace("@muted", muted.name());
    style.replace("@card", card.name());
    style.replace("@canvas", canvas.name());
    style.replace("@grid", grid.name());
    style.replace("@scrollThumb", dark ? "#67676f" : "#aaaab3");
    style.replace("@fill", dark ? "#323237" : "#ededf2");
    style.replace("@hero", dark ? "#212e45" : "#192a46");
    style.replace("@negative", negativeColor().name());
    style.replace("@warning", warningColor().name());
    style.replace("@accent", accent.name());
    style.replace("@onAccent", textOnAccent(accent));
    style.replace("@hover", accent.lighter(105).name());
    style.replace("@pressed", accent.darker(112).name());
    style.replace("@link", dark ? "#95c1ff" : "#1158b3");
    style.replace("@tint", dark ? "#293a55" : "#e8f0fc");
    style.replace("@disabled", dark ? "#a0a0aa" : "#747480");
    style.replace("@sheetRadius", QString::number(kSheetRadius) + "px");
    setStyleSheet(style);
}

void BudgetView::changeEvent(QEvent *event) {
    QWidget::changeEvent(event);
    if ((event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::ApplicationPaletteChange) &&
        appearancePalette_ != QApplication::palette())
        applyAppearance();
}

void BudgetView::mousePressEvent(QMouseEvent *event) {
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    auto *handle = windowHandle();
    // With the title bar blended into the window, the empty header sends its clicks to Qt.
    if (event->button() == Qt::LeftButton && handle && !isFullScreen()
        && handle->flags().testFlag(Qt::ExpandedClientAreaHint)
        && event->position().y() < pages_->y() && handle->startSystemMove()) {
        event->accept();
        return;
    }
#endif
    QWidget::mousePressEvent(event);
}

void BudgetView::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    updateResponsiveLayout(event->size().width());
    if (expenseSheet_ && expenseSheet_->isVisible()) {
        QRect bounds = rect();
        bounds.setTop(pages_->y());
        expenseSheet_->setGeometry(bounds);
    }
}

void BudgetView::updateResponsiveLayout(int width) {
    if (!homeColumns_) return;

    const bool compact = width < 660;
    const auto direction = compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (homeColumns_->direction() == direction) return;
    homeSummary_->setDirection(direction);
    homeSummary_->setStretch(0, compact ? 0 : 1);
    homeSummary_->setStretch(1, compact ? 0 : 1);
    homeColumns_->setDirection(direction);
    homeColumns_->setStretch(0, compact ? 0 : 6);
    homeColumns_->setStretch(1, compact ? 0 : 5);
}

void BudgetView::saveBudget() {
    if (editingRow_ < 0)
        controller_.createBudget(category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
    else
        controller_.updateBudget(editingRow_, category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date());
}

void BudgetView::saveExpense() {
    if (!expenseSheet_->acceptsInput()) return;
    if (controller_.addExpense(expenseAmount_->text(), expenseDate_->date(),
                               expenseCategory_->currentText(), pendingExpenseTags_)) {
        pendingExpenseTags_.clear();
        refreshExpenseTags();
        expenseAmount_->clear();
        setInlineMessage(feedback_, expenseFeedback_->text(), expenseFeedback_->property("error").toBool());
        expenseSheet_->dismiss();
    } else {
        expenseAmount_->setFocus();
    }
}

void BudgetView::addExpenseTag() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Add tag"));
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(QStringLiteral("Tag name"), &dialog));
    auto *input = new QLineEdit(&dialog);
    input->setObjectName(QStringLiteral("expenseTagInput"));
    input->setMaxLength(ExpenseTagRules::maxLength);
    input->setPlaceholderText(QStringLiteral("e.g. textbook"));
    input->setAccessibleDescription(QStringLiteral("Tag name, up to 32 characters."));
    layout->addWidget(input);
    auto *tagFeedback = makeLabel(QString(), 11);
    tagFeedback->setObjectName(QStringLiteral("expenseTagFeedback"));
    tagFeedback->setAccessibleDescription(QStringLiteral("Tag validation message"));
    layout->addWidget(tagFeedback);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = makeButton(QStringLiteral("Cancel"));
    auto *add = makeButton(QStringLiteral("Add"), true);
    buttons->addWidget(cancel);
    buttons->addWidget(add);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(add, &QPushButton::clicked, &dialog, [this, &dialog, input, tagFeedback] {
        const QString tag = input->text().trimmed();
        if (tag.isEmpty()) {
            setInlineMessage(tagFeedback, QStringLiteral("Enter a tag name."), true);
            input->setFocus();
            return;
        }
        if (pendingExpenseTags_.contains(tag, Qt::CaseInsensitive)) {
            setInlineMessage(tagFeedback, QStringLiteral("That tag has already been added."), true);
            input->setFocus();
            return;
        }
        dialog.accept();
    });
    connect(input, &QLineEdit::returnPressed, add, &QPushButton::click);
    connect(input, &QLineEdit::textChanged, tagFeedback, [tagFeedback] {
        setInlineMessage(tagFeedback, {}, false);
    });
    input->setFocus();

    if (dialog.exec() != QDialog::Accepted) return;
    const QString tag = input->text().trimmed();
    pendingExpenseTags_.append(tag);
    setInlineMessage(expenseFeedback_, {}, false);
    refreshExpenseTags();
}

void BudgetView::refreshExpenseTags() {
    while (QLayoutItem *item = expenseTagsLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (pendingExpenseTags_.isEmpty()) {
        auto *empty = makeLabel(QStringLiteral("No tags added"), 11, false, true);
        expenseTagsLayout_->addWidget(empty);
    } else {
        for (const QString &tag : pendingExpenseTags_) {
            auto *bubble = makeLabel(tag, 11);
            bubble->setTextFormat(Qt::PlainText);
            bubble->setFixedHeight(22);
            bubble->setObjectName(QStringLiteral("expenseTagBubble"));
            bubble->setAccessibleName(QStringLiteral("Tag: %1").arg(tag));
            bubble->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
            expenseTagsLayout_->addWidget(bubble);
        }
    }
    expenseTagsLayout_->addStretch();
    expenseTags_->adjustSize();
    expenseTags_->setFixedHeight(44);
}

void BudgetView::showHome(const BudgetScreen &screen) {
    totalBudget_->setText(QStringLiteral("%1 budgeted").arg(screen.totalBudget));
    totalSpending_->setText(QStringLiteral("%1 spent").arg(screen.totalSpending));
    remaining_->setText(screen.remaining);
    dailyAllowance_->setText(
        QStringLiteral("You can spend %1 across active budgets").arg(screen.dailyAllowance));
    dailyAllowance_->setVisible(!screen.dailyAllowance.isEmpty());
    const bool overBudget = screen.remaining.startsWith(QLatin1Char('-'));
    for (QWidget *widget : std::array<QWidget *, 2>{remaining_, spendingProgress_}) {
        widget->setProperty("negative", overBudget);
        widget->style()->unpolish(widget);
        widget->style()->polish(widget);
    }
    spendingProgress_->setValue(screen.spendingPercent);

    while (auto *item = activeBudgetRows_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    for (const ActiveBudgetRow &budget : screen.activeBudgets)
        activeBudgetRows_->addWidget(makeActiveBudgetRow(budget));
    const bool noBudgets = screen.budgets.isEmpty();
    activeBudgetsEmpty_->setVisible(screen.activeBudgets.isEmpty());
    activeBudgetsEmptyTitle_->setText(noBudgets ? QStringLiteral("No budgets yet.")
                                              : QStringLiteral("No active budgets."));
    homeMascot_->setVisible(noBudgets);

    const auto &weekly = screen.weeklySpending;
    weeklySpendingPeriod_->setText(weekly.period);
    weeklySpendingTotal_->setText(QStringLiteral("%1 total").arg(weekly.total));
    weeklySpendingPlot_->setSpending(weekly);
    weeklySpendingPlot_->setVisible(weekly.hasSpending);
    weeklySpendingEmpty_->setVisible(!weekly.hasSpending);

    const bool noExpenses = screen.expenses.isEmpty();
    recentExpensesEmpty_->setVisible(noExpenses);
    recentExpensesAction_->setText(noExpenses ? QStringLiteral("Log your first expense")
                                              : QStringLiteral("View all"));
    recentExpensesAction_->setAccessibleName(noExpenses ? recentExpensesAction_->text()
                                                         : QStringLiteral("View all transactions"));
    for (qsizetype index = 0; index < static_cast<qsizetype>(recentExpenses_.size()); ++index) {
        auto &row = recentExpenses_[index];
        const bool hasExpense = index < screen.expenses.size();
        row.container->setVisible(hasExpense);
        if (hasExpense) {
            const auto &expense = screen.expenses.at(index);
            row.glyph->setIcon(category_->itemIcon(category_->findText(expense.category)));
            row.category->setText(expense.category);
            row.date->setText(expense.date);
            row.tags->setExpense(expense);
            row.tags->setVisible(!expense.tags.isEmpty());
            row.amount->setText(expense.amount);
        }
    }
}

void BudgetView::showDateChange(const BudgetScreen &screen) {
    // The weekly chart, active budgets and allowance can all change overnight.
    showHome(screen);
    analytics_->showAnalytics(screen.analytics);
}

void BudgetView::showScreen(const BudgetScreen &screen) {
    // A refreshed history can put a different expense at the row being edited.
    if (expenseEditorPage_) closeExpenseEditor();
    // Edits and deletes can change which budget a row index refers to.
    if (pages_->currentWidget() == budgetOverviewPage_ || pages_->currentWidget() == budgetEditorPage_) {
        pages_->showPage(mainPage_);
        if (newBudgetAction_->isVisible()) newBudgetAction_->setFocus();
    }
    overviewRow_ = -1;
    editingRow_ = -1;
    budgetOverviewSource_.clear();
    showDateChange(screen);
    while (auto *item = budgetCards_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QHash<QString, int> categoryCounts;
    for (const auto &budget : screen.budgets) ++categoryCounts[budget.category.toCaseFolded()];
    for (int row = 0; row < screen.budgets.size(); ++row) {
        const auto &budget = screen.budgets.at(row);
        const bool repeatedCategory = categoryCounts.value(budget.category.toCaseFolded()) > 1;
        budgetCards_->addWidget(makeBudgetCard(budget, row, repeatedCategory));
    }
    expensesTable_->setRowCount(screen.expenses.size());
    QFont amountFont = expensesTable_->font();
    amountFont.setBold(true);
    for (int row = 0; row < screen.expenses.size(); ++row) {
        const ExpenseRow &expense = screen.expenses.at(row);
        fillRow(expensesTable_, row, {expense.category, expense.amount, QString()});
        auto *category = expensesTable_->item(row, 0);
        category->setData(Qt::UserRole, expense.date);
        const QString description = QStringLiteral("%1, %2").arg(expense.category, expense.date);
        category->setData(Qt::AccessibleTextRole, description);
        category->setToolTip(description);
        auto *amount = expensesTable_->item(row, 1);
        amount->setFont(amountFont);
        amount->setToolTip(expense.amount);
        setExpenseTags(expensesTable_, row, expense);
    }

    // Rows may have moved or gone, so a delete must not act on a stale highlight. This runs after
    // the refill because shrinking a table makes Qt re-select a row near the current one; clear()
    // drops that current index too, and the selection signals reset the delete actions.
    expensesTable_->selectionModel()->clear();
    budgetsEmpty_->setVisible(screen.budgets.isEmpty());
    expensesEmpty_->setVisible(screen.expenses.isEmpty());
    expensesTable_->setAccessibleDescription(screen.expenses.isEmpty()
        ? QStringLiteral("No expenses yet. Use the entry form to log one.")
        : QStringLiteral("Newest first. Select an expense to edit or delete it."));
}

void BudgetView::showMessage(const QString &text, bool isError) {
    if (expenseEditorPage_) {
        setInlineMessage(expenseEditFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetEditorPage_) {
        setInlineMessage(editorFeedback_, text, isError);
    } else if (pages_->currentWidget() == budgetOverviewPage_) {
        setInlineMessage(overviewFeedback_, text, isError);
    } else if (expenseSheet_->acceptsInput()) {
        setInlineMessage(expenseFeedback_, text, isError);
        expenseSheet_->positionPanel();
    } else {
        setInlineMessage(pages_->currentWidget() == expenseHistoryPage_ ? historyFeedback_ : feedback_,
                         text, isError);
    }
}

void BudgetView::askBudgetConflict(const QString &message) {
    // Queued so the controller's createBudget has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showBudgetConflict(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showBudgetConflict(const QString &message) {
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Budget already exists"));
    box.setText(message);
    QPushButton *update = box.addButton(QStringLiteral("Update existing budget"), QMessageBox::AcceptRole);
    QPushButton *another = box.addButton(QStringLiteral("Choose another category"), QMessageBox::ActionRole);
    QPushButton *cancel = box.addButton(QStringLiteral("Cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(update);
    box.setEscapeButton(cancel);
    box.exec();

    // Closing the box without a button counts as Cancel.
    const QAbstractButton *clicked = box.clickedButton();
    if (clicked == update) {
        controller_.resolveBudgetConflict(ConflictChoice::UpdateExisting);
    } else if (clicked == another) {
        controller_.resolveBudgetConflict(ConflictChoice::ChooseAnotherCategory);
        category_->setFocus();
    } else {
        controller_.resolveBudgetConflict(ConflictChoice::Cancel);
    }
}

void BudgetView::askDeleteConfirmation(const QString &message) {
    // Queued so the controller's requestDelete has returned before the box's event loop starts.
    QMetaObject::invokeMethod(this, [this, message] { showDeleteConfirmation(message); },
                              Qt::QueuedConnection);
}

void BudgetView::showDeleteConfirmation(const QString &message) {
    const bool remove = confirmDeletion(this, QStringLiteral("Confirm delete"), message,
                                        QStringLiteral("Delete"));
    controller_.resolveDelete(remove ? DeleteChoice::Delete : DeleteChoice::Cancel);
}

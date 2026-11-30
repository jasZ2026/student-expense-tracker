#include "BudgetView.h"

#include <QApplication>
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
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImage>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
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
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QToolTip>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWindow>

#include <cmath>
#include <utility>

#ifdef Q_OS_MACOS
bool macOSPrefersReducedMotion();
#endif

namespace {
const QString kDateFormat = QStringLiteral("MMM d, yyyy");
const QString kAnimateTabChanges = QStringLiteral("navigation/animateTabChanges");
const QString kAppearance = QStringLiteral("appearance/colorScheme");
constexpr int kNavigationFadeDuration = 140;
constexpr int kExpenseHistoryRowHeight = 48;
constexpr int kVisibleExpenseHistoryRows = 6;
// Budgets table columns hidden in a compact window.
constexpr int kPeriodColumn = 4;
constexpr int kPlannedPerDayColumn = 5;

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

protected:
    bool event(QEvent *event) override {
        switch (event->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::HoverLeave:
            // The side tabs paint beyond their hit rectangles.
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
        const qreal scale = devicePixelRatioF();
        QImage frame(size() * scale, QImage::Format_ARGB32_Premultiplied);
        frame.setDevicePixelRatio(scale);
        frame.fill(Qt::transparent);
        {
            QPainter painter(&frame);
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
        constexpr int overlap = 5;
        for (int index : {0, 2}) {
            QStyleOptionTab label;
            initStyleOption(&label, index);
            QStyleOptionTab shape(label);
            // Extend the backgrounds toward the center without moving labels or click targets.
            const bool extendsRight = (index == 0) != isRightToLeft();
            if (extendsRight)
                shape.rect.setRight(shape.rect.right() + overlap);
            else
                shape.rect.setLeft(shape.rect.left() - overlap);
            style()->drawControl(QStyle::CE_TabBarTabShape, &shape, &painter, this);
            style()->drawControl(QStyle::CE_TabBarTabLabel, &label, &painter, this);
        }

        // Keep the expense circle in front when either of the side tabs is selected.
        QStyleOptionTab expense;
        initStyleOption(&expense, 1);
        style()->drawControl(QStyle::CE_TabBarTab, &expense, &painter, this);
    }

    QVariantAnimation selectionFade_;
    QImage outgoingFrame_;
    QImage displayedFrame_;
    bool selectionFadeEnabled_ = true;
};

class NavigationTabs : public QTabWidget {
public:
    NavigationTabs() {
        auto *bar = new NavigationTabBar;
        bar->setDrawBase(false);
        setTabBar(bar);
    }

    void addSettings(BudgetController &controller) {
        auto *gear = new QToolButton;
        gear->setObjectName(QStringLiteral("settingsGear"));
        gear->setText(QStringLiteral("⚙︎"));
        gear->setAccessibleName(QStringLiteral("Settings"));
        gear->setToolTip(QStringLiteral("Settings"));
        gear->setFocusPolicy(Qt::StrongFocus);
        gear->setFixedSize(32, 32);

        auto *trailingCorner = new QWidget;
        auto *trailingLayout = new QHBoxLayout(trailingCorner);
        trailingLayout->setContentsMargins(0, 4, 16, 0);
        trailingLayout->addWidget(gear, 0, Qt::AlignVCenter);
        setCornerWidget(trailingCorner, Qt::TopRightCorner);

        // Reserve the same width at the other edge to keep the tab group centered.
        auto *leadingCorner = new QWidget;
        auto *leadingLayout = new QHBoxLayout(leadingCorner);
        leadingLayout->setContentsMargins(16, 4, 0, 0);
        auto *spacer = new QWidget;
        spacer->setFixedSize(gear->size());
        leadingLayout->addWidget(spacer);
        setCornerWidget(leadingCorner, Qt::TopLeftCorner);

        auto *sheet = makeSettingsSheet(static_cast<NavigationTabBar *>(tabBar()), controller);
        connect(gear, &QToolButton::clicked, sheet, &QDialog::open);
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
        layout->setContentsMargins(24, 20, 24, 20);
        layout->setSpacing(14);

        auto *heading = new QLabel(QStringLiteral("Settings"));
        QFont headingFont = heading->font();
        headingFont.setPointSize(16);
        headingFont.setBold(true);
        heading->setFont(headingFont);
        auto *header = new QHBoxLayout;
        header->addWidget(heading, 1);
        auto *done = new QPushButton(QStringLiteral("Done"));
        done->setProperty("primary", true);
        done->setFixedHeight(32);
        done->setDefault(true);
        connect(done, &QPushButton::clicked, sheet, &QDialog::accept);
        header->addWidget(done);
        layout->addLayout(header);

        auto *appearance = new QComboBox;
        appearance->setObjectName(QStringLiteral("settingsAppearance"));
        appearance->setAccessibleName(QStringLiteral("Appearance"));
        appearance->setFixedHeight(32);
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
        layout->addLayout(appearanceRow);

        auto *animate = new QCheckBox(QStringLiteral("Animate navigation"));
        animate->setChecked(settings_.value(kAnimateTabChanges, true).toBool());
        bar->setSelectionFadeEnabled(animate->isChecked());
        connect(animate, &QCheckBox::toggled, bar, [this, bar](bool enabled) {
            settings_.setValue(kAnimateTabChanges, enabled);
            bar->setSelectionFadeEnabled(enabled);
        });
        layout->addWidget(animate);

        auto *divider = new QFrame;
        divider->setObjectName(QStringLiteral("settingsDivider"));
        divider->setFixedHeight(1);
        layout->addWidget(divider);

        auto *status = new QLabel;
        status->setObjectName(QStringLiteral("settingsStatus"));
        status->setTextFormat(Qt::PlainText);
        status->setWordWrap(true);
        status->hide();
        connect(sheet, &QDialog::finished, status, [status] { setInlineMessage(status, {}, false); });

        auto *exportButton = new QPushButton(QStringLiteral("Export CSV"));
        exportButton->setObjectName(QStringLiteral("exportCsvAction"));
        exportButton->setFixedHeight(32);
        exportButton->setAutoDefault(false);
        layout->addWidget(exportButton, 0, Qt::AlignLeft);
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
        remove->setFixedHeight(32);
        remove->setAutoDefault(false);
        layout->addWidget(remove, 0, Qt::AlignLeft);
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
    label->setFixedWidth(76);
    label->setBuddy(field);
    field->setFixedHeight(32);
    field->setAccessibleName(text);
    form->addRow(label, field);
}

QPushButton *makeButton(const QString &text, bool primary = false) {
    auto *button = new QPushButton(text);
    button->setFixedHeight(32);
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
    picker->addItems({QStringLiteral("Meal plan"), QStringLiteral("Groceries"),
                      QStringLiteral("Dining out"), QStringLiteral("Transport"),
                      QStringLiteral("School supplies"), QStringLiteral("Other")});
    return picker;
}

QTableWidget *makeTable(const QStringList &headers) {
    auto *table = new QTableWidget(0, headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->horizontalHeader()->setMinimumSectionSize(100);
    table->horizontalHeader()->setHighlightSections(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(34);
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

void fillDatedExpenses(QTableWidget *table, const QVector<ExpenseRow> &expenses) {
    table->setRowCount(expenses.size());
    for (int index = 0; index < expenses.size(); ++index) {
        const auto &expense = expenses.at(index);
        fillRow(table, index, {expense.date, expense.amount});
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
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    return layout;
}
}  // namespace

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
            painter.setPen(grid_);
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(muted_);
            const QRectF label(0, y - labelHeight / 2, plot.left() - 8, labelHeight);
            painter.drawText(label, Qt::AlignRight | Qt::AlignVCenter,
                             metrics.elidedText(ticks.at(index), Qt::ElideRight, int(label.width())));
        }

        painter.setRenderHint(QPainter::Antialiasing);
        const qreal barWidth = qMin(42.0, columnWidth * 0.62);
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

        fade_.setDuration(kNavigationFadeDuration);
        fade_.setStartValue(1.0);
        fade_.setEndValue(0.0);
        fade_.setEasingCurve(QEasingCurve::OutQuad);
        connect(&fade_, &QVariantAnimation::valueChanged, opacity_, [this](const QVariant &value) {
            opacity_->setOpacity(value.toReal());
        });
        connect(&fade_, &QVariantAnimation::finished, this, &BudgetPageStack::stopFade);
    }

    void showPage(QWidget *page) {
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

BudgetView::BudgetView(BudgetController &controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("SCU Student Budget"));
    QFont bodyFont = font();
    bodyFont.setPointSize(12);
    setFont(bodyFont);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);

    pages_ = new BudgetPageStack;
    mainPage_ = new QWidget;
    auto *mainLayout = new QVBoxLayout(mainPage_);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(12);
    pages_->addWidget(mainPage_);
    budgetOverviewPage_ = makeBudgetOverviewPage();
    pages_->addWidget(budgetOverviewPage_);
    layout->addWidget(pages_, 1);

    auto *navigation = new NavigationTabs;
    tabs_ = navigation;
    tabs_->setObjectName(QStringLiteral("navigationTabs"));
    tabs_->setAccessibleName(QStringLiteral("Main navigation"));
    tabs_->tabBar()->setObjectName(QStringLiteral("mainNavigation"));
    const int homeTab = tabs_->addTab(makeHomePage(), QStringLiteral("Home"));
    const int logTab = tabs_->addTab(makeExpensesPage(), QStringLiteral("+"));
    connect(recentExpensesAction_, &QPushButton::clicked, this, [this, logTab] {
        tabs_->setCurrentIndex(logTab);
        if (expensesTable_->rowCount() > 0) expensesTable_->setFocus();
        else expenseAmount_->setFocus();
    });
    const QString logExpense = QStringLiteral("Log expense");
    tabs_->setTabToolTip(logTab, logExpense);
#if QT_CONFIG(accessibility)
    tabs_->tabBar()->setAccessibleTabName(logTab, logExpense);
#endif
    const int budgetsTab = tabs_->addTab(makeBudgetsPage(), QStringLiteral("Budgets"));
    connect(addBudgetAction_, &QPushButton::clicked, this, [this, budgetsTab] {
        tabs_->setCurrentIndex(budgetsTab);
        budgetAmount_->setFocus();
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this, homeTab, logTab](int tab) {
        if (tab == homeTab) showHome(controller_.screen());
        if (tab == logTab && !tabs_->tabBar()->hasFocus()) expenseAmount_->setFocus();
    });
    connect(tabs_->tabBar(), &QTabBar::tabBarClicked, this, [this, logTab](int tab) {
        if (tab != logTab) return;
        QMetaObject::invokeMethod(expenseAmount_, [this, logTab] {
            if (tabs_->currentIndex() == logTab) expenseAmount_->setFocus();
        }, Qt::QueuedConnection);
    });
    mainLayout->addWidget(tabs_, 1);

    feedback_ = new QLabel;
    feedback_->setAccessibleDescription(QStringLiteral("Status"));
    feedback_->setWordWrap(true);
    feedback_->hide();
    mainLayout->addWidget(feedback_);
    navigation->addSettings(controller_);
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
    homeSummary_->setContentsMargins(20, 16, 20, 16);
    homeSummary_->setSpacing(12);

    auto *balance = new QVBoxLayout;
    balance->setSpacing(3);
    balance->addWidget(makeLabel(QStringLiteral("Remaining budget"), 12, true));
    remaining_ = makeLabel(QStringLiteral("$0.00"), 38, true);
    remaining_->setAccessibleDescription(QStringLiteral("Remaining budget"));
    balance->addWidget(remaining_);
    dailyAllowance_ = makeLabel(QString(), 12, false, true);
    dailyAllowance_->setTextFormat(Qt::PlainText);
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
    spending->addSpacing(5);
    homeSummary_->addLayout(spending, 1);
    layout->addWidget(balanceCard);

    homeColumns_ = new QHBoxLayout;
    homeColumns_->setSpacing(12);
    auto *budgetPanel = new QWidget;
    budgetPanel->setProperty("pageCard", true);
    auto *budgets = new QVBoxLayout(budgetPanel);
    budgets->setContentsMargins(15, 12, 15, 12);
    budgets->setSpacing(6);
    budgets->addWidget(makeLabel(QStringLiteral("Active budgets"), 15, true));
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
    weeklyLayout->setContentsMargins(15, 12, 15, 12);
    weeklyLayout->setSpacing(5);

    auto *weeklyHeader = new QHBoxLayout;
    auto *weeklyHeading = new QVBoxLayout;
    weeklyHeading->setSpacing(2);
    weeklyHeading->addWidget(makeLabel(QStringLiteral("Weekly spending"), 15, true));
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
    activity->setContentsMargins(15, 12, 15, 12);
    activity->setSpacing(0);
    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Recent transactions"), 15, true));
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
        row->setContentsMargins(0, 7, 0, 7);
        expense.category = makeLabel(QString(), 12);
        expense.category->setTextFormat(Qt::PlainText);
        expense.date = makeLabel(QString(), 11, false, true);
        expense.amount = makeLabel(QString(), 12, true);
        auto *details = new QVBoxLayout;
        details->setSpacing(2);
        details->addWidget(expense.category);
        details->addWidget(expense.date);
        row->addLayout(details);
        row->addStretch();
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

    layout->addWidget(makeLabel(QStringLiteral("Transactions"), 15, true));
    budgetOverviewTransactions_ = makeTable({QStringLiteral("Date"), QStringLiteral("Amount")});
    budgetOverviewTransactions_->setObjectName(QStringLiteral("budgetOverviewTransactions"));
    budgetOverviewTransactions_->setAccessibleName(QStringLiteral("Budget transactions"));
    budgetOverviewTransactions_->setAccessibleDescription(QStringLiteral("Newest first."));
    budgetOverviewTransactions_->setSelectionMode(QAbstractItemView::NoSelection);
    alignColumns(budgetOverviewTransactions_, {1});
    budgetOverviewEmpty_ = makeEmptyState(budgetOverviewTransactions_,
        QStringLiteral("No transactions yet"),
        QStringLiteral("Expenses must match the category and dates."));
    layout->addWidget(budgetOverviewTransactions_, 1);
    return page;
}

void BudgetView::openBudgetOverview(int row, QPushButton *source) {
    const auto budget = controller_.budgetDetails(row);
    if (!budget) return;

    budgetOverviewSource_ = source;
    budgetOverviewTitle_->setText(budget->category);
    budgetOverviewPeriod_->setText(budget->period);
    budgetOverviewAmount_->setText(budget->totalBudget);
    budgetOverviewSpent_->setText(QStringLiteral("%1 spent").arg(budget->totalSpent));
    budgetOverviewBalance_->setText(budget->balance);
    budgetOverviewBalance_->setProperty("negative", budget->overBudget);
    budgetOverviewBalance_->style()->unpolish(budgetOverviewBalance_);
    budgetOverviewBalance_->style()->polish(budgetOverviewBalance_);
    fillDatedExpenses(budgetOverviewTransactions_, budget->expenses);
    budgetOverviewEmpty_->setVisible(budget->expenses.isEmpty());
    pages_->showPage(budgetOverviewPage_);
    budgetOverviewTransactions_->scrollToTop();
    budgetOverviewBack_->setFocus();
}

void BudgetView::closeBudgetOverview() {
    pages_->showPage(mainPage_);
    if (budgetOverviewSource_) budgetOverviewSource_->setFocus();
    budgetOverviewSource_.clear();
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
    category->setAccessibleName(QStringLiteral("View budget overview for %1").arg(budget.category));
    connect(category, &QPushButton::clicked, this, [this, category, row = budget.shownRow] {
        openBudgetOverview(row, category);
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
    auto *page = new QWidget;
    auto *layout = makePageLayout(page);
    category_ = makeCategoryPicker();
    budgetAmount_ = new QLineEdit;
    budgetAmount_->setProperty("amountField", true);
    budgetAmount_->setPlaceholderText(QStringLiteral("250.00"));
    startDate_ = makeDateEdit(QDate::currentDate());
    endDate_ = makeDateEdit(QDate::currentDate().addMonths(1));

    auto *budgetBox = new QGroupBox(QStringLiteral("Budget"));
    auto *budgetLayout = new QVBoxLayout(budgetBox);
    budgetLayout->setContentsMargins(14, 22, 14, 14);
    budgetLayout->setSpacing(12);
    auto *budgetForm = makeForm();
    addField(budgetForm, QStringLiteral("Category"), category_);
    addField(budgetForm, QStringLiteral("Amount ($)"), budgetAmount_);
    addField(budgetForm, QStringLiteral("Start date"), startDate_);
    addField(budgetForm, QStringLiteral("End date"), endDate_);
    auto *addBudget = makeButton(QStringLiteral("Add budget"), true);
    auto *updateBudget = makeButton(QStringLiteral("Update budget"));
    updateBudget->setToolTip(
        QStringLiteral("Save the category, amount, and dates above to the selected budget."));
    updateBudget->setEnabled(false);
    auto *deleteBudget = makeButton(QStringLiteral("Delete budget"));
    deleteBudget->setEnabled(false);
    connect(addBudget, &QPushButton::clicked, this, [this] { saveBudget(); });
    connect(updateBudget, &QPushButton::clicked, this, [this] { updateSelectedBudget(); });
    connect(deleteBudget, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteBudget(selectedRow(budgetsTable_));
    });
    auto *budgetButtons = new QHBoxLayout;
    budgetButtons->addWidget(addBudget);
    budgetButtons->addWidget(updateBudget);
    budgetButtons->addWidget(deleteBudget);
    budgetButtons->setSpacing(8);
    budgetLayout->addLayout(budgetForm);
    budgetLayout->addLayout(budgetButtons);
    budgetBox->setMaximumWidth(520);
    layout->addWidget(budgetBox);

    auto *heading = new QHBoxLayout;
    heading->addWidget(makeLabel(QStringLiteral("Budgets"), 12, true));
    heading->addStretch();
    heading->addWidget(makeLabel(QStringLiteral("Double-click a budget to see its expenses"), 11, false, true));
    layout->addLayout(heading);
    budgetsTable_ = makeTable({QStringLiteral("Category"), QStringLiteral("Total"),
                               QStringLiteral("Spent"), QStringLiteral("Left"),
                               QStringLiteral("Period"), QStringLiteral("Planned per day")});
    budgetsTable_->setAccessibleName(QStringLiteral("Budgets"));
    // Size money columns to their text so four columns fit the narrowest window.
    budgetsTable_->horizontalHeader()->setMinimumSectionSize(0);
    budgetsTable_->viewport()->installEventFilter(this);
    alignColumns(budgetsTable_, {1, 2, 3, 5});
    for (int col : {0, 1, 2, 3, 5})
        budgetsTable_->horizontalHeader()->setSectionResizeMode(col, QHeaderView::ResizeToContents);
    budgetsEmpty_ = makeEmptyState(budgetsTable_, QStringLiteral("No budgets yet"),
                                   QStringLiteral("Add your first budget above."));
    layout->addWidget(budgetsTable_, 1);
    layout->addWidget(makeBudgetDetailsPanel(), 2);

    connect(budgetsTable_, &QTableWidget::cellDoubleClicked, this,
            [this](int row, int) { toggleBudgetDetails(row); });
    auto *showDetails = new QShortcut(budgetsTable_);
    showDetails->setKeys({QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    showDetails->setContext(Qt::WidgetShortcut);
    connect(showDetails, &QShortcut::activated, this,
            [this] { toggleBudgetDetails(selectedRow(budgetsTable_)); });

    connect(budgetsTable_, &QTableWidget::itemSelectionChanged, this,
            [this, updateBudget, deleteBudget] {
                const int row = selectedRow(budgetsTable_);
                updateBudget->setEnabled(row >= 0);
                deleteBudget->setEnabled(row >= 0);
                // Start editing from the budget's saved values, not whatever was typed last.
                if (const auto form = controller_.budgetForm(row)) {
                    category_->setCurrentText(form->category);
                    budgetAmount_->setText(form->amount);
                    startDate_->setDate(form->startDate);
                    endDate_->setDate(form->endDate);
                }
            });
    return page;
}

QWidget *BudgetView::makeBudgetDetailsPanel() {
    budgetDetailsPanel_ = new QGroupBox;
    auto *layout = new QVBoxLayout(budgetDetailsPanel_);
    layout->setContentsMargins(14, 22, 14, 14);

    auto *header = new QHBoxLayout;
    auto *summary = new QVBoxLayout;
    budgetDetailsPeriod_ = makeLabel(QString(), 11, false, true);
    budgetDetailsPeriod_->setWordWrap(true);  // the period and planned amount can outgrow a narrow window
    budgetDetailsTotal_ = makeLabel(QString(), 12, true);
    summary->addWidget(budgetDetailsPeriod_);
    summary->addWidget(budgetDetailsTotal_);
    header->addLayout(summary, 1);
    auto *hideDetails = makeButton(QStringLiteral("Hide expenses"));
    connect(hideDetails, &QPushButton::clicked, this, [this] {
        hideBudgetDetails();
        budgetsTable_->setFocus();
    });
    header->addWidget(hideDetails);
    layout->addLayout(header);

    budgetDetailsTable_ = makeTable({QStringLiteral("Date"), QStringLiteral("Amount")});
    budgetDetailsTable_->setAccessibleName(QStringLiteral("Expenses for this budget"));
    budgetDetailsTable_->setAccessibleDescription(QStringLiteral("Newest first."));
    alignColumns(budgetDetailsTable_, {1});
    budgetDetailsEmpty_ = makeEmptyState(budgetDetailsTable_, QStringLiteral("No matching expenses"),
                                         QStringLiteral("Expenses must match this category and date range."));
    layout->addWidget(budgetDetailsTable_, 1);
    budgetDetailsPanel_->hide();
    return budgetDetailsPanel_;
}

void BudgetView::toggleBudgetDetails(int row) {
    if (row < 0) return;
    if (row == expandedBudgetRow_) {
        hideBudgetDetails();
        return;
    }

    const auto details = controller_.budgetDetails(row);
    if (!details) return;
    expandedBudgetRow_ = row;
    budgetDetailsPanel_->setTitle(QStringLiteral("Expenses for %1").arg(details->category));
    budgetDetailsPeriod_->setText(
        QStringLiteral("%1 · Planned %2 per day").arg(details->period, details->plannedPerDay));
    budgetDetailsTotal_->setText(
        QStringLiteral("%1 · %2").arg(details->spending, details->balance));
    budgetDetailsTotal_->setProperty("negative", details->overBudget);
    budgetDetailsTotal_->style()->unpolish(budgetDetailsTotal_);
    budgetDetailsTotal_->style()->polish(budgetDetailsTotal_);
    fillDatedExpenses(budgetDetailsTable_, details->expenses);
    budgetDetailsTable_->selectionModel()->clear();
    budgetDetailsTable_->scrollToTop();
    budgetDetailsEmpty_->setVisible(details->expenses.isEmpty());
    budgetDetailsPanel_->show();
    // Keep the expanded row visible when the details panel reduces the table height.
    budgetDetailsPanel_->parentWidget()->layout()->activate();
    budgetsTable_->scrollToItem(budgetsTable_->item(row, 0));
}

void BudgetView::hideBudgetDetails() {
    expandedBudgetRow_ = -1;
    budgetDetailsPanel_->hide();
}

QWidget *BudgetView::makeExpensesPage() {
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("expenseScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *page = new QWidget;
    page->setObjectName(QStringLiteral("expensePage"));
    auto *layout = makePageLayout(page);
    expenseColumns_ = new QHBoxLayout;
    expenseColumns_->setSpacing(12);

    auto *expenseBox = new QWidget;
    expenseBox->setProperty("pageCard", true);
    auto *expenseLayout = new QVBoxLayout(expenseBox);
    expenseLayout->setContentsMargins(15, 12, 15, 12);
    expenseLayout->setSpacing(10);
    expenseLayout->addWidget(makeLabel(QStringLiteral("Log an expense"), 15, true));

    auto *amountCard = new QWidget;
    amountCard->setObjectName(QStringLiteral("quickExpenseAmountCard"));
    auto *amountLayout = new QVBoxLayout(amountCard);
    amountLayout->setContentsMargins(12, 9, 12, 9);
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
    auto *fields = new QHBoxLayout;
    fields->setSpacing(10);
    const auto addColumn = [fields](const QString &name, QWidget *input) {
        auto *column = new QVBoxLayout;
        column->setSpacing(4);
        auto *label = makeLabel(name, 11, false, true);
        label->setBuddy(input);
        input->setAccessibleName(name);
        input->setFixedHeight(32);
        column->addWidget(label);
        column->addWidget(input);
        fields->addLayout(column, 1);
    };
    addColumn(QStringLiteral("Category"), expenseCategory_);
    addColumn(QStringLiteral("Date"), expenseDate_);
    expenseLayout->addLayout(fields);
    auto *saveExpenseButton = makeButton(QStringLiteral("Save expense"), true);
    connect(saveExpenseButton, &QPushButton::clicked, this, &BudgetView::saveExpense);
    connect(expenseAmount_, &QLineEdit::returnPressed, this, &BudgetView::saveExpense);
    expenseLayout->addWidget(saveExpenseButton);
    expenseColumns_->addWidget(expenseBox, 5, Qt::AlignTop);

    auto *historyBox = new QWidget;
    historyBox->setProperty("pageCard", true);
    auto *history = new QVBoxLayout(historyBox);
    history->setContentsMargins(15, 12, 15, 12);
    history->setSpacing(6);
    auto *historyHeading = new QHBoxLayout;
    auto *historyTitle = new QVBoxLayout;
    historyTitle->setSpacing(3);
    historyTitle->addWidget(makeLabel(QStringLiteral("Expense history"), 15, true));
    historyTitle->addWidget(makeLabel(QStringLiteral("Newest first"), 11, false, true));
    historyHeading->addLayout(historyTitle);
    historyHeading->addStretch();
    auto *deleteExpense = makeButton(QStringLiteral("Delete expense"));
    deleteExpense->setObjectName(QStringLiteral("deleteExpenseAction"));
    deleteExpense->hide();
    historyHeading->addWidget(deleteExpense);
    history->addLayout(historyHeading);
    connect(deleteExpense, &QPushButton::clicked, this, [this] {
        controller_.requestDeleteExpense(selectedRow(expensesTable_));
    });

    expensesTable_ = makeTable({QStringLiteral("Category and date"), QStringLiteral("Amount")});
    expensesTable_->setObjectName(QStringLiteral("expenseHistory"));
    expensesTable_->setAccessibleName(QStringLiteral("Expense history"));
    expensesTable_->horizontalHeader()->hide();
    expensesTable_->horizontalHeader()->setMinimumSectionSize(0);
    expensesTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    expensesTable_->verticalHeader()->setDefaultSectionSize(kExpenseHistoryRowHeight);
    alignColumns(expensesTable_, {1});
    expensesTable_->setItemDelegateForColumn(0, new ExpenseHistoryDelegate(expensesTable_));
    expensesEmpty_ = makeEmptyState(expensesTable_, QStringLiteral("No expenses yet"),
                                    QStringLiteral("Save an expense to see it here."));
    history->addWidget(expensesTable_);
    connect(expensesTable_, &QTableWidget::itemSelectionChanged, this,
            [this, deleteExpense] { deleteExpense->setVisible(selectedRow(expensesTable_) >= 0); });
    expenseColumns_->addWidget(historyBox, 6, Qt::AlignTop);
    layout->addLayout(expenseColumns_);
    layout->addStretch(1);
    scroll->setWidget(page);
    QWidget::setTabOrder(expenseAmount_, expenseCategory_);
    QWidget::setTabOrder(expenseCategory_, expenseDate_);
    QWidget::setTabOrder(expenseDate_, saveExpenseButton);
    QWidget::setTabOrder(saveExpenseButton, expensesTable_);
    QWidget::setTabOrder(expensesTable_, deleteExpense);
    return scroll;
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
    const QString muted = dark ? QStringLiteral("#afb3ba") : QStringLiteral("#5b6169");
    const QString grid = dark ? QStringLiteral("#424449") : QStringLiteral("#d4d7dc");
    weeklySpendingPlot_->setColors(accent, QColor(grid), QColor(muted));
    // Opaque surfaces and system colors keep both macOS appearances readable.
    setStyleSheet(QStringLiteral(R"(
        QLabel[muted="true"] { color: %1; }
        QLabel[negative="true"], QLabel[error="true"] { color: %2; }
        QLabel[warning="true"] { color: %12; }
        QTabWidget#navigationTabs::pane {
            top: -11px; background: palette(window); border: none;
        }
        QTabWidget#navigationTabs::tab-bar { alignment: center; }
        QScrollArea#homeScroll, QWidget#homePage,
        QScrollArea#expenseScroll, QWidget#expensePage { background: palette(window); border: none; }
        QWidget#balanceCard, QWidget#quickExpenseAmountCard,
        QWidget#budgetOverviewSummary { background: %10; border-radius: 9px; }
        QWidget[pageCard="true"] { background: %11; border-radius: 9px; }
        QWidget[recentExpenseRow="true"], QWidget[homeBudgetRow="true"] { border-bottom: 1px solid %3; }
        QProgressBar#homeSpendingProgress { background: %3; border: none; border-radius: 2px; }
        QProgressBar#homeSpendingProgress::chunk { background: %4; border-radius: 2px; }
        QProgressBar#homeSpendingProgress[negative="true"]::chunk { background: %2; }
        QProgressBar#homeSpendingProgress[warning="true"]::chunk { background: %12; }
        QTabBar#mainNavigation::tab {
            height: 30px; padding: 0 12px; margin: 4px 0;
            background: palette(button); color: palette(button-text);
            border: 1px solid %3; border-radius: 6px;
        }
        QTabBar#mainNavigation::tab:middle {
            width: 38px; height: 38px; padding: 0; margin: 0;
            border-radius: 20px; font-weight: 600;
        }
        QTabBar#mainNavigation::tab:hover { border-color: %1; }
        QTabBar#mainNavigation::tab:selected {
            background: %4; color: %5; border-color: %4;
        }
        QTabBar#mainNavigation::tab:selected:focus { border-color: palette(text); }
        QToolButton#settingsGear {
            font-size: 17px; padding: 0;
            background: palette(button); color: palette(button-text);
            border: 1px solid %3; border-radius: 6px;
        }
        QToolButton#settingsGear:hover { border-color: %1; }
        QToolButton#settingsGear:focus { border-color: %4; }
        QToolButton#settingsGear:pressed { background: palette(mid); }
        QGroupBox { border: 1px solid %3; border-radius: 9px; margin-top: 8px; }
        QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 4px; }
        QLineEdit[amountField="true"], QComboBox, QDateEdit {
            background: palette(base); color: palette(text);
            border: 1px solid %3; border-radius: 6px; padding: 0 9px;
        }
        QComboBox, QDateEdit { padding-right: 27px; }
        QComboBox::drop-down, QDateEdit::drop-down {
            subcontrol-origin: padding; subcontrol-position: top right;
            width: 25px; border: none;
        }
        QComboBox::down-arrow, QDateEdit::down-arrow {
            image: url(:/ui/chevron-down.png); width: 12px; height: 12px;
        }
        QLineEdit[amountField="true"]:focus, QComboBox:focus, QDateEdit:focus {
            border: 1px solid %4;
        }
        QLineEdit#quickExpenseAmount {
            background: %10; color: palette(text); border: 1px solid %10;
            border-radius: 5px; padding: 0 3px;
        }
        QLineEdit#quickExpenseAmount:focus { border-color: %4; }
        QPushButton {
            background: palette(button); color: palette(button-text);
            border: 1px solid %3; border-radius: 6px; padding: 0 10px;
        }
        QPushButton:hover { border-color: %1; }
        QPushButton:focus { border: 2px solid %4; }
        QPushButton:pressed { background: palette(mid); }
        QPushButton[primary="true"] {
            background: %4; color: %5; border-color: %4; font-weight: 600;
        }
        QPushButton[primary="true"]:hover { background: %6; }
        QPushButton[primary="true"]:pressed { background: %7; }
        QPushButton[primary="true"]:focus { border: 2px solid palette(text); }
        QPushButton:disabled { color: %8; background: palette(window); border-color: %3; }
        QPushButton#recentExpensesAction, QPushButton#homeBudgetLink, QPushButton#budgetOverviewBack {
            min-height: 24px; color: %9; background: none; border: 1px solid transparent; padding: 0 2px;
        }
        QPushButton#homeBudgetLink { font-size: 12pt; font-weight: bold; text-align: left; }
        QPushButton#recentExpensesAction:hover, QPushButton#homeBudgetLink:hover,
        QPushButton#budgetOverviewBack:hover { text-decoration: underline; }
        QPushButton#recentExpensesAction:focus, QPushButton#homeBudgetLink:focus,
        QPushButton#budgetOverviewBack:focus { border-color: %4; }
        QPushButton#deleteExpenseAction { color: %2; }
        QFrame#settingsDivider { background: %3; border: none; }
        QPushButton#deleteDataAction {
            background: #b3261e; color: #ffffff; border-color: #b3261e;
        }
        QPushButton#deleteDataAction:hover { background: #982019; border-color: #982019; }
        QPushButton#deleteDataAction:pressed { background: #7c1a14; border-color: #7c1a14; }
        QPushButton#deleteDataAction:focus { border-color: palette(text); }
        QTableWidget {
            border: 1px solid %3; border-radius: 6px; background: palette(base);
            selection-background-color: %4; selection-color: %5;
        }
        QTableWidget::item { padding: 5px 9px; border: none; }
        QTableWidget#expenseHistory {
            border: none; background: %11;
            selection-background-color: %10; selection-color: palette(text);
        }
        QTableWidget#expenseHistory::item { padding: 0 6px; border-bottom: 1px solid %3; }
        QHeaderView::section {
            background: palette(window); color: %1;
            border: none; border-bottom: 1px solid %3; padding: 7px 9px;
        }
    )")
        .arg(muted,
             dark ? QStringLiteral("#ff8a80") : QStringLiteral("#b3261e"),
             grid,
             accent.name(), textOnAccent(accent),
             accent.lighter(110).name(), accent.darker(115).name(),
             dark ? QStringLiteral("#7e8289") : QStringLiteral("#7d828a"),
             dark ? QStringLiteral("#92baff") : QStringLiteral("#1758b5"),
             dark ? QStringLiteral("#203757") : QStringLiteral("#e9f2ff"),
             dark ? QStringLiteral("#2c2c2f") : QStringLiteral("#f3f4f6"),
             warningColor().name()));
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
}

void BudgetView::updateResponsiveLayout(int width) {
    if (!expenseColumns_) return;

    const bool compact = width < 660;
    const auto direction = compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (homeColumns_->direction() == direction) return;
    homeSummary_->setDirection(direction);
    homeSummary_->setStretch(0, compact ? 0 : 1);
    homeSummary_->setStretch(1, compact ? 0 : 1);
    homeColumns_->setDirection(direction);
    homeColumns_->setStretch(0, compact ? 0 : 6);
    homeColumns_->setStretch(1, compact ? 0 : 5);
    expenseColumns_->setDirection(direction);
    expenseColumns_->setStretch(0, compact ? 0 : 5);
    expenseColumns_->setStretch(1, compact ? 0 : 6);
}

bool BudgetView::eventFilter(QObject *watched, QEvent *event) {
    if (watched == budgetsTable_->viewport() && event->type() == QEvent::Resize)
        fitBudgetColumns();
    return QWidget::eventFilter(watched, event);
}

void BudgetView::fitBudgetColumns() {
    // When all six columns are wider than the table, drop the two the details panel also
    // shows and let the category take the spare width, instead of squeezing or scrolling.
    QHeaderView *header = budgetsTable_->horizontalHeader();
    // QTableView hides this hint; the QAbstractItemView one is public and the same function.
    const QAbstractItemView *view = budgetsTable_;
    int needed = 0;
    for (int col = 0; col < budgetsTable_->columnCount(); ++col) {
        // A hidden section's hint is 0, so keep the one from when it was last shown.
        if (!budgetsTable_->isColumnHidden(col))
            budgetHeaderHints_[col] = header->sectionSizeHint(col);
        needed += qMax(view->sizeHintForColumn(col), budgetHeaderHints_[col]);
    }
    const bool narrow = needed > budgetsTable_->viewport()->width();
    budgetsTable_->setColumnHidden(kPeriodColumn, narrow);
    budgetsTable_->setColumnHidden(kPlannedPerDayColumn, narrow);
    header->setSectionResizeMode(0, narrow ? QHeaderView::Stretch : QHeaderView::ResizeToContents);
}

void BudgetView::saveBudget() {
    if (controller_.createBudget(category_->currentText(), budgetAmount_->text(),
                                 startDate_->date(), endDate_->date()))
        budgetAmount_->clear();
}

void BudgetView::updateSelectedBudget() {
    // Not currentRow(): see selectedRow.
    if (controller_.updateBudget(selectedRow(budgetsTable_), category_->currentText(),
                                 budgetAmount_->text(), startDate_->date(), endDate_->date()))
        budgetAmount_->clear();
}

void BudgetView::saveExpense() {
    if (controller_.addExpense(expenseAmount_->text(), expenseDate_->date(),
                               expenseCategory_->currentText()))
        expenseAmount_->clear();
    expenseAmount_->setFocus();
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
            row.category->setText(expense.category);
            row.date->setText(expense.date);
            row.amount->setText(expense.amount);
        }
    }
}

void BudgetView::showScreen(const BudgetScreen &screen) {
    // A refresh can change the budget at a row index.
    hideBudgetDetails();
    showHome(screen);
    budgetsTable_->setRowCount(screen.budgets.size());
    for (int row = 0; row < screen.budgets.size(); ++row) {
        const BudgetRow &budget = screen.budgets.at(row);
        fillRow(budgetsTable_, row, {budget.category, budget.total, budget.spent, budget.balance,
                                     budget.period, budget.perDay});
        if (budget.overBudget) budgetsTable_->item(row, 3)->setForeground(negativeColor());
        if (budget.nearLimit) budgetsTable_->item(row, 3)->setForeground(warningColor());
    }
    fitBudgetColumns();
    expensesTable_->setRowCount(screen.expenses.size());
    const int visibleExpenseRows = qMin(expensesTable_->rowCount(), kVisibleExpenseHistoryRows);
    expensesTable_->setFixedHeight(visibleExpenseRows > 0
        ? kExpenseHistoryRowHeight * visibleExpenseRows : 96);
    QFont amountFont = expensesTable_->font();
    amountFont.setBold(true);
    for (int row = 0; row < screen.expenses.size(); ++row) {
        const ExpenseRow &expense = screen.expenses.at(row);
        fillRow(expensesTable_, row, {expense.category, expense.amount});
        auto *category = expensesTable_->item(row, 0);
        category->setData(Qt::UserRole, expense.date);
        const QString description = QStringLiteral("%1, %2").arg(expense.category, expense.date);
        category->setData(Qt::AccessibleTextRole, description);
        category->setToolTip(description);
        auto *amount = expensesTable_->item(row, 1);
        amount->setFont(amountFont);
        amount->setToolTip(expense.amount);
    }

    // Rows may have moved or gone, so a delete must not act on a stale highlight. This runs after
    // the refill because shrinking a table makes Qt re-select a row near the current one; clear()
    // drops that current index too, and the selection signals reset the delete actions.
    budgetsTable_->selectionModel()->clear();
    expensesTable_->selectionModel()->clear();
    budgetsEmpty_->setVisible(screen.budgets.isEmpty());
    expensesEmpty_->setVisible(screen.expenses.isEmpty());
    budgetsTable_->setAccessibleDescription(screen.budgets.isEmpty()
        ? QStringLiteral("No budgets yet. Add your first budget above.")
        : QStringLiteral("Double-click a budget or press Return to see its expenses."));
    expensesTable_->setAccessibleDescription(screen.expenses.isEmpty()
        ? QStringLiteral("No expenses yet. Use the entry form to log one.")
        : QStringLiteral("Newest first. Select an expense to delete it."));
}

void BudgetView::showMessage(const QString &text, bool isError) {
    setInlineMessage(feedback_, text, isError);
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
        if (controller_.resolveBudgetConflict(ConflictChoice::UpdateExisting))
            budgetAmount_->clear();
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

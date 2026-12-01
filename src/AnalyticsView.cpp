#include "AnalyticsView.h"

#include <QBoxLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>

namespace {
constexpr int compactBudgetWidth = 640;

QLabel *label(const QString &text, bool bold = false, bool muted = false) {
    auto *result = new QLabel;
    result->setTextFormat(Qt::PlainText);
    result->setText(text);
    QFont font = result->font();
    font.setBold(bold);
    result->setFont(font);
    result->setProperty("muted", muted);
    return result;
}

// A long decimal may have many more digits than its column. Keep the full text
// for accessibility and the tooltip, eliding only the painted label.
class AmountLabel : public QLabel {
public:
    AmountLabel() {
        setTextFormat(Qt::PlainText);
        setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void setAmount(const QString &amount) {
        setText(amount);
        setToolTip(amount);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        const QRect area = contentsRect();
        if (fontMetrics().horizontalAdvance(text()) <= area.width()) {
            QLabel::paintEvent(event);
            return;
        }
        QPainter painter(this);
        painter.setPen(palette().color(foregroundRole()));
        painter.drawText(area, alignment(), fontMetrics().elidedText(text(), Qt::ElideRight, area.width()));
    }
};

QProgressBar *bar(const QString &accessibleName, Qt::Orientation orientation = Qt::Horizontal) {
    auto *result = new QProgressBar;
    result->setOrientation(orientation);
    result->setRange(0, 1000);
    result->setTextVisible(false);
    result->setAccessibleName(accessibleName);
    if (orientation == Qt::Horizontal) {
        result->setFixedHeight(7);
    } else {
        result->setFixedWidth(26);
        result->setMinimumHeight(72);
    }
    return result;
}

void clearRows(QGridLayout *grid) {
    while (auto *item = grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
}

QGridLayout *rows(QVBoxLayout *section, const QString &name) {
    auto *widget = new QWidget;
    widget->setObjectName(name);
    section->addWidget(widget);
    auto *grid = new QGridLayout(widget);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(6);
    return grid;
}

QVBoxLayout *sectionLayout(QGroupBox *box) {
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(14, 22, 14, 14);
    layout->setSpacing(8);
    return layout;
}
}  // namespace

// The entire chart column is one keyboard-focusable button, including the bar.
class MonthButton : public QPushButton {
public:
    MonthButton() {
        setProperty("chartMonth", true);
        setCheckable(true);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(3, 8, 3, 7);
        layout->setSpacing(6);
        amount_ = new AmountLabel;
        amount_->setAlignment(Qt::AlignCenter);
        column_ = bar(QStringLiteral("Monthly spending"), Qt::Vertical);
        caption_ = label({}, true);
        caption_->setAlignment(Qt::AlignCenter);
        caption_->setWordWrap(true);
        for (QWidget *child : {static_cast<QWidget *>(amount_), static_cast<QWidget *>(column_),
                               static_cast<QWidget *>(caption_)})
            child->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(amount_);
        layout->addWidget(column_, 1, Qt::AlignHCenter);
        layout->addWidget(caption_);
    }

    void setMonth(const AnalyticsMonthRow &month) {
        setObjectName(QStringLiteral("month-") + month.key);
        setAccessibleName(month.label + QStringLiteral(", ") + month.total);
        setAccessibleDescription(month.period);
        setToolTip(month.period + QStringLiteral("\n") + month.total);
        caption_->setText(month.label);
        amount_->setAmount(month.total);
        column_->setValue(month.barValue);
        column_->setAccessibleDescription(month.total);
    }

private:
    AmountLabel *amount_;
    QProgressBar *column_;
    QLabel *caption_;
};

AnalyticsView::AnalyticsView(QWidget *parent) : QWidget(parent) {
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("analyticsScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll);
    auto *content = new QWidget;
    content->setObjectName(QStringLiteral("analyticsContent"));
    scroll->setWidget(content);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);

    auto *title = label(QStringLiteral("Spending analytics"), true);
    QFont titleFont = title->font();
    titleFont.setPointSize(20);
    title->setFont(titleFont);
    layout->addWidget(title);

    overview_ = new QBoxLayout(QBoxLayout::LeftToRight);
    overview_->setSpacing(12);
    layout->addLayout(overview_);
    auto *history = new QGroupBox(QStringLiteral("Monthly spending"));
    auto *historyLayout = sectionLayout(history);
    chartHint_ = label({}, false, true);
    chartHint_->setWordWrap(true);
    historyLayout->addWidget(chartHint_);
    chart_ = new QHBoxLayout;
    chart_->setSpacing(4);
    historyLayout->addLayout(chart_, 1);
    overview_->addWidget(history, 3);

    auto *details = new QGroupBox(QStringLiteral("Month summary"));
    auto *detailsLayout = sectionLayout(details);
    period_ = label({}, false, true);
    period_->setObjectName(QStringLiteral("selectedPeriod"));
    total_ = new AmountLabel;
    total_->setObjectName(QStringLiteral("selectedTotal"));
    total_->setAccessibleName(QStringLiteral("Spending in the selected month"));
    total_->setFont(titleFont);
    comparison_ = label({});
    comparison_->setWordWrap(true);
    comparison_->setObjectName(QStringLiteral("monthComparison"));
    detailsLayout->addWidget(period_);
    detailsLayout->addWidget(total_);
    detailsLayout->addWidget(comparison_);
    detailsLayout->addSpacing(4);
    detailsLayout->addWidget(label(QStringLiteral("By category"), true));
    categories_ = rows(detailsLayout, QStringLiteral("categoryBreakdown"));
    categories_->setColumnStretch(0, 3);
    categories_->setColumnStretch(1, 2);
    categories_->setColumnStretch(2, 2);
    detailsLayout->addStretch();
    overview_->addWidget(details, 2);

    auto *budgetBox = new QGroupBox(QStringLiteral("Active category budgets"));
    auto *budgetLayout = sectionLayout(budgetBox);
    asOf_ = label({}, false, true);
    asOf_->setObjectName(QStringLiteral("asOfDate"));
    budgetLayout->addWidget(asOf_);
    budgets_ = rows(budgetLayout, QStringLiteral("activeBudgets"));
    layout->addWidget(budgetBox);
    layout->addStretch();

    // Use the active system palette for native light, dark and high-contrast themes.
    setStyleSheet(QStringLiteral(R"(
        QPushButton[chartMonth="true"] {
            padding: 0; border: 1px solid transparent; border-radius: 6px; background: transparent;
        }
        QPushButton[chartMonth="true"]:hover { background: palette(alternate-base); }
        QPushButton[chartMonth="true"]:checked { border: 1px solid palette(highlight); background: palette(base); }
        QPushButton[chartMonth="true"]:focus { border: 2px dashed palette(text); }
        QProgressBar { border: none; border-radius: 3px; background: palette(midlight); }
        QProgressBar:vertical { background: transparent; }
        QProgressBar::chunk { border-radius: 3px; background: palette(highlight); }
    )"));
}

void AnalyticsView::resizeEvent(QResizeEvent *event) {
    overview_->setDirection(event->size().width() < 780 ? QBoxLayout::TopToBottom
                                                        : QBoxLayout::LeftToRight);
    if ((event->size().width() < compactBudgetWidth) != (event->oldSize().width() < compactBudgetWidth))
        showBudgets();
    QWidget::resizeEvent(event);
}

void AnalyticsView::showAnalytics(const AnalyticsScreen &screen) {
    const bool followLatest = months_.isEmpty() || selectedKey_ == months_.last().key;
    months_ = screen.months;
    chartHint_->setText(screen.asOf.isEmpty() ? QString()
        : QStringLiteral("Latest month through %1. Select a month for details.").arg(screen.asOf));
    while (monthButtons_.size() > months_.size()) delete monthButtons_.takeLast();
    int selected = static_cast<int>(months_.size()) - 1;
    for (int i = 0; i < months_.size(); ++i) {
        if (i == monthButtons_.size()) {
            auto *button = new MonthButton;
            chart_->addWidget(button, 1);
            monthButtons_.append(button);
            connect(button, &QPushButton::clicked, this, [this, i] { selectMonth(i); });
        }
        monthButtons_.at(i)->setMonth(months_.at(i));
        if (!followLatest && months_.at(i).key == selectedKey_) selected = i;
    }
    selectMonth(selected);
    asOf_->setText(screen.asOf.isEmpty() ? QString() : QStringLiteral("As of ") + screen.asOf);
    budgetRows_ = screen.budgets;
    showBudgets();
}

void AnalyticsView::selectMonth(int index) {
    clearRows(categories_);
    for (int i = 0; i < monthButtons_.size(); ++i)
        monthButtons_.at(i)->setChecked(i == index);
    if (index < 0) {
        selectedKey_.clear();
        period_->clear();
        total_->clear();
        total_->setToolTip({});
        comparison_->setText(QStringLiteral("Monthly spending is unavailable."));
        return;
    }
    const auto &month = months_.at(index);
    selectedKey_ = month.key;
    period_->setText(QStringLiteral("%1 · %2 %3")
                         .arg(month.period).arg(month.expenseCount)
                         .arg(month.expenseCount == 1 ? QStringLiteral("expense")
                                                      : QStringLiteral("expenses")));
    total_->setText(month.total);
    total_->setToolTip(month.total);
    comparison_->setText(month.comparison);
    if (month.categories.isEmpty()) {
        categories_->addWidget(label(QStringLiteral("No expenses recorded for this period."), false, true),
                               0, 0, 1, 3);
        return;
    }
    int row = 0;
    for (const auto &category : month.categories) {
        auto *name = label(category.category);
        name->setWordWrap(true);
        auto *meter = bar(category.category);
        meter->setValue(category.barValue);
        meter->setAccessibleDescription(category.total);
        auto *amount = new AmountLabel;
        amount->setAmount(category.total);
        amount->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        categories_->addWidget(name, row, 0);
        categories_->addWidget(meter, row, 1);
        categories_->addWidget(amount, row, 2);
        ++row;
        if (category.unassigned) {
            // A user can also have a real category named "Uncategorized".
            categories_->addWidget(label(QStringLiteral("No category recorded"), false, true),
                                   row++, 0, 1, 3);
        }
    }
}

void AnalyticsView::showBudgets() {
    clearRows(budgets_);
    if (budgetRows_.isEmpty()) {
        budgets_->addWidget(label(QStringLiteral("No budgets are active today."), false, true), 0, 0, 1, 5);
        return;
    }
    const QStringList headers{QStringLiteral("Category and period"), QStringLiteral("Spent / budget"),
                              QStringLiteral("Remaining"), QStringLiteral("Spent today"),
                              QStringLiteral("Daily allowance")};
    // In the portrait window put each amount beside its label, with room for decimal digits.
    const bool compact = width() < compactBudgetWidth;
    for (int col = 0; col < headers.size(); ++col) {
        if (compact) {
            budgets_->setColumnStretch(col, col < 2 ? 1 : 0);
            continue;
        }
        budgets_->setColumnStretch(col, col < 2 ? 3 : 2);
        auto *heading = label(headers.at(col), true);
        heading->setWordWrap(true);
        budgets_->addWidget(heading, 0, col);
    }
    int row = compact ? 0 : 1;
    for (const auto &budget : budgetRows_) {
        auto *name = label(budget.category, true);
        name->setWordWrap(true);
        auto *period = label(budget.period, false, true);
        period->setWordWrap(true);
        budgets_->addWidget(name, row, 0, 1, compact ? 2 : 1);
        budgets_->addWidget(period, row + 1, 0, 1, compact ? 2 : 1);
        const QStringList values{budget.spent + QStringLiteral(" / ") + budget.budget,
                                 budget.remaining, budget.spentToday, budget.dailyAllowance};
        for (int col = 0; col < values.size(); ++col) {
            auto *amount = new AmountLabel;
            amount->setAmount(values.at(col));
            amount->setAccessibleName(budget.category + QLatin1Char(' ') + headers.at(col + 1));
            if (col == 1)
                amount->setProperty("negative", budget.remaining.startsWith(QLatin1Char('-')));
            if (col == values.size() - 1) {
                amount->setToolTip(budget.dailyAllowance + QLatin1Char('\n') + budget.detail);
                amount->setAccessibleDescription(budget.detail);
            }
            if (compact) {
                budgets_->addWidget(label(headers.at(col + 1), false, true), row + 2 + col, 0);
                budgets_->addWidget(amount, row + 2 + col, 1);
            } else {
                budgets_->addWidget(amount, row, col + 1);
            }
        }
        if (budget.barValue >= 0) {
            auto *usage = bar(budget.category + QStringLiteral(" budget used"));
            usage->setValue(budget.barValue);
            usage->setAccessibleDescription(values.first());
            if (compact)
                budgets_->addWidget(usage, row + 6, 0, 1, 2);
            else
                budgets_->addWidget(usage, row + 1, 1);
        }
        row += compact ? 7 : 2;
    }
}

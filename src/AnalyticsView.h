#pragma once

#include "BudgetDisplay.h"

#include <QWidget>

class QBoxLayout;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class MonthButton;

// A read-only view of the controller's display data. Only the month selection is local.
class AnalyticsView : public QWidget {
public:
    explicit AnalyticsView(QWidget *parent = nullptr);
    void showAnalytics(const AnalyticsScreen &screen);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void selectMonth(int index);
    void showBudgets();

    QVector<AnalyticsMonthRow> months_;
    QVector<AnalyticsBudgetRow> budgetRows_;
    QString selectedKey_;
    QVector<MonthButton *> monthButtons_;
    QBoxLayout *overview_;
    QHBoxLayout *chart_;
    QLabel *chartHint_;
    QLabel *period_;
    QLabel *total_;
    QLabel *comparison_;
    QLabel *asOf_;
    QGridLayout *categories_;
    QGridLayout *budgets_;
};

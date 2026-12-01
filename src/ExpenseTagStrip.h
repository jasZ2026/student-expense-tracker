#pragma once

#include "BudgetDisplay.h"

#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <array>

// One line of expense tags. Reserve room for the disclosure before placing labels.
class ExpenseTagStrip final : public QWidget {
public:
    explicit ExpenseTagStrip(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumHeight(24);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        for (auto &pill : pills_) {
            pill = new QPushButton(this);
            pill->setObjectName(QStringLiteral("expenseTagPill"));
            pill->setCursor(Qt::PointingHandCursor);
            pill->setFocusPolicy(Qt::StrongFocus);
            pill->setAutoDefault(false);
            QFont type = pill->font();
            type.setPointSize(11);
            type.setWeight(QFont::Medium);
            pill->setFont(type);
            pill->hide();
            connect(pill, &QPushButton::clicked, this, [this] {
                QMessageBox box(this);
                box.setWindowTitle(tr("Expense tags"));
                box.setTextFormat(Qt::PlainText);
                box.setText(tags_.join(QLatin1Char('\n')));
                box.setStandardButtons(QMessageBox::Close);
                box.exec();
            });
        }
    }

    void setExpense(const ExpenseRow &expense) {
        tags_ = expense.tags;
        const QString all = tags_.join(QStringLiteral(", "));
        for (auto *pill : pills_) {
            pill->setToolTip(all);
            pill->setAccessibleDescription(tr("Show all tags for %1 on %2: %3")
                                              .arg(expense.category, expense.date, all));
        }
        arrange();
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        arrange();
    }

private:
    void arrange() {
        constexpr int pad = 14;
        constexpr int gap = 4;
        const QFontMetrics fm(pills_[0]->font());
        const auto pillWidth = [&](const QString &s) { return fm.horizontalAdvance(s) + pad; };
        const int available = qMax(0, width() - 4);
        int x = 2;
        int shown = 0;
        const int total = static_cast<int>(tags_.size());
        auto place = [&](int slot, const QString &label, int w, const QString &accessible) {
            auto *pill = pills_[slot];
            // QPushButton interprets a single ampersand as a keyboard mnemonic.
            pill->setText(QString(label).replace('&', QStringLiteral("&&")));
            pill->setAccessibleName(accessible);
            pill->setGeometry(x, (height() - 22) / 2, w, 22);
            pill->show();
            x += w + gap;
        };
        while (shown < qMin(2, total)) {
            const int remaining = total - shown - 1;
            const int reserve = remaining ? gap + pillWidth(QStringLiteral("+%1").arg(remaining)) : 0;
            const int room = available - (x - 2) - reserve;
            const QString &tag = tags_[shown];
            const int natural = pillWidth(tag);
            // Keep the first tag recognizable. Fold a second tag that does not fit into +N.
            if (natural > room && (shown > 0 || room < pad + fm.horizontalAdvance(QStringLiteral("M…")))) break;
            place(shown, fm.elidedText(tag, Qt::ElideRight, room - pad), qMin(room, natural), tag);
            ++shown;
        }
        for (int slot = shown; slot < 2; ++slot) pills_[slot]->hide();
        const int hidden = total - shown;
        pills_[2]->setVisible(hidden > 0);
        if (hidden) {
            const QString count = QStringLiteral("+%1").arg(hidden);
            place(2, count, qMin(available, pillWidth(count)), tr("Show all %1 tags").arg(total));
        }
    }

    QStringList tags_;
    std::array<QPushButton *, 3> pills_{};
};

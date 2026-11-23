#pragma once

#include <QFutureWatcher>
#include <QString>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

struct ComparisonReport {
    QString text;
    bool valid{};
};

class ComparePage final : public QWidget {
public:
    ComparePage(const QString& target_path, const QString& candidate_path,
                QWidget* parent = nullptr);

private:
    void update_controls();
    void run_comparison();

    QFutureWatcher<ComparisonReport> job_;
    QLineEdit* target_path_{};
    QLineEdit* candidate_path_{};
    QCheckBox* same_performance_{};
    QPushButton* compare_button_{};
    QPushButton* choose_target_{};
    QPushButton* choose_candidate_{};
    QPlainTextEdit* result_{};
    QLabel* status_{};
};

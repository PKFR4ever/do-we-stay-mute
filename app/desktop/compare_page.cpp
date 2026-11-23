#include "app/desktop/compare_page.hpp"

#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/aligned_score.hpp"

#include <QtConcurrent>
#include <QCheckBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <filesystem>
#include <fstream>
#include <variant>

namespace {

ComparisonReport compare_files(const QString& target_path, const QString& candidate_path) {
    std::ifstream target_file(std::filesystem::path(target_path.toStdWString()), std::ios::binary);
    std::ifstream candidate_file(std::filesystem::path(candidate_path.toStdWString()), std::ios::binary);
    if (!target_file || !candidate_file) return {"Cannot open one or both WAV files.", false};
    const auto target = dwsm::audio::read_mono_pcm16(target_file);
    const auto candidate = dwsm::audio::read_mono_pcm16(candidate_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&target))
        return {"Target: " + QString::fromUtf8(dwsm::audio::describe(*error)), false};
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&candidate))
        return {"Candidate: " + QString::fromUtf8(dwsm::audio::describe(*error)), false};
    const auto score = dwsm::matching::score_aligned(std::get<dwsm::audio::MonoClip>(target),
                                                     std::get<dwsm::audio::MonoClip>(candidate));
    if (const auto* error = std::get_if<dwsm::matching::ScoreError>(&score))
        return {"Cannot score: " + QString::fromUtf8(dwsm::matching::describe(*error)), false};
    const auto result = std::get<dwsm::matching::AlignedScore>(score);
    const auto rate = std::get<dwsm::audio::MonoClip>(target).sample_rate;
    QStringList lines;
    lines << QString("Candidate lag: %1 ms (%2 frames)")
                 .arg(1000.0 * result.candidate_lag_frames / rate, 0, 'f', 1)
                 .arg(result.candidate_lag_frames);
    lines << QString("Compared overlap: %1 s").arg(static_cast<double>(result.overlap_frames) / rate, 0, 'f', 2);
    lines << QString("Spectral distance: %1").arg(result.spectral_loss, 0, 'f', 4);
    lines << QString("Envelope distance: %1").arg(result.envelope_loss, 0, 'f', 4);
    lines << QString("Candidate RMS level: %1 dB relative to target")
                 .arg(result.level_difference_db, 0, 'f', 2);
    lines << "" << "Lower component distances are closer. This is not a similarity percentage.";
    return {lines.join('\n'), true};
}

} // namespace

ComparePage::ComparePage(const QString& target_path, const QString& candidate_path, QWidget* parent)
    : QWidget(parent), job_(this) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(40, 38, 40, 32);
    layout->setSpacing(14);
    auto* heading = new QLabel("nothing sounds right");
    heading->setObjectName("pageHeading");
    auto* function = new QLabel("optimize / compare · offline aligned score");
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel("one more try.");
    subtitle->setObjectName("subtitle");
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);

    auto add_file_row = [this, layout](const QString& label, const QString& initial,
                                        QLineEdit*& edit, QPushButton*& choose) {
        auto* row = new QHBoxLayout;
        auto* title = new QLabel(label);
        edit = new QLineEdit(initial);
        edit->setReadOnly(true);
        edit->setAccessibleName(label);
        choose = new QPushButton("Choose WAV");
        row->addWidget(title);
        row->addWidget(edit, 1);
        row->addWidget(choose);
        layout->addLayout(row);
        connect(choose, &QPushButton::clicked, this, [this, edit, label] {
            const auto path = QFileDialog::getOpenFileName(this, "Choose " + label, {}, "WAV files (*.wav)");
            if (!path.isEmpty()) edit->setText(path);
        });
        connect(edit, &QLineEdit::textChanged, this, [this] { update_controls(); });
    };
    add_file_row("Target wet", target_path, target_path_, choose_target_);
    add_file_row("Candidate wet", candidate_path, candidate_path_, choose_candidate_);
    same_performance_ = new QCheckBox("Both WAVs render the same DI performance through two tones");
    same_performance_->setAccessibleName("Confirm same performance for aligned comparison");
    layout->addWidget(same_performance_);
    compare_button_ = new QPushButton("Compare offline");
    layout->addWidget(compare_button_);
    result_ = new QPlainTextEdit;
    result_->setReadOnly(true);
    result_->setAccessibleName("Aligned comparison result");
    result_->setPlainText("Choose two wet renders, then confirm they use the same DI performance.");
    layout->addWidget(result_, 1);
    status_ = new QLabel("Analysis runs on a worker. The pedal is not contacted.");
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    connect(same_performance_, &QCheckBox::toggled, this, [this] { update_controls(); });
    connect(compare_button_, &QPushButton::clicked, this, [this] { run_comparison(); });
    connect(&job_, &QFutureWatcher<ComparisonReport>::finished, this, [this] {
        const auto report = job_.result();
        result_->setPlainText(report.text);
        status_->setText(report.valid ? "Comparison complete. Device state was not changed."
                                      : "Comparison rejected. Check the WAVs and routing.");
        update_controls();
    });
    update_controls();
}

void ComparePage::update_controls() {
    const bool idle = !job_.isRunning();
    choose_target_->setEnabled(idle);
    choose_candidate_->setEnabled(idle);
    same_performance_->setEnabled(idle);
    compare_button_->setEnabled(idle && same_performance_->isChecked() &&
                                !target_path_->text().isEmpty() && !candidate_path_->text().isEmpty());
}

void ComparePage::run_comparison() {
    if (!compare_button_->isEnabled()) return;
    result_->setPlainText("Analyzing and aligning both WAVs...");
    status_->setText("Offline comparison is running on a worker.");
    const auto target = target_path_->text();
    const auto candidate = candidate_path_->text();
    compare_button_->setEnabled(false);
    job_.setFuture(QtConcurrent::run(compare_files, target, candidate));
    update_controls();
}

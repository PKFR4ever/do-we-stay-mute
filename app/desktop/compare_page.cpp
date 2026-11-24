#include "app/desktop/compare_page.hpp"

#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/audio/ab_playback.hpp"
#include "dwsm/matching/aligned_score.hpp"
#include "dwsm/matching/reference_score.hpp"

#include <QtConcurrent>
#include <QCheckBox>
#include <QComboBox>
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

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

namespace {

ComparisonReport compare_files(const QString& target_path, const QString& candidate_path,
                               bool aligned_mode) {
    std::ifstream target_file(std::filesystem::path(target_path.toStdWString()), std::ios::binary);
    std::ifstream candidate_file(std::filesystem::path(candidate_path.toStdWString()), std::ios::binary);
    if (!target_file || !candidate_file) return {"Cannot open one or both WAV files.", false};
    const auto target = dwsm::audio::read_mono_pcm16(target_file);
    const auto candidate = dwsm::audio::read_mono_pcm16(candidate_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&target))
        return {"Target: " + QString::fromUtf8(dwsm::audio::describe(*error)), false};
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&candidate))
        return {"Candidate: " + QString::fromUtf8(dwsm::audio::describe(*error)), false};
    if (!aligned_mode) {
        const auto score = dwsm::matching::score_reference(
            std::get<dwsm::audio::MonoClip>(target), std::get<dwsm::audio::MonoClip>(candidate));
        if (const auto* error = std::get_if<dwsm::matching::ReferenceError>(&score))
            return {"Cannot score: " + QString::fromUtf8(dwsm::matching::describe(*error)), false};
        const auto& result = std::get<dwsm::matching::ReferenceScore>(score);
        QStringList lines;
        lines << "Reference profile: unrelated guitar performances";
        lines << QString("Spectral-band distance: %1").arg(result.band_distance, 0, 'f', 4);
        lines << QString("Dynamics distance: %1 dB").arg(result.dynamics_distance_db, 0, 'f', 2);
        lines << QString("Attack-density distance: %1 /s").arg(result.onset_distance_hz, 0, 'f', 3);
        lines << QString("Candidate RMS level: %1 dB relative to reference")
                     .arg(result.level_difference_db, 0, 'f', 2);
        lines << "" << "Lower component distances are closer; no calibrated similarity percentage.";
        lines << "Pitch, riff, pickup, production, and other instruments can change these estimates.";
        return {lines.join('\n'), true};
    }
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

PlaybackFiles prepare_files(const QString& target_path, const QString& candidate_path,
                            const QString& directory) {
    std::ifstream target_file(std::filesystem::path(target_path.toStdWString()), std::ios::binary);
    std::ifstream candidate_file(std::filesystem::path(candidate_path.toStdWString()), std::ios::binary);
    if (!target_file || !candidate_file) return {{}, {}, "Cannot open one or both WAV files."};
    const auto target = dwsm::audio::read_mono_pcm16(target_file);
    const auto candidate = dwsm::audio::read_mono_pcm16(candidate_file);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&target))
        return {{}, {}, "Target: " + QString::fromUtf8(dwsm::audio::describe(*error))};
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&candidate))
        return {{}, {}, "Candidate: " + QString::fromUtf8(dwsm::audio::describe(*error))};
    const auto result = dwsm::audio::prepare_ab_playback(std::get<dwsm::audio::MonoClip>(target),
                                                          std::get<dwsm::audio::MonoClip>(candidate));
    if (const auto* error = std::get_if<dwsm::audio::PlaybackPrepError>(&result))
        return {{}, {}, QString::fromUtf8(dwsm::audio::describe(*error))};
    const auto& matched = std::get<dwsm::audio::MatchedPlayback>(result);
    const auto base = std::filesystem::path(directory.toStdWString());
    const auto target_wav = base / L"target-audition.wav";
    const auto candidate_wav = base / L"candidate-audition.wav";
    std::ofstream a(target_wav, std::ios::binary | std::ios::trunc);
    std::ofstream b(candidate_wav, std::ios::binary | std::ios::trunc);
    if (!a || !b || !dwsm::audio::write_mono_pcm16_wav(a, matched.sample_rate, matched.target) ||
        !dwsm::audio::write_mono_pcm16_wav(b, matched.sample_rate, matched.candidate))
        return {{}, {}, "Could not create temporary level-matched WAVs."};
    a.close();
    b.close();
    if (!a || !b) return {{}, {}, "Could not finish temporary level-matched WAVs."};
    return {QString::fromStdWString(target_wav.wstring()),
            QString::fromStdWString(candidate_wav.wstring()), {},
            matched.original_level_difference_db, matched.target_gain, matched.candidate_gain};
}

} // namespace

ComparePage::ComparePage(const QString& target_path, const QString& candidate_path, QWidget* parent)
    : QWidget(parent), job_(this), prepare_job_(this) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(40, 38, 40, 32);
    layout->setSpacing(14);
    auto* heading = new QLabel("nothing sounds right");
    heading->setObjectName("pageHeading");
    auto* function = new QLabel("optimize / compare · offline audio profiles");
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
        connect(edit, &QLineEdit::textChanged, this, [this] { invalidate_playback(); });
    };
    add_file_row("Target / reference", target_path, target_path_, choose_target_);
    add_file_row("Candidate wet", candidate_path, candidate_path_, choose_candidate_);
    mode_ = new QComboBox;
    mode_->setAccessibleName("Comparison mode");
    mode_->addItem("Same DI performance - aligned comparison");
    mode_->addItem("Different guitar performances - reference profile");
    layout->addWidget(mode_);
    same_performance_ = new QCheckBox("Both WAVs render the same DI performance through two tones");
    same_performance_->setAccessibleName("Confirm same performance for aligned comparison");
    layout->addWidget(same_performance_);
    mode_hint_ = new QLabel;
    mode_hint_->setWordWrap(true);
    mode_hint_->setObjectName("sidebarNote");
    layout->addWidget(mode_hint_);
    compare_button_ = new QPushButton("Compare offline");
    layout->addWidget(compare_button_);
    auto* playback_row = new QHBoxLayout;
    prepare_button_ = new QPushButton("Prepare level-matched A/B");
    play_target_button_ = new QPushButton("Play target A");
    play_candidate_button_ = new QPushButton("Play candidate B");
    stop_button_ = new QPushButton("Stop");
    playback_row->addWidget(prepare_button_);
    playback_row->addWidget(play_target_button_);
    playback_row->addWidget(play_candidate_button_);
    playback_row->addWidget(stop_button_);
    layout->addLayout(playback_row);
    result_ = new QPlainTextEdit;
    result_->setReadOnly(true);
    result_->setAccessibleName("Audio comparison result");
    result_->setPlainText("Choose two mono PCM16 WAVs and select their comparison mode.");
    layout->addWidget(result_, 1);
    status_ = new QLabel("Analysis runs on a worker. A/B uses Windows default output; no pedal preset command is sent.");
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    connect(same_performance_, &QCheckBox::toggled, this, [this] { invalidate_playback(); });
    connect(mode_, &QComboBox::currentIndexChanged, this, [this] {
        const bool aligned = mode_->currentIndex() == 0;
        same_performance_->setVisible(aligned);
        mode_hint_->setText(aligned
            ? "Aligned mode requires two wet renders of the same DI performance and uses time alignment."
            : "Reference mode summarizes isolated guitar from different performances. Riffs, pitch, "
              "pickups and production affect the result; listen before deciding.");
        result_->setPlainText("Choose two mono PCM16 WAVs, then compare.");
        invalidate_playback();
    });
    connect(compare_button_, &QPushButton::clicked, this, [this] { run_comparison(); });
    connect(prepare_button_, &QPushButton::clicked, this, [this] { prepare_playback(); });
    connect(play_target_button_, &QPushButton::clicked, this, [this] { play(false); });
    connect(play_candidate_button_, &QPushButton::clicked, this, [this] { play(true); });
    connect(stop_button_, &QPushButton::clicked, this, [this] {
        PlaySoundW(nullptr, nullptr, 0);
        status_->setText("Audition stopped. Original WAVs are unchanged.");
    });
    connect(&prepare_job_, &QFutureWatcher<PlaybackFiles>::finished, this, [this] {
        prepared_ = prepare_job_.result();
        if (!prepared_.error.isEmpty()) status_->setText("A/B preparation failed: " + prepared_.error);
        else status_->setText(QString("A/B ready. Original candidate level: %1 dB vs target. "
                                      "Playback gains A=%2, B=%3 (attenuation only).")
                                  .arg(prepared_.original_level_difference_db, 0, 'f', 2)
                                  .arg(prepared_.target_gain, 0, 'f', 3)
                                  .arg(prepared_.candidate_gain, 0, 'f', 3));
        update_controls();
    });
    connect(&job_, &QFutureWatcher<ComparisonReport>::finished, this, [this] {
        const auto report = job_.result();
        result_->setPlainText(report.text);
        status_->setText(report.valid ? "Comparison complete. Device state was not changed."
                                      : "Comparison rejected. Check the WAVs and routing.");
        update_controls();
    });
    mode_hint_->setText("Aligned mode requires two wet renders of the same DI performance and uses time alignment.");
    update_controls();
}

ComparePage::~ComparePage() {
    PlaySoundW(nullptr, nullptr, 0);
    job_.waitForFinished();
    prepare_job_.waitForFinished();
}

void ComparePage::update_controls() {
    const bool idle = !job_.isRunning() && !prepare_job_.isRunning();
    choose_target_->setEnabled(idle);
    choose_candidate_->setEnabled(idle);
    mode_->setEnabled(idle);
    same_performance_->setEnabled(idle);
    const bool mode_ready = mode_->currentIndex() == 1 || same_performance_->isChecked();
    compare_button_->setEnabled(idle && mode_ready &&
                                !target_path_->text().isEmpty() && !candidate_path_->text().isEmpty());
    prepare_button_->setEnabled(compare_button_->isEnabled() && temp_.isValid());
    const bool ready = idle && mode_ready && prepared_.error.isEmpty() &&
                       !prepared_.target_path.isEmpty() && !prepared_.candidate_path.isEmpty();
    play_target_button_->setEnabled(ready);
    play_candidate_button_->setEnabled(ready);
    stop_button_->setEnabled(ready);
}

void ComparePage::run_comparison() {
    if (!compare_button_->isEnabled()) return;
    const bool aligned = mode_->currentIndex() == 0;
    result_->setPlainText(aligned ? "Analyzing and aligning both WAVs..."
                                   : "Summarizing both guitar performances...");
    status_->setText("Offline comparison is running on a worker.");
    const auto target = target_path_->text();
    const auto candidate = candidate_path_->text();
    compare_button_->setEnabled(false);
    job_.setFuture(QtConcurrent::run(compare_files, target, candidate, aligned));
    update_controls();
}

void ComparePage::prepare_playback() {
    if (!prepare_button_->isEnabled()) return;
    PlaySoundW(nullptr, nullptr, 0);
    prepared_ = {};
    status_->setText("Preparing level-matched temporary WAVs on a worker...");
    prepare_job_.setFuture(QtConcurrent::run(prepare_files, target_path_->text(),
                                            candidate_path_->text(), temp_.path()));
    update_controls();
}

void ComparePage::invalidate_playback() {
    PlaySoundW(nullptr, nullptr, 0);
    prepared_ = {};
    update_controls();
}

void ComparePage::play(bool candidate) {
    const auto path = candidate ? prepared_.candidate_path : prepared_.target_path;
    if (path.isEmpty()) return;
    if (!PlaySoundW(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr,
                    SND_FILENAME | SND_ASYNC | SND_NODEFAULT)) {
        status_->setText("Windows could not start WAV playback on the default output device.");
    } else {
        status_->setText(candidate ? "Playing level-matched candidate B."
                                    : "Playing level-matched target A.");
    }
}

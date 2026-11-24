#include "app/desktop/compare_page.hpp"

#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/audio/ab_playback.hpp"
#include "dwsm/matching/aligned_score.hpp"
#include "dwsm/matching/reference_score.hpp"
#include "dwsm/matching/candidate_quality.hpp"

#include <QtConcurrent>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <filesystem>
#include <fstream>
#include <variant>
#include <algorithm>
#include <cstddef>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>

class WaveformOverview final : public QWidget {
public:
    explicit WaveformOverview(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(118);
        setAccessibleName("Target and candidate waveform overview");
    }
    void show_report(const ComparisonReport& report) {
        target_ = report.target_wave;
        candidate_ = report.candidate_wave;
        target_seconds_ = report.target_seconds;
        candidate_seconds_ = report.candidate_seconds;
        update();
    }
    void clear() {
        target_.clear();
        candidate_.clear();
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor("#1d1d20"));
        painter.setPen(QColor("#55565c"));
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
        auto draw_wave = [&](const std::vector<WaveformBucket>& buckets, int top,
                             const QString& label, double seconds, const QColor& color) {
            painter.setPen(QColor("#d9d4cb"));
            painter.drawText(QRect(12, top, width() - 24, 16), Qt::AlignLeft | Qt::AlignVCenter,
                             label + "  " + QString::number(seconds, 'f', 2) + " s");
            const QRect area(12, top + 17, width() - 24, 29);
            painter.setPen(QColor("#45464b"));
            painter.drawLine(area.left(), area.center().y(), area.right(), area.center().y());
            if (buckets.empty() || area.width() <= 0) return;
            painter.setPen(color);
            const float half_height = area.height() / 2.0f;
            for (int x = 0; x < area.width(); ++x) {
                const auto index = std::min<std::size_t>(buckets.size() - 1,
                    static_cast<std::size_t>(x) * buckets.size() /
                        static_cast<std::size_t>(area.width()));
                const auto& bucket = buckets[index];
                const int y1 = area.center().y() - static_cast<int>(bucket.maximum * half_height);
                const int y2 = area.center().y() - static_cast<int>(bucket.minimum * half_height);
                painter.drawLine(area.left() + x, y1, area.left() + x, y2);
            }
        };
        if (target_.empty() || candidate_.empty()) {
            painter.setPen(QColor("#aaa9a6"));
            painter.drawText(rect(), Qt::AlignCenter,
                             "Compare two WAVs to inspect their waveform overview.");
            return;
        }
        draw_wave(target_, 8, "Target / reference", target_seconds_, QColor("#d7d0c4"));
        draw_wave(candidate_, 62, "Candidate wet", candidate_seconds_, QColor("#8cafc6"));
    }
private:
    std::vector<WaveformBucket> target_;
    std::vector<WaveformBucket> candidate_;
    double target_seconds_{};
    double candidate_seconds_{};
};

namespace {

std::vector<WaveformBucket> overview(const dwsm::audio::MonoClip& clip) {
    constexpr std::size_t bins = 512;
    std::vector<WaveformBucket> result;
    result.reserve(bins);
    for (std::size_t i = 0; i < bins; ++i) {
        const std::size_t begin = i * clip.samples.size() / bins;
        const std::size_t end = (i + 1) * clip.samples.size() / bins;
        if (begin == end) {
            result.push_back({0, 0});
            continue;
        }
        const auto [lowest, highest] = std::minmax_element(
            clip.samples.begin() + static_cast<std::ptrdiff_t>(begin),
            clip.samples.begin() + static_cast<std::ptrdiff_t>(end));
        result.push_back({*lowest, *highest});
    }
    return result;
}

ComparisonReport with_overview(QString text, bool valid,
                               const dwsm::audio::MonoClip& target,
                               const dwsm::audio::MonoClip& candidate) {
    return {std::move(text), valid, overview(target), overview(candidate),
            static_cast<double>(target.samples.size()) / target.sample_rate,
            static_cast<double>(candidate.samples.size()) / candidate.sample_rate};
}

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
    const auto& target_clip = std::get<dwsm::audio::MonoClip>(target);
    const auto& candidate_clip = std::get<dwsm::audio::MonoClip>(candidate);
    if (!aligned_mode) {
        const auto score = dwsm::matching::score_reference(target_clip, candidate_clip);
        if (const auto* error = std::get_if<dwsm::matching::ReferenceError>(&score))
            return with_overview("Cannot score: " +
                                 QString::fromUtf8(dwsm::matching::describe(*error)),
                                 false, target_clip, candidate_clip);
        const auto& result = std::get<dwsm::matching::ReferenceScore>(score);
        QStringList lines;
        lines << "Reference profile: unrelated guitar performances";
        lines << QString("Spectral-band distance: %1").arg(result.band_distance, 0, 'f', 4);
        lines << QString("Dynamics distance: %1 dB").arg(result.dynamics_distance_db, 0, 'f', 2);
        lines << QString("Attack-density distance: %1 /s").arg(result.onset_distance_hz, 0, 'f', 3);
        lines << QString("Candidate RMS level: %1 dB relative to reference")
                     .arg(result.level_difference_db, 0, 'f', 2);
        const auto quality = dwsm::matching::assess_candidate_quality(result);
        if (quality.much_quieter)
            lines << "Review candidate: its RMS is more than 12 dB below the reference; a low spectral distance alone is misleading.";
        if (quality.much_less_dynamic)
            lines << "Review candidate: its active-window dynamics are more than 6 dB below the reference; listen for overcompression.";
        lines << "" << "Lower component distances are closer; no calibrated similarity percentage.";
        lines << "Pitch, riff, pickup, overdubs, vocals/drums, and stereo production can change these estimates.";
        return with_overview(lines.join('\n'), true, target_clip, candidate_clip);
    }
    const auto score = dwsm::matching::score_aligned_resampled(target_clip, candidate_clip);
    if (const auto* error = std::get_if<dwsm::matching::ScoreError>(&score))
        return with_overview("Cannot score: " +
                             QString::fromUtf8(dwsm::matching::describe(*error)),
                             false, target_clip, candidate_clip);
    const auto result = std::get<dwsm::matching::AlignedScore>(score);
    const auto rate = target_clip.sample_rate;
    QStringList lines;
    if (target_clip.sample_rate != candidate_clip.sample_rate)
        lines << QString("Candidate resampled from %1 Hz to %2 Hz for analysis.")
                     .arg(candidate_clip.sample_rate).arg(rate);
    lines << QString("Candidate lag: %1 ms (%2 frames)")
                 .arg(1000.0 * result.candidate_lag_frames / rate, 0, 'f', 1)
                 .arg(result.candidate_lag_frames);
    lines << QString("Compared overlap: %1 s").arg(static_cast<double>(result.overlap_frames) / rate, 0, 'f', 2);
    lines << QString("Spectral distance: %1").arg(result.spectral_loss, 0, 'f', 4);
    lines << QString("Envelope distance: %1").arg(result.envelope_loss, 0, 'f', 4);
    lines << QString("Candidate RMS level: %1 dB relative to target")
                 .arg(result.level_difference_db, 0, 'f', 2);
    lines << "" << "Lower component distances are closer. This is not a similarity percentage.";
    return with_overview(lines.join('\n'), true, target_clip, candidate_clip);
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
    const auto result = dwsm::audio::prepare_ab_playback_resampled(
        std::get<dwsm::audio::MonoClip>(target),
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
    layout->setContentsMargins(24, 32, 24, 24);
    layout->setSpacing(14);
    auto* heading = new QLabel("nothing sounds right");
    heading->setObjectName("pageHeading");
    heading->setWordWrap(true);
    auto* function = new QLabel("optimize / compare · offline audio profiles");
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel("one more try.");
    subtitle->setObjectName("subtitle");
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);

    auto add_file_row = [this, layout](const QString& label, const QString& initial,
                                        QLineEdit*& edit, QPushButton*& choose) {
        auto* row = new QVBoxLayout;
        auto* title = new QLabel(label);
        edit = new QLineEdit(initial);
        edit->setReadOnly(true);
        edit->setAccessibleName(label);
        choose = new QPushButton("Choose WAV");
        choose->setAccessibleName("Choose " + label + " WAV");
        row->addWidget(title);
        row->addWidget(edit);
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
    mode_->addItem("Same DI - aligned");
    mode_->addItem("Different takes - reference");
    layout->addWidget(mode_);
    same_performance_ = new QCheckBox("Both WAVs render the same DI performance\nthrough two tones");
    same_performance_->setAccessibleName("Confirm same performance for aligned comparison");
    layout->addWidget(same_performance_);
    mode_hint_ = new QLabel;
    mode_hint_->setWordWrap(true);
    mode_hint_->setObjectName("sidebarNote");
    layout->addWidget(mode_hint_);
    compare_button_ = new QPushButton("Compare offline");
    layout->addWidget(compare_button_);
    waveform_ = new WaveformOverview;
    layout->addWidget(waveform_);
    auto* playback_row = new QGridLayout;
    prepare_button_ = new QPushButton("Prepare level-matched A/B");
    play_target_button_ = new QPushButton("Play target A");
    play_candidate_button_ = new QPushButton("Play candidate B");
    stop_button_ = new QPushButton("Stop");
    playback_row->addWidget(prepare_button_, 0, 0);
    playback_row->addWidget(play_target_button_, 0, 1);
    playback_row->addWidget(play_candidate_button_, 1, 0);
    playback_row->addWidget(stop_button_, 1, 1);
    layout->addLayout(playback_row);
    result_ = new QPlainTextEdit;
    result_->setReadOnly(true);
    result_->setTabChangesFocus(true);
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
            : "Reference mode needs a mono isolated guitar stem. Vocals, drums, overdubs, "
              "wide stereo effects, different pitches or riffs, and pickups can dominate the "
              "estimate. Prefer a similar phrase and listen before deciding.");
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
        waveform_->show_report(report);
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
    waveform_->clear();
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

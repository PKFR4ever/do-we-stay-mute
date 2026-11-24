#include "app/desktop/audio_import_page.hpp"

#include <QtConcurrent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QSplitter>
#include <QVBoxLayout>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <variant>

namespace {

ClipReport inspect_clip(const QString& path) {
    ClipReport report;
    report.path = path;
    std::ifstream file(std::filesystem::path(path.toStdWString()), std::ios::binary);
    if (!file) {
        report.error = "Cannot open WAV file.";
        return report;
    }
    const auto inspected = dwsm::audio::inspect_wav(file);
    if (const auto* error = std::get_if<dwsm::audio::WavError>(&inspected)) {
        report.error = QString::fromUtf8(dwsm::audio::describe(*error));
        return report;
    }
    report.info = std::get<dwsm::audio::WavInfo>(inspected);
    const auto analyzed = dwsm::audio::analyze_wav_levels(file);
    if (const auto* levels = std::get_if<dwsm::audio::WavLevels>(&analyzed)) {
        report.levels = *levels;
    } else if (const auto* error = std::get_if<dwsm::audio::LevelsError>(&analyzed)) {
        report.error = QString::fromUtf8(dwsm::audio::describe(*error));
    } else if (const auto* error = std::get_if<dwsm::audio::WavError>(&analyzed)) {
        report.error = QString::fromUtf8(dwsm::audio::describe(*error));
    }
    return report;
}

QString format_report(const std::optional<ClipReport>& report) {
    if (!report) return "Choose a WAV file to inspect.";
    QStringList lines;
    lines << report->path;
    if (!report->info) return lines.join('\n') + "\n\nInvalid WAV: " + report->error;
    const auto& info = *report->info;
    lines << QString("%1 Hz · %2 channel(s) · %3 bit · %4 s")
                 .arg(info.sample_rate).arg(info.channels).arg(info.bits_per_sample)
                 .arg(info.duration_seconds, 0, 'f', 3);
    lines << QString("%1 frames").arg(info.frames);
    if (report->levels) {
        for (std::size_t channel = 0; channel < report->levels->channels.size(); ++channel) {
            const auto& levels = report->levels->channels[channel];
            const auto rms = levels.rms > 0.0 ? 20.0 * std::log10(levels.rms) : -120.0;
            const auto peak = levels.peak > 0.0 ? 20.0 * std::log10(levels.peak) : -120.0;
            lines << QString("Channel %1: RMS %2 dBFS · peak %3 dBFS · clipped samples %4")
                         .arg(channel + 1).arg(rms, 0, 'f', 1).arg(peak, 0, 'f', 1)
                         .arg(levels.clipped_samples);
        }
    }
    if (!report->error.isEmpty()) lines << "Analysis note: " + report->error;
    return lines.join('\n');
}

} // namespace

AudioImportPage::AudioImportPage(const QString& reference_path, const QString& di_path,
                                 QWidget* parent)
    : QWidget(parent), reference_job_(this), di_job_(this) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 32, 24, 24);
    layout->setSpacing(12);
    auto* heading = new QLabel("almost the same sound");
    heading->setObjectName("pageHeading");
    heading->setWordWrap(true);
    auto* function = new QLabel("tone match · audio preflight");
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel("find the sound you almost remember.");
    subtitle->setObjectName("subtitle");
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);

    auto* reference_row = new QVBoxLayout;
    reference_path_ = new QLineEdit;
    reference_path_->setReadOnly(true);
    reference_path_->setAccessibleName("Selected reference guitar WAV path");
    reference_path_->setPlaceholderText("Reference guitar WAV");
    reference_button_ = new QPushButton("Choose reference");
    reference_row->addWidget(reference_path_);
    reference_row->addWidget(reference_button_);
    layout->addLayout(reference_row);
    auto* di_row = new QVBoxLayout;
    di_path_ = new QLineEdit;
    di_path_->setReadOnly(true);
    di_path_->setAccessibleName("Selected clean DI WAV path");
    di_path_->setPlaceholderText("Clean DI WAV");
    di_button_ = new QPushButton("Choose DI");
    di_row->addWidget(di_path_);
    di_row->addWidget(di_button_);
    layout->addLayout(di_row);

    reports_ = new QSplitter(Qt::Horizontal);
    reference_report_ = new QPlainTextEdit;
    reference_report_->setReadOnly(true);
    reference_report_->setTabChangesFocus(true);
    reference_report_->setAccessibleName("Reference WAV inspection");
    di_report_ = new QPlainTextEdit;
    di_report_->setReadOnly(true);
    di_report_->setTabChangesFocus(true);
    di_report_->setAccessibleName("DI WAV inspection");
    reports_->addWidget(reference_report_);
    reports_->addWidget(di_report_);
    reports_->setSizes({450, 450});
    reports_->setChildrenCollapsible(false);
    layout->addWidget(reports_, 1);
    status_ = new QLabel("Choose reference and DI WAV files. For unrelated references, prefer "
                         "one isolated guitar take; avoid vocals, drums, and overdubs. "
                         "This is a local preflight only.");
    status_->setWordWrap(true);
    status_->setObjectName("sidebarNote");
    layout->addWidget(status_);
    reference_report_->setPlainText(format_report(reference_));
    di_report_->setPlainText(format_report(di_));

    connect(reference_button_, &QPushButton::clicked, this, [this] { choose_reference(); });
    connect(di_button_, &QPushButton::clicked, this, [this] { choose_di(); });
    connect(&reference_job_, &QFutureWatcher<ClipReport>::finished, this, [this] {
        reference_ = reference_job_.result();
        reference_button_->setEnabled(true);
        render();
    });
    connect(&di_job_, &QFutureWatcher<ClipReport>::finished, this, [this] {
        di_ = di_job_.result();
        di_button_->setEnabled(true);
        render();
    });
    if (!reference_path.isEmpty()) analyze_reference(reference_path);
    if (!di_path.isEmpty()) analyze_di(di_path);
}

void AudioImportPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    const auto orientation = width() < 700 ? Qt::Vertical : Qt::Horizontal;
    if (reports_->orientation() != orientation) {
        reports_->setOrientation(orientation);
        reports_->setSizes({1, 1});
    }
}

void AudioImportPage::choose_reference() {
    const auto path = QFileDialog::getOpenFileName(this, "Choose reference WAV", {},
                                                   "WAV files (*.wav)");
    if (!path.isEmpty()) analyze_reference(path);
}

void AudioImportPage::choose_di() {
    const auto path = QFileDialog::getOpenFileName(this, "Choose clean DI WAV", {},
                                                   "WAV files (*.wav)");
    if (!path.isEmpty()) analyze_di(path);
}

void AudioImportPage::analyze_reference(const QString& path) {
    if (reference_job_.isRunning()) return;
    reference_path_->setText(path);
    reference_.reset();
    reference_report_->setPlainText("Analyzing reference WAV...");
    reference_button_->setEnabled(false);
    reference_job_.setFuture(QtConcurrent::run(inspect_clip, path));
}

void AudioImportPage::analyze_di(const QString& path) {
    if (di_job_.isRunning()) return;
    di_path_->setText(path);
    di_.reset();
    di_report_->setPlainText("Analyzing DI WAV...");
    di_button_->setEnabled(false);
    di_job_.setFuture(QtConcurrent::run(inspect_clip, path));
}

void AudioImportPage::render() {
    reference_report_->setPlainText(format_report(reference_));
    di_report_->setPlainText(format_report(di_));
    if (!reference_ || !di_) {
        status_->setText("Choose both files for a format comparison. For unrelated references, "
                         "prefer isolated guitar without vocals, drums, or overdubs. "
                         "No hardware action occurs.");
        return;
    }
    if (!reference_->info || !di_->info) {
        status_->setText("At least one WAV is invalid. Choose another file.");
        return;
    }
    QStringList notes;
    if (reference_->info->sample_rate == di_->info->sample_rate) {
        notes << "Sample rates match.";
    } else {
        notes << "Sample rates differ; resampling would be needed before aligned comparison.";
    }
    if (reference_->info->frames == di_->info->frames) {
        notes << "Frame counts match.";
    } else {
        notes << "Durations differ; trimming/alignment would be needed.";
    }
    for (const auto* report : {&*reference_, &*di_}) {
        if (!report->levels) continue;
        for (const auto& channel : report->levels->channels) {
            if (channel.clipped_samples > 0) notes << "Clipping detected; choose a cleaner take.";
            if (channel.rms < 0.001) notes << "A channel is nearly silent; check routing.";
        }
    }
    if (reference_->info->channels > 1)
        notes << "Stereo reference effects can mask the guitar tone; choose a suitable mono stem for scoring.";
    notes << "Different pitches, riffs, pickups, and playing dynamics lower confidence in unrelated-reference matching.";
    notes << "Matching the performance and hardware tone still requires separate verification.";
    status_->setText(notes.join(' '));
}

#include "app/desktop/project_dialog.hpp"

#include "dwsm/audio/mono_clip.hpp"
#include "dwsm/matching/aligned_score.hpp"
#include "dwsm/matching/reference_score.hpp"
#include "dwsm/matching/candidate_quality.hpp"

#include <QtConcurrent>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUuid>
#include <QVBoxLayout>

#include <sstream>
#include <algorithm>
#include <variant>
#include <utility>

namespace {
QString qtext(const std::string& bytes) { return QString::fromUtf8(bytes.data(), bytes.size()); }
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }

ProjectScoreResult score_attached(dwsm::services::CandidateRecord record,
                                  QByteArray reference_data, QByteArray candidate_data) {
    auto decode = [](const QByteArray& data) {
        const std::string bytes(data.constData(), static_cast<std::size_t>(data.size()));
        std::istringstream stream(bytes, std::ios::binary);
        return dwsm::audio::read_mono_pcm16(stream);
    };
    const auto reference = decode(reference_data);
    const auto candidate = decode(candidate_data);
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&reference))
        return {{}, "Reference WAV: " + QString::fromUtf8(dwsm::audio::describe(*error))};
    if (const auto* error = std::get_if<dwsm::audio::MonoReadError>(&candidate))
        return {{}, "Candidate WAV: " + QString::fromUtf8(dwsm::audio::describe(*error))};
    const auto& target_clip = std::get<dwsm::audio::MonoClip>(reference);
    const auto& candidate_clip = std::get<dwsm::audio::MonoClip>(candidate);
    QStringList warnings;
    if (record.metric_profile == "aligned") {
        const auto scored = dwsm::matching::score_aligned_resampled(target_clip, candidate_clip);
        if (const auto* error = std::get_if<dwsm::matching::ScoreError>(&scored))
            return {{}, "Aligned score: " + QString::fromUtf8(dwsm::matching::describe(*error))};
        const auto& value = std::get<dwsm::matching::AlignedScore>(scored);
        if (target_clip.sample_rate != candidate_clip.sample_rate)
            warnings << "candidate resampled to reference rate for analysis";
        record.spectral_distance = value.spectral_loss;
        record.dynamics_distance = value.envelope_loss;
        record.level_difference_db = value.level_difference_db;
        if (value.level_difference_db < -12.0)
            warnings << "candidate is more than 12 dB quieter";
    } else {
        const auto scored = dwsm::matching::score_reference(target_clip, candidate_clip);
        if (const auto* error = std::get_if<dwsm::matching::ReferenceError>(&scored))
            return {{}, "Reference score: " + QString::fromUtf8(dwsm::matching::describe(*error))};
        const auto& value = std::get<dwsm::matching::ReferenceScore>(scored);
        record.spectral_distance = value.band_distance;
        record.dynamics_distance = value.dynamics_distance_db;
        record.level_difference_db = value.level_difference_db;
        record.attack_distance = value.onset_distance_hz;
        const auto quality = dwsm::matching::assess_candidate_quality(value);
        if (quality.much_quieter) warnings << "candidate is more than 12 dB quieter";
        if (quality.much_less_dynamic) warnings << "candidate has much less dynamics";
    }
    return {std::move(record), {}, warnings.join("; ")};
}
}

ProjectDialog::ProjectDialog(dwsm::services::ToneLibrary& library, QWidget* parent)
    : QDialog(parent), library_(library) {
    setWindowTitle("Tone projects - local history");
    resize(850, 650);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel("A project links reference and DI attachments to scored local preset revisions. "
                            "This does not read or write a pedal slot.");
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* top = new QHBoxLayout;
    project_choice_ = new QComboBox;
    project_choice_->setAccessibleName("Choose local tone project");
    new_button_ = new QPushButton("New project");
    import_button_ = new QPushButton("Import project archive");
    top->addWidget(project_choice_, 1);
    top->addWidget(new_button_);
    top->addWidget(import_button_);
    layout->addLayout(top);

    auto* form = new QFormLayout;
    name_ = new QLineEdit;
    name_->setAccessibleName("Tone project name");
    notes_ = new QPlainTextEdit;
    notes_->setAccessibleName("Tone project notes");
    notes_->setTabChangesFocus(true);
    notes_->setMaximumHeight(90);
    reference_ = new QComboBox;
    di_ = new QComboBox;
    reference_->setAccessibleName("Reference guitar WAV attachment");
    di_->setAccessibleName("Clean DI WAV attachment");
    form->addRow("Project name", name_);
    form->addRow("Reference WAV", reference_);
    form->addRow("DI WAV", di_);
    form->addRow("Notes", notes_);
    layout->addLayout(form);
    save_button_ = new QPushButton("Save local project");
    archive_button_ = new QPushButton("Archive this project");
    auto* save_row = new QHBoxLayout;
    save_row->addWidget(save_button_);
    save_row->addWidget(archive_button_);
    save_row->addStretch();
    layout->addLayout(save_row);

    layout->addWidget(new QLabel("Candidate history - exact saved preset revisions"));
    history_ = new QListWidget;
    history_->setAccessibleName("Scored local candidates");
    layout->addWidget(history_, 1);
    auto* decisions = new QHBoxLayout;
    score_button_ = new QPushButton("Score attached candidate");
    keep_button_ = new QPushButton("Keep this");
    retry_button_ = new QPushButton("Try again");
    branch_button_ = new QPushButton("Continue from here");
    decisions->addWidget(score_button_);
    decisions->addWidget(keep_button_);
    decisions->addWidget(retry_button_);
    decisions->addWidget(branch_button_);
    decisions->addStretch();
    layout->addLayout(decisions);
    status_ = new QLabel;
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(close);

    connect(project_choice_, &QComboBox::currentIndexChanged, this, [this] {
        if (loading_) return;
        if (!load_selected()) {
            QSignalBlocker block(project_choice_);
            project_choice_->setCurrentIndex(project_choice_->findData(qtext(project_.id)));
        }
    });
    connect(new_button_, &QPushButton::clicked, this, [this] { create_new(); });
    connect(import_button_, &QPushButton::clicked, this, [this] { import_archive(); });
    connect(score_button_, &QPushButton::clicked, this, [this] { score_candidate(); });
    connect(archive_button_, &QPushButton::clicked, this, [this] { export_archive(); });
    connect(&score_job_, &QFutureWatcher<ProjectScoreResult>::finished, this, [this] {
        set_scoring_busy(false);
        const auto result = score_job_.result();
        if (!result.error.isEmpty()) {
            status_->setText("Candidate rejected: " + result.error);
            return;
        }
        if (result.candidate.project_id != project_.id) {
            status_->setText("Project changed during analysis; score was not saved.");
            return;
        }
        if (const auto error = library_.append_candidate(result.candidate)) {
            status_->setText("Cannot save candidate: " + qtext(error->message));
            return;
        }
        const auto loaded = library_.load_project(project_.id);
        if (const auto* project = std::get_if<dwsm::services::ToneProject>(&loaded)) {
            project_.candidates = project->candidates;
            refresh_history(qtext(result.candidate.id));
        }
        status_->setText("Offline score and exact local revision saved. " +
                         (result.warning.isEmpty()
                              ? QString("Audition before choosing keep or retry.")
                              : QString("Review quality: %1. Audition before choosing.")
                                    .arg(result.warning)));
    });
    connect(save_button_, &QPushButton::clicked, this, [this] { save(); });
    connect(name_, &QLineEdit::textChanged, this, [this] { mark_dirty(); });
    connect(notes_, &QPlainTextEdit::textChanged, this, [this] { mark_dirty(); });
    connect(reference_, &QComboBox::currentIndexChanged, this, [this] { mark_dirty(); });
    connect(di_, &QComboBox::currentIndexChanged, this, [this] { mark_dirty(); });
    connect(history_, &QListWidget::currentRowChanged, this, [this] {
        const bool selected = history_->currentItem() != nullptr;
        keep_button_->setEnabled(selected);
        retry_button_->setEnabled(selected);
        branch_button_->setEnabled(selected);
    });
    connect(keep_button_, &QPushButton::clicked, this, [this] { decide("keep"); });
    connect(retry_button_, &QPushButton::clicked, this, [this] { decide("retry"); });
    connect(branch_button_, &QPushButton::clicked, this, [this] { branch_candidate(); });
    connect(close, &QDialogButtonBox::rejected, this, &ProjectDialog::reject);

    refresh_sources();
    refresh_projects();
    load_selected();
}

void ProjectDialog::refresh_sources() {
    QSignalBlocker ref_block(reference_);
    QSignalBlocker di_block(di_);
    reference_->clear();
    di_->clear();
    reference_->addItem("(none)", "");
    di_->addItem("(none)", "");
    const auto presets = library_.search();
    const auto* rows = std::get_if<std::vector<dwsm::services::PresetSummary>>(&presets);
    if (!rows) {
        status_->setText("Cannot list local presets for audio sources.");
        return;
    }
    for (const auto& preset : *rows) {
        const auto sources = library_.audio_sources(preset.id);
        const auto* audio = std::get_if<std::vector<dwsm::services::AudioSourceSummary>>(&sources);
        if (!audio) continue;
        for (const auto& source : *audio) {
            const auto label = qtext(source.filename) + " - " + qtext(preset.name);
            if (source.role == "reference") reference_->addItem(label, qtext(source.id));
            if (source.role == "di") di_->addItem(label, qtext(source.id));
        }
    }
}

void ProjectDialog::refresh_projects(const QString& selected) {
    const auto listed = library_.list_projects();
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&listed)) {
        status_->setText(qtext(error->message));
        return;
    }
    QSignalBlocker block(project_choice_);
    project_choice_->clear();
    for (const auto& [id, name] :
         std::get<std::vector<std::pair<std::string, std::string>>>(listed))
        project_choice_->addItem(qtext(name), qtext(id));
    const auto index = project_choice_->findData(selected);
    if (index >= 0) project_choice_->setCurrentIndex(index);
}

bool ProjectDialog::resolve_unsaved() {
    if (!dirty_) return true;
    const auto answer = QMessageBox::question(this, "Unsaved local project",
        "Save project changes before leaving?", QMessageBox::Save | QMessageBox::Discard |
                                              QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel) return false;
    if (answer == QMessageBox::Save) return save();
    dirty_ = false;
    save_button_->setEnabled(false);
    return true;
}

bool ProjectDialog::load_selected() {
    const auto id = project_choice_->currentData().toString();
    if (!resolve_unsaved()) return false;
    {
        QSignalBlocker block(project_choice_);
        project_choice_->setCurrentIndex(id.isEmpty() ? -1 : project_choice_->findData(id));
    }
    if (id.isEmpty()) {
        project_ = {};
        loading_ = true;
        name_->clear();
        notes_->clear();
        reference_->setCurrentIndex(0);
        di_->setCurrentIndex(0);
        history_->clear();
        loading_ = false;
        dirty_ = false;
        save_button_->setEnabled(false);
        score_button_->setEnabled(false);
        archive_button_->setEnabled(false);
        status_->setText("Create a local project to organize a reference and candidate history.");
        return true;
    }
    const auto loaded = library_.load_project(utf8(id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&loaded)) {
        status_->setText(qtext(error->message));
        return false;
    }
    project_ = std::get<dwsm::services::ToneProject>(loaded);
    loading_ = true;
    name_->setText(qtext(project_.name));
    notes_->setPlainText(qtext(project_.notes));
    const int ref_index = reference_->findData(qtext(project_.reference_audio_id));
    const int di_index = di_->findData(qtext(project_.di_audio_id));
    reference_->setCurrentIndex(ref_index >= 0 ? ref_index : 0);
    di_->setCurrentIndex(di_index >= 0 ? di_index : 0);
    refresh_history();
    loading_ = false;
    dirty_ = false;
    save_button_->setEnabled(false);
    score_button_->setEnabled(true);
    archive_button_->setEnabled(true);
    status_->setText("Loaded local project. Candidate choices never change device slots.");
    return true;
}

bool ProjectDialog::save() {
    if (project_.id.empty()) return false;
    auto updated = project_;
    updated.name = utf8(name_->text().trimmed());
    updated.notes = utf8(notes_->toPlainText());
    updated.reference_audio_id = utf8(reference_->currentData().toString());
    updated.di_audio_id = utf8(di_->currentData().toString());
    if (const auto error = library_.save_project(updated)) {
        QMessageBox::warning(this, "Save project", qtext(error->message));
        return false;
    }
    project_ = std::move(updated);
    dirty_ = false;
    save_button_->setEnabled(false);
    refresh_projects(qtext(project_.id));
    status_->setText("Local project saved. Pedal state was not changed.");
    return true;
}

void ProjectDialog::create_new() {
    if (!resolve_unsaved()) return;
    load_selected();
    bool accepted = false;
    const auto name = QInputDialog::getText(this, "New tone project", "Project name:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    project_ = {};
    project_.id = utf8(QUuid::createUuid().toString(QUuid::WithoutBraces));
    loading_ = true;
    name_->setText(name);
    notes_->clear();
    reference_->setCurrentIndex(0);
    di_->setCurrentIndex(0);
    history_->clear();
    project_choice_->setCurrentIndex(-1);
    loading_ = false;
    dirty_ = true;
    save_button_->setEnabled(true);
    score_button_->setEnabled(true);
    archive_button_->setEnabled(true);
    status_->setText("New project is unsaved. Choose attached sources and save locally.");
}

void ProjectDialog::refresh_history(const QString& selected) {
    history_->clear();
    for (const auto& candidate : project_.candidates) {
        auto* item = new QListWidgetItem(
            qtext(candidate.decision) + "  |  " + qtext(candidate.preset_id) +
            " r" + QString::number(candidate.revision) + "  |  " +
            qtext(candidate.metric_profile) + "  |  spectral " +
            QString::number(candidate.spectral_distance, 'f', 4) +
            ", dynamics " + QString::number(candidate.dynamics_distance, 'f', 4), history_);
        item->setData(Qt::UserRole, qtext(candidate.id));
        item->setToolTip("Candidate WAV: " + qtext(candidate.audio_source_id) +
                         "; original level difference: " +
                         QString::number(candidate.level_difference_db, 'f', 2) + " dB" +
                         (candidate.attack_distance
                            ? "; attack-density distance: " +
                              QString::number(*candidate.attack_distance, 'f', 3) + " /s"
                            : QString{}));
        if (qtext(candidate.id) == selected) history_->setCurrentItem(item);
    }
    if (!history_->currentItem() && history_->count()) history_->setCurrentRow(0);
    keep_button_->setEnabled(history_->currentItem() != nullptr);
    retry_button_->setEnabled(history_->currentItem() != nullptr);
    branch_button_->setEnabled(history_->currentItem() != nullptr);
}

void ProjectDialog::decide(const std::string& decision) {
    if (!history_->currentItem()) return;
    const auto id = history_->currentItem()->data(Qt::UserRole).toString();
    if (const auto error = library_.decide_candidate(utf8(id), decision)) {
        QMessageBox::warning(this, "Candidate decision", qtext(error->message));
        return;
    }
    const auto loaded = library_.load_project(project_.id);
    if (const auto* project = std::get_if<dwsm::services::ToneProject>(&loaded)) {
        project_.candidates = project->candidates;
        refresh_history(id);
        status_->setText("User preference saved locally; numerical score and pedal state are unchanged.");
    }
}

void ProjectDialog::mark_dirty() {
    if (loading_ || project_.id.empty()) return;
    dirty_ = true;
    save_button_->setEnabled(true);
    status_->setText("Unsaved local project changes.");
}

void ProjectDialog::set_scoring_busy(bool busy) {
    project_choice_->setEnabled(!busy);
    new_button_->setEnabled(!busy);
    import_button_->setEnabled(!busy);
    name_->setEnabled(!busy);
    notes_->setEnabled(!busy);
    reference_->setEnabled(!busy);
    di_->setEnabled(!busy);
    save_button_->setEnabled(!busy && dirty_);
    score_button_->setEnabled(!busy && !project_.id.empty());
    archive_button_->setEnabled(!busy && !project_.id.empty());
    branch_button_->setEnabled(!busy && history_->currentItem() != nullptr);
}

void ProjectDialog::branch_candidate() {
    if (!history_->currentItem() || score_job_.isRunning()) return;
    const auto candidate_id = utf8(history_->currentItem()->data(Qt::UserRole).toString());
    const auto found = std::find_if(project_.candidates.begin(), project_.candidates.end(),
        [&](const auto& candidate) { return candidate.id == candidate_id; });
    if (found == project_.candidates.end()) return;
    const auto snapshot = library_.load_revision(found->preset_id, found->revision);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&snapshot)) {
        status_->setText("Cannot load candidate revision: " + qtext(error->message));
        return;
    }
    const auto suggested = qtext(std::get<dwsm::preset::TonePreset>(snapshot).name) + " - branch";
    bool accepted = false;
    const auto name = QInputDialog::getText(this, "Continue from this candidate",
        "New local preset name:", QLineEdit::Normal, suggested, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    const auto id = utf8(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const auto saved = library_.branch_revision(found->preset_id, found->revision, id, utf8(name));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&saved)) {
        QMessageBox::warning(this, "Continue from candidate", qtext(error->message));
        return;
    }
    status_->setText("New local preset '" + name + "' was created from candidate revision " +
                     QString::number(found->revision) + ". Open the tone editor to change it.");
}

void ProjectDialog::export_archive() {
    if (project_.id.empty() || score_job_.isRunning()) return;
    if (dirty_ && !save()) return;
    const auto destination = QFileDialog::getSaveFileName(this,
        "Choose a new folder name for this project archive", qtext(project_.name), {},
        nullptr, QFileDialog::DontConfirmOverwrite);
    if (destination.isEmpty()) return;
    if (const auto error = library_.export_project_archive(project_.id, destination)) {
        QMessageBox::warning(this, "Archive project", qtext(error->message));
        return;
    }
    status_->setText("Project archive created at " + destination +
                     ". It includes verified WAVs, candidate history, and exact preset revisions.");
}

void ProjectDialog::import_archive() {
    if (score_job_.isRunning() || !resolve_unsaved()) return;
    load_selected();
    const auto directory = QFileDialog::getExistingDirectory(this,
        "Choose a do-we-stay-mute project archive folder");
    if (directory.isEmpty()) return;
    const auto imported = library_.import_project_archive(directory);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&imported)) {
        QMessageBox::warning(this, "Import project archive", qtext(error->message));
        return;
    }
    const auto id = qtext(std::get<std::string>(imported));
    refresh_sources();
    refresh_projects(id);
    load_selected();
    status_->setText("Project archive imported into this local library. Source WAVs were verified.");
}

void ProjectDialog::score_candidate() {
    if (score_job_.isRunning() || project_.id.empty()) return;
    if (dirty_ && !save()) return;
    if (project_.reference_audio_id.empty()) {
        status_->setText("Choose a reference WAV and save the project first.");
        return;
    }
    const auto presets = library_.search();
    const auto* rows = std::get_if<std::vector<dwsm::services::PresetSummary>>(&presets);
    if (!rows) {
        status_->setText("Cannot list local presets for scoring.");
        return;
    }
    struct Choice { QString label; std::string preset_id; std::string audio_id; };
    std::vector<Choice> choices;
    QStringList labels;
    for (const auto& preset : *rows) {
        const auto sources = library_.audio_sources(preset.id);
        const auto* audio = std::get_if<std::vector<dwsm::services::AudioSourceSummary>>(&sources);
        if (!audio) continue;
        for (const auto& source : *audio) {
            if (source.role != "candidate") continue;
            const auto label = qtext(source.filename) + " - " + qtext(preset.name) +
                               " [" + qtext(source.id) + "]";
            labels << label;
            choices.push_back({label, preset.id, source.id});
        }
    }
    if (choices.empty()) {
        status_->setText("Attach a candidate wet WAV to a local preset first (Library > Audio sources).");
        return;
    }
    bool accepted = false;
    const auto chosen = QInputDialog::getItem(this, "Score candidate", "Candidate wet WAV:",
                                              labels, 0, false, &accepted);
    if (!accepted) return;
    const auto index = labels.indexOf(chosen);
    if (index < 0) return;
    const auto& choice = choices[static_cast<std::size_t>(index)];
    const auto revisions = library_.revision_numbers(choice.preset_id);
    const auto* numbers = std::get_if<std::vector<int>>(&revisions);
    if (!numbers || numbers->empty()) {
        status_->setText("Candidate preset has no saved revisions.");
        return;
    }
    QStringList revision_labels;
    for (const int revision : *numbers) revision_labels << QString::number(revision);
    const auto selected_revision = QInputDialog::getItem(this, "Exact preset revision",
        "Which saved revision produced this WAV?", revision_labels, 0, false, &accepted);
    if (!accepted) return;
    const int revision = selected_revision.toInt();
    const auto profile = QInputDialog::getItem(this, "Comparison profile", "Recordings:",
        {"Different performances - reference", "Same DI performance - aligned"},
        0, false, &accepted);
    if (!accepted) return;
    const bool aligned = profile.startsWith("Same DI");
    const QString confirmation = aligned
        ? "Confirm both wet WAVs render the same DI performance, and the candidate WAV was "
          "made with the selected saved preset revision. These claims cannot be verified from audio alone."
        : "Confirm the candidate WAV was made with the selected saved preset revision. "
          "Reference scores are approximate for different performances; audition before deciding.";
    if (QMessageBox::question(this, "Confirm score inputs", confirmation,
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) return;
    const auto reference = library_.load_audio(project_.reference_audio_id);
    const auto candidate = library_.load_audio(choice.audio_id);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&reference)) {
        status_->setText("Reference attachment: " + qtext(error->message));
        return;
    }
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&candidate)) {
        status_->setText("Candidate attachment: " + qtext(error->message));
        return;
    }
    dwsm::services::CandidateRecord record;
    record.id = utf8(QUuid::createUuid().toString(QUuid::WithoutBraces));
    record.project_id = project_.id;
    record.preset_id = choice.preset_id;
    record.revision = revision;
    record.audio_source_id = choice.audio_id;
    record.metric_profile = aligned ? "aligned" : "reference";
    record.decision = "undecided";
    status_->setText("Scoring two verified local WAV attachments on a worker...");
    set_scoring_busy(true);
    score_job_.setFuture(QtConcurrent::run(score_attached, std::move(record),
        std::get<dwsm::services::AudioAttachment>(reference).data,
        std::get<dwsm::services::AudioAttachment>(candidate).data));
}

void ProjectDialog::reject() {
    if (resolve_unsaved()) QDialog::reject();
}

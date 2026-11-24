#include "app/desktop/project_dialog.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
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

#include <variant>
#include <utility>

namespace {
QString qtext(const std::string& bytes) { return QString::fromUtf8(bytes.data(), bytes.size()); }
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }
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
    auto* new_button = new QPushButton("New project");
    top->addWidget(project_choice_, 1);
    top->addWidget(new_button);
    layout->addLayout(top);

    auto* form = new QFormLayout;
    name_ = new QLineEdit;
    notes_ = new QPlainTextEdit;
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
    layout->addWidget(save_button_);

    layout->addWidget(new QLabel("Candidate history - exact saved preset revisions"));
    history_ = new QListWidget;
    history_->setAccessibleName("Scored local candidates");
    layout->addWidget(history_, 1);
    auto* decisions = new QHBoxLayout;
    keep_button_ = new QPushButton("Keep this");
    retry_button_ = new QPushButton("Try again");
    decisions->addWidget(keep_button_);
    decisions->addWidget(retry_button_);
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
    connect(new_button, &QPushButton::clicked, this, [this] { create_new(); });
    connect(save_button_, &QPushButton::clicked, this, [this] { save(); });
    connect(name_, &QLineEdit::textChanged, this, [this] { mark_dirty(); });
    connect(notes_, &QPlainTextEdit::textChanged, this, [this] { mark_dirty(); });
    connect(reference_, &QComboBox::currentIndexChanged, this, [this] { mark_dirty(); });
    connect(di_, &QComboBox::currentIndexChanged, this, [this] { mark_dirty(); });
    connect(history_, &QListWidget::currentRowChanged, this, [this] {
        const bool selected = history_->currentItem() != nullptr;
        keep_button_->setEnabled(selected);
        retry_button_->setEnabled(selected);
    });
    connect(keep_button_, &QPushButton::clicked, this, [this] { decide("keep"); });
    connect(retry_button_, &QPushButton::clicked, this, [this] { decide("retry"); });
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

void ProjectDialog::reject() {
    if (resolve_unsaved()) QDialog::reject();
}

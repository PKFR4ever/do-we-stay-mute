#include "app/desktop/audio_sources_dialog.hpp"

#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QUuid>
#include <QVBoxLayout>

#include <variant>

namespace {
QString qtext(const std::string& bytes) { return QString::fromUtf8(bytes.data(), bytes.size()); }
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }
}

AudioSourcesDialog::AudioSourcesDialog(dwsm::services::ToneLibrary& library,
                                       const QString& preset_id, QWidget* parent)
    : QDialog(parent), library_(library), preset_id_(preset_id) {
    setWindowTitle("Audio sources · local preset " + preset_id);
    resize(740, 490);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel("WAV attachments and notes are stored inside the local library and its backups.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    list_ = new QListWidget;
    list_->setAccessibleName("Attached source WAVs");
    layout->addWidget(list_, 1);
    auto* actions = new QHBoxLayout;
    auto* attach_button = new QPushButton("Attach WAV");
    auto* export_button = new QPushButton("Export selected");
    auto* remove_button = new QPushButton("Remove selected");
    actions->addWidget(attach_button);
    actions->addWidget(export_button);
    actions->addWidget(remove_button);
    actions->addStretch();
    layout->addLayout(actions);
    status_ = new QLabel;
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(buttons);
    connect(attach_button, &QPushButton::clicked, this, [this] { attach(); });
    connect(export_button, &QPushButton::clicked, this, [this] { export_selected(); });
    connect(remove_button, &QPushButton::clicked, this, [this] { remove_selected(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    refresh();
}

QString AudioSourcesDialog::current_id() const {
    return list_->currentItem() ? list_->currentItem()->data(Qt::UserRole).toString() : QString{};
}

void AudioSourcesDialog::refresh() {
    const auto result = library_.audio_sources(utf8(preset_id_));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        status_->setText(qtext(error->message));
        return;
    }
    const auto selected = current_id();
    list_->clear();
    for (const auto& source : std::get<std::vector<dwsm::services::AudioSourceSummary>>(result)) {
        auto* item = new QListWidgetItem(qtext(source.role) + "  ·  " + qtext(source.filename) +
                                         "  ·  " + QString::number(source.byte_size / 1024.0, 'f', 1) +
                                         " KiB\n" + qtext(source.notes), list_);
        item->setData(Qt::UserRole, qtext(source.id));
        item->setToolTip("SHA-256: " + qtext(source.sha256));
        if (qtext(source.id) == selected) list_->setCurrentItem(item);
    }
    status_->setText(QString::number(list_->count()) + " attached WAV(s). No pedal state was changed.");
}

void AudioSourcesDialog::attach() {
    const auto path = QFileDialog::getOpenFileName(this, "Attach source WAV", {}, "WAV files (*.wav)");
    if (path.isEmpty()) return;
    QFile file(path);
    constexpr qint64 limit = 64 * 1024 * 1024;
    if (!file.open(QIODevice::ReadOnly) || file.size() <= 0 || file.size() > limit) {
        QMessageBox::warning(this, "Attach WAV", "Cannot read WAV, or it exceeds 64 MiB.");
        return;
    }
    const auto data = file.readAll();
    if (data.size() != file.size()) {
        QMessageBox::warning(this, "Attach WAV", "WAV could not be read completely.");
        return;
    }
    bool accepted = false;
    const auto role = QInputDialog::getItem(this, "Source role", "Role:",
                                           {"reference", "di", "candidate"}, 0, false, &accepted);
    if (!accepted) return;
    const auto notes = QInputDialog::getText(this, "Source notes", "Notes (optional):",
                                             QLineEdit::Normal, {}, &accepted);
    if (!accepted) return;
    const dwsm::services::AudioSourceSummary source{
        utf8(QUuid::createUuid().toString(QUuid::WithoutBraces)), utf8(preset_id_),
        utf8(role), utf8(QFileInfo(path).fileName()), utf8(notes)};
    if (const auto error = library_.attach_audio(source, data)) {
        QMessageBox::warning(this, "Attach WAV", qtext(error->message));
        return;
    }
    refresh();
}

void AudioSourcesDialog::export_selected() {
    const auto id = current_id();
    if (id.isEmpty()) return;
    const auto loaded = library_.load_audio(utf8(id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&loaded)) {
        QMessageBox::warning(this, "Export WAV", qtext(error->message));
        return;
    }
    const auto& attachment = std::get<dwsm::services::AudioAttachment>(loaded);
    const auto path = QFileDialog::getSaveFileName(this, "Export attached WAV",
                                                   qtext(attachment.summary.filename),
                                                   "WAV files (*.wav)", nullptr,
                                                   QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        QMessageBox::warning(this, "Export WAV", "Cannot create new output file; existing files are not overwritten.");
        return;
    }
    const bool complete = file.write(attachment.data) == attachment.data.size();
    file.close();
    if (!complete || file.error() != QFileDevice::NoError) {
        QFile::remove(path); // This exact file was created by this export attempt.
        QMessageBox::warning(this, "Export WAV", "Could not write the complete WAV.");
        return;
    }
    status_->setText("Verified attachment exported without changing the local preset or pedal.");
}

void AudioSourcesDialog::remove_selected() {
    const auto id = current_id();
    if (id.isEmpty()) return;
    if (QMessageBox::question(this, "Remove attached WAV",
                              "Remove this WAV from the local library? Earlier exported backups retain it.")
        != QMessageBox::Yes) return;
    if (const auto error = library_.remove_audio(utf8(id))) {
        QMessageBox::warning(this, "Remove attached WAV", qtext(error->message));
        return;
    }
    refresh();
}

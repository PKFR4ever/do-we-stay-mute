#include "app/desktop/library_page.hpp"
#include "app/desktop/setlist_dialog.hpp"
#include "app/desktop/audio_sources_dialog.hpp"
#include "app/desktop/project_dialog.hpp"

#include "services/preset_json/preset_json.hpp"
#include "services/preset_json/preset_diff.hpp"

#include <QtConcurrent>
#include <QBoxLayout>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QSplitter>
#include <QUuid>
#include <QVBoxLayout>

#include <variant>

namespace {

QString qtext(const std::string& bytes) { return QString::fromUtf8(bytes.data(), bytes.size()); }
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }

} // namespace

LibraryPage::LibraryPage(const QString& database_path, QWidget* parent)
    : QWidget(parent), database_path_(database_path), backup_job_(this) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 32, 24, 24);
    layout->setSpacing(12);
    auto* heading = new QLabel("our sound is still here");
    heading->setObjectName("pageHeading");
    heading->setWordWrap(true);
    auto* function = new QLabel("library · local only");
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel("a place for everything we didn't want to lose.");
    subtitle->setObjectName("subtitle");
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);

    auto* filters = new QBoxLayout(QBoxLayout::TopToBottom);
    filters_layout_ = filters;
    search_ = new QLineEdit;
    search_->setPlaceholderText("Search name, notes, tags");
    search_->setAccessibleName("Search local presets");
    tag_ = new QLineEdit;
    tag_->setPlaceholderText("Tag");
    tag_->setAccessibleName("Filter by tag");
    favorites_ = new QCheckBox("Favorites");
    filters->addWidget(search_);
    filters->addWidget(tag_);
    filters->addWidget(favorites_);
    layout->addLayout(filters);

    contents_ = new QSplitter(Qt::Horizontal);
    list_ = new QListWidget;
    list_->setAccessibleName("Saved local presets");
    detail_ = new QPlainTextEdit;
    detail_->setReadOnly(true);
    detail_->setTabChangesFocus(true);
    detail_->setPlaceholderText("Choose a local preset to see its JSON snapshot.");
    detail_->setAccessibleName("Selected preset JSON");
    contents_->addWidget(list_);
    contents_->addWidget(detail_);
    contents_->setSizes({260, 540});
    contents_->setChildrenCollapsible(false);
    layout->addWidget(contents_, 1);

    auto* actions = new QGridLayout;
    actions_layout_ = actions;
    auto* new_button = new QPushButton("New local preset");
    auto* import_button = new QPushButton("Import JSON");
    auto* refresh_button = new QPushButton("Refresh");
    edit_button_ = new QPushButton("Edit JSON");
    duplicate_button_ = new QPushButton("Duplicate");
    favorite_button_ = new QPushButton("Favorite");
    restore_button_ = new QPushButton("Restore revision");
    action_buttons_ = {new_button, import_button, refresh_button, edit_button_,
                       duplicate_button_, favorite_button_, restore_button_};
    actions->addWidget(new_button, 0, 0);
    actions->addWidget(import_button, 1, 0);
    actions->addWidget(refresh_button, 2, 0);
    actions->addWidget(edit_button_, 3, 0);
    actions->addWidget(duplicate_button_, 4, 0);
    actions->addWidget(favorite_button_, 5, 0);
    actions->addWidget(restore_button_, 6, 0);
    layout->addLayout(actions);
    auto* utilities = new QGridLayout;
    utilities_layout_ = utilities;
    auto* setlists_button = new QPushButton("Rehearsal setlists");
    backup_button_ = new QPushButton("Export library backup");
    auto* diff_button = new QPushButton("Compare revisions");
    auto* audio_button = new QPushButton("Audio sources");
    auto* projects_button = new QPushButton("Tone projects");
    utility_buttons_ = {setlists_button, diff_button, audio_button, projects_button,
                        backup_button_};
    utilities->addWidget(setlists_button, 0, 0);
    utilities->addWidget(diff_button, 1, 0);
    utilities->addWidget(audio_button, 2, 0);
    utilities->addWidget(projects_button, 3, 0);
    utilities->addWidget(backup_button_, 4, 0);
    layout->addLayout(utilities);
    status_ = new QLabel("Local database only. Device slot sync is unavailable on this build.");
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    connect(search_, &QLineEdit::textChanged, this, [this] { refresh(current_id()); });
    connect(tag_, &QLineEdit::textChanged, this, [this] { refresh(current_id()); });
    connect(favorites_, &QCheckBox::toggled, this, [this] { refresh(current_id()); });
    connect(list_, &QListWidget::currentRowChanged, this, [this] { show_current(); });
    connect(new_button, &QPushButton::clicked, this, [this] { create_new(); });
    connect(import_button, &QPushButton::clicked, this, [this] { import_json(); });
    connect(refresh_button, &QPushButton::clicked, this,
            [this] { refresh(current_id()); });
    connect(setlists_button, &QPushButton::clicked, this, [this] {
        if (!ready_) return;
        SetlistDialog dialog(library_, this);
        dialog.exec();
    });
    connect(backup_button_, &QPushButton::clicked, this, [this] { export_backup(); });
    connect(diff_button, &QPushButton::clicked, this, [this] { compare_revisions(); });
    connect(audio_button, &QPushButton::clicked, this, [this] {
        const auto id = current_id();
        if (!ready_ || id.isEmpty()) return;
        AudioSourcesDialog dialog(library_, id, this);
        dialog.exec();
    });
    connect(projects_button, &QPushButton::clicked, this, [this] {
        if (!ready_) return;
        ProjectDialog dialog(library_, this);
        dialog.exec();
        refresh(current_id());
    });
    connect(&backup_job_, &QFutureWatcher<std::optional<dwsm::services::LibraryError>>::finished,
            this, [this] {
        backup_button_->setEnabled(true);
        const auto result = backup_job_.result();
        if (result) show_error("Backup failed: " + qtext(result->message));
        else status_->setText("Portable library backup created. Keep the file somewhere safe.");
    });
    connect(edit_button_, &QPushButton::clicked, this, [this] { edit_json(); });
    connect(duplicate_button_, &QPushButton::clicked, this, [this] { duplicate_current(); });
    connect(favorite_button_, &QPushButton::clicked, this, [this] { toggle_favorite(); });
    connect(restore_button_, &QPushButton::clicked, this, [this] { restore_current(); });

    if (const auto error = library_.open(database_path)) {
        status_->setText("Cannot open local library: " + qtext(error->message));
        new_button->setEnabled(false);
        import_button->setEnabled(false);
        refresh_button->setEnabled(false);
        setlists_button->setEnabled(false);
        backup_button_->setEnabled(false);
        audio_button->setEnabled(false);
        projects_button->setEnabled(false);
    } else {
        ready_ = true;
        refresh();
    }
    show_current();
}

void LibraryPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    set_compact_layout(width() < 800);
    const auto orientation = width() < 700 ? Qt::Vertical : Qt::Horizontal;
    if (contents_->orientation() != orientation) {
        contents_->setOrientation(orientation);
        contents_->setSizes({1, 1});
    }
}

void LibraryPage::set_compact_layout(bool compact) {
    if (compact == compact_layout_) return;
    compact_layout_ = compact;
    filters_layout_->setDirection(compact ? QBoxLayout::TopToBottom
                                           : QBoxLayout::LeftToRight);
    for (auto* button : action_buttons_) actions_layout_->removeWidget(button);
    for (auto* button : utility_buttons_) utilities_layout_->removeWidget(button);
    for (int index = 0; index < static_cast<int>(action_buttons_.size()); ++index)
        actions_layout_->addWidget(action_buttons_[index],
                                   compact ? index : index / 2,
                                   compact ? 0 : index % 2);
    for (int index = 0; index < static_cast<int>(utility_buttons_.size()); ++index)
        utilities_layout_->addWidget(utility_buttons_[index],
                                     compact ? index : index / 2,
                                     compact ? 0 : index % 2);
}

QString LibraryPage::current_id() const {
    return list_->currentItem() ? list_->currentItem()->data(Qt::UserRole).toString() : QString{};
}

void LibraryPage::show_error(const QString& message) {
    status_->setText(message);
    QMessageBox::warning(this, "Local library", message);
}

void LibraryPage::refresh(const QString& select_id) {
    if (!ready_) return;
    const auto result = library_.search(utf8(search_->text()), utf8(tag_->text()),
                                        favorites_->isChecked());
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        show_error(qtext(error->message));
        return;
    }
    const auto& rows = std::get<std::vector<dwsm::services::PresetSummary>>(result);
    list_->blockSignals(true);
    list_->clear();
    int selected_row = -1;
    for (const auto& row : rows) {
        auto* item = new QListWidgetItem(qtext(row.name) +
                                         (row.favorite ? "  ★" : ""), list_);
        item->setData(Qt::UserRole, qtext(row.id));
        item->setToolTip(qtext(row.id) + " · revision " +
                         QString::number(row.current_revision));
        item->setSizeHint(QSize(220, 48));
        if (qtext(row.id) == select_id) selected_row = list_->count() - 1;
    }
    list_->setCurrentRow(selected_row >= 0 ? selected_row : (rows.empty() ? -1 : 0));
    list_->blockSignals(false);
    show_current();
    status_->setText(QString::number(rows.size()) +
                     " local preset(s). Device slot sync is unavailable on this build.");
}

void LibraryPage::show_current() {
    const auto id = current_id();
    const bool selected = ready_ && !id.isEmpty();
    edit_button_->setEnabled(selected);
    duplicate_button_->setEnabled(selected);
    favorite_button_->setEnabled(selected);
    restore_button_->setEnabled(selected);
    if (!selected) {
        detail_->clear();
        return;
    }
    const auto loaded = library_.load(utf8(id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&loaded)) {
        show_error(qtext(error->message));
        return;
    }
    const auto encoded = dwsm::services::export_preset_json(
        std::get<dwsm::preset::TonePreset>(loaded));
    if (const auto* error = std::get_if<dwsm::services::JsonError>(&encoded)) {
        show_error(qtext(error->message));
        return;
    }
    detail_->setPlainText(qtext(std::get<std::string>(encoded)));
    const auto all = library_.search();
    if (const auto* rows = std::get_if<std::vector<dwsm::services::PresetSummary>>(&all)) {
        for (const auto& row : *rows) {
            if (row.id == utf8(id)) {
                favorite_button_->setText(row.favorite ? "Unfavorite" : "Favorite");
                break;
            }
        }
    }
}

void LibraryPage::import_json() {
    const auto path = QFileDialog::getOpenFileName(this, "Import local preset JSON", {},
                                                   "JSON files (*.json)");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024) {
        show_error("Cannot read JSON file, or it exceeds 1 MiB.");
        return;
    }
    const auto bytes = file.readAll();
    const auto imported = dwsm::services::import_preset_json(
        std::string_view(bytes.constData(), static_cast<std::size_t>(bytes.size())));
    if (const auto* error = std::get_if<dwsm::services::JsonError>(&imported)) {
        show_error(qtext(error->message));
        return;
    }
    const auto& tone = std::get<dwsm::preset::TonePreset>(imported);
    if (std::holds_alternative<dwsm::preset::TonePreset>(library_.load(tone.id)) &&
        QMessageBox::question(this, "New local revision",
                              "A local preset with this ID exists. Save this import as its next revision?")
            != QMessageBox::Yes) return;
    const auto saved = library_.save(tone);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&saved)) {
        show_error(qtext(error->message));
        return;
    }
    refresh(qtext(tone.id));
}

void LibraryPage::create_new() {
    bool accepted = false;
    const auto name = QInputDialog::getText(this, "New local preset", "Preset name:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    dwsm::preset::TonePreset tone;
    tone.id = utf8(QUuid::createUuid().toString(QUuid::WithoutBraces));
    tone.name = utf8(name);
    tone.engine_id = "local-plan";
    tone.firmware_version = "V1.2";
    const auto saved = library_.save(tone);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&saved)) {
        show_error(qtext(error->message));
        return;
    }
    refresh(qtext(tone.id));
}

void LibraryPage::edit_json() {
    const auto id = current_id();
    if (id.isEmpty()) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Edit local preset JSON");
    dialog.resize(680, 580);
    auto* layout = new QVBoxLayout(&dialog);
    auto* hint = new QLabel("This saves a new local revision. No device slot is changed.");
    auto* editor = new QPlainTextEdit(detail_->toPlainText());
    editor->setAccessibleName("Edit local preset JSON");
    editor->setTabChangesFocus(true);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    layout->addWidget(hint);
    layout->addWidget(editor, 1);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        const auto imported = dwsm::services::import_preset_json(utf8(editor->toPlainText()));
        if (const auto* error = std::get_if<dwsm::services::JsonError>(&imported)) {
            QMessageBox::warning(&dialog, "Invalid preset", qtext(error->message));
            return;
        }
        const auto& tone = std::get<dwsm::preset::TonePreset>(imported);
        if (qtext(tone.id) != id) {
            QMessageBox::warning(&dialog, "Preset ID changed",
                                 "Keep this preset ID unchanged; use Duplicate for a new ID.");
            return;
        }
        const auto saved = library_.save(tone);
        if (const auto* error = std::get_if<dwsm::services::LibraryError>(&saved)) {
            QMessageBox::warning(&dialog, "Save failed", qtext(error->message));
            return;
        }
        dialog.accept();
    });
    if (dialog.exec() == QDialog::Accepted) refresh(id);
}

void LibraryPage::duplicate_current() {
    const auto id = current_id();
    if (id.isEmpty()) return;
    bool accepted = false;
    const auto name = QInputDialog::getText(this, "Duplicate local preset", "New name:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    const auto new_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto copied = library_.duplicate(utf8(id), utf8(new_id), utf8(name));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&copied)) {
        show_error(qtext(error->message));
        return;
    }
    refresh(new_id);
}

void LibraryPage::toggle_favorite() {
    const auto id = current_id();
    if (id.isEmpty()) return;
    const bool favorite = favorite_button_->text() == "Favorite";
    if (const auto error = library_.set_favorite(utf8(id), favorite)) {
        show_error(qtext(error->message));
        return;
    }
    refresh(id);
}

void LibraryPage::restore_current() {
    const auto id = current_id();
    if (id.isEmpty()) return;
    const auto result = library_.revision_numbers(utf8(id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        show_error(qtext(error->message));
        return;
    }
    QStringList choices;
    for (const auto revision : std::get<std::vector<int>>(result)) {
        choices << QString::number(revision);
    }
    bool accepted = false;
    const auto selected = QInputDialog::getItem(this, "Restore local revision",
                                                "Revision to restore as a new revision:",
                                                choices, 0, false, &accepted);
    if (!accepted || selected.isEmpty()) return;
    const auto restored = library_.restore_revision(utf8(id), selected.toInt());
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&restored)) {
        show_error(qtext(error->message));
        return;
    }
    refresh(id);
}

void LibraryPage::export_backup() {
    if (!ready_ || backup_job_.isRunning()) return;
    const auto path = QFileDialog::getSaveFileName(this, "Export local library backup",
                                                   "tones-backup.sqlite", "SQLite library (*.sqlite)",
                                                   nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty()) return;
    const auto source = database_path_;
    backup_button_->setEnabled(false);
    status_->setText("Creating a consistent local library backup...");
    backup_job_.setFuture(QtConcurrent::run([source, path] {
        dwsm::services::ToneLibrary worker_library;
        if (const auto error = worker_library.open(source)) return error;
        return worker_library.export_backup(path);
    }));
}

void LibraryPage::compare_revisions() {
    const auto id = current_id();
    if (!ready_ || id.isEmpty()) return;
    const auto revisions = library_.revision_numbers(utf8(id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&revisions)) {
        show_error(qtext(error->message));
        return;
    }
    QStringList choices;
    for (int revision : std::get<std::vector<int>>(revisions)) choices << QString::number(revision);
    if (choices.size() < 2) {
        QMessageBox::information(this, "Compare revisions", "This preset needs at least two revisions.");
        return;
    }
    bool accepted = false;
    const auto before_text = QInputDialog::getItem(this, "Compare revisions", "Earlier revision:",
                                                    choices, choices.size() - 1, false, &accepted);
    if (!accepted) return;
    const auto after_text = QInputDialog::getItem(this, "Compare revisions", "Later revision:",
                                                   choices, 0, false, &accepted);
    if (!accepted) return;
    const auto before = library_.load_revision(utf8(id), before_text.toInt());
    const auto after = library_.load_revision(utf8(id), after_text.toInt());
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&before)) {
        show_error(qtext(error->message));
        return;
    }
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&after)) {
        show_error(qtext(error->message));
        return;
    }
    const auto result = dwsm::services::diff_presets(std::get<dwsm::preset::TonePreset>(before),
                                                      std::get<dwsm::preset::TonePreset>(after));
    if (const auto* error = std::get_if<dwsm::services::JsonError>(&result)) {
        show_error(qtext(error->message));
        return;
    }
    QStringList lines;
    for (const auto& change : std::get<std::vector<dwsm::services::PresetChange>>(result)) {
        lines << qtext(change.path) + "\n  - " + qtext(change.before) +
                     "\n  + " + qtext(change.after) + "\n";
    }
    if (lines.empty()) lines << "No content changes between these revisions.";
    QDialog dialog(this);
    dialog.setWindowTitle("Local preset revisions " + before_text + " → " + after_text);
    dialog.resize(700, 520);
    auto* layout = new QVBoxLayout(&dialog);
    auto* hint = new QLabel("Local content differences; no device comparison or audio A/B occurs.");
    auto* details = new QPlainTextEdit(lines.join('\n'));
    details->setReadOnly(true);
    details->setTabChangesFocus(true);
    details->setAccessibleName("Preset revision differences");
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(hint);
    layout->addWidget(details, 1);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.exec();
}

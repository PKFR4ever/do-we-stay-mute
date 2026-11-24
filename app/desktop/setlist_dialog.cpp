#include "app/desktop/setlist_dialog.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QUuid>
#include <QVBoxLayout>

#include <variant>

namespace {

QString qtext(const std::string& bytes) { return QString::fromUtf8(bytes.data(), bytes.size()); }
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }

} // namespace

SetlistDialog::SetlistDialog(dwsm::services::ToneLibrary& library, QWidget* parent)
    : QDialog(parent), library_(library) {
    setWindowTitle("Rehearsal setlists · local plan");
    resize(760, 590);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel("Ordered songs and sections with optional planned hardware slots. No device sync occurs.");
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* top = new QHBoxLayout;
    choices_ = new QComboBox;
    choices_->setAccessibleName("Choose local setlist");
    auto* new_button = new QPushButton("New setlist");
    top->addWidget(choices_, 1);
    top->addWidget(new_button);
    layout->addLayout(top);
    entries_ = new QListWidget;
    entries_->setAccessibleName("Ordered setlist entries");
    layout->addWidget(entries_, 1);
    auto* actions = new QHBoxLayout;
    auto* add_button = new QPushButton("Add song section");
    auto* up_button = new QPushButton("Move up");
    auto* down_button = new QPushButton("Move down");
    auto* remove_button = new QPushButton("Remove");
    save_button_ = new QPushButton("Save setlist");
    actions->addWidget(add_button);
    actions->addWidget(up_button);
    actions->addWidget(down_button);
    actions->addWidget(remove_button);
    actions->addStretch();
    actions->addWidget(save_button_);
    layout->addLayout(actions);
    status_ = new QLabel;
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(buttons);

    connect(choices_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this] { load_choice(); });
    connect(new_button, &QPushButton::clicked, this, [this] { create_new(); });
    connect(add_button, &QPushButton::clicked, this, [this] { add_entry(); });
    connect(up_button, &QPushButton::clicked, this, [this] { move_entry(-1); });
    connect(down_button, &QPushButton::clicked, this, [this] { move_entry(1); });
    connect(remove_button, &QPushButton::clicked, this, [this] { remove_entry(); });
    connect(save_button_, &QPushButton::clicked, this, [this] { save_current(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    refresh_choices();
    if (choices_->count() > 0) load_choice();
    else render();
}

bool SetlistDialog::confirm_leave() {
    if (!dirty_) return true;
    const auto answer = QMessageBox::question(this, "Unsaved setlist", "Save local setlist changes first?",
                                               QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel) return false;
    return answer == QMessageBox::Discard || save_current();
}

void SetlistDialog::reject() {
    if (confirm_leave()) QDialog::reject();
}

bool SetlistDialog::save_current() {
    if (!working_) return false;
    if (const auto error = library_.save_setlist(*working_)) {
        QMessageBox::warning(this, "Setlist save failed", qtext(error->message));
        return false;
    }
    dirty_ = false;
    refresh_choices(qtext(working_->id));
    status_->setText("Local setlist saved. No hardware slots were changed.");
    render();
    return true;
}

void SetlistDialog::refresh_choices(const QString& select_id) {
    const auto result = library_.list_setlists();
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        status_->setText(qtext(error->message));
        return;
    }
    const QSignalBlocker blocker(choices_);
    const auto wanted = select_id.isEmpty() ? choices_->currentData().toString() : select_id;
    choices_->clear();
    for (const auto& row : std::get<std::vector<dwsm::services::SetlistSummary>>(result)) {
        choices_->addItem(qtext(row.name) + " (" + QString::number(row.entry_count) + ")", qtext(row.id));
    }
    const auto found = choices_->findData(wanted);
    if (found >= 0) choices_->setCurrentIndex(found);
}

void SetlistDialog::load_choice() {
    const auto id = choices_->currentData().toString();
    if (id.isEmpty()) return;
    if (!confirm_leave()) {
        if (working_) {
            const QSignalBlocker blocker(choices_);
            choices_->setCurrentIndex(choices_->findData(qtext(working_->id)));
        }
        return;
    }
    refresh_choices(id); // Drop any discarded unsaved list from the selector.
    const auto loaded = library_.load_setlist(utf8(id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&loaded)) {
        status_->setText(qtext(error->message));
        return;
    }
    working_ = std::get<dwsm::services::Setlist>(loaded);
    dirty_ = false;
    render();
}

void SetlistDialog::render() {
    entries_->clear();
    if (working_) {
        for (std::size_t i = 0; i < working_->entries.size(); ++i) {
            const auto& entry = working_->entries[i];
            const auto slot = entry.target_slot.empty() ? QString("unmapped") : qtext(entry.target_slot);
            auto* item = new QListWidgetItem(
                QString::number(i + 1) + ". " + qtext(entry.song) + " / " + qtext(entry.section) +
                "   →   " + qtext(entry.preset_id) + "   [" + slot + "]", entries_);
            item->setToolTip(qtext(entry.notes));
        }
    }
    save_button_->setEnabled(working_.has_value() && dirty_);
    if (dirty_) status_->setText("Unsaved local setlist changes. Device slots are unchanged.");
    else if (working_) status_->setText("Local setlist: " + qtext(working_->name) +
                                       ". Device slots are unchanged.");
    else status_->setText("Create a local setlist to plan a rehearsal.");
}

void SetlistDialog::create_new() {
    if (!confirm_leave()) return;
    refresh_choices();
    bool accepted = false;
    const auto name = QInputDialog::getText(this, "New setlist", "Setlist name:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    working_ = dwsm::services::Setlist{utf8(QUuid::createUuid().toString(QUuid::WithoutBraces)),
                                        utf8(name), {}};
    {
        const QSignalBlocker blocker(choices_);
        choices_->addItem(name + " (unsaved)", qtext(working_->id));
        choices_->setCurrentIndex(choices_->count() - 1);
    }
    dirty_ = true;
    render();
}

void SetlistDialog::add_entry() {
    if (!working_) return;
    const auto presets = library_.search();
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&presets)) {
        QMessageBox::warning(this, "Local library", qtext(error->message));
        return;
    }
    const auto& rows = std::get<std::vector<dwsm::services::PresetSummary>>(presets);
    if (rows.empty()) {
        QMessageBox::information(this, "No local presets", "Create a local preset before adding a setlist entry.");
        return;
    }
    bool accepted = false;
    const auto song = QInputDialog::getText(this, "Song section", "Song:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || song.isEmpty()) return;
    const auto section = QInputDialog::getText(this, "Song section", "Section:",
                                               QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || section.isEmpty()) return;
    QStringList options;
    for (const auto& row : rows) options << qtext(row.name) + " [" + qtext(row.id) + "]";
    const auto selected = QInputDialog::getItem(this, "Local preset", "Preset:",
                                                options, 0, false, &accepted);
    if (!accepted) return;
    const auto index = options.indexOf(selected);
    if (index < 0) return;
    const auto slot = QInputDialog::getText(this, "Planned slot", "Hardware slot label (optional, unverified):",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted) return;
    const auto notes = QInputDialog::getText(this, "Section notes", "Notes (optional):",
                                             QLineEdit::Normal, {}, &accepted);
    if (!accepted) return;
    working_->entries.push_back({utf8(song), utf8(section), rows[index].id, utf8(slot), utf8(notes)});
    dirty_ = true;
    render();
    entries_->setCurrentRow(entries_->count() - 1);
}

void SetlistDialog::move_entry(int delta) {
    if (!working_) return;
    const int index = entries_->currentRow();
    const int destination = index + delta;
    if (index < 0 || destination < 0 || destination >= static_cast<int>(working_->entries.size())) return;
    std::swap(working_->entries[index], working_->entries[destination]);
    dirty_ = true;
    render();
    entries_->setCurrentRow(destination);
}

void SetlistDialog::remove_entry() {
    if (!working_) return;
    const int index = entries_->currentRow();
    if (index < 0 || index >= static_cast<int>(working_->entries.size())) return;
    working_->entries.erase(working_->entries.begin() + index);
    dirty_ = true;
    render();
}

#include "app/desktop/tone_editor_page.hpp"

#include <QComboBox>
#include <QFormLayout>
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
#include <QUuid>
#include <QVBoxLayout>

#include <variant>
#include <cmath>
#include <limits>

namespace {

QString qtext(const std::string& bytes) { return QString::fromUtf8(bytes.data(), bytes.size()); }
std::string utf8(const QString& text) { return text.toUtf8().toStdString(); }

QString issues_text(const std::vector<dwsm::preset::ValidationIssue>& issues) {
    QStringList lines;
    for (const auto& issue : issues) {
        lines << qtext(issue.path) + ": " + qtext(issue.message);
    }
    return lines.join('\n');
}

} // namespace

ToneEditorPage::ToneEditorPage(const QString& database_path, QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 32, 16, 24);
    layout->setSpacing(12);
    auto* heading = new QLabel("please don't normalize me");
    heading->setObjectName("pageHeading");
    heading->setWordWrap(true);
    auto* function = new QLabel("tone editor · local plan");
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel("make it louder. make it worse. make it yours.");
    subtitle->setObjectName("subtitle");
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);

    auto* selection = new QGridLayout;
    selection_layout_ = selection;
    preset_choice_ = new QComboBox;
    preset_choice_->setAccessibleName("Choose local preset");
    auto* load_button = new QPushButton("Load");
    auto* refresh_button = new QPushButton("Refresh list");
    auto* new_button = new QPushButton("New local preset");
    selection_buttons_ = {load_button, refresh_button, new_button};
    selection->addWidget(preset_choice_, 0, 0);
    selection->addWidget(load_button, 1, 0);
    selection->addWidget(refresh_button, 2, 0);
    selection->addWidget(new_button, 3, 0);
    layout->addLayout(selection);

    auto* form = new QFormLayout;
    name_ = new QLineEdit;
    name_->setAccessibleName("Local preset name");
    tags_ = new QLineEdit;
    tags_->setAccessibleName("Local preset tags");
    tags_->setPlaceholderText("comma-separated local tags");
    notes_ = new QPlainTextEdit;
    notes_->setAccessibleName("Local preset notes");
    notes_->setTabChangesFocus(true);
    notes_->setMaximumHeight(110);
    form->addRow("Name", name_);
    form->addRow("Tags", tags_);
    form->addRow("Notes", notes_);
    layout->addLayout(form);

    auto* chain_label = new QLabel("Effect chain plan · slot/model IDs are not hardware-verified");
    chain_label->setObjectName("pageFunction");
    layout->addWidget(chain_label);
    modules_ = new QListWidget;
    modules_->setAccessibleName("Local effect chain plan");
    layout->addWidget(modules_, 1);
    auto* actions = new QGridLayout;
    actions_layout_ = actions;
    add_button_ = new QPushButton("Add module");
    remove_button_ = new QPushButton("Remove module");
    edit_parameter_button_ = new QPushButton("Edit existing raw value");
    save_button_ = new QPushButton("Save local revision");
    revert_button_ = new QPushButton("Revert unsaved edits");
    action_buttons_ = {add_button_, remove_button_, edit_parameter_button_, save_button_,
                       revert_button_};
    actions->addWidget(add_button_, 0, 0);
    actions->addWidget(remove_button_, 1, 0);
    actions->addWidget(edit_parameter_button_, 2, 0);
    actions->addWidget(save_button_, 3, 0);
    actions->addWidget(revert_button_, 4, 0);
    layout->addLayout(actions);
    status_ = new QLabel("Local plan only. Device parameter control is unavailable on V1.2.");
    status_->setObjectName("sidebarNote");
    status_->setWordWrap(true);
    layout->addWidget(status_);

    connect(load_button, &QPushButton::clicked, this, [this] { load_selected(); });
    connect(refresh_button, &QPushButton::clicked, this, [this] { refresh_list(); });
    connect(new_button, &QPushButton::clicked, this, [this] { create_new(); });
    connect(save_button_, &QPushButton::clicked, this, [this] { save_current(); });
    connect(revert_button_, &QPushButton::clicked, this, [this] { revert_unsaved(); });
    connect(add_button_, &QPushButton::clicked, this, [this] { add_module(); });
    connect(remove_button_, &QPushButton::clicked, this, [this] { remove_module(); });
    connect(edit_parameter_button_, &QPushButton::clicked, this, [this] { edit_raw_parameter(); });
    connect(name_, &QLineEdit::textChanged, this, [this] { mark_dirty(); });
    connect(tags_, &QLineEdit::textChanged, this, [this] { mark_dirty(); });
    connect(notes_, &QPlainTextEdit::textChanged, this, [this] { mark_dirty(); });
    connect(modules_, &QListWidget::itemChanged, this, [this] { mark_dirty(); });
    if (const auto error = library_.open(database_path)) {
        status_->setText("Cannot open local library: " + qtext(error->message));
        load_button->setEnabled(false);
        refresh_button->setEnabled(false);
        new_button->setEnabled(false);
    } else {
        ready_ = true;
        refresh_list();
        load_selected();
    }
    set_editing_enabled(false);
    if (!working_.id.empty()) set_editing_enabled(true);
}

void ToneEditorPage::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    set_compact_layout(width() < 800);
}

void ToneEditorPage::set_compact_layout(bool compact) {
    if (compact == compact_layout_) return;
    compact_layout_ = compact;
    selection_layout_->removeWidget(preset_choice_);
    for (auto* button : selection_buttons_) selection_layout_->removeWidget(button);
    for (auto* button : action_buttons_) actions_layout_->removeWidget(button);
    selection_layout_->addWidget(preset_choice_, 0, 0, 1, compact ? 1 : 2);
    for (int index = 0; index < static_cast<int>(selection_buttons_.size()); ++index)
        selection_layout_->addWidget(selection_buttons_[index],
                                     compact ? index + 1 : 1 + index / 2,
                                     compact ? 0 : index % 2);
    for (int index = 0; index < static_cast<int>(action_buttons_.size()); ++index)
        actions_layout_->addWidget(action_buttons_[index],
                                   compact ? index : index / 2,
                                   compact ? 0 : index % 2);
}

void ToneEditorPage::set_editing_enabled(bool enabled) {
    name_->setEnabled(enabled);
    tags_->setEnabled(enabled);
    notes_->setEnabled(enabled);
    modules_->setEnabled(enabled);
    add_button_->setEnabled(enabled);
    remove_button_->setEnabled(enabled);
    edit_parameter_button_->setEnabled(enabled);
    save_button_->setEnabled(enabled && dirty_);
    revert_button_->setEnabled(enabled && dirty_);
}

void ToneEditorPage::mark_dirty() {
    if (loading_ || working_.id.empty()) return;
    dirty_ = true;
    save_button_->setEnabled(true);
    revert_button_->setEnabled(true);
    status_->setText("Unsaved local edits. Device slot is unchanged.");
}

void ToneEditorPage::refresh_list(const QString& select_id) {
    if (!ready_) return;
    const auto result = library_.search();
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&result)) {
        status_->setText(qtext(error->message));
        return;
    }
    const auto& rows = std::get<std::vector<dwsm::services::PresetSummary>>(result);
    const auto wanted = select_id.isEmpty() ? preset_choice_->currentData().toString() : select_id;
    preset_choice_->clear();
    int selected = 0;
    for (const auto& row : rows) {
        preset_choice_->addItem(qtext(row.name) + " · r" + QString::number(row.current_revision),
                                qtext(row.id));
        if (qtext(row.id) == wanted) selected = preset_choice_->count() - 1;
    }
    if (!rows.empty()) preset_choice_->setCurrentIndex(selected);
}

bool ToneEditorPage::load_selected() {
    if (!ready_ || preset_choice_->count() == 0) return false;
    const auto target_id = preset_choice_->currentData().toString();
    if (dirty_) {
        const auto answer = QMessageBox::question(
            this, "Unsaved local edits", "Save the current local revision before loading another?",
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel) return false;
        if (answer == QMessageBox::Save && !save_current()) return false;
    }
    const auto target_index = preset_choice_->findData(target_id);
    if (target_index < 0) return false;
    preset_choice_->setCurrentIndex(target_index);
    const auto loaded = library_.load(utf8(target_id));
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&loaded)) {
        status_->setText(qtext(error->message));
        return false;
    }
    display_loaded(std::get<dwsm::preset::TonePreset>(loaded));
    return true;
}

void ToneEditorPage::display_loaded(dwsm::preset::TonePreset tone) {
    working_ = std::move(tone);
    loading_ = true;
    name_->setText(qtext(working_.name));
    QStringList tags;
    for (const auto& tag : working_.tags) tags << qtext(tag);
    tags_->setText(tags.join(", "));
    notes_->setPlainText(qtext(working_.notes));
    modules_->clear();
    for (std::size_t index = 0; index < working_.modules.size(); ++index) {
        const auto& module = working_.modules[index];
        auto* item = new QListWidgetItem(qtext(module.slot_id) + "  /  " +
                                         qtext(module.model_id), modules_);
        item->setData(Qt::UserRole, static_cast<int>(index));
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(module.enabled ? Qt::Checked : Qt::Unchecked);
        item->setToolTip(QString::number(module.parameters.size()) + " raw parameter(s)");
    }
    loading_ = false;
    dirty_ = false;
    set_editing_enabled(true);
    status_->setText("Loaded local preset " + qtext(working_.id) +
                     ". Existing raw values can be edited locally; Ampero ranges are unverified.");
}

void ToneEditorPage::revert_unsaved() {
    if (!ready_ || !dirty_ || working_.id.empty()) return;
    const auto answer = QMessageBox::question(
        this, "Revert unsaved edits",
        "Discard unsaved local edits and reload the latest saved revision? "
        "No device slot will change.",
        QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Discard) return;
    const auto loaded = library_.load(working_.id);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&loaded)) {
        QMessageBox::warning(this, "Revert failed", qtext(error->message));
        return;
    }
    const auto index = preset_choice_->findData(qtext(working_.id));
    if (index >= 0) preset_choice_->setCurrentIndex(index);
    display_loaded(std::get<dwsm::preset::TonePreset>(loaded));
    status_->setText("Reverted unsaved local edits. Saved revision and device slot are unchanged.");
}

bool ToneEditorPage::save_current() {
    if (!ready_ || working_.id.empty()) return false;
    auto updated = working_;
    updated.name = utf8(name_->text().trimmed());
    updated.notes = utf8(notes_->toPlainText());
    updated.tags.clear();
    for (const auto& tag : tags_->text().split(',', Qt::SkipEmptyParts)) {
        updated.tags.push_back(utf8(tag.trimmed()));
    }
    updated.modules.clear();
    for (int index = 0; index < modules_->count(); ++index) {
        const auto* item = modules_->item(index);
        const int old_index = item->data(Qt::UserRole).toInt();
        auto module = old_index >= 0 && old_index < static_cast<int>(working_.modules.size())
                          ? working_.modules[old_index]
                          : dwsm::preset::EffectModuleState{};
        if (old_index < 0) {
            module.slot_id = utf8(item->data(Qt::UserRole + 1).toString());
            module.model_id = utf8(item->data(Qt::UserRole + 2).toString());
        }
        module.enabled = item->checkState() == Qt::Checked;
        updated.modules.push_back(std::move(module));
    }
    const auto issues = dwsm::preset::validate_local(updated);
    if (!issues.empty()) {
        QMessageBox::warning(this, "Invalid local preset", issues_text(issues));
        return false;
    }
    const auto saved = library_.save(updated);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&saved)) {
        QMessageBox::warning(this, "Save failed", qtext(error->message));
        return false;
    }
    working_ = std::move(updated);
    dirty_ = false;
    save_button_->setEnabled(false);
    revert_button_->setEnabled(false);
    refresh_list(qtext(working_.id));
    load_selected();
    status_->setText("Saved local revision " + QString::number(std::get<int>(saved)) +
                     ". No device slot was changed.");
    return true;
}

void ToneEditorPage::create_new() {
    if (!ready_) return;
    if (dirty_) {
        const auto answer = QMessageBox::question(
            this, "Unsaved local edits", "Save the current local revision first?",
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (answer == QMessageBox::Cancel) return;
        if (answer == QMessageBox::Save && !save_current()) return;
    }
    bool accepted = false;
    const auto name = QInputDialog::getText(this, "New local preset", "Name:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    dwsm::preset::TonePreset tone;
    tone.id = utf8(QUuid::createUuid().toString(QUuid::WithoutBraces));
    tone.name = utf8(name);
    tone.engine_id = "local-plan";
    tone.firmware_version = "V1.2";
    const auto saved = library_.save(tone);
    if (const auto* error = std::get_if<dwsm::services::LibraryError>(&saved)) {
        QMessageBox::warning(this, "Save failed", qtext(error->message));
        return;
    }
    refresh_list(qtext(tone.id));
    dirty_ = false;
    load_selected();
}

void ToneEditorPage::add_module() {
    if (working_.id.empty()) return;
    bool accepted = false;
    const auto slot = QInputDialog::getText(this, "Add local module", "Slot ID:",
                                            QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || slot.isEmpty()) return;
    const auto model = QInputDialog::getText(this, "Add local module", "Model ID (unverified):",
                                             QLineEdit::Normal, {}, &accepted).trimmed();
    if (!accepted || model.isEmpty()) return;
    auto* item = new QListWidgetItem(slot + "  /  " + model, modules_);
    item->setData(Qt::UserRole, -1);
    item->setData(Qt::UserRole + 1, slot);
    item->setData(Qt::UserRole + 2, model);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    mark_dirty();
}

void ToneEditorPage::remove_module() {
    auto* item = modules_->currentItem();
    if (!item) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index >= 0 && index < static_cast<int>(working_.modules.size()) &&
        !working_.modules[index].parameters.empty() &&
        QMessageBox::question(this, "Remove local module",
                              "This module has raw parameter values. Remove it from the next local revision?")
            != QMessageBox::Yes) return;
    delete modules_->takeItem(modules_->row(item));
    mark_dirty();
}

void ToneEditorPage::edit_raw_parameter() {
    auto* item = modules_->currentItem();
    if (!item) return;
    const int index = item->data(Qt::UserRole).toInt();
    if (index < 0 || index >= static_cast<int>(working_.modules.size())) {
        QMessageBox::information(this, "Raw parameters",
                                 "Save the new local module first before editing its parameters.");
        return;
    }
    auto& module = working_.modules[static_cast<std::size_t>(index)];
    if (module.parameters.empty()) {
        QMessageBox::information(this, "Raw parameters",
                                 "This module has no existing raw parameter values. Unknown IDs cannot be added here.");
        return;
    }
    QStringList names;
    for (const auto& [id, value] : module.parameters) {
        (void)value;
        names << qtext(id);
    }
    bool accepted = false;
    const auto name = QInputDialog::getItem(this, "Existing raw parameter",
                                            "Parameter ID:", names, 0, false, &accepted);
    if (!accepted || name.isEmpty()) return;
    auto& value = module.parameters.at(utf8(name));
    if (auto* integer = std::get_if<std::int64_t>(&value)) {
        const auto input = QInputDialog::getText(this, "Integer raw value",
            "New signed 64-bit value (hardware range unverified):", QLineEdit::Normal,
            QString::number(*integer), &accepted).trimmed();
        if (!accepted) return;
        bool valid = false;
        const auto parsed = input.toLongLong(&valid);
        if (!valid) {
            QMessageBox::warning(this, "Invalid raw value", "Enter a signed 64-bit integer.");
            return;
        }
        *integer = parsed;
    } else if (auto* floating = std::get_if<double>(&value)) {
        const auto input = QInputDialog::getText(this, "Floating-point raw value",
            "New finite value (hardware range unverified):", QLineEdit::Normal,
            QString::number(*floating, 'g', std::numeric_limits<double>::max_digits10),
            &accepted).trimmed();
        if (!accepted) return;
        bool valid = false;
        const auto parsed = input.toDouble(&valid);
        if (!valid || !std::isfinite(parsed)) {
            QMessageBox::warning(this, "Invalid raw value", "Enter a finite number.");
            return;
        }
        *floating = parsed;
    } else {
        const auto answer = QInputDialog::getItem(this, "Boolean raw value", "New value:",
            {"false", "true"}, std::get<bool>(value) ? 1 : 0, false, &accepted);
        if (!accepted) return;
        value = answer == "true";
    }
    item->setToolTip(QString::number(module.parameters.size()) + " raw parameter(s); " +
                     name + " changed locally");
    mark_dirty();
}

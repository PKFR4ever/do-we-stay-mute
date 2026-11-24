#pragma once

#include "services/library/tone_library.hpp"

#include <QWidget>

#include <array>

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QResizeEvent;

class ToneEditorPage final : public QWidget {
public:
    explicit ToneEditorPage(const QString& database_path, QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void set_compact_layout(bool compact);
    void refresh_list(const QString& select_id = {});
    bool load_selected();
    void display_loaded(dwsm::preset::TonePreset tone);
    bool save_current();
    void revert_unsaved();
    void create_new();
    void add_module();
    void remove_module();
    void edit_raw_parameter();
    void mark_dirty();
    void set_editing_enabled(bool enabled);

    dwsm::services::ToneLibrary library_;
    dwsm::preset::TonePreset working_;
    QComboBox* preset_choice_{};
    QGridLayout* selection_layout_{};
    QGridLayout* actions_layout_{};
    std::array<QPushButton*, 3> selection_buttons_{};
    std::array<QPushButton*, 5> action_buttons_{};
    QLineEdit* name_{};
    QLineEdit* tags_{};
    QPlainTextEdit* notes_{};
    QListWidget* modules_{};
    QLabel* status_{};
    QPushButton* save_button_{};
    QPushButton* revert_button_{};
    QPushButton* add_button_{};
    QPushButton* remove_button_{};
    QPushButton* edit_parameter_button_{};
    bool ready_{};
    bool dirty_{};
    bool loading_{};
    bool compact_layout_{true};
};

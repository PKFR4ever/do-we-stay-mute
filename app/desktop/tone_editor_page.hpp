#pragma once

#include "services/library/tone_library.hpp"

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

class ToneEditorPage final : public QWidget {
public:
    explicit ToneEditorPage(const QString& database_path, QWidget* parent = nullptr);

private:
    void refresh_list(const QString& select_id = {});
    bool load_selected();
    bool save_current();
    void create_new();
    void add_module();
    void remove_module();
    void edit_raw_parameter();
    void mark_dirty();
    void set_editing_enabled(bool enabled);

    dwsm::services::ToneLibrary library_;
    dwsm::preset::TonePreset working_;
    QComboBox* preset_choice_{};
    QLineEdit* name_{};
    QLineEdit* tags_{};
    QPlainTextEdit* notes_{};
    QListWidget* modules_{};
    QLabel* status_{};
    QPushButton* save_button_{};
    QPushButton* add_button_{};
    QPushButton* remove_button_{};
    QPushButton* edit_parameter_button_{};
    bool ready_{};
    bool dirty_{};
    bool loading_{};
};

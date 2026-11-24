#pragma once

#include "services/library/tone_library.hpp"

#include <QDialog>

#include <optional>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

class SetlistDialog final : public QDialog {
public:
    explicit SetlistDialog(dwsm::services::ToneLibrary& library, QWidget* parent = nullptr);

protected:
    void reject() override;

private:
    bool confirm_leave();
    bool save_current();
    void refresh_choices(const QString& select_id = {});
    void load_choice();
    void render();
    void create_new();
    void add_entry();
    void move_entry(int delta);
    void remove_entry();

    dwsm::services::ToneLibrary& library_;
    std::optional<dwsm::services::Setlist> working_;
    QComboBox* choices_{};
    QListWidget* entries_{};
    QLabel* status_{};
    QPushButton* save_button_{};
    bool dirty_{};
};

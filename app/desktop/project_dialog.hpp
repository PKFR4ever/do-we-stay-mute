#pragma once

#include "services/library/tone_library.hpp"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

class ProjectDialog final : public QDialog {
public:
    explicit ProjectDialog(dwsm::services::ToneLibrary& library, QWidget* parent = nullptr);

protected:
    void reject() override;

private:
    void refresh_sources();
    void refresh_projects(const QString& selected = {});
    bool load_selected();
    bool resolve_unsaved();
    bool save();
    void create_new();
    void refresh_history(const QString& selected = {});
    void decide(const std::string& decision);
    void mark_dirty();

    dwsm::services::ToneLibrary& library_;
    dwsm::services::ToneProject project_;
    QComboBox* project_choice_{};
    QLineEdit* name_{};
    QPlainTextEdit* notes_{};
    QComboBox* reference_{};
    QComboBox* di_{};
    QListWidget* history_{};
    QLabel* status_{};
    QPushButton* save_button_{};
    QPushButton* keep_button_{};
    QPushButton* retry_button_{};
    bool loading_{};
    bool dirty_{};
};

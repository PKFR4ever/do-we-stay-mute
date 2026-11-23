#pragma once

#include "services/library/tone_library.hpp"

#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

class LibraryPage final : public QWidget {
public:
    explicit LibraryPage(const QString& database_path, QWidget* parent = nullptr);

private:
    void refresh(const QString& select_id = {});
    void show_current();
    void import_json();
    void create_new();
    void edit_json();
    void duplicate_current();
    void toggle_favorite();
    void restore_current();
    void show_error(const QString& message);
    QString current_id() const;

    dwsm::services::ToneLibrary library_;
    QLineEdit* search_{};
    QLineEdit* tag_{};
    QCheckBox* favorites_{};
    QListWidget* list_{};
    QPlainTextEdit* detail_{};
    QLabel* status_{};
    QPushButton* edit_button_{};
    QPushButton* duplicate_button_{};
    QPushButton* favorite_button_{};
    QPushButton* restore_button_{};
    bool ready_{};
};

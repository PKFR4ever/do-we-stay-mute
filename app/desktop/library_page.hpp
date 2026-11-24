#pragma once

#include "services/library/tone_library.hpp"

#include <QWidget>
#include <QFutureWatcher>

#include <array>

class QBoxLayout;
class QCheckBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QResizeEvent;
class QSplitter;

class LibraryPage final : public QWidget {
public:
    explicit LibraryPage(const QString& database_path, QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void set_compact_layout(bool compact);
    void refresh(const QString& select_id = {});
    void show_current();
    void import_json();
    void create_new();
    void edit_json();
    void duplicate_current();
    void toggle_favorite();
    void restore_current();
    void export_backup();
    void compare_revisions();
    void show_error(const QString& message);
    QString current_id() const;

    dwsm::services::ToneLibrary library_;
    QString database_path_;
    QFutureWatcher<std::optional<dwsm::services::LibraryError>> backup_job_;
    QLineEdit* search_{};
    QBoxLayout* filters_layout_{};
    QGridLayout* actions_layout_{};
    QGridLayout* utilities_layout_{};
    std::array<QPushButton*, 7> action_buttons_{};
    std::array<QPushButton*, 5> utility_buttons_{};
    QLineEdit* tag_{};
    QCheckBox* favorites_{};
    QListWidget* list_{};
    QPlainTextEdit* detail_{};
    QSplitter* contents_{};
    QLabel* status_{};
    QPushButton* edit_button_{};
    QPushButton* duplicate_button_{};
    QPushButton* favorite_button_{};
    QPushButton* restore_button_{};
    QPushButton* backup_button_{};
    bool ready_{};
    bool compact_layout_{true};
};

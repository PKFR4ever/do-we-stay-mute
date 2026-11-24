#pragma once

#include "services/library/tone_library.hpp"

#include <QDialog>

class QLabel;
class QListWidget;

class AudioSourcesDialog final : public QDialog {
public:
    AudioSourcesDialog(dwsm::services::ToneLibrary& library, const QString& preset_id,
                       QWidget* parent = nullptr);

private:
    void refresh();
    void attach();
    void export_selected();
    void remove_selected();
    QString current_id() const;

    dwsm::services::ToneLibrary& library_;
    QString preset_id_;
    QListWidget* list_{};
    QLabel* status_{};
};

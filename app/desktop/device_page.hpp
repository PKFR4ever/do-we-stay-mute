#pragma once

#include <QFutureWatcher>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;
namespace dwsm::services { class DiagnosticLog; }

struct DeviceInventory {
    QStringList midi_inputs;
    QStringList midi_outputs;
    QStringList audio_inputs;
    QStringList audio_outputs;
    QStringList errors;
};

class DevicePage final : public QWidget {
public:
    explicit DevicePage(dwsm::services::DiagnosticLog* log, QWidget* parent = nullptr);

private:
    void refresh(bool manual = false);
    void render(const DeviceInventory& inventory);

    QFutureWatcher<DeviceInventory> probe_;
    QTimer poll_{this};
    QLabel* status_{};
    QPlainTextEdit* details_{};
    QPushButton* refresh_button_{};
    dwsm::services::DiagnosticLog* log_{};
    QString last_logged_state_;
    bool has_inventory_{};
    bool had_all_endpoints_{};
};

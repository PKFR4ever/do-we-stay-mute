#pragma once

#include <QFutureWatcher>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class QLabel;
class QPlainTextEdit;
class QPushButton;

struct DeviceInventory {
    QStringList midi_inputs;
    QStringList midi_outputs;
    QStringList audio_inputs;
    QStringList audio_outputs;
    QStringList errors;
};

class DevicePage final : public QWidget {
public:
    explicit DevicePage(QWidget* parent = nullptr);

private:
    void refresh(bool manual = false);
    void render(const DeviceInventory& inventory);

    QFutureWatcher<DeviceInventory> probe_;
    QTimer poll_{this};
    QLabel* status_{};
    QPlainTextEdit* details_{};
    QPushButton* refresh_button_{};
    bool has_inventory_{};
    bool had_all_endpoints_{};
};

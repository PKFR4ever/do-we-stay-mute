#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include "app/desktop/device_page.hpp"

#include <QtConcurrent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

bool is_ampero(const wchar_t* name) {
    return QString::fromWCharArray(name).contains("Ampero One", Qt::CaseInsensitive);
}

DeviceInventory read_inventory() {
    DeviceInventory result;
    for (UINT id = 0; id < midiInGetNumDevs(); ++id) {
        MIDIINCAPSW caps{};
        if (midiInGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
            result.errors << "A MIDI input capability query failed.";
        } else if (is_ampero(caps.szPname)) {
            result.midi_inputs << QString::fromWCharArray(caps.szPname);
        }
    }
    for (UINT id = 0; id < midiOutGetNumDevs(); ++id) {
        MIDIOUTCAPSW caps{};
        if (midiOutGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
            result.errors << "A MIDI output capability query failed.";
        } else if (is_ampero(caps.szPname)) {
            result.midi_outputs << QString::fromWCharArray(caps.szPname);
        }
    }
    for (UINT id = 0; id < waveInGetNumDevs(); ++id) {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
            result.errors << "An audio input capability query failed.";
        } else if (is_ampero(caps.szPname)) {
            result.audio_inputs << QString::fromWCharArray(caps.szPname);
        }
    }
    for (UINT id = 0; id < waveOutGetNumDevs(); ++id) {
        WAVEOUTCAPSW caps{};
        if (waveOutGetDevCapsW(id, &caps, sizeof(caps)) != MMSYSERR_NOERROR) {
            result.errors << "An audio output capability query failed.";
        } else if (is_ampero(caps.szPname)) {
            result.audio_outputs << QString::fromWCharArray(caps.szPname);
        }
    }
    return result;
}

QString line(const QString& label, const QStringList& names) {
    return label + ": " + (names.isEmpty() ? "not listed by Windows" : names.join(", "));
}

} // namespace

DevicePage::DevicePage(QWidget* parent) : QWidget(parent), probe_(this) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(40, 38, 40, 32);
    layout->setSpacing(14);
    auto* heading = new QLabel("i left the amp on");
    heading->setObjectName("pageHeading");
    auto* function = new QLabel("device · read-only endpoint status");
    function->setObjectName("pageFunction");
    auto* subtitle = new QLabel("connected. probably.");
    subtitle->setObjectName("subtitle");
    status_ = new QLabel("Checking Windows endpoints...");
    status_->setWordWrap(true);
    details_ = new QPlainTextEdit;
    details_->setReadOnly(true);
    details_->setAccessibleName("Ampero One endpoint inventory");
    refresh_button_ = new QPushButton("Refresh endpoint inventory");
    auto* button_row = new QHBoxLayout;
    button_row->addWidget(refresh_button_);
    button_row->addStretch();
    auto* caveat = new QLabel(
        "Firmware V1.2 was reported from the pedal display. Endpoint visibility does not "
        "verify MIDI commands, preset read/write, or USB REAMP. Device writes are disabled.");
    caveat->setWordWrap(true);
    caveat->setObjectName("sidebarNote");
    layout->addWidget(heading);
    layout->addWidget(function);
    layout->addWidget(subtitle);
    layout->addSpacing(12);
    layout->addWidget(status_);
    layout->addWidget(details_, 1);
    layout->addLayout(button_row);
    layout->addWidget(caveat);

    connect(refresh_button_, &QPushButton::clicked, this, [this] { refresh(); });
    connect(&probe_, &QFutureWatcher<DeviceInventory>::finished, this, [this] {
        render(probe_.result());
    });
    refresh();
}

void DevicePage::refresh() {
    if (probe_.isRunning()) return;
    details_->clear();
    status_->setText("Checking Windows endpoints...");
    refresh_button_->setEnabled(false);
    probe_.setFuture(QtConcurrent::run(read_inventory));
}

void DevicePage::render(const DeviceInventory& inventory) {
    refresh_button_->setEnabled(true);
    QStringList lines{
        line("MIDI input", inventory.midi_inputs),
        line("MIDI output", inventory.midi_outputs),
        line("Audio input", inventory.audio_inputs),
        line("Audio output", inventory.audio_outputs),
    };
    lines.append(inventory.errors);
    details_->setPlainText(lines.join('\n'));
    status_->setText("Windows endpoint inventory refreshed. No port was opened by this probe.");
}

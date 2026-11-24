#pragma once

#include "dwsm/audio/wav_levels.hpp"

#include <QFutureWatcher>
#include <QString>
#include <QWidget>

#include <optional>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QResizeEvent;
class QSplitter;

struct ClipReport {
    QString path;
    QString error;
    std::optional<dwsm::audio::WavInfo> info;
    std::optional<dwsm::audio::WavLevels> levels;
};

class AudioImportPage final : public QWidget {
public:
    AudioImportPage(const QString& reference_path, const QString& di_path,
                    QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void choose_reference();
    void choose_di();
    void analyze_reference(const QString& path);
    void analyze_di(const QString& path);
    void render();

    QFutureWatcher<ClipReport> reference_job_;
    QFutureWatcher<ClipReport> di_job_;
    QLineEdit* reference_path_{};
    QLineEdit* di_path_{};
    QPlainTextEdit* reference_report_{};
    QPlainTextEdit* di_report_{};
    QSplitter* reports_{};
    QLabel* status_{};
    QPushButton* reference_button_{};
    QPushButton* di_button_{};
    std::optional<ClipReport> reference_;
    std::optional<ClipReport> di_;
};

#pragma once

#include <QFutureWatcher>
#include <QString>
#include <QTemporaryDir>
#include <QWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class WaveformOverview;

struct WaveformBucket { float minimum{}; float maximum{}; };

struct ComparisonReport {
    QString text;
    bool valid{};
    std::vector<WaveformBucket> target_wave;
    std::vector<WaveformBucket> candidate_wave;
    double target_seconds{};
    double candidate_seconds{};
};

struct PlaybackFiles {
    QString target_path;
    QString candidate_path;
    QString error;
    double original_level_difference_db{};
    double target_gain{};
    double candidate_gain{};
};

class ComparePage final : public QWidget {
public:
    ComparePage(const QString& target_path, const QString& candidate_path,
                QWidget* parent = nullptr);
    ~ComparePage() override;

private:
    void update_controls();
    void run_comparison();
    void prepare_playback();
    void invalidate_playback();
    void play(bool candidate);

    QFutureWatcher<ComparisonReport> job_;
    QFutureWatcher<PlaybackFiles> prepare_job_;
    QTemporaryDir temp_;
    PlaybackFiles prepared_;
    QLineEdit* target_path_{};
    QLineEdit* candidate_path_{};
    QCheckBox* same_performance_{};
    QComboBox* mode_{};
    QLabel* mode_hint_{};
    QPushButton* compare_button_{};
    QPushButton* choose_target_{};
    QPushButton* choose_candidate_{};
    QPushButton* prepare_button_{};
    QPushButton* play_target_button_{};
    QPushButton* play_candidate_button_{};
    QPushButton* stop_button_{};
    QPlainTextEdit* result_{};
    WaveformOverview* waveform_{};
    QLabel* status_{};
};

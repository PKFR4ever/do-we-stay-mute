#pragma once

#include "dwsm/preset/tone_preset.hpp"

#include <QSqlDatabase>
#include <QString>
#include <QByteArray>

#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace dwsm::services {

struct LibraryError { std::string message; };
template <typename T> using LibraryResult = std::variant<T, LibraryError>;

struct PresetSummary {
    std::string id;
    std::string name;
    std::string engine_id;
    std::string firmware_version;
    std::string notes;
    std::vector<std::string> tags;
    bool favorite{};
    int current_revision{};
};

struct SetlistEntry {
    std::string song;
    std::string section;
    std::string preset_id;
    std::string target_slot; // Local plan only until hardware slot IDs are verified.
    std::string notes;
};

struct Setlist {
    std::string id;
    std::string name;
    std::vector<SetlistEntry> entries;
};

struct SetlistSummary {
    std::string id;
    std::string name;
    int entry_count{};
};

struct AudioSourceSummary {
    std::string id;
    std::string preset_id;
    std::string role; // reference, di, or candidate
    std::string filename;
    std::string notes;
    std::string sha256;
    std::int64_t byte_size{};
};

struct AudioAttachment {
    AudioSourceSummary summary;
    QByteArray data;
};

struct CandidateRecord {
    std::string id;
    std::string project_id;
    std::string preset_id;
    int revision{};
    std::string audio_source_id; // optional attached candidate WAV
    std::string metric_profile; // aligned or reference
    double spectral_distance{};
    double dynamics_distance{};
    double level_difference_db{};
    std::string decision; // undecided, keep, or retry
    std::optional<double> attack_distance; // reference attack-density difference, per second
};

struct ToneProject {
    std::string id;
    std::string name;
    std::string notes;
    std::string reference_audio_id; // optional attached reference WAV
    std::string di_audio_id; // optional attached DI WAV
    std::vector<CandidateRecord> candidates;
};

class ToneLibrary {
public:
    ToneLibrary();
    ~ToneLibrary();
    ToneLibrary(const ToneLibrary&) = delete;
    ToneLibrary& operator=(const ToneLibrary&) = delete;

    std::optional<LibraryError> open(const QString& path);
    LibraryResult<int> save(const preset::TonePreset& tone);
    LibraryResult<preset::TonePreset> load(const std::string& id) const;
    LibraryResult<preset::TonePreset> load_revision(const std::string& id, int revision) const;
    LibraryResult<std::vector<int>> revision_numbers(const std::string& id) const;
    LibraryResult<int> restore_revision(const std::string& id, int revision);
    LibraryResult<int> duplicate(const std::string& id, const std::string& new_id,
                                 const std::string& new_name);
    LibraryResult<int> branch_revision(const std::string& id, int revision,
                                       const std::string& new_id,
                                       const std::string& new_name);
    std::optional<LibraryError> set_favorite(const std::string& id, bool favorite);
    LibraryResult<std::vector<PresetSummary>> search(const std::string& text = {},
                                                     const std::string& tag = {},
                                                     bool favorites_only = false) const;
    std::optional<LibraryError> save_setlist(const Setlist& setlist);
    LibraryResult<Setlist> load_setlist(const std::string& id) const;
    LibraryResult<std::vector<SetlistSummary>> list_setlists() const;
    // Portable, consistent SQLite snapshot; refuses to overwrite the destination.
    std::optional<LibraryError> export_backup(const QString& path) const;
    std::optional<LibraryError> attach_audio(const AudioSourceSummary& source,
                                             const QByteArray& wav_data);
    LibraryResult<std::vector<AudioSourceSummary>> audio_sources(const std::string& preset_id) const;
    LibraryResult<AudioAttachment> load_audio(const std::string& id) const;
    std::optional<LibraryError> remove_audio(const std::string& id);
    // Saves project metadata; candidate history is append-only via append_candidate.
    std::optional<LibraryError> save_project(const ToneProject& project);
    LibraryResult<ToneProject> load_project(const std::string& id) const;
    LibraryResult<std::vector<std::pair<std::string, std::string>>> list_projects() const;
    std::optional<LibraryError> append_candidate(const CandidateRecord& candidate);
    std::optional<LibraryError> decide_candidate(const std::string& id,
                                                 const std::string& decision);
    // Creates a new self-contained folder; never overwrites an existing destination.
    std::optional<LibraryError> export_project_archive(const std::string& id,
                                                       const QString& destination) const;
    // Imports a validated archive atomically; refuses any existing record ID.
    LibraryResult<std::string> import_project_archive(const QString& directory);

private:
    QString connection_name_;
    QSqlDatabase db_;
};

} // namespace dwsm::services

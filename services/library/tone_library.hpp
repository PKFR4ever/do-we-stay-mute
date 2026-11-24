#pragma once

#include "dwsm/preset/tone_preset.hpp"

#include <QSqlDatabase>
#include <QString>

#include <optional>
#include <string>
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
    std::optional<LibraryError> set_favorite(const std::string& id, bool favorite);
    LibraryResult<std::vector<PresetSummary>> search(const std::string& text = {},
                                                     const std::string& tag = {},
                                                     bool favorites_only = false) const;
    std::optional<LibraryError> save_setlist(const Setlist& setlist);
    LibraryResult<Setlist> load_setlist(const std::string& id) const;
    LibraryResult<std::vector<SetlistSummary>> list_setlists() const;
    // Portable, consistent SQLite snapshot; refuses to overwrite the destination.
    std::optional<LibraryError> export_backup(const QString& path) const;

private:
    QString connection_name_;
    QSqlDatabase db_;
};

} // namespace dwsm::services

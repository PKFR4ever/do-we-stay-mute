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

private:
    QString connection_name_;
    QSqlDatabase db_;
};

} // namespace dwsm::services

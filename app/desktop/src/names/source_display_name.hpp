#pragma once
#include "localization/message.hpp"
#include <QString>
#include <string_view>

namespace qcodex::desktop {
    // A title for a known dictionary repository; its real URL and identity are retained.
    inline UiText dictionary_source_label(std::string_view repository) {
        constexpr std::string_view suffix = "/cod-name-db";
        if (repository.ends_with(suffix)) {
            return ui_message("ui.NameDictionaryPane.owner_dictionary",
                {std::string(repository.substr(0, repository.size() - suffix.size()))});
        }
        return QString::fromUtf8(repository.data(), static_cast<qsizetype>(repository.size()));
    }
}

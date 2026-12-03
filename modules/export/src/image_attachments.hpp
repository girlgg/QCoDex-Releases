#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
#include "transaction.hpp"
#include <map>
namespace qcodex::exporting::detail {
    bool encode_images(const asset::SourceReceipt &,
        const asset::AssetRef &,
        const asset::AppearanceData &,
        bool,
        TextureFormat,
        bool,
        Transaction &,
        std::map<std::string, std::string> &,
        std::vector<localization::Text> &,
        std::vector<std::optional<std::string>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<std::uint32_t> material = {});
}

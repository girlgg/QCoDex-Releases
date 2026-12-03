#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/cache/contracts.hpp>
#include <map>
#include <set>

namespace qcodex::asset_readers::ff24::roster_names {
    /** @brief 同一次同步名称读取复用的语言来源和冻结查找；不跨目录快照保存引用。 */
    struct Cache {
        struct Table {
            asset::SourceLocalization source;
            std::map<std::uint64_t, std::size_t> rows;
            std::set<std::uint64_t> conflicts;
        };
        std::map<std::filesystem::path, std::shared_ptr<const Table>> sources;
        std::map<std::pair<std::filesystem::path, std::uint64_t>, std::vector<catalog::CatalogEntry>> lookups;
    };
    /** @brief 原生声明键对应的双语结果及可复核来源；内部名独立于翻译成败。 */
    struct Tables {
        std::map<std::uint64_t, asset::DisplayNames> entries;
        std::vector<asset::SourceReceipt> sources;
        std::vector<asset::DisplayNameLookup> lookups;
        asset::DisplayNames lookup(std::uint64_t, std::string internal) const;
    };
    /** @brief 按 FF24 原生本地化键读取同目录记录，并验证完整引用、修订、序号与 lease。 */
    bool read(const std::shared_ptr<cache::ICache> &,
        const source::SourceContext &,
        const asset::AssetRef &root,
        const catalog::IReferences &,
        std::span<const std::uint64_t> keys,
        Tables &,
        diagnostics::Failure &,
        std::stop_token,
        Cache &);
}

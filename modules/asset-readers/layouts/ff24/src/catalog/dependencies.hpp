#include <qcodex/cache/contracts.hpp>
#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "records.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <map>
#include <set>
#include <span>
#include <tuple>
namespace qcodex::asset_readers::ff24::catalog_detail {
    struct ResolvedRecord {
        std::shared_ptr<const LoadedSource> source;
        std::size_t header = 0;
        /// @brief 经冻结目录解析的依赖发生项；本文件的直接绑定由调用方按拥有地址核验。
        std::optional<asset::AssetRef> reference;
    };
    struct SourceObservation {
        asset::AssetRef ref;
        asset::SourceReceipt receipt;
    };
    /** @brief 在冻结目录中分页匹配原生声明；只读元数据，不读取候选正文或选择同键首来源。
     * @note 分页结果按 kind/key/引用方式缓存；仅 owned_header 具有 typed 指针依据且原键无占位位时核验拥有关系。
     * 原始键或脚本键不传 owned_header，不能以键的最高位清零推断拥有关系。
     * 返回的候选指针借用本对象，仅在本对象存活期间有效。
     */
    class ReferenceCandidates final {
    public:
        ReferenceCandidates(const LoadedSource &source,
            const asset::AssetRef &root,
            const catalog::IReferences &catalog,
            std::stop_token stop)
            : source(source), root(root), catalog(catalog), stop(stop) {}
        bool find(std::uint32_t kind,
            std::uint64_t raw_key,
            std::optional<std::size_t> owned_header,
            std::vector<const catalog::CatalogEntry *> &,
            diagnostics::Failure &);
        /// @brief 分页预取当前来源的指定类型。实际绑定仍逐个核验拥有地址、世代和修订。
        bool load_owned(std::span<const std::uint32_t> kinds, diagnostics::Failure &failure);

    private:
        const LoadedSource &source;
        const asset::AssetRef &root;
        const catalog::IReferences &catalog;
        std::stop_token stop;
        std::map<std::tuple<std::uint32_t, std::uint64_t, bool>, std::vector<catalog::CatalogEntry>> matches;
        std::set<std::uint32_t> loaded_owned_kinds;
    };
    class Dependencies final {
    public:
        struct Statistics {
            std::uint64_t loads = 0, reused = 0;
            double query_ms = 0, load_ms = 0;
        };
        Dependencies(std::shared_ptr<cache::ICache> cpu_cache,
            const source::SourceContext &game,
            const catalog::IReferences *references,
            const compression::Oodle &decoder,
            std::stop_token cancel)
            : cpu_cache(std::move(cpu_cache)), game(game), references(references), decoder(decoder), cancel(cancel) {}
        /** @brief 解析同一安装内的原生依赖，显式选择优先，否则读取冻结目录中同类型同键的首个真实定义。 */
        bool resolve(std::uint32_t kind, std::uint64_t raw, ResolvedRecord &, diagnostics::Failure &);
        /** @brief 首次读取前核验完整显式依赖列表；原序不形成候选优先级，冲突不取首项。
         * @note 只冻结目录身份；真实 resolve 命中相同 kind/key 时才读取该明确来源。
         */
        bool set_selections(std::span<const asset::AssetRef>, diagnostics::Failure &);
        /** @brief 核验并读取已冻结的明确 real candidate；不替调用者执行选择。 */
        bool read_candidate(const asset::AssetRef &, ResolvedRecord &, diagnostics::Failure &);
        const std::map<std::string, SourceObservation> &observations() const {
            return source_observations;
        }
        const Statistics &statistics() const {
            return dependency_statistics;
        }
        /** @brief 本次真正读取的完整定义引用；来源收据仍逐资产保留。 */
        const std::map<std::string, asset::AssetRef> &definitions() const {
            return consumed_definitions;
        }

    private:
        std::shared_ptr<cache::ICache> cpu_cache;
        const source::SourceContext &game;
        const catalog::IReferences *references;
        const compression::Oodle &decoder;
        std::stop_token cancel;
        /** @brief 分页跳过占位，返回首个真实定义的完整目录引用。 */
        bool find_definition(std::uint32_t kind, std::uint64_t key, asset::AssetRef &, diagnostics::Failure &);
        bool load_candidate(const asset::AssetRef &,
            std::uint32_t kind,
            std::uint64_t key,
            ResolvedRecord &operation_output,
            diagnostics::Failure &operation_failure);
        std::map<std::pair<std::uint32_t, std::uint64_t>, asset::AssetRef> choices;
        std::map<std::pair<std::uint32_t, std::uint64_t>, asset::AssetRef> explicit_selections;
        std::map<std::string, std::shared_ptr<const LoadedSource>> bodies;
        /// @brief 按真实资产身份保留每个已核引用；同文件的缓存不能吞掉其他 kind/key/ordinal。
        std::map<std::string, SourceObservation> source_observations;
        std::map<std::string, asset::AssetRef> consumed_definitions;
        Statistics dependency_statistics;
    };
} // namespace qcodex::asset_readers::ff24::catalog_detail

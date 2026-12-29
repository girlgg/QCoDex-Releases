#pragma once
#include <algorithm>
#include <qcodex/catalog/service.hpp>
#include "../native/fastfile/package.hpp"
#include "../native/fastfile/input_stamp.hpp"
#include "../catalog/occurrence.hpp"
#include "roster_names.hpp"
#include <qcodex/composition/definitions.hpp>
namespace qcodex::asset_readers::ff25 {
    /** @brief 当前来源的名称、角色和武器共用原生准备；仅串行使用，释放后不延长 arena 寿命。 */
    struct DefinitionSource {
        DefinitionSource(source::SourceContext game,
            asset::AssetRef anchor,
            std::shared_ptr<cache::ICache> memory,
            std::shared_ptr<const ModelLayouts> layouts,
            database::AssetRepository &artifacts)
            : game(std::move(game)), anchor(std::move(anchor)),
              packages(std::move(memory), std::move(layouts), &artifacts) {}
        bool open(const asset::AssetRef &,
            std::shared_ptr<const native::fastfile::PackageGraph> &,
            diagnostics::Failure &,
            std::stop_token);
        bool prepare(const asset::AssetRef &,
            std::shared_ptr<const native::fastfile::PackageGraph> &,
            diagnostics::Failure &,
            std::stop_token);
        std::shared_ptr<const asset::ISourceLease> input_lease() const;
        /// @brief 本来源批次消费的全部输入，保持到批量发布前统一核验。
        void hold_input(std::shared_ptr<const asset::ISourceLease> lease) {
            if (lease && std::ranges::find(held_inputs, lease) == held_inputs.end()) {
                held_inputs.push_back(std::move(lease));
            }
        }
        /** @brief 本次完整输入观察和目标类型组成的派生缓存键，不重复枚举相同输入。 */
        std::string cache_key(std::string_view request_key) const {
            auto result = std::string(request_key) + ":definitions/2:" + revision;
            for (const auto type : types) {
                result += ":" + std::to_string(type);
            }
            return result;
        }
        bool browsing = false;
        /// @brief 首扫名称与组装读取共用的有界语言表，最后一个并发来源完成后释放。
        std::shared_ptr<catalog_detail::LocalizationCache> languages;
        roster_names::LookupCache label_queries;
        double preparation_work = 0;
        source::SourceContext game;
        asset::AssetRef anchor;
        native::fastfile::PackageLoader packages;
        /// @brief 本定义读取器拥有的固定目录及同步依赖请求；依赖图不延长目录借用。
        catalog::ReadSession references;
        std::unique_ptr<native::fastfile::PackageRequest> request;
        std::string revision;
        std::shared_ptr<const native::fastfile::InputStamp> stamp;
        std::vector<std::uint32_t> types;
        std::shared_ptr<const native::fastfile::PackageGraph> graph;
        std::vector<std::shared_ptr<const asset::ISourceLease>> held_inputs;
    };
    /** @brief FF25 来源内的武器投影，拥有读取实现，原生准备由 DefinitionSource 共享。 */
    class WeaponDefinitions {
    public:
        virtual ~WeaponDefinitions() = default;
        virtual bool read(const asset::AssetRef &,
            composition::WeaponDefinition &,
            diagnostics::Failure &,
            std::stop_token,
            const composition::RosterProgressSink &) = 0;
    };
    std::unique_ptr<WeaponDefinitions> make_definition_weapons(const catalog::Service &,
        const assets::SourceService &,
        std::shared_ptr<cache::ICache>,
        std::shared_ptr<DefinitionSource>);
}

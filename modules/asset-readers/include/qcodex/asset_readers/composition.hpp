#pragma once
#include <qcodex/asset_readers/source.hpp>
#include <qcodex/composition/definitions.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/composition/offline_sequence.hpp>
#include <qcodex/composition/graph.hpp>
namespace qcodex::database {
    class AssetRepository;
}
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::assets {
    class SourceService;
}
namespace qcodex::asset_readers {
    /**
     * @brief 创建提供方角色组装实现；借用的目录、名称和 program 解析能力须覆盖实现寿命。
     */
    std::unique_ptr<composition::ICharacters> make_characters(const catalog::Service &,
        const assets::SourceService &,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ff25::ModelLayouts>);
    /**
     * @brief 创建提供方武器组装实现；由装配端保持注入依赖存活。
     */
    std::unique_ptr<composition::IWeapons> make_weapons(const catalog::Service &,
        const assets::SourceService &,
        std::filesystem::path cache,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ff25::ModelLayouts>);
    /**
     * @brief 创建提供方离线序列求值实现，借用目录读取能力。
     */
    std::unique_ptr<composition::IOfflineSequence> make_offline_sequence(const catalog::Service &);
    /**
     * @brief 创建提供方组装图实现，借用目录服务。
     */
    std::unique_ptr<composition::ICompositionGraph> make_composition_graph(const catalog::Service &,
        const composition::ICharacters &,
        const composition::IWeapons &,
        std::shared_ptr<cache::ICache>);
    /** @brief 创建串行来源定义读取能力，原生准备的寿命只覆盖当前来源。 */
    std::unique_ptr<composition::IDefinitions> make_definitions(const catalog::Service &,
        database::AssetRepository &artifacts,
        const assets::SourceService &,
        std::shared_ptr<cache::ICache> memory,
        std::shared_ptr<const ff25::ModelLayouts>);
}

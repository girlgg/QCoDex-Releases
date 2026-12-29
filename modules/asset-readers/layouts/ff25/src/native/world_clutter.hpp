#pragma once
#include "models.hpp"

namespace qcodex::asset_readers::ff25::native {
    struct FeatureRecord;
    struct WorldTerrainInputs;
    /** @brief 从原始密度位图和高度资源生成的静态候选；point为文件点表索引，不是GPU分配槽。 */
    struct ClutterPlacement {
        fastfile::zone::View model;
        std::uint32_t model_slot = 0, collection = 0, point = 0, tile_x = 0, tile_y = 0;
        asset::SceneTransform transform{};
        asset::ProviderPayload payload;
    };

    /**
     * @brief 单次World读取中绑定clutter来源并复用实际读取的高度资源。
     * @note 借用 graph、原绘制声明、inputs 和 extract 至析构；同步调用，不跨请求或线程共享可变状态。
     */
    class WorldClutter final {
    public:
        WorldClutter(const fastfile::PackageGraph &graph,
            fastfile::zone::View draw,
            const FeatureRecord &layout,
            std::uint64_t world_key,
            const ModelStreamReader &extract,
            const WorldTerrainInputs &inputs,
            std::stop_token stop);
        ~WorldClutter();
        WorldClutter(const WorldClutter &) = delete;
        WorldClutter &operator=(const WorldClutter &) = delete;

        /**
         * @brief 展开一个原始集合的候选点；完整成功后才发布本集合结果。
         * @note 使用文件密度位图及最高声明高度层；逐帧密度倍率、遮罩与可见性另报缺口。
         */
        bool read(std::uint32_t collection, std::vector<ClutterPlacement> &output, diagnostics::Failure &failure);
        /// @brief 保存已使用的原始声明、资源和像素；供同一场景分区中的候选共同引用。
        bool retain_sources(asset::ProviderPayload &output, diagnostics::Failure &failure) const;

    private:
        struct State;
        std::unique_ptr<State> state;
    };
}

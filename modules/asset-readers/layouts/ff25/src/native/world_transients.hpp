#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include <array>
#include <functional>

namespace qcodex::asset_readers::ff25::native {
    struct FeatureRecord;
    struct TransientFile {
        std::string name;
        std::uint64_t key = 0;
    };
    // File-table interpretation is independent of the optional asset-route table.
    bool read_transient_files(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::vector<TransientFile> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    struct WorldZoneSource {
        std::shared_ptr<const fastfile::PackageGraph> graph;
        fastfile::zone::View root;
    };
    /** @brief 由分区神经光照网格声明的一段原 GPU 缓冲；图存活期间可从 bytes 读取。 */
    struct NeuralGridBuffer {
        fastfile::zone::View bytes;
        std::uint32_t flags = 0, offset = 0, stride = 0, count = 0;
    };
    /** @brief 对应着色器 t8 的状态缓冲及 MP/SP 原变体选择掩码。 */
    struct NeuralGridVariant {
        NeuralGridBuffer buffer;
        std::uint64_t mask = 0;
    };
    /** @brief FF25 神经光照网格的一条状态行及原着色器的已声明输入。 */
    struct NeuralGridState {
        std::array<float, 3> minimum{}, maximum{};
        std::array<std::uint32_t, 3> cells{};
        float cell_size = 0;
        /// @brief 按 t0–t7 排列，分区的状态变体单独提供 t8。
        std::array<NeuralGridBuffer, 8> buffers;
        std::vector<NeuralGridVariant> variants;
    };
    /** @brief 分区神经光照网格头中的原回退采样位置及状态表项数。 */
    struct NeuralGridHeader {
        /// @brief 原网格作者标志开启时才有坐标，单位为原 World 单位。
        std::optional<std::array<float, 3>> authored_point;
        std::uint32_t state_count = 0;
        /// @brief 借用当前网格来源核验过的头部声明。
        const FeatureRecord *layout = nullptr;
    };
    /// @brief 按视图身份取得网格来源的原生头部声明。
    const FeatureRecord *neural_grid_layout(
        const fastfile::PackageGraph &, fastfile::zone::View, diagnostics::Failure &);
    /** @brief 读取光照网格头，独立核验作者位置，状态缓冲缺失不影响该来源记录。 */
    bool read_neural_grid_header(const fastfile::PackageGraph &graph,
        fastfile::zone::View grid,
        NeuralGridHeader &output,
        diagnostics::Failure &failure);
    /** @brief 按同一网格头核对状态表，空项保持原索引，缓冲范围借用 graph。 */
    bool read_neural_grid_states(const fastfile::PackageGraph &graph,
        fastfile::zone::View grid,
        const NeuralGridHeader &header,
        std::vector<std::optional<NeuralGridState>> &output,
        diagnostics::Failure &failure);
    using WorldZoneReader =
        std::function<bool(std::uint32_t, std::optional<WorldZoneSource> &, diagnostics::Failure &)>;
    // One synchronous world read owns the frozen manifest and selected input leases.
    class WorldTransientSources final {
    public:
        WorldTransientSources(const fastfile::PackageLoader &,
            const source::SourceContext &,
            std::shared_ptr<const fastfile::PackageGraph>,
            std::uint64_t,
            std::stop_token);
        ~WorldTransientSources();
        bool read(
            std::uint32_t, std::optional<WorldZoneSource> &operation_output, diagnostics::Failure &operation_failure);
        /** @brief 以 World 的实际分区槽为准，缺少常驻绑定时使用同一原始文件表。 */
        bool resolve(fastfile::zone::View world,
            std::uint32_t partition,
            WorldZoneSource &,
            diagnostics::Failure &);
        /// @brief 环境或烘焙消费结束时独立复核 resolve 使用的全部冻结请求清单，随后解除借用。
        bool finish_resolution(diagnostics::Failure &);
        /// @brief 本请求实际打开的外部分区次数，包含同区重开。
        std::uint32_t opened() const;
        /// @brief 本请求重复使用活动分区的次数。
        std::uint32_t reused() const;
        void bind(asset::SourceReceipt &) const;

    private:
        bool read_partition(std::uint32_t, std::optional<WorldZoneSource> &, diagnostics::Failure &, bool resolving);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::asset_readers::ff25::native

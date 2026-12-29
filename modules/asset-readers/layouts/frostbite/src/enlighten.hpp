#pragma once

#include "content.hpp"

#include <array>
#include <optional>
#include <vector>

namespace qcodex::asset_readers::frostbite {
    using EnlightenShaderKey = std::array<std::uint8_t, 16>;
    /// @brief 27309814 RVA 61fff69..61fffa9 先与 a281668 比较，命中时跳过普通着色键路径。
    inline constexpr EnlightenShaderKey enlighten_special_key{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x39, 0x30, 0, 0};
    /** @brief 80 字节原始着色记录，无运行时覆盖时的反照率输入。 */
    struct EnlightenShader {
        std::uint32_t ordinal;
        std::array<float, 4> albedo;
    };
    /** @brief 单一环境配置中的静态 GI 输入。方向沿光线传播，不含运行时覆写。 */
    struct EnlightenEnvironment {
        std::array<float, 3> incident;
        std::array<float, 4> special_albedo;
        float gain;
        /// @brief 静态辐射度输入，含 Gi 增益与 1/π，不含视口亮度缩放。
        std::array<float, 3> radiance;
        asset::SceneDistantLighting distant;
    };
    /** @brief 以已核验的 OutdoorLight 与 Gi 组件计算普通静态分支。 */
    bool enlighten_environment(View outdoor,
        View gi,
        View sky,
        const asset::SceneDirectionalLight &light,
        EnlightenEnvironment &out,
        diagnostics::Failure &failure);
    using EnlightenShaders = std::map<EnlightenShaderKey, EnlightenShader>;
    bool enlighten_shaders(const Body &, View, EnlightenShaders &, diagnostics::Failure &, std::stop_token);

    /** @brief 借用当前 RES 正文中的放置键、间接值、UV 变换和工作区原始表。 */
    struct EnlightenTables {
        View data, lookup, values, transforms, workspaces;
        /// @brief 所有者启用光照图且正文 +34 未请求附加纹理对，适用初始模式 1。
        bool single_direction_pair = false;
        /// @brief 数据库 RES 元数据 +8 的 bit 12 同时选择方向缩放和法线响应下限。
        bool scale_direction = false;
        /// @brief 6070f1e..6070f31。曝光取正文原值，不使用方向编码的附加倍率。
        std::optional<float> lightmap_exposure;
        /// @brief 数据库声明 FP16 时的有效照度增益，含方向模式的附加缩放。
        std::optional<float> fp16_gain;
        /// @brief 仅在绑定实际地图的对应天空配置后可用，原始 RES 视图不推定替换。
        bool replace_lower_hemisphere = false;
        /// @brief 与工作区同序的有序键表下标，借用数据库正文。仅解析 +108h 位 2 清零的分支。
        std::vector<View> placement_indices;
        std::vector<EnlightenShaderKey> shader_keys;
        /** @brief GEIW 所属工作区、预计算块及其原始计数。偏移相对于数据库正文。 */
        struct Input {
            std::size_t workspace, block;
            std::uint32_t samples, clusters, capacity;
            /** @brief 按类型 6 槽序排列的原始 ID 和类型 8 还原键。 */
            struct Material {
                std::uint64_t id;
                EnlightenShaderKey key;
            };
            /** @brief 单簇内一个材质槽的样本数。 */
            struct Contribution {
                std::uint32_t cluster;
                std::uint16_t slot, samples;
            };
            std::vector<Material> materials;
            std::vector<Contribution> distribution;
            /// @brief 静态方向光的一次反射。前段为原始簇，后段按 GEDG 顺序归并，空项表示未解。
            using Response = std::optional<std::array<float, 3>>;
            std::vector<Response> reflected;
        };
        std::map<std::array<std::uint8_t, 16>, Input> inputs;
    };

    /** @brief 校验来源正文、重定位边界和按无符号键排序的放置目录。 */
    bool enlighten_tables(const Body &, View, EnlightenTables &, diagnostics::Failure &, std::stop_token);

    /** @brief 从原始导出对象 GUID 和组合后的米制世界变换计算登记键。退化变换不产生键。 */
    std::optional<std::uint32_t> enlighten_key(View guid, const asset::SceneTransform &world);

    /** @brief 单方向压缩求解器的静态太阳反射。法线响应取运行时下限裁剪前的值。 */
    struct EnlightenDirections {
        std::uint64_t resolved = 0, positive = 0;
        double response_sum = 0;
        std::uint64_t clamped = 0;
        /// @brief 仅累计有能量的静态贡献，保留量化前的方向 RGB 与校正分母。
        std::array<double, 4> encoded_sum{};
        /// @brief 完整压缩区域内 RGBA8 四通道字节和、实际展开数及无方向块覆盖的照明纹素数。
        std::array<std::uint64_t, 4> packed_sum{};
        std::uint64_t expanded = 0, uncovered = 0;
    };

    /** @brief 单方向压缩块中可完整求值的静态照度，峰值为量化后实际存储的值。 */
    struct EnlightenIrradiance {
        std::uint64_t packed = 0, positive = 0, clipped = 0;
        std::array<float, 3> peak{};
    };

    /** @brief 输出行中至少有一个非零环境系数，以及其中仍需实际立方体读回的行数。 */
    struct EnlightenEnvironmentCoverage {
        std::uint64_t affected = 0, readback = 0;
    };

    /** @brief GESG 求解块的实际输入与输出范围，source 为零表示未解释的块类型或版本。 */
    struct EnlightenSolver {
        std::uint64_t source = 0;
        std::uint32_t groups = 0, inputs = 0, texels = 0;
        std::uint64_t terms = 0, sentinels = 0;
        std::uint32_t reduced_texels = 0;
        /// @brief 逐输出行原始传递系数和的最大值，含特殊列，不表示场景亮度。
        double peak_row_sum = 0;
        std::uint32_t bound_inputs = 0, special_inputs = 0;
        /// @brief 环境缓冲六个面的原始边长与各组引用环境槽的总项数。
        std::uint32_t environment_edge = 0;
        std::uint64_t environment_terms = 0;
        /// @brief 仅统计普通列全部可解的静态方向光一次反射，排除独立环境项。
        std::uint32_t resolved_texels = 0, positive_texels = 0;
        std::array<float, 3> peak_reflected{};
        EnlightenDirections directions;
        EnlightenIrradiance irradiance;
        EnlightenEnvironmentCoverage environment_coverage;
    };

    /** @brief 按原始块边界校验权重索引、输入容量和不重复的输出坐标。 */
    bool enlighten_solver(const EnlightenTables &,
        std::size_t workspace,
        EnlightenSolver &,
        diagnostics::Failure &,
        std::stop_token,
        std::optional<Bytes> *transfer = nullptr);

    struct Ebx;

    /** @brief 世界网格组件中的照明数据库和分块。读取时沿原组件来源解析，坐标保留 EBX 顺序。 */
    struct EnlightenGrid {
        struct Cell {
            std::array<std::int32_t, 3> coordinates;
            std::vector<std::pair<std::string, std::uint32_t>> blocks;
        };
        asset::AssetRef owner;
        std::string database;
        /// @brief 原组件位置、网格和数据库表中的原始下标。空项也占用下标。
        std::uint32_t component, index, layer;
        /// @brief fbeaf54b 的原生初始值，运行时属性覆盖不可由文件推断。
        std::uint32_t initial_index;
        float edge;
        std::vector<Cell> cells;
    };

    /** @brief 读取已核验组件 +48 的网格表，分别保存各数据库标识对应的原始分块。 */
    bool collect_probe_grids(
        const Ebx &, const asset::AssetRef &, std::size_t object, std::vector<EnlightenGrid> &, diagnostics::Failure &);

    /** @brief 一次场景读取中经过创建条件的 Enlighten 组件，不代表当前帧已启用。 */
    struct EnlightenLayer {
        asset::AssetRef owner;
        /// @brief 仅表示 60af680 的初始描述符布局，不推定工作区已就绪。
        bool single_direction_pair = false;
        /// @brief 作为首个活动数据库时提供场景光照图曝光。
        std::optional<float> lightmap_exposure;
        /// @brief 完整静态传输矩阵和已解的普通列。环境列保留实际槽号，交给 BF 在调色后求值。
        std::optional<Bytes> transfer;
        /// @brief 四系数 GESH 静态输入包，保留环境列及未解普通列的区别。
        Bytes probe_transfer;
        /// @brief 分格的探针树、局部砖地址、静态源索引、虚拟点和跨格插值记录。
        std::vector<Bytes> grid_transfers;
        /// @brief 已核验网格单元、分块、映射行及关联的流式体积数，不表示运行时已求解或驻留。
        std::uint64_t grid_cells = 0, grid_blocks = 0, grid_rows = 0, grid_volumes = 0;
        /// @brief 内嵌及流式探针集合数。
        std::uint32_t inline_volumes = 0, streamed_volumes = 0;
        std::uint64_t probe_positions = 0, external_probe_rows = 0;
        /// @brief 分组矩阵的完整行、正响应行和无列行。峰值取 RGB 各通道的四个系数绝对值最大值。
        std::uint64_t probe_groups = 0, probe_terms = 0, probe_environment_columns = 0;
        std::uint64_t resolved_probe_rows = 0, positive_probe_rows = 0, empty_probe_rows = 0;
        std::array<float, 4> probe_peak{};
        std::string database;
        std::vector<EnlightenShaderKey> shader_keys;
        /** @brief 仅保留全部输入可解析的静态簇，按工作区序号与簇序号索引。 */
        std::map<std::pair<std::size_t, std::uint32_t>, std::array<std::uint8_t, 4>> albedo;
        std::uint64_t environment_terms = 0;
        EnlightenEnvironmentCoverage environment_coverage;
        std::uint64_t material_slots = 0, special_slots = 0, material_samples = 0;
        std::uint64_t clusters = 0, sampled = 0, exposed = 0;
        /// @brief 单位方向光下法线与可见度共同产生正响应的簇数及所有已采样簇的响应总和。
        std::uint64_t lit_clusters = 0;
        double response_sum = 0;
        std::uint64_t resolved_texels = 0, positive_texels = 0;
        std::array<float, 3> peak_reflected{};
        EnlightenDirections directions;
        EnlightenIrradiance irradiance;
        std::optional<float> fp16_gain;
        /// @brief 组件 +40 的有符号降序优先级。+50 为初始请求，资源就绪后才可进入候选列表。
        std::int32_t priority = 0;
        bool initially_enabled = false;
        std::uint64_t regions = 0, texels = 0, terms = 0, sentinels = 0, unresolved = 0;
        /** @brief 原始键及其连续 u32 映射范围，first 是 mappings 中的元素序号。 */
        struct Entry {
            std::uint32_t key;
            std::size_t first, count;
            /// @brief 由原始工作区索引关联的已解码 GESG 区域数量，不表示实际激活。
            std::size_t region_count = 0;
        };
        std::vector<Entry> entries;
        /// @brief 仅 Entry 覆盖的范围有效。最高位保留给需按顶点程序解释的子索引。
        std::vector<std::uint32_t> mappings;
        std::vector<std::array<float, 4>> transforms;
    };

    /** @brief 经当前内容租约读取原始值索引并解析每个键对应的图集变换。 */
    bool read_enlighten_layer(ContentRead &,
        const EnlightenShaders &,
        const std::optional<EnlightenEnvironment> &environment,
        std::span<const EnlightenGrid>,
        EnlightenLayer &,
        diagnostics::Failure &);
}

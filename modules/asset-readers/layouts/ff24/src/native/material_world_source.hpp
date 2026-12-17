#pragma once
#include "bytes.hpp"
#include <optional>
#include <qcodex/asset/asset_ref.hpp>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 随实际 World 请求冻结的完整来源身份；路径为原 AssetRef 的 UTF-8 编码。
     * @note 仅 FF24 提供方解释，不把表面序号替换成当前 draw ID。
     */
    struct WorldSourceReference {
        std::string provider, family, version, adapter_revision, reader_revision;
        std::string catalog_id, source_id, asset_id, source_path, source_revision, type_id;
        std::uint64_t source_generation = 0, ordinal = 0;
        std::optional<std::string> source_observation, native_key, object_key;
        asset::ProviderPayload payload;
        bool operator==(const WorldSourceReference &) const = default;
    };
    /** @brief 独立文件参考请求下的真实放置来源，不代表当前 Source32 行或 draw index。 */
    struct WorldPoseSource {
        std::string policy;
        WorldSourceReference world;
        std::uint32_t model_table = 0, instance_count = 0;
    };
    /** @brief 原 ff24.placement/1 字节和可缺席的完整 World 文件权限；旧载荷不升级。 */
    struct WorldPlacementSnapshot {
        Bytes collection;
        std::uint32_t instance_index = 0;
        Bytes pose;
        std::optional<WorldPoseSource> file_reference;
    };

    /** @brief 放置快照实际采用的字段坐标。缺省值仅用于解码旧版快照及选择旧写入版本。 */
    struct WorldPlacementLayout {
        std::size_t collection_size = 16, first_instance = 0, instance_count = 4, model_index = 8;
        std::size_t pose_size = 24, position = 0, quaternion = 12, scale = 20;
        std::uint32_t position_divisor = 4096;
        bool operator==(const WorldPlacementLayout &) const = default;
    };
    /// @brief ff24.placement/2 随原始字节保存同源的放置与集合布局。
    struct WorldPlacementSnapshotV2 {
        WorldPlacementSnapshot original;
        WorldPlacementLayout layout;
    };
    inline constexpr std::string_view world_file_pose_reference_policy = "ff24.qcodex.world-file-pose-reference/1";

    /** @brief 一个文件原生模型表/LOD/表面的并行 metadata 与完整 Source31 行。 */
    struct WorldSurfaceSourceRow {
        std::uint32_t model_table = 0, lod = 0, surface = 0, row = 0;
        Bytes metadata, data;
    };
    /** @brief 本次 SceneReader 绑定到实际 Surface 的文件行；所有等价模型表别名必须给出相同32B。
     * @note 不声明原生 aggregate 表起点、当前 pipelineTag 或运行时上传完成。
     */
    struct WorldSurfaceSource {
        std::string policy;
        WorldSourceReference world;
        std::string model_source, model_revision, model_key;
        std::uint64_t model_header_origin = 0;
        std::vector<WorldSurfaceSourceRow> rows;
    };
    inline constexpr std::string_view world_smodel_source_reference_policy =
        "ff24.qcodex.world-smodel-source-reference/1";

    /** @brief 普通 World 预览显式选择的文件局部材质域，不代表原生当前帧或实例表。
     * @note 使用资产参考位置、N/T 与文件 float2 UV；不授权原生页表、half2 上传、天气、屏幕或外部材质替换。
     */
    struct WorldMaterialReference {
        std::string policy;
        /// @brief 独立选择原颜色流缺席支；旧基础请求缺省不授予该参考输出。
        std::optional<std::string> vertex_material;
        /// @brief v2 实际 World 调用方独立请求原 smodelSurfData 行与 packed 顶点；旧 v1 缺席不授权。
        std::optional<std::string> smodel_source;
        /// @brief scene 成功固定原 World 后填入；调用方不预造或替换来源。
        std::optional<WorldSourceReference> source;
        /// @brief v3 World 调用方独立选择原始放置 q/halfscale；v1/v2 和 Model2 不提供该权限。
        std::optional<std::string> file_pose;
    };
    inline constexpr std::string_view world_material_reference_policy = "ff24.qcodex.world-source-local-reference/1";

    inline constexpr std::string_view world_absent_colour_reference_policy =
        "ff24.qcodex.world-source-absent-colour-reference/1";

    /** @brief 原始 World 表面、UGB 声明与完整 UV 平面；参考请求只由 World 预览调用方追加。
     * @note 保留既有 ff24.world_mesh/1 原字段。旧快照缺少 material_policy 时不推定参考请求。
     */
    struct WorldMeshSnapshot {
        Bytes surface, ugb, uv_layers;
        std::optional<std::string> material_policy;
        /** @brief 原 UGB +84（十进制，0x54）声明的逐顶点四字节 half2，不解释为当前位移。
         * @note 缺值表示旧快照或尚未核验的数据来源；有值且空只保存原 +84 为零的缺流声明。
         * 非空时为原 zone 字节的完整 vertex_count×4 区间，不生成原生缺流默认值。
         */
        std::optional<Bytes> ugb84_half2;
        /// @brief 实际 World 调用方冻结的完整来源；仅拥有同一原行和同 zone 的层输入，旧快照缺席不推定。
        std::optional<WorldSourceReference> layer_source;
        /// @brief 原 UGB +52 的逐顶点 packed u32；实际单至三层域保存 N*4 文件字节，原零偏移保留空声明。
        std::optional<Bytes> ugb52_colour;
        /// @brief 原 UGB +68 的层1法线变换 packed u32；不归一化，也不以 identity 替代存在的流。
        std::optional<Bytes> ugb68_normal1;
        /// @brief 原 UGB +72 的层2法线变换；仅实际三层 World 请求保存同 zone 的完整 N*4 字节，旧快照缺席不补值。
        std::optional<Bytes> ugb72_normal2;
    };

    /// @brief 材质复核读取原表面的顶点数和实际 Draw 行。缺省值只描述 ff24.world_mesh/1。
    struct WorldMeshLayout {
        std::size_t surface_size = 40, draw_size = 128, surface_vertices = 24;
        std::size_t stream_source = 20, layer_count = 28, draw_vertices = 32;
        std::size_t colour = 52, normal1 = 68, normal2 = 72;
        std::uint32_t file_stream_source = 65535;
        bool operator==(const WorldMeshLayout &) const = default;
    };
    /// @brief 保存改变过的源行布局及既有 World 参考数据。
    struct WorldMeshSnapshotV2 {
        WorldMeshSnapshot original;
        WorldMeshLayout layout;
    };
}

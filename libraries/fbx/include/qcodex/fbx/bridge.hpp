#pragma once
#include <cstdint>
#if defined(QCODEX_FBX_BUILD)
#define QCODEX_FBX_API __declspec(dllexport)
#else
#define QCODEX_FBX_API __declspec(dllimport)
#endif

/**
 * @brief FBX SDK 场景的不透明所有者，所有操作由同一所有者线程调用。
 * @note 借用 UTF-8 字符串和数组均同步消费；所有权、STL 和 SDK 对象不跨 CRT 边界。
 * 场景整个寿命（含析构）串行化 SDK 访问。回调不能重入本 API 或抛出异常。
 * @warning 任一操作失败后丢弃场景，不将其作为可回滚编辑会话；没有异常跨越 ABI。
 */
struct qcodex_fbx_scene;
/**
 * @brief 场景桥接的明确成功、输入错误、SDK 失败或取消码。
 */
enum class FbxError {
    none,
    invalid_input,
    sdk_failure,
    cancelled
};
/**
 * @brief 创建失败返回的错误码及有界 UTF-8 详情缓冲区。
 */
struct FbxDiagnostic {
    FbxError code;
    char detail[1024];
};
/**
 * @brief 借用输入中的三维平移和 xyzw quaternion，桥接同步读取。
 */
struct FbxTransformView {
    double translation[3];
    double rotation_xyzw[4];
};
/**
 * @brief 场景名称、明确轴约定、每单位厘米数及目标 FBX 文件版本。
 */
struct FbxSceneOptions {
    const char *name;
    enum Axis {
        maya_z_up
    } axis;
    double unit_centimeters;
    const char *file_version;
};
/**
 * @brief 当前 LOD 内一个骨骼的父索引、借用名称和局部变换。
 */
struct FbxBoneView {
    int parent_local; ///< 当前 LOD 的父骨索引；-1 连接到当前 LOD/root。
    const char *name;
    FbxTransformView local;
};
/**
 * @brief 同步借用的网格通道和三角索引，数量为元素数，不转移数组所有权。
 */
struct FbxMeshView {
    const char *name;
    int vertex_count;
    const double *positions_xyz; ///< vertex_count × 3 个分量，调用期间借用。
    const float *normals_xyz;    ///< 可选 vertex_count × 3 个法线分量，nullptr 表示未提供。
    const float *tangents_xyzw;  ///< 可选 vertex_count × 4 个切线分量。
    const float *uvs;            ///< 按层连续的 vertex_count × 2 个 UV 分量，已按目标约定翻转 V。
    int uv_count;                ///< 连续 UV 层数。
    const std::uint32_t *const *colors; ///< 每层借用 vertex_count 个低字节在前的四通道颜色。
    int color_count;                    ///< 顶点色层数。
    int triangle_count;
    const std::uint32_t *triangle_indices; ///< triangle_count × 3 个顶点索引。
    int material_local;                    ///< 当前 LOD 的材质索引；-1 表示无材质。
};
/**
 * @brief 当前 LOD 的 mesh / bone 绑定、逐权重顶点与 cluster 映射。
 */
struct FbxSkinView {
    int mesh_local;
    int bone_count;
    const int *bones_local;             ///< 当前 LOD 的骨索引，每个 bind transform 对应一个。
    const double *bind_translation_xyz; ///< bone_count × 3 个绑定平移分量。
    const double *bind_rotation_xyzw;   ///< bone_count × 4 个绑定旋转分量。
    int weight_count;
    const int *vertices;
    const int *clusters;   ///< 每项权重索引 bones_local/bind 数组，不能使用场景全局骨索引。
    const double *weights; ///< weight_count 个权重，vertices/clusters 以相同次序对齐。
};
/**
 * @brief 动画键值采用 xyzw 旋转或 xyz 平移。
 */
enum class FbxChannel {
    rotation_xyzw,
    translation_xyz
};
/**
 * @brief 当前 LOD 一根骨骼的秒时刻数组和通道值，count 为键数量。
 */
struct FbxKeysView {
    int bone_local;
    FbxChannel channel;
    int count;
    const double *seconds;
    const double *values; ///< 每键 4 个旋转分量或 3 个平移分量，由 channel 决定。
};
/**
 * @brief 动画 stack 的名称、秒区间与每秒帧数。
 */
struct FbxAnimationView {
    const char *name;
    double start_seconds, end_seconds, frames_per_second;
};
/**
 * @brief 桥接支持的文本、布尔、数值或三维向量属性。
 */
enum class FbxPropertyType {
    text,
    boolean,
    number,
    vector3
};
/**
 * @brief 一个用户属性的借用名称及按 type 解释的值。
 */
struct FbxPropertyView {
    const char *name;
    FbxPropertyType type;
    const char *text;
    double numbers[3];
};
/**
 * @brief 用户属性目标为当前 LOD 或骨骼。
 */
enum class FbxObjectKind {
    lod,
    bone
};
/**
 * @brief 相对当前 begin_lod 分组的对象引用，不能使用场景全局索引。
 */
struct FbxObjectRef {
    FbxObjectKind kind;
    int local_index;
};
/**
 * @brief 文件写出时的借用进度回调和不透明 context，须覆盖同步 write 调用。
 */
struct FbxWriteControl {
    void *context;
    /// @brief SDK 进度边界回调，百分比范围为 [0,100]；返回 0 请求取消。
    int (*progress)(void *, double, const char *) noexcept;
};
extern "C" {
/**
 * @brief 创建并接管 SDK 场景；失败返回 nullptr，非空 diagnostic 接收原因。
 */
QCODEX_FBX_API qcodex_fbx_scene *qcodex_fbx_create(const FbxSceneOptions *, FbxDiagnostic *) noexcept;
/**
 * @brief 在所有者线程销毁场景及 SDK 资源，释放整个场景寿命持有的 SDK 串行锁。
 */
QCODEX_FBX_API void qcodex_fbx_destroy(qcodex_fbx_scene *) noexcept;
/// @brief 借用错误详情，有效至下次操作或场景销毁。
QCODEX_FBX_API const char *qcodex_fbx_error(const qcodex_fbx_scene *) noexcept;
/**
 * @brief 查询最近保存的桥接错误码，不消除已发生的场景失败。
 */
QCODEX_FBX_API FbxError qcodex_fbx_error_code(const qcodex_fbx_scene *) noexcept;
/**
 * @brief 开始一个 LOD 并重置后续局部索引基点；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_begin_lod(qcodex_fbx_scene *, const char *, unsigned, int) noexcept;
/**
 * @brief 追加当前 LOD 的材质及可选图像文件引用；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_material(qcodex_fbx_scene *, const char *, const char *) noexcept;
/**
 * @brief 给当前 LOD 或骨骼写用户属性；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_property(qcodex_fbx_scene *, FbxObjectRef, const FbxPropertyView *) noexcept;
/**
 * @brief 同步消费骨骼描述并追加到当前 LOD；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_bone(qcodex_fbx_scene *, const FbxBoneView *) noexcept;
/**
 * @brief 同步复制借用网格通道到 SDK 对象；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_mesh(qcodex_fbx_scene *, const FbxMeshView *) noexcept;
/**
 * @brief 按明确骨骼映射写 skin 和 bind pose；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_skin(qcodex_fbx_scene *, const FbxSkinView *) noexcept;
/**
 * @brief 写出当前场景并在 SDK 进度边界响应取消；返回 1 成功，0 失败，不承担应用原子发布。
 */
QCODEX_FBX_API int qcodex_fbx_write(qcodex_fbx_scene *, const char *, const FbxWriteControl *) noexcept;
/**
 * @brief 创建动画 stack / layer 并设置明确秒区间；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_anim_stack(qcodex_fbx_scene *, const FbxAnimationView *) noexcept;
/**
 * @brief 同步消费指定局部骨骼通道的键数组；返回 1 成功，0 失败。
 */
QCODEX_FBX_API int qcodex_fbx_anim_keys(qcodex_fbx_scene *, const FbxKeysView *) noexcept;
}

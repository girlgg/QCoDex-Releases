#pragma once
#include <qcodex/preview/factory.hpp>
#include <qcodex/preview/origin.hpp>
#include <qcodex/sequence/scene.hpp>
#include <qcodex/asset/source.hpp>
#include <memory>
#include <qcodex/diagnostics/failure.hpp>
#include <variant>

namespace qcodex::preview {
    /** @brief 组装关系或模型部件的实际读取阶段，保留可本地化的说明。 */
    struct AssemblyProgress {
        std::string phase;
        localization::Text message;
        std::uint64_t completed = 0;
        std::optional<std::uint64_t> total;
    };
    /// @brief 原生读取阶段与单次资源流分别保留各自单位和总量。
    using ReadProgress = std::variant<asset::StreamProgress, asset::GeometryReadProgress, AssemblyProgress>;
    using ReadProgressSink = std::function<void(const ReadProgress &)>;
    /**
     * @brief 按值捕获来源和工厂参数的预览请求，材质检查由请求显式指定。
     */
    struct Request {
        Origin origin;
        std::string previewer_id;
        Configuration configuration;
        /**
         * @brief 记录查看窗口的最大字节数。
         */
        std::uint32_t window_bytes = 64 * 1024;
        /**
         * @brief 图像准备的最大边长，单位像素。
         */
        std::uint32_t max_edge = 4096;
        bool inspect_materials = false;
        /// @brief 按请求冻结的完整模型依赖选择；重读、缓存及文档保存均保留来源身份。
        std::vector<asset::AssetRef> dependency_selections;
        /// @brief 显式打开只读原始资产会话，结构字段或已核验字节任一可用即可查看。
        bool original_asset = false;
    };
    /**
     * @brief 保留实际来源所有者的强类型共享预览输入。
     */
    using Source = std::variant<std::shared_ptr<const asset::SourceModel>,
        std::shared_ptr<const asset::SourceScene>,
        std::shared_ptr<const asset::SourceImage>,
        std::shared_ptr<const asset::SourceMaterial>,
        std::shared_ptr<const asset::SourceAnimation>,
        std::shared_ptr<const asset::SourceAudio>,
        std::shared_ptr<const asset::SourceRecord>,
        std::shared_ptr<const composition::ModelDocument>,
        std::shared_ptr<const sequence::Scene>,
        std::shared_ptr<const asset::SourceGeometryPreview>>;
    /**
     * @brief 发布的不可变预览快照，携带会话 ID、读取代次、请求和实际来源所有权。
     */
    struct Snapshot {
        std::uint64_t session_id = 0, read_generation = 0;
        Request request;
        PreviewContract view_contract;
        std::string view_id, display_name;
        Source source;
        /// @brief 记录展示在读取 worker 上准备；其他媒体共享其输入存储。
        std::string display_text, record_hex, record_metadata;
    };
    /**
     * @brief 预览加载、可用、失败、过期和关闭等实际状态，部分可用单独表达。
     */
    enum class Status {
        loading,
        ready,
        failed,
        cancelled,
        stale,
        closed,
        partial,
        unavailable
    };
    Status snapshot_status(const Snapshot &);
    /**
     * @brief 带请求代次的预览通知，按种类携带进度、快照或状态诊断。
     */
    struct Event {
        enum class Kind {
            running,
            progress,
            snapshot,
            status
        };
        Kind kind = Kind::status;
        std::uint64_t generation = 0;
        Status status = Status::loading;
        std::optional<ReadProgress> progress;
        std::shared_ptr<const Snapshot> snapshot;
        std::optional<diagnostics::Failure> error;
    };
}

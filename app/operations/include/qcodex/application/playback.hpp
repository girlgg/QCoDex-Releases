#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/serialization/json.hpp>
#include <filesystem>
#include <functional>
namespace qcodex::application {
    /**
     * @brief 动画采样请求；frames 为帧坐标，times 为秒坐标，speed 为播放倍率。
     */
    struct PlaybackRequest {
        std::vector<float> frames, times;
        std::optional<float> jump;
        float speed = 1;
        bool looping = false;
        asset::AnimPlaybackMode mode = asset::AnimPlaybackMode::lerp_to_target;
        std::string skeleton;
    };

    namespace playback_reports {
        /// @brief 播放绑定或参考姿态的诊断，message 为英文呈现值。
        struct Diagnostic {
            std::string code, message;
        };
        /// @brief 原始事件参数的数值；整数不因浮点转换而丢失精度。
        using ParameterValue = std::variant<std::uint64_t, double>;
        /// @brief 保留 name_ref 类别及其原始数值。
        struct NameParameter {
            ParameterValue name_ref;
        };
        /// @brief 保留 float 类别及其原始数值。
        struct FloatParameter {
            ParameterValue value;
        };
        /// @brief 保留 bool 类别的原始存储值，不推断为 C++ bool。
        struct BoolParameter {
            ParameterValue value;
        };
        /// @brief 未解释的 raw 类别数值。
        struct RawParameter {
            ParameterValue raw;
        };
        using Parameter = std::variant<NameParameter, FloatParameter, BoolParameter, RawParameter>;
        /// @brief 采样窗口内的原生事件；bundle 的 null 与空参数束分别保留。
        struct Event {
            std::variant<std::uint32_t, std::string> identifier;
            double frame = 0, seconds = 0;
            std::string classification;
            std::optional<std::vector<Parameter>> bundle;
        };
        /// @brief 世界姿态的包围盒、中心及半径，沿用来源坐标单位和 float 计算结果。
        struct Bounds {
            std::array<double, 3> min{}, max{}, center{};
            double radius = 0;
        };
        /// @brief 骨骼稳定标识与采样变换；名称和父节点可为空。
        struct BonePose {
            std::string bone;
            std::optional<std::string> name;
            std::optional<std::uint32_t> parent;
            std::array<double, 3> translation{};
            std::array<double, 4> rotation{};
        };
        /// @brief 采样帧与秒坐标；无骨架时不声明根位置和包围信息，完整文件另存局部 / 世界姿态。
        struct Frame {
            double frame = 0, seconds = 0;
            std::vector<Event> events;
            std::optional<std::vector<std::array<double, 3>>> root_positions;
            std::optional<Bounds> bounds;
            std::optional<std::vector<BonePose>> locals, worlds;
        };
        /// @brief 实际读取的动画或骨架身份及完整来源代次。
        struct Source {
            std::string asset_id, source_id;
            std::uint64_t source_generation = 0;
            std::string input_sha256, reader_revision, provider, game, build;
        };
        /// @brief 动画来源必有，未绑定骨架时不写入 skeleton 来源成员。
        struct Sources {
            Source animation;
            std::optional<Source> skeleton;
        };
        /// @brief 实际骨架绑定计数与未绑定曲线诊断。
        struct Skeleton {
            std::string asset;
            std::size_t bones = 0;
            std::uint32_t root_count = 0;
            std::size_t identifier_hits = 0, unbound_curves = 0;
            std::vector<Diagnostic> misses;
            std::optional<Diagnostic> reference_pose_only;
        };
    }
    /// @brief 播放采样摘要；仅在采样、来源核验和请求的文件发布成功后交给调用方。
    struct PlaybackReport {
        std::string schema = "qcodex.animation-playback/1", status = "ok", kind = "animation";
        std::string asset;
        std::optional<std::string> name;
        std::string logical_key;
        std::uint32_t numframes = 0;
        double framerate = 0, duration_secs = 0;
        std::string mode;
        bool loop = false;
        double speed = 1;
        bool bound = false;
        std::optional<playback_reports::Skeleton> skeleton;
        std::vector<playback_reports::Frame> frames;
        std::optional<std::string> output;
        playback_reports::Sources sources;
    };

    /**
     * @brief 从已读取的动画及可选骨架采样，按需发布完整姿态文件。
     * @param[out] operation_output 仅返回 true 时替换为本次摘要。
     * @param[out] operation_failure 返回 false 时描述失败，已发布文件不由摘要所有权管理。
     */
    bool sample_playback(const asset::SourceAnimation &,
        const std::optional<asset::SourceSkeleton> &,
        const PlaybackRequest &,
        const std::filesystem::path &,
        PlaybackReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        const std::function<bool(diagnostics::Failure &)> &before_publish = {});
    /// @brief 独立读取目录动画与请求的骨架，发布前复核目录引用和来源 lease。
    bool sample_asset_playback(const catalog::Service &,
        const source::SourceContext &,
        std::string_view asset,
        const PlaybackRequest &,
        const std::filesystem::path &,
        PlaybackReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application

template<> struct glz::meta<qcodex::application::playback_reports::FloatParameter> {
    using T = qcodex::application::playback_reports::FloatParameter;
    static constexpr auto value = glz::object("float", &T::value);
};
template<> struct glz::meta<qcodex::application::playback_reports::BoolParameter> {
    using T = qcodex::application::playback_reports::BoolParameter;
    static constexpr auto value = glz::object("bool", &T::value);
};
template<> struct glz::meta<qcodex::application::playback_reports::Event> {
    using T = qcodex::application::playback_reports::Event;
    static constexpr auto value = glz::object("identifier",
        &T::identifier,
        "frame",
        &T::frame,
        "seconds",
        &T::seconds,
        "class",
        &T::classification,
        "bundle",
        &T::bundle);
};
template<> struct glz::meta<qcodex::application::playback_reports::Frame> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};
template<> struct glz::meta<qcodex::application::playback_reports::Sources> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return key == "skeleton" && !value;
        } else {
            return false;
        }
    }
};

#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
#include <glaze/json/generic.hpp>

namespace qcodex::composition {
    /**
     * @brief 离线序列的一项明确参数和值。
     */
    struct VmParameter {
        std::string key;
        /// @brief 调用方提供的 JSON 参数值，保留有符号 / 无符号 64 位整数，不推测 VM 消费语义。
        glz::generic_sorted_u64 value;
    };
    /**
     * @brief 离线求值使用的资源、动画、骨架及帧坐标集合。
     */
    struct VmRequest {
        std::string resource_id;
        std::vector<std::string> animations;
        std::optional<std::string> skeleton;
        std::vector<VmParameter> parameters;
        std::vector<float> frames;
    };
    /**
     * @brief 一帧的绑定 / 活动曲线数量和已识别事件。
     */
    struct VmFrame {
        float frame = 0;
        std::uint32_t bound_bones = 0, active_curves = 0;
        std::vector<std::string> events;
    };
    /**
     * @brief 离线动画层的身份、权重、模式及逐帧结果。
     */
    struct VmLayer {
        std::uint32_t index = 0;
        std::string animation;
        float weight = 1;
        std::string mode;
        std::vector<VmFrame> frames;
    };
    /**
     * @brief 离线求值结果，明确保留 unsupported 和真实诊断。
     */
    struct VmSequence {
        std::uint32_t schema_version = 1;
        VmRequest request;
        std::vector<VmLayer> layers;
        std::vector<localization::Text> unsupported;
        std::vector<asset::DataDiagnostic> diagnostics;
        std::vector<asset::SourceReceipt> sources;
        bool verify(diagnostics::Failure &operation_failure) const {
            for (const auto &source : sources) {
                if (source.lease) {
                    if (!source.lease->verify(operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 格式提供方支持的离线序列求值合同，不依赖游戏进程。
     * @note 提供方已有证据支持的离线报告；用户时间线使用独立求值服务，两者均不承诺原生实体状态转换。
     */
    class IOfflineSequence {
    public:
        virtual ~IOfflineSequence() = default;
        virtual source::FormatIdentity identity() const = 0;
        virtual bool evaluate(const source::SourceContext &,
            const VmRequest &,
            VmSequence &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
    };
}

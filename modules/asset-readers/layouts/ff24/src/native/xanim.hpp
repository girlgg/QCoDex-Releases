#pragma once
#include "serialization/content.hpp"
#include "streams.hpp"
#include <qcodex/asset/animation.hpp>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 模型 +e0 的 primary scalar 声明与原始字数组，不与 +b0 的 secondary 权重域合并。 */
    struct ModelScalarChannels {
        bool present = false, identifiers_present = false, values_present = false, matrix_present = false;
        Bytes header, identifier_bytes, value_bytes, matrix_bytes;
        std::uint16_t columns = 0;
        std::vector<std::uint32_t> identifiers;
        std::vector<std::uint32_t> value_words, matrix_words;
    };
    /** @brief 读取原 40B 描述符及其声明数组；保留未解释字段，不声称完成对应顶点变形。 */
    bool read_model_scalar_channels(const serialization::Memory &,
        std::size_t model_header,
        ModelScalarChannels &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 从同一已冻结原生记录读取 XAnim 曲线、通知及根运动，并按完整资源键读取流。
     * @note 缺流和未核验分支保存在动画诊断；不生成占位曲线。读取失败不发布输出。
     */
    bool animation(const serialization::Memory &,
        std::size_t header,
        const StreamReader &,
        asset::AnimationData &,
        diagnostics::Failure &,
        std::stop_token);
}

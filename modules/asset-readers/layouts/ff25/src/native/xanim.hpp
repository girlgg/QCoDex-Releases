#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include "images.hpp"
#include <qcodex/asset/animation.hpp>
namespace qcodex::asset_readers::ff25::native {
    namespace xanim {
        /** @brief 以旋转、平移分组和声明总骨数核验 144B 根的标量布局。
         * @param[out] shift 成功时为紧凑布局的 0 或扩展布局的 4，描述符仍从 +0x48 开始。
         * @return 只有唯一布局或两布局已解释字段完全相同时成功。
         */
        bool header_layout(fastfile::ByteSpan, std::size_t &shift, diagnostics::Failure &);
    }
    bool read_animation(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::uint64_t,
        const StreamReader &,
        asset::AnimationData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}

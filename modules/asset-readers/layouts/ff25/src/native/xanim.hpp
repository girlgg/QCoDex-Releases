#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include "images.hpp"
#include "xanim_layout.hpp"
#include <qcodex/asset/animation.hpp>
namespace qcodex::asset_readers::ff25::native {
    namespace xanim {
        /** @brief 按旋转和平移分组核对总骨数，选出有效的根标量布局。
         * @param[out] variant 成功时为紧凑或扩展声明的下标。
         */
        bool header_layout(const AnimationLayout &, fastfile::ByteSpan, std::size_t &variant, diagnostics::Failure &);
    }
    bool read_animation(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::uint64_t,
        const StreamReader &,
        asset::AnimationData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}

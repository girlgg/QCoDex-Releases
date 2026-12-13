#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "streams.hpp"
#include <qcodex/asset/audio.hpp>
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <functional>
namespace qcodex::asset_readers::ff25 {
    struct SoundLayout;
}
namespace qcodex::asset_readers::ff25::native {
    namespace fastfile {
        class PackageGraph;
        namespace zone {
            struct View;
        }
    }

    using AudioStreamReader =
        std::function<bool(std::uint64_t, std::size_t, std::size_t, bool, StreamData &, diagnostics::Failure &)>;

    /// @brief 借用 PackageGraph 中已绑定的根与内联范围，生命周期受该图限制。
    struct AudioInput {
        std::span<const std::uint8_t> root, inline_bytes;
        std::string inline_source;
        const SoundLayout *layout = nullptr;
        std::uint32_t source_changelist = 0;
    };

    /// @brief 读取 sndasset 根及原生 loader 绑定的内联范围。
    bool audio_input(const fastfile::PackageGraph &, fastfile::zone::View, AudioInput &, diagnostics::Failure &);

    /// @brief 解码冻结根及其已绑定的内联字节。短内联前缀仍使用完整 XSUB 音流。
    bool read_audio(const AudioInput &,
        const AudioStreamReader &,
        asset::AudioData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::native

#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "streams.hpp"
#include <qcodex/asset/audio.hpp>
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <functional>
namespace qcodex::asset_readers::ff25::native {
    namespace fastfile {
        class PackageGraph;
        namespace zone {
            struct View;
        }
    }

    namespace sndasset {
        inline constexpr std::size_t root_size = 64, inline_slot = 0x10, inline_size = 0x18, pcm_prefix_size = 0x1c,
                                     seek_size = 0x20, coded_size = 0x24, frame_count = 0x28, source_flags = 0x30,
                                     codec_flags = 0x31, sample_rate = 0x32, channels = 0x3e;

        // 原生 reader 按 flags & 0x18 解释 +08..+17；保留两个槽各自完整位模式。
        inline constexpr iw_fastfile::SourceWord fields[] = {
            {"registered_asset_key", 0, 8, "u64 LE", true},
            {"external_key_or_dataref_owner", 8, 8, "u64 LE", true},
            {"inline_token_or_resident_key", inline_slot, 8, "u64 LE", true},
            {"inline_coded_bytes", inline_size, 4, "u32 LE"},
            {"cached_pcm_bytes", pcm_prefix_size, 4, "u32 LE"},
            {"seek_table_bytes", seek_size, 4, "u32 LE"},
            {"coded_audio_bytes", coded_size, 4, "u32 LE"},
            {"sample_frames", frame_count, 4, "u32 LE"},
            {"source_flags", source_flags, 1, "u8", true},
            {"codec_and_flags", codec_flags, 1, "u8", true},
            {"sample_rate_hz", sample_rate, 2, "u16 LE"},
            {"channel_count", channels, 1, "u8"},
        };
    }

    using AudioStreamReader =
        std::function<bool(std::uint64_t, std::size_t, std::size_t, bool, StreamData &, diagnostics::Failure &)>;

    /// @brief 借用 PackageGraph 中已绑定的根与内联范围，生命周期受该图限制。
    struct AudioInput {
        std::span<const std::uint8_t> root, inline_bytes;
        std::string inline_source;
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

#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/audio/pcm.hpp>
#include <cmath>
#include <algorithm>
#include <variant>

namespace qcodex::asset {
    /** @brief 预听选项，locale 使用提供方保存的原始编号，variation 使用所选库内的零基序号。 */
    struct AudioReadOptions {
        std::optional<std::uint32_t> locale;
        std::uint32_t variation = 0;
    };

    /**
     * @brief 已解码音频与流摘要、包 / 裁剪信息；PCM 保留提供方通道顺序。
     */
    struct AudioDecoded {
        std::string logical_key, stream_source, stream_sha256;
        audio::Pcm16 audio;
        std::uint32_t packet_count = 0, decoded_samples = 0, end_trim_samples = 0;
        float end_trim_ratio = 0;
        double duration_secs = 0;
        std::vector<DataDiagnostic> diagnostics;
    };
    /**
     * @brief 音频不可用的实际诊断及可选原始头部说明。
     */
    struct AudioUnavailable {
        std::string code;
        localization::Text message;
        std::optional<std::string> header_hex;
    };
    using AudioData = std::variant<AudioDecoded, AudioUnavailable>;
    inline bool validate_audio(const AudioData &value, diagnostics::Failure &operation_failure) {
        return std::visit([&operation_failure](const auto &data) -> bool {
            using T = std::decay_t<decltype(data)>;
            if constexpr (std::is_same_v<T, AudioUnavailable>) {
                if (data.code.empty() || data.message.empty()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.audio.unavailable_audio_lacks_a_structured_reason")};
                    return false;
                }
            } else if (!data.audio.sample_rate || !data.audio.channels || data.audio.channels > 8 ||
                !std::isfinite(data.end_trim_ratio) || data.end_trim_ratio < 0 || data.end_trim_ratio > 1 ||
                (!data.audio.samples.empty() &&
                    (data.audio.samples.size() % data.audio.channels ||
                        data.audio.samples.size() / data.audio.channels >
                            (std::max)(data.end_trim_samples, data.decoded_samples)))) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.audio.audio_pcm_channel_count_or_duration_exceeds_the_contract")};
                return false;
            }
            return true;
        }, value);
    }
} // namespace qcodex::asset

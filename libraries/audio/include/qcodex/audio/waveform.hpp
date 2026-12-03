#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <algorithm>
#include <qcodex/audio/pcm.hpp>
#include <array>
#include <memory>
#include <stop_token>

namespace qcodex::audio {
    /**
     * @brief 持有共享 PCM 及多级 min/max 峰值索引，用于按可见列数采样波形。
     */
    class Envelope final {
    public:
        Envelope() = default;
        using Columns = std::vector<std::array<float, 2>>;

        /**
         * @brief 构建峰值索引；取消或失败不发布不完整索引。
         */
        static bool open(std::shared_ptr<const Pcm16>,
            Envelope &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);

        /**
         * @brief 按秒坐标 start/end 和列数返回归一化峰值；channel 为 -1 时汇合所有通道。
         */
        Columns columns(int channel, double start, double end, std::size_t column_count) const;

        std::size_t frames() const {
            return frame_count;
        }

        /// @note 索引拥有峰值层级；共享 PCM 的既有内存计账独立保留。
        std::uint32_t channels() const {
            return this->audio->channels;
        }

        std::uint32_t sample_rate() const {
            return this->audio->sample_rate;
        }

    private:
        explicit Envelope(std::shared_ptr<const Pcm16>);

        bool initialize(diagnostics::Failure &operation_failure, std::stop_token);

        struct Peak {
            std::int16_t minimum = INT16_MAX, maximum = INT16_MIN;

            void sample(std::int16_t v) {
                minimum = (std::min)(minimum, v);
                maximum = (std::max)(maximum, v);
            }

            void merge(Peak p) {
                minimum = (std::min)(minimum, p.minimum);
                maximum = (std::max)(maximum, p.maximum);
            }
        };

        Peak peak(std::size_t channel, std::size_t first, std::size_t last) const;

        std::shared_ptr<const Pcm16> audio;
        std::size_t frame_count = 0;
        std::vector<std::vector<std::vector<Peak>>> levels;
    };
} // namespace qcodex::audio

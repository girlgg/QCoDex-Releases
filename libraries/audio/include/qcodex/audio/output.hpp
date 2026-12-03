#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/audio/pcm.hpp>
#include <optional>
#include <atomic>
#include <memory>

namespace qcodex::audio {
    /**
     * @brief 播放区间，start 包含、end 不包含，单位为 PCM 帧。
     */
    struct PlaybackRange {
        std::size_t start = 0, end = 0;
    };

    /**
     * @brief 播放线程发布的原子游标；frame 为源帧位置，emitted 为已发出帧计数。
     */
    struct Cursor {
        std::atomic<std::size_t> frame{0};
        std::atomic<std::uint64_t> emitted{0};
        std::atomic<bool> ended{false};
    };

    /**
     * @brief WASAPI 输出所有者，保持播放 PCM 与游标的共享所有权。
     */
    class Output final {
    public:
        static bool open(std::unique_ptr<Output> &operation_output, diagnostics::Failure &operation_failure);

        ~Output();

        Output(const Output &) = delete;

        Output &operator=(const Output &) = delete;

        bool play(std::shared_ptr<const Pcm16>,
            std::size_t start,
            PlaybackRange,
            std::shared_ptr<Cursor>,
            diagnostics::Failure &operation_failure,
            std::shared_ptr<Cursor> resume = {});

        /**
         * @brief 暂停设备输出，保留当前可恢复播放状态。
         */
        void pause();

        /**
         * @brief 停止当前播放并清理活动播放状态。
         */
        void stop();

        void set_loop(bool);
        /// @brief 调整随后提交到设备的线性增益，范围为 [0, 1]。
        void set_gain(float);

        bool alive() const;

        /**
         * @brief 取走输出线程尚未消费的设备错误，没有错误时返回空值。
         */
        std::optional<diagnostics::Failure> poll_error();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;

        explicit Output(std::unique_ptr<Impl>);
    };
} // namespace qcodex::audio

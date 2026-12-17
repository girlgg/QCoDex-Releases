#pragma once
#include "image_capture.hpp"
#include "gpu_capture.hpp"
#include <functional>
#include <vector>

struct SDL_Window;

namespace qcodex::desktop {
    /** @brief 由 SDL 窗口借用的原生 Vulkan 呈现；SDL 窗口须存活至本对象销毁。 */
    class WindowPresentation final {
    public:
        /** @brief 一次帧使用的完成事实；令牌可在窗口改挂后继续观察。 */
        class FrameCompletion {
        public:
            /// @brief 只在本批命令被队列接受后通知视图。由桌面线程在录制期间登记。
            void on_submit(std::function<void()> action) const {
                pending.push_back(std::move(action));
            }
            bool retired() const {
                return finished;
            }
            bool presented() const {
                return accepted;
            }

        private:
            mutable std::vector<std::function<void()>> pending;
            void submitted() {
                for (const auto &action : pending) {
                    action();
                }
                pending.clear();
            }
            bool finished = false;
            bool accepted = false;
            friend class WindowPresentation;
            friend class OffscreenCanvas;
        };

        /** @brief 一个窗口显式捕获请求；完成令牌保证只在对应提交退休后读取。 */
        struct Capture {
            ImageCapture image;
            std::shared_ptr<const FrameCompletion> completion;
            diagnostics::Failure failure;
            bool presented = false;
        };

        /** @brief 同步录制视图命令；捕获的资源保持至窗口提交退休。 */
        using Prepare = std::function<void(VkCommandBuffer, std::uint32_t, std::shared_ptr<const FrameCompletion>)>;

        /** @brief 按其阶段录制视图输出和最终窗口内容。回调由桌面线程同步调用。 */
        struct Draw {
            Prepare prepare;
            std::function<void(VkCommandBuffer)> composite;
            std::shared_ptr<Capture> capture;
            std::shared_ptr<GpuCapture> gpu_capture;
        };

        /// @brief 同一桌面共享的阻塞诊断，监测线程只读取调用现场副本。
        class Monitor;
        static std::shared_ptr<Monitor> start_monitor();
        static std::unique_ptr<WindowPresentation> open(
            std::shared_ptr<vulkan::Context>, SDL_Window &, Monitor &, diagnostics::Failure &);
        ~WindowPresentation();
        WindowPresentation(const WindowPresentation &) = delete;
        WindowPresentation &operator=(const WindowPresentation &) = delete;
        VkSurfaceFormatKHR surface_format() const;
        std::uint32_t image_count() const;
        std::uint32_t next_frame_slot() const;
        /** @brief 非阻塞观察提交和呈现，回收不再引用的旧交换链。 */
        bool collect_frames(diagnostics::Failure &);
        /// @brief 关闭时所有已排队的提交和呈现 fence 是否已完成。
        bool drained() const;
        /// @brief 本窗口已成功建立的交换链代次及当前尚待回收的旧链数。
        std::uint64_t generation() const;
        std::size_t retired_count() const;

        /**
         * @brief 绘制一次可见窗口；minimize、交换链更新或有限的在途帧可跳过本轮。
         * @param[out] presented 当且仅当本轮提交的图像被窗口系统接受时为 true。
         */
        bool present(const Draw &, bool &presented, diagnostics::Failure &);

    private:
        struct State;
        explicit WindowPresentation(std::unique_ptr<State>);
        std::unique_ptr<State> state;
    };
}

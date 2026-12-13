#pragma once
#include "window_presentation.hpp"

struct ImTextureData;

namespace qcodex::desktop {
    /** @brief SDL3 进程窗口、ImGui 工作台上下文与同设备多窗呈现。仅桌面线程使用。 */
    class NativeDesktop final {
    public:
        struct Options {
            /// @brief 逻辑尺寸；可见窗口传入双零使用当前显示器的默认尺寸。
            int width = 0;
            int height = 0;
            bool dark = true;
            bool offscreen = false;
            float pixel_ratio = 1.0F;
        };

        static std::unique_ptr<NativeDesktop> open(std::shared_ptr<vulkan::Context>, Options, diagnostics::Failure &);
        ~NativeDesktop();
        NativeDesktop(const NativeDesktop &) = delete;
        NativeDesktop &operator=(const NativeDesktop &) = delete;

        /** @brief 处理 SDL 事件；原生浮窗关闭由 ImGui 与工作台处理。 */
        void process_events(bool &close_requested, const std::function<bool(std::uint32_t)> &close_floating);
        /** @brief 开始本轮窗口和面板布局。 */
        void begin_frame(bool dark);
        /** @brief 合成主窗与副窗。调用前完成面板绘制。 */
        bool present(diagnostics::Failure &);
        /** @brief 为指定窗口添加本帧 3D 录制；资源随该窗口提交保持。 */
        void record_before_ui(std::uint32_t viewport, WindowPresentation::Prepare);
        /** @brief 由下次窗口提交使用的槽；原生浮窗尚未创建时返回空。 */
        std::optional<std::uint32_t> next_frame_slot(std::uint32_t viewport) const;
        /** @brief 捕获指定宿主下一次实际合成的窗口；请求由桌面线程观察。 */
        std::shared_ptr<WindowPresentation::Capture> capture_window(std::uint32_t viewport);
        void cancel_capture(const std::shared_ptr<WindowPresentation::Capture> &);
        void capture_gpu_frame(std::uint32_t viewport, std::shared_ptr<GpuCapture>);
        void cancel_gpu_capture();
        /** @brief 主窗已呈现帧；在离屏会话中返回已退休的合成批次。 */
        std::uint64_t main_frames() const;
        /** @brief 按窗返回已被窗口系统接受的呈现次数，离屏主窗返回已退休次数。 */
        std::uint64_t viewport_frames(std::uint32_t viewport) const;
        std::uint32_t main_viewport() const;
        /** @brief 可见浮窗中至少完成过一次 WSI present 的窗口数量。 */
        std::size_t presented_floating_windows() const;
        /// @brief 实际启用的呈现同步方式和当前桌面待回收资源计数，离屏均为零。
        struct PresentationStatus {
            bool present_fences = false;
            std::uint64_t main_generation = 0;
            std::size_t retired_chains = 0;
            std::size_t closing_windows = 0;
        };
        PresentationStatus presentation_status() const;
        bool resize(int width, int height, diagnostics::Failure &);
        /** @brief 设置主窗标题栏可拖区域，坐标相对主窗客户区，单位为 SDL 窗口坐标。 */
        void set_title_bar_drag_region(int left, int right, int height);
        /// @brief 为独立工具窗口设置客户区左上方的可拖标题栏，宽高使用 SDL 窗口坐标。
        void set_tool_title_bar(std::uint32_t viewport, int width, int height);
        /// @brief 在已建立原生窗口后将指定宿主带到前台。
        void raise_window(std::uint32_t viewport);
        /// @brief 借用从程序图标资源加载的纹理，首次使用时创建；寿命覆盖桌面会话。
        ImTextureData *application_icon();
        void minimize_main_window();
        void toggle_main_window_maximized();
        bool main_window_maximized() const;
        void raise_main_window();
        /** @brief 读取已保存或主动调整过的普通窗口逻辑尺寸；双零沿用自适应默认尺寸。 */
        void preferred_main_window_size(int &width, int &height) const;

    private:
        struct State;
        explicit NativeDesktop(std::unique_ptr<State>);
        std::unique_ptr<State> state;
    };
}

#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <qcodex/render/rendered_frame.hpp>
#include <qcodex/vulkan/command_batch.hpp>
namespace qcodex::render {
    class Renderer;
    /**
     * @brief 显式帧捕获的 GPU 录制与读回所有者，保留 Renderer 至读回结束。
     * @note 仅用于显式输出；保留 Renderer 与 staging 至承载本次复制的确切批次完成，拒绝已重启或无关批次。
     */
    class FrameReadback final {
    public:
        static bool open(std::shared_ptr<Renderer>,
            std::uint32_t slot,
            std::int64_t frame_number,
            double time_seconds,
            std::uint64_t maximum_bytes,
            std::unique_ptr<FrameReadback> &operation_output,
            diagnostics::Failure &operation_failure);
        ~FrameReadback();
        bool record(vulkan::CommandBatch &, diagnostics::Failure &operation_failure);
        bool read(const vulkan::CommandBatch &,
            RenderedFrame &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});

    private:
        FrameReadback();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 指定资源键及原生描述的显式捕获选择。
     */
    struct OutputResource {
        std::string resource, label;
        bool scene_sample_depth = false;
        std::variant<VkDeviceSize, vulkan::ImageDescription> description;
    };
    /**
     * @brief 一个捕获资源的布局、实际字节与错误；row_bytes/row_pitch/staging_bytes 单位为字节。
     */
    struct OutputBytes {
        OutputResource source;
        std::uint64_t staging_bytes = 0, row_bytes = 0, row_pitch = 0, usage = 0;
        std::uint32_t bytes_per_texel = 0;
        std::vector<std::byte> bytes;
        localization::Text error;
    };
    bool output_capture_peak(std::span<const OutputResource>,
        std::uint64_t max_bytes,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure);
    /**
     * @brief 显式资源捕获的 staging 与读回所有者；调用方在真实 GPU 完成后读取。
     * @note 显式离屏所有者须在其命令批次之前构造，场景录制后只记录一次，等待该批次实际 fence 后读一次；本对象拥有 staging，不自行提交、等待、虚构生产者或转换值。
     */
    class OutputReadback final {
    public:
        static bool open(std::shared_ptr<vulkan::Context>,
            PassRenderer &,
            std::vector<OutputResource>,
            std::uint64_t max_bytes,
            std::unique_ptr<OutputReadback> &operation_output,
            diagnostics::Failure &operation_failure);
        ~OutputReadback();
        bool record(VkCommandBuffer, diagnostics::Failure &operation_failure);
        bool read(std::vector<OutputBytes> &operation_output, diagnostics::Failure &operation_failure, std::stop_token);

    private:
        OutputReadback();
        bool initialize(std::shared_ptr<vulkan::Context> context,
            PassRenderer &renderer,
            std::vector<OutputResource> sources,
            std::uint64_t maximum,
            diagnostics::Failure &operation_failure);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
} // namespace qcodex::render

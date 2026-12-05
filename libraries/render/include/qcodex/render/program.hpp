#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/shader/artifact.hpp>
#include <qcodex/vulkan/resources.hpp>
#include <stop_token>

namespace qcodex::render {
    class DeviceCache;
    /**
     * @brief 持有一个 Vulkan shader module 及其实际 Context 的不可变所有者。
     */
    class ShaderModule final {
    public:
        static bool open(std::shared_ptr<vulkan::Context>,
            const shader::Artifact &,
            std::shared_ptr<ShaderModule> &operation_output,
            diagnostics::Failure &operation_failure);
        ~ShaderModule();
        ShaderModule(const ShaderModule &) = delete;
        VkShaderModule handle() const {
            return module;
        }

    private:
        ShaderModule();
        bool initialize(std::shared_ptr<vulkan::Context> context,
            const shader::Artifact &artifact,
            diagnostics::Failure &operation_failure);
        std::shared_ptr<vulkan::Context> context;
        VkShaderModule module = VK_NULL_HANDLE;
    };
    /**
     * @brief 反射资源与原生 descriptor 类型、阶段可见性的绑定合同。
     */
    struct ProgramBinding {
        shader::Resource resource;
        VkDescriptorType descriptor = VK_DESCRIPTOR_TYPE_MAX_ENUM;
        VkShaderStageFlags stages = 0;
    };
    bool program_identity(std::span<const shader::SharedArtifact>,
        std::string &operation_output,
        diagnostics::Failure &operation_failure);
    /**
     * @brief 共享 shader module、反射与 pipeline layout 的不可变 program。
     * @note 此入口消费已完成 CPU 产物，record() 不进行 shader 编译。
     */
    class Program final {
    public:
        static bool open(std::shared_ptr<vulkan::Context> context,
            std::vector<shader::SharedArtifact> stages,
            std::shared_ptr<Program> &operation_output,
            diagnostics::Failure &operation_failure,
            DeviceCache *cache = nullptr,
            std::stop_token = {});
        ~Program();
        Program(const Program &) = delete;
        Program &operator=(const Program &) = delete;
        std::shared_ptr<vulkan::Context> context() const;
        VkPipelineLayout layout() const;
        std::span<const VkDescriptorSetLayout> set_layouts() const;
        std::span<const ProgramBinding> bindings() const;
        bool stage(shader::Stage stage,
            VkPipelineShaderStageCreateInfo &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool reflection(shader::Stage stage,
            const shader::Reflection *&operation_output,
            diagnostics::Failure &operation_failure) const;
        std::string_view key() const;
        bool is_compute() const;
        /** @brief 图形程序由单个顶点阶段组成，仅用于无颜色附件的深度绘制。 */
        bool is_vertex_only() const;

    private:
        Program();
        bool initialize(std::shared_ptr<vulkan::Context> context,
            std::vector<shader::SharedArtifact> artifacts,
            DeviceCache *cache,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 执行所有者持有的可变 descriptor pool 存储，不跨文档共享。
     * @note 一次提交 / 帧拥有自己的 bindings；调用方保留绑定的 buffer、image view 和 sampler，GPU 仍可读取时不得更新 descriptor set。
     */
    class DescriptorPoolArena final {
    public:
        DescriptorPoolArena();
        ~DescriptorPoolArena();
        DescriptorPoolArena(const DescriptorPoolArena &) = delete;
        DescriptorPoolArena &operator=(const DescriptorPoolArena &) = delete;

    private:
        friend class Bindings;
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 一个 program 的可变 descriptor 绑定，不能与其他文档混用。
     */
    class Bindings final {
    public:
        static bool open(std::shared_ptr<const Program> program,
            std::unique_ptr<Bindings> &operation_output,
            diagnostics::Failure &operation_failure,
            const Bindings *previous = nullptr,
            std::span<const std::uint32_t> shared_groups = {},
            DescriptorPoolArena *arena = nullptr);
        ~Bindings();
        Bindings(const Bindings &) = delete;
        Bindings &operator=(const Bindings &) = delete;
        bool buffer(std::uint32_t group,
            std::uint32_t binding,
            const vulkan::Buffer &buffer,
            diagnostics::Failure &operation_failure,
            VkDeviceSize offset = 0,
            VkDeviceSize size = VK_WHOLE_SIZE,
            std::uint32_t element = 0);
        bool image(std::uint32_t group,
            std::uint32_t binding,
            VkDescriptorImageInfo image,
            diagnostics::Failure &operation_failure,
            std::uint32_t element = 0);
        bool acceleration_structure(std::uint32_t group,
            std::uint32_t binding,
            const vulkan::AccelerationStructure &,
            diagnostics::Failure &operation_failure,
            std::uint32_t element = 0);
        /**
         * @brief 录制 descriptor；previous 仅借用同一命令缓冲内同一绑定点最近的绑定，不跨录制复用。
         * @param[out] bound_set_count 可选实际绑定 set 数，仅在成功时有效；未发出绑定时为零。
         */
        bool bind(VkCommandBuffer commands,
            VkPipelineBindPoint point,
            diagnostics::Failure &operation_failure,
            const Bindings *previous = nullptr,
            std::uint32_t *bound_set_count = nullptr) const;
        const Program &program() const;
        bool shares(std::uint32_t group) const;

    private:
        Bindings();
        bool initialize(std::shared_ptr<const Program> program,
            const Bindings *previous,
            std::span<const std::uint32_t> shared_groups,
            DescriptorPoolArena *arena,
            diagnostics::Failure &operation_failure);
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 持有 program 的不可变原生 compute pipeline。
     */
    class ComputePipeline final {
    public:
        static bool open(std::shared_ptr<const Program> program,
            std::shared_ptr<ComputePipeline> &operation_output,
            diagnostics::Failure &operation_failure);
        ~ComputePipeline();
        ComputePipeline(const ComputePipeline &) = delete;
        ComputePipeline &operator=(const ComputePipeline &) = delete;
        bool record(VkCommandBuffer commands,
            const Bindings &bindings,
            std::array<std::uint32_t, 3> groups,
            diagnostics::Failure &operation_failure) const;
        /** @brief 调用方已核验并转换到 INDIRECT_COMMAND_READ 的 GPU 参数；不读回工作数量。 */
        bool record_indirect(
            VkCommandBuffer, const Bindings &, const vulkan::Buffer &, VkDeviceSize, diagnostics::Failure &) const;

    private:
        ComputePipeline();
        bool initialize(std::shared_ptr<const Program> program, diagnostics::Failure &operation_failure);
        std::shared_ptr<const Program> program;
        VkPipeline pipeline = VK_NULL_HANDLE;
    };
} // namespace qcodex::render

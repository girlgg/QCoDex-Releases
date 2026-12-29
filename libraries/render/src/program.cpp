#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/program.hpp>
#include <qcodex/render/device_cache.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <algorithm>
#include <map>
#include <limits>

namespace qcodex::render {
    namespace {
        bool native_stage(
            shader::Stage stage, VkShaderStageFlagBits &operation_output, diagnostics::Failure &operation_failure) {
            switch (stage) {
            case shader::Stage::vertex: {
                operation_output = VK_SHADER_STAGE_VERTEX_BIT;
                return true;
            }
            case shader::Stage::fragment: {
                operation_output = VK_SHADER_STAGE_FRAGMENT_BIT;
                return true;
            }
            case shader::Stage::compute: {
                operation_output = VK_SHADER_STAGE_COMPUTE_BIT;
                return true;
            }
            }
            operation_failure = diagnostics::Failure{
                "invalid_render_input", qcodex::localization::message("message.program.unknown_program_stage")};
            return false;
        }
        bool descriptor_type(
            shader::ResourceKind kind, VkDescriptorType &operation_output, diagnostics::Failure &operation_failure) {
            using R = shader::ResourceKind;
            switch (kind) {
            case R::acceleration_structure: {
                operation_output = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
                return true;
            }
            case R::uniform_buffer: {
                operation_output = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                return true;
            }
            case R::storage_buffer: {
            }
            case R::readonly_storage_buffer: {
                operation_output = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                return true;
            }
            case R::sampler: {
                operation_output = VK_DESCRIPTOR_TYPE_SAMPLER;
                return true;
            }
            case R::sampled_texture: {
            }
            case R::multisampled_texture: {
            }
            case R::depth_texture: {
            }
            case R::depth_multisampled_texture: {
                operation_output = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                return true;
            }
            case R::storage_texture_read: {
            }
            case R::storage_texture_write: {
            }
            case R::storage_texture_readwrite: {
                operation_output = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                return true;
            }
            default: {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.unsupported_native_program_resource_kind")};
                return false;
            }
            }
        }
    } // namespace
    struct Program::Impl {
        struct Stage {
            shader::Stage kind;
            std::string entry;
            std::shared_ptr<ShaderModule> module;
            shader::Reflection reflection;
            std::string key;
        };
        std::shared_ptr<vulkan::Context> context;
        std::vector<shader::SharedArtifact> artifacts;
        std::vector<Stage> stages;
        std::vector<ProgramBinding> bindings;
        std::vector<VkDescriptorSetLayout> sets;
        VkPipelineLayout layout = VK_NULL_HANDLE;
        std::string key;
        ~Impl() {
            if (!context) {
                return;
            }
            const auto &vk = context->api();
            const auto device = context->device();
            if (layout) {
                vk.vkDestroyPipelineLayout(device, layout, nullptr);
            }
            for (auto set : sets) {
                if (set) {
                    vk.vkDestroyDescriptorSetLayout(device, set, nullptr);
                }
            }
        }
    };
    bool program_identity(std::span<const shader::SharedArtifact> artifacts,
        std::string &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Render::ProgramIdentity);
        std::vector<std::pair<shader::Stage, std::string>> keys;
        for (const auto &artifact : artifacts) {
            if (!artifact) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.a_program_stage_has_no_artifact")};
                return false;
            }
            keys.emplace_back(
                artifact->reflection.stage, (artifact->module_hash.empty() ? artifact->key : artifact->module_hash));
        }
        std::ranges::sort(keys);
        std::string identity = "qcodex-program/1;";
        for (const auto &[kind, key] : keys) {
            identity += std::to_string(static_cast<int>(kind));
            identity += ':';
            identity += key;
            identity += ';';
        }
        std::string read_1;
        if (!crypto::sha256(std::as_bytes(std::span(identity)), read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    ShaderModule::ShaderModule() {}
    bool ShaderModule::open(std::shared_ptr<vulkan::Context> context,
        const shader::Artifact &artifact,
        std::shared_ptr<ShaderModule> &operation_output,
        diagnostics::Failure &operation_failure) {
        auto value = std::shared_ptr<ShaderModule>(new ShaderModule());
        if (!value->initialize(std::move(context), artifact, operation_failure)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool ShaderModule::initialize(std::shared_ptr<vulkan::Context> context,
        const shader::Artifact &artifact,
        diagnostics::Failure &operation_failure) {
        this->context = std::move(context);
        if (!this->context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.a_shader_module_needs_a_native_device")};
            return false;
        }
        VkShaderModuleCreateInfo create{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        create.codeSize = artifact.spirv.size() * sizeof(std::uint32_t);
        create.pCode = artifact.spirv.data();
        if (!vulkan::status(
                this->context->api().vkCreateShaderModule(this->context->device(), &create, nullptr, &this->module),
                qcodex::localization::message("message.program.create_compiled_spir_v_module"),
                operation_failure)) {
            return false;
        }

        if (this->context->api().vkSetDebugUtilsObjectNameEXT) {
            const auto name = artifact.reflection.entry_point + ":" + artifact.key;
            this->context->name_object(
                VK_OBJECT_TYPE_SHADER_MODULE, reinterpret_cast<std::uint64_t>(this->module), name.c_str());
        }
        return true;
    }
    ShaderModule::~ShaderModule() {
        if (this->module) {
            this->context->api().vkDestroyShaderModule(this->context->device(), this->module, nullptr);
        }
    }
    Program::Program() : impl(std::make_unique<Impl>()) {}
    bool Program::open(std::shared_ptr<vulkan::Context> context,
        std::vector<shader::SharedArtifact> artifacts,
        std::shared_ptr<Program> &operation_output,
        diagnostics::Failure &operation_failure,
        DeviceCache *cache,
        std::stop_token cancel) {
        auto value = std::shared_ptr<Program>(new Program());
        if (!value->initialize(
                std::move(context), std::move(artifacts), std::move(cache), operation_failure, std::move(cancel))) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool Program::initialize(std::shared_ptr<vulkan::Context> context,
        std::vector<shader::SharedArtifact> artifacts,
        DeviceCache *cache,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (!context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.a_native_program_requires_a_device")};
            return false;
        }
        auto &self = *impl;
        self.context = std::move(context);
        if (cache && cache->context() != self.context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.program_cache_belongs_to_another_native_device")};
            return false;
        }
        if (artifacts.empty()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.a_native_program_requires_shader_stages")};
            return false;
        }
        std::string identity;
        if (!program_identity(artifacts, identity, operation_failure)) {
            return false;
        }
        const bool compute = artifacts[0]->reflection.stage == shader::Stage::compute;
        const bool vertex_only = artifacts.size() == 1 && artifacts.front()->reflection.stage == shader::Stage::vertex;
        if (!vertex_only && artifacts.size() != (compute ? 1u : 2u)) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.invalid_shader_stage_combination")};
            return false;
        }
        const auto &vk = self.context->api();
        const auto device = self.context->device();
        std::map<std::pair<std::uint32_t, std::uint32_t>, ProgramBinding> merged;
        for (const auto &owner : artifacts) {
            const auto &artifact = *owner;
            const auto kind = artifact.reflection.stage;
            if ((kind == shader::Stage::compute) != compute || std::ranges::any_of(self.stages, [&](const auto &value) {
                return value.kind == kind;
            })) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message(
                        "message.program.a_program_has_duplicate_or_incompatible_shader_stages")};
                return false;
            }
            self.stages.push_back({kind, artifact.reflection.entry_point});
            self.stages.back().reflection = artifact.reflection;
            self.stages.back().reflection.entry_point = self.stages.back().entry;
            self.stages.back().key = artifact.key;
            if (cache) {
                std::shared_ptr<ShaderModule> read_1;
                if (!cache->shader(owner, read_1, operation_failure, cancel)) {
                    return false;
                }
                self.stages.back().module = std::move(read_1);
            } else {
                std::shared_ptr<ShaderModule> read_2;
                if (!ShaderModule::open(self.context, artifact, read_2, operation_failure)) {
                    return false;
                }
                self.stages.back().module = std::move(read_2);
            }
            for (auto &resource : artifact.reflection.resources) {
                if (resource.group >= self.context->info().limits.maxBoundDescriptorSets) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message(
                            "message.program.shader_group_exceeds_device_descriptor_set_limit")};
                    return false;
                }
                VkDescriptorType type;
                if (!descriptor_type(resource.kind, type, operation_failure)) {
                    return false;
                }
                if (resource.array_count && !*resource.array_count) {
                    operation_failure = diagnostics::Failure{"invalid_render_input",
                        qcodex::localization::message("message.program.unbounded_descriptor_arrays_are_not_supported")};
                    return false;
                }
                const auto [position, inserted] =
                    merged.try_emplace({resource.group, resource.binding}, ProgramBinding{resource, type, 0});
                auto &combined = position->second;
                if (!inserted) {
                    const auto &previous = combined.resource;
                    if (combined.descriptor != type || previous.array_count != resource.array_count ||
                        previous.dimension != resource.dimension ||
                        previous.storage_format != resource.storage_format) {
                        operation_failure = diagnostics::Failure{"invalid_render_input",
                            qcodex::localization::message(
                                "message.program.program_stages_disagree_about_a_resource_binding")};
                        return false;
                    }
                    combined.resource.minimum_size = (std::max)(previous.minimum_size, resource.minimum_size);
                }
                VkShaderStageFlagBits read_3;
                if (!native_stage(kind, read_3, operation_failure)) {
                    return false;
                }
                combined.stages |= std::move(read_3);
            }
        }
        std::uint32_t count = 0;
        for (auto &[point, binding] : merged) {
            count = (std::max)(count, point.first + 1);
            self.bindings.push_back(std::move(binding));
        }
        self.sets.resize(count, VK_NULL_HANDLE);
        for (std::uint32_t group = 0; group < count; ++group) {
            std::vector<VkDescriptorSetLayoutBinding> bindings;
            for (const auto &binding : self.bindings) {
                if (binding.resource.group == group) {
                    bindings.push_back({binding.resource.binding,
                        binding.descriptor,
                        binding.resource.array_count.value_or(1),
                        binding.stages,
                        nullptr});
                }
            }
            VkDescriptorSetLayoutCreateInfo create{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
            create.bindingCount = static_cast<std::uint32_t>(bindings.size());
            create.pBindings = bindings.data();
            if (!vulkan::status(vk.vkCreateDescriptorSetLayout(device, &create, nullptr, &self.sets[group]),
                    qcodex::localization::message("message.program.create_reflected_descriptor_layout"),
                    operation_failure)) {
                return false;
            }
        }
        VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout.setLayoutCount = count;
        layout.pSetLayouts = self.sets.data();
        if (!vulkan::status(vk.vkCreatePipelineLayout(device, &layout, nullptr, &self.layout),
                qcodex::localization::message("message.program.create_reflected_program_layout"),
                operation_failure)) {
            return false;
        }

        self.key = identity;
        self.artifacts = std::move(artifacts);
        return true;
    }
    Program::~Program() = default;
    std::shared_ptr<vulkan::Context> Program::context() const {
        return impl->context;
    }
    VkPipelineLayout Program::layout() const {
        return impl->layout;
    }
    std::span<const VkDescriptorSetLayout> Program::set_layouts() const {
        return impl->sets;
    }
    std::span<const ProgramBinding> Program::bindings() const {
        return impl->bindings;
    }
    bool Program::is_compute() const {
        return impl->stages[0].kind == shader::Stage::compute;
    }
    bool Program::is_vertex_only() const {
        return impl->stages.size() == 1 && impl->stages.front().kind == shader::Stage::vertex;
    }
    std::string_view Program::key() const {
        return impl->key;
    }
    bool Program::reflection(shader::Stage kind,
        const shader::Reflection *&operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto found = std::ranges::find(impl->stages, kind, &Impl::Stage::kind);
        if (found == impl->stages.end()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.program_does_not_contain_the_requested_stage")};
            return false;
        }
        operation_output = &found->reflection;
        return true;
    }
    bool Program::stage(shader::Stage kind,
        VkPipelineShaderStageCreateInfo &operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto found = std::ranges::find(impl->stages, kind, &Impl::Stage::kind);
        if (found == impl->stages.end()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.program_does_not_contain_the_requested_stage")};
            return false;
        }
        VkPipelineShaderStageCreateInfo result{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        VkShaderStageFlagBits read_1;
        if (!native_stage(kind, read_1, operation_failure)) {
            return false;
        }
        result.stage = std::move(read_1);
        result.module = found->module->handle();
        result.pName = found->entry.c_str();
        operation_output = std::move(result);
        return true;
    }
    namespace {
        struct DescriptorPool {
            std::shared_ptr<const Program> program;
            VkDescriptorPool handle = VK_NULL_HANDLE;
            std::uint32_t remaining = 0;
            ~DescriptorPool() {
                if (handle) {
                    program->context()->api().vkDestroyDescriptorPool(program->context()->device(), handle, nullptr);
                }
            }
        };
    } // namespace
    struct DescriptorPoolArena::Impl {
        // Allocation is serial during construction of one execution. Pools are
        // retained by their sets, including sets shared with a retired execution.
        std::map<std::pair<const Program *, std::vector<std::uint32_t>>, std::shared_ptr<DescriptorPool>> current;
    };
    DescriptorPoolArena::DescriptorPoolArena() : impl(std::make_unique<Impl>()) {}
    DescriptorPoolArena::~DescriptorPoolArena() = default;
    struct Bindings::Impl {
        std::shared_ptr<const Program> program;
        using Pool = DescriptorPool;
        std::vector<VkDescriptorSet> sets;
        std::vector<std::shared_ptr<Pool>> pools;
        std::vector<bool> shared;
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<bool>> initialized;
        /// @brief 包含共享组在内尚未初始化的描述符元素数。重复写入同一元素不改变计数。
        std::size_t uninitialized_count = 0;
        bool binding(std::uint32_t group,
            std::uint32_t slot,
            std::uint32_t element,
            const ProgramBinding *&operation_output,
            diagnostics::Failure &operation_failure) const {
            const auto items = program->bindings();
            const auto found = std::ranges::find_if(items, [&](const auto &item) {
                return item.resource.group == group && item.resource.binding == slot;
            });
            if (found == items.end() || element >= found->resource.array_count.value_or(1)) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message(
                        "message.program.resource_binding_or_array_element_is_absent_from_the_program")};
                return false;
            }
            operation_output = &*found;
            return true;
        }
        bool update(std::uint32_t group,
            std::uint32_t binding,
            std::uint32_t element,
            VkDescriptorType type,
            const VkDescriptorBufferInfo *buffer,
            const VkDescriptorImageInfo *image,
            diagnostics::Failure &operation_failure,
            const void *extension = nullptr) {
            if (shared.at(group)) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.shared_descriptor_groups_are_immutable")};
                return false;
            }
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet = sets.at(group);
            write.dstBinding = binding;
            write.dstArrayElement = element;
            write.descriptorCount = 1;
            write.descriptorType = type;
            write.pBufferInfo = buffer;
            write.pImageInfo = image;
            write.pNext = extension;
            program->context()->api().vkUpdateDescriptorSets(program->context()->device(), 1, &write, 0, nullptr);
            auto &elements = initialized.at({group, binding});
            if (!elements.at(element)) {
                elements[element] = true;
                --uninitialized_count;
            }

            return true;
        }
    };
    Bindings::Bindings() : impl(std::make_unique<Impl>()) {}
    bool Bindings::open(std::shared_ptr<const Program> program,
        std::unique_ptr<Bindings> &operation_output,
        diagnostics::Failure &operation_failure,
        const Bindings *previous,
        std::span<const std::uint32_t> shared_groups,
        DescriptorPoolArena *arena) {
        QCODEX_MEASURE_SCOPE(Render::OpenBindings);
        auto value = std::unique_ptr<Bindings>(new Bindings());
        if (!value->initialize(std::move(program),
                std::move(previous),
                std::move(shared_groups),
                std::move(arena),
                operation_failure)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool Bindings::initialize(std::shared_ptr<const Program> program,
        const Bindings *previous,
        std::span<const std::uint32_t> shared_groups,
        DescriptorPoolArena *arena,
        diagnostics::Failure &operation_failure) {
        if (!program) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.bindings_require_a_prepared_program")};
            return false;
        }
        auto &self = *impl;
        self.program = std::move(program);
        const auto layouts = self.program->set_layouts();
        self.sets.resize(layouts.size());
        self.pools.resize(layouts.size());
        self.shared.resize(layouts.size(), false);
        if (layouts.empty()) {
            return true;
        }
        if (!shared_groups.empty() &&
            (!previous || previous->program().context() != self.program->context() ||
                previous->program().key() != self.program->key())) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.program.shared_descriptors_require_the_same_program_layout_device")};
            return false;
        }
        for (const auto group : shared_groups) {
            if (group >= layouts.size() || self.shared[group]) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.shared_descriptor_group_is_absent_or_duplicated")};
                return false;
            }
            self.shared[group] = true;
            self.sets[group] = previous->impl->sets.at(group);
            self.pools[group] = previous->impl->pools.at(group);
        }
        std::map<VkDescriptorType, std::uint32_t> counts;
        for (const auto &binding : self.program->bindings()) {
            const auto group = binding.resource.group;
            const auto point = std::pair{group, binding.resource.binding};
            const auto count = binding.resource.array_count.value_or(1);
            if (self.shared.at(group)) {
                self.initialized[point] = previous->impl->initialized.at(point);
            } else {
                counts[binding.descriptor] += count;
                self.initialized[point].resize(count, false);
            }
        }
        for (const auto &[point, elements] : self.initialized) {
            self.uninitialized_count += std::ranges::count(elements, false);
        }
        std::vector<VkDescriptorSetLayout> fresh_layouts;
        std::vector<std::uint32_t> fresh_groups;
        for (std::uint32_t group = 0; group < layouts.size(); ++group) {
            if (!self.shared[group]) {
                fresh_groups.push_back(group);
                fresh_layouts.push_back(layouts[group]);
            }
        }
        if (fresh_groups.empty()) {
            return true;
        }
        const auto context = self.program->context();
        const auto &vk = context->api();
        const auto pool_key = std::pair{self.program.get(), fresh_groups};
        std::shared_ptr<Impl::Pool> owner;
        if (arena) {
            const auto found = arena->impl->current.find(pool_key);
            if (found != arena->impl->current.end() && found->second->remaining) {
                owner = found->second;
            }
        }
        if (!owner) {
            std::uint32_t batches = arena ? 128u : 1u;
            batches = (std::min)(batches, UINT32_MAX / static_cast<std::uint32_t>(fresh_groups.size()));
            for (const auto &[type, count] : counts) {
                if (count) {
                    batches = (std::min)(batches, UINT32_MAX / count);
                }
            }
            std::vector<VkDescriptorPoolSize> sizes;
            for (const auto &[type, count] : counts) {
                sizes.push_back({type, count * batches});
            }
            VkDescriptorPoolCreateInfo create{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            create.maxSets = static_cast<std::uint32_t>(fresh_groups.size()) * batches;
            create.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
            create.pPoolSizes = sizes.data();
            owner = std::make_shared<Impl::Pool>();
            owner->program = self.program;
            owner->remaining = batches;
            if (!vulkan::status(vk.vkCreateDescriptorPool(context->device(), &create, nullptr, &owner->handle),
                    qcodex::localization::message("message.program.create_program_descriptor_pool"),
                    operation_failure)) {
                return false;
            }

            if (arena) {
                arena->impl->current.insert_or_assign(pool_key, owner);
            }
        }
        VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool = owner->handle;
        allocate.descriptorSetCount = static_cast<std::uint32_t>(fresh_groups.size());
        allocate.pSetLayouts = fresh_layouts.data();
        std::vector<VkDescriptorSet> fresh(fresh_groups.size());
        if (!vulkan::status(vk.vkAllocateDescriptorSets(context->device(), &allocate, fresh.data()),
                qcodex::localization::message("message.program.allocate_program_descriptors"),
                operation_failure)) {
            return false;
        }

        --owner->remaining;
        for (std::size_t n = 0; n < fresh_groups.size(); ++n) {
            self.sets[fresh_groups[n]] = fresh[n];
            self.pools[fresh_groups[n]] = owner;
        }

        return true;
    }
    Bindings::~Bindings() = default;
    const Program &Bindings::program() const {
        return *impl->program;
    }
    bool Bindings::shares(std::uint32_t group) const {
        return impl->shared.at(group);
    }
    bool Bindings::buffer(std::uint32_t group,
        std::uint32_t binding,
        const vulkan::Buffer &buffer,
        diagnostics::Failure &operation_failure,
        VkDeviceSize offset,
        VkDeviceSize size,
        std::uint32_t element) {
        auto &self = *impl;
        const ProgramBinding *read_1;
        if (!self.binding(group, binding, element, read_1, operation_failure)) {
            return false;
        }
        const auto &slot = *read_1;
        if (slot.descriptor != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER &&
            slot.descriptor != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", qcodex::localization::message("message.program.binding_is_not_a_buffer")};
            return false;
        }
        if (offset > buffer.size()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.descriptor_buffer_offset_exceeds_allocation")};
            return false;
        }
        if (size == VK_WHOLE_SIZE) {
            size = buffer.size() - offset;
        }
        const auto &limits = self.program->context()->info().limits;
        const auto alignment = slot.descriptor == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
            ? limits.minUniformBufferOffsetAlignment
            : limits.minStorageBufferOffsetAlignment;
        const auto maximum = slot.descriptor == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ? limits.maxUniformBufferRange
                                                                                  : limits.maxStorageBufferRange;
        if (!size || size > buffer.size() - offset || size < slot.resource.minimum_size || size > maximum ||
            offset % alignment) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.program.descriptor_buffer_range_or_alignment_does_not_satisfy_the_program")};
            return false;
        }
        VkDescriptorBufferInfo info{buffer.handle(), offset, size};
        return self.update(group, binding, element, slot.descriptor, &info, nullptr, operation_failure);
    }
    bool Bindings::image(std::uint32_t group,
        std::uint32_t binding,
        VkDescriptorImageInfo image,
        diagnostics::Failure &operation_failure,
        std::uint32_t element) {
        auto &self = *impl;
        const ProgramBinding *read_1;
        if (!self.binding(group, binding, element, read_1, operation_failure)) {
            return false;
        }
        const auto &slot = *read_1;
        if (slot.descriptor == VK_DESCRIPTOR_TYPE_SAMPLER) {
            if (!image.sampler) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.sampler_binding_requires_a_sampler")};
                return false;
            }
        } else if (slot.descriptor == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE ||
            slot.descriptor == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE) {
            if (!image.imageView ||
                (image.imageLayout != VK_IMAGE_LAYOUT_GENERAL &&
                    image.imageLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL &&
                    image.imageLayout != VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message(
                        "message.program.image_binding_requires_a_readable_image_view_layout")};
                return false;
            }
            if (slot.descriptor == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE && image.imageLayout != VK_IMAGE_LAYOUT_GENERAL) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.storage_image_requires_general_layout")};
                return false;
            }
        } else {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.binding_is_not_an_image_or_sampler")};
            return false;
        }
        return self.update(group, binding, element, slot.descriptor, nullptr, &image, operation_failure);
    }
    bool Bindings::acceleration_structure(std::uint32_t group,
        std::uint32_t binding,
        const vulkan::AccelerationStructure &structure,
        diagnostics::Failure &operation_failure,
        std::uint32_t element) {
        auto &self = *impl;
        const ProgramBinding *slot;
        if (!self.binding(group, binding, element, slot, operation_failure)) {
            return false;
        }
        if (slot->descriptor != VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR ||
            !self.program->context()->info().rays.ray_query) {
            operation_failure = diagnostics::Failure{
                "invalid_render_input", "Binding is not an enabled ray query acceleration structure"};
            return false;
        }
        const auto handle = structure.handle();
        VkWriteDescriptorSetAccelerationStructureKHR info{
            VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
        info.accelerationStructureCount = 1;
        info.pAccelerationStructures = &handle;
        return self.update(group, binding, element, slot->descriptor, nullptr, nullptr, operation_failure, &info);
    }

    bool Bindings::bind(VkCommandBuffer commands,
        VkPipelineBindPoint point,
        diagnostics::Failure &operation_failure,
        const Bindings *previous,
        std::uint32_t *bound_set_count) const {
        const auto &self = *impl;
        if ((point == VK_PIPELINE_BIND_POINT_COMPUTE) != self.program->is_compute()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.descriptor_pipeline_bind_point_does_not_match_program")};
            return false;
        }
        if (self.uninitialized_count != 0) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.a_program_descriptor_is_uninitialized")};
            return false;
        }
        if (bound_set_count) {
            *bound_set_count = 0;
        }
        std::size_t first = 0, end = self.sets.size();
        if (previous && previous->impl->program == self.program && previous->impl->sets.size() == end) {
            const auto &before = previous->impl->sets;
            while (first < end && before[first] == self.sets[first]) {
                ++first;
            }
            while (end > first && before[end - 1] == self.sets[end - 1]) {
                --end;
            }
        }
        if (first != end) {
            if (bound_set_count) {
                *bound_set_count = static_cast<std::uint32_t>(end - first);
            }
            self.program->context()->api().vkCmdBindDescriptorSets(commands,
                point,
                self.program->layout(),
                static_cast<std::uint32_t>(first),
                static_cast<std::uint32_t>(end - first),
                self.sets.data() + first,
                0,
                nullptr);
        }

        return true;
    }
    ComputePipeline::ComputePipeline() {}
    bool ComputePipeline::open(std::shared_ptr<const Program> program,
        std::shared_ptr<ComputePipeline> &operation_output,
        diagnostics::Failure &operation_failure) {
        auto value = std::shared_ptr<ComputePipeline>(new ComputePipeline());
        if (!value->initialize(std::move(program), operation_failure)) {
            return false;
        }

        operation_output = std::move(value);
        return true;
    }
    bool ComputePipeline::initialize(std::shared_ptr<const Program> program, diagnostics::Failure &operation_failure) {
        this->program = std::move(program);
        if (!this->program || !this->program->is_compute()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.compute_pipeline_requires_a_compute_program")};
            return false;
        }
        VkComputePipelineCreateInfo create{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        VkPipelineShaderStageCreateInfo read_1;
        if (!this->program->stage(shader::Stage::compute, read_1, operation_failure)) {
            return false;
        }
        create.stage = std::move(read_1);
        create.layout = this->program->layout();
        if (!vulkan::status(this->program->context()->create_compute_pipeline(create, pipeline),
                qcodex::localization::message("message.program.create_native_compute_pipeline"),
                operation_failure)) {
            return false;
        }

        this->program->context()->name_object(VK_OBJECT_TYPE_PIPELINE,
            reinterpret_cast<std::uint64_t>(pipeline),
            std::string(this->program->key()).c_str());
        return true;
    }
    ComputePipeline::~ComputePipeline() {
        if (pipeline) {
            this->program->context()->api().vkDestroyPipeline(this->program->context()->device(), pipeline, nullptr);
        }
    }
    bool ComputePipeline::record(VkCommandBuffer commands,
        const Bindings &bindings,
        std::array<std::uint32_t, 3> groups,
        diagnostics::Failure &operation_failure) const {
        if (&bindings.program() != this->program.get()) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.program.compute_descriptors_belong_to_a_different_program")};
            return false;
        }
        for (std::size_t index = 0; index < groups.size(); ++index) {
            if (groups[index] > this->program->context()->info().limits.maxComputeWorkGroupCount[index]) {
                operation_failure = diagnostics::Failure{"invalid_render_input",
                    qcodex::localization::message("message.program.compute_dispatch_exceeds_device_limits")};
                return false;
            }
        }
        const auto &vk = this->program->context()->api();
        if (!bindings.bind(commands, VK_PIPELINE_BIND_POINT_COMPUTE, operation_failure)) {
            return false;
        }

        vk.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vk.vkCmdDispatch(commands, groups[0], groups[1], groups[2]);

        return true;
    }
    bool ComputePipeline::record_indirect(VkCommandBuffer commands,
        const Bindings &bindings,
        const vulkan::Buffer &arguments,
        VkDeviceSize offset,
        diagnostics::Failure &failure) const {
        if (&bindings.program() != program.get()) {
            failure = diagnostics::Failure{"invalid_render_input", "Indirect descriptors belong to another program"};
            return false;
        }
        if (!bindings.bind(commands, VK_PIPELINE_BIND_POINT_COMPUTE, failure)) {
            return false;
        }
        const auto &vk = program->context()->api();
        vk.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vk.vkCmdDispatchIndirect(commands, arguments.handle(), offset);
        return true;
    }
} // namespace qcodex::render

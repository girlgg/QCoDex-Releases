#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/render/device_cache.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <unordered_map>
#include "pass_resource_key.hpp"

namespace qcodex::render {
    namespace {
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point from) {
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - from).count());
        }
        template<class T> class NativeCache {
            struct Entry {
                std::mutex mutex;
                std::condition_variable_any changed;
                bool building = false, ready = false;
                std::shared_ptr<T> value;
                std::optional<diagnostics::Failure> error;
            };
            struct Record {
                std::shared_ptr<Entry> entry = std::make_shared<Entry>();
                std::uint64_t used = 0;
            };
            mutable std::mutex mutex;
            std::map<std::string, Record> entries;
            std::uint64_t clock = 0;
            std::size_t insertions_since_sweep = 0;
            std::size_t limit;
            NativeCacheStatistics stats;

        public:
            explicit NativeCache(std::size_t limit) : limit(limit) {}
            NativeCacheStatistics statistics() const {
                const std::lock_guard lock(this->mutex);
                auto result = this->stats;
                result.entries = this->entries.size();
                return result;
            }
            template<class Build>
            bool get(const std::string &key,
                Build build,
                std::shared_ptr<T> &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::shared_ptr<Entry> entry;
                std::vector<std::shared_ptr<Entry>> retired;
                {
                    const std::lock_guard lock(this->mutex);
                    auto [found, inserted] = this->entries.try_emplace(key);
                    found->second.used = ++clock;
                    entry = found->second.entry;
                    if (inserted) {
                        ++this->stats.misses;
                    } else {
                        ++this->stats.hits;
                    }
                    // 命中只更新访问时间；按新增键批量回收，避免每帧命中都扫描、排序全部设备对象。
                    if (inserted && ++insertions_since_sweep >= this->limit) {
                        insertions_since_sweep = 0;
                        std::vector<std::pair<std::string, std::uint64_t>> inactive;
                        for (const auto &[id, record] : this->entries) {
                            if (record.entry.use_count() != 1) {
                                continue;
                            }
                            std::unique_lock guard(record.entry->mutex, std::try_to_lock);
                            if (guard.owns_lock() && !record.entry->building &&
                                (!record.entry->value || record.entry->value.use_count() == 1)) {
                                inactive.emplace_back(id, record.used);
                            }
                        }
                        std::ranges::sort(inactive, {}, &std::pair<std::string, std::uint64_t>::second);
                        const auto count = inactive.size() > this->limit ? inactive.size() - this->limit : 0;
                        for (std::size_t n = 0; n < count; ++n) {
                            auto old = this->entries.find(inactive[n].first);
                            retired.push_back(std::move(old->second.entry));
                            this->entries.erase(old);
                            ++this->stats.retired;
                        }
                    }
                }
                retired.clear();
                for (;;) {
                    std::unique_lock lock(entry->mutex);
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (entry->ready) {
                        if (entry->error) {
                            operation_failure = diagnostics::Failure(*entry->error);
                            return false;
                        }
                        operation_output = entry->value;
                        return true;
                    }
                    if (entry->building) {
                        const auto waiting = Clock::now();
                        {
                            const std::lock_guard stats(this->mutex);
                            ++this->stats.waits;
                        }
                        const bool ready = entry->changed.wait(lock, stop, [&] {
                            return !entry->building;
                        });
                        lock.unlock();
                        {
                            const std::lock_guard stats(this->mutex);
                            this->stats.wait_ns += elapsed(waiting);
                        }
                        if (!ready) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        continue;
                    }
                    entry->building = true;
                    {
                        const std::lock_guard stats(this->mutex);
                        ++this->stats.pending;
                        ++this->stats.builds;
                    }
                    lock.unlock();
                    const auto started = Clock::now();
                    std::shared_ptr<T> value;
                    std::optional<diagnostics::Failure> error;
                    bool cancelled = false;
                    diagnostics::Failure build_failure;
                    bool built;
                    if (stop.stop_requested()) {
                        build_failure = diagnostics::cancellation_failure();
                        built = false;
                    } else {
                        built = build(value, build_failure);
                    }
                    if (!built) {
                        error = std::move(build_failure);
                        cancelled = error->kind == diagnostics::FailureKind::cancelled;
                    }
                    const auto build_ns = elapsed(started);
                    {
                        const std::lock_guard guard(entry->mutex);
                        entry->building = false;
                        if (!cancelled) {
                            entry->value = value;
                            entry->error = error;
                            entry->ready = true;
                        }
                        const std::lock_guard stats(this->mutex);
                        --this->stats.pending;
                        this->stats.build_ns += build_ns;
                        if (cancelled) {
                            ++this->stats.cancelled;
                        } else if (error) {
                            ++this->stats.failed;
                        }
                    }
                    entry->changed.notify_all();
                    if (error) {
                        operation_failure = diagnostics::Failure(*error);
                        return false;
                    }
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    operation_output = std::move(value);
                    return true;
                }
            }
        };
    } // namespace
    struct DeviceCache::Impl {
        std::shared_ptr<vulkan::Context> context;
        NativeCache<ShaderModule> shaders{128};
        NativeCache<Program> programs{128};
        NativeCache<GraphicsPipeline> graphics{512};
        NativeCache<ComputePipeline> compute{512};
        std::mutex denoisers_mutex;
        std::optional<std::array<DenoiserCapability, 2>> denoisers;
        std::mutex resources_mutex;
        struct ResourceIdentity {
            std::weak_ptr<const PassResource::Value> source;
            std::string key;
        };
        std::unordered_map<const PassResource::Value *, ResourceIdentity> resource_keys;
        std::unordered_map<std::string, std::weak_ptr<const ImmutableResourceAllocation>> resources;
        std::size_t publications = 0;
    };
    DeviceCache::DeviceCache(std::shared_ptr<vulkan::Context> context) : impl(std::make_unique<Impl>()) {
        if (!context) {
            diagnostics::fatal("A device program cache needs a native Context");
        }
        impl->context = std::move(context);
    }
    DeviceCache::~DeviceCache() = default;
    bool DeviceCache::immutable_resource_key(
        const PassResource &resource, std::string &output, diagnostics::Failure &failure, std::stop_token stop) {
        const auto source = resource.shared_value();
        {
            const std::lock_guard lock(impl->resources_mutex);
            const auto found = impl->resource_keys.find(source.get());
            if (found != impl->resource_keys.end() && found->second.source.lock() == source) {
                output = found->second.key;
                return true;
            }
        }
        std::string key;
        if (!pass_resource_key(resource, key, failure, stop)) {
            return false;
        }
        {
            const std::lock_guard lock(impl->resources_mutex);
            impl->resource_keys[source.get()] = {source, key};
        }
        output = std::move(key);
        return true;
    }
    std::shared_ptr<const ImmutableResourceAllocation> DeviceCache::reuse_resource(const std::string &key) {
        const std::lock_guard lock(impl->resources_mutex);
        const auto found = impl->resources.find(key);
        return found == impl->resources.end() ? nullptr : found->second.lock();
    }
    void DeviceCache::share_resource(const std::string &key, std::shared_ptr<const ImmutableResourceAllocation> value) {
        const std::lock_guard lock(impl->resources_mutex);
        impl->resources[key] = std::move(value);
        // 大场景会一次发布大量不可变资源。按当前表规模摊销遍历，避免在同一批中反复扫描全部键。
        const auto cleanup_interval =
            (std::max)(std::size_t{128}, (impl->resources.size() + impl->resource_keys.size()) / 8);
        if (++impl->publications >= cleanup_interval) {
            impl->publications = 0;
            std::erase_if(impl->resources, [](const auto &item) {
                return item.second.expired();
            });
            std::erase_if(impl->resource_keys, [](const auto &item) {
                return item.second.source.expired();
            });
        }
    }
    const std::shared_ptr<vulkan::Context> &DeviceCache::context() const {
        return impl->context;
    }
    std::array<DenoiserCapability, 2> DeviceCache::denoisers() {
        const std::lock_guard lock(impl->denoisers_mutex);
        if (!impl->denoisers) {
            impl->denoisers = denoiser_capabilities(*impl->context);
        }
        return *impl->denoisers;
    }
    bool DeviceCache::shader(const shader::SharedArtifact &artifact,
        std::shared_ptr<ShaderModule> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!artifact) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.device-cache.a_cached_module_needs_a_shader_artifact")};
            return false;
        }
        return impl->shaders.get((artifact->module_hash.empty() ? artifact->key : artifact->module_hash),
            [&](std::shared_ptr<ShaderModule> &value, diagnostics::Failure &failure) {
            return ShaderModule::open(impl->context, *artifact, value, failure);
        },
            operation_output,
            operation_failure,
            stop);
    }
    bool DeviceCache::program(std::vector<shader::SharedArtifact> artifacts,
        std::shared_ptr<Program> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::string key;
        if (!program_identity(artifacts, key, operation_failure)) {
            return false;
        }
        return impl->programs.get(key, [&](std::shared_ptr<Program> &value, diagnostics::Failure &failure) {
            return Program::open(impl->context, artifacts, value, failure, this, stop);
        }, operation_output, operation_failure, stop);
    }
    bool DeviceCache::graphics(std::shared_ptr<const Program> program,
        GraphicsState state,
        std::shared_ptr<GraphicsPipeline> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Render::DeviceGraphics);
        if (!program || program->context() != impl->context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message(
                    "message.device-cache.graphics_program_belongs_to_another_native_device")};
            return false;
        }
        std::string key;
        if (!graphics_pipeline_key(*program, state, key, operation_failure)) {
            return false;
        }
        return impl->graphics.get(key, [&](std::shared_ptr<GraphicsPipeline> &value, diagnostics::Failure &failure) {
            return GraphicsPipeline::open(program, state, value, failure);
        }, operation_output, operation_failure, stop);
    }
    bool DeviceCache::compute(std::shared_ptr<const Program> program,
        std::shared_ptr<ComputePipeline> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (!program || program->context() != impl->context) {
            operation_failure = diagnostics::Failure{"invalid_render_input",
                qcodex::localization::message("message.device-cache.compute_program_belongs_to_another_native_device")};
            return false;
        }
        return impl->compute.get(
            std::string(program->key()), [&](std::shared_ptr<ComputePipeline> &value, diagnostics::Failure &failure) {
            return ComputePipeline::open(program, value, failure);
        }, operation_output, operation_failure, stop);
    }
    DeviceCacheStatistics DeviceCache::statistics() const {
        return {impl->shaders.statistics(),
            impl->programs.statistics(),
            impl->graphics.statistics(),
            impl->compute.statistics()};
    }
} // namespace qcodex::render

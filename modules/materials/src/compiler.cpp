#include <qcodex/localization/message.hpp>
#include "internal.hpp"
#include <qcodex/materials/instance.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/material/surface_shader.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <functional>
#include <format>
#include <sstream>
#include <condition_variable>
#include <mutex>
#include <qcodex/crypto/sha256.hpp>

namespace qcodex::materials {
    using namespace detail;
    namespace {
        /// @brief 只允许入口按已声明的纹理能力裁剪代码，检查器仍核对两侧声明。
        bool check_entry(
            std::string_view source, const Declaration &manifest, std::string &checked, diagnostics::Failure &failure) {
            checked = source;
            bool branch = false;
            bool alternate = false;
            for (std::size_t at = 0; at < source.size();) {
                const auto end = source.find('\n', at);
                auto line = source.substr(at, end - at);
                if (line.ends_with('\r')) {
                    line.remove_suffix(1);
                }
                constexpr std::string_view prefix = "#ifdef QCODEX_TEXTURE_";
                if (line.starts_with(prefix) && !branch) {
                    const auto name = line.substr(prefix.size());
                    if (std::ranges::none_of(declaration_array(manifest, "texture"), [&](const auto &field) {
                        return field.at("name").get_string() == name;
                    })) {
                        failure = {"material_config_invalid", "Unknown texture condition " + std::string(name)};
                        return false;
                    }
                    branch = true;
                } else if (line == "#else" && branch && !alternate) {
                    alternate = true;
                } else if (line == "#endif" && branch) {
                    branch = false;
                    alternate = false;
                } else {
                    at += line.size() + 1;
                    continue;
                }
                std::fill_n(checked.begin() + at, line.size(), ' ');
                at += line.size() + 1;
            }
            if (branch) {
                failure = {"material_config_invalid", "Unclosed texture condition"};
                return false;
            }
            return true;
        }
        struct Composer {
            Source source;
            std::set<std::string> libraries;
            void push(std::string origin, std::string_view text) {
                if (text.ends_with('\n')) {
                    text.remove_suffix(1);
                }
                const auto lines = static_cast<std::uint32_t>(std::count(text.begin(), text.end(), '\n') + 1);
                const auto next =
                    source.segments.empty() ? 1 : source.segments.back().first_line + source.segments.back().line_count;
                source.segments.push_back({std::move(origin), next, lines});
                source.text += text;
                source.text += '\n';
            }
        };
        std::string trim(std::string s) {
            const auto begin = s.find_first_not_of(" \r\t");
            if (begin == s.npos) {
                return {};
            }
            return s.substr(begin, s.find_last_not_of(" \r\t") - begin + 1);
        }

    } // namespace
    namespace {
        struct BundleScope {
            std::shared_ptr<shader::CompilerCache> compilation;
            material::Bundle bundle;
            std::unique_ptr<ProgramInputsIndex> programs;
            std::map<ProgramKey, MaterialDefinition> definitions;
            std::map<std::string, std::vector<std::string>, std::less<>> dependencies;
            std::map<std::string, std::string, std::less<>> library_sources;
            std::string_view read(std::string_view path) const {
                const auto i = bundle.files.find(path);
                if (i == bundle.files.end()) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.compiler.missing_material_bundle_source", {std::string(path)})));
                }
                return i->second;
            }
            std::vector<std::string> libraries(const std::vector<std::string> &roots) const {
                std::vector<std::string> order;
                std::set<std::string> active, done;
                std::function<void(const std::string &)> visit = [&](const std::string &name) {
                    if (done.contains(name)) {
                        return;
                    }
                    if (!active.insert(name).second) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.compiler.material_library_cycle", {name})));
                    }
                    const auto i = dependencies.find(name);
                    if (i == dependencies.end()) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.compiler.unknown_material_library", {name})));
                    }
                    for (const auto &dependency : i->second) {
                        visit(dependency);
                    }
                    active.erase(name);
                    done.insert(name);
                    order.push_back(name);
                };
                for (const auto &root : roots) {
                    visit(root);
                }
                return order;
            }
            void append_libraries(Composer &c, const std::vector<std::string> &libs) const {
                for (const auto &lib : libs) {
                    const auto &path = library_sources.at(lib);
                    if (c.libraries.insert(path).second) {
                        c.push(path, read(path));
                    }
                }
            }
            BundleScope(material::Bundle, std::shared_ptr<shader::CompilerCache>, bool engine_scope);
        };
        BundleScope::BundleScope(
            material::Bundle incoming, std::shared_ptr<shader::CompilerCache> shared_compilation, bool engine_scope) {
            compilation = std::move(shared_compilation);
            material::Bundle engine;
            // 生成片段通过 bundle 别名写入 engine；正式成员在下文显式使用 this->bundle。

            auto &bundle = engine;
#include "engine_bundle.inc"

            for (auto &[path, text] : engine.files) {
                if (!incoming.files.emplace(path, text).second) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.compiler.provider_replaces_an_engine_resource", {path})));
                }
            }
            incoming.models.push_back({"unlit", "UnlitAttributes", "engine/unlit.hlsl", {}, true});
            this->bundle = std::move(incoming);
            programs = std::make_unique<ProgramInputsIndex>(this->bundle);
            std::set<std::string> models;
            for (const auto &m : this->bundle.models) {
                if (!models.insert(m.id).second) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.compiler.duplicate_material_shading_model")));
                }
                if (!m.source.ends_with(".hlsl")) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.compiler.material_shading_model_requires_hlsl", {m.source})));
                }
                read(m.source);
            }
            for (const auto &[path, text] : this->bundle.files) {
                if (path.starts_with("lib/") && path.ends_with(".hlsl")) {
                    const auto begin = path.find_last_of('/') + 1;
                    const auto name = path.substr(begin, path.size() - begin - 5);
                    if (!library_sources.emplace(name, path).second) {
                        diagnostics::fatal("Duplicate material HLSL library symbol: " + name);
                    }
                    auto &deps = dependencies[name];
                    const auto split = name.find('_');
                    if (split == name.npos || !split) {
                        diagnostics::fatal(localization::render(qcodex::localization::message(
                            "message.compiler.material_library_needs_a_namespace", {path})));
                    }
                    check_hlsl_source(text, path, {"engine_", "unlit_", "sample_", "load_"}, name.substr(0, split + 1));
                    std::istringstream stream{std::string(text)};
                    std::string line;
                    while (std::getline(stream, line)) {
                        line = trim(line);
                        if (!line.starts_with("// requires:")) {
                            continue;
                        }
                        std::istringstream list(line.substr(12));
                        std::string dependency;
                        while (std::getline(list, dependency, ',')) {
                            if (!(dependency = trim(dependency)).empty()) {
                                deps.push_back(dependency);
                            }
                        }
                    }
                }
                if (!path.ends_with(".json") || (!path.starts_with("programs/") && !path.starts_with("engine/"))) {
                    continue;
                }
                if (path.starts_with("engine/") && !engine_scope) {
                    continue;
                }
                auto definition = parse_program(programs->declarations().at(path), path, path.starts_with("engine/"));
                if (!models.contains(definition.manifest->at("shading_model").get_string())) {
                    diagnostics::fatal(
                        localization::render(localization::message("message.compiler.unknown_material_shading_model")));
                }
                const auto key = definition.description.key;
                if (!definitions.emplace(key, std::move(definition)).second) {
                    diagnostics::fatal(localization::render(
                        localization::message("message.compiler.duplicate_material_program", {key.algorithm})));
                }
            }
        }
    } // namespace
    struct Compiler::Impl {
        struct Composition {
            std::mutex mutex;
            std::condition_variable_any ready;
            bool finished = false;
            std::shared_ptr<const MaterialProgram> program;
            std::optional<diagnostics::Failure> failure;
        };
        mutable std::mutex compositions_mutex;
        mutable std::map<ProgramKey, std::shared_ptr<Composition>> compositions;
        std::vector<std::unique_ptr<BundleScope>> scopes;
        std::map<std::string, const BundleScope *, std::less<>> owners;
        void add(material::Bundle bundle, const std::shared_ptr<shader::CompilerCache> &cache, bool engine = false) {
            auto scope = std::make_unique<BundleScope>(std::move(bundle), cache, engine);
            for (const auto &[key, value] : scope->definitions) {
                const auto [i, inserted] = owners.emplace(key.algorithm, scope.get());
                if (!inserted && i->second != scope.get()) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.compiler.material_master_has_multiple_bundle_owners", {key.algorithm})));
                }
            }
            scopes.push_back(std::move(scope));
        }
        bool owner(std::string_view algorithm,
            const BundleScope *&operation_output,
            diagnostics::Failure &operation_failure) const {
            const auto i = owners.find(algorithm);
            if (i == owners.end()) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    localization::message("message.compiler.unknown_material_master", {std::string(algorithm)})};
                return false;
            }
            operation_output = i->second;
            return true;
        }
    };
    Compiler::Compiler(material::Bundle bundle, std::shared_ptr<shader::CompilerCache> cache)
        : Compiler([&] {
              std::vector<material::Bundle> bundles;
              bundles.push_back(std::move(bundle));
              return bundles;
          }(), std::move(cache)) {}
    Compiler::Compiler(std::vector<material::Bundle> bundles, std::shared_ptr<shader::CompilerCache> cache)
        : impl(std::make_unique<Impl>()) {
        material::Bundle engine;
        engine.id = "engine.materials";
        engine.revision = "1";
        impl->add(std::move(engine), cache, true);
        for (auto &bundle : bundles) {
            impl->add(std::move(bundle), cache);
        }
    }
    Compiler::~Compiler() = default;
    Compiler::Compiler(Compiler &&) noexcept = default;
    Compiler &Compiler::operator=(Compiler &&) noexcept = default;
    std::vector<ProgramDescription> Compiler::descriptions() const {
        std::vector<ProgramDescription> out;
        std::map<ProgramKey, const MaterialDefinition *> ordered;
        for (const auto &scope : impl->scopes) {
            for (const auto &[key, d] : scope->definitions) {
                ordered.emplace(key, &d);
            }
        }
        for (const auto &[key, definition] : ordered) {
            const auto &d = *definition;
            out.push_back(d.description);
            for (const auto &v : declaration_array(*d.manifest, "program_variants")) {
                auto child = d.description;
                child.key.variant = v.at("key").get_string();
                // 与有效程序声明保持一致，变体只覆盖显式声明的字段。
                if (v.contains("source")) {
                    child.source = v.at("source").get_string();
                }
                out.push_back(std::move(child));
            }
        }
        return out;
    }
    bool Compiler::declaration_source(
        const ProgramKey &key, Source &operation_output, diagnostics::Failure &operation_failure) const {
        const BundleScope *scope;
        if (!impl->owner(key.algorithm, scope, operation_failure)) {
            return false;
        }
        const auto &owner = *scope;
        const auto found = owner.definitions.find({key.algorithm, key.program, {}});
        if (found == owner.definitions.end()) {
            operation_failure = diagnostics::Failure{
                "material_config_invalid", qcodex::localization::message("message.compiler.unknown_material_program")};
            return false;
        }
        const auto &path = found->second.manifest_path;
        const auto text = owner.read(path);
        operation_output = Source{
            std::string(text), {{path, 1, static_cast<std::uint32_t>(std::count(text.begin(), text.end(), '\n') + 1)}}};
        return true;
    }
    bool Compiler::program_source(
        const ProgramKey &key, Source &operation_output, diagnostics::Failure &operation_failure) const {
        const BundleScope *owner;
        if (!impl->owner(key.algorithm, owner, operation_failure)) {
            return false;
        }
        const auto found = owner->definitions.find({key.algorithm, key.program, {}});
        if (found == owner->definitions.end()) {
            operation_failure = {"material_config_invalid",
                localization::message("message.compiler.unknown_material_program")};
            return false;
        }
        const auto &definition = found->second;
        Declaration effective;
        if (!effective_program_manifest(*definition.manifest, key.variant, effective, operation_failure)) {
            return false;
        }
        auto path = sibling(definition.manifest_path, effective.at("source").get_string());
        const auto text = owner->read(path);
        operation_output = Source{
            std::string(text), {{std::move(path), 1, static_cast<std::uint32_t>(std::count(text.begin(), text.end(), '\n') + 1)}}};
        return true;
    }
    bool Compiler::select(std::string_view algorithm,
        std::string_view program,
        const Values &values,
        ProgramKey &operation_output,
        diagnostics::Failure &operation_failure) const {
        const BundleScope *owner;
        if (!impl->owner(algorithm, owner, operation_failure)) {
            return false;
        }
        qcodex::materials::ProgramKey validation_value;
        if (!owner->programs->select(algorithm, program, values, validation_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    bool Compiler::compose(const ProgramKey &key,
        std::shared_ptr<const MaterialProgram> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::shared_ptr<Impl::Composition> entry;
        bool owner = false;
        {
            std::lock_guard lock(impl->compositions_mutex);
            const auto [found, inserted] = impl->compositions.try_emplace(key);
            if (inserted) {
                found->second = std::make_shared<Impl::Composition>();
            }
            entry = found->second;
            owner = inserted;
        }
        if (owner) {
            // Composition is finite CPU work over immutable, already loaded sources.
            // A caller's cancellation must not invalidate another instance's program.
            MaterialProgram result_value;
            diagnostics::Failure result_failure;
            const bool result = compose_uncached(key, result_value, result_failure);
            {
                std::lock_guard lock(entry->mutex);
                if (result) {
                    entry->program = std::make_shared<const MaterialProgram>(std::move(result_value));
                } else {
                    entry->failure = std::move(result_failure);
                }
                entry->finished = true;
            }
            entry->ready.notify_all();
        }
        std::unique_lock lock(entry->mutex);
        if (!entry->ready.wait(lock, cancel, [&] {
            return entry->finished;
        })) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (entry->failure) {
            operation_failure = *entry->failure;
            return false;
        }
        operation_output = entry->program;
        return true;
    }

    /// @brief 按每个阶段的实际源码、入口和编译器身份发布不可变程序。
    static bool finish_program(const Declaration &m, MaterialProgram result, MaterialProgram &operation_output,
        diagnostics::Failure &operation_failure) {
        result.execution = detail::execution_schema(m, result);
        crypto::Sha256 hash;
        if (!crypto::Sha256::open(hash, operation_failure)) {
            return false;
        }
        const auto append = [&](std::string_view text, diagnostics::Failure &callback_failure) -> bool {
            const auto size = std::to_string(text.size()) + ":";
            if (!hash.append(std::as_bytes(std::span(size)), callback_failure)) {
                return false;
            }
            return hash.append(std::as_bytes(std::span(text)), callback_failure);
        };
        if (!append("qcodex.material.shader-interface.2", operation_failure)) {
            return false;
        }

        if (!append(shader::compiler_revision(), operation_failure)) {
            return false;
        }

        if (!append("scene-vertex-188/instance-192/signed-rigid-palette/vulkan1.3/sm6.6", operation_failure)) {
            return false;
        }

        for (const auto &phase : result.phases) {
            if (!append(phase.name, operation_failure)) {
                return false;
            }

            if (!append(phase.source.text, operation_failure)) {
                return false;
            }

            for (const auto &entry : phase.entries) {
                if (!append(entry.name, operation_failure)) {
                    return false;
                }

                if (!append(std::to_string(static_cast<int>(entry.stage)), operation_failure)) {
                    return false;
                }
            }
        }
        std::string identity;
        if (!hash.finish(identity, operation_failure)) {
            return false;
        }
        result.identity = std::move(identity);
        operation_output = std::move(result);
        return true;
    }
    bool Compiler::compose_uncached(
        const ProgramKey &key, MaterialProgram &operation_output, diagnostics::Failure &operation_failure) const {
        const BundleScope *scope;
        if (!impl->owner(key.algorithm, scope, operation_failure)) {
            return false;
        }
        const auto &owner = *scope;
        const auto canonical = owner.definitions.find({key.algorithm, key.program, {}});
        if (canonical == owner.definitions.end()) {
            operation_failure = diagnostics::Failure{
                "material_config_invalid", qcodex::localization::message("message.compiler.unknown_material_program")};
            return false;
        }
        const auto &d = canonical->second;
        Declaration m;
        if (!effective_program_manifest(*d.manifest, key.variant, m, operation_failure)) {
            return false;
        }
        if (const auto native = owner.bundle.graphics.find(key.algorithm); native != owner.bundle.graphics.end()) {
            MaterialProgram result;
            result.description = d.description;
            result.description.key = key;
            result.compilation = owner.compilation;
            result.instance_schema = detail::instance_schema(m);
            std::vector<std::pair<std::string, ParameterType>> fields;
            for (const auto &parameter : result.description.parameters) {
                fields.emplace_back(parameter.name, parameter.type);
                result.defaults[parameter.name] = parameter.default_value;
            }
            result.layouts["MaterialParams"] = layout(fields);
            for (const auto &stage : native->second) {
                Composer source;
                for (const auto &path : stage.files) {
                    source.push(path, owner.read(path));
                }
                auto &phase = result.phases.emplace_back();
                phase.name = stage.name;
                phase.source = std::move(source.source);
                for (const auto &vertex : stage.vertices) {
                    phase.entries.push_back({vertex, shader::Stage::vertex});
                }
                for (const auto &fragment : stage.fragments) {
                    phase.entries.push_back({fragment, shader::Stage::fragment});
                }
            }
            return finish_program(m, std::move(result), operation_output, operation_failure);
        }
        const auto algorithm_source_path = sibling(d.manifest_path, m.at("source").get_string());
        constexpr auto extension = ".hlsl";
        const auto libs =
            owner.libraries(declarations::builtin<std::vector<std::string>>(Declaration(declaration_array(m, "libs"))));
        const auto model = std::find_if(owner.bundle.models.begin(), owner.bundle.models.end(), [&](const auto &model) {
            return model.id == m.at("shading_model").get_string();
        });
        std::vector<std::string> reserved = {"engine_", "unlit_", "sample_", "load_"};
        for (const auto &[lib, deps] : owner.dependencies) {
            (void)deps;
            reserved.push_back(lib.substr(0, lib.find('_') + 1));
        }
        const auto source_text = owner.read(algorithm_source_path);
        std::string checked;
        if (d.manifest->contains("assembly") && !check_entry(source_text, *d.manifest, checked, operation_failure)) {
            return false;
        }
        check_hlsl_source(checked.empty() ? source_text : std::string_view(checked), algorithm_source_path, reserved);
        // 显式声明使用原有 VertexOutput 的程序保留自己的顶点变换，并共用表面求值和覆盖。
        const bool deferred_surface = declarations::builtin_optional(m, "deferred_surface", false);
        const bool default_geometry = !m.contains("vertex_entry") &&
            !declarations::builtin_optional(m, "deforms_vertices", false);
        const bool surface_response = model->surface_response && (default_geometry || deferred_surface) &&
            !declarations::builtin_optional(m, "dual_sample_inputs", false) &&
            !declarations::builtin_optional(m, "fragment_depth_output", false) &&
            declarations::builtin_optional(m, "sample_frequency", std::string("pixel")) == "pixel" &&
            declarations::builtin_optional(m, "coverage_source", std::string("opacity")) == "opacity" &&
            !m.contains("coverage");
        if (deferred_surface && !surface_response) {
            diagnostics::fatal(std::format("{} declares an incompatible deferred surface response", d.manifest_path));
        }
        MaterialProgram result;
        result.surface_response = surface_response;
        // 程序自有 ray_source 恢复其真实顶点 / 实例输入与原生着色，默认入口仅接受标准 IO。
        const bool ray_inputs = m.contains("ray_source") ||
            (declarations::builtin_optional(m, "vertex_entry", std::string("vs_main")) == "vs_main" &&
                !declarations::builtin_optional(m, "dual_sample_inputs", false) &&
                !declarations::builtin_optional(m, "material_vertex_channels", 0u) &&
                !declarations::builtin_optional(m, "material_instance_channels", 0u));
        const bool ray_geometry = ray_inputs && !declarations::builtin_optional(m, "deforms_vertices", false);
        // An independent primary may also donate raster inputs to another
        // material's processing group. That secondary entry does not replace
        // its explicitly declared ray-hit surface contract.
        // 显式程序端口与其真实顶点 / hit 来源同属 programme；模型默认仍只适用于无自有 ray_source 的入口。
        const bool program_ray_components = m.contains("ray_components_source");
        std::string ray_components_path;
        if (program_ray_components) {
            ray_components_path = sibling(d.manifest_path, m.at("ray_components_source").get_string());
            check_hlsl_source(owner.read(ray_components_path), ray_components_path, reserved);
        } else if (!m.contains("ray_source")) {
            ray_components_path = model->ray_components_source;
        }
        result.ray_components = !ray_components_path.empty();
        const bool path_screen =
            m.contains("accumulation") && m["accumulation"].contains("path_screen") && result.ray_components;
        result.ray_surface = (surface_response || !model->ray_source.empty() || m.contains("ray_source")) &&
            ray_geometry && (!m.contains("accumulation") || path_screen) &&
            declarations::builtin_optional(m, "ray_surface", false);
        result.ray_coverage = result.ray_surface ||
            ((!model->ray_source.empty() || m.contains("ray_source")) && ray_geometry &&
                declarations::builtin_optional(m, "ray_coverage", false));
        result.ray_transmission = result.ray_surface && declarations::builtin_optional(m, "ray_transmission", false);
        if (!result.ray_surface) {
            if (!ray_inputs) {
                result.ray_support_reason = std::format(
                    "Ray hit does not restore vertex entry {} with {} material vertex channels and {} instance channels",
                    declarations::builtin_optional(m, "vertex_entry", std::string("vs_main")),
                    declarations::builtin_optional(m, "material_vertex_channels", 0u),
                    declarations::builtin_optional(m, "material_instance_channels", 0u));
            } else if (m.contains("accumulation")) {
                result.ray_support_reason =
                    "The selected program requires local accumulation/resolve; no ray transport adapter consumes those outputs";
            } else if (model->ray_source.empty() && !surface_response && !m.contains("ray_source")) {
                result.ray_support_reason =
                    std::format("Shading model {} has no ray-hit response and sampling adapter", model->id);
            } else if (m.contains("coverage")) {
                result.ray_support_reason =
                    std::format("Native coverage {} in {} has no ray-candidate footprint adapter",
                        m.at("coverage").get_string(),
                        algorithm_source_path);
            } else {
                result.ray_support_reason =
                    std::format("Program {} has no verified ray-hit input and transport range", algorithm_source_path);
            }
        }
        result.conditional_surface_response = model->conditional_surface_response;
        result.compilation = owner.compilation;
        result.description = d.description;
        result.description.key = key;
        if (d.manifest->contains("assembly")) {
            validate(m, false);
            result.description.parameters = parameters(m);
        }
        result.description.source = m.at("source").get_string();
        result.instance_schema = detail::instance_schema(m);
        const bool primary_dual = declarations::builtin_optional(m, "dual_sample_inputs", false),
                   dual = primary_dual ||
            (m.contains("accumulation_contribution") &&
                declarations::builtin_optional(m["accumulation_contribution"], "dual_sample_inputs", false));
        Composer main;
        if (hlsl_fragment_identity(m)) {
            main.push("<fragment identity feature>", "#define QCODEX_FRAGMENT_IDENTITY 1");
        }
        if (declarations::builtin_optional(m, "fragment_depth_output", false)) {
            main.push("<fragment depth feature>", "#define QCODEX_FRAGMENT_DEPTH 1");
        }
        if (declarations::builtin_optional(m, "flat_normal_transform_signs", false)) {
            main.push("<normal transform signs>", "#define QCODEX_FLAT_NORMAL_TRANSFORM_SIGNS 1");
        }
        if (declarations::builtin_optional(m, "map_surface_lightmap", false)) {
            main.push("<map surface lightmap feature>", "#define QCODEX_MAP_SURFACE_LIGHTMAP 1");
        }
        if (declarations::builtin_optional(m, "map_baked_volume_sky", false)) {
            main.push("<map baked volume sky feature>", "#define QCODEX_MAP_BAKED_VOLUME_SKY 1");
        }
        const bool vertex_sky_irradiance = declarations::builtin_optional(m, "map_vertex_sky_irradiance", false);
        if (vertex_sky_irradiance) {
            main.push("<map vertex sky irradiance feature>", "#define QCODEX_MAP_VERTEX_SKY_IRRADIANCE 1");
        }
        if (declarations::builtin_optional(m, "map_reflection_probes", false)) {
            main.push("<map reflection probes feature>", "#define QCODEX_MAP_REFLECTION_PROBES 1");
        }
        main.push(std::string("render/common_scene") + extension, render::scene_shader_source(false));
        if (dual) {
            main.push(std::string("render/common_scene_dual") + extension, render::scene_shader_source(true));
        }
        const auto surface = std::string("engine/surface") + extension;
        main.push("<shared surface input>", material::surface_input_source());
        main.push(surface, owner.read(surface));
        if (dual) {
            const auto path = std::string("engine/surface_dual") + extension;
            main.push(path, owner.read(path));
        }
        // Generated accessors depend on Surface; models consume the bindings.
        main.push("<shared surface response>", material::surface_response_source());
        if (m.contains("receiver_overlay")) {
            main.push("<receiver normal overlay>", material::receiver_normal_overlay_source());
            const auto path = std::string("engine/receiver_normal_inputs") + extension;
            main.push(path, owner.read(path));
        }
        main.push("<scene surface lighting>", render::surface_lighting_source());
        main.push("<generated bindings>", hlsl_bindings(m));
        if (vertex_sky_irradiance) {
            main.push("<generated map vertex sky selection>",
                "bool material_uses_vertex_sky_irradiance() { return params.source_vertex_sky_irradiance != 0u; }");
        }
        main.push("<generated preparation bindings>", hlsl_main_preparation_bindings(m));
        owner.append_libraries(main, owner.libraries(model->hlsl_libraries));
        for (const auto &shared_source : model->hlsl_shared_sources) {
            main.push(shared_source, owner.read(shared_source));
        }
        main.push(model->source, owner.read(model->source));
        owner.append_libraries(main, libs);
        const auto vertex =
            declarations::builtin_optional(m, "vertex_entry", std::string(primary_dual ? "vs_main_dual" : "vs_main"));
        const auto fragment = declarations::builtin_optional(m, "fragment_entry", std::string("fs_main"));
        const auto wire = declarations::builtin_optional(m, "wire_fragment_entry", std::string("fs_wire"));
        if (m.contains("vertex_entry")) {
            main.push("<selected stages>",
                std::format("// vertex={} fragment={} wire={} material_vertex_channels={} deforms_vertices={}\n",
                    vertex,
                    fragment,
                    wire,
                    declarations::builtin_optional(m, "material_vertex_channels", 0u),
                    declarations::builtin_optional(m, "deforms_vertices", false)));
        }
        main.push(algorithm_source_path, owner.read(algorithm_source_path));
        if (m.contains("accumulation_contribution")) {
            // The donor consumes this primary's evaluated material. Its
            // fragment-only bindings and functions do not enter ray sources.
            owner.append_libraries(main,
                owner.libraries(declarations::builtin<std::vector<std::string>>(
                    Declaration(declaration_array(m["accumulation_contribution"], "libs")))));
        }
        if (m.contains("vertex_entry")) {
            const auto expression = m.contains("coverage")
                ? m["coverage"].get_string() + "(s)"
                : "engine_coverage(opacity, opacity_ddx, opacity_ddy, cutoff)";
            main.push("<generated coverage>",
                std::format(
                    "uint engine_material_coverage(Surface s, float opacity, float opacity_ddx, float opacity_ddy, float cutoff) {{ return {}; }}\n",
                    expression));
            const auto path = std::string("engine/surface_stage") + extension;
            main.push(path, owner.read(path));
        }
        const auto template_path = std::string("engine/surface_template") + extension;
        main.push(template_path, hlsl_surface_template(std::string(owner.read(template_path)), m));
        Phase main_phase{"main",
            std::move(main.source),
            {{vertex, shader::Stage::vertex}, {fragment, shader::Stage::fragment}, {wire, shader::Stage::fragment}}};
        if (m.contains("receiver_overlay")) {
            const auto &overlay = m.at("receiver_overlay");
            if (overlay.contains("split_smoothness_fragment")) {
                main_phase.entries.push_back({overlay.at("split_smoothness_fragment").get_string(), shader::Stage::fragment});
            }
        }
        if (m.contains("accumulation")) {
            const auto &a = m["accumulation"];
            main_phase.entries.push_back({a.at("fragment_entry").get_string(), shader::Stage::fragment});
            if (a.contains("preparation")) {
                main_phase.entries.push_back(
                    {a["preparation"]["geometry"].at("fragment_entry").get_string(), shader::Stage::fragment});
            }
        }
        if (m.contains("accumulation_contribution")) {
            const auto &a = m["accumulation_contribution"];
            main_phase.entries.push_back(
                {declarations::builtin_optional(a, "dual_sample_inputs", false) ? "vs_main_dual" : vertex,
                    shader::Stage::vertex});
            main_phase.entries.push_back({a.at("fragment_entry").get_string(), shader::Stage::fragment});
        }
        if (surface_response) {
            Composer stages;
            stages.source = std::move(main_phase.source);
            stages.push("engine/gbuffer.hlsl", owner.read("engine/gbuffer.hlsl"));
            main_phase.source = std::move(stages.source);
            main_phase.entries.push_back({"fs_gbuffer", shader::Stage::fragment});
            main_phase.entries.push_back({"fs_gbuffer_receiver", shader::Stage::fragment});
            main_phase.entries.push_back({"fs_deferred_residual", shader::Stage::fragment});
        }
        if (result.ray_coverage) {
            Composer stages;
            stages.source = main_phase.source;
            const auto fragment_bindings = hlsl_bindings(m);
            const auto bindings_at = stages.source.text.find(fragment_bindings);
            stages.source.text.replace(bindings_at, fragment_bindings.size(), hlsl_bindings(m, true));
            if (m.contains("ray_source")) {
                stages.push("render/path_common.hlsl", render::path_common_source());
                stages.push("<ray material vertex inputs>",
                    "[[vk::binding(15,3)]] ByteAddressBuffer path_material_vertices;\n");
                const auto ray_path = sibling(d.manifest_path, m.at("ray_source").get_string());
                check_hlsl_source(owner.read(ray_path), ray_path, reserved);
                stages.push("<program ray hooks>",
                    "#define QCODEX_CUSTOM_PATH_SURFACE 1\n"
                    "#define engine_path_hit_surface material_path_hit_surface\n"
                    "#define engine_path_response material_path_response\n"
                    "#define engine_path_brdf material_path_brdf\n"
                    "#define engine_path_direct material_path_direct\n"
                    "#define engine_path_back_probability material_path_back_probability\n"
                    "#define engine_path_debug material_path_debug\n");
                stages.push(ray_path, owner.read(ray_path));
            } else if (!model->ray_source.empty()) {
                stages.push(model->ray_source, owner.read(model->ray_source));
            } else {
                stages.push("<ray surface response>",
                    "float engine_path_back_probability(MaterialAttributes a) { return 0.0; }\n"
                    "float3 engine_path_debug(Surface s, MaterialAttributes a, float mode) { return engine_debug(s,a,mode); }\n"
                    "MaterialSurfaceResponse engine_path_response(Surface s, MaterialAttributes a) { return engine_response(s,a); }\n"
                    "float3 engine_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse r, float3 n, float3 v, float3 l) { return material_surface_brdf(n,v,l,r); }\n");
            }
            if (!m.contains("ray_source")) {
                stages.push("render/path_common.hlsl", render::path_common_source());
            }
            if (program_ray_components) {
                stages.push("<program ray component hooks>",
                    "#define QCODEX_PATH_COMPONENTS_AVAILABLE 1\n"
                    "#define engine_path_components_valid material_path_components_valid\n"
                    "#define engine_path_brdf_components material_path_brdf_components\n");
                stages.push(ray_components_path, owner.read(ray_components_path));
            }
            if (declarations::builtin_optional(m, "ray_camera_only", false)) {
                stages.push("<ray visibility policy>", "#define QCODEX_PATH_CAMERA_ONLY 1\n");
            }
            if (result.ray_surface) {
                const auto append_screen = [&](bool donor) {
                    auto screen = stages;
                    const std::string feature = "#define QCODEX_PATH_SCREEN 1\n#define QCODEX_PATH_DIFFUSE_DONOR " +
                        std::string(path_screen || donor ? "1" : "0") + "\n";
                    screen.source.text.insert(0, feature);
                    for (auto &segment : screen.source.segments) {
                        segment.first_line += 2;
                    }
                    screen.source.segments.insert(screen.source.segments.begin(), {"<path screen feature>", 1, 2});
                    if (result.ray_components && !program_ray_components) {
                        screen.push(ray_components_path, owner.read(ray_components_path));
                    }
                    if (path_screen) {
                        screen.push("<path screen owner>", "#define QCODEX_PATH_SCREEN_OWNER 1\n");
                        const auto path = sibling(
                            d.manifest_path, m["accumulation"]["path_screen"].at("primary_source").get_string());
                        check_hlsl_source(owner.read(path), path, reserved);
                        screen.push(path, owner.read(path));
                    }
                    screen.push("engine/path_material.hlsl", owner.read("engine/path_material.hlsl"));
                    screen.push("<end path screen hooks>",
                        "#undef QCODEX_PATH_SCREEN\n#undef QCODEX_PATH_DIFFUSE_DONOR\n"
                        "#undef QCODEX_PATH_SCREEN_OWNER\n#undef QCODEX_PATH_COMPONENTS_AVAILABLE\n"
                        "#undef QCODEX_PATH_TRANSMISSION\n#undef QCODEX_PATH_CAMERA_ONLY\n");
                    if (program_ray_components) {
                        screen.push("<end screen program component hooks>",
                            "#undef engine_path_components_valid\n#undef engine_path_brdf_components\n");
                    }
                    if (m.contains("ray_source")) {
                        screen.push("<end screen program hooks>",
                            "#undef QCODEX_CUSTOM_PATH_SURFACE\n#undef engine_path_hit_surface\n"
                            "#undef engine_path_response\n#undef engine_path_brdf\n"
                            "#undef engine_path_direct\n#undef engine_path_back_probability\n#undef engine_path_debug\n");
                    }
                    result.phases.push_back({donor ? "ray_screen_donor" : "ray_screen",
                        std::move(screen.source),
                        {{"cs_path_material", shader::Stage::compute}}});
                };
                append_screen(false);
                if (result.ray_components && m.contains("accumulation_contribution")) {
                    append_screen(true);
                }
            }
            stages.push("engine/path_material.hlsl", owner.read("engine/path_material.hlsl"));
            stages.push("<end ray family hooks>", "#undef QCODEX_PATH_TRANSMISSION\n#undef QCODEX_PATH_CAMERA_ONLY\n");
            if (program_ray_components) {
                stages.push("<end program component hooks>",
                    "#undef QCODEX_PATH_COMPONENTS_AVAILABLE\n"
                    "#undef engine_path_components_valid\n#undef engine_path_brdf_components\n");
            }
            if (m.contains("ray_source")) {
                stages.push("<end program ray hooks>",
                    "#undef QCODEX_CUSTOM_PATH_SURFACE\n#undef engine_path_hit_surface\n"
                    "#undef engine_path_response\n#undef engine_path_brdf\n"
                    "#undef engine_path_direct\n#undef engine_path_back_probability\n#undef engine_path_debug\n");
            }
            Phase ray_phase{"ray", std::move(stages.source), {}};
            if (result.ray_surface) {
                ray_phase.entries.push_back({"cs_path_material", shader::Stage::compute});
            }
            result.phases.push_back(std::move(ray_phase));
            Composer depth;
            depth.source = std::move(main_phase.source);
            depth.push("<path depth>", "void fs_path_depth(VertexOutput input) {}\n");
            main_phase.source = std::move(depth.source);
            main_phase.entries.push_back({"fs_path_depth", shader::Stage::fragment});
        }
        result.phases.push_back(std::move(main_phase));
        std::vector<std::pair<std::string, ParameterType>> ps = {
            {"engine_alpha_cutoff", {}}, {"engine_material_flags", {shader::Scalar::u32}}};
        const auto blend = m.at("blend").get_string();
        result.defaults["engine_alpha_cutoff"] =
            std::vector<float>{blend == "masked" ? declarations::builtin_optional(m, "alpha_cutoff", .5f) : -1.f};
        const auto flags =
            static_cast<std::uint32_t>(blend == "translucent" || blend == "premultiplied" || blend == "additive") |
            (static_cast<std::uint32_t>(blend == "premultiplied") << 3) |
            (static_cast<std::uint32_t>(blend == "scene_composite") << 1);
        result.defaults["engine_material_flags"] = std::vector<std::uint32_t>{flags};
        for (const auto &p : result.description.parameters) {
            ps.emplace_back(p.name, p.type);
            result.defaults[p.name] = p.default_value;
        }
        result.layouts["MaterialParams"] = layout(ps);
        auto selected_layout = [&](const Declaration &p, const char *field, const char *name) {
            const auto fields = selected_fields(m, declaration_array(p, field));
            if (!fields.empty()) {
                result.layouts[name] = layout(fields);
            }
        };
        auto base = [&] {
            Composer c;
            c.push(std::string("render/common_scene") + extension, render::scene_shader_source(false));
            c.push("<shared surface input>", material::surface_input_source());
            c.push(surface, owner.read(surface));
            return c;
        };
        const auto prepare = [&](const Declaration &p, const Declaration &bs, bool input = false) {
            return hlsl_preparation_bindings(m, p, bs, input);
        };
        const auto push_phase_source = [&](Composer &c, const std::string &path) {
            c.push(path, owner.read(path));
        };
        auto phase_source = [&](std::string name,
                                const Declaration &p,
                                const Declaration &pass,
                                const Declaration &bs,
                                bool input,
                                bool compute,
                                const std::vector<std::string> &stage_libs) {
            auto c = base();
            c.push(input ? "<generated ordinary input bindings>" : "<generated preparation bindings>",
                prepare(p, bs, input));
            owner.append_libraries(c, stage_libs);
            const auto path = sibling(d.manifest_path, pass.at("source").get_string());
            push_phase_source(c, path);
            Phase phase{std::move(name), std::move(c.source), {}};
            if (compute) {
                phase.entries.push_back({pass.at("entry").get_string(), shader::Stage::compute});
            } else {
                phase.entries.push_back({pass.at("vertex_entry").get_string(), shader::Stage::vertex});
                phase.entries.push_back({pass.at("fragment_entry").get_string(), shader::Stage::fragment});
            }
            result.phases.push_back(std::move(phase));
        };
        if (m.contains("input_preparation")) {
            const auto &p = m["input_preparation"];
            selected_layout(p, "params", "PreparationParams");
            const auto &compute = p.at("compute");
            const auto input_libs = p.contains("libs")
                ? owner.libraries(declarations::builtin<std::vector<std::string>>(Declaration(p["libs"])))
                : libs;
            phase_source("input_preparation",
                p,
                compute,
                compute.at("bindings"),
                true,
                true,
                compute.contains("libs")
                    ? owner.libraries(declarations::builtin<std::vector<std::string>>(Declaration(compute["libs"])))
                    : input_libs);
            if (p.contains("class_fullscreen")) {
                const auto &pass = p["class_fullscreen"];
                phase_source("class_fullscreen", p, pass, pass.at("bindings"), true, false, input_libs);
            }
        }
        if (m.contains("accumulation")) {
            const auto &a = m["accumulation"];
            const auto rb = hlsl_resolve_bindings(m);
            selected_layout(a, "resolve_params", "ResolveParams");
            const auto resolve_libs = a.contains("resolve_libs")
                ? owner.libraries(declarations::builtin<std::vector<std::string>>(a["resolve_libs"]))
                : libs;
            std::string prep_declarations;
            if (a.contains("preparation")) {
                const auto &p = a["preparation"];
                if (!declaration_array(p, "resolve_bindings").empty() ||
                    declarations::builtin_optional(p, "texture_view_metadata", false)) {
                    prep_declarations = prepare(p, declaration_array(p, "resolve_bindings"));
                }
                selected_layout(p, "params", "PreparationParams");
                const auto phase_libs = p.contains("libs")
                    ? owner.libraries(declarations::builtin<std::vector<std::string>>(Declaration(p["libs"])))
                    : libs;
                for (auto name : {"clear", "prefix", "surface_inputs"}) {
                    if (p.contains(name)) {
                        const auto &pass = p[name];
                        phase_source(name,
                            p,
                            pass,
                            pass.at("bindings"),
                            false,
                            true,
                            pass.contains("libs") ? owner.libraries(declarations::builtin<std::vector<std::string>>(
                                                        Declaration(pass["libs"])))
                                                  : phase_libs);
                    }
                }
                if (p.contains("background")) {
                    const auto &pass = p["background"];
                    phase_source("background", p, pass, pass.at("bindings"), false, false, phase_libs);
                }
                if (p.contains("resolve_compute")) {
                    const auto &pass = p["resolve_compute"];
                    auto c = base();
                    c.push("<generated accumulation bindings>", rb);
                    c.push("<generated resolve compute preparation bindings>", prepare(p, pass.at("bindings")));
                    owner.append_libraries(c,
                        pass.contains("libs") ? owner.libraries(declarations::builtin<std::vector<std::string>>(
                                                    Declaration(pass["libs"])))
                                              : libs);
                    const auto path = sibling(d.manifest_path, pass.at("source").get_string());
                    push_phase_source(c, path);
                    result.phases.push_back({"resolve_compute",
                        std::move(c.source),
                        {{pass.at("entry").get_string(), shader::Stage::compute}}});
                }
            }
            if (a.contains("path_screen")) {
                const auto &path = a["path_screen"];
                auto publish = base();
                publish.push("<path screen feature>", "#define QCODEX_PATH_SCREEN 1\n");
                publish.push("render/path_common.hlsl", render::path_common_source());
                const auto &p = a["preparation"];
                publish.push("<generated path publish preparation bindings>",
                    prepare(p, declaration_array(p, "accumulation_bindings")));
                const auto source_path = sibling(d.manifest_path, path.at("source").get_string());
                push_phase_source(publish, source_path);
                result.phases.push_back({"path_publish",
                    std::move(publish.source),
                    {{path.at("vertex_entry").get_string(), shader::Stage::vertex},
                        {path.at("fragment_entry").get_string(), shader::Stage::fragment}}});
            }
            auto c = base();
            c.push("<generated accumulation bindings>", rb);
            c.push("<generated resolve preparation bindings>", prep_declarations);
            owner.append_libraries(c, resolve_libs);
            const auto path = sibling(d.manifest_path, a.at("resolve_source").get_string());
            push_phase_source(c, path);
            result.phases.push_back({"resolve",
                std::move(c.source),
                {{a.at("resolve_vertex_entry").get_string(), shader::Stage::vertex},
                    {a.at("resolve_fragment_entry").get_string(), shader::Stage::fragment}}});
        }
        if (m.contains("accumulation_contribution")) {
            std::vector<std::pair<std::string, ParameterType>> fs;
            for (const auto &p : declaration_array(m["accumulation_contribution"], "uniform_params")) {
                auto type = parameter_type(p.at("type"));
                if (type.array_count) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.compiler.contribution_uniform_requires_scalar_vector_fields")};
                    return false;
                }
                fs.emplace_back(p.at("name").get_string(), type);
            }
            if (!fs.empty()) {
                result.contribution_uniform = layout(fs);
            }
        }
        // 光线覆盖把多个材质源码放进独立命名空间；预处理宏不随命名空间结束。
        // 在每个完整阶段末尾撤销本程序生成的纹理能力和阶段标识，避免污染后续材质。
        const std::string stage_scope_end =
            "#undef QCODEX_MATERIAL_RAY_STAGE\n#undef QCODEX_FRAGMENT_DEPTH\n#undef QCODEX_FRAGMENT_IDENTITY\n"
            "#undef QCODEX_MAP_SURFACE_LIGHTMAP\n#undef QCODEX_MAP_BAKED_VOLUME_SKY\n#undef QCODEX_MAP_REFLECTION_PROBES\n"
            "#undef QCODEX_MAP_VERTEX_SKY_IRRADIANCE\n"
            "#undef QCODEX_FLAT_NORMAL_TRANSFORM_SIGNS\n";
        for (auto &phase : result.phases) {
            std::string texture_scope_end = stage_scope_end;
            for (const auto &texture : declaration_array(m, "texture")) {
                const auto name = texture.at("name").get_string();
                const auto definition = std::format("#define QCODEX_TEXTURE_{} 1\n", name);
                if (phase.source.text.contains(definition)) {
                    texture_scope_end += std::format("#undef QCODEX_TEXTURE_{}\n", name);
                }
            }
            Composer scoped;
            scoped.source = std::move(phase.source);
            scoped.push("<end generated material scope>", texture_scope_end);
            phase.source = std::move(scoped.source);
        }
        return finish_program(m, std::move(result), operation_output, operation_failure);
    }
    bool Compiler::instantiate(const material::InstanceDesc &desc,
        const TextureResolver &resolve,
        Instance &operation_output,
        InstanceFailure &operation_failure,
        std::stop_token cancel) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::materials::ProgramKey selected_value;
        if (diagnostics::Failure selected_failure;
            !select(desc.algorithm, desc.program, desc.params, selected_value, selected_failure)) {
            operation_failure = InstanceError{
                InstanceErrorKind::config_invalid, desc.label + " (" + desc.algorithm + ")", selected_failure.message};
            return false;
        }
        std::shared_ptr<const qcodex::materials::MaterialProgram> composed_value;
        if (diagnostics::Failure composed_failure; !compose(selected_value, composed_value, composed_failure, cancel)) {
            if (composed_failure.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = composed_failure;
                return false;
            }
            operation_failure = InstanceError{
                InstanceErrorKind::config_invalid, desc.label + " (" + desc.algorithm + ")", composed_failure.message};
            return false;
        }
        Instance result;
        if (!detail::instantiate(std::move(composed_value), desc, resolve, result, operation_failure)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Compiler::apply_overrides(const material::InstanceDesc &desc,
        const Values &values,
        material::InstanceDesc &operation_output,
        InstanceFailure &operation_failure) const {
        const auto invalid = [&](localization::Text detail) {
            return InstanceError{
                InstanceErrorKind::config_invalid, desc.label + " (" + desc.algorithm + ")", std::move(detail)};
        };
        const BundleScope *scope_value;
        if (diagnostics::Failure scope_failure; !impl->owner(desc.algorithm, scope_value, scope_failure)) {
            operation_failure = invalid(scope_failure.message);
            return false;
        }
        const auto &owner = *scope_value;
        ProgramKey key{desc.algorithm, desc.program, {}};
        const auto found = owner.definitions.find(key);
        if (found == owner.definitions.end()) {
            operation_failure = invalid(localization::message("message.compiler.unknown_material_program"));
            return false;
        }
        const auto &definition = found->second;
        if (definition.manifest->contains("assembly")) {
            diagnostics::Failure failure;
            Declaration effective;
            if (!select(desc.algorithm, desc.program, desc.params, key, failure) ||
                !effective_program_manifest(*definition.manifest, key.variant, effective, failure)) {
                operation_failure = invalid(failure.message);
                return false;
            }
            return detail::apply_overrides(parameters(effective), desc, values, operation_output, operation_failure);
        }
        return detail::apply_overrides(
            definition.description.parameters, desc, values, operation_output, operation_failure);
    }
    bool Compiler::render_instance(const material::InstanceDesc &desc,
        const TextureResolver &resolve,
        ResolvedInstance &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        qcodex::materials::Instance value_value;
        qcodex::materials::InstanceFailure value_failure;
        const bool value = instantiate(desc, resolve, value_value, value_failure, cancel);
        if (value) {
            operation_output = ResolvedInstance{std::move(value_value), {}};
            return true;
        }
        if (const auto *failure = std::get_if<diagnostics::Failure>(&value_failure)) {
            operation_failure = *failure;
            return false;
        }
        const auto issue = std::get<InstanceError>(value_failure);
        material::InstanceDesc fallback;
        fallback.algorithm = "engine.error";
        fallback.label = desc.label;
        qcodex::materials::Instance fallback_instance;
        if (qcodex::materials::InstanceFailure fallback_instance_failure;
            !instantiate(fallback, resolve, fallback_instance, fallback_instance_failure, cancel)) {
            operation_failure = qcodex::materials::instance_failure(fallback_instance_failure);
            return false;
        }
        operation_output = ResolvedInstance{std::move(fallback_instance), issue};
        return true;
    }
    bool MaterialProgram::validate_reflection(
        const shader::Artifact &artifact, diagnostics::Failure &operation_failure) const {
        for (const auto &resource : artifact.reflection.resources) {
            const auto name = resource.name == "params" ? "MaterialParams"
                : resource.name == "resolve_params"     ? "ResolveParams"
                : resource.name == "preparation_params" ? "PreparationParams"
                                                        : "";
            if (!*name) {
                continue;
            }
            const auto i = layouts.find(name);
            const Layout *declared = i == layouts.end() ? nullptr : &i->second;
            if (std::string_view(name) == "PreparationParams" && contribution_uniform) {
                declared = &*contribution_uniform;
            }
            if (!declared || !resource.layout) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message("message.compiler.missing_declared_reflected_material_layout")};
                return false;
            }
            const auto &layout = *declared;
            const auto &type = *resource.layout;
            if (type.members.size() != layout.fields.size() || type.size != layout.size) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message(
                        "message.compiler.material_struct_differs_from_reflected_shader", {std::string(name)})};
                return false;
            }
            for (std::size_t j = 0; j < layout.fields.size(); ++j) {
                const auto &f = layout.fields[j];
                const auto &r = type.members[j];
                auto t = r.type;
                if (f.type.array_count) {
                    if (!t || t->kind != shader::TypeKind::array || t->stride != 16 ||
                        t->array_count != f.type.array_count) {
                        operation_failure = diagnostics::Failure{"material_config_invalid",
                            qcodex::localization::message(
                                "message.compiler.material_array_differs_from_reflected_shader")};
                        return false;
                    }
                    t = t->element;
                }
                if (!t || r.name != f.name || r.offset != f.offset || t->scalar != f.type.scalar ||
                    t->rows != f.type.lanes) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.compiler.material_member_differs_from_reflected_shader", {f.name})};
                    return false;
                }
            }
        }

        return true;
    }
    bool MaterialProgram::compile(std::vector<shader::SharedArtifact> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        std::vector<shader::Request> requests;
        for (const auto &phase : phases) {
            if (cancel.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto source = std::make_shared<const std::string>(phase.source.text);
            std::set<std::pair<std::string, shader::Stage>> entries;
            for (const auto &entry : phase.entries) {
                if (!entries.emplace(entry.name, entry.stage).second) {
                    continue;
                }
                auto unit = render::scene_entry_source(source, entry.name, entry.stage);
                requests.emplace_back(description.key.algorithm + "/" + phase.name, unit, entry.name, entry.stage);
            }
        }
        std::vector<shader::SharedArtifact> artifacts;
        if (compilation) {
            if (!compilation->compile_many(requests, artifacts, operation_failure, cancel)) {
                return false;
            }
        } else {
            for (const auto &request : requests) {
                shader::Artifact artifact;
                if (!shader::compile(request, artifact, operation_failure, cancel)) {
                    return false;
                }
                artifacts.push_back(std::make_shared<const shader::Artifact>(std::move(artifact)));
            }
        }
        for (const auto &artifact : artifacts) {
            if (!validate_reflection(*artifact, operation_failure)) {
                return false;
            }
        }
        operation_output = std::move(artifacts);
        return true;
    }
} // namespace qcodex::materials

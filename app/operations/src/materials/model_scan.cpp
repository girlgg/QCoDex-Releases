#include <qcodex/application/materials.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/database/records.hpp>
#include <qcodex/application/notification.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/file_lock.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <set>
#include <atomic>

namespace qcodex::application {
    namespace model_census {
        using Clock = std::chrono::steady_clock;
        /// @brief 固定模型输入的完整身份；显示名称不参与续扫判定。
        struct Input {
            std::string provider, family, version, adapter, reader, catalog, source, asset, path, revision, type;
            std::uint64_t generation = 0, ordinal = 0;
            std::optional<std::string> observation, native_key, object;
            asset::ProviderPayload payload;
        };
        Input input(const asset::AssetRef &ref) {
            return {ref.identity.provider_id,
                ref.identity.family_id,
                ref.identity.format_version,
                ref.adapter_revision,
                ref.reader_revision,
                ref.catalog_id,
                ref.source_id,
                ref.asset_id,
                io::path_scope(ref.source_path),
                ref.source_revision,
                ref.type_id,
                ref.source_generation,
                ref.ordinal,
                ref.source_observation,
                ref.native_key,
                ref.object_key,
                ref.payload};
        }
        /// @brief 每次查询使用短事务并核验固定目录修订，慢 I/O 不占用数据库读事务。
        class References final : public catalog::IReferences {
        public:
            References(const catalog::Service &catalog,
                const source::SourceContext &source,
                std::string revision,
                std::stop_token stop)
                : catalog(catalog), source(source), revision(std::move(revision)), stop(stop) {}
            bool view(catalog::ReadSession &output, diagnostics::Failure &failure) const {
                std::string current;
                if (!catalog.read_session(source, output, failure, stop) ||
                    !output.reference_revision(current, failure)) {
                    return false;
                }
                if (current != revision) {
                    failure = {"source_changed", "Catalog changed during model material census"};
                    return false;
                }
                return true;
            }
            bool reference_revision(std::string &output, diagnostics::Failure &failure) const override {
                catalog::ReadSession session;
                if (!view(session, failure)) {
                    return false;
                }
                output = revision;
                return true;
            }
            bool query(catalog::CatalogPage &output,
                diagnostics::Failure &failure,
                const catalog::CatalogQuery &request) const override {
                catalog::ReadSession session;
                return view(session, failure) && session.query(output, failure, request);
            }
            bool reference_window(const std::filesystem::path &directory,
                std::string_view type,
                std::string_view domain,
                std::span<const catalog::ReferenceKey> keys,
                std::uint32_t limit,
                std::vector<std::vector<asset::AssetRef>> &rows,
                diagnostics::Failure &failure) const override {
                catalog::ReadSession session;
                return view(session, failure) &&
                    session.reference_window(directory, type, domain, keys, limit, rows, failure);
            }
            bool match_direct_names(const std::filesystem::path &directory,
                std::string_view type,
                std::uint64_t (*hash_name)(std::string_view),
                std::uint64_t key,
                std::vector<std::string> &ids,
                diagnostics::Failure &failure) const override {
                catalog::ReadSession session;
                return view(session, failure) &&
                    session.match_direct_names(directory, type, hash_name, key, ids, failure);
            }
            bool reference(std::string_view id, asset::AssetRef &output, diagnostics::Failure &failure) const override {
                catalog::ReadSession session;
                return view(session, failure) && session.reference(id, output, failure);
            }
            bool verify_references(
                std::span<const asset::AssetRef> batch, diagnostics::Failure &failure) const override {
                catalog::ReadSession session;
                return view(session, failure) && session.verify_references(batch, failure);
            }
            bool asset(
                std::string_view id, catalog::CatalogEntry &output, diagnostics::Failure &failure) const override {
                catalog::ReadSession session;
                return view(session, failure) && session.asset(id, output, failure);
            }

        private:
            const catalog::Service &catalog;
            const source::SourceContext &source;
            std::string revision;
            std::stop_token stop;
        };
        struct Issue {
            std::string severity, stage, code, behavior, reason;
        };
        /// @brief 共享原生材质的支持投影；执行输入仍未检查，不保存私有 packet。
        struct Material {
            std::uint64_t index = 0, occurrences = 0;
            std::string key, support = "not_checked", algorithm, program, variant, rule_id;
            bool program_selected = false;
            std::optional<std::uint32_t> technique;
            std::string source_preparation = "not_requested";
            std::vector<Issue> issues;
        };
        struct Slot {
            std::uint32_t slot = 0;
            std::optional<std::uint32_t> material;
            std::string code, message;
        };
        struct Lod {
            std::uint32_t first = 0, count = 0;
        };
        struct Model {
            std::string asset, key, name, code, message;
            std::vector<Lod> lods;
            std::vector<Slot> slots;
        };
        struct Observation {
            std::string path;
            std::optional<std::string> revision;
            bool exists = false;
            std::int64_t directory_time = 0;
            bool operator==(const Observation &) const = default;
        };
        /// @brief 一次来源组的原子检查点；仅发布已核验租约的完整关系。
        struct Batch {
            std::string schema = "qcodex.model-material-batch/2", executable, catalog_revision;
            std::vector<Input> inputs;
            std::vector<Observation> observations;
            std::vector<Material> materials;
            std::vector<Model> models;
            std::string code, message;
            double seconds = 0;
            bool resumable = false;
        };
        struct Group {
            std::vector<asset::AssetRef> refs;
            std::vector<std::string> names;
            std::filesystem::path checkpoint;
        };
        template<class T> bool encode(const T &value, std::string &output, diagnostics::Failure &failure) {
            const auto error = glz::write<serialization::JsonWriteOptions{}>(value, output);
            if (error) {
                failure = {"invalid_content", glz::format_error(error, output)};
                return false;
            }
            return true;
        }
        template<class T> bool write(const std::filesystem::path &path, const T &value, diagnostics::Failure &failure) {
            std::string text;
            return encode(value, text, failure) &&
                io::publish_atomically(path, std::as_bytes(std::span(text.data(), text.size())), failure);
        }
        bool observe(const std::filesystem::path &path, Observation &output, diagnostics::Failure &failure) {
            Observation value;
            value.path = io::path_scope(path);
            std::error_code error;
            value.exists = std::filesystem::exists(path, error);
            if (error) {
                failure = {"io_error", error.message()};
                return false;
            }
            if (value.exists) {
                if (std::filesystem::is_directory(path, error)) {
                    value.directory_time = std::filesystem::last_write_time(path, error).time_since_epoch().count();
                } else {
                    io::ReadOnlyFile file;
                    if (!io::ReadOnlyFile::open(path, file, failure)) {
                        return false;
                    }
                    value.revision = file.opened_observation().revision_key();
                    if (!value.revision || !file.verify(failure)) {
                        return false;
                    }
                }
                if (error) {
                    failure = {"io_error", error.message()};
                    return false;
                }
            }
            output = std::move(value);
            return true;
        }
        /** @brief 续扫重新取得全部文件 lease；成员观察和文件保护持续覆盖报告发布边界。 */
        class CheckpointLease final : public asset::ISourceLease {
        public:
            std::vector<io::ReadOnlyFile> files;
            std::vector<Observation> membership;
            bool verify(diagnostics::Failure &failure) const override {
                for (const auto &file : files) {
                    if (!file.verify(failure)) {
                        return false;
                    }
                }
                for (const auto &expected : membership) {
                    std::filesystem::path path;
                    Observation current;
                    if (!io::decode_path(expected.path, path, failure) || !observe(path, current, failure)) {
                        return false;
                    }
                    if (current != expected) {
                        failure = {"source_changed", "Census dependency membership changed"};
                        return false;
                    }
                }
                return true;
            }
        };
        bool rebind(const Batch &batch, std::shared_ptr<const asset::ISourceLease> &output) {
            if (!batch.resumable || batch.observations.empty()) {
                return false;
            }
            auto lease = std::make_shared<CheckpointLease>();
            diagnostics::Failure failure;
            for (const auto &before : batch.observations) {
                std::filesystem::path path;
                if (!io::decode_path(before.path, path, failure)) {
                    return false;
                }
                if (before.revision) {
                    io::ReadOnlyFile file;
                    if (!io::ReadOnlyFile::open(path, file, failure) ||
                        file.opened_observation().revision_key() != before.revision) {
                        return false;
                    }
                    lease->files.push_back(std::move(file));
                } else {
                    lease->membership.push_back(before);
                }
            }
            if (!lease->verify(failure)) {
                return false;
            }
            output = std::move(lease);
            return true;
        }
        bool restore(const Group &group,
            std::string_view executable,
            std::string_view catalog_revision,
            Batch &output,
            std::shared_ptr<const asset::ISourceLease> &lease) {
            std::ifstream file(group.checkpoint, std::ios::binary);
            if (!file) {
                return false;
            }
            const std::string text((std::istreambuf_iterator<char>(file)), {});
            Batch batch;
            if (glz::read_json(batch, text) || batch.schema != "qcodex.model-material-batch/2" ||
                batch.executable != executable || batch.catalog_revision != catalog_revision ||
                batch.inputs.size() != group.refs.size()) {
                return false;
            }
            diagnostics::Failure failure;
            std::vector<Input> expected;
            for (const auto &ref : group.refs) {
                expected.push_back(input(ref));
            }
            std::string actual_text, expected_text;
            if (!encode(batch.inputs, actual_text, failure) || !encode(expected, expected_text, failure) ||
                actual_text != expected_text || !rebind(batch, lease)) {
                return false;
            }
            output = std::move(batch);
            return true;
        }
        void scan(const assets::SourceService &sources,
            const materials::Compiler &compiler,
            const source::SourceContext &source,
            const Group &group,
            const References &references,
            asset::IModelMaterialsReader *prepared,
            const std::string &executable,
            const std::string &catalog_revision,
            Batch &output,
            std::shared_ptr<const asset::ISourceLease> &lease,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto started = Clock::now();
            Batch batch;
            batch.executable = executable;
            batch.catalog_revision = catalog_revision;
            for (const auto &ref : group.refs) {
                batch.inputs.push_back(input(ref));
            }
            asset::ModelMaterialBatch data;
            if (!sources.model_materials(source, group.refs, data, failure, stop, &references, prepared)) {
                batch.code = failure.code;
                batch.message = localization::render(failure.message, "en");
                batch.seconds = std::chrono::duration<double>(Clock::now() - started).count();
                output = std::move(batch);
                return;
            }
            for (std::size_t n = 0; n < data.appearance.materials.size(); ++n) {
                const auto &raw = data.appearance.materials[n];
                Material material;
                material.index = n;
                material.key = raw.logical_key;
                if (raw.adaptation && raw.adaptation->selected < raw.adaptation->candidates.size()) {
                    const auto &selected = raw.adaptation->candidates[raw.adaptation->selected];
                    material.technique = selected.technique;
                    if (selected.support.checked) {
                        material.support = material::support_level_name(selected.support.level);
                    }
                    if (selected.instance) {
                        material.algorithm = selected.instance->algorithm;
                        material.program = selected.instance->program;
                        material.rule_id = selected.instance->matched ? selected.instance->matched->rule_id : "";
                        materials::ProgramKey key;
                        diagnostics::Failure selection_failure;
                        if (compiler.select(material.algorithm,
                                material.program,
                                selected.instance->params,
                                key,
                                selection_failure)) {
                            material.variant = key.variant;
                            material.program_selected = true;
                        } else {
                            material.issues.push_back({"error",
                                "selection",
                                selection_failure.code,
                                "program_variant",
                                localization::render(selection_failure.message, "en")});
                        }
                    }
                    switch (selected.source_preparation) {
                    case asset::MaterialSourcePreparation::ready:
                        material.source_preparation = "ready";
                        break;
                    case asset::MaterialSourcePreparation::unavailable:
                        material.source_preparation = "unavailable";
                        break;
                    case asset::MaterialSourcePreparation::not_requested:
                        if (selected.instance) {
                            material.source_preparation = "declarations_only";
                        }
                        break;
                    }
                    for (const auto &issue : selected.support.issues) {
                        material.issues.push_back(
                            {issue.severity == material::IssueSeverity::error ? "error" : "warning",
                                issue.stage,
                                issue.code,
                                issue.behavior,
                                localization::render(issue.reason, "en")});
                    }
                    if (selected.diagnostic &&
                        selected.source_preparation == asset::MaterialSourcePreparation::unavailable &&
                        std::ranges::none_of(selected.support.issues, [&](const auto &issue) {
                        return issue.code == selected.diagnostic->code && issue.reason == selected.diagnostic->message;
                    })) {
                        material.issues.push_back({"error",
                            "source",
                            selected.diagnostic->code,
                            "source_preparation",
                            localization::render(selected.diagnostic->message, "en")});
                    }
                }
                for (const auto &diagnostic : raw.diagnostics) {
                    const auto reason = localization::render(diagnostic.message, "en");
                    if (std::ranges::any_of(material.issues, [&](const auto &issue) {
                        return issue.code == diagnostic.code && issue.reason == reason;
                    })) {
                        continue;
                    }
                    material.issues.push_back({"warning", "native", diagnostic.code, "material", reason});
                }
                batch.materials.push_back(std::move(material));
            }
            for (std::size_t n = 0; n < data.models.size(); ++n) {
                const auto &declaration = data.models[n];
                Model model;
                model.asset = declaration.asset.asset_id;
                model.key = declaration.asset.native_key.value_or("");
                model.name = group.names[n];
                if (declaration.error) {
                    model.code = declaration.error->code;
                    model.message = localization::render(declaration.error->message, "en");
                }
                for (const auto &lod : declaration.lods) {
                    model.lods.push_back({lod.surface_start, lod.surface_count});
                }
                for (std::uint32_t index = 0; index < declaration.slot_count; ++index) {
                    const auto &binding = data.appearance.model_slots.at(declaration.first_slot + index);
                    Slot slot;
                    slot.slot = index;
                    slot.material = binding.material;
                    if (binding.diagnostic) {
                        slot.code = binding.diagnostic->code;
                        slot.message = localization::render(binding.diagnostic->message, "en");
                    }
                    if (slot.material) {
                        ++batch.materials.at(*slot.material).occurrences;
                    }
                    model.slots.push_back(std::move(slot));
                }
                batch.models.push_back(std::move(model));
            }
            std::set<std::filesystem::path> paths;
            for (const auto &component : data.components) {
                paths.insert(component.path);
                paths.insert(component.path.parent_path());
            }
            for (const auto &member : data.membership) {
                paths.insert(member.path);
            }
            paths.insert(data.path);
            // 未检查的来源输入可能位于缺失的离线缓存，不能仅凭已打开文件复用旧失败。
            batch.resumable = std::ranges::none_of(batch.materials, [](const auto &material) {
                return material.support == "not_checked" || material.source_preparation == "unavailable";
            });
            for (const auto &path : paths) {
                Observation observation;
                if (!observe(path, observation, failure)) {
                    batch.resumable = false;
                    break;
                }
                batch.observations.push_back(std::move(observation));
            }
            std::string current;
            if (!data.lease || !data.lease->verify(failure) || !references.reference_revision(current, failure)) {
                batch.models.clear();
                batch.materials.clear();
                batch.resumable = false;
                batch.code = failure.code.empty() ? "source_changed" : failure.code;
                batch.message = localization::render(failure.message, "en");
            }
            if (batch.code.empty()) {
                lease = data.lease;
            }
            batch.seconds = std::chrono::duration<double>(Clock::now() - started).count();
            output = std::move(batch);
        }
    }
}
namespace qcodex::application {
    namespace model_census {
        struct Problem {
            std::string severity, stage, code, behavior, reason, support, algorithm, program, variant;
            std::optional<std::uint32_t> technique;
            std::uint64_t materials = 0, occurrences = 0;
            std::vector<std::string> examples;
        };
        struct Summary {
            std::string schema = "qcodex.model-material-census/1";
            catalog::CatalogStatus catalog;
            MaterialScanTotals totals;
            std::uint64_t batches = 0, physical_sources = 0, completed_batches = 0, reused_batches = 0;
            std::uint64_t declared_slots = 0, unbound_slots = 0, empty_models = 0;
            std::map<std::string, std::uint64_t> material_support, model_failures, slot_failures;
            /// @brief 已取得材质的共享来源准备与程序选择计数；不推断图像、顶点或 GPU 就绪。
            std::map<std::string, std::uint64_t> material_source_preparation, source_preparation_occurrences;
            std::map<std::string, std::uint64_t> program_recognition, program_recognition_occurrences;
            std::vector<Problem> problems;
            double wall_seconds = 0, batch_seconds = 0;
            std::string material_identity_scope = "primary_source_revision_object_and_native_material_view";
            std::string selection = "all_registered_models";
            std::string relationship_scope = "all_declared_model_material_slots_and_lod_ranges";
            std::string support_scope = "native_program_selection_and_material_parameters_only";
            std::string vertex_inputs = "not_checked", instance_inputs = "not_checked", images = "not_read",
                        compilation = "not_requested", gpu = "not_requested", visual = "not_requested";
            std::string raster_validation = "not_checked", path_tracing = "not_checked", denoising = "not_requested";
            std::map<std::string, std::uint64_t> models_by_directory;
            std::vector<materials::ProgramKey> selected_programs;
            std::uint64_t compiled_programs = 0, compilation_failures = 0;
            std::map<std::string, std::string> compilation_errors;
        };
        void consume(
            const Batch &batch, const Group &group, Summary &summary, std::map<std::string, Problem> &problems) {
            ++summary.completed_batches;
            summary.batch_seconds += batch.seconds;
            summary.totals.scanned_sources += group.refs.size();
            if (!batch.code.empty()) {
                summary.totals.failed_sources += group.refs.size();
                summary.model_failures[batch.code] += group.refs.size();
                summary.totals.statuses["read_failed"] += group.refs.size();
                return;
            }
            summary.totals.unique_materials += batch.materials.size();
            // 扫描槽位时同步保留首个反向位置，避免为每个问题再次遍历整包模型。
            std::vector<const Model *> owners(batch.materials.size());
            for (const auto &model : batch.models) {
                if (!model.code.empty()) {
                    ++summary.totals.failed_sources;
                    ++summary.totals.statuses["read_failed"];
                    ++summary.model_failures[model.code];
                    continue;
                }
                bool incomplete = model.slots.empty();
                if (model.slots.empty()) {
                    ++summary.empty_models;
                }
                summary.declared_slots += model.slots.size();
                for (const auto &slot : model.slots) {
                    if (!slot.material) {
                        ++summary.unbound_slots;
                        incomplete = true;
                    } else {
                        const auto &material = batch.materials.at(*slot.material);
                        if (!owners[*slot.material]) {
                            owners[*slot.material] = &model;
                        }
                        if (material.support == "not_checked" || !material.program_selected) {
                            incomplete = true;
                        }
                    }
                    if (!slot.code.empty()) {
                        ++summary.slot_failures[slot.code];
                    }
                }
                summary.totals.incomplete_sources += incomplete ? 1 : 0;
                ++summary.totals.statuses[incomplete ? "incomplete_bindings" : "relationships_read"];
            }
            for (const auto &material : batch.materials) {
                const bool has_error = std::ranges::any_of(material.issues, [](const auto &issue) {
                    return issue.severity == "error";
                });
                if (has_error) {
                    std::set<std::string> codes, stages;
                    for (const auto &issue : material.issues) {
                        if (issue.severity == "error") {
                            codes.insert(issue.code);
                            stages.insert(issue.stage);
                        }
                    }
                    for (const auto &code : codes) {
                        ++summary.totals.error_codes[code];
                    }
                    for (const auto &stage : stages) {
                        ++summary.totals.failure_stages[stage];
                    }
                }
                summary.totals.error_materials += has_error ? 1 : 0;
                summary.totals.error_occurrences += has_error ? material.occurrences : 0;
                ++summary.material_source_preparation[material.source_preparation];
                summary.source_preparation_occurrences[material.source_preparation] += material.occurrences;
                const auto recognition = material.program_selected ? "selected" : "not_selected";
                ++summary.program_recognition[recognition];
                summary.program_recognition_occurrences[recognition] += material.occurrences;
                ++summary.material_support[material.support];
                summary.totals.support_occurrences[material.support] += material.occurrences;
                summary.totals.material_occurrences += material.occurrences;
                for (const auto &issue : material.issues) {
                    Problem problem{issue.severity,
                        issue.stage,
                        issue.code,
                        issue.behavior,
                        issue.reason,
                        material.support,
                        material.algorithm,
                        material.program,
                        material.variant,
                        material.technique};
                    std::string key;
                    diagnostics::Failure failure;
                    if (!encode(problem, key, failure)) {
                        continue;
                    }
                    auto [found, fresh] = problems.try_emplace(key, std::move(problem));
                    ++found->second.materials;
                    found->second.occurrences += material.occurrences;
                    if (found->second.examples.size() < 5) {
                        std::string example = io::path_scope(group.checkpoint.filename()) +
                            ":material=" + std::to_string(material.index) + ":key=" + material.key;
                        if (const auto *owner = owners.at(material.index)) {
                            const auto slot = std::ranges::find(owner->slots, material.index, &Slot::material)->slot;
                            example += ":asset=" + owner->asset + ":slot=" + std::to_string(slot);
                            for (std::size_t lod = 0; lod < owner->lods.size(); ++lod) {
                                const auto &range = owner->lods[lod];
                                if (slot >= range.first && slot - range.first < range.count) {
                                    example += ":lod=" + std::to_string(lod);
                                    break;
                                }
                            }
                        }
                        found->second.examples.push_back(std::move(example));
                    }
                }
            }
        }
        bool markdown(const std::filesystem::path &path, const Summary &summary, diagnostics::Failure &failure) {
            std::ostringstream text;
            text << "# 全模型材质普查\n\n"
                 << "选择范围：`" << summary.selection << "`。\n\n"
                 << "范围：当前已登记目录内的模型来源记录；同键不同来源分别保留。目录完整性 `"
                 << (summary.catalog.complete ? "true" : "false") << "`，full_scan `"
                 << (summary.catalog.full_scan ? "true" : "false") << "`，freshness `" << summary.catalog.freshness
                 << "`。这不证明整个安装的资源发现已经完整。\n\n"
                 << "模型分母 " << summary.totals.sources << "，已处理 " << summary.totals.scanned_sources
                 << "，读取失败 " << summary.totals.failed_sources << "，未处理 " << summary.totals.unattempted_sources
                 << "。来源批次 " << summary.completed_batches << "/" << summary.batches << "。\n\n"
                 << "声明材质槽 " << summary.declared_slots << "，未绑定 " << summary.unbound_slots << "，无槽模型 "
                 << summary.empty_models << "。来源区分的原生材质 " << summary.totals.unique_materials
                 << "，槽位出现次数 " << summary.totals.material_occurrences << "。\n\n"
                 << "| 原生支持状态 | 来源区分材质 | 槽位出现次数 |\n|---|---:|---:|\n";
            for (const auto state :
                {"complete", "partial_previewable", "partial_blocked", "unresolved", "not_checked"}) {
                const auto count = summary.material_support.find(state);
                const auto occurrences = summary.totals.support_occurrences.find(state);
                text << "| " << state << " | " << (count == summary.material_support.end() ? 0 : count->second) << " | "
                     << (occurrences == summary.totals.support_occurrences.end() ? 0 : occurrences->second) << " |\n";
            }
            text << "\n| 原生来源准备 | 来源区分材质 | 槽位出现 |\n|---|---:|---:|\n";
            for (const auto &[state, count] : summary.material_source_preparation) {
                text << "| " << state << " | " << count << " | " << summary.source_preparation_occurrences.at(state)
                     << " |\n";
            }
            text << "\n| 产品程序选择 | 来源区分材质 | 槽位出现 |\n|---|---:|---:|\n";
            for (const auto &[state, count] : summary.program_recognition) {
                text << "| " << state << " | " << count << " | " << summary.program_recognition_occurrences.at(state)
                     << " |\n";
            }
            text
                << "\n四类仅沿共享原生材质准备链判断程序选择和材质参数。关系扫描阶段不验证顶点绑定、实例输入、图像可用性、编译、GPU 或视觉；程序编译结果由后续独立阶段记录。"
                << "declarations_only 仅表示已按原生声明组装程序候选。未读到材质的失败模型不归入未解决材质。全部 LOD 的声明槽和绑定范围保留在批次 JSON；未读取几何载荷或解码像素。\n\n"
                << "墙钟 " << summary.wall_seconds << " 秒；来源批次累计 " << summary.batch_seconds
                << " 秒。复用检查点 " << summary.reused_batches << "。\n\n## 读取问题\n\n";
            for (const auto &[code, count] : summary.model_failures) {
                text << "- `" << code << "`：" << count << " 个模型。\n";
            }
            for (const auto &[code, count] : summary.slot_failures) {
                text << "- 槽 `" << code << "`：" << count << " 次。\n";
            }
            text
                << "\n## 主要材质问题与修复优先级\n\n"
                << "优先处理阻断原生程序解释或输入准备且出现次数高的问题，再补齐可预览路径中未实现的行为。以下均为真实 warning/error，未猜测未知算法。\n\n";
            for (const auto &problem : summary.problems) {
                text << "- `" << problem.program << "` technique "
                     << (problem.technique ? std::to_string(*problem.technique) : "not_selected") << " / `"
                     << problem.code << "`：" << problem.materials << " 个材质，" << problem.occurrences
                     << " 次槽位出现。" << problem.reason << "\n";
                if (!problem.examples.empty()) {
                    text << "  代表：`" << problem.examples.front() << "`。\n";
                }
            }
            text << "\n## 程序编译与执行范围\n\n实际选中程序变体 " << summary.selected_programs.size() << "，编译成功 "
                 << summary.compiled_programs << "，失败 " << summary.compilation_failures << "，阶段 `"
                 << summary.compilation << "`。编译不证明顶点、实例、图像或 GPU 输入可用。"
                 << "光栅、路径追踪和降噪实际执行均未检查。\n\n";
            for (const auto &[directory, count] : summary.models_by_directory) {
                text << "- 目录 `" << directory << "`：" << count << " 个模型来源记录。\n";
            }
            for (const auto &[program, message] : summary.compilation_errors) {
                text << "- 编译 `" << program << "`：" << message << "\n";
            }
            const auto result = text.str();
            return io::publish_atomically(path, std::as_bytes(std::span(result.data(), result.size())), failure);
        }
    }
    bool scan_model_materials(const ScanProgressSink &progress,
        const catalog::Service &catalog,
        const assets::SourceService &sources,
        const materials::Compiler &compiler,
        jobs::Executor &executor,
        const source::SourceContext &source,
        std::span<const std::string> types,
        const MaterialScanRequest &request,
        ScanReport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace model_census;
        if (types.empty() || !request.preview_assets.empty() || !request.documents.empty() ||
            !request.compare_directory.empty()) {
            failure = {"invalid_arguments", "Model census requires declared model types and its own report directory"};
            return false;
        }
        const auto started = Clock::now();
        std::error_code error;
        std::filesystem::create_directories(request.output_directory / "batches", error);
        if (error) {
            failure = {"io_error", error.message()};
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(
                request.output_directory / "scan.lock", lock, failure, stop, io::LockPolicy::try_once)) {
            return false;
        }
        std::wstring executable_path(32768, L'\0');
        const auto length = GetModuleFileNameW(nullptr, executable_path.data(), DWORD(executable_path.size()));
        if (!length || length >= executable_path.size()) {
            failure = {"io_error", "Cannot resolve census executable"};
            return false;
        }
        executable_path.resize(length);
        io::ReadOnlyFile executable_file;
        if (!io::ReadOnlyFile::open(executable_path, executable_file, failure)) {
            return false;
        }
        const auto executable = executable_file.opened_observation().revision_key();
        if (!executable) {
            failure = {"source_changed", "Executable has no reusable revision identity"};
            return false;
        }
        std::stop_source cancellation;
        std::stop_callback external_cancel(stop, [&] {
            cancellation.request_stop();
        });
        const auto notification = NotificationCenter::begin("全模型材质普查", {.cancel = [cancellation]() mutable {
            cancellation.request_stop();
        }});
        stop = cancellation.get_token();
        notification.update({.detail = localization::Text("固定已登记模型目录")});
        const auto fail = [&]() {
            if (stop.stop_requested()) {
                notification.finish({.cancelled = true});
            } else {
                notification.finish({.failure = failure});
            }
            return false;
        };
        Summary summary;
        summary.totals.geometry_scope = "not_collected_native_material_census";
        std::string revision, catalog_revision;
        std::map<std::string, Group> grouped;
        {
            catalog::ReadSession session;
            if (!catalog.read_session(source, session, failure, stop) ||
                !session.reference_revision(revision, failure)) {
                return fail();
            }
            database::DefinitionInputs inputs;
            std::string definition_revision;
            if (!session.definition_revision(definition_revision, inputs, failure)) {
                return fail();
            }
            catalog_revision = std::to_string(inputs.version) + ":" + std::to_string(inputs.catalog_revision);
            catalog::CatalogQuery query;
            query.source_id = request.source_id;
            query.type_ids.assign(types.begin(), types.end());
            query.limit = 1000;
            query.include_summary = true;
            const auto append = [&](const catalog::CatalogEntry &entry) {
                const auto &ref = entry.ref;
                auto &group = grouped[ref.source_id + ":" + ref.object_key.value_or("")];
                group.refs.push_back(ref);
                group.names.push_back(entry.name);
                ++summary.totals.sources;
                ++summary.models_by_directory[io::path_scope(ref.source_path.parent_path())];
            };
            if (!request.assets.empty()) {
                query.count_only = true;
                catalog::CatalogPage status;
                if (!session.query(status, failure, query)) {
                    return fail();
                }
                summary.catalog = status.status;
                summary.selection = "selected_assets";
                std::set<std::string> ids(request.assets.begin(), request.assets.end());
                for (const auto &id : ids) {
                    if (request.limit && summary.totals.sources >= *request.limit) {
                        break;
                    }
                    catalog::CatalogEntry entry;
                    if (!session.asset(id, entry, failure)) {
                        return fail();
                    }
                    if (std::ranges::find(types, entry.ref.type_id) == types.end() ||
                        (!request.source_id.empty() && entry.ref.source_id != request.source_id)) {
                        failure = {"invalid_arguments", "Asset is outside the selected model source scope"};
                        return fail();
                    }
                    append(entry);
                }
            } else {
                for (;;) {
                    catalog::CatalogPage page;
                    if (!session.query(page, failure, query)) {
                        return fail();
                    }
                    if (query.include_summary) {
                        notification.update({.count = {{0,
                                                 request.limit ? std::min<std::uint64_t>(*request.limit, page.matched)
                                                               : page.matched}}});
                        summary.catalog = page.status;
                        query.include_summary = false;
                    }
                    for (const auto &entry : page.entries) {
                        if (request.limit && summary.totals.sources >= *request.limit) {
                            break;
                        }
                        append(entry);
                    }
                    if (!page.next_cursor || (request.limit && summary.totals.sources >= *request.limit)) {
                        break;
                    }
                    query.cursor = page.next_cursor;
                }
                summary.selection = request.limit ? "limited_models"
                    : request.source_id.empty()   ? "all_registered_models"
                                                  : "selected_source";
            }
        }
        std::vector<Group> groups;
        for (auto &[key, group] : grouped) {
            group.checkpoint =
                request.output_directory / "batches" / ("source-" + std::to_string(groups.size()) + ".json");
            groups.push_back(std::move(group));
        }
        summary.batches = groups.size();
        notification.update({.progress = NotificationProgress{
                                 "model_materials", "读取原生材质关系", "models", 0, summary.totals.sources}});
        std::map<std::string, Problem> problems;
        std::set<materials::ProgramKey> selected_programs;
        std::map<std::string, std::vector<std::size_t>> source_groups;
        for (std::size_t index = 0; index < groups.size(); ++index) {
            const auto &ref = groups[index].refs.front();
            source_groups[ref.source_id + ":" + io::path_scope(ref.source_path)].push_back(index);
        }
        /** @brief 一个物理来源跨工作块保留读取器；同一来源永不并发，结束后立即释放。 */
        struct PhysicalSource {
            std::vector<std::size_t> indices;
            std::size_t next = 0;
            bool active = false, started = false, reader_attempted = false;
            std::unique_ptr<References> references;
            std::unique_ptr<asset::IModelMaterialsReader> reader;
            diagnostics::Failure reader_failure;
        };
        /** @brief 工作块只保留计数、问题与程序键；原始对象逐个提交后释放。 */
        struct CompletedBlock {
            Summary counts;
            std::map<std::string, Problem> problems;
            std::set<materials::ProgramKey> programs;
            std::optional<diagnostics::Failure> failure;
            std::string source;
        };
        std::vector<std::shared_ptr<PhysicalSource>> physical_sources;
        for (auto &[key, indices] : source_groups) {
            std::ranges::sort(indices, [&](auto left, auto right) {
                return groups[left].refs.front().ordinal < groups[right].refs.front().ordinal;
            });
            auto physical = std::make_shared<PhysicalSource>();
            physical->indices = std::move(indices);
            physical_sources.push_back(std::move(physical));
        }
        summary.physical_sources = physical_sources.size();
        std::atomic_bool publication_failed = false;
        std::optional<diagnostics::Failure> publication_failure;
        bool scheduled_cancelled = false;
        auto last_progress = Clock::now();
        const auto merge_counts = [](auto &target, const auto &input) {
            for (const auto &[key, value] : input) {
                target[key] += value;
            }
        };
        jobs::Executor::BatchCallbacks callbacks;
        callbacks.next = [&](std::uint64_t, jobs::Executor::BatchWork &work) {
            if (publication_failed.load()) {
                return jobs::Executor::BatchNext::done;
            }
            std::shared_ptr<PhysicalSource> physical;
            bool pending = false;
            // 优先继续已驻留的来源，不因分块保留额外物理包。
            for (const auto &candidate : physical_sources) {
                pending = pending || candidate->next < candidate->indices.size() || candidate->active;
                if (!candidate->active && candidate->started && candidate->next < candidate->indices.size()) {
                    physical = candidate;
                    break;
                }
            }
            if (!physical) {
                for (const auto &candidate : physical_sources) {
                    if (!candidate->active && candidate->next < candidate->indices.size()) {
                        physical = candidate;
                        break;
                    }
                }
            }
            if (!physical) {
                return pending ? jobs::Executor::BatchNext::blocked : jobs::Executor::BatchNext::done;
            }
            constexpr std::size_t logical_groups_per_block = 64;
            const auto first = physical->next;
            const auto end = std::min(first + logical_groups_per_block, physical->indices.size());
            physical->next = end;
            physical->active = true;
            physical->started = true;
            auto completed = std::make_shared<CompletedBlock>();
            work.run = [&, physical, completed, first, end](std::stop_token cancel) {
                QCODEX_MEASURE_SCOPE(MaterialScan::PhysicalSourceBlock);
                if (!physical->references) {
                    // run_batch 的各块共享同一取消令牌；借用持续覆盖本物理来源读取器。
                    physical->references = std::make_unique<References>(catalog, source, revision, cancel);
                }
                auto &references = *physical->references;
                for (auto position = first; position < end; ++position) {
                    if (cancel.stop_requested() || publication_failed.load()) {
                        return;
                    }
                    const auto &group = groups[physical->indices[position]];
                    completed->source = group.refs.front().source_id;
                    Batch batch;
                    std::shared_ptr<const asset::ISourceLease> lease;
                    diagnostics::Failure local_failure;
                    bool reused = request.resume && restore(group, *executable, catalog_revision, batch, lease);
                    if (!reused) {
                        if (!physical->reader_attempted) {
                            physical->reader_attempted = true;
                            sources.open_model_materials(source,
                                group.refs.front(),
                                physical->reader,
                                physical->reader_failure,
                                cancel,
                                &references);
                        }
                        if (physical->reader) {
                            scan(sources,
                                compiler,
                                source,
                                group,
                                references,
                                physical->reader.get(),
                                *executable,
                                catalog_revision,
                                batch,
                                lease,
                                local_failure,
                                cancel);
                        } else {
                            batch.executable = *executable;
                            batch.catalog_revision = catalog_revision;
                            for (const auto &ref : group.refs) {
                                batch.inputs.push_back(input(ref));
                            }
                            batch.code = physical->reader_failure.code;
                            batch.message = localization::render(physical->reader_failure.message, "en");
                        }
                    }
                    if (cancel.stop_requested() || local_failure.kind == diagnostics::FailureKind::cancelled) {
                        return;
                    }
                    if (batch.code.empty() && (!lease || !lease->verify(local_failure))) {
                        batch.code = local_failure.code.empty() ? "source_changed" : local_failure.code;
                        batch.message = localization::render(local_failure.message, "en");
                        batch.models.clear();
                        batch.materials.clear();
                        batch.resumable = false;
                        reused = false;
                    }
                    std::string current;
                    if (!references.reference_revision(current, local_failure) ||
                        (!reused && !write(group.checkpoint, batch, local_failure))) {
                        completed->failure = local_failure;
                        publication_failed = true;
                        return;
                    }
                    completed->counts.reused_batches += reused ? 1 : 0;
                    completed->counts.totals.new_sources += reused ? 0 : group.refs.size();
                    consume(batch, group, completed->counts, completed->problems);
                    for (const auto &material : batch.materials) {
                        if (material.program_selected) {
                            completed->programs.insert({material.algorithm, material.program, material.variant});
                        }
                    }
                }
            };
            work.complete = [&, physical, completed](const std::optional<diagnostics::Failure> &scheduled, bool) {
                physical->active = false;
                const auto &part = completed->counts;
                auto &target = summary.totals;
                const auto &counts = part.totals;
                target.scanned_sources += counts.scanned_sources;
                target.failed_sources += counts.failed_sources;
                target.incomplete_sources += counts.incomplete_sources;
                target.new_sources += counts.new_sources;
                target.unique_materials += counts.unique_materials;
                target.error_materials += counts.error_materials;
                target.material_occurrences += counts.material_occurrences;
                target.error_occurrences += counts.error_occurrences;
                merge_counts(target.error_codes, counts.error_codes);
                merge_counts(target.failure_stages, counts.failure_stages);
                merge_counts(target.statuses, counts.statuses);
                merge_counts(target.support_occurrences, counts.support_occurrences);
                merge_counts(summary.material_support, part.material_support);
                merge_counts(summary.material_source_preparation, part.material_source_preparation);
                merge_counts(summary.source_preparation_occurrences, part.source_preparation_occurrences);
                merge_counts(summary.program_recognition, part.program_recognition);
                merge_counts(summary.program_recognition_occurrences, part.program_recognition_occurrences);
                merge_counts(summary.model_failures, part.model_failures);
                merge_counts(summary.slot_failures, part.slot_failures);
                summary.completed_batches += part.completed_batches;
                summary.reused_batches += part.reused_batches;
                summary.declared_slots += part.declared_slots;
                summary.unbound_slots += part.unbound_slots;
                summary.empty_models += part.empty_models;
                summary.batch_seconds += part.batch_seconds;
                selected_programs.insert(completed->programs.begin(), completed->programs.end());
                for (auto &[key, problem] : completed->problems) {
                    const auto existing = problems.find(key);
                    if (existing == problems.end()) {
                        problems.emplace(key, std::move(problem));
                    } else {
                        existing->second.materials += problem.materials;
                        existing->second.occurrences += problem.occurrences;
                        for (auto &example : problem.examples) {
                            if (existing->second.examples.size() == 5) {
                                break;
                            }
                            existing->second.examples.push_back(std::move(example));
                        }
                    }
                }
                if (physical->next == physical->indices.size() || scheduled || completed->failure) {
                    physical->reader.reset();
                    physical->references.reset();
                }
                if (scheduled && scheduled->kind == diagnostics::FailureKind::cancelled) {
                    scheduled_cancelled = true;
                } else if (scheduled) {
                    publication_failure = *scheduled;
                    publication_failed = true;
                }
                if (completed->failure) {
                    publication_failure = completed->failure;
                }
                const auto now = Clock::now();
                if (now - last_progress >= std::chrono::seconds(1) ||
                    summary.totals.scanned_sources == summary.totals.sources || scheduled || completed->failure) {
                    last_progress = now;
                    summary.wall_seconds = std::chrono::duration<double>(now - started).count();
                    diagnostics::Failure progress_failure;
                    if (!write(request.output_directory / "progress.json", summary, progress_failure)) {
                        publication_failure = progress_failure;
                        publication_failed = true;
                    }
                    // 串行消费线程交付业务事件；不持有统计锁或来源锁。
                    notification.update({.detail = localization::Text(completed->source),
                        .count = {{summary.totals.scanned_sources, summary.totals.sources}}});
                    if (progress) {
                        progress({summary.totals.scanned_sources,
                            completed->source,
                            "batch_scanned",
                            summary.totals.failed_sources + summary.totals.error_materials,
                            summary.totals.sources});
                    }
                }
            };
            return jobs::Executor::BatchNext::ready;
        };
        const bool executed =
            executor.run_batch(jobs::Lane::cpu, {request.source_parallelism, 0}, std::move(callbacks), failure, stop);
        // 取消或失败时，未继续的来源也在进入后续阶段前释放。
        for (const auto &physical : physical_sources) {
            physical->reader.reset();
            physical->references.reset();
        }
        if (publication_failure) {
            failure = *publication_failure;
        }
        summary.selected_programs.assign(selected_programs.begin(), selected_programs.end());
        bool compilation_finished = true;
        bool compilation_cancelled = false;
        if (request.validate_programs && executed && !publication_failed && !stop.stop_requested()) {
            std::size_t program_index = 0;
            jobs::Executor::BatchCallbacks compilation_callbacks;
            compilation_callbacks.next = [&](std::uint64_t, jobs::Executor::BatchWork &work) {
                if (program_index == summary.selected_programs.size()) {
                    return jobs::Executor::BatchNext::done;
                }
                const auto key = summary.selected_programs[program_index++];
                auto compilation_failure = std::make_shared<diagnostics::Failure>();
                auto compiled = std::make_shared<bool>(false);
                work.run = [&, key, compilation_failure, compiled](std::stop_token cancel) {
                    std::shared_ptr<const materials::MaterialProgram> program;
                    std::vector<shader::SharedArtifact> artifacts;
                    *compiled = compiler.compose(key, program, *compilation_failure, cancel) &&
                        program->compile(artifacts, *compilation_failure, cancel);
                };
                work.complete = [&, key, compilation_failure, compiled](
                                    const std::optional<diagnostics::Failure> &scheduled, bool) {
                    notification.update({.detail = localization::Text(
                                             "编译 " + key.algorithm + "/" + key.program + "/" + key.variant)});
                    if (*compiled && !scheduled) {
                        ++summary.compiled_programs;
                    } else {
                        const auto &diagnostic = scheduled ? *scheduled : *compilation_failure;
                        if (diagnostic.kind == diagnostics::FailureKind::cancelled) {
                            compilation_cancelled = true;
                            return;
                        }
                        ++summary.compilation_failures;
                        summary.compilation_errors[key.algorithm + "/" + key.program + "/" + key.variant] =
                            diagnostic.code + ": " + localization::render(diagnostic.message, "en");
                    }
                };
                return jobs::Executor::BatchNext::ready;
            };
            compilation_finished = executor.run_batch(
                jobs::Lane::cpu, {request.source_parallelism, 0}, std::move(compilation_callbacks), failure, stop);
            summary.compilation = (stop.stop_requested() || compilation_cancelled ||
                                      (!compilation_finished && failure.kind == diagnostics::FailureKind::cancelled))
                ? "cancelled"
                : summary.compilation_failures || !compilation_finished ? "failed"
                : summary.selected_programs.empty()                     ? "no_programs_selected"
                                                                        : "complete";
        }
        summary.totals.unattempted_sources = summary.totals.sources - summary.totals.scanned_sources;
        summary.totals.cancelled = !publication_failure &&
            (stop.stop_requested() || scheduled_cancelled || compilation_cancelled ||
                ((!executed || !compilation_finished) && failure.kind == diagnostics::FailureKind::cancelled));
        summary.totals.enumeration_complete = !request.limit && !summary.totals.unattempted_sources &&
            !summary.totals.failed_sources && !summary.totals.incomplete_sources && !publication_failed;
        summary.wall_seconds = std::chrono::duration<double>(Clock::now() - started).count();
        for (auto &[key, problem] : problems) {
            summary.problems.push_back(std::move(problem));
        }
        std::ranges::sort(summary.problems, std::greater{}, &Problem::occurrences);
        diagnostics::Failure report_failure;
        if (!write(request.output_directory / "summary.json", summary, report_failure) ||
            !markdown(request.output_directory / "report.md", summary, report_failure)) {
            failure = std::move(report_failure);
            notification.finish({.failure = failure});
            return false;
        }
        output.summary.totals = summary.totals;
        output.summary.errors_txt = io::path_scope(request.output_directory / "report.md");
        output.cancelled = summary.totals.cancelled;
        if (output.cancelled) {
            notification.finish({.detail = "已保存完成批次", .cancelled = true});
        } else if (publication_failed || !executed || !compilation_finished) {
            notification.finish({.failure = failure});
        } else if (summary.totals.failed_sources || summary.totals.incomplete_sources || summary.compilation_failures) {
            notification.finish({.failure = diagnostics::Failure{"material_scan_incomplete",
                                     "Census completed with source reading or material binding failures"}});
        } else {
            notification.finish({.detail = "原生材质关系普查完成"});
        }
        return (!publication_failed && executed && compilation_finished) || output.cancelled;
    }
}

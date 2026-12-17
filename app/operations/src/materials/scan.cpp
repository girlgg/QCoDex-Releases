#include <qcodex/io/file_lock.hpp>
#include <qcodex/localization/message.hpp>
// The app supplies the same provider sources and compiler as the desktop workbench.
#include "scan_detail.hpp"
#include <qcodex/materials/instance.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <windows.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <limits>
#include <tuple>
#include <set>
#include <sstream>
namespace qcodex::application {
    namespace material_scan {
        using Rows = std::map<std::string, Row, std::less<>>;

        /// @brief 私有证据字段只按扫描已经使用的公共投影读取，其余正文完整保留。
        struct MaterialInspection {
            std::optional<glz::raw_json> source;
        };
        struct InspectionProjection {
            glz::raw_json grouping{"{}"};
            MaterialInspection material;
        };
        struct FallbackOrigin {
            std::optional<std::uint64_t> object, part;
            std::string scan_source;
        };
        struct PreviousManifest {
            glz::raw_json inputs;
        };
        template<auto Options = ReadOptions{}, class T>
        bool read_json(std::string_view text, std::string_view code, T &output, diagnostics::Failure &failure) {
            T candidate;
            if (!io::valid_utf8(text)) {
                failure = {std::string(code), "JSON input is not valid UTF-8"};
                return false;
            }
            if (const auto error = glz::read<Options>(candidate, text)) {
                failure = {std::string(code), glz::format_error(error, text)};
                return false;
            }
            output = std::move(candidate);
            return true;
        }
        template<class T>
        bool json_text(const T &value, std::string &output, diagnostics::Failure &failure, bool pretty = false) {
            std::string text;
            const auto error = pretty ? glz::write<PrettyOptions{}>(value, text)
                                      : glz::write<serialization::JsonWriteOptions{}>(value, text);
            if (error) {
                failure = {"invalid_content", glz::format_error(error, text)};
                return false;
            }
            if (!io::valid_utf8(text)) {
                failure = {"invalid_content", "JSON output is not valid UTF-8"};
                return false;
            }
            if (const auto invalid = glz::validate_json(text)) {
                failure = {"invalid_content", glz::format_error(invalid, text)};
                return false;
            }
            output = std::move(text);
            return true;
        }
        /// @brief 仅对提供方的任意 JSON 证据片段排序，保持旧扫描身份的对象键顺序和整数精度。
        bool canonical_evidence(const glz::raw_json &input, glz::raw_json &output, diagnostics::Failure &failure) {
            glz::generic_sorted_u64 value;
            return read_json(input.str, "invalid_content", value, failure) && json_text(value, output.str, failure);
        }
        /// @brief 输入清单按完整 JSON 身份比较，未知成员或 null / 缺失差异均不能悄悄通过续扫。
        /// @note 只规范化外部输入；本次普通记录按固定的有序字段直接编码，不经 DOM 或文本反解析。
        template<class T>
        bool same_manifest_json(const T &expected, std::string_view input, bool &equal, diagnostics::Failure &failure) {
            glz::generic_sorted_u64 actual;
            std::string actual_text, expected_text;
            if (!read_json(input, "invalid_content", actual, failure) || !json_text(actual, actual_text, failure) ||
                !json_text(expected, expected_text, failure)) {
                return false;
            }
            equal = actual_text == expected_text;
            return true;
        }
        bool read_inspection(std::string_view text, Inspection &output, diagnostics::Failure &failure) {
            InspectionProjection fields;
            if (!read_json(text, "invalid_content", fields, failure)) {
                return false;
            }
            Inspection result;
            result.document.str = text;
            if (!canonical_evidence(fields.grouping, result.grouping, failure)) {
                return false;
            }
            if (fields.material.source) {
                glz::raw_json source;
                if (!canonical_evidence(*fields.material.source, source, failure)) {
                    return false;
                }
                result.source = std::move(source);
            }
            output = std::move(result);
            return true;
        }
        diagnostics::Failure file_error(localization::Text action) {
            const std::error_code error(GetLastError(), std::system_category());
            return {"io_error",
                std::move(action) + ": " + io::error_message(error),
                diagnostics::FailureKind::error,
                error};
        }
        bool write_text(
            const std::filesystem::path &path, std::string_view text, diagnostics::Failure &operation_failure) {
            return io::publish_atomically(path, std::as_bytes(std::span(text.data(), text.size())), operation_failure);
        }
        bool read_text(
            const std::filesystem::path &path, std::string &operation_output, diagnostics::Failure &operation_failure) {
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                return false;
            }
            const auto size = file.opened_observation().size;
            if (size > SIZE_MAX) {
                operation_failure = diagnostics::Failure{"resource_limit", "Scan input exceeds addressable memory"};
                return false;
            }
            std::vector<std::byte> bytes;
            if (!file.read_bytes(0, std::size_t(size), bytes, operation_failure)) {
                return false;
            }
            if (!file.verify(operation_failure)) {
                return false;
            }

            operation_output = std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            return true;
        }

        class Journal {
        public:
            static bool open(const std::filesystem::path &path,
                std::unique_ptr<Journal> &operation_output,
                diagnostics::Failure &operation_failure) {
                auto value = std::unique_ptr<Journal>(new Journal());
                value->file = CreateFileW(
                    path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (value->file == INVALID_HANDLE_VALUE) {
                    operation_failure = file_error(localization::message("message.scan.open_scan_journal"));
                    return false;
                }
                const LARGE_INTEGER end{};
                if (!SetFilePointerEx(value->file, end, nullptr, FILE_END)) {
                    operation_failure = file_error(localization::message("message.scan.seek_scan_journal"));
                    return false;
                }
                operation_output = std::move(value);
                return true;
            }
            ~Journal() {
                if (this->file != INVALID_HANDLE_VALUE) {
                    CloseHandle(this->file);
                }
            }
            Journal(const Journal &) = delete;
            Journal &operator=(const Journal &) = delete;
            bool append(const Row &row, diagnostics::Failure &operation_failure) {
                std::string encoded, line;
                if (!json_text(row, encoded, operation_failure)) {
                    return false;
                }
                // 提供方原文可带格式换行，日志提交边界只保留末尾的一个换行。
                if (const auto error = glz::minify_json(encoded, line)) {
                    operation_failure = {"invalid_content", glz::format_error(error, encoded)};
                    return false;
                }
                line += '\n';
                std::size_t at = 0;
                while (at < line.size()) {
                    const auto count = static_cast<DWORD>((std::min)(line.size() - at, std::size_t(MAXDWORD)));
                    DWORD written = 0;
                    if (!WriteFile(this->file, line.data() + at, count, &written, nullptr) || !written) {
                        operation_failure =
                            file_error(qcodex::localization::message("message.scan.append_scan_journal"));
                        return false;
                    }
                    at += written;
                }
                if (!FlushFileBuffers(this->file)) {
                    operation_failure = file_error(qcodex::localization::message("message.scan.flush_scan_journal"));
                    return false;
                }

                return true;
            }

        private:
            Journal() = default;
            HANDLE file = INVALID_HANDLE_VALUE;
        };
        bool load_rows(
            const std::filesystem::path &path, Rows &operation_output, diagnostics::Failure &operation_failure) {
            Rows rows;
            std::error_code read_1_error;
            bool read_1 = std::filesystem::exists(path, read_1_error);
            if (read_1_error) {
                operation_failure = diagnostics::Failure{
                    "io_error", io::error_message(read_1_error), diagnostics::FailureKind::error, read_1_error};
                return false;
            }
            if (!std::move(read_1)) {
                operation_output = std::move(rows);
                return true;
            }
            std::string text;
            if (!read_text(path, text, operation_failure)) {
                return false;
            }
            const auto newline = text.rfind('\n');
            const auto committed = newline == std::string::npos ? 0 : newline + 1;
            if (committed < text.size()) {
                std::error_code filesystem_operation_error;
                std::filesystem::resize_file(path, committed, filesystem_operation_error);
                if (filesystem_operation_error) {
                    operation_failure = diagnostics::Failure{"io_error",
                        io::error_message(filesystem_operation_error),
                        diagnostics::FailureKind::error,
                        filesystem_operation_error};
                    return false;
                }
                text.resize(committed);
            }
            std::istringstream lines(text);
            std::string line;
            while (std::getline(lines, line)) {
                if (line.find_first_not_of(" \r\t") == std::string::npos) {
                    continue;
                }
                Row value;
                if (!read_json<serialization::JsonReadOptions{}>(line, "scan_corrupt", value, operation_failure)) {
                    return false;
                }
                auto key = value.key;
                rows.insert_or_assign(std::move(key), std::move(value));
            }
            operation_output = std::move(rows);
            return true;
        }
        bool diagnostic(const asset::DataDiagnostic &value, Diagnostic &output, diagnostics::Failure &failure) {
            Diagnostic result{value.code, localization::render(value.message, "en")};
            const auto *raw = std::get_if<std::string>(&value.message.value());
            glz::generic_sorted_u64 details;
            if (raw && io::valid_utf8(*raw) && !glz::read<ReadOptions{}>(details, *raw)) {
                glz::raw_json encoded;
                if (!json_text(details, encoded.str, failure)) {
                    return false;
                }
                result.details = {true, encoded};
                if (details.is_object()) {
                    const auto &fields = details.get_object();
                    if (const auto found = fields.find("near_misses");
                        found != fields.end() && found->second.is_array()) {
                        glz::raw_json list;
                        if (!json_text(found->second, list.str, failure)) {
                            return false;
                        }
                        result.near_misses = {true, std::move(list)};
                    }
                    if (fields.contains("gate")) {
                        glz::raw_json list;
                        if (!json_text(std::array{encoded}, list.str, failure)) {
                            return false;
                        }
                        result.near_misses = {true, std::move(list)};
                    }
                    for (const auto &[key, target] :
                        {std::pair{"rule_id", &result.rule_id}, std::pair{"input", &result.input}}) {
                        if (const auto found = fields.find(key); found != fields.end()) {
                            glz::raw_json field;
                            if (!json_text(found->second, field.str, failure)) {
                                return false;
                            }
                            *target = {true, std::move(field)};
                        }
                    }
                }
            }
            output = std::move(result);
            return true;
        }
        const char *blend_name(material::BlendMode mode) {
            switch (mode) {
            case material::BlendMode::opaque:
                return "opaque";
            case material::BlendMode::masked:
                return "masked";
            case material::BlendMode::translucent:
                return "translucent";
            case material::BlendMode::premultiplied:
                return "premultiplied";
            case material::BlendMode::additive:
                return "additive";
            case material::BlendMode::scene_composite:
                return "scene_composite";
            default:
                return "accumulation";
            }
        }
        constexpr std::array geometry_fields = {std::pair{"mesh_count", &Geometry::mesh_count},
            std::pair{"triangles", &Geometry::triangles},
            std::pair{"mesh_instances", &Geometry::mesh_instances},
            std::pair{"instanced_triangles", &Geometry::instanced_triangles},
            std::pair{"all_lod_mesh_instances", &Geometry::all_lod_mesh_instances},
            std::pair{"all_lod_instanced_triangles", &Geometry::all_lod_instanced_triangles}};
        bool add_count(std::uint64_t &count, std::uint64_t amount, diagnostics::Failure &operation_failure) {
            if (amount > (std::numeric_limits<std::uint64_t>::max)() - count) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.scan.material_geometry_count_overflow")};
                return false;
            }
            count += amount;
            return true;
        }
        bool multiply_count(std::uint64_t a,
            std::uint64_t b,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure) {
            if (b && a > (std::numeric_limits<std::uint64_t>::max)() / b) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.scan.instanced_triangle_count_overflow")};
                return false;
            }
            operation_output = a * b;
            return true;
        }
        bool add_geometry(Geometry &target, const Geometry &value, diagnostics::Failure &failure) {
            for (const auto &[_, member] : geometry_fields) {
                if (!add_count(target.*member, value.*member, failure)) {
                    return false;
                }
            }
            return true;
        }
        bool scan_material(const materials::Compiler &compiler,
            const asset::AppearanceData &appearance,
            std::uint32_t index,
            const Inspection &inspection,
            Material &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto &material = appearance.materials.at(index);
            std::vector<Candidate> candidates;
            std::optional<Diagnostic> error;
            std::optional<Compilation> compiled;
            const material::InstanceDesc *selected = nullptr;
            const auto &adaptation = material.adaptation;
            if (adaptation) {
                for (const auto &c : adaptation->candidates) {
                    Candidate candidate;
                    candidate.technique = c.technique;
                    if (c.instance) {
                        candidate.kind = "instance";
                        candidate.algorithm = c.instance->algorithm;
                        candidate.program = c.instance->program;
                        candidate.rule_id = {
                            true, c.instance->matched ? std::optional{c.instance->matched->rule_id} : std::nullopt};
                    } else {
                        candidate.kind = "error";
                        Diagnostic issue;
                        if (!diagnostic(c.diagnostic.value_or(asset::DataDiagnostic{"required_input_missing",
                                            localization::message("message.scan.candidate_has_no_instance")}),
                                issue,
                                operation_failure)) {
                            return false;
                        }
                        candidate.error = std::move(issue);
                    }
                    candidates.push_back(std::move(candidate));
                }
            }
            std::optional<std::uint32_t> technique;
            if (adaptation && adaptation->selected < adaptation->candidates.size()) {
                const auto &source_selection = adaptation->candidates[adaptation->selected];
                technique = source_selection.technique;
                if (source_selection.instance) {
                    selected = &*source_selection.instance;
                }
            }
            materials::PreparedSourceMaterial prepared;
            diagnostics::Failure preparation_failure;
            if (!materials::prepare_source_material(compiler, appearance, index, prepared, preparation_failure, stop)) {
                if (preparation_failure.kind == diagnostics::FailureKind::cancelled ||
                    preparation_failure.code == "source_changed") {
                    operation_failure = preparation_failure;
                    return false;
                }
                error = Diagnostic{preparation_failure.code, localization::render(preparation_failure.message, "en")};
            } else if (prepared.diagnostic) {
                Diagnostic issue;
                if (!diagnostic(*prepared.diagnostic, issue, operation_failure)) {
                    return false;
                }
                error = std::move(issue);
            } else if (prepared.instance) {
                const auto &instance = *prepared.instance;
                selected = &instance.description;
                std::vector<shader::SharedArtifact> artifacts;
                diagnostics::Failure compilation_failure;
                if (!instance.program->compile(artifacts, compilation_failure, stop)) {
                    if (compilation_failure.kind == diagnostics::FailureKind::cancelled ||
                        compilation_failure.code == "source_changed") {
                        operation_failure = compilation_failure;
                        return false;
                    }
                    error =
                        Diagnostic{compilation_failure.code, localization::render(compilation_failure.message, "en")};
                } else {
                    compiled = Compilation{instance.program->description.key.algorithm,
                        instance.program->description.key.program,
                        instance.program->description.key.variant,
                        instance.program->phases.size(),
                        artifacts.size(),
                        "validated"};
                }
            }
            Material result;
            result.index = index;
            result.logical_key = material.logical_key;
            result.grouping = inspection.grouping;
            result.provider_inspection = inspection;
            result.status = error ? "error" : "instance";
            result.error = std::move(error);
            if (selected) {
                result.algorithm = selected->algorithm;
                result.program = selected->program;
                if (selected->matched) {
                    result.rule_id = selected->matched->rule_id;
                    result.match_status =
                        selected->matched->status == material::MatchStatus::proven ? "proven" : "approximate";
                }
                if (selected->state.blend) {
                    result.blend = blend_name(*selected->state.blend);
                }
                if (selected->state.alpha_cutoff) {
                    result.alpha_cutoff = *selected->state.alpha_cutoff;
                }
                for (const auto &[name, texture] : selected->textures) {
                    result.textures.push_back(name);
                }
            }
            result.technique = technique;
            result.validation_stage = compiled ? "compiled" : prepared.source_prepared ? "source_prepared" : "failed";
            if (prepared.support.checked) {
                result.support_state = material::support_level_name(prepared.support.level);
                for (const auto &issue : prepared.support.issues) {
                    result.issues.push_back({issue.severity == material::IssueSeverity::warning ? "warning" : "error",
                        issue.stage,
                        issue.code,
                        issue.behavior,
                        localization::render(issue.reason, "en")});
                }
            }
            result.candidates = std::move(candidates);
            result.compilation = std::move(compiled);
            operation_output = std::move(result);
            return true;
        }
        bool visit(const catalog::Service &catalog,
            const materials::Compiler &compiler,
            const source::SourceContext &installation,
            const catalog::CatalogEntry &entry,
            Row &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            Row row;
            row.key = entry.ref.asset_id;
            row.name = entry.name;
            std::optional<asset::SourceMaterial> source;
            if (diagnostics::Failure scan_attempt_2_failure; ![&]() -> bool {
                asset::MaterialReadOptions options;
                options.shaders = true;
                options.images = true;

                asset::SourceMaterial read_1;
                if (!catalog.material(installation, entry.ref, read_1, scan_attempt_2_failure, options, stop)) {
                    return false;
                }
                source = std::move(read_1);
                return true;
            }()) {
                const auto &e = scan_attempt_2_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "load_failed";
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
                operation_output = std::move(row);
                return true;
            }

            if (diagnostics::Failure scan_attempt_1_failure; ![&]() -> bool {
                if (!source->lease) {
                    scan_attempt_1_failure = diagnostics::Failure{"source_changed",
                        qcodex::localization::message("message.scan.material_scan_source_has_no_lease")};
                    return false;
                }
                if (!source->lease->verify(scan_attempt_1_failure)) {
                    return false;
                }

                Inspection inspection;
                if (!read_inspection(source->inspection_json, inspection, scan_attempt_1_failure)) {
                    return false;
                }
                for (std::uint32_t index = 0; index < source->appearance.materials.size(); ++index) {
                    if ((stop).stop_requested()) {
                        scan_attempt_1_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    Material read_1;
                    if (!scan_material(
                            compiler, source->appearance, index, inspection, read_1, scan_attempt_1_failure, stop)) {
                        return false;
                    }
                    row.materials.push_back(std::move(read_1));
                }
                if (!source->lease->verify(scan_attempt_1_failure)) {
                    return false;
                }

                if ((stop).stop_requested()) {
                    scan_attempt_1_failure = diagnostics::cancellation_failure();
                    return false;
                }

                row.status = "scanned";
                row.source = CatalogSource{source->identity.provider_id,
                    source->identity.family_id,
                    source->identity.format_version,
                    source->input_sha256,
                    source->reader_revision,
                    entry.ref.catalog_id,
                    entry.ref.source_id,
                    entry.ref.source_generation};
                return true;
            }()) {
                const auto &e = scan_attempt_1_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "scan_failed";
                row.materials.clear();
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
            }

            operation_output = std::move(row);
            return true;
        }
        bool select_sources(const catalog::Service &catalog,
            const source::SourceContext &installation,
            std::span<const std::string> material_types,
            const MaterialScanRequest &args,
            std::vector<catalog::CatalogEntry> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            CatalogState &catalog_state) {
            if (material_types.empty()) {
                operation_failure = diagnostics::Failure{"material_domain_missing",
                    qcodex::localization::message("message.scan.provider_did_not_declare_material_catalog_types")};
                return false;
            }
            auto ids = args.assets;
            if (!args.asset_list.empty()) {
                std::string read_1;
                if (!read_text(args.asset_list, read_1, operation_failure)) {
                    return false;
                }
                std::vector<std::string> data;
                if (!io::valid_utf8(read_1) || glz::read<serialization::JsonReadOptions{}>(data, read_1) ||
                    data.empty() || std::ranges::any_of(data, [](const auto &id) {
                    return id.empty();
                })) {
                    operation_failure = {"invalid_arguments",
                        localization::message("message.scan.asset_list_must_be_a_nonempty_json_array_of_asset_ids")};
                    return false;
                }
                ids = std::move(data);
            }
            catalog::ReadSession session;
            if (!catalog.read_session(installation, session, operation_failure, stop)) {
                return false;
            }
            std::vector<catalog::CatalogEntry> out;
            catalog::CatalogQuery status_query;
            status_query.limit = 1;
            status_query.type_ids.assign(material_types.begin(), material_types.end());
            catalog::CatalogPage read_2;
            if (!session.query(read_2, operation_failure, status_query)) {
                return false;
            }
            const auto status = std::move(read_2).status;
            catalog_state = {!ids.empty() || status.complete,
                status.complete,
                status.source_errors,
                status.identity_pending_sources,
                status.full_scan,
                status.freshness};
            if (!ids.empty()) {
                for (const auto &id : ids) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    catalog::CatalogEntry entry;
                    if (!session.asset(id, entry, operation_failure)) {
                        return false;
                    }
                    if (std::ranges::find(material_types, entry.ref.type_id) == material_types.end()) {
                        operation_failure = diagnostics::Failure{"invalid_arguments",
                            qcodex::localization::message(
                                "message.scan.is_not_a_material_asset_in_the_current_catalog", {id})};
                        return false;
                    }
                    out.push_back(std::move(entry));
                }
            } else {
                catalog::CatalogQuery request;
                request.limit = 500;
                request.type_ids.assign(material_types.begin(), material_types.end());
                for (;;) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    catalog::CatalogPage page;
                    if (!session.query(page, operation_failure, request)) {
                        return false;
                    }
                    for (auto &entry : page.entries) {
                        out.push_back(std::move(entry));
                    }
                    request.cursor = page.next_cursor;
                    if (!request.cursor) {
                        break;
                    }
                }
            }
            std::ranges::sort(out, {}, [](const auto &e) {
                return e.ref.asset_id;
            });
            const auto duplicates = std::ranges::unique(out, {}, [](const auto &e) {
                return e.ref.asset_id;
            });
            out.erase(duplicates.begin(), duplicates.end());
            operation_output = std::move(out);
            return true;
        }
        std::string failure_stage(const Material &material) {
            if (material.status == "instance") {
                return "compiled";
            }
            if (material.validation_stage == "geometry_inputs_failed") {
                return "geometry_inputs";
            }
            const auto code = material.error ? material.error->code : std::string{};
            if (code.find("shader") != std::string::npos || code.find("spirv") != std::string::npos ||
                code.find("compile") != std::string::npos) {
                return "compilation";
            }
            if (code == "required_input_missing" || code == "missing_image" || code == "missing_stream") {
                return "inputs_unavailable";
            }
            return "instance_preparation";
        }
        void append_unique(std::vector<std::string> &values, const std::string &value) {
            if (std::ranges::find(values, value) == values.end()) {
                values.push_back(value);
            }
        }
        bool summary(const Rows &rows,
            std::size_t source_count,
            std::uint64_t scanned,
            bool cancelled,
            Report &output,
            diagnostics::Failure &failure) {
            Report report;
            auto &totals = report.totals;
            std::map<std::string, Inventory> unique;
            std::set<std::string> algorithms;
            for (const auto &[key, row] : rows) {
                ++totals.statuses[row.status.empty() ? "?" : row.status];
                if (row.status != "scanned") {
                    ++totals.failed_sources;
                }
                if (row.coverage && !row.coverage->complete) {
                    ++totals.incomplete_sources;
                }
                for (const auto &material : row.materials) {
                    ++totals.material_occurrences;
                    if (material.algorithm) {
                        algorithms.insert(*material.algorithm);
                    }
                    if (!add_geometry(totals.geometry, material, failure)) {
                        return false;
                    }
                    ++totals.geometry_bases[material.geometry_basis];
                    const bool error = material.status != "instance";
                    if (error) {
                        ++totals.error_occurrences;
                        if (!add_geometry(totals.error_geometry, material, failure)) {
                            return false;
                        }
                    }
                    MaterialIdentity identity{material.logical_key, {}};
                    if (material.provider_inspection.source) {
                        identity.source = *material.provider_inspection.source;
                    } else if (!json_text(
                                   FallbackOrigin{material.object, material.part, key}, identity.source.str, failure)) {
                        return false;
                    }
                    std::string identity_key;
                    if (!json_text(identity, identity_key, failure)) {
                        return false;
                    }
                    auto [found, fresh] = unique.try_emplace(identity_key);
                    auto &item = found->second;
                    if (fresh) {
                        item.identity = std::move(identity);
                        item.logical_key = material.logical_key;
                        item.grouping = material.grouping;
                    }
                    item.error = item.error || error;
                    ++item.occurrences;
                    if (!add_geometry(item.geometry, material, failure)) {
                        return false;
                    }
                    append_unique(item.sources, key);
                    append_unique(item.failure_stages, failure_stage(material));
                    if (error) {
                        append_unique(item.error_codes, material.error ? material.error->code : std::string{"unknown"});
                    }
                }
            }
            std::map<std::string, Group> grouped;
            std::set<std::string> techsets, missing_techsets;
            for (const auto &[identity, item] : unique) {
                report.inventory.push_back(item);
                const auto &family = item.grouping.str;
                techsets.insert(family);
                if (!item.error) {
                    continue;
                }
                ++totals.error_materials;
                missing_techsets.insert(family);
                for (const auto &code : item.error_codes) {
                    ++totals.error_codes[code];
                }
                for (const auto &stage : item.failure_stages) {
                    if (stage != "compiled") {
                        ++totals.failure_stages[stage];
                    }
                }
                auto [found, fresh] = grouped.try_emplace(family);
                auto &group = found->second;
                if (fresh) {
                    group.grouping = item.grouping;
                }
                ++group.materials;
                group.members.push_back(item);
                if (!add_geometry(group.geometry, item.geometry, failure)) {
                    return false;
                }
            }
            for (auto &[_, group] : grouped) {
                static_cast<Geometry &>(group) = group.geometry;
                report.groups.push_back(std::move(group));
            }
            std::ranges::stable_sort(report.groups, [](const auto &a, const auto &b) {
                return std::tuple{a.materials, a.instanced_triangles} > std::tuple{b.materials, b.instanced_triangles};
            });
            totals.sources = source_count;
            totals.scanned_sources = rows.size();
            totals.unattempted_sources = source_count > rows.size() ? source_count - rows.size() : 0;
            totals.new_sources = scanned;
            totals.unique_materials = unique.size();
            totals.recognized_algorithms = algorithms.size();
            totals.techset_groups = techsets.size();
            totals.incomplete_techset_groups = missing_techsets.size();
            totals.groups = report.groups.size();
            totals.enumeration_complete =
                !totals.unattempted_sources && !totals.failed_sources && !totals.incomplete_sources;
            if (totals.enumeration_complete) {
                totals.unknown_material_count = 0;
            }
            totals.cancelled = cancelled;
            output = std::move(report);
            return true;
        }
        bool issue_report(const Rows &rows, const Report &scan, IssueReport &output, diagnostics::Failure &failure) {
            IssueReport report;
            report.totals = scan.totals;
            report.catalog = scan.catalog;
            std::map<std::string, IssueGroup> groups;
            std::map<std::string, std::set<std::string>> members;
            const auto add = [&](const Issue &issue,
                                 const Material &material,
                                 const std::string &source,
                                 const MaterialIdentity &identity) -> bool {
                if (issue.severity != "warning" && issue.severity != "error") {
                    return true;
                }
                std::string key;
                const auto reason = glz::obj{"severity",
                    issue.severity,
                    "stage",
                    issue.stage,
                    "code",
                    issue.code,
                    "behavior",
                    issue.behavior,
                    "message",
                    issue.message};
                if (!json_text(glz::obj{"issue",
                                   reason,
                                   "algorithm",
                                   material.algorithm,
                                   "program",
                                   material.program,
                                   "technique",
                                   material.technique,
                                   "support",
                                   material.support_state},
                        key,
                        failure)) {
                    return false;
                }
                auto [entry, fresh] = groups.try_emplace(key);
                auto &group = entry->second;
                if (fresh) {
                    group.key = key;
                    group.severity = issue.severity;
                    group.stage = issue.stage;
                    group.code = issue.code;
                    group.behavior = issue.behavior;
                    group.message = issue.message;
                    group.support_state = material.support_state.value_or("not_checked");
                    group.algorithm = material.algorithm;
                    group.program = material.program;
                    group.technique = material.technique;
                }
                std::string material_key;
                if (!json_text(identity, material_key, failure)) {
                    return false;
                }
                ++group.occurrences;
                const bool has_material = !identity.logical_key.empty();
                if (!has_material || members[key].insert(material_key).second) {
                    if (has_material) {
                        ++group.materials;
                    }
                    if (group.representatives.size() < 8) {
                        group.representatives.push_back({source,
                            identity,
                            material.index,
                            material.part,
                            material.object,
                            material.skin,
                            issue.location,
                            material.character,
                            material.weapon_context ? material.weapon_context : material.character_context,
                            material.weapon,
                            material.appearance});
                    }
                }
                return true;
            };
            for (const auto &[source, row] : rows) {
                if (row.branches) {
                    for (const auto &branch : *row.branches) {
                        ++report.branch_statuses[branch.context + "/" + branch.status];
                        if (!branch.error) {
                            continue;
                        }
                        Material origin;
                        origin.character = branch.character;
                        origin.skin = branch.skin;
                        origin.weapon = branch.weapon;
                        origin.appearance = branch.appearance;
                        origin.character_context = branch.context;
                        MaterialIdentity identity{"", {}};
                        if (!json_text(row.source, identity.source.str, failure) ||
                            !add({"error", "composition", branch.error->code, branch.context, branch.error->message},
                                origin,
                                source,
                                identity)) {
                            return false;
                        }
                    }
                }
                for (const auto &material : row.materials) {
                    if (material.error && !material.scene_uses.empty()) {
                        report.scene_failures.push_back({source,
                            material.logical_key,
                            material.error->code,
                            material.scene_uses,
                            material.grouping});
                    }
                    ++report.support_occurrences[material.support_state.value_or("not_checked")];
                    MaterialIdentity identity{material.logical_key, {}};
                    if (material.provider_inspection.source) {
                        identity.source = *material.provider_inspection.source;
                    } else if (!json_text(FallbackOrigin{material.object, material.part, source},
                                   identity.source.str,
                                   failure)) {
                        return false;
                    }
                    std::set<std::string> emitted;
                    for (const auto &issue : material.issues) {
                        std::string issue_key;
                        if (!json_text(issue, issue_key, failure)) {
                            return false;
                        }
                        if (emitted.insert(issue_key).second && !add(issue, material, source, identity)) {
                            return false;
                        }
                    }
                    if (material.error) {
                        const bool recorded = std::ranges::any_of(material.issues, [&](const auto &issue) {
                            return issue.severity == "error" && issue.code == material.error->code;
                        });
                        if (!recorded &&
                            !add({"error",
                                     failure_stage(material),
                                     material.error->code,
                                     "execution",
                                     material.error->message},
                                material,
                                source,
                                identity)) {
                            return false;
                        }
                    }
                }
                if (row.status != "scanned") {
                    Material source_material;
                    MaterialIdentity identity{"", {}};
                    if (!json_text(row.source, identity.source.str, failure)) {
                        return false;
                    }
                    if (!add({"error",
                                 "source",
                                 row.error ? row.error->code : row.status,
                                 "source_preparation",
                                 row.error ? row.error->message : row.status},
                            source_material,
                            source,
                            identity)) {
                        return false;
                    }
                }
            }
            for (auto &[key, group] : groups) {
                report.issues.push_back(std::move(group));
            }
            report.totals.support_occurrences = report.support_occurrences;
            output = std::move(report);
            return true;
        }
        bool comparison(const IssueReport &current,
            const std::filesystem::path &directory,
            const Manifest &manifest,
            Comparison &output,
            diagnostics::Failure &failure) {
            std::string text;
            IssueReport previous;
            PreviousManifest baseline;
            if (!read_text(directory / L"summary.json", text, failure) ||
                !read_json(text, "invalid_content", previous, failure) ||
                !read_text(directory / L"manifest.json", text, failure) ||
                !read_json(text, "invalid_content", baseline, failure)) {
                return false;
            }
            Comparison result;
            if (!io::encode_path(directory, result.baseline, failure)) {
                return false;
            }
            bool same_inputs = false;
            if (!same_manifest_json(manifest.inputs, baseline.inputs.str, same_inputs, failure)) {
                return false;
            }
            const auto complete = [](const auto &totals) {
                return totals.enumeration_complete && !totals.cancelled && !totals.failed_sources &&
                    !totals.incomplete_sources && !totals.unattempted_sources;
            };
            if (previous.schema != current.schema || !same_inputs) {
                result.reason = "source_scope_or_report_version_changed";
            } else if (!complete(previous.totals) || !complete(current.totals)) {
                result.reason = "incomplete_cancelled_or_unchecked_scope";
            } else {
                std::set<std::string> old;
                for (const auto &issue : previous.issues) {
                    old.insert(issue.key);
                }
                for (const auto &issue : current.issues) {
                    if (old.erase(issue.key)) {
                        result.remaining_issues.push_back(issue.key);
                    } else {
                        result.new_issues.push_back(issue.key);
                    }
                }
                result.disappeared_issues.assign(old.begin(), old.end());
                result.comparable = true;
            }
            output = std::move(result);
            return true;
        }
        bool write_issues(
            const IssueReport &report, const std::filesystem::path &directory, diagnostics::Failure &failure) {
            std::string lines;
            std::ostringstream text;
            for (const auto &issue : report.issues) {
                std::string row;
                if (!json_text(issue, row, failure)) {
                    return false;
                }
                lines += row + "\n";
                text << issue.severity << " " << issue.code << " [" << issue.algorithm.value_or("source") << "/"
                     << issue.program.value_or("") << "] " << issue.message << " materials=" << issue.materials
                     << " occurrences=" << issue.occurrences << '\n';
            }
            for (const auto &entry : report.scene_failures) {
                for (const auto &use : entry.uses) {
                    text << "scene " << entry.source << " " << entry.material << " " << entry.code << " model=";
                    if (use.model) {
                        text << *use.model << " lod=" << *use.lod;
                    } else {
                        text << "-";
                    }
                    text << " mesh=" << use.mesh << " surface=" << use.surface << " slot=" << use.slot
                         << " triangles=" << use.triangles << " placements=" << use.placements << '\n';
                }
            }
            std::ostringstream overview;
            const auto &totals = report.totals;
            overview << "# 材质检查\n\n已尝试 " << totals.scanned_sources << " / " << totals.sources
                     << " 个来源，来源失败 " << totals.failed_sources << "，覆盖不完整 " << totals.incomplete_sources
                     << "。枚举完整 " << (totals.enumeration_complete ? "是" : "否") << "。\n\n"
                     << "来源区分材质 " << totals.unique_materials << " 个，错误 " << totals.error_materials
                     << " 个。共出现 " << totals.material_occurrences << " 次，错误 " << totals.error_occurrences
                     << " 次。来源与组装失败不计为材质错误。未验证 GPU 和最终画面。\n\n";
            for (const auto &[state, count] : report.support_occurrences) {
                overview << "- `" << state << "` " << count << " 次\n";
            }
            if (!report.branch_statuses.empty()) {
                overview << "\n## 组装分支\n\n";
                for (const auto &[branch, count] : report.branch_statuses) {
                    overview << "- `" << branch << "` " << count << " 次\n";
                }
            }
            if (!report.scene_failures.empty()) {
                overview
                    << "\n## 场景失败表面\n\n模型、档位、网格和槽从零起算。放置数为该档位声明计数，未做镜头可见性判断。完整来源见 summary.json 的 scene_failures。\n\n"
                    << "|材质|问题|模型|LOD|网格|槽|三角形|放置|\n|---|---|---:|---:|---:|---:|---:|---:|\n";
                for (const auto &entry : report.scene_failures) {
                    for (const auto &use : entry.uses) {
                        overview << "|" << entry.material << "|" << entry.code << "|"
                                 << (use.model ? std::to_string(*use.model) : "—") << "|"
                                 << (use.lod ? std::to_string(*use.lod) : "—") << "|" << use.mesh << "|" << use.slot
                                 << "|" << use.triangles << "|" << use.placements << "|\n";
                    }
                }
            }
            overview
                << "\n## 问题汇总\n\n同一材质可有多个问题。具体原因及代表来源见 [问题明细](issues.txt) 和 [结构化报告](summary.json)。\n\n";
            std::map<std::string, std::uint64_t> counts;
            for (const auto &issue : report.issues) {
                counts[issue.severity + "/" + issue.stage + "/" + issue.code] += issue.occurrences;
            }
            for (const auto &[code, count] : counts) {
                overview << "- `" << code << "` " << count << " 次\n";
            }
            return write_text(directory / L"report.md", overview.str(), failure) &&
                write_text(directory / L"issues.jsonl", lines, failure) &&
                write_text(directory / L"issues.txt", text.str(), failure);
        }

        bool scan_manifest(std::span<const Source> sources,
            const MaterialScanRequest &args,
            const CatalogState &catalog_state,
            Manifest &operation_output,
            diagnostics::Failure &operation_failure) {
            std::vector<ManifestEntry> entries;
            for (const auto &item : sources) {
                const auto &ref = item.entry.ref;
                ManifestEntry entry{item.key,
                    ref.catalog_id,
                    ref.source_id,
                    ref.asset_id,
                    ref.source_revision,
                    ref.reader_revision,
                    ref.source_generation,
                    ref.source_observation,
                    {}};
                if (!args.documents.empty()) {
                    std::filesystem::path path;
                    if (!io::decode_path(item.key, path, operation_failure)) {
                        return false;
                    }
                    std::error_code read_1_error;
                    bool read_1 = std::filesystem::is_regular_file(path, read_1_error);
                    if (read_1_error) {
                        operation_failure = diagnostics::Failure{
                            "io_error", io::error_message(read_1_error), diagnostics::FailureKind::error, read_1_error};
                        return false;
                    }
                    if (std::move(read_1)) {
                        io::ReadOnlyFile file;
                        if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                            return false;
                        }
                        entry.document_revision = {true, file.opened_observation().revision_key()};
                        if (!file.verify(operation_failure)) {
                            return false;
                        }

                    } else {
                        entry.document_revision = {true, {}};
                    }
                }
                entries.push_back(std::move(entry));
            }
            std::wstring executable(32768, L'\0');
            const auto length = GetModuleFileNameW(nullptr, executable.data(), DWORD(executable.size()));
            if (!length || length >= executable.size()) {
                operation_failure = diagnostics::Failure{
                    "io_error", qcodex::localization::message("message.scan.cannot_resolve_scan_executable")};
                return false;
            }
            executable.resize(length);
            io::ReadOnlyFile program;
            if (!io::ReadOnlyFile::open(executable, program, operation_failure)) {
                return false;
            }
            operation_output = Manifest{"qcodex.material-scan-manifest/3",
                {args.scope,
                    args.preview_lod.value_or(0),
                    "all_skins_declared_model_contexts_v2",
                    std::move(entries),
                    catalog_state},
                program.opened_observation().revision_key()};
            return true;
        }

        bool run_ledger(const ScanProgressSink &progress,
            std::span<const Source> sources,
            const MaterialScanRequest &args,
            const Visit &visit_source,
            ScanReport &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const CatalogState &catalog_state) {
            std::error_code filesystem_operation_error;
            std::filesystem::create_directories(args.output_directory, filesystem_operation_error);
            if (filesystem_operation_error) {
                operation_failure = diagnostics::Failure{"io_error",
                    io::error_message(filesystem_operation_error),
                    diagnostics::FailureKind::error,
                    filesystem_operation_error};
                return false;
            }
            io::FileLock lock;
            if (!io::FileLock::acquire(
                    args.output_directory / L"scan.lock", lock, operation_failure, stop, io::LockPolicy::try_once)) {
                return false;
            }
            const auto results = args.output_directory / L"scan-state.jsonl";
            const auto inflight = args.output_directory / L"inflight.txt";
            bool condition_read_2 = static_cast<bool>(!args.resume);
            if (condition_read_2) {
                std::error_code read_1_error;
                bool read_1 = std::filesystem::exists(results, read_1_error);
                if (read_1_error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(read_1_error), diagnostics::FailureKind::error, read_1_error};
                    return false;
                }
                condition_read_2 = static_cast<bool>(std::move(read_1));
            }
            if (condition_read_2) {
                operation_failure = diagnostics::Failure{"scan_exists",
                    qcodex::localization::message(
                        "message.scan.existing_results_jsonl_requires_resume_use_a_new_directory_for_a_different_run")};
                return false;
            }

            Manifest manifest;
            if (!scan_manifest(sources, args, catalog_state, manifest, operation_failure)) {
                return false;
            }
            const auto manifest_path = args.output_directory / L"manifest.json";
            bool condition_read_8 = static_cast<bool>(args.resume);
            if (condition_read_8) {
                std::error_code read_7_error;
                bool read_7 = std::filesystem::exists(results, read_7_error);
                if (read_7_error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(read_7_error), diagnostics::FailureKind::error, read_7_error};
                    return false;
                }
                condition_read_8 = static_cast<bool>(std::move(read_7));
            }
            if (condition_read_8) {
                std::error_code read_3_error;
                bool read_3 = std::filesystem::exists(manifest_path, read_3_error);
                if (read_3_error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(read_3_error), diagnostics::FailureKind::error, read_3_error};
                    return false;
                }
                bool condition_read_6 = static_cast<bool>(!std::move(read_3));
                if (!condition_read_6) {
                    std::string read_4;
                    if (!read_text(manifest_path, read_4, operation_failure)) {
                        return false;
                    }
                    bool same_identity;
                    if (!same_manifest_json(manifest, read_4, same_identity, operation_failure)) {
                        return false;
                    }
                    condition_read_6 = !same_identity;
                }
                if (condition_read_6) {
                    operation_failure = diagnostics::Failure{"scan_identity_changed",
                        qcodex::localization::message("message.scan.resume_input_or_runtime_changed")};
                    return false;
                }

            } else {
                std::string text;
                if (!json_text(manifest, text, operation_failure, true) ||
                    !write_text(manifest_path, text + "\n", operation_failure)) {
                    return false;
                }
            }

            Rows rows;
            if (!load_rows(results, rows, operation_failure)) {
                return false;
            }
            std::unique_ptr<Journal> journal;
            if (!Journal::open(results, journal, operation_failure)) {
                return false;
            }
            std::error_code read_9_error;
            bool read_9 = std::filesystem::exists(inflight, read_9_error);
            if (read_9_error) {
                operation_failure = diagnostics::Failure{
                    "io_error", io::error_message(read_9_error), diagnostics::FailureKind::error, read_9_error};
                return false;
            }
            if (std::move(read_9)) {
                std::string key;
                if (!read_text(inflight, key, operation_failure)) {
                    return false;
                }
                if (!key.empty() && !rows.contains(key)) {
                    Row row;
                    row.key = key;
                    row.status = "crashed";
                    if (!journal->append(row, operation_failure)) {
                        return false;
                    }

                    rows.emplace(key, std::move(row));
                }
            }
            bool cancelled = false;
            std::uint64_t scanned = 0;
            for (const auto &source : sources) {
                if (stop.stop_requested() || (args.limit && scanned >= *args.limit)) {
                    break;
                }
                if (rows.contains(source.key)) {
                    continue;
                }
                if (!write_text(inflight, source.key, operation_failure)) {
                    return false;
                }

                Row row;
                Row visited_value;
                if (diagnostics::Failure visited_failure; !visit_source(source, visited_value, visited_failure, stop)) {
                    if (visited_failure.kind == diagnostics::FailureKind::cancelled) {
                        if (!write_text(inflight, "", operation_failure)) {
                            return false;
                        }

                        cancelled = true;
                        break;
                    }
                    operation_failure = visited_failure;
                    return false;
                }
                row = std::move(visited_value);
                row.provider_inspection_shared.reset();
                for (auto &material : row.materials) {
                    material.provider_inspection.document = glz::raw_json{"{}"};
                    material.candidates.clear();
                    material.compilation.reset();
                    if (material.error) {
                        material.error->near_misses = {};
                        material.error->details = {};
                    }
                }
                if (!journal->append(row, operation_failure)) {
                    return false;
                }

                if (!write_text(inflight, "", operation_failure)) {
                    return false;
                }

                ++scanned;
                const auto errors = std::ranges::count_if(row.materials, [](const auto &m) {
                    return m.status == "error";
                });
                if (progress) {
                    progress({scanned, source.entry.name, row.status, std::uint64_t(errors)});
                }
                rows.insert_or_assign(source.key, std::move(row));
            }
            cancelled = cancelled || stop.stop_requested();
            Report read_10;
            if (!summary(rows, sources.size(), scanned, cancelled, read_10, operation_failure)) {
                return false;
            }
            auto report = (std::move(read_10));
            report.catalog = catalog_state;
            if (!catalog_state.complete.value_or(true)) {
                report.totals.enumeration_complete = false;
                report.totals.unknown_material_count.reset();
            }
            IssueReport issues;
            if (!issue_report(rows, report, issues, operation_failure) ||
                !write_issues(issues, args.output_directory, operation_failure)) {
                return false;
            }
            report.totals = issues.totals;
            std::string report_text;
            if (!json_text(issues, report_text, operation_failure, true) ||
                !write_text(args.output_directory / L"summary.json", report_text + "\n", operation_failure)) {
                return false;
            }
            if (!args.compare_directory.empty()) {
                Comparison read_12;
                if (!comparison(issues, args.compare_directory, manifest, read_12, operation_failure)) {
                    return false;
                }
                std::string comparison_text;
                if (!json_text(read_12, comparison_text, operation_failure, true) ||
                    !write_text(
                        args.output_directory / L"comparison.json", comparison_text + "\n", operation_failure)) {
                    return false;
                }
            }
            std::vector<MaterialScanGroupSummary> top;
            for (const auto &group : report.groups) {
                if (top.size() == 20) {
                    break;
                }
                MaterialScanGroupSummary item;
                static_cast<Geometry &>(item) = group;
                item.code = group.code;
                item.grouping = group.grouping;
                item.materials = group.materials;
                item.geometry_bases = group.geometry_bases;
                top.push_back(std::move(item));
            }
            std::string read_14;
            if (!io::encode_path(args.output_directory / L"issues.txt", read_14, operation_failure)) {
                return false;
            }
            operation_output = ScanReport{
                {"qcodex.material-scan-result/1", std::move(report.totals), std::move(top), std::move(read_14)},
                cancelled};
            return true;
        }
    } // namespace material_scan
    bool scan_catalog_materials(const ScanProgressSink &progress,
        const catalog::Service &catalog,
        const materials::Compiler &compiler,
        const source::SourceContext &installation,
        std::span<const std::string> material_types,
        const MaterialScanRequest &args,
        ScanReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        using namespace material_scan;
        CatalogState catalog_state;
        std::vector<catalog::CatalogEntry> entries;
        if (!select_sources(
                catalog, installation, material_types, args, entries, operation_failure, stop, catalog_state)) {
            return false;
        }
        std::vector<Source> sources;
        sources.reserve(entries.size());
        for (auto &entry : entries) {
            auto key = entry.ref.asset_id;
            sources.push_back({std::move(key), std::move(entry)});
        }
        ScanReport read_1;
        if (!run_ledger(progress,
                sources,
                args,
                [&](const Source &source,
                    Row &visitor_output,
                    diagnostics::Failure &visitor_failure,
                    std::stop_token cancel) -> bool {
            Row read_1;
            if (!visit(catalog, compiler, installation, source.entry, read_1, visitor_failure, cancel)) {
                return false;
            }
            visitor_output = std::move(read_1);
            return true;
        },
                read_1,
                operation_failure,
                stop,
                catalog_state)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
} // namespace qcodex::application

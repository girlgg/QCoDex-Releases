#include <stdexcept>
#include <qcodex/io/file_lock.hpp>
#include <qcodex/application/render.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/localization/message.hpp>
// Preview audit scheduling uses a QCoDex-owned journal format.
#include <qcodex/application/audit.hpp>
#include <qcodex/preview/capture.hpp>
#include <qcodex/vulkan/context.hpp>
#include <qcodex/render/device_cache.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <ostream>

namespace qcodex::application::audit_records {
    struct Diagnostic {
        std::string code, message;
        bool operator==(const Diagnostic &) const = default;
    };
    struct Identity {
        std::string provider, game, build;
    };
    struct Payload {
        std::string provider, format;
        std::uint32_t version = 0;
        std::vector<std::uint8_t> bytes;
    };
    /// @brief 审计固定的完整来源引用，路径已编码为 UTF-8，代次与序号保留 uint64。
    struct Reference {
        Identity identity;
        std::string adapter, reader, catalog, source, asset;
        std::uint64_t generation = 0, ordinal = 0;
        std::string path, revision, type;
        std::optional<std::string> observation, native_key, object;
        Payload payload;
    };
    struct Dictionary {
        std::string repository, branch;
        std::uint64_t generation = 0;
        bool ready = false;
        std::optional<Diagnostic> error;
        bool operator==(const Dictionary &) const = default;
    };
    struct Entry {
        std::string name, state;
        Reference ref;
    };
    struct Catalog {
        std::string id;
        std::string scope;
        std::optional<Dictionary> names;
        std::vector<Entry> entries;
    };
    /// @brief 完整输入与固定选项；续扫比较全部 JSON 成员，不忽略新增或未知成员。
    struct Manifest {
        std::string schema = "qcodex.preview-audit/2", resource_id;
        Identity identity;
        std::string input, adapter, asset_root;
        Catalog catalog;
        std::string content_kind, program_path;
        std::uint64_t program_size = 0;
        std::int64_t program_modified = 0;
        std::uint32_t max_edge = 0;
        bool gpu = false, validation = false;
        std::string capture_settings, performance_settings;
        std::optional<Reference> animation_ref;
        std::set<std::uint32_t> selected_lods;
        std::uint64_t denominator = 0;
        std::string visual_acceptance = "pending";
    };
    /// @brief 已提交日志行用于恢复调度的最小固定记录，其余证据不参与调度判定。
    struct AttemptRecord {
        std::string schema = "qcodex.preview-audit-row/1", asset_id;
        std::optional<std::uint32_t> lod;
        std::vector<std::uint32_t> discovered_lods;
        std::vector<std::string> categories;
        std::string status = "read_failed";
        bool attempt_complete = false, cancelled = false;
    };
    struct Lod {
        std::uint32_t value = 0;
    };
    struct LodManifest {
        std::uint32_t index = 0;
        std::uint64_t surfaces = 0;
        std::optional<std::string> unavailable;
    };
    /// @brief 预览模块报告中审计已经消费的字段，完整报告另行保留。
    struct InspectionFacts {
        bool conversion_ready = false;
        std::map<std::string, std::uint32_t> particles;
        std::vector<std::string> categories;
    };
    /// @brief 完整检查正文及审计已有的 GPU 状态注记，不重新组织模块报告字段。
    struct Inspection {
        glz::raw_json document;
        InspectionFacts facts;
        std::optional<std::string> gpu_status;
    };
    /// @brief 已验证 JSON 对象在最终编码时借用的成员列表，只用于 glz::merge 的字段位置。
    struct ObjectFields {
        std::string_view json;
    };
    struct Row : AttemptRecord {
        std::string name;
        std::optional<std::uint64_t> content_load_ns, desktop_inspection_ns;
        std::optional<std::string> input_sha256, reader_revision, logical_key, availability;
        std::optional<std::optional<std::string>> source_revision;
        std::optional<std::optional<Dictionary>> name_dictionary;
        std::optional<std::vector<LodManifest>> lod_manifest;
        std::optional<Inspection> inspection;
        std::optional<asset::ParticleRecord> particles;
        std::optional<Diagnostic> error;
        std::uint64_t elapsed_ns = 0;
    };
    struct Inflight {
        std::string asset_id;
        std::optional<std::uint32_t> lod;
    };
    struct PerformanceSelection {
        std::string workload = "steady";
        std::optional<std::string> animation_asset;
    };
    struct PrettyOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr PrettyOptions() {
            prettify = true;
        }
    };
    struct SparseOptions : serialization::JsonReadOptions {
        constexpr SparseOptions() {
            error_on_missing_keys = false;
        }
    };
}
template<> struct glz::meta<qcodex::application::audit_records::Identity> {
    using T = qcodex::application::audit_records::Identity;
    static constexpr auto value = glz::object("build", &T::build, "game", &T::game, "provider", &T::provider);
};
template<> struct glz::meta<qcodex::application::audit_records::Payload> {
    using T = qcodex::application::audit_records::Payload;
    static constexpr auto value =
        glz::object("bytes", &T::bytes, "format", &T::format, "provider", &T::provider, "version", &T::version);
};
template<> struct glz::meta<qcodex::application::audit_records::Reference> {
    using T = qcodex::application::audit_records::Reference;
    static constexpr auto value = glz::object("adapter",
        &T::adapter,
        "asset",
        &T::asset,
        "catalog",
        &T::catalog,
        "generation",
        &T::generation,
        "identity",
        &T::identity,
        "native_key",
        &T::native_key,
        "object",
        &T::object,
        "observation",
        &T::observation,
        "ordinal",
        &T::ordinal,
        "path",
        &T::path,
        "payload",
        &T::payload,
        "reader",
        &T::reader,
        "revision",
        &T::revision,
        "source",
        &T::source,
        "type",
        &T::type);
};
template<> struct glz::meta<qcodex::application::audit_records::Dictionary> {
    using T = qcodex::application::audit_records::Dictionary;
    static constexpr auto value = glz::object("branch",
        &T::branch,
        "error",
        &T::error,
        "generation",
        &T::generation,
        "ready",
        &T::ready,
        "repository",
        &T::repository);
};
template<> struct glz::meta<qcodex::application::audit_records::Entry> {
    using T = qcodex::application::audit_records::Entry;
    static constexpr auto value = glz::object("name", &T::name, "ref", &T::ref, "state", &T::state);
};
template<> struct glz::meta<qcodex::application::audit_records::Catalog> {
    using T = qcodex::application::audit_records::Catalog;
    static constexpr auto value =
        glz::object("entries", &T::entries, "id", &T::id, "names", &T::names, "scope", &T::scope);
};
template<> struct glz::meta<qcodex::application::audit_records::Manifest> {
    using T = qcodex::application::audit_records::Manifest;
    static constexpr auto value = glz::object("adapter",
        &T::adapter,
        "animation_ref",
        &T::animation_ref,
        "asset_root",
        &T::asset_root,
        "capture_settings",
        &T::capture_settings,
        "catalog",
        &T::catalog,
        "content_kind",
        &T::content_kind,
        "denominator",
        &T::denominator,
        "gpu",
        &T::gpu,
        "identity",
        &T::identity,
        "input",
        &T::input,
        "max_edge",
        &T::max_edge,
        "performance_settings",
        &T::performance_settings,
        "program_modified",
        &T::program_modified,
        "program_path",
        &T::program_path,
        "program_size",
        &T::program_size,
        "resource_id",
        &T::resource_id,
        "schema",
        &T::schema,
        "selected_lods",
        &T::selected_lods,
        "validation",
        &T::validation,
        "visual_acceptance",
        &T::visual_acceptance);
};
template<> struct glz::meta<qcodex::application::audit_records::Diagnostic> {
    using T = qcodex::application::audit_records::Diagnostic;
    static constexpr auto value = glz::object("code", &T::code, "message", &T::message);
};

template<> struct glz::from<glz::JSON, qcodex::application::audit_records::Lod> {
    template<auto Options> static void op(auto &value, auto &ctx, auto &it, auto end) {
        glz::raw_json_view token;
        glz::parse<glz::JSON>::op<Options>(token, ctx, it, end);
        if (bool(ctx.error)) {
            return;
        }
        const auto first = token.str.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos || token.str[first] == '-') {
            ctx.error = glz::error_code::parse_number_failure;
            return;
        }
        qcodex::serialization::read_integer(token, value.value, ctx);
    }
};
template<> struct glz::meta<qcodex::application::audit_records::AttemptRecord> {
    using T = qcodex::application::audit_records::AttemptRecord;
    static constexpr auto read_lod = [](T &value, glz::raw_json_view raw, glz::context &ctx) {
        if (raw.str == "null") {
            value.lod.reset();
            return;
        }
        qcodex::application::audit_records::Lod lod;
        if (const auto error = glz::read<qcodex::serialization::JsonReadOptions{}>(lod, raw.str)) {
            ctx.error = error.ec;
        } else {
            value.lod = lod.value;
        }
    };
    static constexpr auto read_lods = [](T &value, glz::raw_json_view raw, glz::context &ctx) {
        std::vector<qcodex::application::audit_records::Lod> lods;
        if (const auto error = glz::read<qcodex::serialization::JsonReadOptions{}>(lods, raw.str)) {
            ctx.error = error.ec;
        } else {
            value.discovered_lods.clear();
            for (const auto &lod : lods) {
                value.discovered_lods.push_back(lod.value);
            }
        }
    };
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "asset_id",
        &T::asset_id,
        "lod",
        glz::custom<read_lod, &T::lod>,
        "discovered_lods",
        glz::custom<read_lods, &T::discovered_lods>,
        "categories",
        &T::categories,
        "status",
        &T::status,
        "attempt_complete",
        &T::attempt_complete,
        "cancelled",
        &T::cancelled);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::application::audit_records::Row> {
    using T = qcodex::application::audit_records::Row;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "asset_id",
        &T::asset_id,
        "lod",
        &T::lod,
        "discovered_lods",
        &T::discovered_lods,
        "categories",
        &T::categories,
        "status",
        &T::status,
        "attempt_complete",
        &T::attempt_complete,
        "cancelled",
        &T::cancelled,
        "name",
        &T::name,
        "content_load_ns",
        &T::content_load_ns,
        "desktop_inspection_ns",
        &T::desktop_inspection_ns,
        "input_sha256",
        &T::input_sha256,
        "reader_revision",
        &T::reader_revision,
        "logical_key",
        &T::logical_key,
        "availability",
        &T::availability,
        "source_revision",
        &T::source_revision,
        "name_dictionary",
        &T::name_dictionary,
        "lod_manifest",
        &T::lod_manifest,
        "inspection",
        &T::inspection,
        "particles",
        &T::particles,
        "error",
        &T::error,
        "elapsed_ns",
        &T::elapsed_ns);
    template<class V> static constexpr bool skip_if(const V &value, std::string_view field, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value && field != "lod";
        } else {
            return false;
        }
    }
};

template<> struct glz::to<glz::JSON, qcodex::application::audit_records::ObjectFields> {
    template<auto Options> static void op(const auto &value, auto &ctx, auto &buffer, auto &index) {
        auto text = value.json;
        const auto first = text.find_first_not_of(" \t\r\n"), last = text.find_last_not_of(" \t\r\n");
        if (first == text.npos || last <= first || text[first] != '{' || text[last] != '}') {
            ctx.error = glz::error_code::syntax_error;
            return;
        }
        text = text.substr(first + 1, last - first - 1);
        if (text.find_first_not_of(" \t\r\n") == text.npos) {
            return;
        }
        glz::serialize<glz::JSON>::op<Options>(glz::raw_json_view{text}, ctx, buffer, index);
    }
};
template<> struct glz::to<glz::JSON, qcodex::application::audit_records::Inspection> {
    template<auto Options> static void op(const auto &value, auto &ctx, auto &buffer, auto &index) {
        if (value.gpu_status) {
            glz::serialize<glz::JSON>::op<Options>(
                glz::merge{qcodex::application::audit_records::ObjectFields{value.document.str},
                    glz::obj{"gpu", glz::obj{"status", *value.gpu_status}}},
                ctx,
                buffer,
                index);
        } else {
            glz::serialize<glz::JSON>::op<Options>(value.document, ctx, buffer, index);
        }
    }
};

namespace qcodex::application {
    namespace {
        using namespace audit_records;

        diagnostics::Failure file_error(localization::Text text) {
            const auto code = std::error_code(GetLastError(), std::system_category());
            return {"io_error", std::move(text), diagnostics::FailureKind::error, code};
        }
        using Key = std::pair<std::string, std::uint32_t>;
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point from) {
            return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - from).count());
        }
        diagnostics::Failure corrupt(localization::Text text) {
            return diagnostics::Failure{"audit_corrupt", text};
        }
        template<class T>
        bool encode(const T &value, std::string &output, diagnostics::Failure &failure, bool pretty = false) {
            std::string text;
            const auto error = pretty ? glz::write<PrettyOptions{}>(value, text)
                                      : glz::write<serialization::JsonWriteOptions{}>(value, text);
            if (error) {
                failure = {"invalid_content", glz::format_error(error, text)};
                return false;
            }
            if (!io::valid_utf8(text)) {
                failure = {"invalid_content", "Audit JSON output is not valid UTF-8"};
                return false;
            }
            if (const auto invalid = glz::validate_json(text)) {
                failure = {"invalid_content", glz::format_error(invalid, text)};
                return false;
            }
            output = std::move(text);
            return true;
        }
        template<auto Options = serialization::JsonReadOptions{}, class T>
        bool decode(
            std::string_view text, T &output, diagnostics::Failure &failure, std::string_view code = "audit_corrupt") {
            T candidate;
            if (!io::valid_utf8(text)) {
                failure = {std::string(code), "Audit JSON input is not valid UTF-8"};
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
        bool publish(const std::filesystem::path &path, const T &value, diagnostics::Failure &failure) {
            std::string text;
            if (!encode(value, text, failure, true)) {
                return false;
            }
            text += '\n';
            return io::publish_atomically(path, std::as_bytes(std::span(text.data(), text.size())), failure);
        }
        bool inspect_report(std::string text, Inspection &output, diagnostics::Failure &failure) {
            Inspection result;
            if (!decode(text, result.facts, failure, "invalid_content")) {
                return false;
            }
            result.document.str = std::move(text);
            output = std::move(result);
            return true;
        }
        template<class T>
        bool read_json(
            const std::filesystem::path &path, T &operation_output, diagnostics::Failure &operation_failure) {
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                return false;
            }
            const auto size = file.opened_observation().size;
            if (size > SIZE_MAX) {
                operation_failure = diagnostics::Failure{"resource_limit", "Audit JSON exceeds addressable memory"};
                return false;
            }
            std::vector<std::byte> bytes;
            if (!file.read_bytes(0, std::size_t(size), bytes, operation_failure)) {
                return false;
            }
            if (!file.verify(operation_failure)) {
                return false;
            }

            return decode(std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size()),
                operation_output,
                operation_failure);
        }

        Identity identity(const source::FormatIdentity &id) {
            return {id.provider_id, id.family_id, id.format_version};
        }
        bool reference(const asset::AssetRef &ref, Reference &output, diagnostics::Failure &failure) {
            std::string path;
            if (!io::encode_path(ref.source_path, path, failure)) {
                return false;
            }
            output = {identity(ref.identity),
                ref.adapter_revision,
                ref.reader_revision,
                ref.catalog_id,
                ref.source_id,
                ref.asset_id,
                ref.source_generation,
                ref.ordinal,
                std::move(path),
                ref.source_revision,
                ref.type_id,
                ref.source_observation,
                ref.native_key,
                ref.object_key,
                {ref.payload.provider_id, ref.payload.format, ref.payload.version, ref.payload.bytes}};
            return true;
        }
        std::optional<Dictionary> dictionary(const std::optional<names::SnapshotState> &value) {
            if (!value) {
                return {};
            }
            Dictionary result{value->identity.source.repository,
                value->identity.source.branch,
                value->identity.generation,
                value->ready,
                {}};
            if (value->error) {
                result.error = Diagnostic{value->error->code, localization::render(value->error->message, "en")};
            }
            return result;
        }
        struct Attempt {
            bool complete = false, cancelled = false;
            std::set<std::uint32_t> discovered;
            std::set<std::string> categories;
            std::string status;
        };
        using State = std::map<Key, Attempt>;
        bool accept(State &state, const AttemptRecord &row, diagnostics::Failure &failure) {
            if (row.schema != "qcodex.preview-audit-row/1") {
                failure = corrupt(localization::message("message.audit.unknown_audit_journal_schema"));
                return false;
            }
            const Key key{row.asset_id, row.lod.value_or(0)};
            if (key.first.empty()) {
                failure = corrupt(localization::message("message.audit.empty_audit_occurrence"));
                return false;
            }
            auto &current = state[key];
            current.cancelled = row.cancelled;
            current.complete = row.attempt_complete && !current.cancelled;
            current.status = row.status;
            current.discovered.insert(row.discovered_lods.begin(), row.discovered_lods.end());
            current.categories.clear();
            current.categories.insert(row.categories.begin(), row.categories.end());
            return true;
        }
        bool recover(
            const std::filesystem::path &path, State &operation_output, diagnostics::Failure &operation_failure) {
            State state;
            std::uint64_t committed = 0;
            // 先关闭 journal 的 ifstream，再按 committed 长度截断文件，保留文件句柄提前释放。
            {
                std::error_code read_1_error;
                bool read_1 = std::filesystem::exists(path, read_1_error);
                if (read_1_error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(read_1_error), diagnostics::FailureKind::error, read_1_error};
                    return false;
                }
                if (!read_1) {
                    operation_output = std::move(state);
                    return true;
                }
                std::ifstream file(path, std::ios::binary);
                if (!file) {
                    operation_failure = diagnostics::Failure{
                        "io_error", qcodex::localization::message("message.audit.cannot_read_audit_journal")};
                    return false;
                }
                std::string line;
                while (std::getline(file, line)) {
                    if (file.eof()) {
                        break;
                    }

                    AttemptRecord row;
                    if (!decode(line, row, operation_failure) || !accept(state, row, operation_failure)) {
                        return false;
                    }

                    committed += line.size() + 1;
                }
                if (file.bad()) {
                    operation_failure = diagnostics::Failure{
                        "io_error", qcodex::localization::message("message.audit.cannot_finish_reading_audit_journal")};
                    return false;
                }
            }
            std::error_code read_2_error;
            std::uintmax_t read_2 = std::filesystem::file_size(path, read_2_error);
            if (read_2_error) {
                operation_failure = diagnostics::Failure{
                    "io_error", io::error_message(read_2_error), diagnostics::FailureKind::error, read_2_error};
                return false;
            }
            if (committed < read_2) {
                std::error_code filesystem_operation_error;
                std::filesystem::resize_file(path, committed, filesystem_operation_error);
                if (filesystem_operation_error) {
                    operation_failure = diagnostics::Failure{"io_error",
                        io::error_message(filesystem_operation_error),
                        diagnostics::FailureKind::error,
                        filesystem_operation_error};
                    return false;
                }
            }
            operation_output = std::move(state);
            return true;
        }
        class Journal final {
        public:
            static bool open(const std::filesystem::path &path,
                std::unique_ptr<Journal> &operation_output,
                diagnostics::Failure &operation_failure) {
                auto value = std::unique_ptr<Journal>(new Journal());
                value->file = CreateFileW(
                    path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (value->file == INVALID_HANDLE_VALUE) {
                    operation_failure =
                        file_error(localization::message("message.audit.cannot_open_audit_journal_writer"));
                    return false;
                }
                const LARGE_INTEGER end{};
                if (!SetFilePointerEx(value->file, end, nullptr, FILE_END)) {
                    operation_failure = file_error(localization::message("message.audit.cannot_seek_audit_journal"));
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
            bool append(const Row &row, diagnostics::Failure &operation_failure) {
                std::string encoded, bytes;
                if (!encode(row, encoded, operation_failure)) {
                    return false;
                }
                // 检查正文可带格式换行；JSONL 的一次提交仍必须严格占一行。
                if (const auto error = glz::minify_json(encoded, bytes)) {
                    operation_failure = {"invalid_content", glz::format_error(error, encoded)};
                    return false;
                }
                bytes += '\n';
                std::size_t at = 0;
                while (at < bytes.size()) {
                    DWORD wrote = 0;
                    if (!WriteFile(this->file,
                            bytes.data() + at,
                            DWORD(std::min(bytes.size() - at, std::size_t(MAXDWORD))),
                            &wrote,
                            nullptr) ||
                        !wrote) {
                        operation_failure =
                            file_error(localization::message("message.audit.cannot_append_audit_journal"));
                        return false;
                    }
                    at += wrote;
                }
                if (!FlushFileBuffers(this->file)) {
                    operation_failure = file_error(localization::message("message.audit.cannot_flush_audit_journal"));
                    return false;
                }
                return true;
            }
            Journal(const Journal &) = delete;
            Journal &operator=(const Journal &) = delete;

        private:
            Journal() = default;
            HANDLE file = INVALID_HANDLE_VALUE;
        };
        bool executable(std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) {
            std::wstring path(32768, L'\0');
            const auto count = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
            if (!count || count >= path.size()) {
                operation_failure = diagnostics::Failure{
                    "io_error", qcodex::localization::message("message.audit.cannot_locate_application_executable")};
                return false;
            }
            path.resize(count);
            operation_output = std::move(path);
            return true;
        }
        bool verify(const catalog::Service &catalog,
            const source::SourceContext &installation,
            const asset::AssetRef &ref,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            catalog::CatalogEntry read_1;
            if (!catalog.asset(installation, ref.asset_id, read_1, operation_failure, stop)) {
                return false;
            }
            if (std::move(read_1).ref != ref) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message(
                        "message.audit.audit_occurrence_changed_from_its_frozen_catalog_reference")};
                return false;
            }
            return true;
        }
    } // namespace
    bool audit_preview(const exporting::Service &exports,
        const catalog::Service &catalog,
        const preview::Service &previews,
        const sources::Library &library,
        jobs::Executor &jobs,
        const application::MaterialServices &materials,
        const PreviewAuditRequest &options,
        const PerformanceInput *prepared_performance,
        AuditReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const AuditProgressSink &progress) {
        const auto started = Clock::now();
        source::Registration registration;
        if (!library.inspect(options.registration, registration, operation_failure, stop)) {
            return false;
        }
        const auto &installation = registration.installation;
        const auto models = previews.native_types(installation, {"qcodex.preview.input.model", 1});
        const auto scenes = previews.native_types(installation, {"qcodex.preview.input.scene", 1});
        const auto particles = previews.particle_types(installation);
        if (options.particles && (particles.empty() || !options.lods.empty())) {
            operation_failure = {
                "invalid_arguments", "Particle audit requires declared particle types and no LOD selection"};
            return false;
        }
        if (!options.particles && models.size() != 1) {
            operation_failure = diagnostics::Failure{"unsupported_operation",
                qcodex::localization::message("message.audit.audit_requires_one_provider_declared_model_type")};
            return false;
        }
        std::vector<catalog::CatalogEntry> entries;
        std::set<std::string> selected_types;
        catalog::CatalogStatus catalog_status;
        std::optional<Dictionary> name_state;
        {
            catalog::ReadSession view;
            if (!catalog.read_session(installation, view, operation_failure, stop)) {
                return false;
            }
            for (const auto &id : options.assets) {
                catalog::CatalogEntry read_1;
                if (!view.asset(id, read_1, operation_failure)) {
                    return false;
                }
                selected_types.insert(read_1.ref.type_id);
                entries.push_back(std::move(read_1));
            }
            const bool scene =
                selected_types.size() == 1 && std::ranges::find(scenes, *selected_types.begin()) != scenes.end();
            if ((options.particles || !scene) && std::ranges::any_of(selected_types, [&](const auto &type) {
                return options.particles ? !std::ranges::contains(particles, type) : type != models.front();
            })) {
                if (options.particles) {
                    operation_failure = {
                        "invalid_arguments", "Only declared particle assets can be selected for particle inspection"};
                } else {
                    operation_failure = diagnostics::Failure{"invalid_arguments",
                        qcodex::localization::message(
                            "message.audit.select_models_or_scenes_of_one_declared_type_per_audit")};
                }
                return false;
            }
            catalog::CatalogQuery query;
            query.type_ids = options.particles
                ? particles
                : std::vector<std::string>{scene ? *selected_types.begin() : models.front()};
            if (!options.assets.empty()) {
                query.limit = 1;
                catalog::CatalogPage page;
                if (!view.query(page, operation_failure, query)) {
                    return false;
                }
                catalog_status = page.status;
                name_state = dictionary(page.name_dictionary);
            } else {
                for (;;) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    catalog::CatalogPage page;
                    if (!view.query(page, operation_failure, query)) {
                        return false;
                    }
                    catalog_status = page.status;
                    name_state = dictionary(page.name_dictionary);
                    for (auto &entry : page.entries) {
                        entries.push_back(std::move(entry));
                    }
                    query.cursor = std::move(page.next_cursor);
                    if (!query.cursor) {
                        break;
                    }
                }
            }
        }
        std::ranges::sort(entries, {}, [](const auto &entry) {
            return entry.ref.asset_id;
        });
        entries.erase(std::unique(entries.begin(),
                          entries.end(),
                          [](const auto &a, const auto &b) {
            return a.ref.asset_id == b.ref.asset_id;
        }),
            entries.end());
        if (options.particles) {
            std::ranges::stable_sort(entries, {}, [](const auto &entry) {
                return std::tie(entry.ref.source_path, entry.ref.payload.bytes, entry.ref.ordinal);
            });
        }
        std::set<std::string> ids;
        std::vector<Entry> frozen;
        for (const auto &e : entries) {
            ids.insert(e.ref.asset_id);
            Reference read_2;
            if (!reference(e.ref, read_2, operation_failure)) {
                return false;
            }
            frozen.push_back({e.name, e.state, std::move(read_2)});
        }
        for (const auto &id : options.assets) {
            if (!ids.contains(id)) {
                operation_failure = diagnostics::Failure{"invalid_arguments",
                    qcodex::localization::message(
                        "message.audit.selected_occurrence_is_outside_the_frozen_audit_domain")};
                return false;
            }
        }
        const bool scene = !entries.empty() && std::ranges::find(scenes, entries.front().ref.type_id) != scenes.end();
        const std::set<std::uint32_t> selected_lods(options.lods.begin(), options.lods.end());
        std::filesystem::path read_3;
        if (!executable(read_3, operation_failure)) {
            return false;
        }
        io::ReadOnlyFile program;
        if (!io::ReadOnlyFile::open(std::move(read_3), program, operation_failure)) {
            return false;
        }
        std::string program_path;
        if (!io::encode_path(io::path_key(program.path()), program_path, operation_failure)) {
            return false;
        }
        if (!program.verify(operation_failure)) {
            return false;
        }

        std::string capture_settings = options.particles && options.gpu
            ? R"({"schema":"qcodex.preview-capture/1","pipeline":"ff","width":960,"height":540,"effect_time_seconds":0.5})"
            : "{}";
        std::unique_ptr<io::ReadOnlyFile> settings_file;
        if (!options.capture_settings.empty()) {
            io::ReadOnlyFile read_4;
            if (!io::ReadOnlyFile::open(options.capture_settings, read_4, operation_failure)) {
                return false;
            }
            settings_file = std::make_unique<io::ReadOnlyFile>(std::move(read_4));
            const auto size = settings_file->opened_observation().size;
            if (size > 4 * 1024 * 1024) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.audit.capture_settings_exceed_4_mib")};
                return false;
            }
            std::vector<std::byte> bytes;
            if (!settings_file->read_bytes(0, std::size_t(size), bytes, operation_failure, stop)) {
                return false;
            }
            capture_settings.assign(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            if (!settings_file->verify(operation_failure)) {
                return false;
            }
        }
        preview::CaptureSettings parsed;
        if (options.gpu) {
            if (!preview::read_capture_settings(capture_settings, parsed, operation_failure)) {
                return false;
            }
        }
        std::string performance_settings;
        std::optional<asset::AssetRef> animation_ref;
        std::shared_ptr<const asset::SourceAnimation> performance_animation;
        if (!options.performance_settings.empty()) {
            if (!prepared_performance) {
                throw std::logic_error("Performance input must be prepared before runtime creation");
            }
            if (!prepared_performance->file->verify(operation_failure)) {
                return false;
            }

            performance_settings = prepared_performance->text;
            audit_records::PerformanceSelection config;
            if (!decode<SparseOptions{}>(performance_settings, config, operation_failure)) {
                return false;
            }
            if (config.workload == "playback") {
                if (!config.animation_asset) {
                    operation_failure = corrupt("Playback performance settings lack animation_asset");
                    return false;
                }
                catalog::ReadSession view;
                if (!catalog.read_session(installation, view, operation_failure, stop)) {
                    return false;
                }
                catalog::CatalogPage read_5;
                if (!view.query(read_5, operation_failure)) {
                    return false;
                }
                if (std::move(read_5).status.generation != catalog_status.generation) {
                    operation_failure = diagnostics::Failure{"audit_identity_changed",
                        qcodex::localization::message("message.audit.catalog_changed_during_performance_planning")};
                    return false;
                }
                catalog::CatalogEntry read_6;
                if (!view.asset(*config.animation_asset, read_6, operation_failure)) {
                    return false;
                }
                animation_ref = std::move(read_6).ref;
            }
        }
        std::optional<Reference> frozen_animation;
        if (animation_ref) {
            Reference read_7;
            if (!reference(*animation_ref, read_7, operation_failure)) {
                return false;
            }
            frozen_animation = std::move(read_7);
        }
        std::error_code read_8_error;
        std::filesystem::path read_8 = std::filesystem::canonical(installation.input, read_8_error);
        if (read_8_error) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(read_8_error), diagnostics::FailureKind::error, read_8_error};
            return false;
        }
        std::string read_9;
        if (!io::encode_path(std::move(read_8), read_9, operation_failure)) {
            return false;
        }
        std::error_code read_10_error;
        std::filesystem::path read_10 = std::filesystem::canonical(installation.asset_root, read_10_error);
        if (read_10_error) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(read_10_error), diagnostics::FailureKind::error, read_10_error};
            return false;
        }
        std::string read_11;
        if (!io::encode_path(std::move(read_10), read_11, operation_failure)) {
            return false;
        }
        const Manifest expected{"qcodex.preview-audit/2",
            registration.id,
            identity(installation.identity),
            std::move(read_9),
            installation.adapter_revision,
            std::move(read_11),
            {catalog_status.catalog_id, catalog_status.scope, name_state, std::move(frozen)},
            options.particles ? "particles"
                : scene       ? "scene"
                              : "model",
            std::move(program_path),
            program.opened_observation().size,
            program.opened_observation().modified,
            options.max_edge,
            options.gpu,
            options.validation,
            capture_settings,
            performance_settings,
            frozen_animation,
            selected_lods,
            entries.size(),
            options.particles ? "not_checked" : "pending"};
        std::error_code options_output_directory_directory_created;
        std::filesystem::create_directories(options.output_directory, options_output_directory_directory_created);
        if (options_output_directory_directory_created) {
            operation_failure = diagnostics::Failure{"io_error",
                io::error_message(options_output_directory_directory_created),
                diagnostics::FailureKind::error,
                options_output_directory_directory_created};
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(
                options.output_directory / L"audit.lock", lock, operation_failure, stop, io::LockPolicy::try_once)) {
            return false;
        }
        const auto manifest = options.output_directory / L"manifest.json";
        const auto results = options.output_directory / L"results.jsonl";
        const auto inflight = options.output_directory / L"inflight.json";
        if (options.resume) {
            glz::generic_sorted_u64 read_12;
            if (!read_json(manifest, read_12, operation_failure)) {
                return false;
            }
            std::string actual_identity, expected_identity;
            if (!encode(read_12, actual_identity, operation_failure) ||
                !encode(expected, expected_identity, operation_failure)) {
                return false;
            }
            if (actual_identity != expected_identity) {
                operation_failure = diagnostics::Failure{"audit_identity_changed",
                    qcodex::localization::message(
                        "message.audit.audit_build_catalog_program_or_options_changed_use_a_new_output_directory")};
                return false;
            }

        } else {
            std::error_code read_13_error;
            bool read_13 = std::filesystem::exists(results, read_13_error);
            if (read_13_error) {
                operation_failure = diagnostics::Failure{
                    "io_error", io::error_message(read_13_error), diagnostics::FailureKind::error, read_13_error};
                return false;
            }
            if (read_13) {
                operation_failure = diagnostics::Failure{"audit_exists",
                    qcodex::localization::message(
                        "message.audit.audit_results_already_exist_use_resume_or_a_new_output_directory")};
                return false;
            }
            std::string text;
            if (!encode(expected, text, operation_failure, true)) {
                return false;
            }
            if (!io::publish_new_atomically(
                    manifest, [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
                return write(std::as_bytes(std::span(text.data(), text.size())), stream_failure);
            }, operation_failure, stop)) {
                return false;
            }
        }
        State state;
        if (!recover(results, state, operation_failure)) {
            return false;
        }
        for (const auto &[key, value] : state) {
            if (!ids.contains(key.first) || !selected_lods.empty() && !selected_lods.contains(key.second)) {
                operation_failure = corrupt(qcodex::localization::message(
                    "message.audit.audit_journal_contains_an_occurrence_or_lod_outside_the_frozen_scope"));
                return false;
            }
        }
        std::unique_ptr<Journal> journal;
        if (!Journal::open(results, journal, operation_failure)) {
            return false;
        }
        if (!publish(inflight, glz::obj{}, operation_failure)) {
            return false;
        }

        std::filesystem::path captures;
        std::shared_ptr<vulkan::Context> context;
        std::shared_ptr<render::DeviceCache> device_programs;
        auto validation = std::make_shared<vulkan::ValidationLog>();
        std::uint64_t new_assets = 0, new_attempts = 0, device_ns = 0;
        const auto eligible = [&](std::uint32_t lod) {
            return selected_lods.empty() || selected_lods.contains(lod);
        };
        for (const auto &entry : entries) {
            if (stop.stop_requested()) {
                break;
            }
            if (!options.assets.empty() &&
                std::ranges::find(options.assets, entry.ref.asset_id) == options.assets.end()) {
                continue;
            }
            std::deque<std::uint32_t> queue;
            if (selected_lods.empty()) {
                queue.push_back(0);
            } else {
                queue.insert(queue.end(), selected_lods.begin(), selected_lods.end());
            }
            for (auto it = state.lower_bound({entry.ref.asset_id, 0});
                it != state.end() && it->first.first == entry.ref.asset_id;
                ++it) {
                queue.insert(queue.end(), it->second.discovered.begin(), it->second.discovered.end());
            }
            std::set<std::uint32_t> visited;
            bool asset_attempted = false;
            while (!queue.empty() && !stop.stop_requested()) {
                const auto lod = queue.front();
                queue.pop_front();
                if (!eligible(lod) || !visited.insert(lod).second) {
                    continue;
                }
                const Key key{entry.ref.asset_id, lod};
                const auto prior = state.find(key);
                if (prior != state.end() && !prior->second.cancelled &&
                    (prior->second.complete || !options.retry_failed)) {
                    continue;
                }
                if (!asset_attempted) {
                    if (options.limit && new_assets >= *options.limit) {
                        break;
                    }
                    ++new_assets;
                    asset_attempted = true;
                }
                const auto attempt_started = Clock::now();
                Row row;
                row.asset_id = entry.ref.asset_id;
                row.name = entry.name;
                if (!options.particles) {
                    row.lod = lod;
                }
                if (!publish(inflight, Inflight{entry.ref.asset_id, row.lod}, operation_failure)) {
                    return false;
                }

                bool no_geometry = false;
                std::string stage = "read_failed";
                if (diagnostics::Failure attempt_failure; ![&]() -> bool {
                    try {
                        if ((stop).stop_requested()) {
                            attempt_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        if (!verify(catalog, installation, entry.ref, attempt_failure, stop)) {
                            return false;
                        }

                        if (options.particles) {
                            const auto reading = Clock::now();
                            std::shared_ptr<const asset::SourceRecord> record;
                            if (!catalog.record_shared(installation,
                                    entry.ref,
                                    record,
                                    attempt_failure,
                                    stop,
                                    options.assets.empty() && !options.gpu
                                        ? asset::RecordProjection::particles
                                        : asset::RecordProjection::particle_dependencies)) {
                                return false;
                            }
                            row.content_load_ns = elapsed(reading);
                            row.input_sha256 = record->input_sha256;
                            row.reader_revision = record->reader_revision;
                            row.source_revision.emplace(record->observation_key);
                            row.logical_key = record->record.logical_key;
                            if (!record->particles) {
                                attempt_failure = {"unsupported_layout", "No particle structure available"};
                                return false;
                            }
                            std::set<std::string> categories;
                            for (const auto &component : record->particles->components) {
                                for (const auto &module : component.modules) {
                                    if (module.enabled) {
                                        categories.insert(
                                            std::format("{}:{}", *module.enabled ? "enabled" : "disabled", module.tag));
                                    }
                                }
                                for (const auto &issue : component.issues) {
                                    categories.insert(issue.substr(0, issue.find(':')));
                                }
                            }
                            if (record->particles->dependencies && !record->particles->dependencies->issues.empty()) {
                                categories.insert("dependency_diagnostics");
                            }
                            row.particles = *record->particles;
                            row.categories.assign(categories.begin(), categories.end());
                            row.attempt_complete = !categories.contains("incomplete");
                            row.status = !row.attempt_complete      ? "partial"
                                : row.particles->components.empty() ? "empty"
                                                                    : "inspected";
                            if (!options.gpu || row.particles->components.empty()) {
                                return true;
                            }
                            // 与独立预览使用相同的声明集合。没有绑定时不创建空白 GPU 文档。
                            if (!row.particles->dependencies || row.particles->dependencies->images.empty()) {
                                row.status = "no_particle_bindings";
                                return true;
                            }
                            row.attempt_complete = false;
                            stage = "particle_preview_failed";
                        }
                        preview::Request request;
                        request.origin = preview::AssetOrigin{entry.ref};
                        request.previewer_id = options.particles ? "builtin.preview.particle"
                            : scene                              ? "builtin.preview.scene"
                                                                 : "builtin.preview.model";
                        request.max_edge = options.max_edge;

                        if (!options.particles) {
                            request.configuration.values["lod"] = lod;
                        }
                        const auto reading = Clock::now();
                        qcodex::preview::Session session;
                        if (!previews.open(installation, std::move(request), session, attempt_failure)) {
                            return false;
                        }
                        std::shared_ptr<const preview::Snapshot> snapshot;
                        std::shared_ptr<const qcodex::preview::Snapshot> loaded_snapshot_value;
                        diagnostics::Failure loaded_snapshot_failure;
                        const bool loaded_snapshot = session.wait(loaded_snapshot_value, loaded_snapshot_failure, stop);
                        if (!loaded_snapshot) {
                            session.cancel();
                            session.wait_idle();
                            attempt_failure = loaded_snapshot_failure;
                            return false;
                        }
                        snapshot = std::move(loaded_snapshot_value);
                        row.content_load_ns = row.content_load_ns.value_or(0) + elapsed(reading);
                        if (!preview::verify_source(snapshot->source, attempt_failure)) {
                            return false;
                        }

                        stage = "inspection_failed";
                        const auto source = [&](const auto &value) -> bool {
                            row.input_sha256 = value.input_sha256;
                            row.reader_revision = value.reader_revision;
                            row.source_revision.emplace(value.observation_key);
                            row.name_dictionary.emplace(dictionary(value.name_dictionary));
                            // 粒子定义可只消费文件内键。目录显示名仍由清单冻结，若读取器使用词库则必须核对版本。
                            if ((!options.particles || value.name_dictionary) && *row.name_dictionary != name_state) {
                                attempt_failure = diagnostics::Failure{"audit_identity_changed",
                                    qcodex::localization::message(
                                        "message.audit.name_dictionary_changed_from_the_frozen_audit_view")};
                                return false;
                            }
                            return true;
                        };
                        if (const auto *model =
                                std::get_if<std::shared_ptr<const asset::SourceModel>>(&snapshot->source)) {
                            if (!source(**model)) {
                                return false;
                            }

                            row.logical_key = (**model).model.logical_key;
                            std::vector<LodManifest> lods;
                            for (const auto &value : (**model).model.lods) {
                                row.discovered_lods.push_back(value.index);
                                lods.push_back({value.index,
                                    value.surface_count,
                                    localization::render_optional(value.unavailable_reason, "en")});
                                if (value.index == lod && value.unavailable_reason == "no_geometry_declared") {
                                    no_geometry = true;
                                }
                            }
                            row.lod_manifest = std::move(lods);
                        } else if (const auto *world =
                                       std::get_if<std::shared_ptr<const asset::SourceScene>>(&snapshot->source)) {
                            if (!source(**world)) {
                                return false;
                            }

                            row.logical_key = (**world).scene.logical_key;
                        } else if (const auto *partial =
                                       std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(
                                           &snapshot->source)) {
                            if (!source(**partial)) {
                                return false;
                            }

                            row.logical_key = (**partial).scene.logical_key;
                            row.availability = (**partial).scene.meshes.empty() ? "unavailable"
                                : (**partial).coverage.complete()               ? "ready"
                                                                                : "partial";
                        } else {
                            attempt_failure = diagnostics::Failure{"invalid_preview",
                                qcodex::localization::message(
                                    "message.audit.audit_source_is_outside_its_declared_geometry_domain")};
                            return false;
                        }
                        auto settings = parsed;
                        const auto &backend = *materials.select(*snapshot, settings);
                        const auto inspecting = Clock::now();
                        Inspection report;
                        if (options.gpu) {
                            stage = "render_failed";
                            if (captures.empty()) {
                                const auto root = options.output_directory / L"captures";
                                std::error_code filesystem_operation_error;
                                std::filesystem::create_directories(root, filesystem_operation_error);
                                if (filesystem_operation_error) {
                                    attempt_failure = diagnostics::Failure{"io_error",
                                        io::error_message(filesystem_operation_error),
                                        diagnostics::FailureKind::error,
                                        filesystem_operation_error};
                                    return false;
                                }
                                std::filesystem::path read_1;
                                if (!io::decode_path(
                                        std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                                            "-" + std::to_string(GetCurrentProcessId()),
                                        read_1,
                                        attempt_failure)) {
                                    return false;
                                }
                                captures = root / std::move(read_1);
                                std::error_code read_2_error;
                                bool read_2 = std::filesystem::create_directory(captures, read_2_error);
                                if (read_2_error) {
                                    attempt_failure = diagnostics::Failure{"io_error",
                                        io::error_message(read_2_error),
                                        diagnostics::FailureKind::error,
                                        read_2_error};
                                    return false;
                                }
                                if (!read_2) {
                                    attempt_failure = diagnostics::Failure{"output_exists",
                                        qcodex::localization::message(
                                            "message.audit.capture_invocation_directory_already_exists")};
                                    return false;
                                }
                            }
                            if (animation_ref && !performance_animation) {
                                if (!verify(catalog, installation, *animation_ref, attempt_failure, stop)) {
                                    return false;
                                }

                                preview::Request input;
                                input.origin = preview::AssetOrigin{*animation_ref};
                                input.previewer_id = "builtin.preview.animation";

                                qcodex::preview::Session animation_session;
                                if (!previews.open(
                                        installation, std::move(input), animation_session, attempt_failure)) {
                                    return false;
                                }
                                std::shared_ptr<const preview::Snapshot> loaded;
                                std::shared_ptr<const qcodex::preview::Snapshot> loaded_animation_value;
                                diagnostics::Failure loaded_animation_failure;
                                const bool loaded_animation =
                                    animation_session.wait(loaded_animation_value, loaded_animation_failure, stop);
                                if (!loaded_animation) {
                                    animation_session.cancel();
                                    animation_session.wait_idle();
                                    attempt_failure = loaded_animation_failure;
                                    return false;
                                }
                                loaded = std::move(loaded_animation_value);
                                performance_animation =
                                    std::get<std::shared_ptr<const asset::SourceAnimation>>(loaded->source);
                                if (!performance_animation->lease->verify(attempt_failure)) {
                                    return false;
                                }
                            }
                            if (!context) {
                                const auto creating = Clock::now();
                                vulkan::Options device;
                                device.cpu_memory = jobs.memory_budget();
                                device.validation = options.validation;
                                device.validation_log = validation;
                                context = std::make_shared<vulkan::Context>(device);
                                device_ns += elapsed(creating);
                            }
                            if (!device_programs) {
                                device_programs = std::make_shared<render::DeviceCache>(context);
                            }
                            std::filesystem::path read_3;
                            if (!io::decode_path(entry.ref.asset_id +
                                        (options.particles ? "" : "-lod" + std::to_string(lod)) + ".png",
                                    read_3,
                                    attempt_failure)) {
                                return false;
                            }
                            const auto path = captures / std::move(read_3);
                            qcodex::preview::CaptureResult captured;
                            if (!preview::capture_preview(snapshot,
                                    path,
                                    [&](render::RenderedFrame frame,
                                        const std::function<bool(diagnostics::Failure &)> &verify,
                                        preview::FramePublication &publication,
                                        diagnostics::Failure &publication_failure,
                                        std::stop_token token) {
                                return publish_capture_frame(
                                    exports, path, std::move(frame), verify, publication, publication_failure, token);
                            },
                                    settings,
                                    catalog,
                                    backend,
                                    materials.shaders,
                                    jobs,
                                    options.validation,
                                    captured,
                                    attempt_failure,
                                    stop,
                                    context,
                                    performance_settings,
                                    performance_animation,
                                    device_programs)) {
                                return false;
                            }
                            if (!inspect_report(std::move(captured.json), report, attempt_failure)) {
                                return false;
                            }
                            report.gpu_status = captured.success ? "submitted_and_read_back" : "failed";
                        } else {
                            std::string read_4;
                            if (!preview::inspect_preview(*snapshot, backend, read_4, attempt_failure, stop)) {
                                return false;
                            }
                            if (!inspect_report(std::move(read_4), report, attempt_failure)) {
                                return false;
                            }
                        }
                        row.desktop_inspection_ns = elapsed(inspecting);
                        if (!preview::verify_source(snapshot->source, attempt_failure)) {
                            return false;
                        }

                        if (!verify(catalog, installation, entry.ref, attempt_failure, stop)) {
                            return false;
                        }

                        if (settings_file) {
                            if (!settings_file->verify(attempt_failure)) {
                                return false;
                            }
                        }
                        if (prepared_performance) {
                            if (!prepared_performance->file->verify(attempt_failure)) {
                                return false;
                            }
                        }
                        if (animation_ref) {
                            if (!performance_animation->lease->verify(attempt_failure)) {
                                return false;
                            }

                            if (!verify(catalog, installation, *animation_ref, attempt_failure, stop)) {
                                return false;
                            }
                        }
                        const bool gpu_ok = !options.gpu || report.gpu_status == "submitted_and_read_back";
                        if (options.particles) {
                            const auto &counts = report.facts.particles;
                            const auto any = [&](const char *key) {
                                const auto found = counts.find(key);
                                return found != counts.end() && found->second != 0;
                            };
                            row.attempt_complete = gpu_ok && counts.contains("nonblack_pixels");
                            row.status = !row.attempt_complete               ? "render_failed"
                                : !any("packed") && !any("impact_instances") ? "no_particle_submission"
                                : !any("nonblack_pixels")                    ? "packed_black"
                                                                             : "packed_nonblack";
                            for (const auto key : {"impact_instances",
                                     "impact_unbound",
                                     "impact_overflow",
                                     "impact_empty_extent",
                                     "missing_uploads",
                                     "overflow",
                                     "frustum_culled",
                                     "packed_direct_uv",
                                     "packed_two_images",
                                     "packed_three_images",
                                     "packed_four_images"}) {
                                if (any(key)) {
                                    row.categories.emplace_back(key);
                                }
                            }
                            row.inspection = std::move(report);
                            return true;
                        }
                        const bool ready = report.facts.conversion_ready && !no_geometry;
                        row.attempt_complete = ready && gpu_ok;
                        row.status = no_geometry ? "no_geometry_declared"
                            : !ready             ? "conversion_incomplete"
                            : !gpu_ok            ? "render_failed"
                                                 : "inspected_acceptance_pending";
                        row.categories = report.facts.categories;
                        if (!gpu_ok) {
                            row.categories.push_back("render_failed");
                        }
                        row.inspection = std::move(report);
                        return true;
                    } catch (const vulkan::Error &error) {
                        attempt_failure = vulkan::failure(error);
                        return false;
                    }
                }()) {
                    const auto &issue = attempt_failure;
                    if (issue.kind == diagnostics::FailureKind::cancelled) {
                        row.cancelled = true;
                        row.status = "cancelled";
                        row.categories = {"cancelled"};
                    } else {
                        row.status = options.particles && stage == "render_failed" && issue.code == "unsupported_layout"
                            ? "unsupported_particle_layout"
                            : no_geometry ? "no_geometry_declared"
                                          : stage;
                        row.error = Diagnostic{issue.code, localization::render(issue.message, "en")};
                        row.categories.push_back(issue.code);
                    }
                }
                row.cancelled = row.cancelled || stop.stop_requested();
                if (row.cancelled) {
                    row.attempt_complete = false;
                }
                row.elapsed_ns = elapsed(attempt_started);
                if (!journal->append(row, operation_failure)) {
                    return false;
                }

                if (!accept(state, row, operation_failure)) {
                    return false;
                }

                if (!publish(inflight, glz::obj{}, operation_failure)) {
                    return false;
                }

                ++new_attempts;
                const auto &accepted = state.at(key);
                queue.insert(queue.end(), accepted.discovered.begin(), accepted.discovered.end());
                if (progress) {
                    progress({new_assets, new_attempts, entry.ref.asset_id, row.status, lod});
                }
            }
        }
        device_programs.reset();
        context.reset();
        std::set<std::string> checked;
        std::set<Key> discovered;
        std::map<std::string, std::uint64_t> statuses, categories;
        std::uint64_t incomplete = 0, cancelled = 0, pending = 0, excluded = 0;
        for (const auto &[key, attempt] : state) {
            checked.insert(key.first);
            incomplete += !attempt.complete;
            cancelled += attempt.cancelled;
            ++statuses[attempt.status];
            for (const auto &category : attempt.categories) {
                ++categories[category];
            }
            for (auto lod : attempt.discovered) {
                discovered.emplace(key.first, lod);
            }
        }
        for (const auto &key : discovered) {
            if (!eligible(key.second)) {
                ++excluded;
            } else if (!state.contains(key)) {
                ++pending;
            }
        }
        std::vector<AuditValidationMessage> messages;
        for (const auto &value : validation->messages()) {
            messages.push_back({value.error, value.id, localization::render(value.message, "en")});
        }
        std::string read_14;
        if (!io::encode_path(options.output_directory, read_14, operation_failure)) {
            return false;
        }
        AuditSummary summary;
        summary.content_kind = expected.content_kind;
        if (options.particles) {
            summary.full_material_acceptance = "not_checked";
            summary.visual_acceptance = "not_checked";
        }
        summary.denominator = entries.size();
        summary.assets_attempted_total = checked.size();
        summary.unchecked_assets = entries.size() - checked.size();
        summary.selected_lods = selected_lods;
        summary.lod_attempts_total = options.particles ? 0 : state.size();
        summary.excluded_discovered_lods = excluded;
        summary.discovered_unattempted_lods = pending;
        summary.incomplete_lods = options.particles ? 0 : incomplete;
        summary.cancelled_lods = options.particles ? 0 : cancelled;
        summary.statuses = std::move(statuses);
        summary.overlapping_categories = std::move(categories);
        summary.new_asset_attempts = new_assets;
        summary.new_lod_attempts = options.particles ? 0 : new_attempts;
        summary.cancelled = stop.stop_requested();
        summary.gpu_validation_messages = std::move(messages);
        summary.device_initialization_ns = device_ns;
        summary.total_ns = elapsed(started);
        summary.output_dir = std::move(read_14);
        if (!publish(options.output_directory / L"summary.json", summary, operation_failure)) {
            return false;
        }

        operation_output = AuditReport{std::move(summary), stop.stop_requested()};
        return true;
    }
} // namespace qcodex::application

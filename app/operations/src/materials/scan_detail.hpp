#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/application/materials.hpp>
#include <functional>
#include <variant>

namespace qcodex::application::material_scan {
    using Geometry = MaterialScanGeometry;
    /// @brief 稀疏读取允许旧记录省略可补默认值的字段，仍验证完整 JSON 和所有扩展值。
    struct ReadOptions : serialization::JsonReadOptions {
        constexpr ReadOptions() {
            error_on_missing_keys = false;
        }
    };
    struct PrettyOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr PrettyOptions() {
            prettify = true;
        }
    };
    /// @brief 提供方检查正文及统计已使用的证据投影；原始正文保持为完整 JSON，不解释私有 CBOR。
    struct Inspection {
        glz::raw_json document{"{}"}, grouping{"{}"};
        std::optional<glz::raw_json> source;
    };
    bool read_inspection(std::string_view, Inspection &, diagnostics::Failure &);
    /// @brief 可空文本字段的声明状态，区分缺失、显式 null 和实际文本。
    struct NullableTextField {
        bool present = false;
        std::optional<std::string> value;
        bool operator==(const NullableTextField &) const = default;
    };
    /// @brief 可选证据字段的声明状态，显式 JSON null 仍是已声明的证据值。
    struct EvidenceField {
        bool present = false;
        glz::raw_json value{"null"};
    };
    /// @brief 任意提供方诊断正文及其中已公开的附加证据；所有片段在输入边界完整核验。
    struct Diagnostic {
        std::string code, message;
        EvidenceField details, near_misses, rule_id, input;
    };
    struct Candidate {
        std::optional<std::uint32_t> technique;
        std::string kind;
        std::optional<std::string> algorithm, program;
        NullableTextField rule_id;
        std::optional<Diagnostic> error;
    };
    struct Compilation {
        std::string algorithm, program, variant;
        std::size_t phases = 0, entries = 0;
        std::string reflection = "validated";
    };
    /** @brief 已发布材质问题对应的冻结模型来源及具体表面。 */
    struct SurfaceLocation {
        std::string asset_id, source_revision;
        std::optional<std::uint32_t> lod, surface, material_slot;
    };
    /** @brief 共享材质准备链发布的问题呈现，不保存逐项成功消息。 */
    struct Issue {
        std::string severity, stage, code, behavior, message;
        std::optional<SurfaceLocation> location;
    };
    /** @brief 失败场景表面的零基位置。模型和档位仅用于模型网格，放置数按该档位记录。 */
    struct SceneUse {
        std::uint64_t mesh = 0, surface = 0, slot = 0, triangles = 0, placements = 0;
        std::optional<std::uint64_t> model, lod;
        bool highest_available = false;
    };
    /// @brief 单次材质出现的原始身份、准备结果与几何用量。
    struct Material : Geometry {
        std::uint64_t index = 0;
        std::string logical_key, geometry_basis = "none";
        glz::raw_json grouping{"{}"};
        Inspection provider_inspection;
        std::string status;
        std::optional<Diagnostic> error;
        std::optional<std::string> algorithm, program, rule_id, match_status;
        std::optional<std::string> support_state;
        std::vector<Issue> issues;
        std::string validation_stage, gpu = "not_requested", visual_acceptance = "not_checked";
        std::optional<std::uint32_t> technique;
        std::optional<std::string> blend;
        std::optional<double> alpha_cutoff;
        std::vector<std::string> textures;
        std::vector<Candidate> candidates;
        std::optional<Compilation> compilation;
        std::optional<std::uint64_t> part_material, part, object;
        std::optional<std::string> skin, character, character_context, weapon, appearance, weapon_context;
        std::vector<SceneUse> scene_uses;
    };
    /// @brief 来源网格的材质槽未能绑定到材质行，保留提供方发布的诊断。
    struct UnboundSlotIssue {
        std::size_t mesh = 0;
        std::uint32_t surface = 0, slot = 0;
        std::string code, message;
    };
    struct Coverage {
        std::optional<bool> supported_source;
        std::optional<std::uint64_t> unavailable_units, unbound_material_slots, unplaced_parts, skin_attempts,
            failed_skins, incomplete_branches, appearance_attempts, failed_appearances;
        /// @brief 已枚举且记录了材质来源或网格输入准备失败的表面数。
        std::optional<std::uint64_t> unavailable_material_surfaces;
        /// @brief 仅记录有原始诊断的未绑定槽，索引以各输入来源为准。
        std::vector<UnboundSlotIssue> unbound_slot_issues;
        bool complete = true;
    };
    struct Branch {
        std::optional<std::string> character, skin, weapon, appearance;
        std::string status;
        /// @brief 此次实际读取的标准、前台或第一人称部件分支，不表示同时绘制全部部件。
        std::string context;
        std::optional<Coverage> coverage;
        std::optional<Diagnostic> error;
    };
    struct CatalogSource {
        std::string provider, game, build, input_sha256, reader, catalog_id, source_id;
        std::uint64_t generation = 0;
    };
    struct CharacterSource {
        std::string asset, source_revision, reader;
        std::uint64_t generation = 0;
    };
    struct PreviewSource {
        std::string kind, provider, game, build, asset, source_revision, reader;
        std::uint64_t generation = 0;
        std::uint32_t lod = 0;
    };
    /// @brief 真实来源模式由调用方明确赋值，不从 JSON 字段反推业务类型。
    using RowSource = std::variant<CatalogSource, CharacterSource, PreviewSource>;
    struct Document {
        std::uint32_t version = 0;
        std::uint64_t bytes = 0;
        std::string sha256;
        std::size_t source_kind = 0;
    };
    struct SharedSource {
        std::size_t index = 0;
        glz::raw_json data{"null"};
    };
    struct SharedPart {
        std::size_t part = 0, source = 0;
        std::optional<std::uint64_t> object;
    };
    struct SharedInspection {
        std::vector<SharedSource> sources;
        std::vector<SharedPart> parts;
    };
    using SharedEvidence = std::variant<glz::raw_json, SharedInspection>;
    /// @brief 已完成并落盘的扫描行；失败行保留实际错误，不发布部分材质成功。
    struct Row {
        std::string key;
        std::optional<std::string> name;
        std::vector<Material> materials;
        std::string status;
        std::optional<Diagnostic> error, unavailable;
        std::optional<Coverage> coverage;
        std::optional<RowSource> source;
        std::optional<Document> document;
        std::optional<SharedEvidence> provider_inspection_shared;
        std::optional<std::vector<Branch>> branches;
    };
    struct CatalogState {
        std::optional<bool> complete, catalog_complete;
        std::optional<std::uint64_t> source_errors, identity_pending_sources;
        std::optional<bool> full_scan;
        std::optional<std::string> freshness;
        bool operator==(const CatalogState &) const = default;
    };
    /// @brief 源内原生名称键只在本来源出现范围内唯一；source 是提供方证据或明确的扫描回退身份。
    struct MaterialIdentity {
        std::string logical_key;
        glz::raw_json source;
    };
    struct Inventory {
        MaterialIdentity identity;
        std::string logical_key;
        glz::raw_json grouping{"{}"};
        bool error = false;
        std::uint64_t occurrences = 0;
        std::vector<std::string> sources, failure_stages, error_codes;
        Geometry geometry;
    };
    struct Group : Geometry {
        std::string code = "material_incomplete";
        glz::raw_json grouping{"{}"};
        std::uint64_t materials = 0;
        std::vector<Inventory> members;
        std::vector<glz::raw_json> diagnostic_details, near_misses, candidates;
        std::vector<std::string> geometry_bases;
        Geometry geometry;
    };
    /** @brief 同一真实问题的有界代表出现；完整来源不以名称代替。 */
    struct IssueSample {
        std::string scan_source;
        MaterialIdentity material;
        std::uint64_t material_index = 0;
        std::optional<std::uint64_t> part, object;
        std::optional<std::string> skin;
        std::optional<SurfaceLocation> location;
        std::optional<std::string> character, context, weapon, appearance;
    };
    /// @brief 单个场景错误的完整几何位置，不受问题代表数量上限影响。
    struct SceneFailure {
        std::string source, material, code;
        std::vector<SceneUse> uses;
        glz::raw_json grouping{"{}"};
    };
    /** @brief 按程序、支持域和准确原因去重的问题，仅包含 warning 或 error。 */
    struct IssueGroup {
        std::string key, severity, stage, code, behavior, message, support_state;
        std::optional<std::string> algorithm, program;
        std::optional<std::uint32_t> technique;
        std::uint64_t materials = 0, occurrences = 0;
        std::vector<IssueSample> representatives;
    };
    /** @brief 用户问题报告；成功项只计数，不保存逐材质成功记录。 */
    struct IssueReport {
        std::string schema = "qcodex.material-issues/2";
        MaterialScanTotals totals;
        std::map<std::string, std::uint64_t> support_occurrences;
        std::vector<IssueGroup> issues;
        CatalogState catalog;
        std::vector<SceneFailure> scene_failures;
        std::map<std::string, std::uint64_t> branch_statuses;
    };
    struct Report {
        std::string schema = "qcodex.material-scan/2";
        MaterialScanTotals totals;
        std::vector<Group> groups;
        std::vector<Inventory> inventory;
        CatalogState catalog;
    };
    struct ManifestEntry {
        std::string key, catalog, source, asset, revision, reader;
        std::uint64_t generation = 0;
        std::optional<std::string> observation;
        NullableTextField document_revision;
        bool operator==(const ManifestEntry &) const = default;
    };
    struct ManifestInputs {
        std::string scope;
        std::uint32_t lod = 0;
        std::string character_selection = "all_skins_declared_model_contexts_v2";
        std::vector<ManifestEntry> entries;
        CatalogState catalog;
        bool operator==(const ManifestInputs &) const = default;
    };
    struct Manifest {
        std::string schema = "qcodex.material-scan-manifest/3";
        ManifestInputs inputs;
        std::optional<std::string> runtime_revision;
        bool operator==(const Manifest &) const = default;
    };
    /** @brief 仅在相同来源且双方完整检查后判断问题消失。 */
    struct Comparison {
        std::string schema = "qcodex.material-issue-comparison/1";
        bool comparable = false;
        std::string baseline;
        std::optional<std::string> reason;
        std::vector<std::string> new_issues, remaining_issues, disappeared_issues;
    };
    bool add_count(std::uint64_t &, std::uint64_t, diagnostics::Failure &);
    bool multiply_count(std::uint64_t, std::uint64_t, std::uint64_t &, diagnostics::Failure &);
    bool add_geometry(Geometry &, const Geometry &, diagnostics::Failure &);
    /// @brief 保留来源诊断正文及扫描报告可识别的结构化字段。
    bool diagnostic(const asset::DataDiagnostic &, Diagnostic &, diagnostics::Failure &);
    bool scan_material(const materials::Compiler &,
        const asset::AppearanceData &,
        std::uint32_t,
        const Inspection &,
        Material &,
        diagnostics::Failure &,
        std::stop_token);
    struct Source {
        std::string key;
        catalog::CatalogEntry entry;
    };
    using Visit = std::function<bool(const Source &, Row &, diagnostics::Failure &, std::stop_token)>;
    bool run_ledger(const ScanProgressSink &,
        std::span<const Source>,
        const MaterialScanRequest &,
        const Visit &,
        ScanReport &,
        diagnostics::Failure &,
        std::stop_token,
        const CatalogState & = {});
}

template<> struct glz::meta<qcodex::application::material_scan::Diagnostic> {
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (std::is_same_v<std::decay_t<V>, qcodex::application::material_scan::EvidenceField>) {
            return !value.present;
        } else if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};

template<> struct glz::meta<qcodex::application::material_scan::Candidate> {
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (std::is_same_v<std::decay_t<V>, qcodex::application::material_scan::NullableTextField>) {
            return !value.present;
        } else if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "technique" || key == "kind";
    }
};

template<> struct glz::meta<qcodex::application::material_scan::Coverage> {
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};

template<> struct glz::meta<qcodex::application::material_scan::Branch> {
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};

template<> struct glz::meta<qcodex::application::material_scan::SharedPart> {
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};

template<> struct glz::meta<qcodex::application::material_scan::CatalogState> {
    using T = qcodex::application::material_scan::CatalogState;
    static constexpr auto value = glz::object("catalog_complete",
        &T::catalog_complete,
        "complete",
        &T::complete,
        "freshness",
        &T::freshness,
        "full_scan",
        &T::full_scan,
        "identity_pending_sources",
        &T::identity_pending_sources,
        "source_errors",
        &T::source_errors);
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};

template<> struct glz::meta<qcodex::application::material_scan::Comparison> {
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
};
template<> struct glz::meta<qcodex::application::material_scan::Material> {
    using T = qcodex::application::material_scan::Material;
    static constexpr auto value = glz::object("mesh_count",
        qcodex::serialization::IntegerField<&qcodex::application::MaterialScanGeometry::mesh_count>::value,
        "triangles",
        qcodex::serialization::IntegerField<&qcodex::application::MaterialScanGeometry::triangles>::value,
        "mesh_instances",
        qcodex::serialization::IntegerField<&qcodex::application::MaterialScanGeometry::mesh_instances>::value,
        "instanced_triangles",
        qcodex::serialization::IntegerField<&qcodex::application::MaterialScanGeometry::instanced_triangles>::value,
        "all_lod_mesh_instances",
        qcodex::serialization::IntegerField<&qcodex::application::MaterialScanGeometry::all_lod_mesh_instances>::value,
        "all_lod_instanced_triangles",
        qcodex::serialization::IntegerField<
            &qcodex::application::MaterialScanGeometry::all_lod_instanced_triangles>::value,
        "index",
        &T::index,
        "logical_key",
        &T::logical_key,
        "geometry_basis",
        &T::geometry_basis,
        "grouping",
        &T::grouping,
        "provider_inspection",
        &T::provider_inspection,
        "status",
        &T::status,
        "error",
        &T::error,
        "algorithm",
        &T::algorithm,
        "program",
        &T::program,
        "rule_id",
        &T::rule_id,
        "match_status",
        &T::match_status,
        "support_state",
        &T::support_state,
        "issues",
        &T::issues,
        "validation_stage",
        &T::validation_stage,
        "gpu",
        &T::gpu,
        "visual_acceptance",
        &T::visual_acceptance,
        "technique",
        &T::technique,
        "blend",
        &T::blend,
        "alpha_cutoff",
        &T::alpha_cutoff,
        "textures",
        &T::textures,
        "candidates",
        &T::candidates,
        "compilation",
        &T::compilation,
        "part_material",
        &T::part_material,
        "part",
        &T::part,
        "object",
        &T::object,
        "skin",
        &T::skin,
        "character",
        &T::character,
        "character_context",
        &T::character_context,
        "weapon",
        &T::weapon,
        "appearance",
        &T::appearance,
        "weapon_context",
        &T::weapon_context,
        "scene_uses",
        &T::scene_uses);
    template<class V> static constexpr bool skip_if(const V &value, std::string_view key, const glz::meta_context &) {
        if constexpr (std::is_same_v<V, std::vector<qcodex::application::material_scan::SceneUse>>) {
            return value.empty();
        } else if constexpr (requires { value.has_value(); }) {
            return (key == "part_material" || key == "part" || key == "object" || key == "skin" || key == "character" ||
                       key == "character_context" || key == "weapon" || key == "appearance" ||
                       key == "weapon_context") &&
                !value;
        } else {
            return false;
        }
    }
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};
template<> struct glz::meta<qcodex::application::material_scan::Group> {
    using T = qcodex::application::material_scan::Group;
    static constexpr auto value = glz::object("mesh_count",
        &T::mesh_count,
        "triangles",
        &T::triangles,
        "mesh_instances",
        &T::mesh_instances,
        "instanced_triangles",
        &T::instanced_triangles,
        "all_lod_mesh_instances",
        &T::all_lod_mesh_instances,
        "all_lod_instanced_triangles",
        &T::all_lod_instanced_triangles,
        "code",
        &T::code,
        "grouping",
        &T::grouping,
        "materials",
        &T::materials,
        "members",
        &T::members,
        "diagnostic_details",
        &T::diagnostic_details,
        "near_misses",
        &T::near_misses,
        "candidates",
        &T::candidates,
        "geometry_bases",
        &T::geometry_bases,
        "geometry",
        &T::geometry);
};
template<> struct glz::meta<qcodex::application::material_scan::Row> {
    using T = qcodex::application::material_scan::Row;
    static constexpr auto value = glz::object("key",
        &T::key,
        "name",
        &T::name,
        "materials",
        &T::materials,
        "status",
        &T::status,
        "error",
        &T::error,
        "unavailable",
        &T::unavailable,
        "coverage",
        &T::coverage,
        "source",
        &T::source,
        "document",
        &T::document,
        "provider_inspection_shared",
        &T::provider_inspection_shared,
        "branches",
        &T::branches);
    template<class V> static constexpr bool skip_if(const V &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        } else {
            return false;
        }
    }
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "key" || key == "materials";
    }
};
template<> struct glz::meta<qcodex::application::material_scan::ManifestEntry> {
    using T = qcodex::application::material_scan::ManifestEntry;
    static constexpr auto value = glz::object("asset",
        &T::asset,
        "catalog",
        &T::catalog,
        "document_revision",
        &T::document_revision,
        "generation",
        &T::generation,
        "key",
        &T::key,
        "observation",
        &T::observation,
        "reader",
        &T::reader,
        "revision",
        &T::revision,
        "source",
        &T::source);
    static constexpr bool skip_if(const auto &value, std::string_view, const glz::meta_context &) {
        if constexpr (std::is_same_v<std::decay_t<decltype(value)>,
                          qcodex::application::material_scan::NullableTextField>) {
            return !value.present;
        } else {
            return false;
        }
    }
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "document_revision";
    }
};

template<> struct glz::to<glz::JSON, qcodex::application::material_scan::NullableTextField> {
    template<auto Options> static void op(const auto &value, auto &ctx, auto &buffer, auto &index) {
        glz::serialize<glz::JSON>::op<Options>(value.value, ctx, buffer, index);
    }
};
template<> struct glz::from<glz::JSON, qcodex::application::material_scan::NullableTextField> {
    template<auto Options> static void op(auto &value, auto &ctx, auto &it, auto end) {
        value.present = true;
        glz::parse<glz::JSON>::op<Options>(value.value, ctx, it, end);
    }
};
template<> struct glz::to<glz::JSON, qcodex::application::material_scan::Inspection> {
    template<auto Options> static void op(const auto &value, auto &ctx, auto &buffer, auto &index) {
        glz::serialize<glz::JSON>::op<Options>(value.document, ctx, buffer, index);
    }
};
template<> struct glz::from<glz::JSON, qcodex::application::material_scan::Inspection> {
    template<auto Options> static void op(auto &value, auto &ctx, auto &it, auto end) {
        glz::raw_json raw;
        glz::parse<glz::JSON>::op<Options>(raw, ctx, it, end);
        if (bool(ctx.error)) {
            return;
        }
        qcodex::diagnostics::Failure failure;
        if (!qcodex::application::material_scan::read_inspection(raw.str, value, failure)) {
            ctx.error = glz::error_code::syntax_error;
        }
    }
};

template<> struct glz::meta<qcodex::application::material_scan::ManifestInputs> {
    using T = qcodex::application::material_scan::ManifestInputs;
    static constexpr auto value = glz::object("catalog",
        &T::catalog,
        "character_selection",
        &T::character_selection,
        "entries",
        &T::entries,
        "lod",
        &T::lod,
        "scope",
        &T::scope);
};

template<> struct glz::meta<qcodex::application::material_scan::Manifest> {
    using T = qcodex::application::material_scan::Manifest;
    static constexpr auto value =
        glz::object("inputs", &T::inputs, "runtime_revision", &T::runtime_revision, "schema", &T::schema);
};

template<> struct glz::meta<qcodex::application::material_scan::CatalogSource> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};

template<> struct glz::meta<qcodex::application::material_scan::CharacterSource> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};

template<> struct glz::meta<qcodex::application::material_scan::PreviewSource> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};

template<> struct glz::to<glz::JSON, qcodex::application::material_scan::EvidenceField> {
    template<auto Options> static void op(const auto &value, auto &ctx, auto &buffer, auto &index) {
        glz::serialize<glz::JSON>::op<Options>(value.value, ctx, buffer, index);
    }
};
template<> struct glz::from<glz::JSON, qcodex::application::material_scan::EvidenceField> {
    template<auto Options> static void op(auto &value, auto &ctx, auto &it, auto end) {
        value.present = true;
        glz::parse<glz::JSON>::op<Options>(value.value, ctx, it, end);
    }
};

/// @brief 续扫只保留共享证据正文，不依据其私有键推断是提供方检查还是组合来源表。
template<> struct glz::from<glz::JSON, qcodex::application::material_scan::SharedEvidence> {
    template<auto Options> static void op(auto &value, auto &ctx, auto &it, auto end) {
        glz::raw_json document;
        glz::parse<glz::JSON>::op<Options>(document, ctx, it, end);
        if (!bool(ctx.error)) {
            value.template emplace<0>(std::move(document));
        }
    }
};

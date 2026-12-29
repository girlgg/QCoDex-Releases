#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/export/contracts.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/serialization/values.hpp>
#include "transaction.hpp"

namespace qcodex::exporting::detail {
    namespace wire {
        struct Identity {
            std::string build, game, provider;
        };
        /// @brief 已实际消费的物理来源、长度与可用修订值。
        struct Component {
            std::string path;
            std::uint64_t bytes = 0;
            std::optional<std::string> revision;
        };
        struct Dictionary {
            std::string repository, branch;
            std::uint64_t generation = 0;
            bool ready = false;
        };
        struct ProviderPayload {
            std::string provider_id, format;
            std::uint32_t version = 0;
            std::vector<std::uint16_t> bytes;
        };
        struct Locator {
            std::vector<std::uint16_t> bytes;
            std::string format, provider;
            std::uint32_t version = 0;
        };
        /// @brief 导出记录中的完整来源身份，路径仅在 UTF-8 编码成功后发布。
        struct Reference {
            std::string adapter_revision, asset_id, catalog_id;
            Identity identity;
            std::optional<std::string> native_key, object_key;
            std::uint64_t ordinal = 0;
            Locator payload;
            std::string reader_revision;
            std::uint64_t source_generation = 0;
            std::string source_id;
            std::optional<std::string> source_observation;
            std::string source_path, source_revision, type_id;
        };
        /// @brief 导出的一项实际成果，显式 null 保留未知格式、输出和错误码。
        struct Item {
            std::uint64_t input_index = 0, target_index = 0;
            Reference asset;
            std::optional<std::string> code;
            std::vector<std::string> diagnostics;
            std::optional<std::string> exporter_id;
            std::string name;
            std::optional<std::string> output;
            std::string status;
            std::optional<ProjectReceipt> project;
        };
        struct Contract {
            std::string id;
            std::uint32_t version = 1;
        };
        struct Choice {
            std::string value, label;
        };
        struct Visibility {
            std::string field;
            glz::raw_json equals;
        };
        /// @brief 格式拥有的参数描述；default/equals 保留格式当前编码的完整值，不在呈现层重解释。
        struct Field {
            std::string key, label, group, description;
            unsigned type = 0;
            glz::raw_json default_value;
            double minimum = 0, maximum = 0;
            std::vector<Choice> choices;
            bool optional = false;
            std::optional<Visibility> visible_when;
            std::string asset_contract;
        };
        struct Settings {
            std::uint32_t version = 1;
            std::string page_id;
            std::vector<Field> fields;
        };
        struct Exporter {
            std::string id, name;
            std::uint32_t version = 1;
            Contract contract;
            std::string format;
            Settings settings;
        };
        /// @brief 绑定描述的普通呈现值，字段次序沿用规范化绑定键顺序。
        struct Binding {
            std::string default_exporter;
            std::vector<std::string> exporters;
            std::string id;
            Identity identity;
            std::string input_contract;
            std::uint32_t input_version = 1;
            std::string name;
            std::vector<std::string> type_ids;
        };
        struct Selection {
            std::string binding_id, exporter_id;
            glz::raw_json configuration;
        };
        struct TaskSettings {
            std::string existing;
            bool stop_on_failure = false;
        };
        struct Planned {
            std::uint64_t input_index = 0, target_index = 0;
            Reference asset;
            std::string name, output_name;
            std::optional<Binding> binding;
            std::optional<Selection> selection;
        };
        struct Group {
            Binding binding;
            Reference sample;
            std::string sample_name;
            std::uint64_t count = 0;
            std::vector<Exporter> exporters;
        };
        struct Inspection {
            std::uint64_t total = 0, unsupported = 0;
            std::optional<std::uint64_t> generation;
            std::vector<Group> groups;
        };
        /// @brief 冻结计划的呈现，不解释执行游标或改变冻结文件摘要。
        struct Target {
            std::string output, filename, existing;
            bool live = false;
            bool individual_directories = false;
            std::vector<Selection> selections;
        };
        struct Plan {
            std::uint64_t input_count = 0;
            std::vector<Target> targets;
            std::uint64_t total = 0, unsupported = 0;
            std::optional<std::uint64_t> generation;
            std::string output, filename;
            bool individual_directories = false;
            TaskSettings settings;
            std::vector<Selection> selections;
            std::string sha256;
        };
        /// @brief 冻结 JSONL 的完整行；配置保留原始 JSON 交由实际格式解析，来源和选择身份均为已知字段。
        struct Delivery {
            std::string output_name;
            std::optional<Selection> selection;
        };
        /// @brief 一个冻结发生项只存一次。首行附带目标策略，纳入文件摘要。
        struct FrozenRow {
            Reference asset;
            std::string binding_sha256, name;
            std::uint64_t input_index = 0;
            std::vector<Delivery> deliveries;
            std::optional<std::string> assembly_sha256;
            std::vector<Target> targets;
            bool stop_on_failure = false;
        };
        /// @brief 完整导出报告；计数保持 uint64，包含已实际提交的逐项成果。
        struct Report {
            /// @brief 根来源、模型 LOD 与绑定骨架的读取尝试及复用次数，含预取，不含附件。
            std::uint64_t source_reads = 0, source_reuses = 0;
            std::uint64_t opened_groups = 0, reused_groups = 0;
            /// @brief 批量配置读取实际构建、复用的提供方解析结果数。
            std::uint64_t package_builds = 0, package_hits = 0;
            bool cancelled = false;
            std::uint64_t cancelled_items = 0, failed = 0;
            std::vector<Item> items;
            std::string report_path;
            unsigned schema_version = 1;
            std::uint64_t skipped = 0, succeeded = 0, total = 0, unsupported = 0;
        };
    }
    inline bool reference_record(const asset::AssetRef &value, wire::Reference &output, diagnostics::Failure &failure) {
        std::string path;
        if (!io::encode_path(value.source_path, path, failure)) {
            return false;
        }
        output = {value.adapter_revision,
            value.asset_id,
            value.catalog_id,
            {value.identity.format_version, value.identity.family_id, value.identity.provider_id},
            value.native_key,
            value.object_key,
            value.ordinal,
            {{value.payload.bytes.begin(), value.payload.bytes.end()},
                value.payload.format,
                value.payload.provider_id,
                value.payload.version},
            value.reader_revision,
            value.source_generation,
            value.source_id,
            value.source_observation,
            std::move(path),
            value.source_revision,
            value.type_id};
        return true;
    }
    inline bool decode_reference_record(
        const wire::Reference &value, asset::AssetRef &output, diagnostics::Failure &failure) {
        asset::AssetRef result;
        result.identity = {value.identity.provider, value.identity.game, value.identity.build};
        result.adapter_revision = value.adapter_revision;
        result.reader_revision = value.reader_revision;
        result.catalog_id = value.catalog_id;
        result.source_id = value.source_id;
        result.asset_id = value.asset_id;
        result.source_generation = value.source_generation;
        result.ordinal = value.ordinal;
        if (!io::decode_path(value.source_path, result.source_path, failure)) {
            return false;
        }
        result.source_revision = value.source_revision;
        result.type_id = value.type_id;
        result.source_observation = value.source_observation;
        result.native_key = value.native_key;
        result.object_key = value.object_key;
        result.payload.provider_id = value.payload.provider;
        result.payload.format = value.payload.format;
        result.payload.version = value.payload.version;
        result.payload.bytes.reserve(value.payload.bytes.size());
        for (const auto byte : value.payload.bytes) {
            result.payload.bytes.push_back(static_cast<std::uint8_t>(byte));
        }
        output = std::move(result);
        return true;
    }
    inline bool component_records(std::span<const asset::SourceComponent> inputs,
        std::vector<wire::Component> &output,
        diagnostics::Failure &failure) {
        std::vector<wire::Component> result;
        result.reserve(inputs.size());
        for (const auto &input : inputs) {
            std::string path;
            if (!io::encode_path(input.path, path, failure)) {
                return false;
            }
            result.push_back({std::move(path), input.size, input.revision});
        }
        output = std::move(result);
        return true;
    }
    inline std::optional<wire::Dictionary> dictionary_record(const std::optional<names::SnapshotState> &value) {
        if (!value) {
            return std::nullopt;
        }
        return wire::Dictionary{
            value->identity.source.repository, value->identity.source.branch, value->identity.generation, value->ready};
    }
    inline wire::ProviderPayload provider_payload_record(const asset::ProviderPayload &value) {
        return {value.provider_id, value.format, value.version, {value.bytes.begin(), value.bytes.end()}};
    }
    inline bool reference(const asset::AssetRef &value, SettingsValue &output, diagnostics::Failure &failure) {
        std::string path;
        if (!io::encode_path(value.source_path, path, failure)) {
            return false;
        }
        SettingsValue::array_t bytes;
        bytes.reserve(value.payload.bytes.size());
        for (const auto byte : value.payload.bytes) {
            bytes.emplace_back(static_cast<std::uint64_t>(byte));
        }
        output = SettingsValue{{"identity",
                                   {{"provider", value.identity.provider_id},
                                       {"game", value.identity.family_id},
                                       {"build", value.identity.format_version}}},
            {"adapter_revision", value.adapter_revision},
            {"reader_revision", value.reader_revision},
            {"catalog_id", value.catalog_id},
            {"source_id", value.source_id},
            {"asset_id", value.asset_id},
            {"source_generation", value.source_generation},
            {"ordinal", value.ordinal},
            {"source_path", std::move(path)},
            {"source_revision", value.source_revision},
            {"type_id", value.type_id},
            {"source_observation",
                value.source_observation ? SettingsValue(*value.source_observation) : SettingsValue{}},
            {"native_key", value.native_key ? SettingsValue(*value.native_key) : SettingsValue{}},
            {"object_key", value.object_key ? SettingsValue(*value.object_key) : SettingsValue{}},
            {"payload",
                {{"provider", value.payload.provider_id},
                    {"format", value.payload.format},
                    {"version", static_cast<std::uint64_t>(value.payload.version)},
                    {"bytes", std::move(bytes)}}}};
        return true;
    }
    inline bool decode_reference(const SettingsValue &value, asset::AssetRef &output, diagnostics::Failure &failure) {
        const auto field = [&](const SettingsValue &object, const char *key) -> const SettingsValue * {
            if (!object.is_object() || !object.contains(key)) {
                failure = {"invalid_export", std::string("Missing asset reference field: ") + key};
                return nullptr;
            }
            return &object.at(key);
        };
        const auto text = [&](const SettingsValue &object, const char *key, std::string &out) {
            const auto *v = field(object, key);
            if (!v) {
                return false;
            }
            if (!v->is_string()) {
                failure = {"invalid_export", std::string("Asset reference field must be a string: ") + key};
                return false;
            }
            out = v->get_string();
            return true;
        };
        const auto number = [&]<class T>(const SettingsValue &object, const char *key, T &out) {
            const auto *v = field(object, key);
            if (!v) {
                return false;
            }
            if (!serialization::read_integer_value(*v, out)) {
                failure = {"invalid_export",
                    localization::message("message.configuration.asset_reference_requires_exact_nonnegative_integers")};
                return false;
            }
            return true;
        };
        const auto optional = [&](const SettingsValue &object, const char *key, std::optional<std::string> &out) {
            const auto *v = field(object, key);
            if (!v) {
                return false;
            }
            if (v->is_null()) {
                out.reset();
                return true;
            }
            if (!v->is_string()) {
                failure = {"invalid_export", std::string("Asset reference field must be null or a string: ") + key};
                return false;
            }
            out = v->get_string();
            return true;
        };
        asset::AssetRef result;
        const auto *identity = field(value, "identity");
        if (!identity || !text(*identity, "provider", result.identity.provider_id) ||
            !text(*identity, "game", result.identity.family_id) ||
            !text(*identity, "build", result.identity.format_version) ||
            !text(value, "adapter_revision", result.adapter_revision) ||
            !text(value, "reader_revision", result.reader_revision) || !text(value, "catalog_id", result.catalog_id) ||
            !text(value, "source_id", result.source_id) || !text(value, "asset_id", result.asset_id) ||
            !number(value, "source_generation", result.source_generation) ||
            !number(value, "ordinal", result.ordinal)) {
            return false;
        }
        std::string path;
        if (!text(value, "source_path", path) || !io::decode_path(path, result.source_path, failure) ||
            !text(value, "source_revision", result.source_revision) || !text(value, "type_id", result.type_id) ||
            !optional(value, "source_observation", result.source_observation) ||
            !optional(value, "native_key", result.native_key) || !optional(value, "object_key", result.object_key)) {
            return false;
        }
        const auto *payload = field(value, "payload");
        if (!payload || !text(*payload, "provider", result.payload.provider_id) ||
            !text(*payload, "format", result.payload.format) || !number(*payload, "version", result.payload.version)) {
            return false;
        }
        const auto *bytes = field(*payload, "bytes");
        if (!bytes) {
            return false;
        }
        if (!bytes->is_array()) {
            failure = {"invalid_export",
                localization::message("message.configuration.asset_reference_payload_must_be_a_byte_array")};
            return false;
        }
        for (const auto &value : bytes->get_array()) {
            std::uint8_t byte = 0;
            if (!serialization::read_integer_value(value, byte)) {
                failure = {"invalid_export",
                    localization::message("message.configuration.asset_reference_requires_exact_nonnegative_integers")};
                return false;
            }
            result.payload.bytes.push_back(byte);
        }
        output = std::move(result);
        return true;
    }
    inline bool json_text(const SettingsValue &value, std::string &output, diagnostics::Failure &failure) {
        return encode_json_record(value, output, failure);
    }
    inline bool quality(ImageQuality value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        switch (value) {
        case ImageQuality::local_highest: {
            operation_output = "local_highest";
            return true;
        }
        case ImageQuality::highest: {
            operation_output = "highest";
            return true;
        }
        case ImageQuality::mip: {
            operation_output = "mip";
            return true;
        }
        }
        operation_failure = diagnostics::Failure{
            "invalid_export", qcodex::localization::message("message.codec.unknown_image_quality")};
        return false;
    }
    inline bool existing(ExistingFiles value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        switch (value) {
        case ExistingFiles::skip: {
            operation_output = "skip";
            return true;
        }
        case ExistingFiles::error: {
            operation_output = "error";
            return true;
        }
        case ExistingFiles::overwrite: {
            operation_output = "overwrite";
            return true;
        }
        case ExistingFiles::rename: {
            operation_output = "rename";
            return true;
        }
        }
        operation_failure = diagnostics::Failure{
            "invalid_export", qcodex::localization::message("message.codec.unknown_existing_file_policy")};
        return false;
    }

    inline bool lod_mode(LodMode value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        switch (value) {
        case LodMode::highest: {
            operation_output = "highest";
            return true;
        }
        case LodMode::one: {
            operation_output = "one";
            return true;
        }
        case LodMode::all: {
            operation_output = "all";
            return true;
        }
        }
        operation_failure = diagnostics::Failure{
            "invalid_export", qcodex::localization::message("message.codec.unknown_lod_selection")};
        return false;
    }
    inline bool texture_format(
        TextureFormat value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        switch (value) {
        case TextureFormat::png: {
            operation_output = "png";
            return true;
        }
        case TextureFormat::dds: {
            operation_output = "dds";
            return true;
        }
        }
        operation_failure = diagnostics::Failure{
            "invalid_export", qcodex::localization::message("message.codec.unknown_texture_format")};
        return false;
    }

    inline bool exporter_record(const ExporterInfo &value, wire::Exporter &output, diagnostics::Failure &failure) {
        wire::Exporter result{value.id,
            localization::render(value.name, "en"),
            value.version,
            {value.contract, value.contract_version},
            value.format,
            {value.settings.version, value.settings.page_id}};
        for (const auto &field : value.settings.fields) {
            wire::Field record;
            record.key = field.key;
            record.label = localization::render(field.label, "en");
            record.group = localization::render(field.group, "en");
            record.description = localization::render(field.description, "en");
            record.type = static_cast<unsigned>(field.type);
            if (!json_text(field.default_value, record.default_value.str, failure)) {
                return false;
            }
            record.minimum = field.minimum;
            record.maximum = field.maximum;
            for (const auto &choice : field.choices) {
                record.choices.push_back({choice.value, localization::render(choice.label, "en")});
            }
            record.optional = field.optional;
            if (field.visible_when) {
                wire::Visibility condition;
                condition.field = field.visible_when->field;
                if (!json_text(field.visible_when->equals, condition.equals.str, failure)) {
                    return false;
                }
                record.visible_when = std::move(condition);
            }
            record.asset_contract = field.asset_contract;
            result.settings.fields.push_back(std::move(record));
        }
        output = std::move(result);
        return true;
    }
    inline wire::Binding binding_record(const Binding &value) {
        return {value.default_exporter,
            value.exporters,
            value.id,
            {value.identity.format_version, value.identity.family_id, value.identity.provider_id},
            value.input_contract,
            value.input_version,
            localization::render(value.name, "en"),
            value.type_ids};
    }
    inline bool selection_record(const Selection &value, wire::Selection &output, diagnostics::Failure &failure) {
        SettingsValue fields;
        if (!value.configuration.values(fields, failure)) {
            return false;
        }
        std::string text;
        if (!json_text(fields, text, failure)) {
            return false;
        }
        output = {value.binding_id, value.exporter_id, glz::raw_json{std::move(text)}};
        return true;
    }
    inline bool status(ItemStatus value, std::string &operation_output, diagnostics::Failure &operation_failure) {
        switch (value) {
        case ItemStatus::succeeded: {
            operation_output = "succeeded";
            return true;
        }
        case ItemStatus::failed: {
            operation_output = "failed";
            return true;
        }
        case ItemStatus::skipped: {
            operation_output = "skipped";
            return true;
        }
        case ItemStatus::unsupported: {
            operation_output = "unsupported";
            return true;
        }
        case ItemStatus::cancelled: {
            operation_output = "cancelled";
            return true;
        }
        }
        operation_failure = diagnostics::Failure{
            "invalid_export", qcodex::localization::message("message.codec.unknown_export_status")};
        return false;
    }
    /// @brief 按原始字节生成小写十六进制，避免无效文本再次破坏 JSON 诊断。
    inline std::string byte_hex(std::string_view bytes) {
        constexpr std::string_view digits = "0123456789abcdef";
        std::string result;
        result.reserve(bytes.size() * 2);
        for (const unsigned char byte : bytes) {
            result.push_back(digits[byte >> 4]);
            result.push_back(digits[byte & 15]);
        }
        return result;
    }
    inline bool item_record(const Item &value, wire::Item &output, diagnostics::Failure &failure) {
        wire::Item result;
        if (!reference_record(value.asset, result.asset, failure) || !status(value.status, result.status, failure)) {
            return false;
        }
        if (value.output) {
            std::string path;
            if (!io::encode_path(*value.output, path, failure)) {
                return false;
            }
            result.output = std::move(path);
        }
        result.name = localization::render(value.name, "en");
        result.code = value.code;
        result.diagnostics = localization::render_all(value.diagnostics, "en");
        for (auto &message : result.diagnostics) {
            if (!io::valid_utf8(message)) {
                message = "invalid_utf8 diagnostic bytes: " + byte_hex(message);
            }
        }
        result.input_index = value.input_index;
        result.target_index = value.target_index;
        result.exporter_id = value.exporter_id;
        result.project = value.project;
        output = std::move(result);
        return true;
    }
} // namespace qcodex::exporting::detail

template<> struct glz::meta<qcodex::exporting::detail::wire::Field> {
    using T = qcodex::exporting::detail::wire::Field;
    static constexpr auto value = glz::object("key",
        &T::key,
        "label",
        &T::label,
        "group",
        &T::group,
        "description",
        &T::description,
        "type",
        &T::type,
        "default",
        &T::default_value,
        "minimum",
        &T::minimum,
        "maximum",
        &T::maximum,
        "choices",
        &T::choices,
        "optional",
        &T::optional,
        "visible_when",
        &T::visible_when,
        "asset_contract",
        &T::asset_contract);
};

template<> struct glz::meta<qcodex::exporting::detail::wire::Identity> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::exporting::detail::wire::Locator> {
    using T = qcodex::exporting::detail::wire::Locator;
    static constexpr auto read_bytes = [](T &value, glz::raw_json_view raw, glz::context &context) {
        std::vector<glz::raw_json_view> tokens;
        if (const auto error = glz::read<qcodex::serialization::JsonReadOptions{}>(tokens, raw.str); error) {
            context.error = error.ec;
            return;
        }
        std::vector<std::uint16_t> bytes;
        bytes.reserve(tokens.size());
        for (const auto token : tokens) {
            std::uint8_t byte = 0;
            if (!qcodex::serialization::read_integer(token, byte, context)) {
                return;
            }
            bytes.push_back(byte);
        }
        value.bytes = std::move(bytes);
    };
    static constexpr auto value = glz::object("bytes",
        glz::custom<read_bytes, &T::bytes>,
        "format",
        &T::format,
        "provider",
        &T::provider,
        "version",
        qcodex::serialization::IntegerField<&T::version>::value);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::exporting::detail::wire::Reference> {
    using T = qcodex::exporting::detail::wire::Reference;
    static constexpr auto value = glz::object("adapter_revision",
        &T::adapter_revision,
        "asset_id",
        &T::asset_id,
        "catalog_id",
        &T::catalog_id,
        "identity",
        &T::identity,
        "native_key",
        &T::native_key,
        "object_key",
        &T::object_key,
        "ordinal",
        qcodex::serialization::IntegerField<&T::ordinal>::value,
        "payload",
        &T::payload,
        "reader_revision",
        &T::reader_revision,
        "source_generation",
        qcodex::serialization::IntegerField<&T::source_generation>::value,
        "source_id",
        &T::source_id,
        "source_observation",
        &T::source_observation,
        "source_path",
        &T::source_path,
        "source_revision",
        &T::source_revision,
        "type_id",
        &T::type_id);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::exporting::detail::wire::Selection> {
    using T = qcodex::exporting::detail::wire::Selection;
    static constexpr auto value =
        glz::object("binding_id", &T::binding_id, "configuration", &T::configuration, "exporter_id", &T::exporter_id);
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};
template<> struct glz::meta<qcodex::exporting::detail::wire::FrozenRow> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};

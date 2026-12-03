#pragma once
#include <qcodex/serialization/json.hpp>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::asset_readers::ff25::graph::blueprint {
    /**
     * @brief 蓝图输入的已知字段，保留是否实际出现并拒绝重复声明。
     * @note 这是本输入协议的 presence/duplicate 状态，不解释未知 JSON 字段。
     */
    template<class T, glz::string_literal Name> struct Field {
        bool present = false;
        T value{};
    };
    struct Identity {
        Field<std::uint32_t, "type_enum"> type_enum;
        Field<std::uint64_t, "owner_index"> owner_index;
        Field<std::string, "name_hash"> name_hash;
        Field<std::uint64_t, "struct_size"> struct_size;
        Field<std::uint64_t, "stream_offset"> stream_offset;
    };
    struct Property {
        Field<std::uint32_t, "index"> index;
        Field<std::uint32_t, "kind"> kind;
        Field<std::optional<std::string>, "name"> name;
    };
    struct PropertyTable {
        Field<std::uint32_t, "count"> count;
        Field<std::vector<Property>, "entries"> entries;
    };
    struct AttachmentBlueprint {
        Field<Identity, "identity"> identity;
        Field<PropertyTable, "property_table"> property_table;
    };
    struct SlotEdge {
        Field<std::uint64_t, "bp_owner"> bp_owner;
        Field<std::uint64_t, "slot_offset"> slot_offset;
        Field<std::uint64_t, "att_owner"> att_owner;
    };
    struct WeaponBlueprint {
        Field<Identity, "identity"> identity;
        Field<std::vector<SlotEdge>, "slot_edges"> slot_edges;
    };
    struct Attachment {
        Field<std::string, "name"> name;
    };
    struct Provenance {
        Field<std::string, "task"> task;
        Field<std::vector<std::string>, "capture_runs"> capture_runs;
        Field<std::string, "mode"> mode;
        Field<std::string, "dedup_key"> dedup_key;
        Field<std::string, "catalog"> catalog;
        Field<std::string, "capture_run5_sha256"> capture_run5_sha256;
        Field<std::string, "capture_run6_sha256"> capture_run6_sha256;
    };
    struct Meta {
        Field<std::uint32_t, "n_attachment_blueprints"> n_attachment_blueprints;
        Field<std::uint32_t, "n_weapon_blueprints"> n_weapon_blueprints;
    };
    /// @brief 调用方明确选定的蓝图输入；引用和来源证明仍需独立核验。
    struct Document {
        Field<std::string, "schema"> schema;
        Field<std::optional<Provenance>, "_provenance"> provenance;
        Field<std::optional<Meta>, "meta"> meta;
        Field<std::vector<AttachmentBlueprint>, "attachment_blueprints"> attachment_blueprints;
        Field<std::vector<WeaponBlueprint>, "weapon_blueprints"> weapon_blueprints;
        Field<std::map<std::string, Field<Attachment, "attachments owner">, std::less<>>, "attachments"> attachments;
    };
}

template<class T, glz::string_literal Name>
struct glz::from<glz::JSON, qcodex::asset_readers::ff25::graph::blueprint::Field<T, Name>> {
    template<auto Options> static void op(auto &field, auto &context, auto &it, auto end) {
        if (field.present) {
            context.error = glz::error_code::constraint_violated;
            context.custom_error_message = Name.sv();
            return;
        }
        field.present = true;
        if constexpr (std::unsigned_integral<T>) {
            glz::raw_json_view raw;
            glz::parse<glz::JSON>::op<Options>(raw, context, it, end);
            if (bool(context.error)) {
                return;
            }
            const auto first = raw.str.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos || raw.str[first] == '-') {
                context.error = glz::error_code::parse_number_failure;
                return;
            }
            qcodex::serialization::read_integer(raw, field.value, context);
        } else {
            glz::parse<glz::JSON>::op<Options>(field.value, context, it, end);
        }
    }
};

template<> struct glz::meta<qcodex::asset_readers::ff25::graph::blueprint::Property> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "name";
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::graph::blueprint::WeaponBlueprint> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "slot_edges";
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::graph::blueprint::Provenance> {
    using T = qcodex::asset_readers::ff25::graph::blueprint::Provenance;
    static constexpr auto value = glz::object("task",
        &T::task,
        "capture_runs",
        &T::capture_runs,
        "mode",
        &T::mode,
        "capture_mode",
        &T::mode,
        "dedup_key",
        &T::dedup_key,
        "catalog",
        &T::catalog,
        "capture_run5_sha256",
        &T::capture_run5_sha256,
        "capture_run6_sha256",
        &T::capture_run6_sha256);
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::graph::blueprint::Meta> {
    static constexpr bool requires_key(std::string_view, bool) {
        return false;
    }
};
template<> struct glz::meta<qcodex::asset_readers::ff25::graph::blueprint::Document> {
    using T = qcodex::asset_readers::ff25::graph::blueprint::Document;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "_provenance",
        &T::provenance,
        "meta",
        &T::meta,
        "attachment_blueprints",
        &T::attachment_blueprints,
        "weapon_blueprints",
        &T::weapon_blueprints,
        "attachments",
        &T::attachments);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "_provenance" && key != "meta";
    }
};

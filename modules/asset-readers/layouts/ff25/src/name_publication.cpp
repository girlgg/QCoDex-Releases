#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff25/names.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "formats/ff25.hpp"
#include "name_exchange_rules.hpp"
#include <qcodex/serialization/json.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <set>

namespace qcodex::asset_readers::ff25 {
    struct PublicationName {
        std::string hash, name, raw_name;
        std::string source = "hashswarm-publication", status = "verified";
    };
    /// @brief 发布目录核验后产生的标准名称结果信封；字段顺序维持原有规范输出。
    struct PublicationResult {
        std::string domain;
        std::vector<PublicationName> entries;
        std::string family, format_version;
        std::string kind = "name_results";
        std::string revision, rule_id;
        std::uint64_t rule_revision = 0;
        std::uint32_t schema_version = 1;
        std::string source_revision;
    };
    namespace {
        // 发布修订覆盖所有未知扩展；必须保留动态树、整数宽度和字典序，不能只摘取已知字段。
        using PublicationValue = glz::generic_sorted_u64;
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"publication_invalid", std::move(message)};
        }
        diagnostics::Failure tampered(localization::Text message) {
            return diagnostics::Failure{"publication_tampered", std::move(message)};
        }
        bool require(const PublicationValue &object,
            std::string_view key,
            const PublicationValue *&operation_output,
            diagnostics::Failure &operation_failure) {
            if (object.is_object()) {
                const auto &fields = object.get_object();
                const auto found = fields.find(key);
                if (found != fields.end()) {
                    operation_output = &found->second;
                    return true;
                }
            }
            operation_failure = invalid(localization::message(
                "message.name-publication.publication_object_is_missing_field", {std::string(key)}));
            return false;
        }
        std::optional<std::string> optional_string(const PublicationValue &object, std::string_view key) {
            if (object.is_object()) {
                const auto &fields = object.get_object();
                const auto found = fields.find(key);
                if (found != fields.end() && found->second.is_string()) {
                    return found->second.get_string();
                }
            }
            return {};
        }
        bool field(const PublicationValue &object,
            std::string_view key,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            const PublicationValue *read_1;
            if (!require(object, key, read_1, operation_failure)) {
                return false;
            }
            const auto &value = (*read_1);
            if (!value.is_string()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.publication_field_must_be_a_string", {std::string(key)}));
                return false;
            }
            operation_output = std::move(value.get<std::string>());
            return true;
        }
        std::optional<std::uint64_t> unsigned_integer(const PublicationValue &value) {
            if (value.is_uint64()) {
                return value.get<std::uint64_t>();
            }
            if (value.is_int64() && value.get<std::int64_t>() >= 0) {
                return static_cast<std::uint64_t>(value.get<std::int64_t>());
            }
            return {};
        }
        bool number(const PublicationValue &object,
            std::string_view key,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure) {
            const PublicationValue *read_1;
            if (!require(object, key, read_1, operation_failure)) {
                return false;
            }
            const auto value = unsigned_integer((*read_1));
            if (!value) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.publication_field_must_be_a_nonnegative_integer", {std::string(key)}));
                return false;
            }
            operation_output = std::move(*value);
            return true;
        }
        bool publication_array(const PublicationValue &object,
            std::string_view key,
            const PublicationValue *&operation_output,
            diagnostics::Failure &operation_failure) {
            const PublicationValue *read_1;
            if (!require(object, key, read_1, operation_failure)) {
                return false;
            }
            const auto &value = (*read_1);
            if (!value.is_array()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.publication_field_must_be_an_array", {std::string(key)}));
                return false;
            }
            operation_output = std::move(&value);
            return true;
        }
        bool hex(std::string_view value, std::size_t width) {
            return value.size() == width && std::ranges::all_of(value, [](unsigned char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            });
        }
        bool schema(const PublicationValue &object, diagnostics::Failure &operation_failure) {
            const PublicationValue *read_1;
            if (!require(object, "schema_version", read_1, operation_failure)) {
                return false;
            }
            if (unsigned_integer((*read_1)) != 1) {
                operation_failure = diagnostics::Failure{"unsupported_schema_version",
                    qcodex::localization::message(
                        "message.name-publication.publication_object_does_not_use_schema_version_1")};
                return false;
            }

            return true;
        }
        bool kind(const PublicationValue &object, std::string_view expected, diagnostics::Failure &operation_failure) {
            std::string read_1;
            if (!field(object, "kind", read_1, operation_failure)) {
                return false;
            }
            if (std::move(read_1) != expected) {
                operation_failure = diagnostics::Failure{"unexpected_kind",
                    qcodex::localization::message(
                        "message.name-publication.publication_object_is_not_kind", {std::string(expected)})};
                return false;
            }

            return true;
        }
        bool revision(
            const PublicationValue &object, std::string_view expected, diagnostics::Failure &operation_failure) {
            std::string read_1;
            if (!field(object, "revision", read_1, operation_failure)) {
                return false;
            }
            if (std::move(read_1) != expected) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.publication_object_revision_does_not_match_the_resolved_revision"));
                return false;
            }

            return true;
        }
        bool parse(std::span<const std::byte> bytes,
            bool object,
            PublicationValue &operation_output,
            diagnostics::Failure &operation_failure) {
            std::string text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            if (text.starts_with("\xef\xbb\xbf")) {
                operation_failure = diagnostics::Failure{"invalid_json",
                    qcodex::localization::message(
                        "message.name-publication.publication_json_does_not_accept_utf_8_bom")};
                return false;
            }
            // serde_json 1.0.151 preserves a bare -0 as floating negative zero.
            std::string input;
            input.reserve(text.size());
            bool quoted = false, escaped = false, too_deep = false;
            std::size_t depth = 0;
            for (std::size_t i = 0; i < text.size(); ++i) {
                const char c = text[i];
                input += c;
                if (quoted) {
                    if (escaped) {
                        escaped = false;
                    } else if (c == '\\') {
                        escaped = true;
                    } else if (c == '"') {
                        quoted = false;
                    }
                    continue;
                }
                if (c == '"') {
                    quoted = true;
                    continue;
                }
                if (c == '{' || c == '[') {
                    if (++depth >= 128) {
                        too_deep = true;
                    }
                } else if ((c == '}' || c == ']') && depth) {
                    --depth;
                }
                if (c == '-' && i + 1 < text.size() && text[i + 1] == '0') {
                    const auto end = i + 2;
                    const bool delimiter = end == text.size() || text[end] == ',' || text[end] == ']' ||
                        text[end] == '}' || text[end] == ' ' || text[end] == '\r' || text[end] == '\n' ||
                        text[end] == '\t';
                    if (delimiter) {
                        input += "0.0";
                        ++i;
                    }
                }
            }
            if (too_deep) {
                operation_failure = diagnostics::Failure{"invalid_json",
                    localization::message("message.name-imports.json_nesting_exceeds_the_original_parser_limit")};
                return false;
            }
            PublicationValue value;
            if (glz::read<serialization::JsonReadOptions{}>(value, input)) {
                operation_failure = diagnostics::Failure{"invalid_json", "Invalid JSON document"};
                return false;
            }
            if (object && !value.is_object()) {
                operation_failure = diagnostics::Failure{"invalid_json",
                    qcodex::localization::message("message.name-publication.publication_object_must_be_a_json_object")};
                return false;
            }
            operation_output = std::move(value);
            return true;
        }

        bool floating(double value, std::string &out, diagnostics::Failure &operation_failure) {
            // Pinned serde_json 1.0.151 / zmij 1.0.23: shortest digits, fixed
            // decimal exponents -5..15, .0 for integral floats, explicit positive e.
            if (value == 0) {
                out += std::signbit(value) ? "-0.0" : "0.0";
                return true;
            }
            std::array<char, 64> buffer{};
            const auto encoded =
                std::to_chars(buffer.data(), buffer.data() + buffer.size(), value, std::chars_format::scientific);
            if (encoded.ec != std::errc{}) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.could_not_canonicalize_publication_number"));
                return false;
            }
            std::string_view text(buffer.data(), encoded.ptr);
            const auto e = text.find('e');
            auto exponent_text = text.substr(e + 1);
            if (exponent_text.starts_with('+')) {
                exponent_text.remove_prefix(1);
            }
            int exponent = 0;
            const auto parsed =
                std::from_chars(exponent_text.data(), exponent_text.data() + exponent_text.size(), exponent);
            if (parsed.ec != std::errc{}) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.could_not_canonicalize_publication_number_exponent"));
                return false;
            }
            auto mantissa = text.substr(0, e);
            if (mantissa.starts_with('-')) {
                out += '-';
                mantissa.remove_prefix(1);
            }
            std::string digits;
            for (const char c : mantissa) {
                if (c != '.') {
                    digits += c;
                }
            }
            if (exponent < -5 || exponent > 15) {
                out += digits.front();
                if (digits.size() > 1) {
                    out += '.';
                    out += digits.substr(1);
                }
                out += 'e';
                if (exponent >= 0) {
                    out += '+';
                }
                out += std::to_string(exponent);
            } else if (exponent < 0) {
                out += "0.";
                out.append(static_cast<std::size_t>(-exponent - 1), '0');
                out += digits;
            } else {
                const auto point = static_cast<std::size_t>(exponent + 1);
                if (point >= digits.size()) {
                    out += digits;
                    out.append(point - digits.size(), '0');
                    out += ".0";
                } else {
                    out += digits.substr(0, point);
                    out += '.';
                    out += digits.substr(point);
                }
            }

            return true;
        }
        template<class T> bool append_json(const T &value, std::string &output, diagnostics::Failure &failure) {
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text)) {
                failure = invalid(glz::format_error(error, text));
                return false;
            }
            output += text;
            return true;
        }
        bool canonical(const PublicationValue &value,
            std::string &out,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (value.is_object()) {
                out += '{';
                bool first = true;
                for (const auto &[key, item] : value.get_object()) {
                    if (!first) {
                        out += ',';
                    }
                    first = false;
                    if (!append_json(key, out, operation_failure)) {
                        return false;
                    }
                    out += ':';
                    if (!canonical(item, out, operation_failure, stop)) {
                        return false;
                    }
                }
                out += '}';
            } else if (value.is_array()) {
                out += '[';
                bool first = true;
                for (const auto &item : value.get_array()) {
                    if (!first) {
                        out += ',';
                    }
                    first = false;
                    if (!canonical(item, out, operation_failure, stop)) {
                        return false;
                    }
                }
                out += ']';
            } else if (value.is_double()) {
                if (!floating(value.get<double>(), out, operation_failure)) {
                    return false;
                }

            } else {
                if (!append_json(value, out, operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool digest(const PublicationValue &value,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::string text;
            if (!canonical(value, text, operation_failure, stop)) {
                return false;
            }

            std::string read_1;
            if (!crypto::sha256(std::as_bytes(std::span(text)), read_1, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(std::move(read_1));
            return true;
        }
        PublicationValue body(const PublicationValue &value, bool for_revision = false) {
            auto copy = value;
            copy.get_object().erase("sha256");
            if (for_revision) {
                copy.get_object().erase("revision");
            }
            return copy;
        }
        bool embedded(const PublicationValue &object,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::string declared;
            if (!field(object, "sha256", declared, operation_failure)) {
                return false;
            }
            std::string read_1;
            if (!digest(body(object), read_1, operation_failure, stop)) {
                return false;
            }
            if (declared != std::move(read_1)) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.embedded_publication_sha256_does_not_match_the_content"));
                return false;
            }
            operation_output = std::move(declared);
            return true;
        }
        bool target_hash(
            std::string_view text, std::string &operation_output, diagnostics::Failure &operation_failure) {
            while (text.starts_with("0x")) {
                text.remove_prefix(2);
            }
            if (!hex(text, 16)) {
                operation_failure = diagnostics::Failure{"invalid_hash",
                    qcodex::localization::message(
                        "message.name-publication.publication_target_must_be_a_64_character_hexadecimal_hash")};
                return false;
            }
            std::string result(text);
            for (auto &c : result) {
                if (c >= 'A' && c <= 'F') {
                    c += ('a' - 'A');
                }
            }
            operation_output = std::move(result);
            return true;
        }
        struct Verified {
            PublicationValue manifest, results;
            names::PublicationEnvelope metadata;
        };
        bool verify(const PublicationValue &index,
            std::optional<std::string_view> pinned,
            const names::ReadPublicationObject &read,
            Verified &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (!schema(index, operation_failure)) {
                return false;
            }

            PublicationValue::array_t revisions;
            if (index.is_object()) {
                const auto &fields = index.get_object();
                const auto rows = fields.find("revisions");
                if (rows != fields.end() && rows->second.is_array()) {
                    revisions = rows->second.get_array();
                }
            }
            const auto current = optional_string(index, "current");
            const auto selected = pinned ? std::string(*pinned) : current.value_or("");
            if (!hex(selected, 64)) {
                operation_failure = invalid(pinned
                        ? qcodex::localization::message(
                              "message.name-publication.revision_must_be_a_64_character_hexadecimal_publication_revision")
                        : qcodex::localization::message(
                              "message.name-publication.publication_index_has_no_valid_current_revision"));
                return false;
            }
            const auto declared = std::ranges::find_if(revisions, [&](const auto &row) {
                return optional_string(row, "revision") == selected;
            });
            if (declared == revisions.end()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.publication_revision_is_not_declared_in_index_json_revisions"));
                return false;
            }
            std::set<std::string> sets;
            for (const auto &row : revisions) {
                if (auto set = optional_string(row, "target_set_id")) {
                    sets.insert(*set);
                }
            }
            if (sets.size() > 1) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.publication_directory_contains_multiple_target_sets_import_one_target_set_at_a_time"));
                return false;
            }
            auto set = optional_string(*declared, "target_set_id");
            if (!set && !sets.empty()) {
                set = *sets.begin();
            }
            if (!set) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.publication_revision_does_not_declare_target_set_id"));
                return false;
            }
            const auto load = [&](std::string_view key,
                                  std::vector<std::byte> &load_output,
                                  diagnostics::Failure &load_failure) -> bool {
                if ((stop).stop_requested()) {
                    load_failure = diagnostics::cancellation_failure();
                    return false;
                }

                return read(key, load_output, load_failure);
            };
            Verified result;
            auto &meta = result.metadata;
            meta.revision = selected;
            meta.target_set_id = *set;
            std::vector<std::byte> read_1;
            if (!load("targets/" + *set + "/" + selected + "/manifest.json", read_1, operation_failure)) {
                return false;
            }
            PublicationValue read_2;
            if (!parse(std::move(read_1), true, read_2, operation_failure)) {
                return false;
            }
            result.manifest = std::move(read_2);
            auto &manifest = result.manifest;
            if (!schema(manifest, operation_failure)) {
                return false;
            }

            if (!kind(manifest, "manifest", operation_failure)) {
                return false;
            }

            if (std::string validated_text; !embedded(manifest, validated_text, operation_failure, stop)) {
                return false;
            }
            if (!revision(manifest, selected, operation_failure)) {
                return false;
            }

            std::string read_3;
            if (!field(manifest, "target_set_id", read_3, operation_failure)) {
                return false;
            }
            if (std::move(read_3) != *set) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.manifest_target_set_does_not_match_the_index"));
                return false;
            }
            std::uint64_t page_size;
            if (!number(manifest, "page_size", page_size, operation_failure)) {
                return false;
            }
            std::uint64_t page_count;
            if (!number(manifest, "page_count", page_count, operation_failure)) {
                return false;
            }
            std::uint64_t entry_count;
            if (!number(manifest, "entry_count", entry_count, operation_failure)) {
                return false;
            }
            const PublicationValue *read_4;
            if (!publication_array(manifest, "pages", read_4, operation_failure)) {
                return false;
            }
            const auto &pages = read_4->get_array();
            if (pages.size() != page_count) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.manifest_page_count_does_not_match_the_pages_table_length"));
                return false;
            }
            PublicationValue::array_t page_bodies;
            PublicationValue::array_t minimal_pages;
            std::set<std::string> hashes;
            std::uint64_t total = 0;
            for (std::size_t i = 0; i < pages.size(); ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &declaration = pages[i];
                std::uint64_t page_number;
                if (!number(declaration, "page", page_number, operation_failure)) {
                    return false;
                }
                if (page_number != i + 1) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.publication_page_declaration_order_mismatch"));
                    return false;
                }
                std::string key;
                if (!field(declaration, "key", key, operation_failure)) {
                    return false;
                }
                std::string sha;
                if (!field(declaration, "sha256", sha, operation_failure)) {
                    return false;
                }
                std::uint64_t size;
                if (!number(declaration, "size", size, operation_failure)) {
                    return false;
                }
                std::uint64_t count;
                if (!number(declaration, "count", count, operation_failure)) {
                    return false;
                }
                std::vector<std::byte> bytes;
                if (!load(key, bytes, operation_failure)) {
                    return false;
                }
                if (bytes.size() != size) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.publication_page_byte_size_does_not_match_the_manifest", {key}));
                    return false;
                }
                PublicationValue page;
                if (!parse(bytes, true, page, operation_failure)) {
                    return false;
                }
                if (!schema(page, operation_failure)) {
                    return false;
                }

                if (!kind(page, "page", operation_failure)) {
                    return false;
                }

                std::string read_5;
                if (!embedded(page, read_5, operation_failure, stop)) {
                    return false;
                }
                if (std::move(read_5) != sha) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.publication_page_body_digest_does_not_match_the_manifest", {key}));
                    return false;
                }
                if (!revision(page, selected, operation_failure)) {
                    return false;
                }

                std::string read_6;
                if (!field(page, "target_set_id", read_6, operation_failure)) {
                    return false;
                }
                if (std::move(read_6) != *set) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.publication_page_target_set_does_not_match_the_manifest", {key}));
                    return false;
                }
                const PublicationValue *read_7;
                if (!require(page, "page", read_7, operation_failure)) {
                    return false;
                }
                if (unsigned_integer((*read_7)) != page_number) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.publication_page_number_does_not_match_the_manifest", {key}));
                    return false;
                }

                const PublicationValue *read_8;
                if (!publication_array(page, "entries", read_8, operation_failure)) {
                    return false;
                }
                const auto &entries = read_8->get_array();
                if (entries.size() != count || entries.size() > page_size) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.publication_page_entry_count_does_not_match_the_declaration", {key}));
                    return false;
                }
                for (const auto &entry : entries) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (!entry.is_string()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.name-publication.publication_page_entries_must_be_hash_strings"));
                        return false;
                    }
                    std::string read_9;
                    if (!target_hash(entry.get_string(), read_9, operation_failure)) {
                        return false;
                    }
                    hashes.insert(std::move(read_9));
                }
                total += entries.size();
                minimal_pages.push_back(PublicationValue{{"page", i + 1}, {"count", entries.size()}});
                page_bodies.push_back(body(page, true));
            }
            if (total != entry_count) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.manifest_entry_count_does_not_match_the_page_total"));
                return false;
            }
            std::vector<std::byte> read_10;
            if (!load("results/" + *set + "/" + selected + "/adopted.json", read_10, operation_failure)) {
                return false;
            }
            PublicationValue read_11;
            if (!parse(std::move(read_10), true, read_11, operation_failure)) {
                return false;
            }
            result.results = std::move(read_11);
            const auto &adopted = result.results;
            if (!schema(adopted, operation_failure)) {
                return false;
            }

            if (!kind(adopted, "results", operation_failure)) {
                return false;
            }

            if (std::string validated_text; !embedded(adopted, validated_text, operation_failure, stop)) {
                return false;
            }
            if (!revision(adopted, selected, operation_failure)) {
                return false;
            }

            std::string read_12;
            if (!field(adopted, "target_set_id", read_12, operation_failure)) {
                return false;
            }
            if (std::move(read_12) != *set) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.adopted_target_set_does_not_match_the_manifest"));
                return false;
            }
            std::uint64_t adopted_count;
            if (!number(adopted, "adopted_count", adopted_count, operation_failure)) {
                return false;
            }
            const PublicationValue *read_13;
            if (!publication_array(adopted, "entries", read_13, operation_failure)) {
                return false;
            }
            const auto &entries = read_13->get_array();
            if (entries.size() != adopted_count) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.adopted_count_does_not_match_the_adopted_entry_count"));
                return false;
            }
            for (const auto &entry : entries) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::string read_14;
                if (!field(entry, "hash", read_14, operation_failure)) {
                    return false;
                }
                std::string read_15;
                if (!target_hash(std::move(read_14), read_15, operation_failure)) {
                    return false;
                }
                if (!hashes.contains(std::move(read_15))) {
                    operation_failure = tampered(qcodex::localization::message(
                        "message.name-publication.adopted_hash_is_not_in_this_revision_s_target_set_pages"));
                    return false;
                }
            }
            auto manifest_body = body(manifest, true);
            manifest_body["pages"] = std::move(minimal_pages);
            std::string read_16;
            if (!digest(PublicationValue{{"manifest", std::move(manifest_body)},
                            {"pages", std::move(page_bodies)},
                            {"results", body(adopted, true)}},
                    read_16,
                    operation_failure,
                    stop)) {
                return false;
            }
            if (std::move(read_16) != selected) {
                operation_failure = tampered(qcodex::localization::message(
                    "message.name-publication.publication_revision_does_not_match_the_recomputed_content_address"));
                return false;
            }
            meta.pages_verified = pages.size();
            meta.target_hashes = hashes.size();
            meta.adopted_hashes = entries.size();
            operation_output = std::move(result);
            return true;
        }
        bool convert(Verified verified,
            const source::FormatIdentity &identity,
            names::PublicationEnvelope &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            auto result = std::move(verified.metadata);
            const auto &manifest = verified.manifest;
            std::string resource_id;
            if (!field(manifest, "family", resource_id, operation_failure)) {
                return false;
            }
            std::string build;
            if (!field(manifest, "format_version", build, operation_failure)) {
                return false;
            }
            std::string domain;
            if (!field(manifest, "domain", domain, operation_failure)) {
                return false;
            }
            std::string rule_id;
            if (!field(manifest, "rule_id", rule_id, operation_failure)) {
                return false;
            }
            std::uint64_t read_1;
            if (!number(manifest, "rule_revision", read_1, operation_failure)) {
                return false;
            }
            result.rule_revision = read_1;
            if (!result.rule_revision || result.rule_revision > static_cast<std::uint64_t>(INT64_MAX)) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.manifest_rule_revision_must_be_a_declared_positive_integer_revision"));
                return false;
            }
            std::string read_2;
            if (!field(manifest, "source_revision", read_2, operation_failure)) {
                return false;
            }
            result.source_revision = std::move(read_2);
            if (!hex(result.source_revision, 64)) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.name-publication.manifest_source_revision_must_be_a_64_character_hexadecimal_target_set_revision"));
                return false;
            }
            if (resource_id != identity.family_id || build != identity.format_version) {
                operation_failure = diagnostics::Failure{"build_mismatch",
                    qcodex::localization::message(
                        "message.name-publication.published_game_or_build_does_not_match_a_currently_supported_build")};
                return false;
            }
            const auto rule = name_exchange::rule_by_id(rule_id);
            if (!rule) {
                operation_failure = diagnostics::Failure{
                    "unknown_rule", qcodex::localization::message("message.name-imports.unknown_rule_id", {rule_id})};
                return false;
            }
            if (rule->domain != domain) {
                operation_failure = diagnostics::Failure{"rule_mismatch",
                    qcodex::localization::message(
                        "message.name-publication.rule_binding_domain_does_not_match_publication_domain")};
                return false;
            }
            struct Entry {
                std::uint64_t hash;
                std::string name, raw;
            };
            std::vector<Entry> entries;
            const PublicationValue *read_4;
            if (!publication_array(verified.results, "entries", read_4, operation_failure)) {
                return false;
            }
            for (const auto &item : read_4->get_array()) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::string read_3;
                if (!field(item, "hash", read_3, operation_failure)) {
                    return false;
                }
                const auto hash = name_exchange::parse_hash(std::move(read_3), *rule);
                if (!hash) {
                    operation_failure = diagnostics::Failure{"invalid_hash",
                        qcodex::localization::message(
                            "message.name-publication.adopted_entry_hash_format_does_not_match_the_rule")};
                    return false;
                }
                std::string name;
                if (!field(item, "name", name, operation_failure)) {
                    return false;
                }
                if (name.empty()) {
                    operation_failure = diagnostics::Failure{"invalid_name",
                        qcodex::localization::message("message.name-publication.adopted_entry_name_is_empty")};
                    return false;
                }
                const auto raw = optional_string(item, "raw_name").value_or(name);
                entries.push_back({*hash, std::move(name), raw});
            }

            std::stable_sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
                return a.hash < b.hash;
            });
            PublicationResult envelope{domain,
                {},
                resource_id,
                build,
                "name_results",
                result.revision,
                rule_id,
                result.rule_revision,
                1,
                result.source_revision};
            envelope.entries.reserve(entries.size());
            for (const auto &entry : entries) {
                envelope.entries.push_back({name_exchange::format_hash(entry.hash, *rule),
                    entry.name,
                    entry.raw,
                    "hashswarm-publication",
                    "verified"});
            }
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(envelope, result.envelope)) {
                operation_failure = invalid(glz::format_error(error, result.envelope));
                return false;
            }
            if (const auto error = glz::validate_json(result.envelope)) {
                operation_failure = invalid(glz::format_error(error, result.envelope));
                return false;
            }
            result.envelope += '\n';
            std::string read_5;
            if (!crypto::sha256(std::as_bytes(std::span(result.envelope)), read_5, operation_failure, stop)) {
                return false;
            }
            result.envelope_sha256 = std::move(read_5);
            result.entry_count = entries.size();
            operation_output = std::move(result);
            return true;
        }
    } // namespace
    bool load_name_publication(const source::FormatIdentity &identity,
        std::span<const std::byte> index,
        std::optional<std::string_view> revision,
        const names::ReadPublicationObject &read,
        names::PublicationEnvelope &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if (identity != formats::format_descriptor().identity) {
            operation_failure = diagnostics::Failure{"unsupported_build",
                qcodex::localization::message("message.name-exports.name_exchange_does_not_support_this_build")};
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        PublicationValue read_1_input_value;
        if (!parse(index, false, read_1_input_value, operation_failure)) {
            return false;
        }
        auto read_1 = std::move(read_1_input_value);
        Verified read_2_input_value;
        if (!verify(std::move(read_1), revision, read, read_2_input_value, operation_failure, stop)) {
            return false;
        }
        auto read_2 = std::move(read_2_input_value);
        names::PublicationEnvelope read_3_input_value;
        if (!convert(std::move(read_2), identity, read_3_input_value, operation_failure, stop)) {
            return false;
        }
        auto read_3 = std::move(read_3_input_value);
        operation_output = std::move(std::move(read_3));
        return true;
    }
} // namespace qcodex::asset_readers::ff25

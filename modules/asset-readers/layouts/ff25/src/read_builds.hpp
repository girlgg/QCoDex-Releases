#pragma once
#include <qcodex/asset_readers/iw_fastfile/read_builds.hpp>
#include <string>
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/io/fields.hpp>
#include <qcodex/io/path.hpp>

namespace qcodex::asset_readers::ff25 {
    /** @brief 将完整读取来源上下文追加到进程内键；字段编码不作为持久文档格式。 */
    inline bool append_reader_context(
        io::FieldWriter &key, const source::SourceContext &context, diagnostics::Failure &failure) {
        const auto identity = [&](const source::FormatIdentity &value) {
            key.text(value.provider_id);
            key.text(value.family_id);
            key.text(value.format_version);
        };
        const auto path = [&](const std::filesystem::path &value) {
            std::string text;
            if (!io::encode_path(value, text, failure)) {
                return false;
            }
            key.text(text);
            return true;
        };
        identity(context.identity);
        key.text(context.adapter_revision);
        key.text(context.text_encoding);
        if (!path(context.input) || !path(context.dependency_root) || !path(context.asset_root)) {
            return false;
        }
        key.number(context.members.size());
        for (const auto &member : context.members) {
            if (!append_reader_context(key, member, failure)) {
                return false;
            }
        }
        key.number(context.ancestor_sources.size());
        for (const auto &ancestor : context.ancestor_sources) {
            if (!append_reader_context(key, ancestor, failure)) {
                return false;
            }
        }
        key.number(context.shared_sources.size());
        for (const auto &shared : context.shared_sources) {
            if (!append_reader_context(key, shared, failure)) {
                return false;
            }
        }
        return true;
    }
    /** @brief 以完整来源上下文、原始 AssetRef 和领域请求标签编码读取器关系缓存键。 */
    inline bool reader_cache_key(std::string_view request,
        const source::SourceContext &context,
        const asset::AssetRef &ref,
        std::string &output,
        diagnostics::Failure &failure) {
        io::FieldWriter key;
        key.text(request);
        if (!append_reader_context(key, context, failure)) {
            return false;
        }
        const auto identity = [&](const source::FormatIdentity &value) {
            key.text(value.provider_id);
            key.text(value.family_id);
            key.text(value.format_version);
        };
        const auto path = [&](const std::filesystem::path &value) {
            std::string text;
            if (!io::encode_path(value, text, failure)) {
                return false;
            }
            key.text(text);
            return true;
        };
        identity(ref.identity);
        key.text(ref.adapter_revision);
        key.text(ref.reader_revision);
        key.text(ref.catalog_id);
        key.text(ref.source_id);
        key.text(ref.asset_id);
        key.number(ref.source_generation);
        key.number(ref.ordinal);
        if (!path(ref.source_path)) {
            return false;
        }
        key.text(ref.source_revision);
        key.text(ref.type_id);
        key.optional(ref.source_observation);
        key.optional(ref.native_key);
        key.optional(ref.object_key);
        key.text(ref.payload.provider_id);
        key.text(ref.payload.format);
        key.number(ref.payload.version);
        key.number(ref.payload.bytes.size());
        key.bytes.insert(key.bytes.end(), ref.payload.bytes.begin(), ref.payload.bytes.end());
        output.assign(key.bytes.begin(), key.bytes.end());
        return true;
    }
    using iw_fastfile::ReadBuilds;
}

#include <qcodex/asset_readers/ff24/lua.hpp>
#include <qcodex/compression/zlib.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "../name_rules.hpp"
#include "../composition/roster_names.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include "records.hpp"
#include <algorithm>
#include <format>

namespace qcodex::asset_readers::ff24 {
    namespace {
        constexpr std::string_view lua_type = "native:24:0000004c";
        // FF24 原生模块路径缓冲区为 128 字节，包含 .lua 与终止符。原始读取器限制解压输出为 0xc0000 字节。
        constexpr std::size_t max_module_bytes = 123;
        constexpr std::size_t max_chunk_bytes = 0xc0000;
        std::string module_path(std::string_view module) {
            std::string path(module);
            std::ranges::replace(path, '.', '/');
            path += ".lua";
            return path;
        }
    }

    bool resolve_lua_module(const catalog::IReferences &view,
        std::string_view module,
        asset::AssetRef &output,
        std::string &path,
        diagnostics::Failure &failure) {
        if (module.empty() || module.size() > max_module_bytes || module.find('\0') != module.npos) {
            failure = {"invalid_lua_module", "Expected a non-empty FF24 require argument of at most 123 bytes"};
            return false;
        }
        auto requested = module_path(module);
        const auto key = name_rules::hash(requested);
        catalog::CatalogQuery query;
        query.type_ids.emplace_back(lua_type);
        query.name_key = catalog::NameKeyFilter{"native:24:asset", std::format("{:016x}", key), 63};
        query.limit = 2;
        query.references_only = true;
        catalog::CatalogPage page;
        if (!view.query(page, failure, query)) {
            return false;
        }
        if (page.entries.empty()) {
            failure = {"lua_module_missing", std::format("No indexed FF24 LuaFile for {} ({:016x})", requested, key)};
            return false;
        }
        if (page.entries.size() != 1 || page.next_cursor) {
            failure = {"lua_module_ambiguous",
                std::format("Multiple FF24 LuaFiles for {} ({:016x}). Select an asset ID.", requested, key)};
            return false;
        }
        output = std::move(page.entries.front().ref);
        path = std::move(requested);
        return true;
    }

    bool resolve_lui_image(
        const catalog::IReferences &view, std::uint64_t key, asset::AssetRef &output, diagnostics::Failure &failure) {
        // cod-3c material_bindings.cpp，029beea0 → 055c0f50。类型 21 的高位引用项不参与定义选择。
        catalog::CatalogQuery query;
        query.type_ids.emplace_back("native:24:00000015");
        query.native_key = std::format("0x{:016x}", key & name_rules::mask);
        query.limit = 2;
        query.references_only = true;
        catalog::CatalogPage page;
        if (!view.query(page, failure, query)) {
            return false;
        }
        if (page.entries.empty()) {
            failure = {"lui_image_missing", std::format("FF24 Image {} not found", *query.native_key)};
            return false;
        }
        if (page.entries.size() != 1 || page.next_cursor) {
            failure = {"lui_image_ambiguous", std::format("Multiple FF24 Image definitions for {}", *query.native_key)};
            return false;
        }
        output = std::move(page.entries.front().ref);
        return true;
    }

    bool read_lui_text(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &installation,
        const catalog::IReferences &view,
        const asset::AssetRef &root,
        const lui::WidgetTree &tree,
        lui::TextResources &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::set<std::uint64_t> unique_keys;
        std::set<std::uint64_t> fonts;
        for (const auto &node : tree.nodes) {
            if (!node.layout.visible || node.text.value.empty()) {
                continue;
            }
            if (node.text.key) {
                unique_keys.insert(*node.text.key);
            }
            if (node.text.font) {
                fonts.insert(*node.text.font);
            }
        }
        const std::vector<std::uint64_t> keys(unique_keys.begin(), unique_keys.end());
        if (keys.size() > 1024 || fonts.size() > 64) {
            failure = {"resource_limit", "Too many FF24 text references"};
            return false;
        }
        lui::TextResources result;
        roster_names::Cache tables;
        roster_names::Tables names;
        if (!roster_names::read(cache, installation, root, view, keys, names, failure, stop, tables)) {
            return false;
        }
        result.translations = std::move(names.entries);
        for (auto &source : names.sources) {
            result.leases.push_back(source.lease);
        }
        // Font 的 font_bytes 为原始字库。additional_bytes 不作为字库传给栅格化器。
        std::size_t remaining = 64 * 1024 * 1024;
        for (const auto key : fonts) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            catalog::CatalogQuery query;
            query.type_ids = {"native:24:000000aa"};
            query.source_directory = root.source_path.parent_path();
            query.native_key = std::format("0x{:016x}", key);
            query.references_only = true;
            query.limit = 2;
            catalog::CatalogPage page;
            if (!view.query(page, failure, query)) {
                return false;
            }
            if (page.entries.size() != 1 || page.next_cursor) {
                continue;
            }
            const auto &ref = page.entries.front().ref;
            compression::Oodle decoder;
            std::shared_ptr<const catalog_detail::LoadedSource> source;
            if (!compression::Oodle::open(decoder, failure, stop) ||
                !catalog_detail::load_records(cache, installation, ref, decoder, source, failure, stop, ref.ordinal)) {
                return false;
            }
            const auto &records = source->records;
            const auto &layout = records.configuration_record("Font").layout;
            std::size_t at;
            native::ByteSpan header, bytes;
            std::uint32_t length;
            std::optional<std::size_t> address;
            if (!source->header(ref, at, failure) || !records.bytes(at, layout.size, header, failure) ||
                !native::u32(header, layout.at("font_length"), length, failure)) {
                return false;
            }
            if (!length || length > remaining) {
                continue;
            }
            if (!records.resolve(at + layout.at("font_bytes"), length, address, failure)) {
                return false;
            }
            if (!address) {
                continue;
            }
            if (!records.bytes(*address, length, bytes, failure)) {
                return false;
            }
            result.fonts[key].assign(bytes.begin(), bytes.end());
            remaining -= length;
            result.leases.push_back(source->receipt.lease);
        }
        output = std::move(result);
        return true;
    }

    bool read_lua(const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        lui::Script &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (ref.type_id != lua_type) {
            failure = {"unsupported_asset", "Expected an FF24 LuaFile"};
            return false;
        }
        catalog_detail::Occurrence selected;
        if (!catalog_detail::occurrence(ref, selected, failure)) {
            return false;
        }
        compression::Oodle decoder;
        std::shared_ptr<const catalog_detail::LoadedSource> source;
        if (!compression::Oodle::open(decoder, failure, stop) ||
            !catalog_detail::load_records(cache, installation, ref, decoder, source, failure, stop, selected.ordinal)) {
            return false;
        }
        const auto &records = source->records;
        const auto &type = records.root_layout(selected.kind);
        if (type.size != 24 || !type.payload || type.payload->count_width != 4 || type.payload->stride != 1) {
            failure = {"unsupported_layout", "Unsupported FF24 LuaFile header"};
            return false;
        }
        std::size_t at;
        native::ByteSpan header;
        lui::Script script;
        if (!source->header(ref, at, failure) || !records.bytes(at, type.size, header, failure) ||
            !native::u32(header, type.payload->count_offset, script.stored_bytes, failure)) {
            return false;
        }
        if (!script.stored_bytes || script.stored_bytes > INT32_MAX) {
            failure = {"invalid_lua_length", "Invalid FF24 LuaFile stored length"};
            return false;
        }
        std::optional<std::size_t> data;
        if (!records.resolve(at + type.payload->slot, script.stored_bytes, data, failure)) {
            return false;
        }
        if (!data) {
            failure = {"missing_lua_payload", "FF24 LuaFile payload is absent"};
            return false;
        }
        // FF24 LuaFile 加载器检查 +0x0d 的压缩字节，+0x0c 不参与该判断。
        script.compressed = header[0x0d] == 1;
        if (!script.compressed && script.stored_bytes > max_chunk_bytes) {
            failure = {"resource_limit", "FF24 LuaFile exceeds the bytecode loader limit"};
            return false;
        }
        native::ByteSpan stored;
        if (!records.bytes(*data, script.stored_bytes, stored, failure)) {
            return false;
        }
        if (script.compressed) {
            if (!compression::decode_zlib_bounded(stored, max_chunk_bytes, script.bytecode, failure, stop)) {
                return false;
            }
        } else {
            script.bytecode.assign(stored.begin(), stored.end());
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        script.matches_module = [key = selected.key & name_rules::mask](std::string_view name) {
            return !name.empty() && name.size() <= max_module_bytes && name.find('\0') == name.npos &&
                name_rules::hash(module_path(name)) == key;
        };
        script.image_key = name_rules::hash;
        script.asset = ref;
        script.lease = source->receipt.lease;
        output = std::move(script);
        return true;
    }
}

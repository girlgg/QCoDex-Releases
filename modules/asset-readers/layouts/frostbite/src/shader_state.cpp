#include "content.hpp"

#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr std::size_t record_size = 168;
    }

    bool ContentRead::shader_resource(const asset::AssetRef &owner,
        std::string_view type,
        std::string_view name,
        const ShaderResource *&output,
        diagnostics::Failure &failure) {
        if (stop().stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        auto key = std::tuple{owner.source_path, owner.object_key, std::string(type), std::string(name)};
        auto found = shader_resources.find(key);
        if (found == shader_resources.end()) {
            ShaderResource source;
            if (!named_body(owner, {type}, name, source.body, failure) ||
                !crypto::sha256(std::as_bytes(std::span(source.body.bytes)), source.sha256, failure, stop())) {
                return false;
            }
            found = shader_resources.try_emplace(std::move(key), std::move(source)).first;
        }
        output = &found->second;
        return true;
    }

    bool ContentRead::index_shader_state(ShaderStateIndex &output, diagnostics::Failure &failure) const {
        Bytes meta;
        if (!decode_resmeta(output.file.location.metadata, meta, failure)) {
            return false;
        }
        const View bytes = output.file.bytes;
        if (meta.size() != 16 || bytes.size() < 32 || little<std::uint32_t>(meta, 12) ||
            little<std::uint64_t>(bytes, 4) != 32) {
            return unavailable_content(failure, "Frostbite ShaderState has an unverified source layout");
        }
        output.body_size = little<std::uint32_t>(meta, 0);
        const auto inline_offset = std::uint64_t{output.body_size} + little<std::uint32_t>(meta, 4);
        const auto inline_size = little<std::uint32_t>(meta, 8);
        output.records = little<std::uint32_t>(bytes, 0);
        if (inline_offset + inline_size != bytes.size() || inline_size < 4 ||
            std::uint64_t{output.records} * record_size + 32 > output.body_size) {
            return invalid_content(failure, "Frostbite ShaderState tables exceed their source ranges");
        }
        auto at = static_cast<std::size_t>(inline_offset) + 4;
        const auto entries = little<std::uint32_t>(bytes, at - 4);
        if (entries > (bytes.size() - at) / 12) {
            return invalid_content(failure, "Frostbite ShaderState inline entry is truncated");
        }
        output.entries.reserve(entries);
        for (std::uint32_t n = 0; n < entries; ++n) {
            if (stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!contains(bytes, at, 12)) {
                return invalid_content(failure, "Frostbite ShaderState inline entry is truncated");
            }
            const auto key = little<std::uint64_t>(bytes, at);
            const auto count = little<std::uint32_t>(bytes, at + 8);
            at += 12;
            const auto size = std::uint64_t{count} * 4;
            if (!contains(bytes, at, size)) {
                return invalid_content(failure, "Frostbite ShaderState inline indices are truncated");
            }
            const auto [entry, inserted] = output.entries.try_emplace(key, std::pair{at, count});
            if (!inserted) {
                entry->second.reset();
            }
            at += static_cast<std::size_t>(size);
        }
        return at == bytes.size() ||
            invalid_content(failure, "Frostbite ShaderState inline table leaves undeclared trailing bytes");
    }

    bool ContentRead::material_permutations(const asset::AssetRef &owner,
        std::uint64_t material_key,
        std::uint64_t technique,
        std::set<std::uint64_t> &permutations,
        asset::AssetRef &state_owner,
        diagnostics::Failure &failure,
        std::uint64_t required_collection) {
        if (stop().stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto explicit_state = owner.type_id == shader_state_type;
        const auto scope =
            std::tuple{owner.source_path, owner.object_key, explicit_state ? owner.asset_id : std::string{}};
        auto cached = shader_states.find(scope);
        if (cached == shader_states.end()) {
            ShaderStateIndex index;
            if (explicit_state) {
                if (!root(owner, index.file, failure)) {
                    return false;
                }
            } else {
                // 基础安装与更新包的原始 Data 下，game TOC 的路径前缀对应同名 ShaderState 库。
                const auto source_path = io::path_key(owner.source_path);
                const auto installation = io::path_key(installation_root());
                const auto in_installation = source_path.lexically_relative(installation);
                auto directory = source_path.parent_path();
                while (directory != directory.root_path() && directory.filename() != L"data") {
                    directory = directory.parent_path();
                }
                auto relative = source_path.lexically_relative(directory / L"win32");
                if (in_installation.empty() || *in_installation.begin() == L".." || directory.filename() != L"data" ||
                    relative.empty() || *relative.begin() != L"game" || relative.extension() != L".toc") {
                    return unavailable_content(
                        failure, "Frostbite material has no verified game TOC ShaderState route");
                }
                std::string uri;
                if (!io::encode_path(relative.replace_extension(), uri, failure)) {
                    return false;
                }
                std::ranges::replace(uri, '\\', '/');
                uri += "_win32_shaderstate_db";
                if (!named_body(owner, {shader_state_type}, uri, index.file, failure)) {
                    return false;
                }
            }
            if (!index_shader_state(index, failure)) {
                return false;
            }
            cached = shader_states.try_emplace(scope, std::move(index)).first;
        }
        const auto &state = cached->second;
        const auto found = state.entries.find(material_key);
        if (found == state.entries.end()) {
            return unavailable_content(failure, "Frostbite material key is absent from the original ShaderState");
        }
        if (!found->second) {
            return invalid_content(failure, "Frostbite ShaderState repeats a material key");
        }
        std::set<std::uint64_t> selected;
        const View bytes = state.file.bytes;
        const auto [offset, count] = *found->second;
        for (std::size_t n = 0; n < count; ++n) {
            if (stop().stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto index = little<std::uint32_t>(bytes, offset + n * 4);
            if (index >= state.records) {
                return invalid_content(failure, "Frostbite ShaderState refers to an absent technique record");
            }
            const auto record = bytes.subspan(32 + std::size_t{index} * record_size, record_size);
            if (little<std::uint64_t>(record, 0) != technique) {
                continue;
            }
            if (required_collection) {
                const auto collection_count = little<std::uint32_t>(record, 108);
                const auto collection_at = little<std::uint64_t>(record, 112);
                if (collection_count != 1 || !contains(bytes.first(state.body_size), collection_at, 8) ||
                    little<std::uint64_t>(bytes, collection_at) != required_collection) {
                    return unavailable_content(failure, "Frostbite material uses an unverified parameter collection");
                }
            }
            const auto terminals = little<std::uint32_t>(record, 96);
            const auto terminal_offset = little<std::uint64_t>(record, 100);
            if (!terminals || !contains(bytes.first(state.body_size), terminal_offset, std::uint64_t{terminals} * 8)) {
                return invalid_content(failure, "Frostbite ShaderState technique has an invalid terminal table");
            }
            for (std::size_t j = 0; j < terminals; ++j) {
                const auto value = little<std::uint64_t>(bytes, terminal_offset + j * 8);
                if (!value) {
                    return invalid_content(failure, "Frostbite ShaderState contains a null terminal program");
                }
                selected.insert(value);
            }
        }
        if (selected.empty()) {
            return unavailable_content(failure, "Frostbite material technique is absent from the original ShaderState");
        }
        permutations = std::move(selected);
        state_owner = state.file.ref;
        return true;
    }
}

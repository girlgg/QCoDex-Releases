#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/localization/message.hpp>
#include "content_cache.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/image/pixels.hpp>
#include <atomic>
#include <charconv>
#include <qcodex/serialization/cbor.hpp>
#include <tuple>

template<> struct glz::meta<qcodex::asset::ImageReadOptions> {
    using T = qcodex::asset::ImageReadOptions;
    static constexpr auto value = glz::object("mip",
        &T::mip,
        "rgba",
        &T::rgba,
        "slice",
        &T::slice,
        "layer",
        &T::layer,
        "middle_slice",
        &T::middle_slice,
        "triangle_filter",
        &T::triangle_filter,
        "native_mips",
        &T::native_mips,
        "prefer_independent_part",
        &T::prefer_independent_part,
        "tone_map",
        &T::tone_map,
        "metadata_only",
        &T::metadata_only,
        "max_edge",
        &T::max_edge,
        "native_max_edge",
        &T::native_max_edge);
};
template<> struct glz::meta<qcodex::asset::ModelReadOptions> {
    using T = qcodex::asset::ModelReadOptions;
    static constexpr auto value = glz::object("inspect_materials",
        &T::inspect_materials,
        "lod",
        &T::lod,
        "materials",
        &T::materials,
        "shaders",
        &T::shaders,
        "images",
        &T::images,
        "native_fields",
        &T::native_fields,
        "allow_unresolved_preview_materials",
        &T::allow_unresolved_preview_materials,
        "image_options",
        &T::image_options,
        "all_images",
        &T::all_images,
        "reference_material_request",
        &T::reference_material_request);
};
template<> struct glz::meta<qcodex::asset::SceneReadOptions> {
    using T = qcodex::asset::SceneReadOptions;
    static constexpr auto value = glz::object("inspect_materials",
        &T::inspect_materials,
        "coarse_static_lods",
        &T::coarse_static_lods,
        "base_material_texture_edge",
        &T::base_material_texture_edge,
        "materials",
        &T::materials,
        "shaders",
        &T::shaders,
        "images",
        &T::images,
        "image_options",
        &T::image_options,
        "all_images",
        &T::all_images);
};
template<> struct glz::meta<qcodex::asset::MaterialReadOptions> {
    using T = qcodex::asset::MaterialReadOptions;
    static constexpr auto value = glz::object("shaders",
        &T::shaders,
        "images",
        &T::images,
        "native_fields",
        &T::native_fields,
        "image_options",
        &T::image_options,
        "all_images",
        &T::all_images);
};
template<> struct glz::meta<qcodex::asset::AnimationReadOptions> {
    using T = qcodex::asset::AnimationReadOptions;
    static constexpr auto value = glz::object();
};

namespace qcodex::asset_readers::ff25::catalog_detail::storage {
    /// @brief 缓存准入仅读取已声明的 shader 流状态，未知二进制字段由 CBOR reader 跳过。
    struct ShaderState {
        std::string stream_state;
        std::optional<std::string> dxbc_sha256, stream_key;
        std::uint64_t bytecode_size = 0;
    };
    struct TechniqueState {
        std::vector<std::optional<ShaderState>> shaders;
    };
    struct TechsetState {
        std::vector<std::optional<TechniqueState>> techniques;
    };
    struct MaterialState {
        std::optional<TechsetState> techset_snapshot;
    };
}
namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace {
        bool retryable_shader(const storage::TechsetState &snapshot) {
            for (const auto &technique : snapshot.techniques) {
                if (!technique) {
                    continue;
                }
                for (const auto &shader : technique->shaders) {
                    if (!shader || shader->dxbc_sha256 || !shader->stream_key ||
                        (shader->stream_state != "missing" && shader->stream_state != "unresolved") ||
                        !shader->bytecode_size || shader->bytecode_size > 64 * 1024 * 1024) {
                        continue;
                    }
                    const auto &text = *shader->stream_key;
                    std::uint64_t key = 0;
                    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), key, 16);
                    if (parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && key) {
                        return true;
                    }
                }
            }
            return false;
        }
        bool retryable_image(const asset::ImageData &image, const asset::ImageReadOptions &options) {
            const auto desired = options.mip.value_or(
                qcodex::image::mip_for_edge(image.width, image.height, image.mip_count, options.native_max_edge));
            return (image.diagnostic && image.diagnostic->code != "not_requested") ||
                (image.selected_mip && *image.selected_mip > desired);
        }
        bool appearance(const asset::AppearanceData &value, bool images, const asset::ImageReadOptions &options) {
            for (const auto &material : value.materials) {
                if (material.payload.provider_id != "native" || material.payload.format != "ff25.material" ||
                    material.payload.version != 1) {
                    return false;
                }
                storage::MaterialState state;
                constexpr glz::opts options_cbor{.format = glz::CBOR, .error_on_unknown_keys = false};
                const auto error = glz::read<options_cbor>(state, material.payload.bytes);
                if (error || error.count != material.payload.bytes.size()) {
                    return false;
                }
                if (state.techset_snapshot && retryable_shader(*state.techset_snapshot)) {
                    return false;
                }
            }
            if (images) {
                for (const auto &image : value.images) {
                    if ((image.diagnostic && image.diagnostic->code != "not_requested") ||
                        retryable_image(image.description, options)) {
                        return false;
                    }
                }
            }
            return true;
        }
    } // namespace
    bool uncached_content(const ContentOptions &options) {
        if (const auto *model = std::get_if<asset::ModelReadOptions>(&options)) {
            return model->native_fields;
        }
        if (const auto *material = std::get_if<asset::MaterialReadOptions>(&options)) {
            return material->native_fields;
        }
        return false;
    }
    bool cacheable_content(const asset::SourceRecord &value, const ContentOptions &) {
        // 大型字典的所有权留在预览快照，原有记录缓存只结算有界字节。
        return !value.data && !value.data_failure;
    }
    bool cacheable_content(const asset::SourceImage &v, const ContentOptions &o) {
        const auto *options = std::get_if<asset::ImageReadOptions>(&o);
        return options && !retryable_image(v.image, *options);
    }
    bool cacheable_content(const asset::SourceModel &v, const ContentOptions &o) {
        const auto *options = std::get_if<asset::ModelReadOptions>(&o);
        return options && (!v.appearance || appearance(*v.appearance, options->images, options->image_options));
    }
    bool cacheable_content(const asset::SourceScene &v, const ContentOptions &o) {
        const auto *options = std::get_if<asset::SceneReadOptions>(&o);
        return options && (!v.appearance || appearance(*v.appearance, options->images, options->image_options));
    }
    bool cacheable_content(const asset::SourceMaterial &v, const ContentOptions &o) {
        const auto *options = std::get_if<asset::MaterialReadOptions>(&o);
        return options && appearance(v.appearance, options->images, options->image_options);
    }
    bool cacheable_content(const asset::SourceAnimation &, const ContentOptions &) {
        return true;
    }
    bool cacheable_content(const asset::SourceAudio &v, const ContentOptions &) {
        return !std::holds_alternative<asset::AudioUnavailable>(v.data);
    }
    ContentCache::ContentCache(std::shared_ptr<cache::ICache> memory) : memory(std::move(memory)) {
        if (!this->memory) {
            diagnostics::fatal(localization::render(
                localization::message("message.content-cache.decoded_content_requires_shared_cache_memory")));
        }
        static std::atomic<std::uint64_t> next = 0;
        cache_namespace = "ff25.preview-media/2/" + std::to_string(next.fetch_add(1)) + "/";
    }
    bool ContentCache::cache_key(std::string_view kind,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const ContentOptions &options,
        const names::Identity &names,
        std::string_view observation,
        std::string &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::vector<std::tuple<source::FormatIdentity, std::string, std::string>> ancestors;
        for (const auto &source : installation.ancestor_sources) {
            std::string read_1;
            if (!io::encode_path(source.asset_root, read_1, operation_failure)) {
                return false;
            }
            ancestors.emplace_back(source.identity, source.adapter_revision, std::move(read_1));
        }
        std::string read_2;
        if (!io::encode_path(ref.source_path, read_2, operation_failure)) {
            return false;
        }
        std::string read_3;
        if (!io::encode_path(installation.input, read_3, operation_failure)) {
            return false;
        }
        std::string read_4;
        if (!io::encode_path(installation.dependency_root, read_4, operation_failure)) {
            return false;
        }
        std::string read_5;
        if (!io::encode_path(installation.asset_root, read_5, operation_failure)) {
            return false;
        }
        io::FieldWriter context_key;
        if (!append_reader_context(context_key, installation, operation_failure)) {
            return false;
        }
        // 此键仅供当前缓存命名空间使用；CBOR 直接保留整数宽度和私有 payload 字节。
        const auto request = std::tuple{kind,
            context_key.token(),
            ref.identity,
            ref.adapter_revision,
            ref.reader_revision,
            ref.catalog_id,
            ref.source_id,
            ref.asset_id,
            ref.source_generation,
            ref.ordinal,
            std::move(read_2),
            ref.source_revision,
            ref.type_id,
            ref.source_observation,
            observation,
            ref.native_key,
            ref.object_key,
            ref.payload,
            std::tuple{installation.identity,
                installation.adapter_revision,
                std::move(read_3),
                std::move(read_4),
                std::move(read_5)},
            std::move(ancestors),
            std::tuple{names.source.repository, names.source.branch, names.generation},
            options};
        std::string text;
        if (const auto error = glz::write_cbor(request, text)) {
            operation_failure = {"invalid_content", glz::format_error(error, text)};
            return false;
        }
        std::string read_6;
        if (!crypto::sha256(std::as_bytes(std::span(text)), read_6, operation_failure)) {
            return false;
        }
        operation_output = std::move(cache_namespace + std::move(read_6));
        return true;
    }
} // namespace qcodex::asset_readers::ff25::catalog_detail

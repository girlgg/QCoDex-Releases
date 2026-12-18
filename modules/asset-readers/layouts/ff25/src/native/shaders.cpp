#include <qcodex/localization/message.hpp>
// Exact descriptor input rules from preview/appearance/shader_input.rs.
#include "shaders.hpp"
#include <qcodex/asset_readers/iw_fastfile/lighting_signature.hpp>
#include "model_record.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;
        constexpr std::size_t limit = 64 * 1024 * 1024;

        bool dxbc(ByteSpan bytes,
            const char *code,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            bool condition_read_4 = static_cast<bool>(bytes.size() < 32);
            if (!condition_read_4) {
                bool condition_read_3 = static_cast<bool>(bytes.size() > limit);
                if (!condition_read_3) {
                    bool condition_read_2 = static_cast<bool>(!std::equal(bytes.begin(), bytes.begin() + 4, "DXBC"));
                    if (!condition_read_2) {
                        std::uint32_t read_1;
                        if (!u32(bytes, 24, read_1, operation_failure)) {
                            return false;
                        }
                        condition_read_2 = static_cast<bool>(read_1 != bytes.size());
                    }
                    condition_read_3 = static_cast<bool>(condition_read_2);
                }
                condition_read_4 = static_cast<bool>(condition_read_3);
            }
            if (condition_read_4) {
                operation_failure = diagnostics::Failure{
                    code, qcodex::localization::message("message.shaders.invalid_dxbc_header_or_container_length")};
                return false;
            }

            std::uint32_t read_5;
            if (!u32(bytes, 28, read_5, operation_failure)) {
                return false;
            }
            const auto count = std::size_t(read_5);
            if (!count || count > 128 || 32 + count * 4 > bytes.size()) {
                operation_failure = diagnostics::Failure{
                    code, qcodex::localization::message("message.shaders.invalid_dxbc_chunk_directory")};
                return false;
            }
            std::vector<std::pair<std::size_t, std::size_t>> ranges;
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint32_t read_6;
                if (!u32(bytes, 32 + n * 4, read_6, operation_failure)) {
                    return false;
                }
                const auto at = std::size_t(read_6);
                if (at < 32 + count * 4 || at > bytes.size() || 8 > bytes.size() - at) {
                    operation_failure = diagnostics::Failure{
                        code, qcodex::localization::message("message.shaders.dxbc_chunk_header_is_out_of_bounds")};
                    return false;
                }
                std::uint32_t read_7;
                if (!u32(bytes, at + 4, read_7, operation_failure)) {
                    return false;
                }
                const auto size = std::size_t(read_7);
                if (size > bytes.size() - at - 8) {
                    operation_failure = diagnostics::Failure{
                        code, qcodex::localization::message("message.shaders.dxbc_chunk_body_is_out_of_bounds")};
                    return false;
                }
                for (std::size_t i = 0; i < 4; ++i) {
                    if (bytes[at + i] > 127) {
                        operation_failure = diagnostics::Failure{
                            code, qcodex::localization::message("message.shaders.dxbc_chunk_tag_is_not_ascii")};
                        return false;
                    }
                }
                ranges.emplace_back(at, at + 8 + size);
            }
            std::ranges::sort(ranges);
            for (std::size_t n = 1; n < ranges.size(); ++n) {
                if (ranges[n - 1].second > ranges[n].first) {
                    operation_failure = diagnostics::Failure{
                        code, qcodex::localization::message("message.shaders.dxbc_chunks_overlap")};
                    return false;
                }
            }
            std::string read_8;
            if (!crypto::sha256(std::as_bytes(bytes), read_8, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_8);
            return true;
        }
        bool container(ByteSpan bytes,
            std::uint32_t size,
            const TechsetLayouts &layouts,
            const char *code,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            const auto needed = std::size_t(size) + layouts.shader_wrapper.size;
            bool condition_read_2 = static_cast<bool>(bytes.size() < needed);
            if (!condition_read_2) {
                std::uint64_t read_1;
                if (!u64(bytes, layouts.shader_wrapper.at("bytecode_size"), read_1, operation_failure)) {
                    return false;
                }
                condition_read_2 = static_cast<bool>(read_1 != size);
            }
            if (condition_read_2) {
                operation_failure = diagnostics::Failure{code,
                    qcodex::localization::message("message.shaders.shader_wrapper_length_differs_from_its_descriptor")};
                return false;
            }

            const auto code_bytes = bytes.subspan(layouts.shader_wrapper.size, size);
            bool condition_read_4 = static_cast<bool>(code_bytes.size() < 28);
            if (!condition_read_4) {
                std::uint32_t read_3;
                if (!u32(code_bytes, 24, read_3, operation_failure)) {
                    return false;
                }
                condition_read_4 = static_cast<bool>(read_3 != size);
            }
            if (condition_read_4) {
                operation_failure = diagnostics::Failure{
                    code, qcodex::localization::message("message.shaders.dxbc_own_length_differs_from_its_descriptor")};
                return false;
            }

            std::string read_5;
            if (!dxbc(code_bytes, code, read_5, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_5);
            return true;
        }
        template<class F>
        bool variants(std::uint32_t size,
            const TechsetLayouts &layouts,
            F &&get,
            ShaderProgram &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (size > limit || size < 28) {
                operation_failure = diagnostics::Failure{"shader_stream_invalid",
                    qcodex::localization::message("message.shaders.invalid_shader_bytecode_length")};
                return false;
            }
            const auto exact = std::size_t(size) + layouts.shader_wrapper.size;
            const auto aligned = layouts.shader_alignment;
            const auto padded = (exact + aligned - 1) & ~(aligned - 1);
            StreamData data_value;
            diagnostics::Failure data_failure;
            bool data = get(padded, data_value, data_failure);
            if (!data && data_failure.code == "invalid_stream" && padded != exact) {
                StreamData retried_value;
                if (diagnostics::Failure retried_failure; !get(exact, retried_value, retried_failure)) {
                    if (retried_failure.code == "missing_stream") {
                        operation_failure = data_failure;
                        return false;
                    }
                    operation_failure = retried_failure;
                    return false;
                }
                data_value = std::move(retried_value);
                data = true;
            }
            if (!data) {
                operation_failure = data_failure;
                return false;
            }
            auto value = std::move(data_value);
            std::string sha;
            if (!container(value.bytes, size, layouts, "shader_stream_invalid", sha, operation_failure, stop)) {
                return false;
            }
            operation_output = ShaderProgram{std::move(value.bytes), {}, std::move(value.source), std::move(sha)};
            return true;
        }
    } // namespace
    bool original_dxbc_sha256(fastfile::ByteSpan bytes,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::string read_1;
        if (!dxbc(bytes, "invalid_content", read_1, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    namespace {
        bool checked_techset_layout(const ModelLayouts &source,
            std::uint32_t changelist,
            const TechsetLayouts *&output,
            diagnostics::Failure &failure) {
            if (!source.techset_failure.code.empty()) {
                failure = source.techset_failure;
                return false;
            }
            output = &source.techset_for(changelist);
            return true;
        }

        bool shader_layouts(const fastfile::PackageGraph &graph,
            std::span<const fastfile::zone::View> sources,
            const TechsetLayouts *&output,
            diagnostics::Failure &failure) {
            return sources.empty() ? checked_techset_layout(graph.model_layouts(), 0, output, failure)
                                   : techset_layouts(graph, sources.front(), output, failure);
        }
    }

    bool techset_layouts(const fastfile::PackageGraph &graph,
        fastfile::zone::View view,
        const TechsetLayouts *&output,
        diagnostics::Failure &failure) {
        const fastfile::LoadedZone *owner;
        if (!graph.origin(view, owner, failure)) {
            return false;
        }
        const auto &wire = owner->session->wire_body();
        return checked_techset_layout(*wire.model_layouts, wire.source_changelist, output, failure);
    }

    bool technique_set_layout(const TechsetLayouts &layouts,
        fastfile::ByteSpan header,
        TechniqueSetLayout &output,
        diagnostics::Failure &failure) {
        const auto *layout = layouts.root_for_size(header.size());
        if (!layout) {
            failure = {"unsupported_layout", "techset: unverified header extent " + std::to_string(header.size())};
            return false;
        }
        const auto &masks = layout->fields.find("masks")->second;
        TechniqueSetLayout result;
        result.references_offset = layout->at("techniques");
        for (std::size_t offset = 0; offset < masks.width; offset += sizeof(std::uint64_t)) {
            std::uint64_t mask;
            if (!fastfile::u64(header, masks.offset + offset, mask, failure)) {
                return false;
            }
            result.masks.push_back(mask);
            result.technique_count += std::popcount(mask);
        }
        output = std::move(result);
        return true;
    }

    bool shader_descriptor(const TechsetLayouts &layouts,
        fastfile::ByteSpan bytes,
        ShaderDescriptor &output,
        diagnostics::Failure &failure) {
        const auto *layout = layouts.shader_for_size(bytes.size());
        if (!layout) {
            failure = {"shader_stream_invalid",
                localization::message("message.shaders.shader_descriptor_header_length_differs")};
            return false;
        }
        ShaderDescriptor result;
        if (!fastfile::u64(bytes, layout->at("registered_shader_key"), result.key, failure) ||
            !fastfile::u64(bytes, layout->at("storage"), result.storage, failure) ||
            !fastfile::u32(bytes, layout->at("bytecode_bytes"), result.bytecode_bytes, failure)) {
            return false;
        }
        result.resident_slot = layout->at("resident_slot");
        result.resident = ((result.storage >> 32) & layouts.resident_mask) != 0;
        output = result;
        return true;
    }

    bool ShaderReader::program(const fastfile::PackageGraph &graph,
        fastfile::ByteSpan header,
        std::span<const fastfile::zone::View> sources,
        ShaderProgram &operation_output,
        diagnostics::Failure &operation_failure) {
        using namespace fastfile;
        if ((this->stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const TechsetLayouts *layouts;
        ShaderDescriptor descriptor;
        if (!shader_layouts(graph, sources, layouts, operation_failure) ||
            !shader_descriptor(*layouts, header, descriptor, operation_failure)) {
            return false;
        }
        const auto storage = descriptor.storage;
        const auto size = descriptor.bytecode_bytes;
        if (descriptor.resident) {
            const auto span = std::size_t(storage & 0xffffffff);
            const auto alignment = layouts->shader_alignment;
            const auto padded = (std::size_t(size) + layouts->shader_wrapper.size + alignment - 1) & ~(alignment - 1);
            if (size > limit || span > limit) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.shaders.resident_shader_exceeds_its_original_input_limit")};
                return false;
            }
            if (size < 28 || span != padded) {
                operation_failure = diagnostics::Failure{"shader_resident_invalid",
                    qcodex::localization::message(
                        "message.shaders.resident_shader_reference_or_padded_span_is_invalid")};
                return false;
            }
            std::optional<Bytes> found;
            for (const auto source : sources) {
                if ((this->stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const TechsetLayouts *source_layout;
                ShaderDescriptor other;
                if (!techset_layouts(graph, source, source_layout, operation_failure) ||
                    !shader_descriptor(*source_layout, header, other, operation_failure)) {
                    return false;
                }
                if (!other.resident || other.storage != storage || other.bytecode_bytes != size ||
                    source_layout->shader_wrapper.size != layouts->shader_wrapper.size ||
                    source_layout->shader_wrapper.at("bytecode_size") != layouts->shader_wrapper.at("bytecode_size")) {
                    operation_failure = {
                        "ambiguous_reference", "Shader descriptors disagree under their source layouts"};
                    return false;
                }
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
                if (!graph.resolve(source, other.resident_slot, target, operation_failure)) {
                    return false;
                }
                if (!target) {
                    operation_failure = diagnostics::Failure{"input_missing",
                        qcodex::localization::message("message.shaders.resident_shader_source_binding_is_absent")};
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                if (!graph.subview(*target, 0, span, read_1, operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
                if (!graph.bytes(std::move(read_1), bytes, operation_failure)) {
                    return false;
                }
                Bytes copied(bytes.begin(), bytes.end());
                if (found && *found != copied) {
                    operation_failure = diagnostics::Failure{"ambiguous_reference",
                        qcodex::localization::message(
                            "message.shaders.identical_shader_descriptors_have_conflicting_resident_contents")};
                    return false;
                }
                found = std::move(copied);
            }
            if (!found) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.shaders.resident_shader_source_view_is_absent")};
                return false;
            }
            std::string sha;
            if (!container(*found, size, *layouts, "shader_resident_invalid", sha, operation_failure, this->stop)) {
                return false;
            }
            operation_output = ShaderProgram{std::move(*found), "resident", "resident", sha};
            return true;
        }
        if (!storage || !size) {
            operation_failure = diagnostics::Failure{"shader_stream_unresolved",
                qcodex::localization::message(
                    "message.shaders.shader_descriptor_has_no_external_key_or_bytecode_length")};
            return false;
        }
        if (!streams) {
            qcodex::asset_readers::ff25::native::Streams value;
            if (!native::Streams::open(installation, value, operation_failure, this->stop)) {
                return false;
            }
            streams.emplace(std::move(value));
        }
        const char *state = "local";
        ShaderProgram loaded_value;
        diagnostics::Failure loaded_failure;
        bool loaded = variants(size,
            *layouts,
            [&](std::size_t expected, StreamData &operation_output, diagnostics::Failure &operation_failure) -> bool {
            qcodex::asset_readers::ff25::native::StreamData validation_value;
            if (!streams->read(storage, expected, validation_value, operation_failure, this->stop)) {
                return false;
            }
            operation_output = std::move(validation_value);
            return true;
        },
            loaded_value,
            loaded_failure,
            this->stop);
        if (!loaded) {
            if (loaded_failure.code != "missing_stream") {
                operation_failure = loaded_failure;
                return false;
            }
            state = "cached";
            loaded = variants(size,
                *layouts,
                [&](std::size_t expected,
                    StreamData &operation_output,
                    diagnostics::Failure &operation_failure) -> bool {
                qcodex::asset_readers::ff25::native::CdnData cached_input_value;
                if (!cdn.read_cached_shader(
                        root, *streams, storage, expected, cached_input_value, operation_failure, this->stop)) {
                    return false;
                }
                auto cached = std::move(cached_input_value);
                files.insert(files.end(), cached.leases.begin(), cached.leases.end());
                operation_output = std::move(cached.data);
                return true;
            },
                loaded_value,
                loaded_failure,
                this->stop);
        }
        if (!loaded) {
            operation_failure = loaded_failure;
            return false;
        }
        auto result = std::move(loaded_value);
        result.state = state;
        operation_output = std::move(result);
        return true;
    }
    bool ShaderReader::read(const fastfile::PackageGraph &graph,
        fastfile::ByteSpan header,
        std::span<const fastfile::zone::View> sources,
        ShaderFetch &operation_output,
        diagnostics::Failure &operation_failure) {
        const TechsetLayouts *layouts;
        ShaderDescriptor descriptor;
        if (!shader_layouts(graph, sources, layouts, operation_failure) ||
            !shader_descriptor(*layouts, header, descriptor, operation_failure)) {
            return false;
        }
        if (descriptor.resident) {
            std::uint64_t token;
            if (!fastfile::u64(header, descriptor.resident_slot, token, operation_failure)) {
                return false;
            }
            if (!token) {
                operation_failure = {"shader_resident_invalid",
                    localization::message("message.shaders.resident_shader_raw_reference_is_absent")};
                return false;
            }
        }
        ShaderProgram value;
        if (!program(graph, header, sources, value, operation_failure)) {
            return false;
        }
        const auto dxbc_bytes = ByteSpan(value.bytes).subspan(layouts->shader_wrapper.size, descriptor.bytecode_bytes);
        std::uint8_t components = 0;
        auto signature = iw_fastfile::lighting_signature(dxbc_bytes, &components);
        operation_output =
            ShaderFetch{std::move(value.state), std::move(value.sha256), {}, std::move(signature), components};
        return true;
    }
    std::shared_ptr<const asset::ISourceLease> ShaderReader::input_lease() {
        auto retained = files;
        if (streams) {
            const auto local = streams->leases();
            retained.insert(retained.end(), local.begin(), local.end());
        }
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> distinct;
        for (const auto &file : retained) {
            if (std::ranges::find(distinct, file) == distinct.end()) {
                distinct.push_back(file);
            }
        }
        const auto *current_streams = streams ? &*streams : nullptr;
        if (lease_snapshot && lease_streams == current_streams && lease_files == distinct) {
            return lease_snapshot;
        }

        auto parent = streams ? streams->bind_lease(nullptr) : nullptr;
        auto snapshot = fastfile::source_lease(distinct, std::move(parent));
        lease_files = std::move(distinct);
        lease_streams = current_streams;
        lease_snapshot = std::move(snapshot);
        return lease_snapshot;
    }
    bool ShaderReader::fetch(const fastfile::PackageGraph &graph,
        fastfile::ByteSpan header,
        std::span<const fastfile::zone::View> sources,
        ShaderFetch &operation_output,
        diagnostics::Failure &operation_failure) {
        using namespace fastfile;
        if ((this->stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const TechsetLayouts *layouts;
        ShaderDescriptor descriptor;
        if (!shader_layouts(graph, sources, layouts, operation_failure) ||
            !shader_descriptor(*layouts, header, descriptor, operation_failure)) {
            return false;
        }
        const auto resident = descriptor.resident;
        const auto key = std::tuple{layouts, descriptor.storage, descriptor.bytecode_bytes};
        if (!resident) {
            const auto found = cache.find(key);
            if (found != cache.end()) {
                operation_output = found->second;
                return true;
            }
        }
        ShaderFetch result;
        qcodex::asset_readers::ff25::native::ShaderFetch loaded_value;
        diagnostics::Failure loaded_failure;
        const bool loaded = read(graph, header, sources, loaded_value, loaded_failure);
        if (loaded) {
            result = std::move(loaded_value);
        } else {
            const auto &error = loaded_failure;
            if (error.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            result = {error.code == "missing_stream" ? "missing" : "unresolved",
                {},
                asset::DataDiagnostic{error.code, error.message}};
        }
        if ((this->stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!resident && result.sha256 && cache.size() < 4096) {
            cache.emplace(key, result);
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native

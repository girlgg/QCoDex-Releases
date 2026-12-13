#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include "patch.hpp"
#include <qcodex/asset_readers/iw_fastfile/delta.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#define XXH_INLINE_ALL
#include <xxhash.h>
#include <algorithm>
#include <format>
#include <limits>

namespace qcodex::asset_readers::ff25::native::fastfile {
    namespace {
        constexpr auto max_target = std::numeric_limits<std::size_t>::max() / 2;
        constexpr std::size_t map_source_offset = 0x6138;
        diagnostics::Failure fail(std::string_view code, std::size_t offset, localization::Text text) {
            return {std::string(code),
                qcodex::localization::message("message.patch.rva_0x_offset_0x",
                    {text, code == "invalid_patch" ? "ACB5270" : "23220C0", std::format("{:x}", offset)})};
        }
        class Cursor {
        public:
            Cursor(ByteSpan bytes, std::size_t origin = 0, std::string_view code = "invalid_patch")
                : bytes(bytes), origin(origin), code(code) {}
            std::size_t offset() const {
                return this->origin + this->at;
            }
            bool take(std::size_t size, ByteSpan &operation_output, diagnostics::Failure &operation_failure) {
                if (size > this->bytes.size() - this->at) {
                    operation_failure = fail(
                        this->code, offset(), qcodex::localization::message("message.delta.truncated_input_stream"));
                    return false;
                }
                auto out = this->bytes.subspan(this->at, size);
                this->at += size;
                operation_output = std::move(out);
                return true;
            }

        private:
            ByteSpan bytes;
            std::size_t origin = 0, at = 0;
            std::string_view code;
        };
        template<class F>
        bool chunks(ByteSpan input, std::stop_token cancel, F f, diagnostics::Failure &operation_failure) {
            while (!input.empty()) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto n = (std::min)(input.size(), std::size_t{65536});
                f(input.first(n));
                input = input.subspan(n);
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        }
        bool copy(Bytes &into,
            std::size_t at,
            ByteSpan input,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            return chunks(input, cancel, [&](ByteSpan block) {
                std::copy(block.begin(), block.end(), into.begin() + at);
                at += block.size();
            }, operation_failure);
        }
        bool xxh3(ByteSpan bytes,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            XXH3_state_t state{};
            XXH3_64bits_reset(&state);
            if (!chunks(bytes, cancel, [&](ByteSpan block) {
                XXH3_64bits_update(&state, block.data(), block.size());
            }, operation_failure)) {
                return false;
            }

            operation_output = XXH3_64bits_digest(&state);
            return true;
        }
        bool verify_blob(ByteSpan blob,
            std::uint64_t expected,
            std::size_t offset,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::uint64_t actual;
            if (!xxh3(blob, actual, operation_failure, cancel)) {
                return false;
            }
            if (actual != expected) {
                operation_failure = fail("invalid_fastfile",
                    offset,
                    qcodex::localization::message("message.patch.metadata_blob_xxh3_differs",
                        {std::format("{:016x}", actual), std::format("{:016x}", expected)}));
                return false;
            }
            return true;
        }
        bool blob(ByteSpan bytes,
            const MetadataHeader &header,
            std::uint64_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            if (header.cursor > bytes.size() || size != bytes.size() - header.cursor) {
                operation_failure = fail("invalid_fastfile",
                    header.cursor,
                    qcodex::localization::message("message.patch.metadata_blob_length_does_not_consume_its_input"));
                return false;
            }
            operation_output = bytes.subspan(header.cursor);
            return true;
        }
        bool body_size(ByteSpan header, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (header.size() != 224 || !std::equal(header.begin(), header.begin() + 8, "IWffa100")) {
                operation_failure = fail("invalid_fastfile",
                    0,
                    qcodex::localization::message("message.patch.effective_fastfile_header_is_invalid"));
                return false;
            }
            std::uint64_t count;
            if (!u64(header, 0x38, count, operation_failure)) {
                return false;
            }
            if (!count) {
                operation_failure = fail(
                    "invalid_fastfile", 0x38, qcodex::localization::message("message.patch.fastfile_body_is_empty"));
                return false;
            }
            if (count > max_target) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message(
                        "message.patch.fastfile_body_exceeds_the_original_2_gib_host_policy")};
                return false;
            }
            operation_output = static_cast<std::size_t>(count);
            return true;
        }
        std::uint64_t metadata_word(ByteSpan bytes) {
            std::uint64_t value = 0;
            for (std::size_t n = 0; n < bytes.size(); ++n) {
                value |= std::uint64_t(bytes[n]) << (n * 8);
            }
            return value;
        }
        std::string hex(ByteSpan input) {
            constexpr char digits[] = "0123456789abcdef";
            std::string out;
            for (auto b : input) {
                out += digits[b >> 4];
                out += digits[b & 15];
            }
            return out;
        }
    } // namespace
    std::uint64_t MetadataHeader::blob_size() const {
        return metadata_word(std::span(fields).subspan<0x40f8, 8>());
    }
    std::uint64_t MetadataHeader::blob_hash() const {
        return metadata_word(std::span(fields).subspan<0x4100, 8>());
    }
    std::uint64_t MetadataHeader::delta_size() const {
        return metadata_word(std::span(fields).subspan<0x4108, 8>());
    }
    std::uint32_t MetadataHeader::source_changelist() const {
        return changelist_declared ? static_cast<std::uint32_t>(metadata_word(std::span(fields).subspan<0x14, 4>())) : 0;
    }
    std::uint32_t MetadataHeader::map_source_mask() const {
        return static_cast<std::uint32_t>(metadata_word(std::span(fields).subspan<map_source_offset, 4>()));
    }
    bool metadata_header(ByteSpan bytes,
        std::string_view name,
        MetadataHeader &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        Cursor cursor(bytes, 0, "invalid_fastfile");
        ByteSpan transport;
        if (!cursor.take(8, transport, operation_failure)) {
            return false;
        }
        std::uint32_t magic;
        if (!u32(transport, 0, magic, operation_failure)) {
            return false;
        }
        std::uint32_t count;
        if (!u32(transport, 4, count, operation_failure)) {
            return false;
        }
        if (magic != 0x41464154 && magic != 0x46464154) {
            operation_failure = fail("invalid_fastfile",
                0,
                qcodex::localization::message("message.patch.metadata_magic_is_neither_tafa_nor_taff"));
            return false;
        }
        const bool authenticated = magic == 0x41464154;
        MetadataHeader result;
        std::fill(result.fields.begin() + 0x18, result.fields.begin() + 0x20, 0xff);
        for (std::uint32_t n = 0; n < count; ++n) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            ByteSpan entry;
            if (!cursor.take(8, entry, operation_failure)) {
                return false;
            }
            std::uint32_t tag;
            if (!u32(entry, 0, tag, operation_failure)) {
                return false;
            }
            std::uint32_t length;
            if (!u32(entry, 4, length, operation_failure)) {
                return false;
            }
            ByteSpan payload;
            if (!cursor.take(length, payload, operation_failure)) {
                return false;
            }
            std::optional<std::pair<std::size_t, std::size_t>> field;
            switch (tag) {
            case 0xfd3d473d:
                result.changelist_declared = payload.size() >= 0x18;
                field = {{0, 0x18}};
                break;
            case 0x671833c0:
                field = {{0x18, 4}};
                break;
            case 0x6a1a96e4:
                field = {{0x1c, 4}};
                break;
            case 0x92c016b3:
                field = {{0x20, 0x4028}};
                break;
            case 0xb1eb41e6:
                field = {{0x4048, 8}};
                break;
            case 0x803010a3:
                field = {{0x4050, 0x10}};
                break;
            case 0x2de89214:
                field = {{0x4060, 0x88}};
                break;
            case 0x4eeb924f:
                field = {{0x40e8, 0xc}};
                break;
            case 0x7337dacf:
                result.blob_declared = true;
                field = {{0x40f8, 0x30}};
                break;
            case 0x631095b6:
                field = {{0x4128, 0x2008}};
                break;
            case 0x92382a93:
                field = {{0x6130, 8}};
                break;
            case 0xd4cb9f1b:
                field = {{map_source_offset, 4}};
                break;
            case 0xab2c5c98:
                field = {{0x6140, 8}};
                break;
            case 0xa10afd4b:
                field = {{0x6148, 8}};
                break;
            default:
                break;
            }
            if (field) {
                std::copy_n(
                    payload.begin(), (std::min)(payload.size(), field->second), result.fields.begin() + field->first);
            }
        }
        if (authenticated) {
            crypto::Sha256 digest;
            if (!crypto::Sha256::open(digest, operation_failure)) {
                return false;
            }
            const auto length = name.find_first_of(std::string_view("\0.", 2));
            const auto prefix = name.substr(0, length);
            if (!digest.append(std::as_bytes(std::span(prefix.data(), prefix.size())), operation_failure, cancel)) {
                return false;
            }

            if (!digest.append(std::as_bytes(bytes.first(cursor.offset())), operation_failure, cancel)) {
                return false;
            }

            const auto footer_at = cursor.offset();
            ByteSpan footer;
            if (!cursor.take(0x124, footer, operation_failure)) {
                return false;
            }
            std::uint32_t footer_magic;
            if (!u32(footer, 0, footer_magic, operation_failure)) {
                return false;
            }
            if (footer_magic != 0x41464154) {
                operation_failure = fail("invalid_fastfile",
                    footer_at,
                    qcodex::localization::message("message.patch.metadata_footer_magic_is_not_tafa"));
                return false;
            }
            std::string digest_hex;
            if (!digest.finish(digest_hex, operation_failure, cancel)) {
                return false;
            }
            result.digest_matches = digest_hex == hex(footer.subspan(4, 32));
        }
        result.cursor = cursor.offset();
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool decode_delta(ByteSpan source,
        ByteSpan delta,
        std::size_t target_size,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        std::vector<std::uint8_t> result_value;
        if (diagnostics::Failure result_failure;
            !iw_fastfile::decode_delta(source, delta, target_size, result_value, result_failure, cancel)) {
            auto error = result_failure;
            if (error.kind != diagnostics::FailureKind::cancelled) {
                error.message = localization::message("message.patch.iw_ff25_delta_rva_0xacb5270", {error.message});
            }
            operation_failure = diagnostics::Failure(error);
            return false;
        }
        operation_output = std::move(result_value);
        return true;
    }
    bool complete_body(const BodySource &source,
        const BlockDecoder &decode,
        NativePayload &payload,
        diagnostics::Failure &failure,
        std::stop_token cancel,
        std::uint64_t prefix_length) {
        QCODEX_MEASURE_SCOPE(Ff25::CompleteBody);
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::size_t target_size;
        if (!body_size(payload.header, target_size, failure) || !payload.charge(source.size, failure)) {
            return false;
        }
        DecodedBlocks base;
        if (!decode_blocks(source.base,
                source.first,
                source.size,
                decode,
                base,
                failure,
                cancel,
                source.delta_size ? 0 : prefix_length)) {
            return false;
        }
        payload.body = std::move(base.bytes);
        if (source.delta_size) {
            if (!source.delta) {
                failure = {"invalid_patch", "BODY delta has no physical source"};
                return false;
            }
            if (!payload.charge(source.delta_size, failure)) {
                return false;
            }
            DecodedBlocks delta;
            if (!decode_blocks(*source.delta, source.delta_first, source.delta_size, decode, delta, failure, cancel)) {
                return false;
            }
            if (delta.end != source.delta->length) {
                failure = {"invalid_fastfile",
                    localization::message("message.transport.fastfile_patch_block_stream_has_trailing_data")};
                return false;
            }
            if (!payload.charge(target_size, failure)) {
                return false;
            }
            Bytes target;
            if (!decode_delta(payload.body, delta.bytes, target_size, target, failure, cancel)) {
                return false;
            }
            payload.body = std::move(target);
        } else if (target_size != payload.body.size()) {
            failure =
                fail("invalid_patch", 0, localization::message("message.patch.empty_delta_must_retain_body_length"));
            return false;
        }
        if (!payload.charge(base.prefix_origins.capacity() * sizeof(iw_fastfile::Blocks::BlockOrigin), failure)) {
            return false;
        }
        payload.body_prefix_blocks = std::move(base.prefix_origins);
        payload.directory_only = false;
        payload.settle();
        return true;
    }
    bool apply_metadata_patch(NativePayload payload,
        std::string_view name,
        NativePayload &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!payload.verify(operation_failure)) {
            return false;
        }

        std::size_t base_size;
        if (!body_size(payload.header, base_size, operation_failure)) {
            return false;
        }
        MetadataHeader base;
        if (!metadata_header(payload.metadata, name, base, operation_failure, cancel)) {
            return false;
        }
        ByteSpan base_blob;
        if (!blob(payload.metadata, base, base.blob_size(), base_blob, operation_failure)) {
            return false;
        }
        if (base.blob_declared) {
            if (!verify_blob(base_blob, base.blob_hash(), base.cursor, operation_failure, cancel)) {
                return false;
            }
        } else if (!payload.patch) {
            operation_failure = fail("invalid_fastfile",
                base.cursor,
                localization::message("message.patch.missing_base_metadata_requires_patch"));
            return false;
        }

        payload.metadata_blob_offset = base.cursor;
        payload.source_changelist = base.source_changelist();
        if (!payload.patch) {
            operation_output = std::move(payload);
            return true;
        }
        QCODEX_MEASURE_SCOPE(Ff25::ApplyPatch);
        QCODEX_MEASURE_COUNT(Ff25::PatchedSources, 1);
        auto &patch = *payload.patch;
        std::size_t target_size;
        if (!body_size(patch.header, target_size, operation_failure)) {
            return false;
        }
        if (!payload.body_delta_size && target_size != base_size) {
            operation_failure =
                fail("invalid_patch", 0, localization::message("message.patch.empty_delta_must_retain_body_length"));
            return false;
        }
        MetadataHeader target;
        if (!metadata_header(patch.metadata, name, target, operation_failure, cancel)) {
            return false;
        }
        ByteSpan metadata_delta;
        if (!blob(patch.metadata, target, target.delta_size(), metadata_delta, operation_failure)) {
            return false;
        }
        const auto metadata_size = target.blob_size();
        if (!base.blob_declared && (!metadata_size || metadata_delta.empty())) {
            operation_failure = fail("invalid_patch",
                target.cursor,
                localization::message("message.patch.missing_base_metadata_requires_target_delta"));
            return false;
        }
        if (metadata_size > max_target) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message("message.patch.metadata_exceeds_original_2_gib_host_policy")};
            return false;
        }
        if (!payload.charge(metadata_size * 2, operation_failure)) {
            return false;
        }
        Bytes merged;
        if (metadata_delta.empty() && metadata_size == base_blob.size()) {
            merged.resize(base_blob.size());
            if (!copy(merged, 0, base_blob, operation_failure, cancel)) {
                return false;
            }

        } else {
            Bytes decoded;
            if (!decode_delta(base_blob,
                    metadata_delta,
                    static_cast<std::size_t>(metadata_size),
                    decoded,
                    operation_failure,
                    cancel)) {
                return false;
            }
            merged = std::move(decoded);
        }
        if (!verify_blob(merged, target.blob_hash(), target.cursor, operation_failure, cancel)) {
            return false;
        }

        patch.metadata.resize(target.cursor);
        if (!chunks(merged, cancel, [&](ByteSpan part) {
            patch.metadata.insert(patch.metadata.end(), part.begin(), part.end());
        }, operation_failure)) {
            return false;
        }

        payload.metadata_blob_offset = target.cursor;
        payload.source_changelist = target.source_changelist();
        payload.header = std::move(patch.header);
        payload.metadata = std::move(patch.metadata);
        payload.patch.reset();
        if (!payload.verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(payload);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile

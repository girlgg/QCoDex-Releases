#include "transport.hpp"
#include <qcodex/asset/data.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::asset_readers::ff25::native::fastfile {
    std::shared_ptr<const asset::DataBodyView> WireInput::body_view(std::optional<std::size_t> root) const {
        if (!owner || (prefix.size() < extent && !source_blocks)) {
            return {};
        }
        auto body = std::make_shared<asset::DataBodyView>();
        body->size = extent;
        body->root = root;
        body->read_page = [wire = prefix, size = extent, retained = owner, blocks = source_blocks](std::size_t offset,
                              std::span<std::uint8_t> bytes,
                              diagnostics::Failure &failure,
                              std::stop_token stop) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (offset > size || bytes.size() > size - offset) {
                failure = {"input_missing", "Serialized read is outside the available BODY input"};
                return false;
            }
            if (offset <= wire.size() && bytes.size() <= wire.size() - offset) {
                std::ranges::copy(wire.subspan(offset, bytes.size()), bytes.begin());
                return true;
            }
            return blocks->read_cached_into(offset, bytes, failure, stop);
        };
        return body;
    }

    namespace {
        constexpr std::uint64_t block_stream_offset = 32780;
        constexpr std::array<std::uint8_t, 12> auth{2, 'I', 'W', 'C', 'I', 'W', 'f', 'f', 's', '1', '0', '0'};
        diagnostics::Failure invalid(localization::Text text) {
            return {"invalid_fastfile", text};
        }
        bool magic(ByteSpan bytes, std::string_view expected) {
            return bytes.size() >= expected.size() && std::equal(expected.begin(), expected.end(), bytes.begin());
        }
        bool add(std::uint64_t a,
            std::uint64_t b,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure) {
            if (b > UINT64_MAX - a) {
                operation_failure = invalid(localization::message("message.transport.fastfile_offset_overflows"));
                return false;
            }
            operation_output = a + b;
            return true;
        }
        bool size(std::uint64_t n, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (n > SIZE_MAX) {
                operation_failure = diagnostics::Failure{"source_limit",
                    localization::message("message.transport.fastfile_length_exceeds_host_address_space")};
                return false;
            }
            operation_output = static_cast<std::size_t>(n);
            return true;
        }
    } // namespace
    SparseBody::SparseBody(std::shared_ptr<iw_fastfile::Blocks> blocks, std::shared_ptr<memory::Budget> cpu)
        : cpu(std::move(cpu)), bytes(
                                   [this, blocks = std::move(blocks)](
                                       std::size_t at, std::span<std::uint8_t> out, diagnostics::Failure &failure) {
                                       if (out.size() >= iw_fastfile::Blocks::maximum_decoded_block_bytes) {
                                           return blocks->read_into(at, out, failure, read_cancel);
                                       }
                                       return blocks->read_cached_into(at, out, failure, read_cancel);
                                   },
                                   iw_fastfile::LogicalMemory::Backing::read_only_source) {}

    bool SparseBody::create(std::shared_ptr<iw_fastfile::Blocks> blocks,
        std::size_t extent,
        std::shared_ptr<memory::Budget> cpu,
        std::shared_ptr<SparseBody> &output,
        diagnostics::Failure &failure) {
        memory::Lease charge;
        const auto estimate = sizeof(SparseBody) + (extent / 4096 + (extent % 4096 != 0)) * sizeof(void *) + 1024;
        if (!cpu->reserve(estimate, charge, failure)) {
            return false;
        }
        auto result = std::shared_ptr<SparseBody>(new SparseBody(std::move(blocks), std::move(cpu)));
        result->bytes.source(0, extent, 0);
        const auto cost = result->bytes.retained_bytes() + 256;
        charge.observe(cost, true);
        charge.shrink(cost);
        charge.retain();
        result->charge = std::move(charge);
        output = std::move(result);
        return true;
    }

    bool SparseBody::read(std::size_t at,
        std::size_t count,
        ByteSpan &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        // 成本账本不再执行准入或回收；单个页拥有者复用一份记录，避免逐字段建立全局租约。
        std::unique_lock lock(mutex);
        auto growth = bytes.read_growth(at, count);
        if (growth && count >= iw_fastfile::Blocks::maximum_decoded_block_bytes) {
            memory::SystemHeadroom headroom;
            if (memory::system_headroom(headroom) && (growth > headroom.commit || growth > headroom.physical)) {
                lock.unlock();
                cpu->reclaim();
                lock.lock();
                if (cancel.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                growth = bytes.read_growth(at, count);
            }
        }
        if (growth && !cpu->grow(charge, charge.bytes() + growth, failure)) {
            return false;
        }
        read_cancel = cancel;
        bool succeeded = false;
        try {
            succeeded = bytes.read(at, count, output, failure);
        } catch (const std::bad_alloc &) {
            failure = {"resource_limit", "Sparse BODY materialization allocation failed"};
        }
        read_cancel = {};
        if (growth) {
            const auto retained = bytes.retained_bytes() + sizeof(SparseBody);
            charge.observe(retained, true);
            charge.shrink(retained);
        }
        return succeeded;
    }

    std::uint64_t SparseBody::retained_bytes() const {
        const std::lock_guard lock(mutex);
        return charge.bytes();
    }

    bool u32(ByteSpan bytes, std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
        if (at > bytes.size() || bytes.size() - at < 4) {
            operation_failure = invalid(localization::message("message.transport.truncated_32_bit_fastfile_field"));
            return false;
        }
        std::uint32_t v = 0;
        for (unsigned n = 0; n < 4; ++n) {
            v |= std::uint32_t(bytes[at + n]) << (8 * n);
        }
        operation_output = std::move(v);
        return true;
    }
    bool u64(ByteSpan bytes, std::size_t at, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        if (at > bytes.size() || bytes.size() - at < 8) {
            operation_failure = invalid(localization::message("message.transport.truncated_64_bit_fastfile_field"));
            return false;
        }
        std::uint64_t v = 0;
        for (unsigned n = 0; n < 8; ++n) {
            v |= std::uint64_t(bytes[at + n]) << (8 * n);
        }
        operation_output = std::move(v);
        return true;
    }
    bool NativePayload::verify(diagnostics::Failure &operation_failure) const {
        for (const auto &source : leases) {
            if (!source->verify(operation_failure)) {
                return false;
            }
        }
        return true;
    }
    bool Region::read(std::uint64_t at,
        std::size_t count,
        Bytes &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        Bytes bytes(count);
        if (!read_into(at, bytes, failure, cancel)) {
            return false;
        }
        output = std::move(bytes);
        return true;
    }
    bool Region::read_into(std::uint64_t at,
        std::span<std::uint8_t> out,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        const auto count = out.size();
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!file || offset > file->opened_observation().size || length > file->opened_observation().size - offset ||
            at > length || count > length - at) {
            operation_failure =
                invalid(localization::message("message.transport.fastfile_region_read_exceeds_physical_source"));
            return false;
        }
        std::uint64_t position;
        if (!add(offset, at, position, operation_failure)) {
            return false;
        }
        if (!file->read_into(position, std::as_writable_bytes(std::span(out)), operation_failure, cancel)) {
            return false;
        }

        if (directory_input) {
            QCODEX_MEASURE_COUNT(Ff25::DirectoryApiBytes, out.size());
        } else {
            QCODEX_MEASURE_COUNT(Ff25::PayloadApiBytes, out.size());
        }
        return true;
    }
    std::shared_ptr<iw_fastfile::Blocks> block_input(
        const Region &region, std::uint64_t first, std::uint64_t size, const BlockDecoder &decode) {
        return std::make_shared<iw_fastfile::Blocks>(first,
            size,
            region.length,
            [region](
                std::uint64_t at, std::span<std::uint8_t> out, diagnostics::Failure &failure, std::stop_token stop) {
            return region.read_into(at, out, failure, stop);
        },
            [decode](
                ByteSpan packed, std::span<std::uint8_t> out, diagnostics::Failure &failure, std::stop_token stop) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            QCODEX_MEASURE_SCOPE(Ff25::DecompressBlock);
            QCODEX_MEASURE_COUNT(Ff25::DecompressedBlocks, 1);
            if (!decode(packed, out, failure)) {
                return false;
            }
            QCODEX_MEASURE_COUNT(Ff25::PayloadDecodedBytes, out.size());
            return true;
        },
            region.cpu);
    }
    bool decode_blocks(const Region &region,
        std::uint64_t first,
        std::uint64_t total,
        const BlockDecoder &decode,
        DecodedBlocks &out,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::uint64_t prefix_length) {
        std::size_t length;
        if (!decode || !size(total, length, failure)) {
            if (failure.code.empty()) {
                failure = {"invalid_argument", "A FastFile block decoder is required"};
            }
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        auto input = block_input(region, first, total, decode);
        DecodedBlocks result;
        result.bytes.resize(length);
        if (!input->read_into(0, result.bytes, failure, stop)) {
            return false;
        }
        result.blocks = input->statistics().descriptors;
        result.end = input->end();
        result.prefix_origins = input->prefix_origins(prefix_length);
        for (auto &block : result.prefix_origins) {
            block.file_offset += region.offset;
        }
        out = std::move(result);
        return true;
    }
    bool read_transport(const Region &region,
        const std::optional<Region> &patch_region,
        NativePayload &operation_output,
        BodySource &body_source,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        QCODEX_MEASURE_COUNT(Ff25::TransportPreparations, 1);
        NativePayload result;
        result.directory_only = true;
        result.cpu = region.cpu;
        result.leases.push_back(region.file);
        BodySource body;
        body.base = region;
        body.base.directory_input = false;
        Bytes header;
        if (!region.read(0, 224, header, operation_failure, cancel)) {
            return false;
        }
        result.header = std::move(header);
        if (!magic(result.header, "IWffa100")) {
            operation_failure = diagnostics::Failure{"unsupported_fastfile",
                localization::message("message.transport.native_body_requires_iwffa100_transport")};
            return false;
        }
        std::uint32_t version;
        if (!u32(result.header, 8, version, operation_failure)) {
            return false;
        }
        std::uint32_t revision;
        if (!u32(result.header, 12, revision, operation_failure)) {
            return false;
        }
        if (version != 25 || revision != 1) {
            operation_failure = diagnostics::Failure{
                "unsupported_fastfile", localization::message("message.transport.this_reader_requires_ff_v25_1")};
            return false;
        }
        std::uint32_t trailing;
        if (!u32(result.header, 0x14, trailing, operation_failure)) {
            return false;
        }
        if (trailing > region.length) {
            operation_failure = invalid(localization::message("message.transport.fastfile_trailing_length_is_invalid"));
            return false;
        }
        const auto marker = region.length - trailing;
        if (marker < 224) {
            operation_failure = invalid(localization::message(
                "message.transport.fastfile_authentication_marker_or_metadata_extent_is_invalid"));
            return false;
        }
        Bytes marker_bytes;
        if (!region.read(marker, 12, marker_bytes, operation_failure, cancel)) {
            return false;
        }
        if (marker_bytes != Bytes(auth.begin(), auth.end())) {
            operation_failure = invalid(localization::message(
                "message.transport.fastfile_authentication_marker_or_metadata_extent_is_invalid"));
            return false;
        }
        std::size_t metadata_size;
        if (!size(marker - 224, metadata_size, operation_failure)) {
            return false;
        }
        if (!result.charge(metadata_size + result.header.capacity(), operation_failure)) {
            return false;
        }
        Bytes metadata;
        if (!region.read(224, metadata_size, metadata, operation_failure, cancel)) {
            return false;
        }
        result.metadata = std::move(metadata);
        std::uint64_t total;
        if (!u64(result.header, 0x38, total, operation_failure)) {
            return false;
        }
        if (!total) {
            operation_failure = invalid(localization::message("message.patch.fastfile_body_is_empty"));
            return false;
        }
        std::uint64_t first;
        if (!add(marker, block_stream_offset, first, operation_failure)) {
            return false;
        }
        body.first = first;
        body.size = total;
        if (patch_region) {
            const auto &patch = *patch_region;
            result.leases.push_back(patch.file);
            Bytes patch_header;
            if (!patch.read(0, 504, patch_header, operation_failure, cancel)) {
                return false;
            }
            std::uint32_t patch_version;
            if (!u32(patch_header, 8, patch_version, operation_failure)) {
                return false;
            }
            std::uint32_t patch_revision;
            if (!u32(patch_header, 12, patch_revision, operation_failure)) {
                return false;
            }
            if (!magic(patch_header, "IWffd100") || patch_version != 0x12 || patch_revision != 4) {
                operation_failure = diagnostics::Failure{"unsupported_fastfile",
                    localization::message("message.transport.unsupported_fastfile_patch_format_version")};
                return false;
            }
            if (!std::equal(result.header.begin(), result.header.end(), patch_header.begin() + 56)) {
                operation_failure = diagnostics::Failure{"source_changed",
                    localization::message("message.transport.fastfile_patch_baseline_header_differs_from_ff")};
                return false;
            }
            NativePatch target;
            target.header.assign(patch_header.begin() + 280, patch_header.end());
            if (!magic(target.header, "IWffa100")) {
                operation_failure =
                    invalid(localization::message("message.transport.fastfile_patch_target_header_is_invalid"));
                return false;
            }
            std::uint32_t target_version;
            if (!u32(target.header, 8, target_version, operation_failure)) {
                return false;
            }
            std::uint32_t target_revision;
            if (!u32(target.header, 12, target_revision, operation_failure)) {
                return false;
            }
            if (target_version != 25 || target_revision != 1) {
                operation_failure = diagnostics::Failure{"unsupported_fastfile",
                    localization::message("message.transport.fp_target_requires_an_unsupported_ff_format")};
                return false;
            }
            std::uint64_t tail;
            if (!u64(patch_header, 0x28, tail, operation_failure)) {
                return false;
            }
            std::uint64_t delta;
            if (!u64(patch_header, 0x30, delta, operation_failure)) {
                return false;
            }
            result.body_delta_size = delta;
            body.delta_size = delta;
            std::uint64_t target_size;
            if (!u64(target.header, 0x38, target_size, operation_failure)) {
                return false;
            }
            if (!tail) {
                if (delta || target_size != total) {
                    operation_failure = invalid(
                        localization::message("message.transport.patch_without_blocks_must_retain_body_length"));
                    return false;
                }
                std::size_t length;
                if (!size(patch.length - 504, length, operation_failure)) {
                    return false;
                }
                if (!result.charge(length + target.header.capacity(), operation_failure)) {
                    return false;
                }
                Bytes bytes;
                if (!patch.read(504, length, bytes, operation_failure, cancel)) {
                    return false;
                }
                target.metadata = std::move(bytes);
            } else {
                if (tail > patch.length) {
                    operation_failure =
                        invalid(localization::message("message.transport.fastfile_patch_trailing_length_is_invalid"));
                    return false;
                }
                const auto mark = patch.length - tail;
                if (mark < 504) {
                    operation_failure = invalid(
                        localization::message("message.transport.fastfile_patch_marker_metadata_extent_is_invalid"));
                    return false;
                }
                Bytes mark_bytes;
                if (!patch.read(mark, 12, mark_bytes, operation_failure, cancel)) {
                    return false;
                }
                if (mark_bytes != Bytes(auth.begin(), auth.end())) {
                    operation_failure = invalid(
                        localization::message("message.transport.fastfile_patch_marker_metadata_extent_is_invalid"));
                    return false;
                }
                std::size_t length;
                if (!size(mark - 504, length, operation_failure)) {
                    return false;
                }
                if (!result.charge(length + target.header.capacity(), operation_failure)) {
                    return false;
                }
                Bytes bytes;
                if (!patch.read(504, length, bytes, operation_failure, cancel)) {
                    return false;
                }
                target.metadata = std::move(bytes);
                if (!delta || !target_size) {
                    operation_failure =
                        invalid(localization::message("message.transport.fastfile_patch_delta_target_body_is_empty"));
                    return false;
                }
                std::uint64_t first;
                if (!add(mark, block_stream_offset, first, operation_failure)) {
                    return false;
                }
                body.delta = patch;
                body.delta->directory_input = false;
                body.delta_first = first;
            }
            result.patch = std::move(target);
        }
        if (!result.verify(operation_failure)) {
            return false;
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        body_source = std::move(body);
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile

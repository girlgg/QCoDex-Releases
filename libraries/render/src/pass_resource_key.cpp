#include "pass_resource_key.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <bit>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>

namespace qcodex::render {
    bool PassBuffer::initial_size(std::size_t &operation_output, diagnostics::Failure &operation_failure) const {
        if (source && !initial.empty()) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Buffer has both owned and streamed initial data"};
            return false;
        }
        if (source && !source->contiguous().empty() && source->contiguous().size() != source->size()) {
            operation_failure = {"invalid_render_input", "Contiguous buffer size differs from declared source"};
            return false;
        }
        operation_output = source ? source->size() : initial.size();
        return true;
    }
    bool PassBuffer::read_initial(std::size_t offset,
        std::span<std::byte> output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::size_t count;
        if (!initial_size(count, operation_failure)) {
            return false;
        }
        if (offset > count || output.size() > count - offset) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Buffer initial read exceeds its declared bytes"};
            return false;
        }
        if (source) {
            if (!source->read(offset, output, operation_failure, stop)) {
                return false;
            }

        } else {
            std::ranges::copy(std::span(initial).subspan(offset, output.size()), output.begin());
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }
    bool PassBuffer::initial_sha256(
        std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        std::size_t count;
        if (!initial_size(count, operation_failure)) {
            return false;
        }
        const auto contiguous = source ? source->contiguous() : std::span<const std::byte>(initial);
        if (!source || !contiguous.empty()) {
            std::string hash_value;
            if (!crypto::sha256(contiguous, hash_value, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        }
        crypto::Sha256 digest;
        if (!crypto::Sha256::open(digest, operation_failure)) {
            return false;
        }
        std::vector<std::byte> chunk((std::min)(count, std::size_t{64 * 1024}));
        for (std::size_t at = 0; at < count; at += chunk.size()) {
            auto next = std::span(chunk).first((std::min)(chunk.size(), count - at));
            if (!read_initial(at, next, operation_failure, stop)) {
                return false;
            }

            if (!digest.append(next, operation_failure, stop)) {
                return false;
            }
        }

        std::string finished_digest;
        if (!digest.finish(finished_digest, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(finished_digest);
        return true;
    }
    namespace {
        void integer(std::string &key, std::uint64_t value) {
            for (int n = 0; n < 8; ++n) {
                key += static_cast<char>(value & 255);
                value >>= 8;
            }
        }
        void number(std::string &key, float value) {
            integer(key, std::bit_cast<std::uint32_t>(value));
        }
    } // namespace
    bool pass_resource_key(const PassResource &resource,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::string key;
        if (std::holds_alternative<PassAccelerationStructure>(resource.value())) {
            operation_output = std::move(key);
            return true;
        }
        if (const auto *buffer = std::get_if<PassBuffer>(&resource.value())) {
            if (!resource.immutable) {
                operation_output = std::string{};
                return true;
            }
            key = "buffer/2;";
            integer(key, buffer->size);
            integer(key, buffer->usage);
            integer(key, buffer->host_visible);
            integer(key, buffer->external_shared);
            std::size_t initialized;
            if (!buffer->initial_size(initialized, operation_failure)) {
                return false;
            }
            integer(key, initialized);
            std::string read_1;
            if (!buffer->initial_sha256(read_1, operation_failure, stop)) {
                return false;
            }
            key += std::move(read_1);
        } else if (const auto *image = std::get_if<PassImage>(&resource.value())) {
            if (!resource.immutable && !image->uploads.empty()) {
                operation_output = std::string{};
                return true;
            }
            key = resource.immutable ? "image/1;" : "frame-image/1;";
            const auto &d = image->description;
            integer(key, d.size.width);
            integer(key, d.size.height);
            integer(key, d.format);
            integer(key, d.usage);
            integer(key, d.aspect);
            integer(key, d.samples);
            integer(key, d.mip_levels);
            integer(key, d.array_layers);
            integer(key, d.cube);
            integer(key, d.type);
            integer(key, d.depth);
            integer(key, d.array_view);
            if (!resource.immutable) {
                integer(key, resource.id.size());
                key += resource.id;
            }
            integer(key, image->uploads.size());
            for (const auto &upload : image->uploads) {
                integer(key, upload.mip);
                integer(key, upload.first_layer);
                integer(key, upload.layer_count);
                integer(key, upload.bytes().size());
                std::string read_2;
                if (!crypto::sha256(upload.bytes(), read_2, operation_failure, stop)) {
                    return false;
                }
                key += std::move(read_2);
            }
        } else {
            const auto &s = std::get<VkSamplerCreateInfo>(resource.value());
            if (s.pNext) {
                operation_output = std::string{};
                return true;
            }
            key = "sampler/1;";
            integer(key, s.sType);
            integer(key, s.flags);
            integer(key, s.magFilter);
            integer(key, s.minFilter);
            integer(key, s.mipmapMode);
            integer(key, s.addressModeU);
            integer(key, s.addressModeV);
            integer(key, s.addressModeW);
            number(key, s.mipLodBias);
            integer(key, s.anisotropyEnable);
            number(key, s.maxAnisotropy);
            integer(key, s.compareEnable);
            integer(key, s.compareOp);
            number(key, s.minLod);
            number(key, s.maxLod);
            integer(key, s.borderColor);
            integer(key, s.unnormalizedCoordinates);
        }
        std::string read_3;
        if (!crypto::sha256(std::as_bytes(std::span(key)), read_3, operation_failure, stop)) {
            return false;
        }
        operation_output = std::move(read_3);
        return true;
    }
    bool PassResource::immutable_image_upload_key(
        std::string &output, diagnostics::Failure &failure, std::stop_token cancel) const {
        const auto *image = std::get_if<PassImage>(&value());
        if (!immutable || !image || image->uploads.empty()) {
            output.clear();
            return true;
        }
        return pass_resource_key(*this, output, failure, cancel);
    }
} // namespace qcodex::render

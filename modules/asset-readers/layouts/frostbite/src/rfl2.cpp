#include "rfl2.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>

namespace qcodex::asset_readers::frostbite {
    namespace {
        constexpr auto initfs_limit = 16u << 20;
        constexpr std::size_t wrapper_bytes = 556;

        bool tag(View input, std::size_t offset, std::string_view expected) {
            return contains(input, offset, expected.size()) &&
                std::memcmp(input.data() + offset, expected.data(), expected.size()) == 0;
        }

        /// @brief initfs DB 容器中的长度限定项；数组和对象的结尾零字节不计入内容视图。
        struct DbNode {
            unsigned kind;
            std::string_view name;
            View content;
        };

        bool db_node(View &input, DbNode &output) {
            if (input.empty()) {
                return false;
            }
            const auto type = input.front();
            input = input.subspan(1);
            std::string_view name;
            if (!(type & 128u)) {
                const auto end = std::ranges::find(input, 0);
                if (end == input.end()) {
                    return false;
                }
                const auto length = static_cast<std::size_t>(end - input.begin());
                name = std::string_view(reinterpret_cast<const char *>(input.data()), length);
                input = input.subspan(length + 1);
            }
            const auto kind = type & 31u;
            if (kind != 1 && kind != 2 && kind != 7 && kind != 19 && kind != 20) {
                return false;
            }
            std::uint64_t size = 0;
            for (unsigned shift = 0; shift < 35 && !input.empty(); shift += 7) {
                const auto byte = input.front();
                input = input.subspan(1);
                size |= std::uint64_t{byte & 127u} << shift;
                if (byte & 128u) {
                    continue;
                }
                if (size > input.size()) {
                    return false;
                }
                auto content = input.first(static_cast<std::size_t>(size));
                input = input.subspan(content.size());
                if (kind == 1 || kind == 2) {
                    if (content.empty() || content.back() != 0) {
                        return false;
                    }
                    content = content.first(content.size() - 1);
                }
                output = {kind, name, content};
                return true;
            }
            return false;
        }

        bool wrapped_db(View bytes) {
            return contains(bytes, 0, wrapper_bytes + 1) && bytes[0] == 0 && bytes[1] == 0xd1 && bytes[2] == 0xce &&
                (bytes[3] == 1 || bytes[3] == 3);
        }

        bool encrypted_initfs(View source, View &encrypted, diagnostics::Failure &failure) {
            if (!wrapped_db(source)) {
                return unavailable_content(failure, "Frostbite initfs wrapper is not recognized");
            }
            auto bytes = source.subspan(wrapper_bytes);
            DbNode root, payload;
            if (!db_node(bytes, root) || root.kind != 2 || !db_node(root.content, payload) ||
                payload.name != "encrypted" || (payload.kind != 19 && payload.kind != 20) ||
                !root.content.empty() || payload.content.empty() || payload.content.size() % 16 != 0) {
                return invalid_content(failure, "Frostbite initfs encrypted payload has an invalid boundary");
            }
            encrypted = payload.content;
            return true;
        }

        /// @brief 从已核验的本机安装可执行文件位置取得 initfs 所需的原始常量，仅在本次读请求内使用。
        bool read_initfs_constant(
            ContentRead &read, std::array<std::uint8_t, 16> &value, diagnostics::Failure &failure) {
            // Steam 26763170 的初始化 .data 文件位置。取证保存的是摘要，原字节只读于已选安装。
            constexpr std::uint64_t initialized_data_offset = 167590024;
            constexpr std::string_view initialized_data_sha256 =
                "a1b9d3ec7da083e46a994f43bbc01253c3c974ba5195df0c6af6da4fe837d185";
            if (!read.installation_file_region(L"bf6.exe", initialized_data_offset,
                    std::as_writable_bytes(std::span(value)), failure)) {
                return false;
            }
            std::string digest;
            if (!crypto::sha256(std::as_bytes(std::span(value)), digest, failure, read.stop())) {
                return false;
            }
            if (digest != initialized_data_sha256) {
                return unavailable_content(failure, "Frostbite initfs executable source is not recognized");
            }
            return true;
        }

        bool decrypt_initfs(View input,
            std::array<std::uint8_t, 16> &secret,
            Bytes &output,
            diagnostics::Failure &failure) {
            struct Key {
                BCRYPT_KEY_HANDLE value = nullptr;

                ~Key() {
                    if (value) {
                        BCryptDestroyKey(value);
                    }
                }
            } key;
            if (BCryptGenerateSymmetricKey(BCRYPT_AES_CBC_ALG_HANDLE,
                    &key.value, nullptr, 0, secret.data(), static_cast<ULONG>(secret.size()), 0) < 0) {
                return unavailable_content(failure, "Could not open the Frostbite initfs decryption context");
            }
            auto iv = secret;
            Bytes decoded(input.size());
            ULONG count;
            const auto status = BCryptDecrypt(key.value,
                const_cast<std::uint8_t *>(input.data()), static_cast<ULONG>(input.size()), nullptr,
                iv.data(), static_cast<ULONG>(iv.size()), decoded.data(), static_cast<ULONG>(decoded.size()), &count, 0);
            SecureZeroMemory(iv.data(), iv.size());
            if (status < 0 || count != decoded.size()) {
                return invalid_content(failure, "Frostbite initfs decryption failed");
            }
            output = std::move(decoded);
            return true;
        }

        bool shared_descriptor(View bytes, View &output, diagnostics::Failure &failure, std::stop_token stop) {
            if (wrapped_db(bytes)) {
                bytes = bytes.subspan(wrapper_bytes);
            }
            DbNode root;
            if (!db_node(bytes, root) || root.kind != 1) {
                return invalid_content(failure, "Frostbite initfs has no bounded file list");
            }
            View descriptor;
            while (!root.content.empty()) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                DbNode entry, file;
                if (!db_node(root.content, entry) || entry.kind != 2 || !entry.name.empty() ||
                    !db_node(entry.content, file) || file.kind != 2 || file.name != "$file" || !entry.content.empty()) {
                    return invalid_content(failure, "Frostbite initfs has an invalid file entry");
                }
                std::string_view name;
                View payload;
                while (!file.content.empty()) {
                    DbNode member;
                    if (!db_node(file.content, member)) {
                        return invalid_content(failure, "Frostbite initfs file entry exceeds its declared range");
                    }
                    if (member.name == "name" && member.kind == 7 && name.empty() &&
                        !member.content.empty() && member.content.back() == 0) {
                        name = std::string_view(reinterpret_cast<const char *>(member.content.data()),
                            member.content.size() - 1);
                    } else if (member.name == "payload" && (member.kind == 19 || member.kind == 20) && payload.empty()) {
                        payload = member.content;
                    } else {
                        return invalid_content(failure, "Frostbite initfs has an unknown file entry member");
                    }
                }
                if (name == "SharedTypeDescriptors.ebx") {
                    if (payload.empty() || !descriptor.empty()) {
                        return invalid_content(failure, "Frostbite initfs shared descriptor is empty or ambiguous");
                    }
                    descriptor = payload;
                }
            }
            if (descriptor.empty()) {
                return unavailable_content(failure, "Frostbite initfs does not contain SharedTypeDescriptors.ebx");
            }
            output = descriptor;
            return true;
        }

        bool descriptor_table(View &input, std::size_t stride, View &output) {
            if (input.size() < 4) {
                return false;
            }
            const auto count = little<std::uint32_t>(input, 0);
            input = input.subspan(4);
            if (count > input.size() / stride) {
                return false;
            }
            const auto bytes = count * stride;
            output = input.first(bytes);
            input = input.subspan(bytes);
            return true;
        }

        bool parse_rfl2(View bytes, Rfl2Schema &output, diagnostics::Failure &failure, std::stop_token stop) {
            if (!tag(bytes, 0, "RIFF") || !tag(bytes, 8, "EBXTRFL2") || !contains(bytes, 0, 20) ||
                std::uint64_t{little<std::uint32_t>(bytes, 4)} + 8 != bytes.size() ||
                std::uint64_t{little<std::uint32_t>(bytes, 16)} + 20 != bytes.size()) {
                return invalid_content(failure, "Frostbite shared descriptor has an invalid RIFF/RFL2 boundary");
            }
            auto remaining = bytes.subspan(20);
            constexpr std::size_t identity_stride = 20, type_stride = 16, field_stride = 12;
            View identities, types, fields, groups, paths;
            if (!descriptor_table(remaining, identity_stride, identities) ||
                !descriptor_table(remaining, type_stride, types) ||
                !descriptor_table(remaining, field_stride, fields) ||
                !descriptor_table(remaining, 12, groups) || !descriptor_table(remaining, 8, paths) ||
                remaining.size() != 4 || identities.size() / identity_stride != types.size() / type_stride) {
                return invalid_content(failure, "Frostbite RFL2 tables exceed their declared range");
            }
            for (std::size_t at = 0; at < groups.size(); at += 12) {
                const auto count = little<std::uint32_t>(groups, at + 4);
                const auto first = little<std::uint32_t>(groups, at + 8);
                if (!count || std::uint64_t{first} + count > paths.size() / 8) {
                    return invalid_content(failure, "Frostbite RFL2 reflection group exceeds the path table");
                }
            }
            for (std::size_t at = 0; at < paths.size(); at += 8) {
                if (little<std::uint32_t>(paths, at + 4) >= types.size() / type_stride) {
                    return invalid_content(failure, "Frostbite RFL2 reflection path has an invalid type index");
                }
            }

            Rfl2Schema schema;
            schema.types.reserve(types.size() / type_stride);
            schema.fields.reserve(fields.size() / field_stride);
            schema.by_identity.reserve(types.size() / type_stride);
            for (std::size_t at = 0; at < fields.size(); at += field_stride) {
                schema.fields.push_back({little<std::uint32_t>(fields, at),
                    little<std::uint32_t>(fields, at + 4),
                    little<std::uint16_t>(fields, at + 8),
                    little<std::uint16_t>(fields, at + 10)});
            }
            for (std::size_t at = 0; at < types.size(); at += type_stride) {
                const auto index = at / type_stride;
                Rfl2Type type;
                const auto identity = identities.subspan(index * identity_stride, identity_stride);
                std::ranges::copy(identity, type.identity.begin());
                type.name_hash = little<std::uint32_t>(types, at);
                type.first_field = little<std::uint32_t>(types, at + 4);
                type.field_count = little<std::uint16_t>(types, at + 8);
                type.flags = little<std::uint16_t>(types, at + 10);
                type.size = little<std::uint16_t>(types, at + 12);
                type.alignment = little<std::uint16_t>(types, at + 14);
                if (type.field_count && std::uint64_t{type.first_field} + type.field_count > schema.fields.size()) {
                    return invalid_content(failure, "Frostbite RFL2 type field range exceeds the member table");
                }
                schema.by_identity.emplace(hex_bytes(identity), index);
                schema.types.push_back(type);
            }
            if (!crypto::sha256(std::as_bytes(bytes), schema.sha256, failure, stop)) {
                return false;
            }
            output = std::move(schema);
            return true;
        }
    }

    bool read_rfl2_schemas(ContentRead &read, std::array<Rfl2Schema, 2> &output, diagnostics::Failure &failure) {
        struct InitfsConstant {
            std::array<std::uint8_t, 16> bytes{};

            ~InitfsConstant() {
                SecureZeroMemory(bytes.data(), bytes.size());
            }
        } constant;
        if (!read_initfs_constant(read, constant.bytes, failure)) {
            return false;
        }
        static const std::array<std::filesystem::path, 2> paths{L"Data/initfs_Win32", L"Data/SP_initfs_Win32"};
        std::array<Rfl2Schema, 2> result;
        for (std::size_t profile = 0; profile < paths.size(); ++profile) {
            Bytes stored, decoded;
            View encrypted, descriptor;
            if (!read.installation_file(paths[profile], initfs_limit, stored, failure) ||
                !encrypted_initfs(stored, encrypted, failure) || !decrypt_initfs(encrypted, constant.bytes, decoded, failure) ||
                !shared_descriptor(decoded, descriptor, failure, read.stop()) ||
                !parse_rfl2(descriptor, result[profile], failure, read.stop())) {
                return false;
            }
        }
        output = std::move(result);
        return true;
    }
}

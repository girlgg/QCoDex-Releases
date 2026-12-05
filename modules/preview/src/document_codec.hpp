#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "document_fields.hpp"
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <bit>
#include <cstring>
#include <limits>
#include <typeindex>

namespace qcodex::preview::document_detail {
    static_assert(std::endian::native == std::endian::little && sizeof(std::size_t) == 8);
    inline diagnostics::Failure invalid(localization::Text text) {
        return {"document_invalid", std::move(text)};
    }
    template<class T> struct Packed : std::bool_constant<std::is_arithmetic_v<T> && !std::is_same_v<T, bool>> {};
    template<class T, std::size_t N> struct Packed<std::array<T, N>> : Packed<T> {};
    class Encoder {
    public:
        static constexpr bool reading = false;

        Encoder(const io::StreamWriter &output, std::stop_token stop) : output(output), stop(stop) {}
        bool initialize(diagnostics::Failure &failure) {
            return crypto::Sha256::open(hash, failure);
        }
        template<class... T> bool operator()(diagnostics::Failure &operation_failure, const T &...value) {
            return (write(value, operation_failure) && ...);
        }
        bool raw(std::span<const std::byte> data, diagnostics::Failure &operation_failure) {
            while (!data.empty()) {
                if ((this->stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (buffered == buffer.size()) {
                    if (!flush(operation_failure)) {
                        return false;
                    }
                }
                if (!buffered && data.size() >= buffer.size()) {
                    if (!this->output(data, operation_failure)) {
                        return false;
                    }

                    if (!this->hash.append(data, operation_failure, this->stop)) {
                        return false;
                    }

                    this->bytes += data.size();
                    return true;
                }
                const auto n = (std::min)(data.size(), buffer.size() - buffered);
                std::memcpy(buffer.data() + buffered, data.data(), n);
                buffered += n;
                data = data.subspan(n);
            }
            return true;
        }
        bool flush(diagnostics::Failure &operation_failure) {
            if (!buffered) {
                return true;
            }
            const auto data = std::span(buffer).first(buffered);
            if (!this->output(data, operation_failure)) {
                return false;
            }

            if (!this->hash.append(data, operation_failure, this->stop)) {
                return false;
            }

            this->bytes += buffered;
            buffered = 0;
            return true;
        }
        bool finish(std::pair<std::uint64_t, std::string> &operation_output, diagnostics::Failure &operation_failure) {
            if (!flush(operation_failure)) {
                return false;
            }

            std::string digest;
            if (!this->hash.finish(digest, operation_failure, this->stop)) {
                return false;
            }
            if (!this->output(std::as_bytes(std::span(digest.data(), digest.size())), operation_failure)) {
                return false;
            }

            operation_output = std::pair{this->bytes + digest.size(), std::move(digest)};
            return true;
        }

    private:
        template<class T> bool write(const T &value, diagnostics::Failure &operation_failure) {
            if ((this->stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if constexpr (std::is_same_v<T, bool>) {
                const auto byte = std::uint8_t(value);
                if (!raw(std::as_bytes(std::span(&byte, 1)), operation_failure)) {
                    return false;
                }

            } else if constexpr (std::is_enum_v<T>) {
                using U = std::underlying_type_t<T>;
                if (!write(static_cast<std::uint64_t>(static_cast<U>(value)), operation_failure)) {
                    return false;
                }

            } else if constexpr (std::is_arithmetic_v<T>) {
                if (!raw(std::as_bytes(std::span(&value, 1)), operation_failure)) {
                    return false;
                }
            } else if constexpr (std::is_same_v<T, std::monostate>) {
            } else {
                return fields(*this, value, operation_failure);
            }
            return true;
        }
        bool write(const localization::Text &value, diagnostics::Failure &failure) {
            std::variant<std::string, localization::Message, localization::TextSequence> wire;
            if (const auto *raw = std::get_if<std::string>(&value.value())) {
                wire = *raw;
            } else if (const auto *message =
                           std::get_if<std::shared_ptr<const localization::Message>>(&value.value())) {
                wire = **message;
            } else {
                wire = *std::get<2>(value.value());
            }
            return write(wire, failure);
        }
        bool write(const std::string &value, diagnostics::Failure &operation_failure) {
            if (!write(std::uint64_t(value.size()), operation_failure)) {
                return false;
            }

            return raw(std::as_bytes(std::span(value.data(), value.size())), operation_failure);
        }
        bool write(const std::filesystem::path &value, diagnostics::Failure &operation_failure) {
            std::string path;
            if (!io::encode_path(value, path, operation_failure)) {
                return false;
            }
            return write(path, operation_failure);
        }
        template<class T, std::size_t N>
        bool write(const std::array<T, N> &value, diagnostics::Failure &operation_failure) {
            if constexpr (Packed<T>::value) {
                if (!raw(std::as_bytes(std::span(value)), operation_failure)) {
                    return false;
                }
            } else {
                for (const auto &item : value) {
                    if (!write(item, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        template<class T> bool write(const std::vector<T> &value, diagnostics::Failure &operation_failure) {
            if (!write(std::uint64_t(value.size()), operation_failure)) {
                return false;
            }

            if constexpr (Packed<T>::value) {
                if (!raw(std::as_bytes(std::span(value)), operation_failure)) {
                    return false;
                }
            } else {
                for (const auto &item : value) {
                    if (!write(item, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        template<class T> bool write(const std::optional<T> &value, diagnostics::Failure &operation_failure) {
            if (!write(value.has_value(), operation_failure)) {
                return false;
            }

            if (value) {
                if (!write(*value, operation_failure)) {
                    return false;
                }
            }
            return true;
        }
        template<class... T> bool write(const std::variant<T...> &value, diagnostics::Failure &operation_failure) {
            if (!write(std::uint64_t(value.index()), operation_failure)) {
                return false;
            }

            return std::visit([&](const auto &item) {
                return write(item, operation_failure);
            }, value);
        }
        template<class K, class V, class C, class A>
        bool write(const std::map<K, V, C, A> &value, diagnostics::Failure &operation_failure) {
            if (!write(std::uint64_t(value.size()), operation_failure)) {
                return false;
            }

            for (const auto &[key, item] : value) {
                if (!(*this)(operation_failure, key, item)) {
                    return false;
                }
            }
            return true;
        }
        template<class T> bool write(const std::shared_ptr<T> &value, diagnostics::Failure &operation_failure) {
            if (!value) {
                return write(std::uint64_t{0}, operation_failure);
            }
            const auto key = std::pair{
                std::type_index(typeid(std::remove_const_t<T>)), reinterpret_cast<std::uintptr_t>(value.get())};
            const auto [entry, fresh] = objects.try_emplace(key, objects.size() + 1);
            if (!write(entry->second, operation_failure)) {
                return false;
            }

            if (!write(fresh, operation_failure)) {
                return false;
            }

            if (fresh) {
                if (!write(*value, operation_failure)) {
                    return false;
                }
            }
            return true;
        }

        bool write(const glz::generic_sorted_u64 &value, diagnostics::Failure &operation_failure) {
            using Json = glz::generic_sorted_u64;
            if (value.is_null()) {
                return write(std::uint8_t{0}, operation_failure);
            }
            if (value.is_boolean()) {
                return (*this)(operation_failure, std::uint8_t{1}, value.get<bool>());
            }
            if (value.is_uint64()) {
                return (*this)(operation_failure, std::uint8_t{3}, value.get<std::uint64_t>());
            }
            if (value.is_int64()) {
                return (*this)(operation_failure, std::uint8_t{2}, value.get<std::int64_t>());
            }
            if (value.is_double()) {
                return (*this)(operation_failure, std::uint8_t{4}, value.get<double>());
            }
            if (value.is_string()) {
                return (*this)(operation_failure, std::uint8_t{5}, value.get_string());
            }
            if (value.is_array()) {
                if (!write(std::uint8_t{6}, operation_failure)) {
                    return false;
                }

                return write(value.get_array(), operation_failure);
            }
            if (value.is_object()) {
                if (!write(std::uint8_t{7}, operation_failure)) {
                    return false;
                }

                return write(value.get_object(), operation_failure);
            }

            operation_failure =
                invalid(qcodex::localization::message("message.document-codec.cannot_save_a_discarded_json_value"));
            return false;
        }
        const io::StreamWriter &output;
        std::stop_token stop;
        crypto::Sha256 hash;
        std::array<std::byte, 64 * 1024> buffer{};
        std::size_t buffered = 0;
        std::uint64_t bytes = 0;
        std::map<std::pair<std::type_index, std::uintptr_t>, std::uint64_t> objects;
    };
    class Decoder {
    public:
        static constexpr bool reading = true;
        std::uint32_t document_version = 14;
        /// @brief 重读共享版本号时采用历史地图归档的字段次序。
        bool legacy_map_layout = false;
        /// @brief Frostbite 早期 v17 归档在几何末尾保存源轴，未写入同期的场景天空字段。
        bool frostbite_v17_source_axis = false;

        Decoder(const io::ReadOnlyFile &file, std::shared_ptr<const asset::ISourceLease> lease, std::stop_token stop)
            : file(file), source_lease(std::move(lease)), stop(stop) {}
        bool initialize(diagnostics::Failure &failure) {
            const auto size = file.opened_observation().size;
            if (size < 80) {
                failure = invalid(localization::message("message.document-codec.preview_document_is_truncated"));
                return false;
            }
            end = size - 64;
            return crypto::Sha256::open(hash, failure);
        }
        /// @brief 两条独立归档线均使用过这些版本号，须核验实际载荷。
        static bool has_overlapping_layouts(std::uint32_t version) {
            return (version >= 40 && version <= 50) || (version >= 116 && version <= 117);
        }
        /// @brief 地图环境字段按实际归档布局使用最后一个已保存的地图版本。
        std::uint32_t map_document_version() const {
            if (has_overlapping_layouts(document_version) && !legacy_map_layout) {
                return document_version <= 50 ? 39 : 115;
            }
            return document_version;
        }
        /// @brief 独立地图归档 v116–v152 尚未保存同期的相机预绘制和方向光圆盘字段。
        bool uses_premerge_map_layout() const {
            return document_version >= 116 && document_version <= 152 && (legacy_map_layout || document_version >= 118);
        }
        /** @brief 源轴、全景天空及附加光源的实际版本。 */
        std::uint32_t geometry_document_version() const {
            return document_version >= 40 && document_version < 83 && (legacy_map_layout || document_version > 50)
                ? 39 : document_version;
        }
        template<class... T> bool operator()(diagnostics::Failure &operation_failure, T &...value) {
            return (read(value, operation_failure) && ...);
        }
        std::shared_ptr<const asset::ISourceLease> lease() const {
            return source_lease;
        }
        bool raw(std::span<std::byte> output, diagnostics::Failure &operation_failure) {
            if (output.size() > this->end - position) {
                operation_failure = invalid(
                    qcodex::localization::message("message.document-codec.preview_document_value_exceeds_its_payload"));
                return false;
            }
            auto data = output;
            while (!data.empty()) {
                if ((this->stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (position < buffer_start || position >= buffer_start + buffered) {
                    if (data.size() >= buffer.size()) {
                        if (!this->file.read_into(position, data, operation_failure, this->stop)) {
                            return false;
                        }

                        position += data.size();
                        data = {};
                        break;
                    }
                    buffer_start = position;
                    buffered = static_cast<std::size_t>((std::min)(std::uint64_t(buffer.size()), this->end - position));
                    if (!this->file.read_into(
                            position, std::span(buffer).first(buffered), operation_failure, this->stop)) {
                        return false;
                    }
                }
                const auto at = static_cast<std::size_t>(position - buffer_start);
                const auto n = (std::min)(data.size(), buffered - at);
                std::memcpy(data.data(), buffer.data() + at, n);
                position += n;
                data = data.subspan(n);
            }
            return this->hash.append(output, operation_failure, this->stop);
        }
        bool finish(std::pair<std::uint64_t, std::string> &operation_output, diagnostics::Failure &operation_failure) {
            if (position != this->end) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.document-codec.preview_document_has_trailing_payload_values"));
                return false;
            }
            std::string digest;
            if (!this->hash.finish(digest, operation_failure, this->stop)) {
                return false;
            }
            std::array<std::byte, 64> footer{};
            if (!this->file.read_into(this->end, footer, operation_failure, this->stop)) {
                return false;
            }

            if (std::memcmp(footer.data(), digest.data(), footer.size())) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.document-codec.preview_document_digest_does_not_match_its_values"));
                return false;
            }
            if (!this->file.verify(operation_failure)) {
                return false;
            }

            operation_output = std::pair{this->end + 64, digest};
            return true;
        }

    private:
        bool count(std::size_t &operation_output, diagnostics::Failure &operation_failure, std::size_t minimum = 1) {
            std::uint64_t n = 0;
            if (!read(n, operation_failure)) {
                return false;
            }

            if (n > (std::numeric_limits<std::size_t>::max)() || (minimum && n > (this->end - position) / minimum)) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.document-codec.preview_document_collection_count_exceeds_its_payload"));
                return false;
            }
            operation_output = static_cast<std::size_t>(n);
            return true;
        }
        template<class T> bool read(T &value, diagnostics::Failure &operation_failure) {
            if ((this->stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if constexpr (std::is_same_v<T, bool>) {
                std::uint8_t byte = 0;
                if (!read(byte, operation_failure)) {
                    return false;
                }

                if (byte > 1) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.document-codec.preview_document_boolean_is_invalid"));
                    return false;
                }
                value = byte != 0;
            } else if constexpr (std::is_enum_v<T>) {
                std::uint64_t raw_value = 0;
                if (!read(raw_value, operation_failure)) {
                    return false;
                }

                using U = std::underlying_type_t<T>;
                if constexpr (std::is_signed_v<U>) {
                    const auto n = std::bit_cast<std::int64_t>(raw_value);
                    if (n < (std::numeric_limits<U>::min)() || n > (std::numeric_limits<U>::max)()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.document-codec.preview_document_enum_is_out_of_range"));
                        return false;
                    }
                    value = static_cast<T>(static_cast<U>(n));
                } else {
                    if (raw_value > (std::numeric_limits<U>::max)()) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.document-codec.preview_document_enum_is_out_of_range"));
                        return false;
                    }
                    value = static_cast<T>(static_cast<U>(raw_value));
                }
            } else if constexpr (std::is_arithmetic_v<T>) {
                if (!raw(std::as_writable_bytes(std::span(&value, 1)), operation_failure)) {
                    return false;
                }
            } else if constexpr (std::is_same_v<T, std::monostate>) {
            } else {
                return fields(*this, value, operation_failure);
            }
            return true;
        }
        bool read(localization::Text &value, diagnostics::Failure &failure) {
            std::variant<std::string, localization::Message, localization::TextSequence> wire;
            if (!read(wire, failure)) {
                return false;
            }
            std::visit([&](auto &text) {
                value = localization::Text(std::move(text));
            }, wire);
            return true;
        }
        bool read(std::string &value, diagnostics::Failure &operation_failure) {
            std::size_t n;
            if (!count(n, operation_failure)) {
                return false;
            }
            value.resize(n);
            return raw(std::as_writable_bytes(std::span(value.data(), value.size())), operation_failure);
        }
        bool read(std::filesystem::path &value, diagnostics::Failure &operation_failure) {
            std::string text;
            if (!read(text, operation_failure)) {
                return false;
            }

            std::filesystem::path path;
            if (!io::decode_path(text, path, operation_failure)) {
                return false;
            }
            value = std::move(path);
            return true;
        }
        template<class T, std::size_t N> bool read(std::array<T, N> &value, diagnostics::Failure &operation_failure) {
            if constexpr (Packed<T>::value) {
                if (!raw(std::as_writable_bytes(std::span(value)), operation_failure)) {
                    return false;
                }
            } else {
                for (auto &item : value) {
                    if (!read(item, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        template<class T> bool read(std::vector<T> &value, diagnostics::Failure &operation_failure) {
            std::size_t n;
            if (!count(n, operation_failure, Packed<T>::value ? sizeof(T) : 1)) {
                return false;
            }
            if (n > value.max_size()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.document-codec.preview_document_vector_is_too_large"));
                return false;
            }
            if constexpr (Packed<T>::value) {
                value.resize(n);
                if (!raw(std::as_writable_bytes(std::span(value)), operation_failure)) {
                    return false;
                }
            } else if (has_overlapping_layouts(document_version)) {
                // 在重用版本号的旧归档中，验证元素后再增长容器，避免把另一布局的值当成整表容量。
                value.clear();
                value.reserve((std::min)(n, std::size_t(4096)));
                for (std::size_t i = 0; i < n; ++i) {
                    if (!read(value.emplace_back(), operation_failure)) {
                        return false;
                    }
                }
            } else {
                value.resize(n);
                for (auto &item : value) {
                    if (!read(item, operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
        template<class T> bool read(std::optional<T> &value, diagnostics::Failure &operation_failure) {
            bool present = false;
            if (!read(present, operation_failure)) {
                return false;
            }

            if (present) {
                value.emplace();
                if (!read(*value, operation_failure)) {
                    return false;
                }

            } else {
                value.reset();
            }
            return true;
        }
        template<std::size_t I = 0, class... T>
        bool alternative(std::size_t index, std::variant<T...> &value, diagnostics::Failure &operation_failure) {
            if constexpr (I < sizeof...(T)) {
                if (index == I) {
                    value.template emplace<I>();
                    if (!read(std::get<I>(value), operation_failure)) {
                        return false;
                    }

                } else if (!alternative<I + 1>(index, value, operation_failure)) {
                    return false;
                }
            } else {
                operation_failure = invalid(
                    qcodex::localization::message("message.document-codec.preview_document_variant_is_unknown"));
                return false;
            }
            return true;
        }
        template<class... T> bool read(std::variant<T...> &value, diagnostics::Failure &operation_failure) {
            std::uint64_t index = 0;
            if (!read(index, operation_failure)) {
                return false;
            }

            if (index >= sizeof...(T)) {
                operation_failure = invalid(
                    qcodex::localization::message("message.document-codec.preview_document_variant_is_unknown"));
                return false;
            }
            return alternative(static_cast<std::size_t>(index), value, operation_failure);
        }
        template<class K, class V, class C, class A>
        bool read(std::map<K, V, C, A> &value, diagnostics::Failure &operation_failure) {
            std::size_t n;
            if (!count(n, operation_failure)) {
                return false;
            }
            for (std::size_t i = 0; i < n; ++i) {
                K key{};
                V item{};
                if (!(*this)(operation_failure, key, item)) {
                    return false;
                }

                if (!value.emplace(std::move(key), std::move(item)).second) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.document-codec.preview_document_map_contains_a_duplicate_key"));
                    return false;
                }
            }
            return true;
        }
        struct Node {
            std::type_index type{typeid(void)};
            std::shared_ptr<void> value;
            bool complete = false;
        };
        template<class T> bool read(std::shared_ptr<T> &value, diagnostics::Failure &operation_failure) {
            std::uint64_t id = 0;
            if (!read(id, operation_failure)) {
                return false;
            }

            if (!id) {
                value.reset();
                return true;
            }
            bool fresh = false;
            if (!read(fresh, operation_failure)) {
                return false;
            }

            using Mutable = std::remove_const_t<T>;
            if (!fresh) {
                const auto found = objects.find(id);
                if (found == objects.end() || !found->second.complete ||
                    found->second.type != std::type_index(typeid(Mutable))) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.document-codec.preview_document_shared_reference_is_invalid"));
                    return false;
                }
                value = std::static_pointer_cast<Mutable>(found->second.value);
                return true;
            }
            if (objects.contains(id)) {
                operation_failure = invalid(
                    qcodex::localization::message("message.document-codec.preview_document_object_id_is_duplicated"));
                return false;
            }
            auto node = std::make_shared<Mutable>();
            objects.emplace(id, Node{typeid(Mutable), node, false});
            if (!read(*node, operation_failure)) {
                return false;
            }

            objects.at(id).complete = true;
            value = std::move(node);
            return true;
        }

        bool read(glz::generic_sorted_u64 &value, diagnostics::Failure &operation_failure) {
            using Json = glz::generic_sorted_u64;
            std::uint8_t kind = 0;
            if (!read(kind, operation_failure)) {
                return false;
            }

            switch (kind) {
            case 0:
                value = nullptr;
                break;
            case 1: {
                bool v = false;
                if (!read(v, operation_failure)) {
                    return false;
                }

                value = v;
                break;
            }
            case 2: {
                std::int64_t v = 0;
                if (!read(v, operation_failure)) {
                    return false;
                }

                value = v;
                break;
            }
            case 3: {
                std::uint64_t v = 0;
                if (!read(v, operation_failure)) {
                    return false;
                }

                value = v;
                break;
            }
            case 4: {
                double v = 0;
                if (!read(v, operation_failure)) {
                    return false;
                }

                value = v;
                break;
            }
            case 5: {
                std::string v;
                if (!read(v, operation_failure)) {
                    return false;
                }

                value = std::move(v);
                break;
            }
            case 6: {
                std::size_t n;
                if (!count(n, operation_failure)) {
                    return false;
                }
                value = Json::array_t{};
                auto &array = value.get_array();
                array.reserve(n);
                for (std::size_t i = 0; i < n; ++i) {
                    Json v;
                    if (!read(v, operation_failure)) {
                        return false;
                    }

                    array.push_back(std::move(v));
                }
                break;
            }
            case 7: {
                std::size_t n;
                if (!count(n, operation_failure)) {
                    return false;
                }
                value = Json::object_t{};
                auto &object = value.get_object();
                for (std::size_t i = 0; i < n; ++i) {
                    std::string k;
                    Json v;
                    if (!(*this)(operation_failure, k, v)) {
                        return false;
                    }

                    if (!object.emplace(std::move(k), std::move(v)).second) {
                        operation_failure = invalid(qcodex::localization::message(
                            "message.document-codec.preview_document_json_has_a_duplicate_key"));
                        return false;
                    }
                }
                break;
            }

            default: {
                operation_failure = invalid(
                    qcodex::localization::message("message.document-codec.preview_document_json_type_is_unknown"));
                return false;
            }
            }
            return true;
        }
        const io::ReadOnlyFile &file;
        std::shared_ptr<const asset::ISourceLease> source_lease;
        std::stop_token stop;
        crypto::Sha256 hash;
        std::uint64_t position = 0, end = 0, buffer_start = 0;
        std::size_t buffered = 0;
        std::array<std::byte, 64 * 1024> buffer{};
        std::map<std::uint64_t, Node> objects;
    };
} // namespace qcodex::preview::document_detail

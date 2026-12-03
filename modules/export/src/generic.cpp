#include <qcodex/localization/message.hpp>
// Full-body TXT, JSON and BIN export.
#include "generic.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>
#include <algorithm>
#include <cstring>
#include <glaze/json/prettify.hpp>
#include <glaze/json/minify.hpp>
#include <ostream>

namespace qcodex::exporting::json_output {
    struct PrettyOptions : glz::opts {
        std::uint8_t indentation_width = 2;
    };
}
namespace qcodex::exporting {
    namespace {
        // Bounded output buffering also gives streamed JSON a cancellable write path.
        class FileBuffer final : public std::streambuf {
        public:
            FileBuffer(detail::NewFile &file, std::stop_token stop) : file(file), stop(stop) {
                setp(this->buffer.data(), this->buffer.data() + this->buffer.size());
            }
            const auto &failure() const {
                return write_failure;
            }

        private:
            bool flush() {
                if (write_failure) {
                    return false;
                }
                if (const auto count = pptr() - pbase()) {
                    if ((this->stop).stop_requested()) {
                        write_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (diagnostics::Failure failure;
                        !this->file.write({pbase(), static_cast<std::size_t>(count)}, failure)) {
                        write_failure = std::move(failure);
                        return false;
                    }
                    setp(this->buffer.data(), this->buffer.data() + this->buffer.size());
                }
                return true;
            }
            int sync() override {
                return flush() ? 0 : -1;
            }
            int_type overflow(int_type value) override {
                if (!flush()) {
                    return traits_type::eof();
                }
                if (!traits_type::eq_int_type(value, traits_type::eof())) {
                    *pptr() = traits_type::to_char_type(value);
                    pbump(1);
                }
                return traits_type::not_eof(value);
            }
            std::streamsize xsputn(const char *data, std::streamsize count) override {
                const auto total = count;
                while (count > 0) {
                    if (pptr() == epptr() && !flush()) {
                        return total - count;
                    }
                    const auto size = (std::min)(count, static_cast<std::streamsize>(epptr() - pptr()));
                    std::memcpy(pptr(), data, static_cast<std::size_t>(size));
                    pbump(static_cast<int>(size));
                    data += size;
                    count -= size;
                }
                return total;
            }
            detail::NewFile &file;
            std::stop_token stop;
            std::array<char, 65536> buffer{};
            std::optional<diagnostics::Failure> write_failure;
        };
        class RangeBuffer final : public std::streambuf {
        public:
            RangeBuffer(asset::SourceByteRange range, std::span<const std::uint8_t> bytes) : range(std::move(range)) {
                if (bytes.empty()) {
                    setg(nullptr, nullptr, nullptr);
                } else {
                    auto *begin = reinterpret_cast<char *>(const_cast<std::uint8_t *>(bytes.data()));
                    setg(begin, begin, begin + bytes.size());
                }
            }

        private:
            asset::SourceByteRange range;
        };
        class RangeStream final : public std::istream {
        public:
            RangeStream(asset::SourceByteRange range, std::span<const std::uint8_t> bytes)
                : std::istream(nullptr), buffer(std::move(range), bytes) {
                rdbuf(&this->buffer);
            }

        private:
            RangeBuffer buffer;
        };
        class RoutedOutput final : public ExportOutput {
        public:
            RoutedOutput(detail::Transaction &transaction,
                std::filesystem::path path,
                std::string_view role,
                std::string metadata)
                : transaction(transaction), path(std::move(path)), role(role), metadata(std::move(metadata)) {}
            bool reserve(const std::filesystem::path &,
                std::filesystem::path &operation_output,
                diagnostics::Failure &operation_failure) override {
                return this->transaction.reserve(this->path, operation_output, operation_failure);
            }
            bool record(const std::filesystem::path &,
                std::string_view,
                diagnostics::Failure &operation_failure,
                std::string) override {
                return this->transaction.record(this->path, this->role, operation_failure, std::move(this->metadata));
            }

        private:
            detail::Transaction &transaction;
            std::filesystem::path path;
            std::string role;
            std::string metadata;
        };
    } // namespace
    namespace {
        bool write_body(const TextPayload *text,
            const StructuredPayload *structured,
            const BinaryPayload *binary,
            bool pretty,
            ExportOutput &output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            if ((structured && !structured->json_text) || (binary && !binary->open)) {
                operation_failure = detail::invalid("Complete body payload is unavailable");
                return false;
            }
            const std::filesystem::path relative = text ? L"text.txt" : structured ? L"data.json" : L"data.bin";
            std::filesystem::path path;
            if (!output.reserve(relative, path, operation_failure)) {
                return false;
            }
            std::unique_ptr<qcodex::exporting::detail::NewFile> file_owner;
            if (!detail::NewFile::open(std::move(path), file_owner, operation_failure)) {
                return false;
            }
            auto &file = *file_owner;
            if (binary) {
                std::unique_ptr<std::istream> source;
                if (!binary->open(source, operation_failure)) {
                    return false;
                }
                if (!source || !source->good()) {
                    operation_failure = diagnostics::Failure{
                        "io_error", qcodex::localization::message("message.generic.could_not_open_binary_source")};
                    return false;
                }
                std::array<char, 65536> bytes{};
                std::uint64_t total = 0;
                for (;;) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    try {
                        source->read(bytes.data(), bytes.size());
                    } catch (const std::ios_base::failure &error) {
                        operation_failure = diagnostics::Failure{"export_io", error.what()};
                        return false;
                    }
                    const auto count = static_cast<std::uint64_t>(source->gcount());
                    if (count > binary->declared_bytes - total) {
                        operation_failure = detail::invalid(
                            qcodex::localization::message("message.generic.binary_stream_exceeds_its_declared_length"));
                        return false;
                    }
                    if (count) {
                        if (!file.write({bytes.data(), static_cast<std::size_t>(count)}, operation_failure)) {
                            return false;
                        }

                        total += count;
                    }
                    if (source->bad() || (!source->eof() && source->fail())) {
                        operation_failure = diagnostics::Failure{
                            "io_error", qcodex::localization::message("message.generic.could_not_read_binary_stream")};
                        return false;
                    }
                    if (source->eof()) {
                        break;
                    }
                }
                if (total != binary->declared_bytes) {
                    operation_failure =
                        detail::invalid(qcodex::localization::message("message.generic.binary_stream_truncated"));
                    return false;
                }
            } else {
                FileBuffer buffer(file, stop);
                std::ostream stream(&buffer);
                if (text) {
                    stream.write(text->text.data(), static_cast<std::streamsize>(text->text.size()));
                } else {
                    const auto &source = *structured->json_text;
                    if (const auto error = glz::validate_json(source); error) {
                        operation_failure = {"invalid_export", glz::format_error(error, source)};
                        return false;
                    }
                    std::string formatted;
                    if (pretty) {
                        if (const auto error = glz::prettify_json<json_output::PrettyOptions{}>(source, formatted);
                            error) {
                            operation_failure = {"invalid_export", glz::format_error(error, source)};
                            return false;
                        }
                    } else {
                        auto compact_input = source;
                        if (const auto error = glz::minify_json(compact_input, formatted); error) {
                            operation_failure = {"invalid_export", glz::format_error(error, source)};
                            return false;
                        }
                    }
                    stream.write(formatted.data(), static_cast<std::streamsize>(formatted.size()));
                }
                stream.flush();
                if (buffer.failure()) {
                    operation_failure = *buffer.failure();
                    return false;
                }
                if (!stream.good()) {
                    operation_failure = diagnostics::Failure{
                        "export_io", localization::message("message.generic.could_not_read_binary_stream")};
                    return false;
                }
            }
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!file.sync(operation_failure)) {
                return false;
            }

            if (!file.close(operation_failure)) {
                return false;
            }

            std::string metadata = "null";
            if (text) {
                if (!detail::encode_json_record(
                        glz::obj{"encoding", "utf-8", "bom", false}, metadata, operation_failure)) {
                    return false;
                }
            } else if (binary) {
                if (!detail::encode_json_record(
                        glz::obj{"representation", binary->representation, "declared_bytes", binary->declared_bytes},
                        metadata,
                        operation_failure)) {
                    return false;
                }
            }
            return output.record(relative, "primary", operation_failure, std::move(metadata));
        }
    } // namespace
    namespace detail {
        bool encode_text(Transaction &transaction,
            const std::filesystem::path &path,
            std::string_view role,
            std::string text,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            RoutedOutput output(transaction, path, role, "null");
            const TextPayload payload{std::move(text)};
            return write_body(&payload, nullptr, nullptr, false, output, operation_failure, stop);
        }

        bool encode_json(Transaction &transaction,
            const std::filesystem::path &path,
            std::string_view role,
            std::string json_text,
            bool pretty,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            RoutedOutput output(transaction, path, role, "null");
            const StructuredPayload payload{std::make_shared<const std::string>(std::move(json_text))};
            return write_body(nullptr, &payload, nullptr, pretty, output, operation_failure, stop);
        }
        bool encode_binary_payload(const BinaryPayload &payload,
            Transaction &transaction,
            const std::filesystem::path &path,
            std::string_view role,
            std::string metadata,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            RoutedOutput output(transaction, path, role, std::move(metadata));
            return write_body(nullptr, nullptr, &payload, false, output, failure, stop);
        }

        bool encode_binary(Transaction &transaction,
            const std::filesystem::path &path,
            std::string_view role,
            asset::SourceByteRange bytes,
            std::string metadata_json,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            BinaryPayload source{bytes.length,
                "provider-declared-bytes",
                [bytes = std::move(bytes)](
                    std::unique_ptr<std::istream> &operation_output, diagnostics::Failure &operation_failure) {
                std::span<const std::uint8_t> view;
                if (!bytes.bytes(view, operation_failure)) {
                    return false;
                }
                operation_output = std::unique_ptr<std::istream>(std::make_unique<RangeStream>(bytes, view));
                return true;
            }};
            return encode_binary_payload(
                source, transaction, path, role, std::move(metadata_json), operation_failure, stop);
        }
    } // namespace detail
} // namespace qcodex::exporting

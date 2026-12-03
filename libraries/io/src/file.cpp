#include <qcodex/io/file.hpp>
#include <qcodex/io/writable_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
namespace qcodex::io {
    bool load_file(const ReadOnlyFile &file,
        std::vector<std::byte> &output,
        diagnostics::Failure &failure,
        std::uint64_t maximum_bytes,
        std::stop_token cancel) {
        const auto size = file.opened_observation().size;
        if (size > maximum_bytes || size > output.max_size()) {
            failure = {"file_too_large", "File exceeds the whole-file byte limit"};
            return false;
        }
        std::vector<std::byte> bytes;
        if (!file.read_bytes(0, static_cast<std::size_t>(size), bytes, failure, cancel) || !file.verify(failure)) {
            return false;
        }
        output = std::move(bytes);
        return true;
    }
    bool load_file(const std::filesystem::path &path,
        std::vector<std::byte> &output,
        diagnostics::Failure &failure,
        std::uint64_t maximum_bytes,
        std::stop_token cancel) {
        ReadOnlyFile file;
        return ReadOnlyFile::open(path, file, failure) && load_file(file, output, failure, maximum_bytes, cancel);
    }
    bool load_text_utf8(const ReadOnlyFile &file,
        std::string &output,
        diagnostics::Failure &failure,
        std::uint64_t maximum_bytes,
        std::stop_token cancel) {
        std::vector<std::byte> bytes;
        if (!load_file(file,
                bytes,
                failure,
                (std::min)(maximum_bytes, static_cast<std::uint64_t>(output.max_size())),
                cancel)) {
            return false;
        }
        std::string text(bytes.size(), '\0');
        std::copy(bytes.begin(), bytes.end(), reinterpret_cast<std::byte *>(text.data()));
        if (text.starts_with("\xef\xbb\xbf")) {
            text.erase(0, 3);
        }
        if (!valid_utf8(text)) {
            failure = {"invalid_utf8", "File is not valid UTF-8 text"};
            return false;
        }
        output = std::move(text);
        return true;
    }
    bool load_text_utf8(const std::filesystem::path &path,
        std::string &output,
        diagnostics::Failure &failure,
        std::uint64_t maximum_bytes,
        std::stop_token cancel) {
        ReadOnlyFile file;
        return ReadOnlyFile::open(path, file, failure) && load_text_utf8(file, output, failure, maximum_bytes, cancel);
    }
    bool save_file(const std::filesystem::path &path,
        std::span<const std::byte> bytes,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        WritableFile file;
        return WritableFile::open(path, FileCreation::create_always, file, failure) &&
            file.write_at(0, bytes, failure, cancel) && file.close(failure);
    }
    bool save_text_utf8(const std::filesystem::path &path,
        std::string_view text,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (!valid_utf8(text)) {
            failure = {"invalid_utf8", "Text is not valid UTF-8"};
            return false;
        }
        return save_file(path, std::as_bytes(std::span(text)), failure, cancel);
    }
    bool read_blocks(const ReadOnlyFile &file,
        std::uint64_t offset,
        std::uint64_t size,
        std::span<std::byte> scratch,
        const BlockConsumer &consume,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (scratch.empty() || offset > file.opened_observation().size ||
            size > file.opened_observation().size - offset) {
            failure = {"file_range", "Block buffer must be nonempty and range must be within the opened file"};
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        while (size) {
            const auto count = static_cast<std::size_t>((std::min)(size, static_cast<std::uint64_t>(scratch.size())));
            const auto block = scratch.first(count);
            if (!file.read_into(offset, block, failure, cancel) || !consume(offset, block, failure)) {
                return false;
            }
            offset += count;
            size -= count;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }
}

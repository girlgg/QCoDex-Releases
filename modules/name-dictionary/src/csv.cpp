#include <qcodex/localization/message.hpp>
#include "input.hpp"
#include <qcodex/crypto/sha1.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <algorithm>
#include <glaze/csv.hpp>

namespace qcodex::names::detail {
    namespace {
        struct Reader {
            const io::ReadOnlyFile &file;
            std::stop_token cancel;
            std::optional<crypto::Sha1> hash;
            std::vector<std::byte> buffer;
            std::size_t window_bytes = 65536;
            std::size_t at = 0;
            std::uint64_t offset = 0, size;
            Reader(const io::ReadOnlyFile &source, std::stop_token stop)
                : file(source), cancel(stop), size(file.opened_observation().size) {}
            bool initialize(diagnostics::Failure &failure) {
                if (!crypto::Sha1::open(hash.emplace(), failure)) {
                    return false;
                }
                auto frame = std::format("blob {}", size);
                frame.push_back('\0');
                return hash->append(std::as_bytes(std::span(frame)), failure, cancel);
            }
            bool get(int &operation_output, diagnostics::Failure &operation_failure) {
                if (at == buffer.size()) {
                    if (offset == size) {
                        operation_output = -1;
                        return true;
                    }
                    std::vector<std::byte> bytes;
                    if (!file.read_bytes(offset,
                            static_cast<std::size_t>((std::min)(size - offset, std::uint64_t(window_bytes))),
                            bytes,
                            operation_failure,
                            cancel)) {
                        return false;
                    }
                    buffer = std::move(bytes);
                    offset += buffer.size();
                    at = 0;
                    if (hash && !hash->append(buffer, operation_failure, cancel)) {
                        return false;
                    }
                }
                operation_output = std::to_integer<unsigned char>(buffer[at++]);
                return true;
            }
            bool finish(std::string &operation_output, diagnostics::Failure &operation_failure) {
                if (!file.verify(operation_failure)) {
                    return false;
                }

                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                return !hash || hash->finish(operation_output, operation_failure, cancel);
            }
        };
        bool whitespace(wchar_t c) {
            return c == 32 || (c >= 9 && c <= 13) || c == 0x85 || c == 0xa0 || c == 0x1680 ||
                (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
        }
    } // namespace
    bool fingerprint(const io::ReadOnlyFile &file,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        Reader reader(file, cancel);
        if (!reader.initialize(operation_failure)) {
            return false;
        }
        while (reader.offset < reader.size) {
            std::vector<std::byte> bytes;
            if (!file.read_bytes(reader.offset,
                    static_cast<std::size_t>((std::min)(reader.size - reader.offset, std::uint64_t{65536})),
                    bytes,
                    operation_failure,
                    cancel)) {
                return false;
            }
            reader.buffer = std::move(bytes);
            reader.offset += reader.buffer.size();
            if (!reader.hash->append(reader.buffer, operation_failure, cancel)) {
                return false;
            }
        }
        return reader.finish(operation_output, operation_failure);
    }
    bool valid_name(std::string_view name, bool &operation_output, diagnostics::Failure &operation_failure) {
        if (name.empty() || name.size() > 4096) {
            operation_output = false;
            return true;
        }
        std::wstring text;
        if (!io::decode_utf8(name, text, operation_failure)) {
            return false;
        }
        operation_output = !std::ranges::all_of(text, whitespace) && !std::ranges::any_of(text, [](wchar_t c) {
            return c < 32 || (c >= 127 && c <= 159);
        });
        return true;
    }

    bool read_csv(const io::ReadOnlyFile &file,
        const std::shared_ptr<memory::Budget> &cpu,
        bool verify_blob,
        CsvResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const CsvRow &publish) {
        memory::Lease workspace;
        Reader reader(file, cancel);
        if (verify_blob && !reader.initialize(operation_failure)) {
            return false;
        }
        if (!cpu->reserve(cpu->policy().batch, workspace, operation_failure)) {
            return false;
        }
        workspace.observe(workspace.bytes(), true);
        reader.window_bytes = std::max<std::size_t>(1, workspace.bytes() / 8);
        CsvResult result;
        // Glaze CSV 没有跨窗口 refill。此处仅收集一个完整逻辑记录，保留引号内换行；
        // 字段解析、双引号解码和语法检查由 Glaze 完成，仅在核对 Git blob 时计算原始输入摘要。
        enum class Boundary {
            field_start,
            unquoted,
            quoted,
            after_quote
        };
        Boundary boundary = Boundary::field_start;
        std::string record;
        bool after_cr = false;
        const auto finish_record = [&](diagnostics::Failure &failure) -> bool {
            if (record.empty()) {
                return true;
            }
            std::vector<std::vector<std::string>> rows;
            if (const auto error = glz::read<glz::opts_csv{.use_headers = false}>(rows, record)) {
                failure = {"invalid_name_csv", glz::format_error(error, record)};
                return false;
            }
            if (rows.size() != 1) {
                failure = {"invalid_name_csv", "Expected one complete CSV record"};
                return false;
            }
            for (const auto &field : rows.front()) {
                std::wstring validated;
                if (!io::decode_utf8(field, validated, failure)) {
                    return false;
                }
            }
            ++result.rows;
            if (!publish(std::move(rows.front()), failure)) {
                return false;
            }
            record.clear();
            boundary = Boundary::field_start;
            return true;
        };
        std::vector<int> initial;
        for (int n = 0; n < 3; ++n) {
            int c;
            if (!reader.get(c, operation_failure)) {
                return false;
            }
            if (c < 0) {
                break;
            }
            initial.push_back(c);
        }
        if (initial == std::vector<int>{0xef, 0xbb, 0xbf}) {
            initial.clear();
        }
        std::size_t initial_at = 0;
        for (;;) {
            int value;
            if (initial_at < initial.size()) {
                value = initial[initial_at++];
            } else {
                int next;
                if (!reader.get(next, operation_failure)) {
                    return false;
                }
                value = next;
            }
            if (value < 0) {
                if (!finish_record(operation_failure)) {
                    return false;
                }
                break;
            }
            const auto c = static_cast<char>(value);
            if (after_cr) {
                after_cr = false;
                if (c == '\n') {
                    continue;
                }
            }
            if (boundary != Boundary::quoted && (c == '\n' || c == '\r')) {
                if (!finish_record(operation_failure)) {
                    return false;
                }
                after_cr = c == '\r';
                continue;
            }
            if (record.size() >= workspace.bytes() / 8) {
                if (!cpu->grow(
                        workspace, std::max(workspace.bytes() * 2, (record.size() + 1) * 8), operation_failure)) {
                    return false;
                }
                workspace.observe(workspace.bytes(), true);
            }
            record += c;
            if (boundary == Boundary::quoted) {
                if (c == '"') {
                    boundary = Boundary::after_quote;
                }
            } else if (boundary == Boundary::after_quote && c == '"') {
                boundary = Boundary::quoted;
            } else if (c == ',') {
                boundary = Boundary::field_start;
            } else if (boundary == Boundary::field_start && c == '"') {
                boundary = Boundary::quoted;
            } else {
                boundary = Boundary::unquoted;
            }
        }
        std::string blob;
        if (!reader.finish(blob, operation_failure)) {
            return false;
        }
        result.blob = std::move(blob);
        operation_output = std::move(result);
        return true;
    }
    bool is_sha(std::string_view value) {
        return value.size() == 40 && std::ranges::all_of(value, [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        });
    }
    bool validate_source(const Source &source, diagnostics::Failure &operation_failure) {
        const auto slash = source.repository.find('/');
        const auto part = [](std::string_view value) {
            return !value.empty() && value.size() <= 100 && value.find("..") == std::string_view::npos &&
                std::ranges::all_of(value, [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                    c == '_' || c == '.';
            });
        };
        if (slash == std::string::npos || !part(std::string_view(source.repository).substr(0, slash)) ||
            !part(std::string_view(source.repository).substr(slash + 1)) || source.branch.empty() ||
            source.branch.size() > 200 || source.branch.starts_with('/') || source.branch.ends_with('/') ||
            source.branch.find("..") != std::string::npos || !std::ranges::all_of(source.branch, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
                c == '.' || c == '/';
        })) {
            operation_failure = diagnostics::Failure{
                "invalid_name_source", localization::message("message.csv.invalid_repository_or_branch")};
            return false;
        }
        return true;
    }
} // namespace qcodex::names::detail

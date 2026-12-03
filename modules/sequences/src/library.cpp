#include <qcodex/io/file_lock.hpp>
#include <qcodex/sequences/library.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include "document_codec.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <Windows.h>
#include <bcrypt.h>

namespace qcodex::sequence {
    namespace {
        using detail::bytes;
        using detail::id_valid;
        using detail::maximum_bytes;
        constexpr std::string_view extension = ".qcanim";
        constexpr const char *document_error = "invalid_animation_document";
        diagnostics::Failure invalid(localization::Text message) {
            return {document_error, std::move(message)};
        }

        diagnostics::Failure system_failure(DWORD code) {
            const std::error_code error{int(code), std::system_category()};
            return {"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
        }

        bool lower(std::string_view value, std::wstring &operation_output, diagnostics::Failure &operation_failure) {
            std::wstring wide;
            if (!io::decode_utf8(value, wide, operation_failure)) {
                return false;
            }
            const auto count = LCMapStringEx(
                LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, wide.data(), int(wide.size()), nullptr, 0, nullptr, nullptr, 0);
            if (count <= 0) {
                operation_failure = system_failure(GetLastError());
                return false;
            }
            std::wstring out(std::size_t(count), L'\0');
            if (!LCMapStringEx(LOCALE_NAME_INVARIANT,
                    LCMAP_LOWERCASE,
                    wide.data(),
                    int(wide.size()),
                    out.data(),
                    count,
                    nullptr,
                    nullptr,
                    0)) {
                operation_failure = system_failure(GetLastError());
                return false;
            }
            operation_output = std::move(out);
            return true;
        }

        bool read_document(
            const std::filesystem::path &path, Document &output, diagnostics::Failure &failure, std::stop_token stop) {
            const auto attributes = GetFileAttributesW(path.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                failure = system_failure(GetLastError());
                return false;
            }
            if (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) {
                failure = invalid(
                    localization::message("message.library.animation_document_must_be_a_regular_non_linked_file"));
                return false;
            }
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, failure)) {
                return false;
            }
            const auto size = file.opened_observation().size;
            if (size > maximum_bytes) {
                failure = invalid(
                    localization::message("message.library.animation_document_exceeds_the_original_32_mib_limit"));
                return false;
            }
            std::vector<std::byte> data;
            if (!file.read_bytes(0, std::size_t(size), data, failure, stop) || !file.verify(failure)) {
                return false;
            }
            const auto input = std::string_view(reinterpret_cast<const char *>(data.data()), data.size());
            return detail::decode_document(input, output, failure);
        }

        bool new_id(std::string &operation_output, diagnostics::Failure &operation_failure) {
            std::array<UCHAR, 16> bytes{};
            if (BCryptGenRandom(nullptr, bytes.data(), ULONG(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
                operation_failure = diagnostics::Failure{"document_id_failed",
                    localization::message("message.library.could_not_generate_animation_document_id")};
                return false;
            }
            constexpr char hex[] = "0123456789abcdef";
            std::string out = "sequence-";
            for (auto c : bytes) {
                out += hex[c >> 4];
                out += hex[c & 15];
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace

    bool Library::check_root(
        bool create, std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) const {
        std::error_code error;
        auto root = std::filesystem::absolute(this->root, error).lexically_normal();
        if (error) {
            operation_failure =
                diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        for (auto p = root; !p.empty();) {
            const auto attributes = GetFileAttributesW(p.c_str());
            if (attributes == INVALID_FILE_ATTRIBUTES) {
                const auto error = GetLastError();
                if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
                    operation_failure = system_failure(error);
                    return false;
                }
            } else if (!(attributes & FILE_ATTRIBUTE_DIRECTORY) || attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                operation_failure = invalid(localization::message(
                    "message.library.animation_document_directory_cannot_traverse_links_or_regular_files"));
                return false;
            }
            const auto parent = p.parent_path();
            if (parent == p) {
                break;
            }
            p = parent;
        }
        if (create) {
            std::filesystem::create_directories(root, error);
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
        }
        operation_output = std::move(root);
        return true;
    }

    bool Library::path(
        std::string_view id, std::filesystem::path &operation_output, diagnostics::Failure &operation_failure) const {
        if (!id_valid(id, operation_failure)) {
            return false;
        }

        std::filesystem::path root;
        if (!check_root(false, root, operation_failure)) {
            return false;
        }
        std::filesystem::path file;
        if (!io::decode_path(std::string(id) + std::string(extension), file, operation_failure)) {
            return false;
        }
        operation_output = root / file;
        return true;
    }

    bool Library::read(std::string_view id,
        Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::filesystem::path file;
        if (!path(id, file, operation_failure)) {
            return false;
        }
        Document doc;
        if (!read_document(file, doc, operation_failure, stop)) {
            return false;
        }
        if (doc.id != id) {
            operation_failure =
                invalid(localization::message("message.library.document_id_does_not_match_the_filename"));
            return false;
        }
        operation_output = std::move(doc);
        return true;
    }

    bool Library::scan(Scan &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        std::filesystem::path root;
        if (!check_root(false, root, operation_failure)) {
            return false;
        }
        Scan result;
        std::filesystem::file_status status;
        if (!io::query_status(root, status, operation_failure)) {
            return false;
        }
        if (!std::filesystem::exists(status)) {
            operation_output = std::move(result);
            return true;
        }
        std::error_code error;
        std::filesystem::directory_iterator entries(root, error), end;
        if (error) {
            operation_failure =
                diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        for (; entries != end; entries.increment(error)) {
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &entry = *entries;
            if (entry.path().extension() != extension) {
                continue;
            }
            std::string id;
            if (!io::encode_path(entry.path().stem(), id, operation_failure)) {
                return false;
            }
            Document scanned_document;
            diagnostics::Failure doc_failure;
            const bool doc = read(id, scanned_document, doc_failure, stop);
            if (doc) {
                result.documents.push_back(std::move(scanned_document));
            } else {
                if (doc_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = doc_failure;
                    return false;
                }
                std::string file;
                if (!io::encode_path(entry.path().filename(), file, operation_failure)) {
                    return false;
                }
                result.errors.push_back(file + ": " + doc_failure.message);
            }
        }
        if (error) {
            operation_failure =
                diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        std::map<std::string, std::wstring> keys;
        for (const auto &doc : result.documents) {
            std::wstring key;
            if (!lower(doc.name, key, operation_failure)) {
                return false;
            }
            keys.emplace(doc.id, std::move(key));
        }
        std::ranges::sort(result.documents, [&](const auto &a, const auto &b) {
            const auto &x = keys.at(a.id);
            const auto &y = keys.at(b.id);
            return x == y ? a.id < b.id : x < y;
        });
        operation_output = std::move(result);
        return true;
    }

    bool Library::create(std::string title,
        Project project,
        Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::string id;
        if (!new_id(id, operation_failure)) {
            return false;
        }
        std::string name;
        if (!detail::name(title, name, operation_failure)) {
            return false;
        }
        Document doc{std::move(id), std::move(name), std::move(project)};
        std::string data;
        if (!bytes(doc, data, operation_failure)) {
            return false;
        }
        if (std::filesystem::path validated_path; !check_root(true, validated_path, operation_failure)) {
            return false;
        }
        std::filesystem::path file;
        if (!path(doc.id, file, operation_failure)) {
            return false;
        }
        if (!io::publish_new_atomically(
                file, [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
            return write(std::as_bytes(std::span(data.data(), data.size())), stream_failure);
        }, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(doc);
        return true;
    }

    bool Library::replace(const Document &doc, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        std::string data;
        if (!bytes(doc, data, operation_failure)) {
            return false;
        }
        std::filesystem::path file;
        if (!path(doc.id, file, operation_failure)) {
            return false;
        }
        return io::publish_atomically(
            file, std::as_bytes(std::span(data.data(), data.size())), operation_failure, stop);
    }

    bool Library::save(std::string_view id,
        const Project &project,
        Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::filesystem::path file;
        if (!path(id, file, operation_failure)) {
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(file.wstring() + L".lock", lock, operation_failure, stop)) {
            return false;
        }
        Document doc;
        if (!read(id, doc, operation_failure, stop)) {
            return false;
        }
        if (doc.project.identity != project.identity || doc.project.resource_id != project.resource_id) {
            operation_failure =
                invalid(localization::message("message.library.saving_cannot_change_the_document_s_game_identity"));
            return false;
        }
        doc.project = project;
        if (!replace(doc, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(doc);
        return true;
    }

    bool Library::rename(std::string_view id,
        std::string title,
        Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::filesystem::path file;
        if (!path(id, file, operation_failure)) {
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(file.wstring() + L".lock", lock, operation_failure, stop)) {
            return false;
        }
        Document doc;
        if (!read(id, doc, operation_failure, stop)) {
            return false;
        }
        std::string name;
        if (!detail::name(title, name, operation_failure)) {
            return false;
        }
        doc.name = std::move(name);
        if (!replace(doc, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(doc);
        return true;
    }

    bool Library::remove(std::string_view id, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        std::filesystem::path file;
        if (!path(id, file, operation_failure)) {
            return false;
        }
        io::FileLock lock;
        if (!io::FileLock::acquire(file.wstring() + L".lock", lock, operation_failure, stop)) {
            return false;
        }
        if (Document validated_value; !read(id, validated_value, operation_failure, stop)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::error_code error;
        const auto removed = std::filesystem::remove(file, error);
        if (error) {
            operation_failure =
                diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        if (!removed) {
            operation_failure = diagnostics::Failure{
                "document_missing", localization::message("message.library.animation_document_no_longer_exists")};
            return false;
        }
        return true;
    }

    bool read_import(const std::filesystem::path &source,
        Document &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return read_document(source, operation_output, operation_failure, stop);
    }
} // namespace qcodex::sequence

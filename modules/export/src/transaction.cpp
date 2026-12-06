#include <qcodex/crypto/file_digest.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/export/contracts.hpp>
#include "transaction.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <Windows.h>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <format>

namespace qcodex::exporting::detail {
    namespace fs = std::filesystem;
    diagnostics::Failure invalid(localization::Text message) {
        return diagnostics::Failure{"invalid_export", std::move(message)};
    }
    namespace {
        diagnostics::Failure io_failure(localization::Text operation) {
            return diagnostics::Failure{"export_io",
                operation + ": " +
                    io::error_message(std::error_code(static_cast<int>(GetLastError()), std::system_category()))};
        }
        bool within(const fs::path &candidate, const fs::path &root) {
            auto normalized = [](const fs::path &p) {
                auto text = p.native();
                if (text.starts_with(L"\\\\?\\UNC\\")) {
                    text = L"\\\\" + text.substr(8);
                } else if (text.starts_with(L"\\\\?\\")) {
                    text.erase(0, 4);
                }
                return fs::path(text).lexically_normal();
            };
            const auto a = normalized(candidate), b = normalized(root);
            auto at = a.begin();
            for (auto base = b.begin(); base != b.end(); ++base, ++at) {
                if (at == a.end()) {
                    return false;
                }
                const auto x = at->native(), y = base->native();
                if (CompareStringOrdinal(
                        x.data(), static_cast<int>(x.size()), y.data(), static_cast<int>(y.size()), TRUE) !=
                    CSTR_EQUAL) {
                    return false;
                }
            }
            return true;
        }
        bool path_exists(const fs::path &path) {
            fs::path native;
            diagnostics::Failure failure;
            if (!io::win32_file_path(path, native, failure)) {
                return false;
            }
            const auto value = GetFileAttributesW(native.c_str());
            return value != INVALID_FILE_ATTRIBUTES;
        }
        bool tree(const fs::path &root,
            const fs::path &path,
            std::set<fs::path> &files,
            diagnostics::Failure &operation_failure,
            unsigned depth = 0) {
            if (depth > 128 || !within(path, root)) {
                operation_failure = invalid(localization::message(
                    "message.transaction.directory_tree_exceeds_transaction_scope_or_the_original_depth_limit"));
                return false;
            }
            if (!reject_link(path, operation_failure)) {
                return false;
            }

            std::filesystem::file_status status;
            if (!io::query_status(path, status, operation_failure)) {
                return false;
            }
            if (fs::is_directory(status)) {
                fs::path native;
                if (!io::win32_file_path(path, native, operation_failure)) {
                    return false;
                }
                std::error_code error;
                fs::directory_iterator entry(native, error), end;
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "export_io", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
                for (; entry != end; entry.increment(error)) {
                    if (error) {
                        operation_failure = diagnostics::Failure{
                            "export_io", io::error_message(error), diagnostics::FailureKind::error, error};
                        return false;
                    }
                    if (!tree(root, path / entry->path().filename(), files, operation_failure, depth + 1)) {
                        return false;
                    }
                }
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "export_io", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
            } else if (fs::is_regular_file(status)) {
                files.insert(path.lexically_relative(root));
            } else {
                operation_failure =
                    invalid(localization::message("message.transaction.transaction_contains_a_non_regular_file"));
                return false;
            }
            return true;
        }
        void cleanup(const fs::path &root, const fs::path &parent) noexcept {
            if (root.empty() || !within(root, parent) || root == parent) {
                return;
            }
            std::set<fs::path> files;
            if (diagnostics::Failure cleanup_failure; !tree(root, root, files, cleanup_failure)) {
                return;
            }
            fs::path native;
            diagnostics::Failure failure;
            if (io::win32_file_path(root, native, failure)) {
                std::error_code error;
                fs::remove_all(native, error);
            }
        }
        bool reserved(std::string_view value) {
            auto stem = std::string(value.substr(0, value.find('.')));
            for (auto &c : stem) {
                if (c >= 'a' && c <= 'z') {
                    c -= 32;
                }
            }
            constexpr std::array names = {"CON",
                "PRN",
                "AUX",
                "NUL",
                "COM1",
                "COM2",
                "COM3",
                "COM4",
                "COM5",
                "COM6",
                "COM7",
                "COM8",
                "COM9",
                "LPT1",
                "LPT2",
                "LPT3",
                "LPT4",
                "LPT5",
                "LPT6",
                "LPT7",
                "LPT8",
                "LPT9"};
            return std::ranges::find(names, stem) != names.end();
        }
        bool validate_relative(const fs::path &value, diagnostics::Failure &operation_failure) {
            if (value.empty() || value.has_root_name() || value.has_root_directory()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.transaction.output_must_use_a_regular_relative_path_within_the_transaction"));
                return false;
            }
            for (const auto &part : value) {
                const auto text = part.native();
                if (text.empty() || text == L"." || text == L".." || text.back() == L'.' || text.back() == L' ' ||
                    text.find_first_of(L"<>:\"|?*") != std::wstring::npos || text.find(L'\0') != std::wstring::npos) {
                    operation_failure = invalid(
                        qcodex::localization::message("message.transaction.output_path_contains_an_invalid_component"));
                    return false;
                }
            }

            return true;
        }
        bool artifact(const fs::path &root,
            const fs::path &path,
            std::string_view role,
            glz::raw_json metadata,
            ArtifactRecord &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::shared_ptr<io::ReadOnlyFile> *lease = nullptr) {
            if (!reject_link(root / path, operation_failure)) {
                return false;
            }

            auto owner = std::make_shared<io::ReadOnlyFile>();
            auto &file = *owner;
            if (!io::ReadOnlyFile::open(root / path, file, operation_failure)) {
                return false;
            }
            std::string hash;
            if (!crypto::sha256_file(file, hash, operation_failure, stop)) {
                return false;
            }
            if (!file.verify(operation_failure)) {
                return false;
            }

            std::string read_1;
            if (!io::encode_path(path, read_1, operation_failure)) {
                return false;
            }
            if (metadata.str.empty()) {
                metadata.str = "null";
            }
            operation_output = {file.opened_observation().size,
                std::move(metadata),
                std::move(read_1),
                std::string(role),
                std::move(hash)};
            if (lease) {
                *lease = std::move(owner);
            }
            return true;
        }
    } // namespace
    bool lock_output(
        const fs::path &directory, io::FileLock &lock, diagnostics::Failure &failure, std::stop_token stop) {
        fs::path root;
        if (!resolve(directory, root, failure)) {
            return false;
        }
        if (!io::create_directories(root, failure)) {
            return false;
        }
        fs::path verified;
        if (!resolve(root, verified, failure) || !reject_link(root, failure)) {
            return false;
        }
        const auto path = root / L".qcodex-export.lock";
        fs::file_status status;
        if (!io::query_status(path, status, failure)) {
            return false;
        }
        if (fs::exists(status) && !reject_link(path, failure)) {
            return false;
        }
        return io::FileLock::acquire(path, lock, failure, stop);
    }
    bool select_target(
        const ExecuteRequest &request, const ExporterInfo &info, OutputTarget &output, diagnostics::Failure &failure) {
        // Original extraction publishes a provider-owned manifest and relative
        // blocks. Each asset needs its own root, including in flat batch exports.
        const bool directory_output = request.individual_directory || info.format == "original";
        std::string stem;
        if (!safe_name(request.stem, stem, failure)) {
            return false;
        }
        const auto candidate = [&](const std::string &name, fs::path &path) {
            fs::path relative;
            if (!io::decode_path(directory_output ? name : name + "." + info.format, relative, failure)) {
                return false;
            }
            path = request.output / relative;
            return true;
        };
        const auto occupied = [&](const std::string &name, bool &exists) {
            fs::path path;
            if (!candidate(name, path)) {
                return false;
            }
            fs::file_status status;
            if (!io::query_status(path, status, failure)) {
                return false;
            }
            exists = fs::exists(status);
            if (!exists && info.numbered_lods && !directory_output) {
                for (unsigned lod = 0; lod < 32; ++lod) {
                    fs::path relative;
                    if (!io::decode_path(name + "_lod" + std::to_string(lod) + "." + info.format, relative, failure) ||
                        !io::query_status(request.output / relative, status, failure)) {
                        return false;
                    }
                    if (fs::exists(status)) {
                        exists = true;
                        break;
                    }
                }
            }
            return true;
        };
        bool exists;
        if (!occupied(stem, exists)) {
            return false;
        }
        if (exists && request.settings.existing == ExistingFiles::error) {
            failure = {"output_exists", localization::message("message.service.target_output_already_exists")};
            return false;
        }
        if (exists && request.settings.existing == ExistingFiles::rename) {
            const auto base = stem;
            for (std::uint64_t n = 2; exists; ++n) {
                if (info.contract == "qcodex.animation") {
                    std::string letters;
                    for (auto copy = n - 2; copy; copy = (copy - 1) / 26) {
                        letters.insert(letters.begin(), static_cast<char>('a' + (copy - 1) % 26));
                    }
                    stem = base + "_copy";
                    if (!letters.empty()) {
                        stem += "_" + letters;
                    }
                } else {
                    stem = base + "_" + std::to_string(n);
                }
                if (!occupied(stem, exists)) {
                    return false;
                }
            }
        }
        OutputTarget target;
        target.stem = std::move(stem);
        target.skipped = exists && request.settings.existing == ExistingFiles::skip;
        if (!candidate(target.stem, target.primary)) {
            return false;
        }
        target.destination = directory_output ? target.primary : request.output;
        output = std::move(target);
        return true;
    }
    bool Transaction::observe_artifact(const fs::path &base,
        const fs::path &relative,
        std::string_view role,
        glz::raw_json metadata,
        ArtifactRecord &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        const auto path = base / relative;
        if (const auto found = observations.find(path); found != observations.end()) {
            if (!reject_link(path, failure) || !found->second.lease->verify(failure)) {
                return false;
            }
            output = found->second.record;
            output.role = role;
            output.metadata = metadata.str.empty() ? glz::raw_json{"null"} : std::move(metadata);
            return true;
        }
        ObservedArtifact observed;
        if (!artifact(base, relative, role, std::move(metadata), observed.record, failure, cancel, &observed.lease)) {
            return false;
        }
        output = observed.record;
        observations.emplace(path, std::move(observed));
        return true;
    }
    bool random_id(std::string &operation_output, diagnostics::Failure &operation_failure) {
        GUID guid{};
        if (FAILED(CoCreateGuid(&guid))) {
            operation_failure = diagnostics::Failure{"export_io",
                qcodex::localization::message("message.transaction.could_not_generate_export_staging_identity")};
            return false;
        }
        constexpr char hex[] = "0123456789abcdef";
        const auto bytes = std::as_bytes(std::span(&guid, 1));
        std::string value;
        for (const auto byte : bytes) {
            const auto n = std::to_integer<unsigned>(byte);
            value += hex[n >> 4];
            value += hex[n & 15];
        }
        operation_output = std::move(value);
        return true;
    }
    bool reject_link(const fs::path &path, diagnostics::Failure &operation_failure) {
        fs::path native;
        if (!io::win32_file_path(path, native, operation_failure)) {
            return false;
        }
        const auto attributes = GetFileAttributesW(native.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            operation_failure =
                io_failure(qcodex::localization::message("message.transaction.read_export_path_attributes"));
            return false;
        }
        if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            std::string read_1;
            if (!io::encode_path(path, read_1, operation_failure)) {
                return false;
            }
            operation_failure = invalid(qcodex::localization::message(
                "message.transaction.export_path_is_a_link_or_reparse_point", {std::move(read_1)}));
            return false;
        }
        return true;
    }
    bool resolve(const fs::path &path, fs::path &operation_output, diagnostics::Failure &operation_failure) {
        if (path.empty()) {
            operation_failure = invalid(qcodex::localization::message("message.transaction.output_path_is_empty"));
            return false;
        }
        for (const auto &part : path) {
            if (part == L"..") {
                operation_failure =
                    invalid(qcodex::localization::message("message.transaction.output_path_contains_parent_traversal"));
                return false;
            }
        }
        std::filesystem::path read_1;
        if (!file_system([&](std::error_code &error) {
            return fs::absolute(path, error);
        }, read_1, operation_failure)) {
            return false;
        }
        auto absolute = std::move(read_1).lexically_normal();
        auto ancestor = absolute;
        std::vector<fs::path> suffix;
        while (!path_exists(ancestor)) {
            std::filesystem::file_status status;
            if (!io::query_link_status(ancestor, status, operation_failure)) {
                return false;
            }
            if (fs::is_symlink(status)) {
                operation_failure =
                    invalid(qcodex::localization::message("message.transaction.output_contains_a_broken_link"));
                return false;
            }
            if (ancestor.empty() || ancestor == ancestor.parent_path()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.transaction.output_path_has_no_available_parent_directory"));
                return false;
            }
            suffix.push_back(ancestor.filename());
            ancestor = ancestor.parent_path();
        }
        for (auto parent = ancestor; !parent.empty();) {
            if (!reject_link(parent, operation_failure)) {
                return false;
            }

            const auto next = parent.parent_path();
            if (next == parent) {
                break;
            }
            parent = next;
        }
        std::filesystem::file_status read_2;
        if (!io::query_status(ancestor, read_2, operation_failure)) {
            return false;
        }
        if (!fs::is_directory(std::move(read_2))) {
            operation_failure = invalid(
                qcodex::localization::message("message.transaction.an_existing_output_ancestor_is_not_a_directory"));
            return false;
        }
        std::filesystem::path result;
        if (!io::resolve_path(ancestor, result, operation_failure)) {
            return false;
        }
        for (auto it = suffix.rbegin(); it != suffix.rend(); ++it) {
            result /= *it;
        }
        operation_output = std::move(result);
        return true;
    }
    bool protect(const source::SourceContext &installation,
        const fs::path &source,
        const fs::path &output,
        diagnostics::Failure &operation_failure) {
        std::filesystem::path destination;
        if (!resolve(output, destination, operation_failure)) {
            return false;
        }
        std::vector<fs::path> roots = {installation.dependency_root, installation.asset_root};
        if (!installation.members.empty()) {
            roots.push_back(installation.input);
        }
        if (!source.empty()) {
            roots.push_back(source.parent_path());
        }
        for (const auto &path : roots) {
            std::filesystem::path read_2;
            if (!io::resolve_path(path, read_2, operation_failure)) {
                return false;
            }
            if (within(destination, std::move(read_2))) {
                std::string read_1;
                if (!io::encode_path(path, read_1, operation_failure)) {
                    return false;
                }
                operation_failure = invalid(qcodex::localization::message(
                    "message.transaction.output_is_inside_an_input_source_directory", {std::move(read_1)}));
                return false;
            }
        }

        return true;
    }
    bool safe_name(std::string_view name, std::string &operation_output, diagnostics::Failure &operation_failure) {
        const auto split = name.find_last_of("/\\");
        if (split != std::string_view::npos) {
            name.remove_prefix(split + 1);
        }
        std::wstring wide;
        if (!io::decode_utf8(name, wide, operation_failure)) {
            return false;
        }
        std::wstring clean;
        std::size_t count = 0;
        for (std::size_t i = 0; i < wide.size() && count < 180; ++i, ++count) {
            auto c = wide[i];
            if (c < 32 || (c >= 127 && c <= 159) ||
                std::wstring_view(L"<>:\"/\\|?*").find(c) != std::wstring_view::npos) {
                c = L'_';
            }
            clean += c;
            if (c >= 0xd800 && c <= 0xdbff && i + 1 < wide.size()) {
                clean += wide[++i];
            }
        }
        const auto first = clean.find_first_not_of(L". ");
        const auto last = clean.find_last_not_of(L". ");
        clean = first == std::wstring::npos ? L"" : clean.substr(first, last - first + 1);
        std::string value;
        if (!io::encode_utf16(clean, value, operation_failure)) {
            return false;
        }
        operation_output = value.empty() || reserved(value) ? "asset_" + value : value;
        return true;
    }
    bool NewFile::open(
        fs::path path, std::unique_ptr<NewFile> &operation_output, diagnostics::Failure &operation_failure) {
        auto result = std::unique_ptr<NewFile>(new NewFile);
        result->file_path = std::move(path);
        if (!io::WritableFile::open(result->file_path, io::FileCreation::create_new, result->file, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    NewFile::~NewFile() = default;
    bool NewFile::write(std::string_view bytes, diagnostics::Failure &operation_failure) {
        if (!file.write_at(offset, std::as_bytes(std::span(bytes)), operation_failure)) {
            return false;
        }
        offset += bytes.size();
        return true;
    }
    bool NewFile::sync(diagnostics::Failure &operation_failure) {
        return file.flush(operation_failure);
    }
    bool NewFile::close(diagnostics::Failure &operation_failure) {
        return file.close(operation_failure);
    }
    bool TemporaryFile::create(fs::path parent,
        std::string_view suffix,
        std::unique_ptr<TemporaryFile> &operation_output,
        diagnostics::Failure &operation_failure) {
        if (std::filesystem::path validated_path; !resolve(parent, validated_path, operation_failure)) {
            return false;
        }
        if (!io::create_directories(parent, operation_failure)) {
            return false;
        }
        if (std::filesystem::path validated_path; !resolve(parent, validated_path, operation_failure)) {
            return false;
        }
        std::string id;
        if (!random_id(id, operation_failure)) {
            return false;
        }
        std::filesystem::path name;
        if (!io::decode_path(".qcodex-export-" + id + std::string(suffix), name, operation_failure)) {
            return false;
        }
        auto path = parent / name;
        std::unique_ptr<NewFile> file;
        if (!NewFile::open(path, file, operation_failure)) {
            return false;
        }
        auto result = std::unique_ptr<TemporaryFile>(new TemporaryFile);
        result->path = std::move(path);
        if (!file->close(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    TemporaryFile::~TemporaryFile() {
        if (!path.empty()) {
            fs::path native;
            diagnostics::Failure ignored;
            if (io::win32_file_path(path, native, ignored)) {
                std::error_code error;
                fs::remove(native, error);
            }
        }
    }
    bool Transaction::create(fs::path staging,
        fs::path destination,
        std::string stem,
        std::unique_ptr<Transaction> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::filesystem::path parent;
        if (!resolve(staging, parent, operation_failure)) {
            return false;
        }
        std::filesystem::path output;
        if (!resolve(destination, output, operation_failure)) {
            return false;
        }
        if (!io::create_directories(parent, operation_failure)) {
            return false;
        }

        std::string id;
        if (!random_id(id, operation_failure)) {
            return false;
        }
        std::filesystem::path name;
        if (!io::decode_path(".qcodex-staging-" + id, name, operation_failure)) {
            return false;
        }
        auto path = parent / name;
        fs::path native;
        if (!io::win32_file_path(path, native, operation_failure)) {
            return false;
        }
        bool read_1;
        if (!file_system([&](std::error_code &error) {
            return fs::create_directory(native, error);
        }, read_1, operation_failure)) {
            return false;
        }
        if (!read_1) {
            operation_failure =
                invalid(localization::message("message.transaction.export_staging_directory_already_exists"));
            return false;
        }

        auto result = std::unique_ptr<Transaction>(new Transaction);
        result->root = std::move(path);
        result->parent = std::move(parent);
        result->destination = std::move(output);
        result->stem = std::move(stem);
        result->stop = stop;
        if (!reject_link(result->root, operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool Transaction::primary(std::string_view extension,
        fs::path &operation_output,
        diagnostics::Failure &operation_failure,
        std::string_view suffix) const {
        std::filesystem::path read_1;
        if (!io::decode_path(
                this->stem + std::string(suffix) + "." + std::string(extension), read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool Transaction::primary_output(fs::path &operation_output, diagnostics::Failure &operation_failure) const {
        for (const auto &item : this->artifacts) {
            if (item.role == "primary") {
                return io::decode_path(item.path, operation_output, operation_failure);
            }
        }
        operation_failure =
            invalid(localization::message("message.transaction.exporter_has_no_complete_primary_output_manifest"));
        return false;
    }
    bool Transaction::unique(
        const fs::path &relative, fs::path &operation_output, diagnostics::Failure &operation_failure) const {
        auto candidate = relative;
        for (unsigned n = 2; this->reserved.contains(candidate); ++n) {
            std::string read_1;
            if (!io::encode_path(relative.stem(), read_1, operation_failure)) {
                return false;
            }
            std::string read_2;
            if (!io::encode_path(relative.extension(), read_2, operation_failure)) {
                return false;
            }
            std::filesystem::path read_3;
            if (!io::decode_path(
                    std::move(read_1) + "_" + std::to_string(n) + std::move(read_2), read_3, operation_failure)) {
                return false;
            }
            candidate = relative.parent_path() / std::move(read_3);
        }
        operation_output = std::move(candidate);
        return true;
    }
    bool Transaction::dependency_path(
        const fs::path &relative, fs::path &operation_output, diagnostics::Failure &operation_failure) {
        // The encoder has finished this dependency; resolve a collision before writing references.
        ArtifactRecord initial;
        if (!observe_artifact(this->root, relative, "dependency", {}, initial, operation_failure, stop)) {
            return false;
        }
        const auto &hash = initial.sha256;
        auto candidate = relative;
        for (unsigned n = 1; n < 1000000; ++n) {
            const auto target = this->destination / candidate;
            if (std::filesystem::path validated_path;
                !resolve(target.parent_path(), validated_path, operation_failure)) {
                return false;
            }
            if (!path_exists(target)) {
                if (candidate == relative || !this->reserved.contains(candidate)) {
                    break;
                }
            } else {
                if (!reject_link(target, operation_failure)) {
                    return false;
                }

                std::filesystem::file_status read_3;
                if (!io::query_status(target, read_3, operation_failure)) {
                    return false;
                }
                bool condition_read_6 = static_cast<bool>(fs::is_regular_file(std::move(read_3)));
                if (condition_read_6) {
                    ArtifactRecord existing;
                    if (!observe_artifact(
                            this->destination, candidate, "dependency", {}, existing, operation_failure, stop)) {
                        return false;
                    }
                    condition_read_6 = existing.sha256 == hash;
                }
                if (condition_read_6) {
                    break;
                }
            }
            observations.erase(target);
            std::string read_7;
            if (!io::encode_path(relative.stem(), read_7, operation_failure)) {
                return false;
            }
            std::string read_8;
            if (!io::encode_path(relative.extension(), read_8, operation_failure)) {
                return false;
            }
            std::filesystem::path read_9;
            if (!io::decode_path(
                    std::move(read_7) + "_" + std::to_string(n + 1) + std::move(read_8), read_9, operation_failure)) {
                return false;
            }
            candidate = relative.parent_path() / std::move(read_9);
        }
        if (candidate != relative) {
            if (this->reserved.contains(candidate)) {
                operation_failure =
                    invalid(localization::message("message.transaction.output_reserved_more_than_once"));
                return false;
            }
            if (!io::create_directories((this->root / candidate).parent_path(), operation_failure)) {
                return false;
            }

            fs::path native_relative, native_candidate;
            if (!io::win32_file_path(this->root / relative, native_relative, operation_failure) ||
                !io::win32_file_path(this->root / candidate, native_candidate, operation_failure)) {
                return false;
            }
            observations.erase(this->root / relative);
            if (!file_system([&](std::error_code &error) {
                return fs::rename(native_relative, native_candidate, error);
            }, operation_failure)) {
                return false;
            }

            this->reserved.erase(relative);
            this->reserved.emplace(candidate, false);
        }
        operation_output = std::move(candidate);
        return true;
    }
    Transaction::~Transaction() {
        observations.clear();
        cleanup(this->root, this->parent);
    }
    bool Transaction::reserve(
        const fs::path &path, fs::path &operation_output, diagnostics::Failure &operation_failure) {
        if ((this->stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!validate_relative(path, operation_failure)) {
            return false;
        }

        if (!this->reserved.emplace(path, false).second) {
            operation_failure =
                invalid(qcodex::localization::message("message.transaction.output_reserved_more_than_once"));
            return false;
        }
        const auto result = this->root / path;
        if (std::filesystem::path validated_path; !resolve(result.parent_path(), validated_path, operation_failure)) {
            return false;
        }
        if (!io::create_directories(result.parent_path(), operation_failure)) {
            return false;
        }
        if (std::filesystem::path validated_path; !resolve(result.parent_path(), validated_path, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool Transaction::record(const fs::path &path,
        std::string_view role,
        diagnostics::Failure &operation_failure,
        std::string metadata_json) {
        if (!validate_relative(path, operation_failure)) {
            return false;
        }

        const auto found = this->reserved.find(path);
        if (found == this->reserved.end() || found->second) {
            operation_failure = invalid(
                qcodex::localization::message("message.transaction.output_is_not_reserved_or_is_already_registered"));
            return false;
        }
        for (auto at = this->root / path; within(at, this->root); at = at.parent_path()) {
            if (!reject_link(at, operation_failure)) {
                return false;
            }

            if (at == this->root) {
                break;
            }
        }
        std::filesystem::file_status read_1;
        if (!io::query_status(this->root / path, read_1, operation_failure)) {
            return false;
        }
        if (!fs::is_regular_file(std::move(read_1))) {
            operation_failure =
                invalid(qcodex::localization::message("message.transaction.output_is_not_a_regular_file"));
            return false;
        }
        if (const auto error = glz::validate_json(metadata_json); error) {
            operation_failure = {"invalid_export", glz::format_error(error, metadata_json)};
            return false;
        }
        ArtifactRecord read_2;
        if (!observe_artifact(
                this->root, path, role, glz::raw_json{std::move(metadata_json)}, read_2, operation_failure, stop)) {
            return false;
        }
        this->artifacts.push_back(std::move(read_2));
        found->second = true;
        return true;
    }
    bool Transaction::prepare_manifest(std::string &destination_text, diagnostics::Failure &operation_failure) {
        if (this->stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        const bool primary = std::ranges::any_of(this->artifacts, [](const auto &item) {
            return item.role == "primary";
        });
        if (!primary || std::ranges::any_of(this->reserved, [](const auto &item) {
            return !item.second;
        })) {
            operation_failure =
                invalid(localization::message("message.transaction.exporter_has_no_complete_primary_output_manifest"));
            return false;
        }
        std::set<fs::path> files;
        if (!tree(this->root, this->root, files, operation_failure)) {
            return false;
        }

        std::set<fs::path> expected;
        for (const auto &[path, recorded] : this->reserved) {
            (void)recorded;
            expected.insert(path);
        }
        if (files != expected) {
            operation_failure = invalid(qcodex::localization::message(
                "message.transaction.export_staging_directory_contains_unregistered_output"));
            return false;
        }
        for (const auto &item : this->artifacts) {
            fs::path path;
            if (!io::decode_path(item.path, path, operation_failure)) {
                return false;
            }
            ArtifactRecord checked;
            if (!observe_artifact(this->root, path, item.role, item.metadata, checked, operation_failure, stop)) {
                return false;
            }
            if (checked.bytes != item.bytes || checked.sha256 != item.sha256) {
                operation_failure =
                    invalid(localization::message("message.transaction.output_changed_after_registration"));
                return false;
            }
        }
        if (!io::encode_path(this->destination, destination_text, operation_failure)) {
            return false;
        }
        const auto receipts = this->parent / L"receipts";
        if (!io::create_directories(receipts, operation_failure)) {
            return false;
        }

        return true;
    }
    bool Transaction::publish_manifest(std::string_view text, diagnostics::Failure &operation_failure) {
        const auto receipts = this->parent / L"receipts";
        std::string read_16;
        if (!random_id(read_16, operation_failure)) {
            return false;
        }
        std::filesystem::path read_17;
        if (!io::decode_path(std::move(read_16) + ".json", read_17, operation_failure)) {
            return false;
        }
        return io::publish_new_atomically(receipts / std::move(read_17),
            [&](const io::StreamWriter &write, diagnostics::Failure &stream_failure) -> bool {
            return write(std::as_bytes(std::span(text)), stream_failure);
        },
            operation_failure,
            this->stop);
    }
    bool Transaction::publish(bool overwrite, fs::path &operation_output, diagnostics::Failure &operation_failure) {
        if ((this->stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (std::filesystem::path validated_path; !resolve(this->destination, validated_path, operation_failure)) {
            return false;
        }
        if (!io::create_directories(this->destination, operation_failure)) {
            return false;
        }
        if (std::filesystem::path validated_path; !resolve(this->destination, validated_path, operation_failure)) {
            return false;
        }
        for (const auto &[path, observed] : observations) {
            if (!reject_link(path, operation_failure) || !observed.lease->verify(operation_failure)) {
                return false;
            }
        }
        std::vector<fs::path> files;
        // 依赖先发布，主产物最后发布，保留原有提交次序。
        for (const bool primary : {false, true}) {
            for (const auto &item : this->artifacts) {
                if ((item.role == "primary") == primary) {
                    fs::path path;
                    if (!io::decode_path(item.path, path, operation_failure)) {
                        return false;
                    }
                    files.push_back(std::move(path));
                }
            }
        }
        const auto backup = this->root / L".previous";
        std::vector<fs::path> written, saved, created;
        const auto move = [](const fs::path &from, const fs::path &to, diagnostics::Failure &operation_failure) {
            fs::path native_from, native_to;
            if (!io::win32_file_path(from, native_from, operation_failure) ||
                !io::win32_file_path(to, native_to, operation_failure)) {
                return false;
            }
            if (!MoveFileExW(native_from.c_str(), native_to.c_str(), MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH)) {
                operation_failure = io_failure(localization::message("export.publish_move"));
                return false;
            }
            return true;
        };
        if (diagnostics::Failure committed_failure; ![&]() {
            // Cancellation ends before the first committed move. A late cancellation cannot undo success.
            for (const auto &relative : files) {
                const auto target = this->destination / relative;
                if (std::filesystem::path validated_path;
                    !resolve(target.parent_path(), validated_path, committed_failure)) {
                    return false;
                }
                if (path_exists(target)) {
                    if (!reject_link(target, committed_failure)) {
                        return false;
                    }

                    std::filesystem::file_status read_1;
                    if (!io::query_status(target, read_1, committed_failure)) {
                        return false;
                    }
                    if (!fs::is_regular_file(std::move(read_1))) {
                        committed_failure = diagnostics::Failure{
                            "output_exists", localization::message("message.service.target_output_already_exists")};
                        return false;
                    }
                    std::string relative_text;
                    if (!io::encode_path(relative, relative_text, committed_failure)) {
                        return false;
                    }
                    const auto staged = std::ranges::find(artifacts, relative_text, &ArtifactRecord::path);
                    if (staged == artifacts.end()) {
                        committed_failure = invalid("Published artifact has no registered receipt");
                        return false;
                    }
                    ArtifactRecord existing;
                    if (!observe_artifact(
                            this->destination, relative, "dependency", {}, existing, committed_failure, {})) {
                        return false;
                    }
                    if (existing.sha256 == staged->sha256) {
                        continue;
                    }

                    if (!overwrite) {
                        committed_failure = diagnostics::Failure{
                            "output_exists", localization::message("message.service.target_output_already_exists")};
                        return false;
                    }
                    if (!io::create_directories((backup / relative).parent_path(), committed_failure)) {
                        return false;
                    }

                    observations.erase(target);
                    if (!move(target, backup / relative, committed_failure)) {
                        return false;
                    }

                    saved.push_back(relative);
                }
                std::vector<fs::path> missing;
                for (auto dir = target.parent_path(); !path_exists(dir) && dir != this->destination;
                    dir = dir.parent_path()) {
                    missing.push_back(dir);
                }
                for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
                    fs::path native;
                    if (!io::win32_file_path(*it, native, committed_failure)) {
                        return false;
                    }
                    bool operation_checked;
                    if (!file_system([&](std::error_code &error) {
                        return fs::create_directory(native, error);
                    }, operation_checked, committed_failure)) {
                        return false;
                    }

                    created.push_back(*it);
                }
                // 只在实际移动前释放这一产物的强 lease，不把关闭后的窗口视为不可变。
                observations.erase(this->root / relative);
                if (!move(this->root / relative, target, committed_failure)) {
                    return false;
                }

                written.push_back(relative);
            }
            return true;
        }()) {
            diagnostics::Failure restored_failure;
            const bool restored = [&]() {
                for (auto it = written.rbegin(); it != written.rend(); ++it) {
                    fs::path native;
                    if (!io::win32_file_path(this->destination / *it, native, restored_failure)) {
                        return false;
                    }
                    bool operation_checked;
                    if (!file_system([&](std::error_code &error) {
                        return fs::remove(native, error);
                    }, operation_checked, restored_failure)) {
                        return false;
                    }
                }
                for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
                    if (!move(backup / *it, this->destination / *it, restored_failure)) {
                        return false;
                    }
                }
                for (auto it = created.rbegin(); it != created.rend(); ++it) {
                    fs::path native;
                    if (!io::win32_file_path(*it, native, restored_failure)) {
                        return false;
                    }
                    bool read_1;
                    if (!file_system([&](std::error_code &error) {
                        return fs::is_empty(native, error);
                    }, read_1, restored_failure)) {
                        return false;
                    }
                    if (read_1) {
                        bool operation_checked;
                        if (!file_system([&](std::error_code &error) {
                            return fs::remove(native, error);
                        }, operation_checked, restored_failure)) {
                            return false;
                        }
                    }
                }
                return true;
            }();
            if (!restored) {
                const auto preserved = this->root;
                this->root.clear();
                std::string path;
                if (!io::encode_path(preserved, path, operation_failure)) {
                    return false;
                }
                operation_failure = diagnostics::Failure{
                    "export_io", localization::message("export.restore_failed", {path, restored_failure.message})};
                return false;
            }
            operation_failure = committed_failure;
            return false;
        }
        operation_output = this->destination;
        return true;
    }
} // namespace qcodex::exporting::detail

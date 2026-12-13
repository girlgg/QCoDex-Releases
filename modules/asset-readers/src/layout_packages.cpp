#include <qcodex/asset_readers/layout_packages.hpp>
#include <qcodex/asset_readers/ff24/provider.hpp>
#include <qcodex/asset_readers/ff25/model_layouts.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/serialization/values.hpp>
#include <qcodex/toml/document.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <map>

namespace qcodex::asset_readers {
    namespace {
        constexpr std::size_t declaration_limit = 1024 * 1024;
        constexpr auto error_code = "invalid_fastfile_layout_package";

        struct PackageManifest {
            std::uint32_t schema_version = 0;
            std::map<std::string, std::string, std::less<>> files;

            struct glaze {
                using T = PackageManifest;
                static constexpr auto value = glz::object("schema_version", &T::schema_version, "files", &T::files);
            };
        };

        struct ActivePackages {
            std::uint32_t schema_version = 0;
            std::string current, previous;

            struct glaze {
                using T = ActivePackages;
                static constexpr auto value =
                    glz::object("schema_version", &T::schema_version, "current", &T::current, "previous", &T::previous);
            };
        };

        bool digest_text(std::string_view value) {
            return value.size() == 64 && std::ranges::all_of(value, [](char digit) {
                return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f');
            });
        }

        bool filename(std::string_view name) {
            if (!(name.starts_with("ff24-") || name.starts_with("ff25-")) || !name.ends_with(".toml")) {
                return false;
            }
            return std::ranges::all_of(name.substr(0, name.size() - 5), [](char byte) {
                return (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') || byte == '-' || byte == '_';
            });
        }

        bool file_digest(const io::ReadOnlyFile &file, std::string &digest, diagnostics::Failure &failure) {
            const auto bytes = file.opened_observation().size;
            if (bytes > declaration_limit) {
                failure = {error_code, "Layout declaration exceeds the provider input limit"};
                return false;
            }
            std::vector<std::byte> data;
            return file.read_bytes(0, static_cast<std::size_t>(bytes), data, failure) &&
                crypto::sha256(data, digest, failure) && file.verify(failure);
        }

        /// @brief 核验布局原字节并在后续声明解析期间保留只读租约。
        bool validate_manifest(const std::filesystem::path &directory,
            std::string &digest,
            std::vector<io::ReadOnlyFile> &leases,
            diagnostics::Failure &failure) {
            std::string text;
            if (!io::load_text_utf8(directory / L"manifest.json", text, failure, 64 * 1024)) {
                return false;
            }
            PackageManifest manifest;
            if (glz::read<serialization::JsonReadOptions{}>(manifest, text) || manifest.schema_version != 1 ||
                manifest.files.empty() || manifest.files.size() > 512) {
                failure = {error_code, "Invalid FastFile layout package manifest"};
                return false;
            }
            const auto folder = directory / L"asset-layouts";
            std::vector<io::ReadOnlyFile> verified;
            verified.reserve(manifest.files.size());
            for (const auto &[name, expected] : manifest.files) {
                if (!filename(name) || !digest_text(expected)) {
                    failure = {error_code, "Invalid layout name or file digest in package manifest"};
                    return false;
                }
                std::string actual;
                io::ReadOnlyFile file;
                if (!io::ReadOnlyFile::open(folder / name, file, failure) || !file_digest(file, actual, failure)) {
                    return false;
                }
                verified.push_back(std::move(file));
                if (actual != expected) {
                    failure = {error_code, std::format("Layout declaration {} differs from its manifest", name)};
                    return false;
                }
            }
            std::error_code error;
            std::size_t count = 0;
            for (auto it = std::filesystem::directory_iterator(folder, error);
                !error && it != std::filesystem::directory_iterator();
                it.increment(error)) {
                std::string name;
                if (!std::filesystem::is_regular_file(it->symlink_status(error)) ||
                    !io::encode_path(it->path().filename(), name, failure) || !manifest.files.contains(name)) {
                    failure = {error_code, "Layout package contains an unlisted or non-regular declaration"};
                    return false;
                }
                ++count;
            }
            if (error || count != manifest.files.size()) {
                failure = {error_code, "Layout package files could not be matched to its manifest"};
                return false;
            }
            if (!crypto::sha256(std::as_bytes(std::span{text}), digest, failure)) {
                return false;
            }
            leases = std::move(verified);
            return true;
        }

        FastFileLayouts read_layouts(const std::filesystem::path &config, const std::filesystem::path &directory) {
            return {ff24::load_root_layouts(config, directory), ff25::load_model_layouts(config, directory), {}, {}};
        }

        bool ready(const FastFileLayouts &layouts, diagnostics::Failure &failure) {
            return ff24::validate_root_layouts(*layouts.fastfile24, failure) &&
                ff25::validate_model_layouts(*layouts.fastfile25, failure);
        }

        /// @brief 通过已登记物理根绑定安装好的不可变布局包，整份绑定验证后发布。
        bool read_source_packages(const std::filesystem::path &configuration,
            const std::filesystem::path &store,
            FastFileLayouts &output,
            diagnostics::Failure &failure) {
            std::string text;
            glz::generic_sorted_u64 document;
            if (!io::load_text_utf8(configuration, text, failure, 64 * 1024) ||
                !toml::parse_declaration(text, "asset-layout-sources.toml", document, failure)) {
                return false;
            }
            std::uint32_t version;
            if (!document.is_object() || !document.contains("schema_version") ||
                !serialization::read_integer_value(document.at("schema_version"), version) || version != 1 ||
                !document.contains("source") || !document.at("source").is_array()) {
                failure = {error_code, "Invalid FastFile source package bindings"};
                return false;
            }
            FastFileLayouts selected;
            std::map<std::string, FastFileLayouts, std::less<>> packages;
            for (const auto &binding : document.at("source").get_array()) {
                if (!binding.is_object() || !binding.contains("root") || !binding.at("root").is_string() ||
                    !binding.contains("package") || !binding.at("package").is_string()) {
                    failure = {error_code, "FastFile source binding requires a root and package digest"};
                    return false;
                }
                const auto &digest = binding.at("package").get_string();
                if (!digest_text(digest)) {
                    failure = {error_code, "FastFile source binding has an invalid package digest"};
                    return false;
                }
                std::filesystem::path root;
                if (!io::decode_path(binding.at("root").get_string(), root, failure)) {
                    return false;
                }
                if (!root.is_absolute()) {
                    failure = {error_code, "FastFile source binding requires an absolute asset root"};
                    return false;
                }
                std::error_code path_error;
                if (const auto canonical = std::filesystem::weakly_canonical(root, path_error); !path_error) {
                    root = canonical;
                }
                if (root != root.root_path() && !root.has_filename()) {
                    root = root.parent_path();
                }
                const auto key = io::path_scope(root);
                if (selected.ff24_sources.contains(key)) {
                    failure = {error_code, "FastFile source binding repeats an asset root"};
                    return false;
                }
                auto [package, added] = packages.try_emplace(digest);
                if (added) {
                    const auto directory = store / digest;
                    std::string actual;
                    std::vector<io::ReadOnlyFile> leases;
                    if (!validate_manifest(directory, actual, leases, failure)) {
                        return false;
                    }
                    if (actual != digest) {
                        failure = {error_code, "FastFile source package differs from its registered manifest"};
                        return false;
                    }
                    package->second = read_layouts({}, directory);
                    if (!ready(package->second, failure)) {
                        return false;
                    }
                }
                selected.ff24_sources.emplace(key, package->second.fastfile24);
                selected.ff25_sources.emplace(key, package->second.fastfile25);
            }
            output.ff24_sources = std::move(selected.ff24_sources);
            output.ff25_sources = std::move(selected.ff25_sources);
            return true;
        }

        bool read_activation(
            const std::filesystem::path &path, ActivePackages &activation, diagnostics::Failure &failure) {
            std::string text;
            if (!io::load_text_utf8(path, text, failure, 4096)) {
                return false;
            }
            if (glz::read<serialization::JsonReadOptions{}>(activation, text) || activation.schema_version != 1 ||
                (!activation.current.empty() && !digest_text(activation.current)) ||
                (!activation.previous.empty() && !digest_text(activation.previous))) {
                failure = {error_code, "Invalid FastFile layout activation"};
                return false;
            }
            return true;
        }
    }

    FastFileLayouts load_fastfile_layouts(
        const std::filesystem::path &config, const std::filesystem::path &executable_directory) {
        auto directory = executable_directory;
        const auto store = config / L"asset-layout-packs";
        const auto state = store / L"active.json";
        FastFileLayouts baseline;
        std::vector<io::ReadOnlyFile> baseline_leases;
        std::error_code path_error;
        if (std::filesystem::exists(state, path_error)) {
            ActivePackages activation;
            diagnostics::Failure failure;
            if (read_activation(state, activation, failure)) {
                for (const auto &digest : {activation.current, activation.previous}) {
                    if (digest.empty()) {
                        break;
                    }
                    const auto candidate = store / digest;
                    std::string actual;
                    std::vector<io::ReadOnlyFile> leases;
                    if (validate_manifest(candidate, actual, leases, failure) && actual == digest) {
                        auto layouts = read_layouts({}, candidate);
                        if (ready(layouts, failure)) {
                            directory = candidate;
                            baseline = std::move(layouts);
                            baseline_leases = std::move(leases);
                            break;
                        }
                    } else if (actual != digest && !actual.empty()) {
                        failure = {error_code, "Active FastFile package differs from its registered manifest"};
                    }
                    QCODEX_LOG_WARNING("asset-layouts", failure, "Skipping invalid FastFile layout package {}", digest);
                }
            } else {
                QCODEX_LOG_WARNING("asset-layouts", failure, "Reading built-in FastFile layouts");
            }
        } else if (path_error) {
            QCODEX_LOG_WARNING(
                "asset-layouts", "Could not check the active FastFile layout release: {}", path_error.message());
        }
        if (!baseline.fastfile24) {
            baseline = read_layouts({}, directory);
        }
        diagnostics::Failure failure;
        if (std::filesystem::is_directory(config / L"asset-layouts", path_error)) {
            auto overrides = read_layouts(config, directory);
            if (ready(overrides, failure)) {
                baseline = std::move(overrides);
            } else {
                QCODEX_LOG_WARNING("asset-layouts", failure, "Keeping the accepted FastFile layouts");
            }
        }
        const auto source_configuration = config / L"asset-layout-sources.toml";
        if (std::filesystem::exists(source_configuration, path_error)) {
            if (!read_source_packages(source_configuration, store, baseline, failure)) {
                QCODEX_LOG_WARNING("asset-layouts", failure, "Using default FastFile layouts for all sources");
            }
        }
        return baseline;
    }

    bool validate_fastfile_layout_package(
        const std::filesystem::path &directory, std::string &digest, diagnostics::Failure &failure) {
        std::string value;
        std::vector<io::ReadOnlyFile> leases;
        if (!validate_manifest(directory, value, leases, failure) || !ready(read_layouts({}, directory), failure)) {
            return false;
        }
        digest = std::move(value);
        return true;
    }
}

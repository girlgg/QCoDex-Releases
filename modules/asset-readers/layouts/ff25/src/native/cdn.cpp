#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
// KAPI v23 descriptors/game-cache reads from frozen streaming/cdn*.rs.
#include "cdn.hpp"
#include "cdn_cache.hpp"
#include "fastfile/source_input.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/serialization/json.hpp>
#include <tuple>
#include <Windows.h>
#include <algorithm>
#include <format>
#include <exception>
#include <chrono>
#include <array>
#include <utility>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;
        using Files = std::vector<std::shared_ptr<const io::ReadOnlyFile>>;
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_cdn", std::move(message)};
        }
        bool read_bytes(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::size_t size,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            Bytes bytes(size);
            if (!file.read_into(at, std::as_writable_bytes(std::span(bytes)), operation_failure, cancel)) {
                return false;
            }

            operation_output = std::move(bytes);
            return true;
        }
        bool catalogs(const std::filesystem::path &root,
            std::vector<std::filesystem::path> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            std::vector<std::filesystem::path> paths;
            std::error_code error;
            std::filesystem::directory_iterator entries(root, error), end;
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            for (; entries != end; entries.increment(error)) {
                if (error) {
                    operation_failure = diagnostics::Failure{
                        "io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                    return false;
                }
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::string name;
                if (!io::encode_path(entries->path().filename(), name, operation_failure)) {
                    return false;
                }
                for (auto &c : name) {
                    if (c >= 'A' && c <= 'Z') {
                        c += 32;
                    }
                }
                if (name.ends_with("_cdn.xpak")) {
                    paths.push_back(entries->path());
                }
            }
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            std::ranges::sort(paths);
            operation_output = std::move(paths);
            return true;
        }
        std::string object_url(std::uint64_t key, std::size_t size, std::uint8_t flags) {
            return std::format("http://cod-assets.cdn.callofduty.com:80/pc/iw9_3/23/{:02x}/{:016x}_{:08x}_{}",
                key & 255,
                key,
                size,
                flags);
        }
        bool important(const diagnostics::Failure &e) {
            return e.code == "ambiguous_stream" || e.kind == diagnostics::FailureKind::cancelled;
        }
        bool inside(const std::filesystem::path &child, const std::filesystem::path &parent) {
            auto a = child.begin(), b = parent.begin();
            for (; b != parent.end(); ++a, ++b) {
                if (a == child.end() || CompareStringOrdinal(a->c_str(), -1, b->c_str(), -1, TRUE) != CSTR_EQUAL) {
                    return false;
                }
            }
            return true;
        }
        bool writable(const std::filesystem::path &directory,
            const std::filesystem::path &game_root,
            diagnostics::Failure &operation_failure) {
            std::filesystem::path install;
            if (!io::resolve_path(game_root.parent_path(), install, operation_failure)) {
                return false;
            }
            std::error_code error;
            const auto path = std::filesystem::weakly_canonical(directory, error);
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            if (inside(path, install)) {
                operation_failure = diagnostics::Failure{"invalid_cache_root",
                    localization::message("message.cdn.owned_cdn_cache_must_be_outside_the_game_installation")};
                return false;
            }
            std::filesystem::create_directories(path, error);
            if (error) {
                operation_failure =
                    diagnostics::Failure{"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            std::filesystem::path resolved;
            if (!io::resolve_path(directory, resolved, operation_failure)) {
                return false;
            }
            if (inside(resolved, install)) {
                operation_failure = diagnostics::Failure{"invalid_cache_root",
                    localization::message("message.cdn.owned_cdn_cache_resolves_inside_the_game_installation")};
                return false;
            }
            return true;
        }

    } // namespace
    struct CdnStore::Index {
        struct Descriptor {
            std::size_t size, catalog;
            std::uint8_t flags;
            bool ambiguous = false;
        };
        std::filesystem::path root;
        std::string signature;
        std::vector<std::string> catalog_revisions;
        std::vector<std::filesystem::path> paths;
        std::unordered_map<std::uint64_t, Descriptor> objects;
        std::size_t bytes = 0;
    };
    struct CdnStore::Entry {
        std::uint64_t key;
        std::size_t size;
        std::uint8_t flags;
        std::filesystem::path catalog;
        std::string sha;
        Files files;
    };
    namespace {
        /** @brief 固定目录成员及实际文件，发布前重新核验；不把文件句柄保存在空闲索引中。 */
        struct CdnInputs final : asset::ISourceLease {
            std::filesystem::path root;
            std::vector<std::filesystem::path> paths;
            Files files;
            bool verify(diagnostics::Failure &failure) const override {
                for (const auto &file : files) {
                    if (!file->verify(failure)) {
                        return false;
                    }
                }
                std::vector<std::filesystem::path> current;
                if (!catalogs(root, current, failure, {})) {
                    return false;
                }
                if (current != paths) {
                    failure = {"source_changed", localization::message("message.cdn.cdn_catalog_membership_changed")};
                    return false;
                }
                return true;
            }
        };
    }
    namespace {
        struct CachePackageReads {
            std::once_flag once;
            cdn_cache::ReadSession session;
            diagnostics::Failure prepare_failure;
            bool ready = false;

            bool read(const std::filesystem::path &directory,
                const Streams &streams,
                const cdn_cache::Descriptor &object,
                bool owned,
                std::optional<CdnData> &output,
                diagnostics::Failure &failure,
                std::stop_token stop) {
                std::call_once(once, [&] {
                    ready = session.prepare(directory, owned, prepare_failure, stop);
                });
                if (!ready) {
                    failure = prepare_failure;
                    return false;
                }
                return cdn_cache::read(directory, streams, object, owned, output, failure, stop, &session);
            }
        };
        struct AvailableCachePackages {
            CachePackageReads game, owned;
        };
    } // namespace
    struct CdnStore::View {
        std::shared_ptr<const Index> index;
        std::shared_ptr<const CdnInputs> inputs;
        std::shared_ptr<AvailableCachePackages> cache_packages = std::make_shared<AvailableCachePackages>();
    };
    std::shared_ptr<const asset::ISourceLease> CdnStore::ReadSession::lease() const {
        return view ? view->inputs : nullptr;
    }
    bool CdnStore::ReadSession::verify_cache_packages(diagnostics::Failure &failure, std::stop_token stop) const {
        return !view ||
            (view->cache_packages->game.session.verify(failure, stop) &&
                view->cache_packages->owned.session.verify(failure, stop));
    }
    CdnStore::CdnStore(std::filesystem::path cache, std::shared_ptr<memory::Budget> cpu)
        : cache(std::move(cache)), cpu(std::move(cpu)), reclaim(this->cpu->reclaimer([this] {
              trim_idle();
          })) {}
    void CdnStore::trim_idle() {
        std::vector<std::shared_ptr<const Index>> retired;
        {
            const std::lock_guard lock(mutex);
            for (auto it = indices.begin(); it != indices.end();) {
                if (it->second.use_count() == 1) {
                    retired.push_back(std::move(it->second));
                    it = indices.erase(it);
                } else {
                    ++it;
                }
            }
        }
        cdn_cache::trim_idle();
    }
    bool CdnStore::prepare_session(const std::filesystem::path &root,
        ReadSession &output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        QCODEX_MEASURE_SCOPE(Ff25::PrepareCdnCatalogSession);
        std::vector<std::filesystem::path> paths;
        if (!catalogs(root, paths, operation_failure, cancel)) {
            return false;
        }
        Files files;
        std::vector<std::tuple<std::string, std::uint64_t, std::optional<std::string>>> versions;
        bool reusable = true;
        for (const auto &path : paths) {
            io::ReadOnlyFile read_1;
            if (!io::ReadOnlyFile::open(path, read_1, operation_failure)) {
                return false;
            }
            auto file = std::make_shared<io::ReadOnlyFile>(std::move(read_1));
            const auto &v = file->opened_observation();
            if (v.size > SIZE_MAX) {
                operation_failure = invalid("CDN catalog exceeds addressable memory");
                return false;
            }
            const auto rev = v.revision_key();
            reusable = reusable && rev.has_value();
            std::string read_2;
            if (!io::encode_path(path, read_2, operation_failure)) {
                return false;
            }
            versions.push_back({std::move(read_2), v.size, rev});
            files.push_back(std::move(file));
        }
        std::string signature;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(versions, signature)) {
            operation_failure = invalid(glz::format_error(error, signature));
            return false;
        }
        io::FieldWriter build_key;
        std::string encoded_root;
        if (!io::encode_path(root, encoded_root, operation_failure)) {
            return false;
        }
        build_key.text(encoded_root);
        build_key.text(signature);
        ReadBuilds::Read<Index> build(
            builds, std::string(build_key.bytes.begin(), build_key.bytes.end()), 0, cancel, reusable);
        if (!build.can_read(operation_failure)) {
            return false;
        }
        std::shared_ptr<const Index> cached = build.value;
        if (!cached && reusable) {
            const std::lock_guard lock(mutex);
            const auto it = indices.find(root);
            if (it != indices.end() && it->second->signature == signature) {
                cached = it->second;
            }
        }
        if (!cached) {
            QCODEX_MEASURE_SCOPE(Ff25::BuildCdnCatalogIndex);
            auto built = std::make_shared<Index>();
            built->root = root;
            built->signature = signature;
            built->paths = paths;
            for (std::size_t file = 0; file < files.size(); ++file) {
                const auto &opened = *files[file];
                const auto &observed = opened.opened_observation();
                Bytes header;
                if (observed.size < 0x7e8) {
                    operation_failure = invalid(localization::message("message.cdn.kapi_cdn_catalog_header_differs"));
                    return false;
                }
                if (!read_bytes(opened, 0, 0x7e8, header, operation_failure, cancel)) {
                    return false;
                }
                std::uint32_t magic;
                if (!u32(header, 0, magic, operation_failure)) {
                    return false;
                }
                std::uint64_t kind;
                if (!u64(header, 16, kind, operation_failure)) {
                    return false;
                }
                std::uint64_t length;
                if (!u64(header, 24, length, operation_failure)) {
                    return false;
                }
                if (magic != 0x4950414b || header[6] != 23 || header[7] || kind != 4 || length != observed.size) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.cdn.kapi_cdn_catalog_header_differs"));
                    return false;
                }
                std::uint64_t count;
                if (!u64(header, 0x7a0, count, operation_failure)) {
                    return false;
                }
                std::uint64_t at;
                if (!u64(header, 0x7a8, at, operation_failure)) {
                    return false;
                }
                std::uint64_t size;
                if (!u64(header, 0x7b0, size, operation_failure)) {
                    return false;
                }
                if (at < 0x7e8 || count > SIZE_MAX / 20 || count * 20 != size || at > observed.size ||
                    size > observed.size - at) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.cdn.kapi_cdn_catalog_table_range_differs"));
                    return false;
                }
                Bytes rows;
                if (!read_bytes(opened, at, static_cast<std::size_t>(size), rows, operation_failure, cancel)) {
                    return false;
                }
                built->catalog_revisions.push_back(*observed.revision_key());
                for (std::size_t row = 0; row < count; ++row) {
                    if ((row & 4095) == 0) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    std::uint64_t k;
                    if (!u64(rows, row * 20, k, operation_failure)) {
                        return false;
                    }
                    std::uint64_t packed;
                    if (!u64(rows, row * 20 + 8, packed, operation_failure)) {
                        return false;
                    }
                    if (packed >> 32) {
                        operation_failure = invalid(
                            qcodex::localization::message("message.cdn.cdn_catalog_entry_is_not_a_remote_only_key"));
                        return false;
                    }
                    Index::Descriptor value{static_cast<std::size_t>((packed >> 1) & 0x3fffffff),
                        file,
                        static_cast<std::uint8_t>(packed & 1)};
                    const auto old = built->objects.find(k);
                    if (old == built->objects.end()) {
                        built->objects.emplace(k, value);
                    } else if (!old->second.ambiguous) {
                        if (old->second.size != value.size || old->second.flags != value.flags) {
                            old->second.ambiguous = true;
                        } else {
                            old->second = value;
                        }
                    }
                }
                if (!files[file]->verify(operation_failure)) {
                    return false;
                }
            }
            std::vector<std::filesystem::path> current_paths;
            if (!catalogs(root, current_paths, operation_failure, cancel)) {
                return false;
            }
            if (current_paths != paths) {
                operation_failure = diagnostics::Failure{
                    "source_changed", qcodex::localization::message("message.cdn.cdn_catalog_membership_changed")};
                return false;
            }
            built->bytes =
                built->objects.size() * (sizeof(std::uint64_t) + sizeof(Index::Descriptor) + 32) + signature.size();
            if (!cpu->manage(built, built->bytes, operation_failure)) {
                return false;
            }
            cached = std::move(built);
            if (reusable) {
                std::shared_ptr<const Index> retired;
                {
                    const std::lock_guard lock(mutex);
                    auto &previous = indices[root];
                    retired = std::exchange(previous, cached);
                }
            }
        }
        for (const auto &file : files) {
            if (!file->verify(operation_failure)) {
                return false;
            }
        }
        auto inputs = std::make_shared<CdnInputs>();
        inputs->root = root;
        inputs->paths = std::move(paths);
        inputs->files = std::move(files);
        if (!inputs->verify(operation_failure)) {
            return false;
        }
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        build.publish(cached);
        output.view = std::make_shared<const View>(View{std::move(cached), std::move(inputs)});
        return true;
    }
    bool CdnStore::find(const std::filesystem::path &root,
        std::uint64_t key,
        Entry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const ReadSession *session) {
        QCODEX_MEASURE_SCOPE(Ff25::FindCdnCatalogObject);
        ReadSession local;
        if (!session) {
            if (!prepare_session(root, local, operation_failure, cancel)) {
                return false;
            }
            session = &local;
        }
        if (!session->view || session->view->index->root != root) {
            operation_failure = {"invalid_cdn_session", "CDN session differs from its source root"};
            return false;
        }
        const auto &cached = session->view->index;
        const auto it = cached->objects.find(key);
        if (it == cached->objects.end()) {
            operation_failure = diagnostics::Failure{"missing_stream",
                qcodex::localization::message(
                    "message.cdn.stream_is_absent_from_local_cdn_catalogs", {std::format("{:016x}", key)})};
            return false;
        }
        const auto &value = it->second;
        if (value.ambiguous) {
            operation_failure = diagnostics::Failure{"ambiguous_stream",
                qcodex::localization::message("message.cdn.cdn_key_has_different_catalog_descriptors")};
            return false;
        }
        if (!value.size) {
            operation_failure = invalid("CDN wire object is empty");
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = Entry{key,
            value.size,
            value.flags,
            cached->paths.at(value.catalog),
            cached->catalog_revisions.at(value.catalog),
            session->view->inputs->files};
        return true;
    }
    std::shared_ptr<std::timed_mutex> CdnStore::gate(const std::string &id) {
        const std::lock_guard lock(mutex);
        std::erase_if(gates, [](const auto &pair) {
            return pair.second.expired();
        });
        if (auto old = gates[id].lock()) {
            return old;
        }
        auto value = std::make_shared<std::timed_mutex>();
        gates[id] = value;
        return value;
    }
    bool CdnStore::read(const std::filesystem::path &root,
        const Streams &streams,
        std::uint64_t key,
        std::size_t expected,
        CdnData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::StreamProgressSink &progress,
        const ReadSession *session) {
        return read_impl(root,
            streams,
            key,
            expected,
            Lookup::required_image,
            operation_output,
            operation_failure,
            cancel,
            progress,
            session);
    }
    bool CdnStore::read_available_image(const std::filesystem::path &root,
        const Streams &streams,
        std::uint64_t key,
        std::size_t expected,
        CdnData &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const asset::StreamProgressSink &progress,
        const ReadSession *session) {
        return read_impl(
            root, streams, key, expected, Lookup::available_image, output, failure, stop, progress, session);
    }
    bool CdnStore::read_cached_shader(const std::filesystem::path &root,
        const Streams &streams,
        std::uint64_t key,
        std::size_t expected,
        CdnData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        return read_impl(
            root, streams, key, expected, Lookup::cached_shader, operation_output, operation_failure, cancel, {});
    }
    bool CdnStore::read_impl(const std::filesystem::path &root,
        const Streams &streams,
        std::uint64_t key,
        std::size_t expected,
        Lookup lookup,
        CdnData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::StreamProgressSink &progress,
        const ReadSession *session) {
        QCODEX_MEASURE_SCOPE(Ff25::ReadCdnObject);
        const bool strict = lookup == Lookup::cached_shader;
        if (!expected) {
            operation_failure = invalid("CDN decoded object is empty");
            return false;
        }
        Entry entry;
        if (!find(root, key, entry, operation_failure, cancel, session)) {
            return false;
        }
        const auto description = source_description();
        std::string catalog_path;
        if (!io::encode_path(entry.catalog, catalog_path, operation_failure)) {
            return false;
        }
        const cdn_cache::Identity identity{catalog_path,
            entry.sha,
            description.identity.family_id,
            entry.flags,
            description.identity.format_version,
            std::format("{:016x}", key),
            description.identity.provider_id,
            entry.size};
        const auto directory = this->cache / description.identity.format_version;
        const auto url = object_url(key, entry.size, entry.flags);
        const auto paired = directory / L"xpak_cache";
        const cdn_cache::Descriptor descriptor{key, entry.size, expected, entry.flags, identity, url};
        auto *available = lookup == Lookup::available_image && session && session->view
            ? session->view->cache_packages.get()
            : nullptr;
        const auto finish =
            [&](CdnData data, CdnData &operation_output, diagnostics::Failure &operation_failure) -> bool {
            for (const auto &file : entry.files) {
                if (!file->verify(operation_failure)) {
                    return false;
                }

                data.leases.push_back(file);
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            operation_output = std::move(data);
            return true;
        };
        const auto hit = [&](CdnData data, CdnData &operation_output, diagnostics::Failure &operation_failure) -> bool {
            CdnData verified;
            if (!finish(std::move(data), verified, operation_failure)) {
                return false;
            }
            if (progress) {
                progress({asset::StreamPhase::cache, entry.size, entry.size, std::format("{:016x}", key)});
            }
            operation_output = std::move(verified);
            return true;
        };
        std::optional<diagnostics::Failure> game_failure;
        const auto read_game = [&](std::optional<CdnData> &operation_output,
                                   diagnostics::Failure &operation_failure) -> bool {
            std::optional<qcodex::asset_readers::ff25::native::CdnData> read_value;
            diagnostics::Failure read_failure;
            const auto game_cache = root.parent_path() / L"xpak_cache";
            const bool read = available
                ? available->game.read(game_cache, streams, descriptor, false, read_value, read_failure, cancel)
                : cdn_cache::read(game_cache, streams, descriptor, false, read_value, read_failure, cancel);
            if (read) {
                operation_output = std::move(read_value);
                return true;
            }
            const auto &error = read_failure;
            if (important(error)) {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            if (strict && error.code == "invalid_stream") {
                game_failure = error;
            }
            operation_output = std::optional<CdnData>{};
            return true;
        };
        const auto owned = [&](std::optional<CdnData> &operation_output,
                               diagnostics::Failure &operation_failure) -> bool {
            std::optional<qcodex::asset_readers::ff25::native::CdnData> read_value;
            diagnostics::Failure read_failure;
            const bool read = available
                ? available->owned.read(paired, streams, descriptor, true, read_value, read_failure, cancel)
                : cdn_cache::read(paired, streams, descriptor, true, read_value, read_failure, cancel);
            if (read) {
                operation_output = std::move(read_value);
                return true;
            }
            const auto &error = read_failure;
            if (strict || important(error) || error.code == "invalid_stream") {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            operation_output = std::optional<CdnData>{};
            return true;
        };
        std::optional<CdnData> game;
        if (!read_game(game, operation_failure)) {
            return false;
        }
        if (game) {
            return hit(std::move(*game), operation_output, operation_failure);
        }
        std::optional<CdnData> cached;
        if (!owned(cached, operation_failure)) {
            return false;
        }
        if (cached) {
            return hit(std::move(*cached), operation_output, operation_failure);
        }
        if (strict) {
            if (game_failure) {
                operation_failure = diagnostics::Failure(*game_failure);
                return false;
            }
            operation_failure = diagnostics::Failure{"missing_stream",
                localization::message(
                    "message.cdn.shader_stream_is_absent_from_verified_offline_caches", {std::format("{:016x}", key)})};
            return false;
        }
        if (lookup == Lookup::available_image) {
            operation_failure = {"missing_stream", "Image stream is absent from available local data and caches"};
            return false;
        }
        std::string id;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(identity, id)) {
            operation_failure = invalid(glz::format_error(error, id));
            return false;
        }
        std::string tag;
        if (!crypto::sha256(std::as_bytes(std::span(id)), tag, operation_failure, cancel)) {
            return false;
        }
        std::string gate_root;
        if (!io::encode_path(directory, gate_root, operation_failure)) {
            return false;
        }
        auto object_gate = gate(gate_root + ":" + tag);
        std::unique_lock<std::timed_mutex> lock(*object_gate, std::defer_lock);
        while (!lock.try_lock_for(std::chrono::milliseconds(50))) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        std::optional<CdnData> locked_game;
        if (!read_game(locked_game, operation_failure)) {
            return false;
        }
        if (locked_game) {
            return hit(std::move(*locked_game), operation_output, operation_failure);
        }
        std::optional<CdnData> locked_cache;
        if (!owned(locked_cache, operation_failure)) {
            return false;
        }
        if (locked_cache) {
            return hit(std::move(*locked_cache), operation_output, operation_failure);
        }

        if (!writable(directory, root, operation_failure)) {
            return false;
        }

        std::vector<std::uint8_t> wire;
        diagnostics::Failure wire_failure;
        auto request = http::HttpModule::Get().CreateRequest();
        request->SetURL(url);
        request->SetResponseSizeLimit(entry.size);
        request->OnRequestProgress().BindLambda([&](http::RequestPtr, std::uint64_t received, std::uint64_t total) {
            if (progress) {
                progress({asset::StreamPhase::download, received, total, std::format("{:016x}", key)});
            }
        });
        http::ResponsePtr response;
        if (!request->ProcessRequestSync(response, wire_failure, cancel)) {
            operation_failure = wire_failure;
            return false;
        }
        if (response->status_code != 200 || response->content.size() != entry.size ||
            (!response->GetHeader("Content-Encoding").empty() &&
                response->GetHeader("Content-Encoding") != "identity")) {
            operation_failure = {"invalid_cdn",
                std::format(
                    "CDN HTTP {} or object length/encoding differs from its declaration", response->status_code)};
            return false;
        }
        wire = response->content;
        std::vector<std::uint8_t> decoded;
        if (!streams.decode_download(wire, key, expected, decoded, operation_failure, cancel)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        std::optional<CdnData> downloaded_game;
        if (!read_game(downloaded_game, operation_failure)) {
            return false;
        }
        if (downloaded_game) {
            if (downloaded_game->data.bytes != decoded) {
                operation_failure = diagnostics::Failure{
                    "ambiguous_stream", localization::message("message.cdn.game_cache_differs_from_downloaded_object")};
                return false;
            }
            return finish(std::move(*downloaded_game), operation_output, operation_failure);
        }
        std::optional<CdnData> downloaded_cache;
        if (!owned(downloaded_cache, operation_failure)) {
            return false;
        }
        if (downloaded_cache) {
            if (downloaded_cache->data.bytes != decoded) {
                operation_failure = diagnostics::Failure{"ambiguous_stream",
                    localization::message("message.cdn.owned_cache_differs_from_downloaded_object")};
                return false;
            }
            return finish(std::move(*downloaded_cache), operation_output, operation_failure);
        }
        if (!writable(paired, root, operation_failure)) {
            return false;
        }

        for (const auto &file : entry.files) {
            if (!file->verify(operation_failure)) {
                return false;
            }
        }
        if (!cdn_cache::publish(paired, descriptor, wire, decoded, operation_failure, cancel)) {
            return false;
        }

        std::optional<qcodex::asset_readers::ff25::native::CdnData> found;
        if (!cdn_cache::read(paired, streams, descriptor, true, found, operation_failure, cancel)) {
            return false;
        }
        if (!found) {
            operation_failure = invalid(localization::message("message.cdn.published_kapi_cache_object_is_missing"));
            return false;
        }
        found->data.source = url;
        return hit(std::move(*found), operation_output, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native

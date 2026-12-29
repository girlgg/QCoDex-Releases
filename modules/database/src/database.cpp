#include "storage.hpp"
#include <qcodex/io/error.hpp>
#include <chrono>
#include <algorithm>
#include <random>
#include <map>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database {
    Database::Database(std::shared_ptr<State> state, memory::Reclaimer pressure)
        : state(std::move(state)), version_repository(this->state), asset_repository(this->state),
          dictionary_repository(this->state), reference_repository(this->state), pressure(std::move(pressure)) {}
    Database::~Database() = default;
    std::shared_ptr<memory::Budget> Database::memory_budget() const {
        return state->memory;
    }
    std::unique_ptr<Database> Database::open(
        const std::filesystem::path &path, std::shared_ptr<memory::Budget> memory, diagnostics::Failure &failure) {
        std::error_code error;
        auto absolute = std::filesystem::absolute(path, error).lexically_normal();
        if (error) {
            failure = {"database_io", io::error_message(error), diagnostics::FailureKind::error, error};
            return nullptr;
        }
        std::filesystem::create_directories(absolute.parent_path(), error);
        if (error) {
            failure = {"database_io", io::error_message(error), diagnostics::FailureKind::error, error};
            return nullptr;
        }
        auto state = std::make_shared<State>();
        state->path = std::move(absolute);
        state->memory = std::move(memory);
        auto pressure = state->memory->reclaimer([weak = std::weak_ptr<State>(state)] {
            if (const auto owner = weak.lock()) {
                {
                    const std::lock_guard lock(owner->search_mutex);
                    owner->search_candidates.clear();
                }
                std::vector<storage::ConnectionOwner> retired;
                const std::unique_lock lock(owner->pool_mutex, std::try_to_lock);
                if (lock.owns_lock()) {
                    retired.swap(owner->pool);
                }
                const std::unique_lock observer_lock(owner->view_mutex, std::try_to_lock);
                if (observer_lock.owns_lock() && owner->observer) {
                    sqlite3_db_release_memory(owner->observer->handle());
                    owner->observer.get_deleter().charge->sample(*owner->observer);
                }
            }
        }, 1);
        storage::Lease lease;
        if (!lease.acquire(state, failure)) {
            return nullptr;
        }
        auto &db = *lease.db;
        if (!storage::initialize_schema(db, state->path, failure)) {
            failure.message += " [database.schema]";
            return nullptr;
        }
        if (!storage::initialize_asset_search(db, failure)) {
            failure.message += " [database.search]";
            return nullptr;
        }
        if (!storage::open_connection(
                state->path, false, state->memory, state->memory->policy().observer, state->observer, failure)) {
            return nullptr;
        }
        std::random_device entropy;
        state->view_id = ((static_cast<std::uint64_t>(entropy()) << 32) | entropy()) & INT64_MAX;
        return std::unique_ptr<Database>(new Database(std::move(state), std::move(pressure)));
    }
    ReadSession::ReadSession() = default;
    ReadSession::ReadSession(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}
    ReadSession::~ReadSession() = default;
    ReadSession::ReadSession(ReadSession &&) noexcept = default;
    ReadSession &ReadSession::operator=(ReadSession &&) noexcept = default;
    bool Database::read(
        ReadSession &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        std::unique_lock view_lock(state->view_mutex, std::defer_lock);
        while (!view_lock.try_lock_for(std::chrono::milliseconds(10))) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        state->observer->set_stop_token(stop);
        // 每轮独立事务；采样间发生提交时析构回滚后重试，不能把新标识配到旧视图。
        while (true) {
            std::int64_t before, after, pinned;
            if (!sqlite::read_scalar(*state->observer, "PRAGMA data_version", before, operation_failure)) {
                state->observer->set_stop_token({});
                return false;
            }
            storage::Transaction tx;
            if (!tx.begin(*lease.db, false, operation_failure) ||
                !sqlite::read_scalar(
                    *lease.db, "SELECT rootpage FROM sqlite_schema LIMIT 1", pinned, operation_failure) ||
                !sqlite::read_scalar(*state->observer, "PRAGMA data_version", after, operation_failure)) {
                state->observer->set_stop_token({});
                return false;
            }
            if (before != after) {
                continue;
            }
            state->observer->set_stop_token({});
            state->observer.get_deleter().charge->sample(*state->observer);
            if (state->observed_version != after) {
                state->observed_version = after;
                state->view_id = (state->view_id + 1) & INT64_MAX;
            }
            operation_output =
                ReadSession(std::make_unique<ReadSession::Impl>(std::move(lease), std::move(tx), state->view_id));
            return true;
        }
    }
    std::uint64_t ReadSession::view_id() const {
        return impl->view_id;
    }
    bool ReadSession::versions(std::vector<Version> &output, diagnostics::Failure &failure) const {
        return storage::versions(*impl->lease.db, output, failure);
    }
    bool ReadSession::files(Id version, std::vector<File> &output, diagnostics::Failure &failure) const {
        return storage::files(*impl->lease.db, version, output, failure);
    }
    bool ReadSession::file(
        Id version, std::string_view relative_path, std::optional<File> &output, diagnostics::Failure &failure) const {
        return storage::file(*impl->lease.db, version, relative_path, output, failure);
    }
    bool ReadSession::inputs_for_file(Id file, std::vector<File> &output, diagnostics::Failure &failure) const {
        return storage::inputs_for_file(*impl->lease.db, file, output, failure);
    }
    bool ReadSession::version(Id id, Version &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT root_path,catalog_revision,names_revision FROM versions WHERE id=?",
                failure) ||
            !query.bind(1, id, failure)) {
            return false;
        }
        const auto row = query.step(failure);
        if (row == sqlite::Step::failed) {
            return false;
        }
        if (row != sqlite::Step::row) {
            failure = {"source_changed", "Registered source root was removed"};
            return false;
        }
        Version result;
        result.id = id;
        result.catalog_revision = query.number(1);
        result.names_revision = query.number(2);
        if (!io::decode_path(query.text(0), result.root, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool ReadSession::file(Id id, File &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT id,version_id,relative_path,size,modified_time FROM version_files WHERE id=?",
                failure) ||
            !query.bind(1, id, failure)) {
            return false;
        }
        const auto step = query.step(failure);
        if (step == sqlite::Step::failed) {
            return false;
        }
        if (step != sqlite::Step::row) {
            failure = {"source_changed", "Indexed source was removed"};
            return false;
        }
        output = storage::file(query);
        return true;
    }
    bool ReadSession::name_counts(
        Id version, std::uint64_t &named, std::uint64_t &completed, diagnostics::Failure &failure) const {
        storage::Query names, indices;
        if (!names.prepare(*impl->lease.db,
                "SELECT COALESCE(sum(s.named),0) FROM source_summaries s JOIN version_files f ON f.id=s.file_id WHERE f.version_id=?",
                failure) ||
            !names.bind(1, version, failure) || names.step(failure) == sqlite::Step::failed ||
            !indices.prepare(*impl->lease.db,
                "SELECT count(*) FROM file_name_indices n JOIN version_files f ON f.id=n.file_id WHERE f.version_id=?",
                failure) ||
            !indices.bind(1, version, failure) || indices.step(failure) == sqlite::Step::failed) {
            return false;
        }
        named = names.number(0);
        completed = indices.number(0);
        return true;
    }
    bool ReadSession::pending_file_names(
        Id version, std::string_view reader, std::vector<std::string> &output, diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Database::CheckFileNameCoverage);
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                R"sql(
SELECT f.relative_path FROM version_files f JOIN index_units u ON u.file_id=f.id AND u.source_key=''
LEFT JOIN file_name_indices n ON n.file_id=f.id
WHERE f.version_id=? AND (n.file_id IS NULL OR n.revision<>u.revision OR n.reader_revision<>?)
)sql",
                failure) ||
            !query.bind(1, version, failure) || !query.bind(2, reader, failure)) {
            return false;
        }
        std::vector<std::string> paths;
        sqlite::Step step;
        while ((step = query.step(failure)) == sqlite::Step::row) {
            paths.push_back(query.text(0));
        }
        if (step == sqlite::Step::failed) {
            return false;
        }
        output = std::move(paths);
        return true;
    }
    bool ReadSession::match_direct_names(Id version,
        std::string_view directory,
        std::string_view type,
        std::uint64_t (*hash_name)(std::string_view),
        std::uint64_t key,
        std::vector<std::string> &ids,
        diagnostics::Failure &failure) const {
        if (!hash_name) {
            failure = {"invalid_argument", "Direct name lookup requires a hash function"};
            return false;
        }
        auto &index = impl->direct_names;
        if (index.version != version || index.directory != directory || index.type != type ||
            index.hash_name != hash_name) {
            QCODEX_MEASURE_SCOPE(Database::IndexDirectNames);
            index = {};
            storage::Query query;
            if (!query.prepare(*impl->lease.db,
                    R"sql(
SELECT n.name, a.id
FROM version_files f
CROSS JOIN index_units u ON u.file_id=f.id
CROSS JOIN assets a ON a.unit_id=u.id AND a.type_id=?3
CROSS JOIN asset_names n ON n.asset_id=a.id AND n.language='' AND n.origin='direct'
WHERE f.version_id=?1 AND substr(f.relative_path,1,length(?2))=?2
AND instr(substr(f.relative_path,length(?2)+1),char(92))=0
)sql",
                    failure) ||
                !query.bind(1, version, failure) || !query.bind(2, directory, failure) ||
                !query.bind(3, type, failure)) {
                return false;
            }
            sqlite::Step step;
            while ((step = query.step(failure)) == sqlite::Step::row) {
                if (index.rows.size() == index.rows.capacity()) {
                    const auto capacity = std::max<std::size_t>(4096, index.rows.size() * 2);
                    if (!impl->lease.state->memory->grow(
                            index.memory, capacity * sizeof(index.rows.front()), failure)) {
                        index = {};
                        return false;
                    }
                    index.rows.reserve(capacity);
                }
                index.rows.emplace_back(hash_name(query.text(0)), query.number(1));
            }
            if (step == sqlite::Step::failed) {
                index = {};
                return false;
            }
            std::ranges::sort(index.rows);
            index.memory.observe(index.rows.capacity() * sizeof(index.rows.front()), true);
            index.version = version;
            index.directory = directory;
            index.type = type;
            index.hash_name = hash_name;
        }
        // 类型索引覆盖行号；先筛文本，只为命中项访问带原生定位载荷的资产表。
        storage::Query locate;
        if (!locate.prepare(
                *impl->lease.db, "SELECT lower(hex(substr(locator,1,32))) FROM assets WHERE id=?", failure)) {
            return false;
        }
        std::vector<std::string> result;
        for (const auto &row : std::ranges::equal_range(index.rows, key, {}, &std::pair<std::uint64_t, Id>::first)) {
            if (!locate.bind(1, row.second, failure) || locate.step(failure) != sqlite::Step::row) {
                return false;
            }
            result.push_back(locate.text(0));
            if (!locate.reset(failure)) {
                return false;
            }
        }
        ids = std::move(result);
        return true;
    }
    bool ReadSession::display_name_coverage(Id version,
        std::span<const std::string> types,
        std::vector<DisplayNameCoverage> &output,
        diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Database::DisplayNameCoverage);
        std::vector<DisplayNameCoverage> coverage;
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                R"sql(
SELECT f.relative_path,u.provider,u.family,u.format_version,u.reader_revision,
       coalesce(n.reader_revision,''),a.type_id,count(*),
       group_concat(lower(hex(substr(a.locator,1,32))),'') FILTER (WHERE b.root_asset_id IS NULL)
FROM assets a JOIN index_units u ON u.id=a.unit_id
JOIN version_files f ON f.id=u.file_id
LEFT JOIN asset_name_indices n ON n.asset_id=a.id
LEFT JOIN assembly_browser b ON b.root_asset_id=a.id AND b.revision=2
WHERE f.version_id=? AND a.type_id=?
GROUP BY f.relative_path,u.provider,u.family,u.format_version,u.reader_revision,n.reader_revision
)sql",
                failure)) {
            return false;
        }
        for (const auto &type : types) {
            if (!query.bind(1, version, failure) || !query.bind(2, type, failure)) {
                return false;
            }
            sqlite::Step step;
            while ((step = query.step(failure)) == sqlite::Step::row) {
                coverage.push_back({query.text(0),
                    query.text(1),
                    query.text(2),
                    query.text(3),
                    query.text(4),
                    query.text(5),
                    query.text(6),
                    static_cast<std::uint64_t>(query.number(7))});
                const auto ids = query.text(8);
                if (ids.size() % 64 != 0) {
                    failure = {"invalid_asset_id", "Assembly coverage contains an incomplete asset identity"};
                    return false;
                }
                for (std::size_t offset = 0; offset < ids.size(); offset += 64) {
                    coverage.back().missing_roots.push_back(ids.substr(offset, 64));
                }
            }
            if (step == sqlite::Step::failed || !query.reset(failure)) {
                return false;
            }
        }
        output = std::move(coverage);
        return true;
    }
    bool ReadSession::display_names_ready(
        Id asset, std::string_view reader, bool &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(
                *impl->lease.db, "SELECT 1 FROM asset_name_indices WHERE asset_id=? AND reader_revision=?", failure) ||
            !query.bind(1, asset, failure) || !query.bind(2, reader, failure)) {
            return false;
        }
        const auto row = query.step(failure);
        if (row == sqlite::Step::failed) {
            return false;
        }
        output = row == sqlite::Step::row;
        return true;
    }
    bool ReadSession::display_name_states(Id version,
        std::span<const std::vector<std::uint8_t>> identities,
        std::vector<DisplayNameState> &output,
        diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Database::DisplayNameStates);
        if (identities.size() > 512) {
            failure = {"invalid_query", "Display name state batch exceeds 512 identities"};
            return false;
        }
        std::string sql = "SELECT 1 FROM assets WHERE substr(locator,1,32) IN (";
        for (std::size_t i = 0; i < identities.size(); ++i) {
            if (identities[i].size() != 32) {
                failure = {"invalid_asset_id", "Asset identity must contain 32 bytes"};
                return false;
            }
            sql += i ? ",?" : "?";
        }
        sql += ") GROUP BY substr(locator,1,32) HAVING count(*)>1 LIMIT 1";
        storage::Query unique;
        if (!unique.prepare(*impl->lease.db, sql, failure)) {
            return false;
        }
        for (std::size_t i = 0; i < identities.size(); ++i) {
            if (!unique.blob(static_cast<int>(i + 1), identities[i], failure)) {
                return false;
            }
        }
        const auto duplicate = unique.step(failure);
        if (duplicate == sqlite::Step::failed) {
            return false;
        }
        if (duplicate == sqlite::Step::row) {
            failure = {"ambiguous_asset", "Asset locator identity is not unique"};
            return false;
        }
        AssetQuery request;
        request.version = version;
        request.identities.emplace(identities.begin(), identities.end());
        request.summarize = false;
        request.limit = 512;
        AssetPage page;
        if (!storage::assets(*impl->lease.db, request, page, failure)) {
            return false;
        }
        std::vector<DisplayNameState> result;
        std::map<Id, std::size_t> positions;
        sql = "SELECT asset_id,reader_revision FROM asset_name_indices WHERE asset_id IN (";
        for (auto &asset : page.assets) {
            sql += result.empty() ? "?" : ",?";
            positions.emplace(asset.id, result.size());
            result.push_back({std::move(asset), {}});
        }
        sql += ')';
        storage::Query ready;
        if (!ready.prepare(*impl->lease.db, sql, failure)) {
            return false;
        }
        for (std::size_t i = 0; i < result.size(); ++i) {
            if (!ready.bind(static_cast<int>(i + 1), result[i].asset.id, failure)) {
                return false;
            }
        }
        for (;;) {
            const auto row = ready.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            result[positions.at(ready.number(0))].reader_revision = ready.text(1);
        }
        QCODEX_MEASURE_COUNT(Database::DisplayNameStateAssets, result.size());
        output = std::move(result);
        return true;
    }
    bool ReadSession::derivation_ready(
        const NameReadiness &request, bool &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT 1 FROM file_name_indices WHERE file_id=? AND reader_revision=? AND revision=?",
                failure) ||
            !query.bind(1, request.file, failure) || !query.bind(2, request.reader_revision, failure) ||
            !query.bind(3, request.revision, failure)) {
            return false;
        }
        const auto row = query.step(failure);
        if (row == sqlite::Step::failed) {
            return false;
        }
        output = row == sqlite::Step::row;
        return true;
    }
    bool ReadSession::source(Id file, IndexBinding &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT provider,family,format_version,adapter_revision,reader_revision,revision,format,source_key,object_revision,"
                "COALESCE((SELECT layout_revision FROM source_summaries WHERE file_id=?1),'') "
                "FROM index_units WHERE file_id=?1 AND source_key=''",
                failure) ||
            !query.bind(1, file, failure)) {
            return false;
        }
        const auto row = query.step(failure);
        if (row == sqlite::Step::failed) {
            return false;
        }
        if (row != sqlite::Step::row) {
            failure = {"source_changed", "File has no successful source index"};
            return false;
        }
        output = {query.text(0),
            query.text(1),
            query.text(2),
            query.text(3),
            query.text(4),
            query.text(5),
            query.text(6),
            query.text(7).empty() ? std::nullopt : std::optional(query.text(7)),
            query.optional(8),
            query.text(9)};
        return true;
    }
    bool ReadSession::file_count(Id version, std::uint64_t &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT count(*) FROM source_summaries s JOIN version_files f ON f.id=s.file_id WHERE f.version_id=?",
                failure) ||
            !query.bind(1, version, failure) || query.step(failure) == sqlite::Step::failed) {
            return false;
        }
        output = query.number(0);
        return true;
    }
    bool ReadSession::query_indexes_ready(bool &ready, diagnostics::Failure &failure) const {
        if (!storage::asset_indexes_ready(*impl->lease.db, ready, failure)) {
            return false;
        }
        std::int64_t search_ready;
        if (!sqlite::read_scalar(
                *impl->lease.db, "SELECT ready FROM asset_search_state WHERE id=1", search_ready, failure)) {
            return false;
        }
        ready = ready && search_ready == 1;
        return true;
    }
    bool ReadSession::object_counts(
        Id version, std::vector<std::pair<Id, std::uint64_t>> &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT s.file_id,s.objects FROM source_summaries s JOIN version_files f ON f.id=s.file_id WHERE f.version_id=? AND s.objects>0",
                failure) ||
            !query.bind(1, version, failure)) {
            return false;
        }
        std::vector<std::pair<Id, std::uint64_t>> result;
        for (;;) {
            const auto row = query.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            result.emplace_back(query.number(0), query.number(1));
        }
        output = std::move(result);
        return true;
    }
    bool ReadSession::object_count(Id version, std::uint64_t &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT COALESCE(sum(s.objects),0) FROM source_summaries s JOIN version_files f ON f.id=s.file_id WHERE f.version_id=?",
                failure) ||
            !query.bind(1, version, failure) || query.step(failure) != sqlite::Step::row) {
            return false;
        }
        output = query.number(0);
        return true;
    }
    bool ReadSession::name_objects(Id file,
        std::optional<std::uint64_t> after,
        std::vector<NameObject> &output,
        diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Database::NameObjectPage);
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                R"sql(
WITH page AS MATERIALIZED (
 SELECT file_id,object_key,format,ordinal,offset,size,remote_only,ordinal_base
 FROM source_objects WHERE file_id=?1 AND ordinal>COALESCE(?2,-1) AND ordinal_base IS NOT NULL
 ORDER BY ordinal LIMIT 1024
)
SELECT p.object_key,p.format,p.ordinal,p.offset,p.size,p.remote_only,p.ordinal_base,u.object_revision,c.type_id,c.assets
FROM page p LEFT JOIN index_units u ON u.file_id=p.file_id AND u.source_key=p.object_key
LEFT JOIN unit_type_counts c ON c.unit_id=u.id ORDER BY p.ordinal,c.type_id
)sql",
                failure) ||
            !query.bind(1, file, failure) || !query.bind(2, after, failure)) {
            return false;
        }
        std::vector<NameObject> page;
        for (;;) {
            const auto row = query.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            if (query.null(7)) {
                failure = {"invalid_object_binding", "Embedded directory object has no content revision"};
                return false;
            }
            if (page.empty() || page.back().object.ordinal != query.number(2)) {
                auto &object = page.emplace_back().object;
                object.file = file;
                object.key = query.text(0);
                object.format = query.text(1);
                object.ordinal = query.number(2);
                object.offset = query.number(3);
                object.size = query.number(4);
                object.remote_only = query.number(5) != 0;
                object.ordinal_base = query.number(6);
                object.content_revision = query.text(7);
            }
            if (!query.null(8)) {
                page.back().types.push_back(query.text(8));
                page.back().object.declared_slots += query.number(9);
            }
        }
        output = std::move(page);
        return true;
    }
    bool ReadSession::name_identities(Id file,
        std::span<const NameTargetKey> keys,
        std::vector<NameIdentity> &output,
        diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Database::NameIdentities);
        if (keys.empty() || keys.size() > 512) {
            failure = {"invalid_query", "Name verification requires 1 to 512 targets"};
            return false;
        }
        std::string sql = "WITH wanted(pos,unit,ordinal) AS (VALUES ";
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (i) {
                sql += ",";
            }
            sql += "(" + std::to_string(i) + ",?,?)";
        }
        sql += R"sql()
SELECT w.pos,a.id,a.type_id,a.native_key,a.locator FROM wanted w
CROSS JOIN index_units u ON u.file_id=? AND u.source_key=w.unit
CROSS JOIN assets a ON a.unit_id=u.id AND a.ordinal=w.ordinal ORDER BY w.pos
)sql";
        storage::Query query;
        if (!query.prepare(*impl->lease.db, sql, failure)) {
            return false;
        }
        int at = 1;
        for (const auto &key : keys) {
            if (!query.bind(at++, key.unit, failure) || !query.bind(at++, key.ordinal, failure)) {
                return false;
            }
        }
        if (!query.bind(at, file, failure)) {
            return false;
        }
        std::vector<NameIdentity> result;
        result.reserve(keys.size());
        for (;;) {
            const auto row = query.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            if (query.number(0) != result.size()) {
                break;
            }
            result.push_back({query.number(1), query.text(2), query.optional(3), query.bytes(4)});
        }
        if (result.size() != keys.size()) {
            failure = {"invalid_name_evidence", "Name evidence does not identify its current asset and input"};
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool ReadSession::unit_types(Id file,
        const std::optional<std::string> &unit,
        std::vector<std::pair<std::string, std::uint64_t>> &output,
        diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT a.type_id,sum(a.assets) FROM unit_type_counts a JOIN index_units u ON u.id=a.unit_id WHERE u.file_id=?1 AND (?2 IS NULL OR u.source_key=?2) GROUP BY a.type_id ORDER BY a.type_id",
                failure) ||
            !query.bind(1, file, failure) || !query.bind(2, unit, failure)) {
            return false;
        }
        std::vector<std::pair<std::string, std::uint64_t>> result;
        for (;;) {
            const auto row = query.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            result.emplace_back(query.text(0), query.number(1));
        }
        output = std::move(result);
        return true;
    }
    bool ReadSession::objects(
        const SourceObjectQuery &request, SourceObjectPage &output, diagnostics::Failure &failure) const {
        if (!request.limit || request.limit > 1000) {
            failure = {"invalid_query", "Object page size must be between 1 and 1000"};
            return false;
        }
        const std::string from =
            " FROM source_objects o JOIN version_files f ON f.id=o.file_id LEFT JOIN index_units u ON u.file_id=o.file_id AND u.source_key=o.object_key";
        std::string where = " WHERE f.version_id=?";
        if (request.file) {
            where += " AND o.file_id=?";
        }
        if (request.files) {
            where += request.files->empty() ? " AND 0" : " AND o.file_id IN (";
            for (std::size_t n = 0; n < request.files->size(); ++n) {
                where += n ? ",?" : "?";
            }
            if (!request.files->empty()) {
                where += ")";
            }
        }
        if (!request.path_prefix.empty()) {
            where += " AND f.relative_path LIKE ? ESCAPE '\\' COLLATE NOCASE";
        }
        if (!request.text.empty()) {
            where += " AND instr(o.object_key,?)>0";
        }
        if (!request.format.empty()) {
            where += " AND o.format=?";
        }
        if (request.content_only) {
            where += " AND o.ordinal_base IS NOT NULL";
        }
        const auto bind = [&](storage::Query &query, bool page) {
            int at = 1;
            if (!query.bind(at++, request.version, failure) ||
                (request.file && !query.bind(at++, *request.file, failure))) {
                return false;
            }
            if (request.files) {
                for (const auto file : *request.files) {
                    if (!query.bind(at++, file, failure)) {
                        return false;
                    }
                }
            }
            if ((!request.path_prefix.empty() &&
                    !query.bind(at++, storage::like(request.path_prefix).substr(1), failure)) ||
                (!request.text.empty() && !query.bind(at++, request.text, failure)) ||
                (!request.format.empty() && !query.bind(at++, request.format, failure))) {
                return false;
            }
            return !page || (query.bind(at++, request.limit, failure) && query.bind(at, request.offset, failure));
        };
        SourceObjectPage result;
        storage::Query count, query;
        if (!count.prepare(*impl->lease.db, "SELECT count(*)" + from + where, failure) || !bind(count, false) ||
            count.step(failure) != sqlite::Step::row ||
            !query.prepare(*impl->lease.db,
                "SELECT o.file_id,o.object_key,o.format,o.ordinal,o.offset,o.size,o.remote_only,o.ordinal_base,u.object_revision,(SELECT count(*) FROM assets a WHERE a.unit_id=u.id)" +
                    from + where + " ORDER BY f.relative_path COLLATE NOCASE,f.id,o.ordinal LIMIT ? OFFSET ?",
                failure) ||
            !bind(query, true)) {
            return false;
        }
        result.matched = count.number(0);
        for (;;) {
            const auto row = query.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            SourceObject object;
            object.file = query.number(0);
            object.key = query.text(1);
            object.format = query.text(2);
            object.ordinal = query.number(3);
            object.offset = query.number(4);
            object.size = query.number(5);
            object.remote_only = query.number(6) != 0;
            if (!query.null(7)) {
                if (query.null(8)) {
                    failure = {"invalid_object_binding", "Embedded directory object has no content revision"};
                    return false;
                }
                object.ordinal_base = query.number(7);
                object.content_revision = query.optional(8);
                object.declared_slots = query.number(9);
            }
            result.objects.push_back(std::move(object));
        }
        output = std::move(result);
        return true;
    }
    bool ReadSession::asset_count(Id version, std::uint64_t &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT COALESCE(sum(s.assets),0) FROM source_summaries s JOIN version_files f ON f.id=s.file_id WHERE f.version_id=?",
                failure) ||
            !query.bind(1, version, failure) || query.step(failure) == sqlite::Step::failed) {
            return false;
        }
        output = query.number(0);
        return true;
    }
    bool ReadSession::type_counts(
        Id version, std::vector<std::pair<std::string, std::uint64_t>> &output, diagnostics::Failure &failure) const {
        storage::Query query;
        if (!query.prepare(*impl->lease.db,
                "SELECT a.type_id,sum(a.assets) FROM unit_type_counts a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id WHERE f.version_id=? GROUP BY a.type_id ORDER BY a.type_id",
                failure) ||
            !query.bind(1, version, failure)) {
            return false;
        }
        std::vector<std::pair<std::string, std::uint64_t>> result;
        for (;;) {
            const auto row = query.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            result.emplace_back(query.text(0), query.number(1));
        }
        output = std::move(result);
        return true;
    }
    bool ReadSession::query(const AssetQuery &query, AssetPage &output, diagnostics::Failure &failure) const {
        return storage::assets(*impl->lease.db, query, output, failure, impl->lease.state.get(), view_id());
    }
    bool ReadSession::asset(
        std::span<const std::uint8_t> id, Asset &output, diagnostics::Failure &failure, Id dictionary) const {
        return storage::asset(*impl->lease.db, id, dictionary, output, failure);
    }
    bool ReadSession::asset_by_id(Id id, Asset &output, diagnostics::Failure &failure, Id dictionary) const {
        return storage::asset_by_id(*impl->lease.db, id, dictionary, output, failure);
    }
    bool ReadSession::dictionary_status(Id id, names::Status &output, diagnostics::Failure &failure) const {
        return storage::status(*impl->lease.db, id, output, failure);
    }
    bool ReadSession::dictionary_page(
        Id id, const names::Query &query, names::Page &output, diagnostics::Failure &failure) const {
        return storage::dictionary_page(*impl->lease.db, id, query.domain, query, output, failure);
    }
    bool ReadSession::dictionary_candidates(Id id,
        std::string_view domain,
        names::Key key,
        std::vector<std::string> &output,
        diagnostics::Failure &failure) const {
        return storage::dictionary_candidates(*impl->lease.db, id, domain, key, output, failure);
    }
    bool ReadSession::dictionary_sources(std::vector<DictionarySource> &output, diagnostics::Failure &failure) const {
        return storage::sources(*impl->lease.db, output, failure);
    }
    bool ReadSession::lookup(
        Id source, const DictionaryLookup &query, names::Snapshot &output, diagnostics::Failure &failure) const {
        return storage::lookup(*impl->lease.db, source, query, output, failure);
    }
    bool ReadSession::references(
        Id root, std::vector<ReferenceGraph> &output, diagnostics::Failure &failure, bool reverse) const {
        return storage::references(*impl->lease.db, root, reverse, output, failure);
    }
    bool Database::maintain(
        Maintenance &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        std::unique_lock lock(state->writer, std::defer_lock);
        while (!lock.try_lock_for(std::chrono::milliseconds(10))) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        Maintenance result;
        std::error_code error;
        result.before = std::filesystem::file_size(state->path, error);
        if (error) {
            operation_failure = diagnostics::Failure{"database_io", io::error_message(error)};
            return false;
        }
        if (!lease.db->execute("PRAGMA optimize;VACUUM;", operation_failure)) {
            return false;
        }

        int frames = 0, copied = 0;
        const auto code =
            sqlite3_wal_checkpoint_v2(lease.db->handle(), nullptr, SQLITE_CHECKPOINT_PASSIVE, &frames, &copied);
        if (code != SQLITE_OK && code != SQLITE_BUSY) {
            operation_failure = lease.db->failure(code);
            return false;
        }
        result.checkpoint_complete = code == SQLITE_OK && frames <= copied;
        result.after = std::filesystem::file_size(state->path, error);
        if (error) {
            operation_failure = diagnostics::Failure{"database_io", io::error_message(error)};
            return false;
        }
        auto wal = state->path;
        wal += "-wal";
        if (std::filesystem::exists(wal, error)) {
            result.wal = std::filesystem::file_size(wal, error);
        }
        if (error) {
            operation_failure = diagnostics::Failure{"database_io", io::error_message(error)};
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::database

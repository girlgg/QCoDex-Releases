#include "storage.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>
#include <format>
#include <qcodex/io/error.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <cwctype>
#include <set>
#include <map>
#include <tuple>
#include <chrono>

namespace qcodex::database {
    namespace {
        constexpr auto incoming_names_sql =
            "CREATE TEMP TABLE IF NOT EXISTS incoming_names(ordinal INTEGER NOT NULL,language TEXT NOT NULL,name TEXT NOT NULL,origin TEXT NOT NULL,import_key TEXT NOT NULL,PRIMARY KEY(ordinal,language,name,origin,import_key)) WITHOUT ROWID;";
    }

    namespace storage {
        File file(const Query &q) {
            return {q.number(0), q.number(1), q.text(2), q.number(3), q.integer(4)};
        }
        bool versions(Connection &db, std::vector<Version> &operation_output, diagnostics::Failure &operation_failure) {
            Query q;
            if (!q.prepare(db,
                    "SELECT id,root_path,catalog_revision,names_revision FROM versions ORDER BY id",
                    operation_failure)) {
                return false;
            }
            std::vector<Version> result;
            while (true) {
                diagnostics::Failure row_failure;
                const auto row_state = q.step(row_failure);
                if (row_state == sqlite::Step::failed) {
                    operation_failure = row_failure;
                    return false;
                }
                const bool row = row_state == sqlite::Step::row;
                if (!row) {
                    break;
                }
                std::filesystem::path root;
                if (!io::decode_path(q.text(1), root, operation_failure)) {
                    return false;
                }
                result.push_back({q.number(0), std::move(root), q.number(2), q.number(3)});
            }
            operation_output = std::move(result);
            return true;
        }
        bool files(
            Connection &db, Id version, std::vector<File> &operation_output, diagnostics::Failure &operation_failure) {
            Query q;
            if (!q.prepare(db,
                    "SELECT id,version_id,relative_path,size,modified_time FROM version_files f WHERE version_id=? AND EXISTS(SELECT 1 FROM index_units u WHERE u.file_id=f.id) ORDER BY relative_path",
                    operation_failure)) {
                return false;
            }
            if (!q.bind(1, version, operation_failure)) {
                return false;
            }

            std::vector<File> result;
            while (true) {
                diagnostics::Failure row_failure;
                const auto row_state = q.step(row_failure);
                if (row_state == sqlite::Step::failed) {
                    operation_failure = row_failure;
                    return false;
                }
                const bool row = row_state == sqlite::Step::row;
                if (!row) {
                    break;
                }
                result.push_back(file(q));
            }
            operation_output = std::move(result);
            return true;
        }
        bool check_version(Connection &db, const Version &expected, diagnostics::Failure &failure) {
            std::string path;
            if (!io::encode_path(io::path_key(expected.root), path, failure)) {
                return false;
            }
            Query query;
            if (!query.prepare(db, "SELECT root_path FROM versions WHERE id=?", failure) ||
                !query.bind(1, expected.id, failure)) {
                return false;
            }
            const auto step = query.step(failure);
            if (step == sqlite::Step::failed) {
                return false;
            }
            if (step != sqlite::Step::row || query.text(0) != path) {
                failure = {"source_changed", "A registered input root changed during preparation"};
                return false;
            }
            return true;
        }
        bool check_file(Connection &db, const File &expected, diagnostics::Failure &operation_failure) {
            Query q;
            if (!q.prepare(db,
                    "SELECT id,version_id,relative_path,size,modified_time FROM version_files WHERE id=?",
                    operation_failure)) {
                return false;
            }
            if (!q.bind(1, expected.id, operation_failure)) {
                return false;
            }

            diagnostics::Failure row_failure;
            const auto row_state = q.step(row_failure);
            if (row_state == sqlite::Step::failed) {
                operation_failure = row_failure;
                return false;
            }
            const bool row = row_state == sqlite::Step::row;
            if (!row) {
                operation_failure = diagnostics::Failure{"source_changed", "Indexed source was removed"};
                return false;
            }
            const auto current = file(q);
            if (current.version != expected.version || current.relative_path != expected.relative_path ||
                current.size != expected.size || current.modified_time != expected.modified_time) {
                operation_failure = diagnostics::Failure{"source_changed", "Indexed source changed during preparation"};
                return false;
            }
            return true;
        }
        bool invalidate(Connection &db,
            std::span<const Id> changed,
            diagnostics::Failure &operation_failure,
            std::vector<std::filesystem::path> *affected_sources) {
            // 暂存属于当前独占连接；调用方写事务保证闭包和后续清理共同回滚。
            if (!db.execute("CREATE TEMP TABLE IF NOT EXISTS invalidated_files(id INTEGER PRIMARY KEY);"
                            "CREATE TEMP TABLE IF NOT EXISTS invalidated_versions(id INTEGER PRIMARY KEY);"
                            "DELETE FROM invalidated_files;DELETE FROM invalidated_versions;",
                    operation_failure)) {
                return false;
            }
            Query seed;
            if (!seed.prepare(db, "INSERT OR IGNORE INTO invalidated_files VALUES(?)", operation_failure)) {
                return false;
            }
            for (Id id : changed) {
                if (!seed.bind(1, id, operation_failure) || seed.step(operation_failure) == sqlite::Step::failed ||
                    !seed.reset(operation_failure)) {
                    return false;
                }
            }
            if (!db.execute(R"sql(
WITH RECURSIVE affected(id) AS (
    SELECT id FROM invalidated_files
    UNION
    SELECT d.file_id FROM file_dependencies d JOIN affected a ON d.dependency_file_id=a.id
) INSERT OR IGNORE INTO invalidated_files SELECT id FROM affected;
INSERT INTO invalidated_versions SELECT DISTINCT version_id FROM version_files
    WHERE id IN (SELECT id FROM invalidated_files);
)sql",
                    operation_failure)) {
                return false;
            }
            if (affected_sources) {
                Query affected;
                if (!affected.prepare(db,
                        R"sql(
SELECT DISTINCT v.root_path,f.relative_path FROM reference_graphs g
JOIN assets root ON root.id=g.root_asset_id JOIN index_units u ON u.id=root.unit_id
JOIN version_files f ON f.id=u.file_id JOIN versions v ON v.id=f.version_id
WHERE u.file_id IN (SELECT id FROM invalidated_files) OR EXISTS(
    SELECT 1 FROM reference_nodes n JOIN assets a ON a.id=n.asset_id JOIN index_units target ON target.id=a.unit_id
    WHERE n.graph_id=g.id AND target.file_id IN (SELECT id FROM invalidated_files))
UNION
SELECT DISTINCT v.root_path,f.relative_path FROM name_dependencies n
JOIN version_files input ON input.version_id=n.version_id AND input.relative_path=n.relative_path
JOIN assets a ON a.id=n.asset_id JOIN index_units u ON u.id=a.unit_id
JOIN version_files f ON f.id=u.file_id JOIN versions v ON v.id=f.version_id
WHERE input.id IN (SELECT id FROM invalidated_files)
)sql",
                        operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto row = affected.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    std::filesystem::path root, relative;
                    if (!io::decode_path(affected.text(0), root, operation_failure) ||
                        !io::decode_path(affected.text(1), relative, operation_failure)) {
                        return false;
                    }
                    affected_sources->push_back(root / relative);
                }
            }
            return db.execute(R"sql(
DELETE FROM reference_graphs WHERE root_asset_id IN (
    SELECT a.id FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id
    WHERE u.file_id IN (SELECT id FROM invalidated_files)
) OR id IN (
    SELECT n.graph_id FROM reference_nodes n JOIN assets a ON a.id=n.asset_id JOIN index_units u ON u.id=a.unit_id
    WHERE u.file_id IN (SELECT id FROM invalidated_files)
);
DELETE FROM asset_names WHERE language<>'' AND asset_id IN (
    SELECT n.asset_id FROM name_dependencies n JOIN version_files f
    ON f.version_id=n.version_id AND f.relative_path=n.relative_path
    WHERE f.id IN (SELECT id FROM invalidated_files)
);
DELETE FROM display_name_details WHERE asset_id IN (
    SELECT n.asset_id FROM name_dependencies n JOIN version_files f
    ON f.version_id=n.version_id AND f.relative_path=n.relative_path
    WHERE f.id IN (SELECT id FROM invalidated_files)
);
DELETE FROM asset_name_indices WHERE asset_id IN (
    SELECT n.asset_id FROM name_dependencies n JOIN version_files f
    ON f.version_id=n.version_id AND f.relative_path=n.relative_path
    WHERE f.id IN (SELECT id FROM invalidated_files)
);
UPDATE versions SET catalog_revision=catalog_revision+1 WHERE id IN (SELECT version_id FROM version_files WHERE id IN (SELECT id FROM invalidated_files));
DELETE FROM invalidated_files;DELETE FROM invalidated_versions;
)sql",
                operation_failure);
        }
        /** @brief 新建语言包不会出现在旧来源依赖中，按本次写入的候选键使同目录目标失效。 */
        bool invalidate_name_lookups(
            Connection &db, Id file, std::vector<std::filesystem::path> &affected, diagnostics::Failure &failure) {
            Query matches;
            if (!matches.prepare(db,
                    R"sql(
SELECT DISTINCT l.asset_id,v.root_path,owner.relative_path,f.relative_path
FROM version_files f
JOIN versions v ON v.id=f.version_id
JOIN index_units u ON u.file_id=f.id
JOIN unit_type_counts t ON t.unit_id=u.id
CROSS JOIN assets a ON a.unit_id=u.id AND a.type_id=t.type_id
CROSS JOIN name_lookup_inputs l ON l.type_id=a.type_id AND l.key_domain=a.key_domain AND l.name_key=a.name_key
JOIN assets root ON root.id=l.asset_id
JOIN index_units r ON r.id=root.unit_id
JOIN version_files owner ON owner.id=r.file_id AND owner.version_id=f.version_id
WHERE f.id=? AND EXISTS(SELECT 1 FROM name_lookup_inputs k WHERE k.type_id=t.type_id)
)sql",
                    failure) ||
                !matches.bind(1, file, failure)) {
                return false;
            }
            std::vector<Id> stale;
            std::set<std::filesystem::path> paths;
            sqlite::Step step;
            while ((step = matches.step(failure)) == sqlite::Step::row) {
                std::filesystem::path root, owner, input;
                if (!io::decode_path(matches.text(1), root, failure) ||
                    !io::decode_path(matches.text(2), owner, failure) ||
                    !io::decode_path(matches.text(3), input, failure)) {
                    return false;
                }
                if (owner.parent_path() == input.parent_path()) {
                    stale.push_back(matches.number(0));
                    paths.insert(root / owner);
                }
            }
            if (step == sqlite::Step::failed) {
                return false;
            }
            if (stale.empty()) {
                return true;
            }
            for (const auto sql : {"DELETE FROM asset_names WHERE language<>'' AND asset_id=?",
                     "DELETE FROM display_name_details WHERE asset_id=?",
                     "DELETE FROM asset_name_indices WHERE asset_id=?"}) {
                Query remove;
                if (!remove.prepare(db, sql, failure)) {
                    return false;
                }
                for (const auto id : stale) {
                    if (!remove.bind(1, id, failure) || remove.step(failure) == sqlite::Step::failed ||
                        !remove.reset(failure)) {
                        return false;
                    }
                }
            }
            affected.insert(affected.end(), paths.begin(), paths.end());
            return true;
        }
        /** @brief 汇总当前事务实际写入的文件，保持每个文件贡献一次目录修订。 */
        bool summarize_index_batch(Connection &db, diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Database::SummarizeIndexBatch);
            return db.execute(R"sql(
INSERT INTO unit_type_counts
SELECT u.id,a.type_id,count(*) FROM temp.index_publication_files f
CROSS JOIN index_units u ON u.file_id=f.id
CROSS JOIN assets a ON a.unit_id=u.id GROUP BY u.id,a.type_id;
INSERT INTO source_summaries(file_id,assets,objects,named)
SELECT f.id,
    (SELECT coalesce(sum(c.assets),0) FROM index_units u
        JOIN unit_type_counts c ON c.unit_id=u.id WHERE u.file_id=f.id),
    (SELECT count(*) FROM source_objects o WHERE o.file_id=f.id),
    (SELECT count(DISTINCT n.asset_id) FROM index_units u JOIN assets a ON a.unit_id=u.id
        JOIN asset_names n ON n.asset_id=a.id WHERE u.file_id=f.id AND n.language='')
FROM temp.index_publication_files f WHERE 1
ON CONFLICT(file_id) DO UPDATE SET assets=excluded.assets,objects=excluded.objects,named=excluded.named;
WITH changes AS (
    SELECT v.version_id,count(*) AS count FROM temp.index_publication_files f
    JOIN version_files v ON v.id=f.id GROUP BY v.version_id
)
UPDATE versions SET catalog_revision=catalog_revision+changes.count FROM changes
WHERE versions.id=changes.version_id;
)sql",
                failure);
        }
        bool summarize_names(Connection &db,
            std::span<const Id> files,
            diagnostics::Failure &failure,
            const NameWriteObserver &observe) {
            QCODEX_MEASURE_SCOPE(Database::SummarizeNames);
            if (files.empty()) {
                return true;
            }
            Query update, version, revision;
            if (!update.prepare(db,
                    "UPDATE source_summaries SET named=(SELECT count(DISTINCT n.asset_id) FROM index_units u JOIN assets a ON a.unit_id=u.id JOIN asset_names n ON n.asset_id=a.id WHERE u.file_id=?1 AND n.language='') WHERE file_id=?1",
                    failure) ||
                !version.prepare(db, "SELECT version_id FROM version_files WHERE id=?", failure) ||
                !revision.prepare(db, "UPDATE versions SET names_revision=names_revision+1 WHERE id=?", failure)) {
                return false;
            }
            std::set<Id> versions;
            std::size_t summarized = 0;
            for (const auto file : files) {
                if (observe && summarized % 8 == 0) {
                    observe(NameWriteStep::summarize, summarized, files.size());
                }
                if (!update.bind(1, file, failure) || update.step(failure) == sqlite::Step::failed ||
                    !update.reset(failure) || !version.bind(1, file, failure)) {
                    return false;
                }
                const auto row = version.step(failure);
                if (row == sqlite::Step::failed) {
                    return false;
                }
                if (row == sqlite::Step::row) {
                    versions.insert(version.number(0));
                }
                if (!version.reset(failure)) {
                    return false;
                }
                ++summarized;
            }
            for (const auto id : versions) {
                if (!revision.bind(1, id, failure) || revision.step(failure) == sqlite::Step::failed ||
                    !revision.reset(failure)) {
                    return false;
                }
            }
            return true;
        }
    } // namespace storage
    bool VersionRepository::list(
        std::vector<Version> &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        std::vector<Version> database_value;
        if (!storage::versions(*lease.db, database_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(database_value);
        return true;
    }
    namespace {
        bool normalized(
            const std::filesystem::path &root, std::string &operation_output, diagnostics::Failure &operation_failure) {
            std::error_code error;
            auto path = std::filesystem::weakly_canonical(root, error);
            if (error) {
                operation_failure = diagnostics::Failure{"database_path", io::error_message(error)};
                return false;
            }
            std::string output;
            if (!io::encode_path(io::path_key(path), output, operation_failure)) {
                return false;
            }
            operation_output = std::move(output);
            return true;
        }
    } // namespace
    bool VersionRepository::add(const std::filesystem::path &root,
        Version &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        std::string path;
        if (!normalized(root, path, operation_failure)) {
            return false;
        }
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        // 结束用于查重的 SQLite statement，再进行后续写入；保留查询句柄的 finalize 边界。
        {
            storage::Query existing;
            if (!existing.prepare(write.db(), "SELECT id FROM versions WHERE root_path=?", operation_failure)) {
                return false;
            }
            if (!existing.bind(1, path, operation_failure)) {
                return false;
            }

            diagnostics::Failure found_failure;
            const auto found_state = existing.step(found_failure);
            if (found_state == sqlite::Step::failed) {
                operation_failure = found_failure;
                return false;
            }
            const bool found = found_state == sqlite::Step::row;
            if (found) {
                std::filesystem::path decoded;
                if (!io::decode_path(path, decoded, operation_failure)) {
                    return false;
                }
                operation_output = std::move(Version{existing.number(0), std::move(decoded)});
                return true;
            }
        }
        storage::Query q;
        if (!q.prepare(write.db(),
                "INSERT INTO versions(id,root_path) VALUES((random()&4611686018427387903)+1,?) ON CONFLICT(root_path) DO UPDATE SET root_path=excluded.root_path RETURNING id",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, path, operation_failure)) {
            return false;
        }

        diagnostics::Failure query_value_failure;
        if (q.step(query_value_failure) == sqlite::Step::failed) {
            operation_failure = query_value_failure;
            return false;
        }
        const auto id = q.number(0);
        if (!q.reset(operation_failure)) {
            return false;
        }

        if (!write.commit(operation_failure)) {
            return false;
        }

        std::filesystem::path decoded;
        if (!io::decode_path(path, decoded, operation_failure)) {
            return false;
        }
        operation_output = std::move(Version{id, std::move(decoded)});
        return true;
    }
    namespace {
        bool relocate_version(std::shared_ptr<State> state,
            Id id,
            const std::filesystem::path &root,
            const Version *expected,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::string path;
            if (!normalized(root, path, operation_failure)) {
                return false;
            }
            storage::Write write;
            if (!write.begin(state, operation_failure, stop)) {
                return false;
            }
            if (expected && !storage::check_version(write.db(), *expected, operation_failure)) {
                return false;
            }
            std::vector<File> files;
            if (!storage::files(write.db(), id, files, operation_failure)) {
                return false;
            }
            std::vector<Id> ids;
            for (const auto &f : files) {
                ids.push_back(f.id);
            }
            if (!storage::invalidate(write.db(), ids, operation_failure)) {
                return false;
            }

            storage::Query drop;
            if (!drop.prepare(write.db(), "DELETE FROM version_files WHERE version_id=?", operation_failure)) {
                return false;
            }
            if (!drop.bind(1, id, operation_failure)) {
                return false;
            }

            if (drop.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            storage::Query q;
            if (!q.prepare(write.db(), "UPDATE versions SET root_path=? WHERE id=?", operation_failure)) {
                return false;
            }
            if (!q.bind(1, path, operation_failure)) {
                return false;
            }

            if (!q.bind(2, id, operation_failure)) {
                return false;
            }

            if (q.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            return write.commit(operation_failure);
        }
        bool remove_version(std::shared_ptr<State> state,
            Id id,
            const Version *expected,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            storage::Write write;
            if (!write.begin(state, operation_failure, stop)) {
                return false;
            }
            if (expected && !storage::check_version(write.db(), *expected, operation_failure)) {
                return false;
            }
            std::vector<File> files;
            if (!storage::files(write.db(), id, files, operation_failure)) {
                return false;
            }
            std::vector<Id> ids;
            for (const auto &f : files) {
                ids.push_back(f.id);
            }
            if (!storage::invalidate(write.db(), ids, operation_failure)) {
                return false;
            }

            storage::Query q;
            if (!q.prepare(write.db(), "DELETE FROM versions WHERE id=?", operation_failure)) {
                return false;
            }
            if (!q.bind(1, id, operation_failure)) {
                return false;
            }

            diagnostics::Failure query_value_failure;
            if (q.step(query_value_failure) == sqlite::Step::failed) {
                operation_failure = query_value_failure;
                return false;
            }
            return write.commit(operation_failure);
        }
    } // namespace
    bool VersionRepository::matches(
        const Version &expected, diagnostics::Failure &failure, std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, failure, stop)) {
            return false;
        }
        return storage::check_version(*lease.db, expected, failure);
    }
    bool VersionRepository::relocate(
        Id id, const std::filesystem::path &root, diagnostics::Failure &failure, std::stop_token stop) const {
        return relocate_version(state, id, root, nullptr, failure, stop);
    }
    bool VersionRepository::relocate(const Version &expected,
        const std::filesystem::path &root,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        return relocate_version(state, expected.id, root, &expected, failure, stop);
    }
    bool VersionRepository::remove(Id id, diagnostics::Failure &failure, std::stop_token stop) const {
        return remove_version(state, id, nullptr, failure, stop);
    }
    bool VersionRepository::remove(const Version &expected, diagnostics::Failure &failure, std::stop_token stop) const {
        return remove_version(state, expected.id, &expected, failure, stop);
    }
    bool VersionRepository::indexed_sources(const Version &expected,
        std::vector<IndexedSource> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, failure, stop)) {
            return false;
        }
        std::string root;
        if (!io::encode_path(expected.root, root, failure)) {
            return false;
        }
        storage::Query query;
        if (!query.prepare(*lease.db,
                R"sql(
SELECT f.relative_path,u.provider,u.family,u.format_version,u.adapter_revision,iv.root_path,i.relative_path,
 u.reader_revision,coalesce(s.layout_revision,''),
 EXISTS(SELECT 1 FROM file_dependencies other WHERE other.file_id=f.id AND other.input_slot<>1)
FROM versions v
JOIN version_files f ON f.version_id=v.id
JOIN index_units u ON u.file_id=f.id AND u.source_key=''
LEFT JOIN source_summaries s ON s.file_id=f.id
LEFT JOIN file_dependencies d ON d.file_id=f.id AND d.input_slot=1
LEFT JOIN version_files i ON i.id=d.dependency_file_id
LEFT JOIN versions iv ON iv.id=i.version_id
WHERE v.id=? AND v.root_path=?
ORDER BY f.relative_path
)sql",
                failure) ||
            !query.bind(1, expected.id, failure) || !query.bind(2, root, failure)) {
            return false;
        }
        std::vector<IndexedSource> sources;
        for (;;) {
            const auto step = query.step(failure);
            if (step == sqlite::Step::failed) {
                return false;
            }
            if (step == sqlite::Step::done) {
                break;
            }
            std::filesystem::path relative;
            if (!io::decode_path(query.text(0), relative, failure)) {
                return false;
            }
            IndexedSource source{expected.root / relative,
                {},
                query.text(1),
                query.text(2),
                query.text(3),
                query.text(4),
                query.text(7),
                query.text(8),
                query.number(9) != 0};
            if (!query.null(5)) {
                std::filesystem::path dependency_root, dependency_relative;
                if (!io::decode_path(query.text(5), dependency_root, failure) ||
                    !io::decode_path(query.text(6), dependency_relative, failure)) {
                    return false;
                }
                source.first_dependency = dependency_root / dependency_relative;
            }
            sources.push_back(std::move(source));
        }
        output = std::move(sources);
        return true;
    }
    bool VersionRepository::files(Id version,
        std::vector<File> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        std::vector<File> database_value;
        if (!storage::files(*lease.db, version, database_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(database_value);
        return true;
    }
    bool storage::file(Connection &db,
        Id version,
        std::string_view relative_path,
        std::optional<File> &operation_output,
        diagnostics::Failure &operation_failure) {
        storage::Query query;
        if (!query.prepare(db,
                "SELECT id,version_id,relative_path,size,modified_time FROM version_files WHERE version_id=? AND relative_path=?",
                operation_failure)) {
            return false;
        }
        if (!query.bind(1, version, operation_failure)) {
            return false;
        }

        if (!query.bind(2, relative_path, operation_failure)) {
            return false;
        }

        diagnostics::Failure found_failure;
        const auto found_state = query.step(found_failure);
        if (found_state == sqlite::Step::failed) {
            operation_failure = found_failure;
            return false;
        }
        const bool found = found_state == sqlite::Step::row;
        if (!found) {
            operation_output = std::move(std::optional<File>{});
            return true;
        }
        operation_output = std::move(std::optional<File>{storage::file(query)});
        return true;
    }

    bool VersionRepository::file(Id version,
        std::string_view relative_path,
        std::optional<File> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        return storage::file(*lease.db, version, relative_path, operation_output, operation_failure);
    }
    bool VersionRepository::inputs(Id version,
        std::vector<File> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        storage::Query q;
        if (!q.prepare(*lease.db,
                R"sql(WITH RECURSIVE inputs(id) AS (SELECT id FROM version_files WHERE version_id=? UNION SELECT d.dependency_file_id FROM file_dependencies d JOIN inputs i ON d.file_id=i.id) SELECT f.id,f.version_id,f.relative_path,f.size,f.modified_time FROM version_files f JOIN inputs i ON i.id=f.id ORDER BY f.id)sql",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, version, operation_failure)) {
            return false;
        }

        std::vector<File> result;
        while (true) {
            diagnostics::Failure row_failure;
            const auto row_state = q.step(row_failure);
            if (row_state == sqlite::Step::failed) {
                operation_failure = row_failure;
                return false;
            }
            const bool row = row_state == sqlite::Step::row;
            if (!row) {
                break;
            }
            result.push_back(storage::file(q));
        }
        operation_output = std::move(result);
        return true;
    }
    namespace storage {
        bool inputs_for_file(
            Connection &db, Id id, std::vector<File> &operation_output, diagnostics::Failure &operation_failure) {
            storage::Query q;
            // 固定由单来源的递归输入驱动主键查找；反向联接会为每个候选扫描整个 version_files。
            if (!q.prepare(db,
                    R"sql(WITH RECURSIVE inputs(id) AS (SELECT id FROM version_files WHERE id=? UNION SELECT d.dependency_file_id FROM file_dependencies d JOIN inputs i ON d.file_id=i.id) SELECT f.id,f.version_id,f.relative_path,f.size,f.modified_time FROM inputs i CROSS JOIN version_files f ON f.id=i.id ORDER BY f.id)sql",
                    operation_failure)) {
                return false;
            }
            if (!q.bind(1, id, operation_failure)) {
                return false;
            }

            std::vector<File> result;
            while (true) {
                diagnostics::Failure row_failure;
                const auto row_state = q.step(row_failure);
                if (row_state == sqlite::Step::failed) {
                    operation_failure = row_failure;
                    return false;
                }
                const bool row = row_state == sqlite::Step::row;
                if (!row) {
                    break;
                }
                result.push_back(file(q));
            }
            operation_output = std::move(result);
            return true;
        }
    }
    bool VersionRepository::inputs_for_file(Id version,
        std::vector<File> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        return storage::inputs_for_file(*lease.db, version, operation_output, operation_failure);
    }
    bool storage::dependents(
        Connection &db, Id id, std::vector<File> &operation_output, diagnostics::Failure &operation_failure) {
        storage::Query q;
        if (!q.prepare(db,
                R"sql(WITH RECURSIVE affected(id) AS (SELECT file_id FROM file_dependencies WHERE dependency_file_id=? UNION SELECT d.file_id FROM file_dependencies d JOIN affected a ON d.dependency_file_id=a.id) SELECT f.id,f.version_id,f.relative_path,f.size,f.modified_time FROM version_files f JOIN affected a ON a.id=f.id)sql",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, id, operation_failure)) {
            return false;
        }

        std::vector<File> result;
        while (true) {
            diagnostics::Failure row_failure;
            const auto row_state = q.step(row_failure);
            if (row_state == sqlite::Step::failed) {
                operation_failure = row_failure;
                return false;
            }
            const bool row = row_state == sqlite::Step::row;
            if (!row) {
                break;
            }
            result.push_back(storage::file(q));
        }
        operation_output = std::move(result);
        return true;
    }

    bool VersionRepository::dependents(Id id,
        std::vector<File> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        return storage::dependents(*lease.db, id, operation_output, operation_failure);
    }
    bool VersionRepository::remove_files(
        std::span<const Id> ids, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        if (!storage::invalidate(write.db(), ids, operation_failure)) {
            return false;
        }

        storage::Query q;
        if (!q.prepare(write.db(), "DELETE FROM version_files WHERE id=?", operation_failure)) {
            return false;
        }
        for (auto id : ids) {
            if (!q.bind(1, id, operation_failure)) {
                return false;
            }

            diagnostics::Failure query_value_failure;
            if (q.step(query_value_failure) == sqlite::Step::failed) {
                operation_failure = query_value_failure;
                return false;
            }
            if (!q.reset(operation_failure)) {
                return false;
            }
        }
        return write.commit(operation_failure);
    }
    struct FileIndexImport::Impl {
        std::shared_ptr<State> owner;
        storage::ConnectionOwner connection;
        storage::Transaction transaction;
        storage::Query asset_insert, name_insert, unit_insert, type_insert, location_insert, codec_insert,
            object_insert;
        std::map<LocatorCodec, Id> codecs;
        std::optional<std::string> last_unit;
        std::string revision;
        std::uint64_t count = 0, bytes = 0;
        std::vector<std::string> types;
        bool published = false, sealed = false, cache_growth_refused = false;
        bool small_image = false, has_locations = false, has_names = false;

        /// @brief 仅在上一来源提交后重用连接和插入语句。清表和新数据同属下一次独占暂存事务。
        bool restart(diagnostics::Failure &failure, std::stop_token stop) {
            connection->set_stop_token(stop);
            if (!transaction.begin(*connection, false, failure) ||
                !connection->execute("DELETE FROM temp.incoming_assets;DELETE FROM temp.incoming_units;"
                                     "DELETE FROM temp.incoming_objects;DELETE FROM temp.incoming_types;"
                                     "DELETE FROM temp.incoming_locations;DELETE FROM temp.incoming_codecs;"
                                     "DELETE FROM temp.incoming_names",
                    failure)) {
                return false;
            }
            codecs.clear();
            last_unit.reset();
            revision.clear();
            count = 0;
            bytes = 0;
            types.clear();
            published = false;
            sealed = false;
            cache_growth_refused = false;
            small_image = false;
            has_locations = false;
            has_names = false;
            return true;
        }
    };
    FileIndexImport::FileIndexImport() = default;
    FileIndexImport::~FileIndexImport() = default;
    FileIndexImport::FileIndexImport(FileIndexImport &&) noexcept = default;
    FileIndexImport &FileIndexImport::operator=(FileIndexImport &&) noexcept = default;
    void FileIndexImport::set_stop_token(std::stop_token stop) {
        impl->connection->set_stop_token(stop);
    }
    std::uint64_t FileIndexImport::count() const {
        return impl ? impl->count : 0;
    }
    std::uint64_t FileIndexImport::bytes() const {
        return impl ? impl->bytes : 0;
    }
    bool FileIndexImport::reusable() const {
        return impl && impl->published && impl->small_image;
    }
    const std::vector<std::string> &FileIndexImport::types() const {
        return impl->types;
    }
    bool Database::prepare_file_index(
        FileIndexImport &staging, diagnostics::Failure &failure, std::stop_token stop) const {
        if (staging.reusable() && staging.impl->owner == state) {
            if (!staging.impl->restart(failure, stop)) {
                staging.impl.reset();
                return false;
            }
            return true;
        }
        auto prepared = std::make_unique<FileIndexImport::Impl>();
        // 暂存只使用 TEMP。独立的空 main 避免每份准备区都打开业务库、读取 schema 并持有 WAL 句柄。
        prepared->owner = state;
        if (!storage::open_connection(":memory:",
                true,
                state->memory,
                state->memory->policy().connection,
                prepared->connection,
                failure,
                stop)) {
            return false;
        }
        auto &db = *prepared->connection;
        const auto quota = prepared->connection.get_deleter().charge->pages.bytes();
        const auto main_kib = std::max<std::uint64_t>(1, state->memory->policy().observer / 1024);
        const auto cache_sql = "PRAGMA main.cache_size=-" + std::to_string(main_kib) + ";PRAGMA temp.cache_size=-" +
            std::to_string(std::max<std::uint64_t>(1, quota / 1024 - main_kib));
        if (!db.execute(cache_sql.c_str(), failure)) {
            return false;
        }
        if (!db.execute(
                "PRAGMA temp_store=FILE;"
                "CREATE TEMP TABLE incoming_assets(ordinal INTEGER PRIMARY KEY,type_id TEXT NOT NULL,native_key TEXT,key_domain TEXT,name_key INTEGER,locator BLOB NOT NULL,source_key TEXT NOT NULL,codec_id INTEGER NOT NULL);"
                "CREATE TEMP TABLE incoming_units(source_key TEXT PRIMARY KEY,provider TEXT,family TEXT,format_version TEXT,adapter_revision TEXT,reader_revision TEXT,revision TEXT,format TEXT,object_revision TEXT,native_ordinal INTEGER) WITHOUT ROWID;"
                "CREATE TEMP TABLE incoming_objects(source_key TEXT PRIMARY KEY,ordinal INTEGER NOT NULL,format TEXT NOT NULL,offset INTEGER NOT NULL,size INTEGER NOT NULL,remote_only INTEGER NOT NULL,ordinal_base INTEGER) WITHOUT ROWID;"
                "CREATE TEMP TABLE incoming_types(type_id TEXT PRIMARY KEY,display_name TEXT NOT NULL) WITHOUT ROWID;"
                "CREATE TEMP TABLE incoming_locations(ordinal INTEGER,input_slot INTEGER NOT NULL,offset INTEGER NOT NULL,stored_size INTEGER NOT NULL,logical_offset INTEGER NOT NULL,logical_size INTEGER NOT NULL,content_token BLOB NOT NULL,metadata BLOB NOT NULL,native_key TEXT NOT NULL,type_id TEXT NOT NULL,source_key TEXT NOT NULL);"
                "CREATE TEMP TABLE incoming_codecs(id INTEGER PRIMARY KEY,provider TEXT,format TEXT,version INTEGER);"
                "",
                failure) ||
            !db.execute(incoming_names_sql, failure) || !prepared->transaction.begin(db, false, failure) ||
            !prepared->asset_insert.prepare(db, "INSERT INTO temp.incoming_assets VALUES(?,?,?,?,?,?,?,?)", failure) ||
            !prepared->name_insert.prepare(
                db, "INSERT OR IGNORE INTO temp.incoming_names VALUES(?,?,?,?,?)", failure) ||
            !prepared->unit_insert.prepare(
                db, "INSERT OR IGNORE INTO temp.incoming_units VALUES(?,?,?,?,?,?,?,?,?,NULL)", failure) ||
            !prepared->type_insert.prepare(db, "INSERT OR IGNORE INTO temp.incoming_types VALUES(?,?)", failure) ||
            !prepared->location_insert.prepare(
                db, "INSERT INTO temp.incoming_locations VALUES(?,?,?,?,?,?,?,?,?,?,?)", failure) ||
            !prepared->codec_insert.prepare(db, "INSERT INTO temp.incoming_codecs VALUES(?,?,?,?)", failure) ||
            !prepared->object_insert.prepare(db, "INSERT INTO temp.incoming_objects VALUES(?,?,?,?,?,?,?)", failure)) {
            return false;
        }
        staging.impl = std::move(prepared);
        return true;
    }
    bool FileIndexImport::source(const IndexBinding &binding, diagnostics::Failure &failure) {
        if (impl->sealed) {
            failure = {"invalid_index_preparation", "Prepared source is already sealed"};
            return false;
        }
        const auto key = binding.object_key.value_or("");
        if (key.empty()) {
            impl->revision = binding.revision;
        }
        auto &unit = impl->unit_insert;
        if (impl->last_unit && *impl->last_unit == key) {
            return true;
        }
        if (!unit.bind(1, key, failure) || !unit.bind(2, binding.provider, failure) ||
            !unit.bind(3, binding.family, failure) || !unit.bind(4, binding.format_version, failure) ||
            !unit.bind(5, binding.adapter_revision, failure) || !unit.bind(6, binding.reader_revision, failure) ||
            !unit.bind(7, binding.revision, failure) || !unit.bind(8, binding.format, failure) ||
            !unit.bind(9, binding.object_revision, failure) || unit.step(failure) == sqlite::Step::failed ||
            !unit.reset(failure)) {
            return false;
        }
        impl->bytes += 128 + key.size() + binding.provider.size() + binding.family.size() +
            binding.format_version.size() + binding.adapter_revision.size() + binding.reader_revision.size() +
            binding.revision.size() + binding.format.size() +
            (binding.object_revision ? binding.object_revision->size() : 0);
        impl->last_unit = key;
        return true;
    }
    namespace {
        std::uint64_t location_bytes(std::span<const AssetLocation> locations) {
            std::uint64_t bytes = 0;
            for (const auto &location : locations) {
                bytes += 128 + location.content_token.size() + location.metadata.size() + location.native_key.size() +
                    location.type_id.size();
            }
            return bytes;
        }
        bool append_locations(storage::Query &insert_location,
            std::optional<Id> ordinal,
            const std::string &key,
            std::span<const AssetLocation> locations,
            diagnostics::Failure &failure) {
            for (const auto &location : locations) {
                if (!insert_location.bind(1, ordinal, failure) || !insert_location.bind(11, key, failure) ||
                    !insert_location.bind(2, location.component, failure) ||
                    !insert_location.bind(3, location.offset, failure) ||
                    !insert_location.bind(4, location.stored_size, failure) ||
                    !insert_location.bind(5, location.logical_offset, failure) ||
                    !insert_location.bind(6, location.logical_size, failure) ||
                    !insert_location.blob(7, location.content_token, failure) ||
                    !insert_location.blob(8, location.metadata, failure) ||
                    !insert_location.bind(9, location.native_key, failure) ||
                    !insert_location.bind(10, location.type_id, failure) ||
                    insert_location.step(failure) == sqlite::Step::failed || !insert_location.reset(failure)) {
                    return false;
                }
            }
            return true;
        }
    }
    bool FileIndexImport::unit(const IndexBinding &binding,
        std::uint64_t ordinal,
        std::span<const AssetLocation> locations,
        diagnostics::Failure &failure) {
        if (!source(binding, failure)) {
            return false;
        }
        impl->bytes += location_bytes(locations);
        impl->has_locations |= !locations.empty();
        storage::Query update;
        const auto key = binding.object_key.value_or("");
        return update.prepare(
                   *impl->connection, "UPDATE temp.incoming_units SET native_ordinal=? WHERE source_key=?", failure) &&
            update.bind(1, ordinal, failure) && update.bind(2, key, failure) &&
            update.step(failure) != sqlite::Step::failed &&
            append_locations(impl->location_insert, {}, key, locations, failure);
    }
    bool FileIndexImport::object(
        const IndexBinding &binding, const SourceObject &value, diagnostics::Failure &failure) {
        if (!impl || impl->sealed) {
            failure = {"invalid_index_preparation", "Prepared source is absent or sealed"};
            return false;
        }
        impl->bytes += 128 + value.key.size() + value.format.size();
        // 外部载荷对象只引用物理文件；有内嵌目录时才需要独立的资产索引单元。
        if (value.ordinal_base && !source(binding, failure)) {
            return false;
        }
        auto &query = impl->object_insert;
        return query.bind(1, value.key, failure) && query.bind(2, value.ordinal, failure) &&
            query.bind(3, value.format, failure) && query.bind(4, value.offset, failure) &&
            query.bind(5, value.size, failure) && query.bind(6, value.remote_only ? 1 : 0, failure) &&
            query.bind(7, value.ordinal_base, failure) && query.step(failure) != sqlite::Step::failed &&
            query.reset(failure);
    }
    bool FileIndexImport::append(std::span<const Asset> assets, diagnostics::Failure &failure) {
        if (!impl || impl->sealed || impl->published) {
            failure = {"invalid_index_preparation", "File index preparation is absent or already published"};
            return false;
        }
        for (const auto &asset : assets) {
            if (asset.locator.size() < 32) {
                failure = {"invalid_locator", "Occurrence locator has no source-bound identity"};
                return false;
            }
            const auto source_key = asset.binding.object_key.value_or("");
            if (!source(asset.binding, failure)) {
                return false;
            }
            const bool new_type = std::ranges::find(impl->types, asset.type_id) == impl->types.end();
            auto &type = impl->type_insert;
            if (new_type &&
                (!type.bind(1, asset.type_id, failure) || !type.bind(2, asset.type_name, failure) ||
                    type.step(failure) == sqlite::Step::failed || !type.reset(failure))) {
                return false;
            }
            auto [codec, fresh] = impl->codecs.try_emplace(asset.codec, impl->codecs.size() + 1);
            if (fresh) {
                auto &query = impl->codec_insert;
                if (!query.bind(1, codec->second, failure) || !query.bind(2, asset.codec.provider, failure) ||
                    !query.bind(3, asset.codec.format, failure) || !query.bind(4, asset.codec.version, failure) ||
                    query.step(failure) == sqlite::Step::failed || !query.reset(failure)) {
                    return false;
                }
            }
            auto &insert = impl->asset_insert;
            if (!insert.bind(1, asset.ordinal, failure) || !insert.bind(2, asset.type_id, failure) ||
                !insert.bind(3, asset.native_key, failure) || !insert.bind(4, asset.key_domain, failure) ||
                !insert.bind(5, asset.name_key, failure) || !insert.blob(6, asset.locator, failure) ||
                !insert.bind(7, source_key, failure) || !insert.bind(8, codec->second, failure) ||
                insert.step(failure) == sqlite::Step::failed || !insert.reset(failure) ||
                !storage::insert_names(impl->name_insert, asset.ordinal, asset.names, failure)) {
                return false;
            }
            if (!append_locations(impl->location_insert, asset.ordinal, source_key, asset.locations, failure)) {
                return false;
            }
            impl->bytes += 128 + asset.type_id.size() + asset.locator.size() +
                (asset.native_key ? asset.native_key->size() : 0) + (asset.key_domain ? asset.key_domain->size() : 0);
            for (const auto &name : asset.names) {
                impl->bytes +=
                    64 + name.language.size() + name.name.size() + name.origin.size() + name.import_key.size();
            }
            impl->bytes += location_bytes(asset.locations);
            impl->has_locations |= !asset.locations.empty();
            impl->has_names |= !asset.names.empty();
            ++impl->count;
            if (std::ranges::find(impl->types, asset.type_id) == impl->types.end()) {
                impl->types.push_back(asset.type_id);
            }
        }
        auto &charge = *impl->connection.get_deleter().charge;
        const auto &policy = charge.budget->policy();
        if (!impl->cache_growth_refused && impl->bytes > charge.pages.bytes() &&
            charge.pages.bytes() < policy.publication) {
            const auto desired = std::min(policy.publication, std::max(charge.pages.bytes() * 2, impl->bytes * 2));
            diagnostics::Failure growth_failure;
            if (charge.budget->grow(charge.pages, desired, growth_failure)) {
                const auto sql = "PRAGMA temp.cache_size=-" + std::to_string(desired / 1024 - policy.observer / 1024);
                if (!impl->connection->execute(sql.c_str(), failure)) {
                    return false;
                }
            } else {
                impl->cache_growth_refused = true;
            }
        }
        charge.sample(*impl->connection);
        return true;
    }
    struct FileIndexPublication::Impl {
        storage::Lease lease;
        /// @brief worker 启动前预留的页像转交窗口；避免缓存已满时写入方无法取得输入。
        memory::Lease image_charge;
        storage::ConnectionOwner connection;
        bool indexes_pending = false;
    };
    FileIndexPublication::FileIndexPublication() = default;
    FileIndexPublication::~FileIndexPublication() = default;
    FileIndexPublication::FileIndexPublication(FileIndexPublication &&) noexcept = default;
    FileIndexPublication &FileIndexPublication::operator=(FileIndexPublication &&) noexcept = default;
    bool FileIndexPublication::file(Id version,
        std::string_view relative_path,
        std::optional<File> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        impl->connection->set_stop_token(stop);
        return storage::file(*impl->connection, version, relative_path, output, failure);
    }
    bool FileIndexPublication::dependents(
        Id file, std::vector<File> &output, diagnostics::Failure &failure, std::stop_token stop) const {
        impl->connection->set_stop_token(stop);
        return storage::dependents(*impl->connection, file, output, failure);
    }
    bool FileIndexPublication::has_assets(
        Id file, bool &output, diagnostics::Failure &failure, std::stop_token stop) const {
        impl->connection->set_stop_token(stop);
        storage::Query query;
        if (!query.prepare(*impl->connection, "SELECT 1 FROM source_summaries WHERE file_id=? AND assets>0", failure) ||
            !query.bind(1, file, failure)) {
            return false;
        }
        const auto row = query.step(failure);
        if (row == sqlite::Step::failed) {
            return false;
        }
        output = row == sqlite::Step::row;
        return true;
    }
    bool Database::begin_file_publication(
        FileIndexPublication &output, diagnostics::Failure &failure, std::stop_token stop) const {
        auto writer = std::make_unique<FileIndexPublication::Impl>();
        if (!writer->lease.acquire(state, failure, stop)) {
            return false;
        }
        writer->connection = std::move(writer->lease.db);
        if (!state->memory->reserve(state->memory->policy().publication, writer->image_charge, failure)) {
            return false;
        }
        std::unique_lock lock(state->writer, std::defer_lock);
        while (!lock.try_lock_for(std::chrono::milliseconds(10))) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        auto &db = *writer->connection;
        storage::Transaction transaction;
        std::int64_t occupied;
        std::int64_t search_ready;
        bool ready;
        if (!transaction.begin(db, true, failure) ||
            !sqlite::read_scalar(db, "SELECT EXISTS(SELECT 1 FROM assets LIMIT 1)", occupied, failure) ||
            !storage::asset_indexes_ready(db, ready, failure) ||
            !sqlite::read_scalar(db, "SELECT ready FROM asset_search_state WHERE id=1", search_ready, failure)) {
            return false;
        }
        if (!occupied && ready &&
            !db.execute(
                "DROP INDEX assets_type;DROP INDEX assets_name_key;DROP INDEX assets_native_key;DROP INDEX asset_locator_identity;",
                failure)) {
            return false;
        }
        writer->indexes_pending = !occupied || !ready || search_ready != 1;
        if (writer->indexes_pending && !db.execute("UPDATE asset_search_state SET ready=0 WHERE id=1", failure)) {
            return false;
        }
        if (!transaction.commit(failure)) {
            return false;
        }
        output.impl = std::move(writer);
        return true;
    }
    bool FileIndexPublication::finish_indexes(
        diagnostics::Failure &failure, std::stop_token stop, const IndexObserver &observe) {
        if (!impl || !impl->indexes_pending) {
            return true;
        }
        QCODEX_MEASURE_SCOPE(Database::FinishIndexes);
        if (observe) {
            observe(IndexStep::waiting);
        }
        auto &db = *impl->connection;
        db.set_stop_token(stop);
        std::unique_lock lock(impl->lease.state->writer, std::defer_lock);
        while (!lock.try_lock_for(std::chrono::milliseconds(10))) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        storage::Transaction transaction;
        if (!transaction.begin(db, true, failure) || !storage::pin_schema(db, failure) ||
            !storage::ensure_asset_indexes(db, failure, observe) ||
            !storage::rebuild_asset_search(db, failure, observe)) {
            return false;
        }
        if (observe) {
            observe(IndexStep::commit);
        }
        QCODEX_MEASURE_SCOPE(Database::CommitIndexes);
        if (!transaction.commit(failure)) {
            return false;
        }
        impl->indexes_pending = false;
        return true;
    }
    void FileIndexPublication::reclaim_idle_memory() {
        if (!impl) {
            return;
        }
        auto &db = *impl->connection;
        sqlite3_db_release_memory(db.handle());
        auto &charge = *impl->connection.get_deleter().charge;
        charge.pages.shrink(std::max(charge.sample(db), charge.budget->policy().connection));
    }
    bool FileIndexPublication::publish(std::span<PreparedFileIndex *const> files,
        std::vector<std::vector<std::filesystem::path>> &affected,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Database::PublishFileBatch);
        if (!impl || files.empty()) {
            failure = {"invalid_index_batch", "Publication needs prepared sources"};
            return false;
        }
        std::uint64_t bytes = 0;
        for (auto *file : files) {
            if (!file || !file->assets.impl || file->assets.impl->owner != impl->lease.state ||
                file->assets.impl->published) {
                failure = {"invalid_index_preparation", "File preparation does not belong to this database"};
                return false;
            }
            bytes += file->assets.bytes();
        }
        if (files.size() > 1 && bytes > impl->lease.state->memory->policy().publication) {
            failure = {"invalid_index_batch", "Publication exceeds its logical payload budget"};
            return false;
        }
        auto &db = *impl->connection;
        db.set_stop_token(stop);
        std::int64_t pages, page_size;
        if (!sqlite::read_scalar(db, "PRAGMA main.page_count", pages, failure) ||
            !sqlite::read_scalar(db, "PRAGMA main.page_size", page_size, failure)) {
            return false;
        }
        auto &charge = *impl->connection.get_deleter().charge;
        const auto &policy = charge.budget->policy();
        std::uint64_t image_bytes = 0;
        for (auto *file : files) {
            auto &stage = *file->assets.impl;
            stage.connection->set_stop_token(stop);
            if (!stage.sealed) {
                if (!stage.transaction.commit(failure)) {
                    return false;
                }
                stage.sealed = true;
            }
            std::int64_t count, size;
            if (!sqlite::read_scalar(*stage.connection, "PRAGMA temp.page_count", count, failure) ||
                !sqlite::read_scalar(*stage.connection, "PRAGMA temp.page_size", size, failure)) {
                return false;
            }
            const auto stage_bytes = std::uint64_t(count) * size;
            // 清空行不会缩小 SQLite 页像。淘汰大页像，避免后续微小来源重复序列化空闲页。
            stage.small_image = stage_bytes <= policy.batch / 4;
            image_bytes = std::max(image_bytes, stage_bytes);
        }
        if (!charge.budget->grow(impl->image_charge, image_bytes, failure)) {
            reclaim_idle_memory();
            if (!charge.budget->grow(impl->image_charge, image_bytes, failure)) {
                return false;
            }
        }
        const auto desired = std::clamp<std::uint64_t>(
            std::uint64_t(pages) * page_size + bytes * 2, policy.connection, policy.publication_connection);
        diagnostics::Failure growth_failure;
        charge.budget->grow(charge.pages, desired, growth_failure);
        const auto cache_kib = std::max<std::uint64_t>(1, impl->connection.get_deleter().charge->pages.bytes() / 4096);
        const auto cache_sql = "PRAGMA main.cache_size=-" + std::to_string(cache_kib * 3) +
            ";PRAGMA temp.cache_size=-" + std::to_string(cache_kib);
        if (!db.execute(cache_sql.c_str(), failure)) {
            return false;
        }
        if (!db.execute("ATTACH DATABASE ':memory:' AS prepared", failure)) {
            return false;
        }
        struct PreparedSchema {
            storage::Connection &db;
            ~PreparedSchema() {
                db.set_stop_token({});
                sqlite3_exec(db.handle(), "DETACH DATABASE prepared", nullptr, nullptr, nullptr);
            }
        } prepared_schema{db};
        for (const auto table : {"assets", "units", "objects", "types", "locations", "codecs"}) {
            const auto sql = "CREATE TEMP VIEW IF NOT EXISTS incoming_" + std::string(table) +
                " AS SELECT * FROM prepared.incoming_" + table;
            if (!db.execute(sql.c_str(), failure)) {
                return false;
            }
        }
        if (!db.execute(incoming_names_sql, failure) ||
            !db.execute("CREATE TEMP TABLE IF NOT EXISTS index_publication_files(id INTEGER PRIMARY KEY)", failure)) {
            return false;
        }
        std::unique_lock lock(impl->lease.state->writer, std::defer_lock);
        while (!lock.try_lock_for(std::chrono::milliseconds(10))) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
        }
        storage::Transaction transaction;
        if (!transaction.begin(db, true, failure) || !storage::pin_schema(db, failure)) {
            return false;
        }
        const auto before = sqlite3_total_changes64(db.handle());
        storage::Query record;
        if (!db.execute("DELETE FROM temp.index_publication_files", failure) ||
            !record.prepare(db, "INSERT INTO temp.index_publication_files VALUES(?)", failure)) {
            return false;
        }
        affected.clear();
        affected.resize(files.size());
        std::vector<Id> indexed_files(files.size());
        bool changed = false;
        for (std::size_t n = 0; n < files.size(); ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto &stage = *files[n]->assets.impl;
            {
                QCODEX_MEASURE_SCOPE(Database::CopyIndexInput);
                sqlite3_int64 serialized_bytes = 0;
                auto *image = sqlite3_serialize(stage.connection->handle(), "temp", &serialized_bytes, 0);
                if (!image) {
                    failure = stage.connection->failure(SQLITE_NOMEM, "Serialize prepared index pages");
                    return false;
                }
                impl->image_charge.observe(serialized_bytes);
                const auto imported = sqlite3_deserialize(db.handle(),
                    "prepared",
                    image,
                    serialized_bytes,
                    serialized_bytes,
                    SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY);
                if (imported != SQLITE_OK) {
                    failure = db.failure(imported, "Import prepared index pages");
                    return false;
                }
            }
            files[n]->changed = true;
            Id published_file = 0;
            if (!publish_one(*files[n], published_file, affected[n], failure, stop)) {
                return false;
            }
            indexed_files[n] = published_file ? published_file : files[n]->expected->id;
            if (published_file) {
                if (!record.bind(1, published_file, failure) || record.step(failure) == sqlite::Step::failed ||
                    !record.reset(failure)) {
                    return false;
                }
                changed = true;
            }
            // 读语句已退出；替换为空镜像释放 SQLite 接管的页，随后才归还准入。
            const auto retired = sqlite3_deserialize(
                db.handle(), "prepared", nullptr, 0, 0, SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_RESIZEABLE);
            if (retired != SQLITE_OK) {
                failure = db.failure(retired, "Release prepared index pages");
                return false;
            }
            impl->image_charge.observe(0);
        }
        if (changed &&
            (!storage::extend_dictionary_variants(db, impl->lease.state->dictionary_rules, failure, stop) ||
                !storage::summarize_index_batch(db, failure))) {
            return false;
        }
        if (changed) {
            for (std::size_t n = 0; n < files.size(); ++n) {
                if (files[n]->changed &&
                    !storage::invalidate_name_lookups(db, indexed_files[n], affected[n], failure)) {
                    return false;
                }
            }
        }
        storage::Query layout;
        if (!layout.prepare(db,
                "UPDATE source_summaries SET layout_revision=?2 WHERE file_id=?1 AND layout_revision<>?2",
                failure)) {
            return false;
        }
        for (std::size_t n = 0; n < files.size(); ++n) {
            if (!layout.bind(1, indexed_files[n], failure) || !layout.bind(2, files[n]->layout_revision, failure) ||
                layout.step(failure) == sqlite::Step::failed) {
                return false;
            }
            const bool layout_changed = sqlite3_changes64(db.handle()) != 0;
            if (!layout.reset(failure)) {
                return false;
            }
            if (layout_changed && !files[n]->changed) {
                if (!storage::invalidate(db, std::span(&indexed_files[n], 1), failure, &affected[n])) {
                    return false;
                }
                files[n]->changed = true;
                changed = true;
            }
        }
        {
            QCODEX_MEASURE_SCOPE(Database::CommitIndexBatch);
            if (!transaction.commit(failure)) {
                return false;
            }
        }
        QCODEX_MEASURE_COUNT(Database::IndexBatchSources, files.size());
        QCODEX_MEASURE_COUNT(Database::IndexBatchLogicalBytes, bytes);
        for (auto *file : files) {
            file->assets.impl->published = true;
        }
        QCODEX_MEASURE_COUNT(Database::PublishedRows, sqlite3_total_changes64(db.handle()) - before);
        if (changed) {
            QCODEX_MEASURE_COUNT(Database::IndexCommits, 1);
        }
        return true;
    }
    bool FileIndexPublication::publish_one(PreparedFileIndex &prepared,
        Id &published_file,
        std::vector<std::filesystem::path> &affected,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Database::PublishIndexSource);
        if (stop.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        auto &db = *impl->connection;
        // 同一发布连接复用固定形状的 TEMP 表和视图；每个来源只替换镜像并清空本地行映射。
        if (prepared.expected &&
            !db.execute(
                "DELETE FROM temp.incoming_names;INSERT INTO temp.incoming_names SELECT * FROM prepared.incoming_names",
                operation_failure)) {
            return false;
        }
        if (prepared.expected &&
            !db.execute("DROP VIEW IF EXISTS temp.staged_assets;DROP VIEW IF EXISTS temp.staged_names;"
                        "DROP TABLE IF EXISTS temp.current_units;DROP TABLE IF EXISTS temp.current_assets;"
                        "DROP TABLE IF EXISTS temp.current_objects;DROP TABLE IF EXISTS temp.current_dependencies;"
                        "DROP TABLE IF EXISTS temp.staged_dependencies;DROP TABLE IF EXISTS temp.current_locations;"
                        "DROP TABLE IF EXISTS temp.current_names",
                operation_failure)) {
            return false;
        }
        const auto &file = prepared.file;
        for (const auto &expected : prepared.expected_versions) {
            if (!storage::check_version(db, expected, operation_failure)) {
                return false;
            }
        }
        if (prepared.expected) {
            if (!storage::check_file(db, *prepared.expected, operation_failure)) {
                return false;
            }
        } else {
            storage::Query q;
            if (!q.prepare(
                    db, "SELECT 1 FROM version_files WHERE version_id=? AND relative_path=?", operation_failure)) {
                return false;
            }
            if (!q.bind(1, file.version, operation_failure)) {
                return false;
            }

            if (!q.bind(2, file.relative_path, operation_failure)) {
                return false;
            }

            diagnostics::Failure found_failure;
            const auto found_state = q.step(found_failure);
            if (found_state == sqlite::Step::failed) {
                operation_failure = found_failure;
                return false;
            }
            const bool found = found_state == sqlite::Step::row;
            if (found) {
                operation_failure = diagnostics::Failure{"source_changed", "File was indexed by another request"};
                return false;
            }
        }
        for (const auto &dependency : prepared.dependencies) {
            if (!dependency.id) {
                storage::Query existing;
                if (!existing.prepare(db,
                        "SELECT size,modified_time FROM version_files WHERE version_id=? AND relative_path=?",
                        operation_failure)) {
                    return false;
                }
                if (!existing.bind(1, dependency.version, operation_failure)) {
                    return false;
                }

                if (!existing.bind(2, dependency.relative_path, operation_failure)) {
                    return false;
                }

                diagnostics::Failure found_failure;
                const auto found_state = existing.step(found_failure);
                if (found_state == sqlite::Step::failed) {
                    operation_failure = found_failure;
                    return false;
                }
                const bool found = found_state == sqlite::Step::row;
                if (found &&
                    (existing.number(0) != dependency.size || existing.integer(1) != dependency.modified_time)) {
                    operation_failure = diagnostics::Failure{
                        "source_changed", "An input file was independently published during preparation"};
                    return false;
                }
            }
        }
        for (const auto &dependency : prepared.expected_dependencies) {
            if (!storage::check_file(db, dependency, operation_failure)) {
                return false;
            }
        }
        std::vector<Id> changed_dependencies;
        for (const auto &dependency : prepared.dependencies) {
            if (dependency.id) {
                const auto old = std::ranges::find(prepared.expected_dependencies, dependency.id, &File::id);
                if (old != prepared.expected_dependencies.end() &&
                    (old->size != dependency.size || old->modified_time != dependency.modified_time)) {
                    storage::Query assets;
                    if (!assets.prepare(db,
                            "SELECT 1 FROM assets a JOIN index_units u ON u.id=a.unit_id WHERE u.file_id=? LIMIT 1",
                            operation_failure)) {
                        return false;
                    }
                    if (!assets.bind(1, dependency.id, operation_failure)) {
                        return false;
                    }

                    diagnostics::Failure present_failure;
                    const auto present_state = assets.step(present_failure);
                    if (present_state == sqlite::Step::failed) {
                        operation_failure = present_failure;
                        return false;
                    }
                    const bool present = present_state == sqlite::Step::row;
                    if (present) {
                        operation_failure = diagnostics::Failure{"dependency_index_pending",
                            "An asset-bearing dependency must publish its own successful index first"};
                        return false;
                    }
                    changed_dependencies.push_back(dependency.id);
                }
            }
        }
        if (prepared.expected && prepared.expected->size == file.size &&
            prepared.expected->modified_time == file.modified_time && changed_dependencies.empty()) {
            storage::Query unit_snapshot;
            if (!unit_snapshot.prepare(db,
                    "CREATE TEMP TABLE current_units AS SELECT source_key,provider,family,format_version,adapter_revision,reader_revision,revision,format,object_revision,native_ordinal FROM index_units WHERE file_id=?",
                    operation_failure) ||
                !unit_snapshot.bind(1, prepared.expected->id, operation_failure) ||
                unit_snapshot.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            storage::Query asset_snapshot;
            if (!asset_snapshot.prepare(db,
                    "CREATE TEMP TABLE current_assets AS SELECT a.ordinal,a.type_id,a.native_key,a.key_domain,a.name_key,a.locator,u.source_key,c.provider,c.format,c.version FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN locator_codecs c ON c.id=a.codec_id WHERE u.file_id=?",
                    operation_failure) ||
                !asset_snapshot.bind(1, prepared.expected->id, operation_failure) ||
                asset_snapshot.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            if (!db.execute(
                    ("CREATE TEMP VIEW staged_assets AS SELECT a.ordinal,a.type_id,a.native_key,a.key_domain,a.name_key,a.locator,a.source_key,c.provider,c.format,c.version FROM incoming_assets a JOIN incoming_codecs c ON c.id=a.codec_id;"
                     "CREATE TEMP TABLE current_objects AS SELECT object_key AS source_key,ordinal,format,offset,size,remote_only,ordinal_base FROM source_objects WHERE file_id=" +
                        std::to_string(prepared.expected->id) +
                        ";"
                        "CREATE TEMP TABLE current_dependencies AS SELECT dependency_file_id,input_slot FROM file_dependencies WHERE file_id=" +
                        std::to_string(prepared.expected->id) +
                        ";"
                        "CREATE TEMP TABLE staged_dependencies(dependency_file_id INTEGER,input_slot INTEGER);")
                        .c_str(),
                    operation_failure)) {
                return false;
            }
            storage::Query dependency;
            if (!dependency.prepare(db, "INSERT INTO staged_dependencies VALUES(?,?)", operation_failure)) {
                return false;
            }
            for (std::size_t n = 0; n < prepared.dependencies.size(); ++n) {
                if (prepared.dependencies[n].id == prepared.expected->id) {
                    continue;
                }
                if (!dependency.bind(1, prepared.dependencies[n].id, operation_failure) ||
                    !dependency.bind(2, prepared.dependency_slots.at(n), operation_failure) ||
                    dependency.step(operation_failure) == sqlite::Step::failed ||
                    !dependency.reset(operation_failure)) {
                    return false;
                }
            }
            // 原生位置和文件内名称也参与比较；词库和人工标签不属于目录输出。
            const auto file_id = std::to_string(prepared.expected->id);
            if (!db.execute(
                    ("CREATE TEMP TABLE current_locations AS SELECT a.ordinal,CASE WHEN r.file_id=u.file_id THEN 0 ELSE d.input_slot END AS input_slot,r.offset,r.stored_size,r.logical_offset,r.logical_size,r.content_token,r.metadata,r.native_key,r.type_id,u.source_key FROM index_units u JOIN assets a ON a.unit_id=u.id JOIN asset_locations l ON l.asset_id=a.id JOIN source_ranges r ON r.id=l.range_id LEFT JOIN file_dependencies d ON d.file_id=u.file_id AND d.dependency_file_id=r.file_id WHERE u.file_id=" +
                        file_id +
                        " UNION ALL SELECT NULL,CASE WHEN r.file_id=u.file_id THEN 0 ELSE d.input_slot END,r.offset,r.stored_size,r.logical_offset,r.logical_size,r.content_token,r.metadata,r.native_key,r.type_id,u.source_key FROM index_units u JOIN unit_locations l ON l.unit_id=u.id JOIN source_ranges r ON r.id=l.range_id LEFT JOIN file_dependencies d ON d.file_id=u.file_id AND d.dependency_file_id=r.file_id WHERE u.file_id=" +
                        file_id +
                        ";"
                        "CREATE TEMP TABLE current_names AS SELECT a.ordinal,n.language,n.name,n.origin,n.import_key FROM index_units u JOIN assets a ON a.unit_id=u.id JOIN asset_names n ON n.asset_id=a.id WHERE u.file_id=" +
                        file_id +
                        " AND n.origin='direct';"
                        "CREATE TEMP VIEW staged_names AS SELECT * FROM incoming_names WHERE origin='direct';")
                        .c_str(),
                    operation_failure)) {
                return false;
            }
            bool identical = true;
            for (const auto &[current, incoming] :
                std::array<std::pair<std::string_view, std::string_view>, 6>{{{"current_units", "incoming_units"},
                    {"current_assets", "staged_assets"},
                    {"current_objects", "incoming_objects"},
                    {"current_dependencies", "staged_dependencies"},
                    {"current_locations", "incoming_locations"},
                    {"current_names", "staged_names"}}}) {
                storage::Query difference;
                // 逐资产名称阶段会补入同源 direct 名称；目录重读只核对自己再次提供的证据。
                const auto sql = current == "current_names"
                    ? std::format("SELECT EXISTS(SELECT * FROM {} EXCEPT SELECT * FROM {})", incoming, current)
                    : std::format(
                          "SELECT EXISTS(SELECT * FROM {} EXCEPT SELECT * FROM {}) OR EXISTS(SELECT * FROM {} EXCEPT SELECT * FROM {})",
                          current,
                          incoming,
                          incoming,
                          current);
                if (!difference.prepare(db, sql, operation_failure) ||
                    difference.step(operation_failure) != sqlite::Step::row) {
                    return false;
                }
                if (difference.number(0)) {
                    identical = false;
                    break;
                }
            }
            if (identical) {
                prepared.changed = false;
                return true;
            }
        }
        if (!changed_dependencies.empty() &&
            !storage::invalidate(db, changed_dependencies, operation_failure, &affected)) {
            return false;
        }

        if (prepared.expected) {
            const Id id = prepared.expected->id;
            if (!storage::invalidate(db, std::span(&id, 1), operation_failure, &affected)) {
                return false;
            }
        }
        storage::Query update;
        if (!update.prepare(db,
                "INSERT INTO version_files(version_id,relative_path,size,modified_time) VALUES(?,?,?,?) ON CONFLICT(version_id,relative_path) DO UPDATE SET size=excluded.size,modified_time=excluded.modified_time RETURNING id",
                operation_failure)) {
            return false;
        }
        const auto put_file = [&](const File &f, Id &file_id, diagnostics::Failure &file_failure) {
            if (!update.bind(1, f.version, file_failure)) {
                return false;
            }

            if (!update.bind(2, f.relative_path, file_failure)) {
                return false;
            }

            if (!update.bind(3, f.size, file_failure)) {
                return false;
            }

            if (!update.bind(4, f.modified_time, file_failure)) {
                return false;
            }

            diagnostics::Failure query_value_failure;
            if (update.step(query_value_failure) == sqlite::Step::failed) {
                file_failure = query_value_failure;
                return false;
            }
            const auto id = update.number(0);
            if (!update.reset(file_failure)) {
                return false;
            }

            file_id = id;
            return true;
        };
        // 当前结构的普通重建只保留身份仍吻合的人工名称，不保存旧结构或未绑定历史。
        if (prepared.expected) {
            storage::Query preserve;
            if (!preserve.prepare(db,
                    "INSERT OR IGNORE INTO temp.incoming_names SELECT a.ordinal,n.language,n.name,n.origin,n.import_key FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN asset_names n ON n.asset_id=a.id JOIN temp.incoming_assets i ON (i.ordinal,i.type_id,COALESCE(i.native_key,''))=(a.ordinal,a.type_id,COALESCE(a.native_key,'')) WHERE u.file_id=? AND n.language='' AND n.origin IN ('verified_hash','imported')",
                    operation_failure) ||
                !preserve.bind(1, prepared.expected->id, operation_failure) ||
                preserve.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        database::Id id_input_value;
        if (!put_file(file, id_input_value, operation_failure)) {
            return false;
        }
        const auto id = id_input_value;
        // 新来源已在写事务内核验不存在，无需准备删除旧资产、依赖和范围的语句。
        if (prepared.expected) {
            storage::Query retired;
            if (!db.execute(
                    "CREATE TEMP TABLE IF NOT EXISTS retired_ranges(id INTEGER PRIMARY KEY);DELETE FROM retired_ranges",
                    operation_failure) ||
                !retired.prepare(db,
                    "INSERT OR IGNORE INTO retired_ranges SELECT l.range_id FROM index_units u JOIN assets a ON a.unit_id=u.id JOIN asset_locations l ON l.asset_id=a.id WHERE u.file_id=?1 UNION SELECT l.range_id FROM index_units u JOIN unit_locations l ON l.unit_id=u.id WHERE u.file_id=?1",
                    operation_failure) ||
                !retired.bind(1, id, operation_failure) || retired.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            storage::Query clear;
            if (!clear.prepare(db,
                    "DELETE FROM index_units WHERE file_id=? AND source_key NOT IN (SELECT source_key FROM temp.incoming_units)",
                    operation_failure)) {
                return false;
            }
            if (!clear.bind(1, id, operation_failure)) {
                return false;
            }

            if (clear.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            storage::Query obsolete;
            if (!obsolete.prepare(db,
                    "DELETE FROM assets AS a WHERE a.unit_id IN(SELECT id FROM index_units WHERE file_id=?1) AND NOT EXISTS(SELECT 1 FROM incoming_assets i JOIN index_units u ON u.source_key=i.source_key AND u.file_id=?1 WHERE u.id=a.unit_id AND i.ordinal=a.ordinal AND i.type_id=a.type_id AND i.native_key IS a.native_key)",
                    operation_failure) ||
                !obsolete.bind(1, id, operation_failure) || obsolete.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            const auto file_id = std::to_string(id);
            if (!db.execute(
                    ("DELETE FROM asset_locations WHERE asset_id IN(SELECT a.id FROM assets a JOIN index_units u ON u.id=a.unit_id WHERE u.file_id=" +
                        file_id +
                        ");"
                        "DELETE FROM unit_locations WHERE unit_id IN(SELECT id FROM index_units WHERE file_id=" +
                        file_id +
                        ");"
                        "DELETE FROM unit_type_counts WHERE unit_id IN(SELECT id FROM index_units WHERE file_id=" +
                        file_id +
                        ");"
                        "DELETE FROM asset_names WHERE asset_id IN(SELECT a.id FROM assets a JOIN index_units u ON u.id=a.unit_id WHERE u.file_id=" +
                        file_id +
                        ");"
                        "DELETE FROM source_objects WHERE file_id=" +
                        file_id + ";")
                        .c_str(),
                    operation_failure)) {
                return false;
            }
            storage::Query drop;
            if (!drop.prepare(db, "DELETE FROM file_dependencies WHERE file_id=?", operation_failure)) {
                return false;
            }
            if (!drop.bind(1, id, operation_failure)) {
                return false;
            }

            if (drop.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        if (!db.execute(
                "INSERT INTO asset_types SELECT * FROM temp.incoming_types WHERE 1 ON CONFLICT(type_id) DO UPDATE SET display_name=excluded.display_name",
                operation_failure)) {
            return false;
        }
        storage::Query units;
        if (!units.prepare(db,
                "INSERT INTO index_units(file_id,source_key,provider,family,format_version,adapter_revision,reader_revision,revision,format,object_revision,native_ordinal) SELECT ?,source_key,provider,family,format_version,adapter_revision,reader_revision,revision,format,object_revision,native_ordinal FROM temp.incoming_units WHERE 1 ON CONFLICT(file_id,source_key) DO UPDATE SET provider=excluded.provider,family=excluded.family,format_version=excluded.format_version,adapter_revision=excluded.adapter_revision,reader_revision=excluded.reader_revision,revision=excluded.revision,format=excluded.format,object_revision=excluded.object_revision,native_ordinal=excluded.native_ordinal",
                operation_failure) ||
            !units.bind(1, id, operation_failure) || units.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        storage::Query objects;
        if (!objects.prepare(db,
                "INSERT INTO source_objects SELECT ?,source_key,ordinal,format,offset,size,remote_only,ordinal_base FROM temp.incoming_objects",
                operation_failure) ||
            !objects.bind(1, id, operation_failure) || objects.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        if (!db.execute(
                "INSERT OR IGNORE INTO locator_codecs(provider,format,version) SELECT provider,format,version FROM temp.incoming_codecs",
                operation_failure)) {
            return false;
        }
        {
            QCODEX_MEASURE_SCOPE(Database::InsertIndexAssets);
            storage::Query unit_ids;
            if (!db.execute(
                    "CREATE TEMP TABLE IF NOT EXISTS staged_unit_ids(source_key TEXT PRIMARY KEY,id INTEGER NOT NULL) WITHOUT ROWID;"
                    "CREATE TEMP TABLE IF NOT EXISTS staged_codec_ids(local_id INTEGER PRIMARY KEY,id INTEGER NOT NULL);"
                    "DELETE FROM staged_unit_ids;DELETE FROM staged_codec_ids",
                    operation_failure) ||
                !unit_ids.prepare(db,
                    "INSERT INTO staged_unit_ids SELECT i.source_key,u.id FROM temp.incoming_units i JOIN index_units u ON u.file_id=? AND u.source_key=i.source_key",
                    operation_failure) ||
                !unit_ids.bind(1, id, operation_failure) || unit_ids.step(operation_failure) == sqlite::Step::failed ||
                !db.execute(
                    "INSERT INTO staged_codec_ids SELECT i.id,c.id FROM temp.incoming_codecs i JOIN locator_codecs c ON (c.provider,c.format,c.version)=(i.provider,i.format,i.version)",
                    operation_failure)) {
                return false;
            }
            storage::Query insert;
            if (!insert.prepare(db,
                    "INSERT INTO assets(unit_id,ordinal,type_id,native_key,key_domain,name_key,locator,codec_id) SELECT u.id,i.ordinal,i.type_id,i.native_key,i.key_domain,i.name_key,i.locator,c.id FROM temp.incoming_assets i JOIN temp.staged_unit_ids u ON u.source_key=i.source_key JOIN temp.staged_codec_ids c ON c.local_id=i.codec_id WHERE 1 ORDER BY i.ordinal ON CONFLICT(unit_id,ordinal) DO UPDATE SET type_id=excluded.type_id,native_key=excluded.native_key,key_domain=excluded.key_domain,name_key=excluded.name_key,locator=excluded.locator,codec_id=excluded.codec_id",
                    operation_failure) ||
                insert.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        const auto &stage = *prepared.assets.impl;
        if (prepared.expected || stage.has_names || stage.has_locations) {
            storage::Query asset_ids;
            if (!db.execute(
                    "CREATE TEMP TABLE IF NOT EXISTS staged_asset_ids(ordinal INTEGER PRIMARY KEY,id INTEGER NOT NULL);DELETE FROM staged_asset_ids",
                    operation_failure) ||
                !asset_ids.prepare(db,
                    "INSERT INTO staged_asset_ids SELECT a.ordinal,a.id FROM temp.staged_unit_ids u JOIN assets a ON a.unit_id=u.id",
                    operation_failure) ||
                asset_ids.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        if (prepared.expected || stage.has_names) {
            storage::Query names;
            const auto insert_names = prepared.expected
                ? "INSERT INTO asset_names SELECT a.id,n.language,n.name,n.origin,n.import_key FROM temp.incoming_names n JOIN temp.staged_asset_ids a ON a.ordinal=n.ordinal"
                : "INSERT INTO asset_names SELECT a.id,n.language,n.name,n.origin,n.import_key FROM prepared.incoming_names n JOIN temp.staged_asset_ids a ON a.ordinal=n.ordinal";
            if (!names.prepare(db, insert_names, operation_failure) ||
                names.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        if (!prepared.dependencies.empty()) {
            storage::Query depend;
            if (!depend.prepare(db, "INSERT OR IGNORE INTO file_dependencies VALUES(?,?,?)", operation_failure)) {
                return false;
            }
            for (std::size_t dependency_index = 0; dependency_index < prepared.dependencies.size();
                ++dependency_index) {
                const auto &dependency = prepared.dependencies[dependency_index];
                database::Id dep_input_value;
                if (!put_file(dependency, dep_input_value, operation_failure)) {
                    return false;
                }
                auto dep = std::move(dep_input_value);
                if (dep == id) {
                    continue;
                }
                if (!depend.bind(1, id, operation_failure)) {
                    return false;
                }

                if (!depend.bind(2, dep, operation_failure) ||
                    !depend.bind(3, prepared.dependency_slots.at(dependency_index), operation_failure)) {
                    return false;
                }

                diagnostics::Failure query_value_failure;
                if (depend.step(query_value_failure) == sqlite::Step::failed) {
                    operation_failure = query_value_failure;
                    return false;
                }
                if (!depend.reset(operation_failure)) {
                    return false;
                }
            }
        }
        if (prepared.expected) {
            storage::Query derivations;
            if (!derivations.prepare(db, "DELETE FROM file_name_indices WHERE file_id=?", operation_failure) ||
                !derivations.bind(1, id, operation_failure) ||
                derivations.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        if (prepared.file_name_reader_revision) {
            storage::Query names_ready;
            if (!names_ready.prepare(db, "INSERT INTO file_name_indices VALUES(?,?,?)", operation_failure) ||
                !names_ready.bind(1, id, operation_failure) ||
                !names_ready.bind(2, *prepared.file_name_reader_revision, operation_failure) ||
                !names_ready.bind(3, prepared.assets.impl->revision, operation_failure) ||
                names_ready.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        // 实际多来源/分片关系使用正常关系表；物理范围不在每个成员定位中重复编码。
        if (stage.has_locations) {
            storage::Query locations;
            if (!locations.prepare(db,
                    "INSERT OR IGNORE INTO source_ranges(file_id,offset,stored_size,logical_offset,logical_size,content_token,metadata,native_key,type_id) SELECT CASE WHEN l.input_slot=0 THEN ?1 ELSE d.dependency_file_id END,l.offset,l.stored_size,l.logical_offset,l.logical_size,l.content_token,l.metadata,l.native_key,l.type_id FROM temp.incoming_locations l LEFT JOIN file_dependencies d ON d.file_id=?1 AND d.input_slot=l.input_slot",
                    operation_failure) ||
                !locations.bind(1, id, operation_failure) ||
                locations.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            storage::Query members;
            if (!members.prepare(db,
                    "INSERT OR IGNORE INTO asset_locations SELECT a.id,r.id FROM temp.incoming_locations l JOIN temp.staged_asset_ids a ON a.ordinal=l.ordinal LEFT JOIN file_dependencies d ON d.file_id=?1 AND d.input_slot=l.input_slot JOIN source_ranges r ON r.file_id=CASE WHEN l.input_slot=0 THEN ?1 ELSE d.dependency_file_id END AND (r.offset,r.stored_size,r.logical_offset,r.logical_size,r.content_token,r.metadata,r.native_key,r.type_id)=(l.offset,l.stored_size,l.logical_offset,l.logical_size,l.content_token,l.metadata,l.native_key,l.type_id)",
                    operation_failure) ||
                !members.bind(1, id, operation_failure) || members.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            storage::Query unit_locations;
            if (!unit_locations.prepare(db,
                    "INSERT OR IGNORE INTO unit_locations SELECT u.id,r.id FROM temp.incoming_locations l JOIN temp.staged_unit_ids u ON u.source_key=l.source_key LEFT JOIN file_dependencies d ON d.file_id=?1 AND d.input_slot=l.input_slot JOIN source_ranges r ON r.file_id=CASE WHEN l.input_slot=0 THEN ?1 ELSE d.dependency_file_id END AND (r.offset,r.stored_size,r.logical_offset,r.logical_size,r.content_token,r.metadata,r.native_key,r.type_id)=(l.offset,l.stored_size,l.logical_offset,l.logical_size,l.content_token,l.metadata,l.native_key,l.type_id) WHERE l.ordinal IS NULL",
                    operation_failure) ||
                !unit_locations.bind(1, id, operation_failure) ||
                unit_locations.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        if (prepared.expected) {
            // 只清理本次替换涉及输入的无引用范围，保留其他来源仍使用的证据。
            storage::Query unused;
            if (!unused.prepare(db,
                    "DELETE FROM source_ranges AS r WHERE id IN (SELECT id FROM retired_ranges) AND NOT EXISTS(SELECT 1 FROM asset_locations l WHERE l.range_id=r.id) AND NOT EXISTS(SELECT 1 FROM unit_locations l WHERE l.range_id=r.id)",
                    operation_failure) ||
                unused.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
        }
        published_file = id;
        return true;
    }
} // namespace qcodex::database

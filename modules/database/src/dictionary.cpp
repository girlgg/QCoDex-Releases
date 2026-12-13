#include "storage.hpp"
#include <qcodex/io/fields.hpp>
#include <algorithm>
#include <chrono>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <tuple>
#include <set>

namespace qcodex::database {
    namespace {
        /** @brief 在现有写事务中按提供方规则流式准备派生映射；规则状态与映射同批提交。 */
        bool build_variants(storage::Connection &db,
            Id source,
            std::span<const names::DictionaryFile> rules,
            diagnostics::Failure &failure,
            std::stop_token stop,
            bool incremental = false,
            bool force = false) {
            io::FieldWriter identity;
            for (const auto &rule : rules) {
                if (rule.variant_keys) {
                    identity.text(rule.domain);
                    identity.text(rule.retired_variant_type);
                    identity.text(rule.variant_suffix);
                    identity.text(rule.variant_revision);
                }
            }
            const auto token = identity.token();
            storage::Query state;
            if (!state.prepare(db,
                    "SELECT s.content_revision,v.content_revision,v.rules FROM dictionary_sources s LEFT JOIN dictionary_variant_states v ON v.source_id=s.id WHERE s.id=?",
                    failure) ||
                !state.bind(1, source, failure)) {
                return false;
            }
            const auto row = state.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row != sqlite::Step::row) {
                failure = {"name_source_changed", "Dictionary source was removed before variant preparation"};
                return false;
            }
            const auto content_revision = state.text(0);
            if (!incremental && !force && state.text(1) == content_revision && state.text(2) == token) {
                return true;
            }
            storage::Query clear, targets, parents, insert, mark;
            if (!incremental &&
                (!clear.prepare(db, "DELETE FROM dictionary_variants WHERE source_id=?", failure) ||
                    !clear.bind(1, source, failure) || clear.step(failure) == sqlite::Step::failed)) {
                return false;
            }
            // CROSS JOIN 固定从本批文件出发，避免先访问全库内同类型的资产。
            const auto target_sql = incremental ? R"sql(
SELECT DISTINCT a.name_key
FROM temp.index_publication_files f
CROSS JOIN index_units u ON u.file_id=f.id
CROSS JOIN assets a ON a.unit_id=u.id
WHERE a.type_id=?1 AND a.key_domain=?2 AND a.name_key IS NOT NULL
  AND NOT EXISTS(SELECT 1 FROM dictionary_entries e
      WHERE e.source_id=?3 AND e.key_domain=a.key_domain AND e.name_key=a.name_key)
)sql"
                                                : R"sql(
SELECT DISTINCT a.name_key FROM assets a
WHERE a.type_id=?1 AND a.key_domain=?2 AND a.name_key IS NOT NULL
  AND NOT EXISTS(SELECT 1 FROM dictionary_entries e
      WHERE e.source_id=?3 AND e.key_domain=a.key_domain AND e.name_key=a.name_key)
)sql";
            if (!targets.prepare(db, target_sql, failure) ||
                !parents.prepare(db,
                    "SELECT name FROM dictionary_entries WHERE source_id=? AND key_domain=? AND name_key=?",
                    failure) ||
                !insert.prepare(db, "INSERT OR IGNORE INTO dictionary_variants VALUES(?,?,?,?,?,?,?)", failure) ||
                !mark.prepare(db,
                    "INSERT INTO dictionary_variant_states VALUES(?,?,?) ON CONFLICT(source_id) DO UPDATE SET content_revision=excluded.content_revision,rules=excluded.rules",
                    failure)) {
                return false;
            }
            for (const auto &rule : rules) {
                if (!rule.variant_keys) {
                    continue;
                }
                if (!rule.hash_name || rule.domain.empty() || rule.variant_suffix.empty() ||
                    rule.variant_revision.empty() || rule.retired_variant_type.empty()) {
                    failure = {
                        "invalid_name_rule", "Dictionary variant rule lacks its domain, target type, hash or revision"};
                    return false;
                }
                if (!targets.bind(1, rule.retired_variant_type, failure) || !targets.bind(2, rule.domain, failure) ||
                    !targets.bind(3, source, failure)) {
                    return false;
                }
                for (;;) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto target_row = targets.step(failure);
                    if (target_row == sqlite::Step::failed) {
                        return false;
                    }
                    if (target_row == sqlite::Step::done) {
                        break;
                    }
                    const auto key = targets.number(0);
                    std::vector<names::DictionaryVariantKey> requests;
                    rule.variant_keys(key, requests);
                    for (const auto &request : requests) {
                        if (!parents.bind(1, source, failure) || !parents.bind(2, rule.domain, failure) ||
                            !parents.bind(3, request.parent_key, failure)) {
                            return false;
                        }
                        for (;;) {
                            const auto parent_row = parents.step(failure);
                            if (parent_row == sqlite::Step::failed) {
                                return false;
                            }
                            if (parent_row == sqlite::Step::done) {
                                break;
                            }
                            const auto parent = parents.text(0);
                            if (!parent.ends_with(rule.variant_suffix) ||
                                rule.hash_name(parent) != request.parent_key) {
                                continue;
                            }
                            const auto name =
                                parent.substr(0, parent.size() - rule.variant_suffix.size()) + request.suffix;
                            if (rule.hash_name(name) != key) {
                                continue;
                            }
                            if (!insert.bind(1, source, failure) || !insert.bind(2, rule.domain, failure) ||
                                !insert.bind(3, key, failure) || !insert.bind(4, name, failure) ||
                                !insert.bind(5, rule.domain, failure) || !insert.bind(6, request.parent_key, failure) ||
                                !insert.bind(7, parent, failure) || insert.step(failure) == sqlite::Step::failed ||
                                !insert.reset(failure)) {
                                return false;
                            }
                        }
                        if (!parents.reset(failure)) {
                            return false;
                        }
                    }
                }
                if (!targets.reset(failure)) {
                    return false;
                }
            }
            return incremental ||
                (mark.bind(1, source, failure) && mark.bind(2, content_revision, failure) &&
                    mark.bind(3, token, failure) && mark.step(failure) != sqlite::Step::failed);
        }
        /** @brief 复核准备时固定的来源、提交修订和人工选择代次。 */
        bool verify_import_source(
            storage::Connection &db, const DictionarySource &expected, diagnostics::Failure &failure) {
            names::Identity identity;
            std::string revision;
            if (!storage::identity(db, expected.id, identity, revision, failure)) {
                if (failure.code == "name_source_not_found") {
                    failure = {"name_source_changed", "Dictionary source was removed during preparation"};
                }
                return false;
            }
            if (identity.source != expected.source || revision != expected.content_revision ||
                identity.generation != expected.generation) {
                failure = {"name_source_changed", "Dictionary source changed during preparation"};
                return false;
            }
            return true;
        }

        /** @brief 读取一个来源已经提交的清单；顺序与业务路径比较一致。 */
        bool read_import_manifest(
            storage::Connection &db, Id source, std::vector<DictionaryInput> &inputs, diagnostics::Failure &failure) {
            storage::Query query;
            if (!query.prepare(
                    db, "SELECT path,blob,rules FROM dictionary_inputs WHERE source_id=?1 ORDER BY path", failure) ||
                !query.bind(1, source, failure)) {
                return false;
            }
            for (;;) {
                const auto row = query.step(failure);
                if (row == sqlite::Step::failed) {
                    return false;
                }
                if (row == sqlite::Step::done) {
                    return true;
                }
                inputs.push_back({query.text(0), query.text(1), query.text(2)});
            }
        }

        /** @brief 候选集合相同时清单仍可能变化，故提交前同时核验清单与名称代次。 */
        bool verify_import_base(storage::Connection &db,
            const DictionarySource &expected,
            std::span<const DictionaryInput> inputs,
            diagnostics::Failure &failure) {
            std::vector<DictionaryInput> current;
            if (!verify_import_source(db, expected, failure) ||
                !read_import_manifest(db, expected.id, current, failure)) {
                return false;
            }
            if (!std::ranges::equal(current, inputs)) {
                failure = {"name_source_changed", "Committed dictionary manifest changed during preparation"};
                return false;
            }
            return true;
        }

        /** @brief 词库发布通过 SQLite 写事务保持原子性；进度阶段在进程写锁释放后交付。 */
        bool begin_import_write(State &state,
            storage::Connection &db,
            storage::Transaction &tx,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            QCODEX_MEASURE_WAIT(Database::DictionaryWriterWait);
            std::unique_lock lock(state.writer, std::defer_lock);
            while (!lock.try_lock_for(std::chrono::milliseconds(10))) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            return tx.begin(db, true, failure);
        }

        /** @brief 替换来源提交修订；仅候选变化时推进名称代次，保留同内容的派生规则校验。 */
        bool mark_import(storage::Connection &db,
            const DictionarySource &source,
            std::string_view revision,
            bool content_changed,
            diagnostics::Failure &failure) {
            if (!content_changed && revision == source.content_revision) {
                return true;
            }
            storage::Query update;
            if (!update.prepare(db,
                    "UPDATE dictionary_sources SET content_revision=?1,generation=generation+?2 WHERE id=?3",
                    failure) ||
                !update.bind(1, revision, failure) || !update.bind(2, std::int64_t(content_changed), failure) ||
                !update.bind(3, source.id, failure) || update.step(failure) == sqlite::Step::failed) {
                return false;
            }
            if (content_changed) {
                return true;
            }
            storage::Query variants;
            return variants.prepare(db,
                       "UPDATE dictionary_variant_states SET content_revision=?1 WHERE source_id=?2 AND content_revision=?3",
                       failure) &&
                variants.bind(1, revision, failure) && variants.bind(2, source.id, failure) &&
                variants.bind(3, source.content_revision, failure) && variants.step(failure) != sqlite::Step::failed;
        }
    }
    bool DictionaryRepository::prepare_variants(
        std::span<const names::DictionaryFile> rules, diagnostics::Failure &failure, std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, failure, stop)) {
            return false;
        }
        state->dictionary_rules.assign(rules.begin(), rules.end());
        // 旧版未保存词库身份的证据只能按提供方声明的精确目标类型撤销；原生 direct 与 imported 均保留。
        std::set<Id> affected;
        storage::Query legacy, clear;
        if (!legacy.prepare(write.db(),
                "SELECT DISTINCT u.file_id FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN asset_names n ON n.asset_id=a.id WHERE a.type_id=? AND n.origin='verified_hash'",
                failure) ||
            !clear.prepare(write.db(),
                "DELETE FROM asset_names WHERE origin='verified_hash' AND asset_id IN (SELECT id FROM assets WHERE type_id=?)",
                failure)) {
            return false;
        }
        for (const auto &rule : rules) {
            if (rule.retired_variant_type.empty()) {
                continue;
            }
            if (!legacy.bind(1, rule.retired_variant_type, failure)) {
                return false;
            }
            for (;;) {
                const auto row = legacy.step(failure);
                if (row == sqlite::Step::failed) {
                    return false;
                }
                if (row == sqlite::Step::done) {
                    break;
                }
                affected.insert(legacy.number(0));
            }
            if (!legacy.reset(failure) || !clear.bind(1, rule.retired_variant_type, failure) ||
                clear.step(failure) == sqlite::Step::failed || !clear.reset(failure)) {
                return false;
            }
        }
        const std::vector<Id> files(affected.begin(), affected.end());
        if (!storage::summarize_names(write.db(), files, failure)) {
            return false;
        }
        std::vector<DictionarySource> sources;
        if (!storage::sources(write.db(), sources, failure)) {
            return false;
        }
        for (const auto &source : sources) {
            if (!source.content_revision.empty() && !build_variants(write.db(), source.id, rules, failure, stop)) {
                return false;
            }
        }
        return write.commit(failure);
    }
    bool storage::extend_dictionary_variants(Connection &db,
        std::span<const names::DictionaryFile> rules,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Database::ExtendDictionaryVariants);
        if (std::ranges::none_of(rules, [](const names::DictionaryFile &rule) {
            return static_cast<bool>(rule.variant_keys);
        })) {
            return true;
        }
        std::vector<DictionarySource> sources;
        if (!storage::sources(db, sources, failure)) {
            return false;
        }
        for (const auto &source : sources) {
            if (!source.content_revision.empty() && !build_variants(db, source.id, rules, failure, stop, true)) {
                return false;
            }
        }
        return true;
    }
    namespace storage {
        bool sources(
            Connection &db, std::vector<DictionarySource> &operation_output, diagnostics::Failure &operation_failure) {
            Query q;
            if (!q.prepare(db,
                    "SELECT id,repository,branch,content_revision,generation FROM dictionary_sources ORDER BY id",
                    operation_failure)) {
                return false;
            }
            std::vector<DictionarySource> result;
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
                result.push_back({q.number(0), {q.text(1), q.text(2)}, q.text(3), q.number(4)});
            }
            operation_output = std::move(result);
            return true;
        }
        bool identity(Connection &db,
            Id id,
            names::Identity &output,
            std::string &revision,
            diagnostics::Failure &operation_failure) {
            Query source;
            if (!source.prepare(db,
                    "SELECT repository,branch,content_revision,generation,EXISTS(SELECT 1 FROM dictionary_discoveries WHERE source_id=?1) FROM dictionary_sources WHERE id=?1",
                    operation_failure)) {
                return false;
            }
            if (!source.bind(1, id, operation_failure)) {
                return false;
            }

            diagnostics::Failure row_failure;
            const auto row_state = source.step(row_failure);
            if (row_state == sqlite::Step::failed) {
                operation_failure = row_failure;
                return false;
            }
            const bool row = row_state == sqlite::Step::row;
            if (!row) {
                operation_failure = diagnostics::Failure{"name_source_not_found", "Dictionary source was removed"};
                return false;
            }
            output = {{source.text(0), source.text(1)}, source.number(3), id};
            revision = source.text(2);
            return true;
        }
        bool status(Connection &db, Id id, names::Status &operation_output, diagnostics::Failure &operation_failure) {
            names::Status result;
            if (!identity(db, id, result.identity, result.commit, operation_failure)) {
                return false;
            }
            Query count;
            if (!count.prepare(db,
                    "SELECT count(*),coalesce(sum(n),0),coalesce(sum(n>1),0) FROM "
                    "(SELECT count(*) n FROM dictionary_entries WHERE source_id=? GROUP BY key_domain,name_key)",
                    operation_failure)) {
                return false;
            }
            if (!count.bind(1, id, operation_failure)) {
                return false;
            }

            if (count.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            result.keys = count.number(0);
            result.mappings = count.number(1);
            result.conflicts = count.number(2);
            Query manual;
            if (!manual.prepare(db,
                    "SELECT count(*) FROM dictionary_entries WHERE source_id=? AND selected=1",
                    operation_failure)) {
                return false;
            }
            if (!manual.bind(1, id, operation_failure)) {
                return false;
            }

            if (manual.step(operation_failure) == sqlite::Step::failed) {
                return false;
            }
            result.manual = manual.number(0);
            Query provenance;
            if (!provenance.prepare(db,
                    "SELECT blob FROM dictionary_inputs WHERE source_id=? ORDER BY path LIMIT 1",
                    operation_failure) ||
                !provenance.bind(1, id, operation_failure)) {
                return false;
            }
            const auto input = provenance.step(operation_failure);
            if (input == sqlite::Step::failed) {
                return false;
            }
            constexpr std::string_view prefix = "github-release-cdb/1:";
            if (input == sqlite::Step::row) {
                const auto blob = provenance.text(0);
                if (std::string_view(blob).starts_with(prefix)) {
                    result.release_tag = blob.substr(prefix.size(), blob.find(':', prefix.size()) - prefix.size());
                }
            }
            operation_output = std::move(result);
            return true;
        }
        bool lookup(Connection &db,
            Id id,
            const DictionaryLookup &request,
            names::Snapshot &operation_output,
            diagnostics::Failure &operation_failure) {
            names::Snapshot result;
            Query source;
            if (!source.prepare(db,
                    "SELECT repository,branch,content_revision,generation,EXISTS(SELECT 1 FROM dictionary_discoveries WHERE source_id=?1) FROM dictionary_sources WHERE id=?1",
                    operation_failure)) {
                return false;
            }
            if (!source.bind(1, id, operation_failure)) {
                return false;
            }

            diagnostics::Failure present_failure;
            const auto present_state = source.step(present_failure);
            if (present_state == sqlite::Step::failed) {
                operation_failure = present_failure;
                return false;
            }
            const bool present = present_state == sqlite::Step::row;
            if (!present) {
                result.names.resize(request.keys.size());
                operation_output = std::move(result);
                return true;
            }
            result.identity = {{source.text(0), source.text(1)}, source.number(3), id};
            result.ready = !source.text(2).empty() || source.number(4) != 0;
            Query q;
            if (!q.prepare(db,
                    "SELECT " + effective_name_expression() + "," + std::string(effective_default_name_expression) +
                        ",COUNT(*),MAX(selected) FROM effective_dictionary WHERE source_id=? AND key_domain=? AND name_key=?",
                    operation_failure)) {
                return false;
            }
            for (auto key : request.keys) {
                if (!q.bind(1, id, operation_failure)) {
                    return false;
                }

                if (!q.bind(2, request.domain, operation_failure)) {
                    return false;
                }

                if (!q.bind(3, key, operation_failure)) {
                    return false;
                }

                diagnostics::Failure row_failure;
                const auto row_state = q.step(row_failure);
                if (row_state == sqlite::Step::failed) {
                    operation_failure = row_failure;
                    return false;
                }
                const bool row = row_state == sqlite::Step::row;
                if (row && q.number(2)) {
                    result.names.push_back(names::Name{q.text(0), q.text(1), q.number(2), q.number(3) != 0});
                } else {
                    result.names.emplace_back();
                }
                if (!q.reset(operation_failure)) {
                    return false;
                }
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace storage
    bool DictionaryRepository::sources(std::vector<DictionarySource> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        std::vector<DictionarySource> database_value;
        if (!storage::sources(*lease.db, database_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(database_value);
        return true;
    }
    bool DictionaryRepository::add_source(const names::Source &source,
        DictionarySource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if (source.repository.empty() || source.branch.empty()) {
            operation_failure = diagnostics::Failure{"invalid_name_source", "Repository and branch are required"};
            return false;
        }
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        storage::Query q;
        if (!q.prepare(write.db(),
                "INSERT INTO dictionary_sources(id,repository,branch) VALUES((random()&4611686018427387903)+1,?,?) ON CONFLICT(repository,branch) DO UPDATE SET repository=excluded.repository RETURNING id,content_revision",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, source.repository, operation_failure)) {
            return false;
        }

        if (!q.bind(2, source.branch, operation_failure)) {
            return false;
        }

        diagnostics::Failure query_value_failure;
        if (q.step(query_value_failure) == sqlite::Step::failed) {
            operation_failure = query_value_failure;
            return false;
        }
        DictionarySource result{q.number(0), source, q.text(1)};
        if (!q.reset(operation_failure)) {
            return false;
        }

        if (!write.commit(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool DictionaryRepository::update_source(
        Id id, const names::Source &source, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, operation_failure, stop) ||
            !storage::record_removed_dictionary_search(write.db(), id, operation_failure)) {
            return false;
        }
        storage::Query q;
        if (!q.prepare(write.db(),
                "UPDATE dictionary_sources SET repository=?,branch=?,content_revision='',generation=generation+1 WHERE id=?",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, source.repository, operation_failure)) {
            return false;
        }

        if (!q.bind(2, source.branch, operation_failure)) {
            return false;
        }

        if (!q.bind(3, id, operation_failure)) {
            return false;
        }

        if (q.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        storage::Query clear;
        if (!clear.prepare(write.db(), "DELETE FROM dictionary_entries WHERE source_id=?", operation_failure)) {
            return false;
        }
        if (!clear.bind(1, id, operation_failure)) {
            return false;
        }

        if (clear.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        storage::Query clear_inputs;
        if (!clear_inputs.prepare(write.db(), "DELETE FROM dictionary_inputs WHERE source_id=?", operation_failure) ||
            !clear_inputs.bind(1, id, operation_failure) ||
            clear_inputs.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        return storage::finish_dictionary_search_delta(write.db(), operation_failure) &&
            write.commit(operation_failure);
    }
    bool DictionaryRepository::remove_source(
        Id id, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, operation_failure, stop) ||
            !storage::record_removed_dictionary_search(write.db(), id, operation_failure)) {
            return false;
        }
        storage::Query q;
        if (!q.prepare(write.db(), "DELETE FROM dictionary_sources WHERE id=?", operation_failure)) {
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
        return storage::finish_dictionary_search_delta(write.db(), operation_failure) &&
            write.commit(operation_failure);
    }
    bool DictionaryRepository::status(
        Id id, names::Status &operation_output, diagnostics::Failure &operation_failure, std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        storage::Transaction tx;
        if (!tx.begin(*lease.db, false, operation_failure)) {
            return false;
        }
        return storage::status(*lease.db, id, operation_output, operation_failure);
    }
    bool DictionaryRepository::lookup(Id id,
        const DictionaryLookup &request,
        names::Snapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        storage::Transaction tx;
        if (!tx.begin(*lease.db, false, operation_failure)) {
            return false;
        }
        return storage::lookup(*lease.db, id, request, operation_output, operation_failure);
    }
    bool storage::dictionary_candidates(Connection &db,
        Id id,
        std::string_view domain,
        names::Key key,
        std::vector<std::string> &operation_output,
        diagnostics::Failure &operation_failure) {
        storage::Query q;
        if (!q.prepare(db,
                "SELECT name FROM dictionary_entries WHERE source_id=? AND key_domain=? AND name_key=? ORDER BY name",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, id, operation_failure)) {
            return false;
        }

        if (!q.bind(2, domain, operation_failure)) {
            return false;
        }

        if (!q.bind(3, key, operation_failure)) {
            return false;
        }

        std::vector<std::string> result;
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
            result.push_back(q.text(0));
        }
        operation_output = std::move(result);
        return true;
    }
    bool DictionaryRepository::candidates(Id id,
        std::string_view domain,
        names::Key key,
        std::vector<std::string> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, failure, stop)) {
            return false;
        }
        return storage::dictionary_candidates(*lease.db, id, domain, key, output, failure);
    }
    bool DictionaryRepository::add_candidates(const names::Identity &expected,
        std::span<const names::Candidate> candidates,
        names::Addition &report,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, failure, stop)) {
            return false;
        }
        auto &db = write.db();
        names::Identity current;
        std::string revision;
        if (!storage::identity(db, expected.source_id, current, revision, failure)) {
            return false;
        }
        if (current != expected) {
            failure = {"name_source_changed", "Dictionary changed during name recovery"};
            return false;
        }
        storage::Query target, entry, origin, delta;
        if (!target.prepare(db,
                R"sql(SELECT 1 FROM assets a JOIN index_units u ON u.id=a.unit_id
        WHERE a.key_domain=?1 AND a.name_key=?2 AND a.type_id=?3 AND a.native_key=?4 AND u.revision=?5
        AND u.family='fastfile' AND u.format_version=?6 AND hex(substr(a.locator,1,32))=?7 COLLATE NOCASE LIMIT 1)sql",
                failure) ||
            !entry.prepare(db, "INSERT OR IGNORE INTO dictionary_entries VALUES(?1,?2,?3,?4,0)", failure) ||
            !origin.prepare(
                db, "INSERT OR IGNORE INTO dictionary_discoveries VALUES(?1,?2,?3,?4,?5,?6,?7,?8)", failure) ||
            !storage::begin_dictionary_search_delta(db, failure) ||
            !delta.prepare(db,
                "INSERT INTO temp.dictionary_search_delta SELECT ?1,1 WHERE (SELECT ready FROM asset_search_state WHERE id=1)=1 ON CONFLICT(text) DO UPDATE SET refs=refs+1",
                failure)) {
            return false;
        }
        std::uint64_t added = 0;
        for (const auto &item : candidates) {
            if (stop.stop_requested()) {
                failure = {"cancelled", "Name addition cancelled"};
                return false;
            }
            if (!target.bind(1, item.domain, failure) || !target.bind(2, item.key, failure) ||
                !target.bind(3, item.type, failure) || !target.bind(4, item.native_key, failure) ||
                !target.bind(5, item.revision, failure) ||
                !target.bind(6, std::string_view(item.domain == "asset" ? "25" : "24"), failure) ||
                !target.bind(7, item.asset_id, failure)) {
                return false;
            }
            const auto row = target.step(failure);
            if (row == sqlite::Step::failed || !target.reset(failure)) {
                return false;
            }
            if (row != sqlite::Step::row) {
                failure = {"source_changed", "Candidate no longer matches the catalog"};
                return false;
            }
            for (auto *q : {&entry, &origin}) {
                if (!q->bind(1, current.source_id, failure) || !q->bind(2, item.domain, failure) ||
                    !q->bind(3, item.key, failure) || !q->bind(4, item.name, failure)) {
                    return false;
                }
            }
            if (entry.step(failure) == sqlite::Step::failed || !entry.reset(failure)) {
                return false;
            }
            const bool fresh = sqlite3_changes(db.handle()) != 0;
            if (!origin.bind(5, static_cast<Id>(!fresh), failure) ||
                !origin.bind(6, std::string_view(item.inferred ? "search" : "asset"), failure) ||
                !origin.bind(7, item.asset_id, failure) || !origin.bind(8, item.revision, failure) ||
                origin.step(failure) == sqlite::Step::failed || !origin.reset(failure)) {
                return false;
            }
            added += sqlite3_changes(db.handle()) != 0;
            if (fresh &&
                (!delta.bind(1, item.name, failure) || delta.step(failure) == sqlite::Step::failed ||
                    !delta.reset(failure))) {
                return false;
            }
        }
        if (added) {
            storage::Query update;
            if (!update.prepare(db, "UPDATE dictionary_sources SET generation=generation+1 WHERE id=?", failure) ||
                !update.bind(1, current.source_id, failure) || update.step(failure) == sqlite::Step::failed ||
                !storage::record_dictionary_search_variants(db, current.source_id, true, failure) ||
                !build_variants(db, current.source_id, state->dictionary_rules, failure, stop, false, true) ||
                !storage::record_dictionary_search_variants(db, current.source_id, false, failure)) {
                return false;
            }
        }
        if (!storage::finish_dictionary_search_delta(db, failure)) {
            return false;
        }
        if (stop.stop_requested()) {
            failure = {"cancelled", "Name addition cancelled"};
            return false;
        }
        if (!write.commit(failure)) {
            return false;
        }
        report.committed = true;
        report.added = added;
        report.existing = candidates.size() - added;
        return true;
    }
    bool DictionaryRepository::select_name(Id id,
        std::string_view domain,
        names::Key key,
        const std::optional<std::string> &name,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const names::Identity *expected) const {
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        names::Identity current;
        std::string content_revision;
        if (!storage::identity(write.db(), id, current, content_revision, operation_failure)) {
            return false;
        }
        if (expected && current != *expected) {
            operation_failure = {"name_source_changed", "Dictionary candidates or selection changed; inspect again"};
            return false;
        }
        if (name) {
            storage::Query check;
            if (!check.prepare(write.db(),
                    "SELECT 1 FROM dictionary_entries WHERE source_id=? AND key_domain=? AND name_key=? AND name=?",
                    operation_failure)) {
                return false;
            }
            if (!check.bind(1, id, operation_failure)) {
                return false;
            }

            if (!check.bind(2, domain, operation_failure)) {
                return false;
            }

            if (!check.bind(3, key, operation_failure)) {
                return false;
            }

            if (!check.bind(4, *name, operation_failure)) {
                return false;
            }

            diagnostics::Failure row_failure;
            const auto row_state = check.step(row_failure);
            if (row_state == sqlite::Step::failed) {
                operation_failure = row_failure;
                return false;
            }
            const bool row = row_state == sqlite::Step::row;
            if (!row) {
                operation_failure =
                    diagnostics::Failure{"invalid_name_choice", "Selected name is no longer a candidate"};
                return false;
            }
        }
        storage::Query clear;
        if (!clear.prepare(write.db(),
                "UPDATE dictionary_entries SET selected=0 WHERE source_id=? AND key_domain=? AND name_key=? AND selected=1",
                operation_failure)) {
            return false;
        }
        if (!clear.bind(1, id, operation_failure)) {
            return false;
        }

        if (!clear.bind(2, domain, operation_failure)) {
            return false;
        }

        if (!clear.bind(3, key, operation_failure)) {
            return false;
        }

        if (clear.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        if (name) {
            storage::Query q;
            if (!q.prepare(write.db(),
                    "UPDATE dictionary_entries SET selected=1 WHERE source_id=? AND key_domain=? AND name_key=? AND name=?",
                    operation_failure)) {
                return false;
            }
            if (!q.bind(1, id, operation_failure)) {
                return false;
            }

            if (!q.bind(2, domain, operation_failure)) {
                return false;
            }

            if (!q.bind(3, key, operation_failure)) {
                return false;
            }

            if (!q.bind(4, *name, operation_failure)) {
                return false;
            }

            diagnostics::Failure query_value_failure;
            if (q.step(query_value_failure) == sqlite::Step::failed) {
                operation_failure = query_value_failure;
                return false;
            }
        }
        storage::Query revision;
        if (!revision.prepare(
                write.db(), "UPDATE dictionary_sources SET generation=generation+1 WHERE id=?", operation_failure) ||
            !revision.bind(1, id, operation_failure) || revision.step(operation_failure) == sqlite::Step::failed) {
            return false;
        }
        return write.commit(operation_failure);
    }
    bool DictionaryRepository::compare_import(const DictionarySource &expected,
        std::span<const DictionaryInput> inputs,
        std::string_view revision,
        std::vector<DictionaryInput> &committed_inputs,
        names::ImportReport &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const names::ProgressSink &progress) const {
        QCODEX_MEASURE_SCOPE(Database::CompareDictionaryManifest);
        storage::Lease lease;
        if (!lease.acquire(state, failure, stop)) {
            return false;
        }
        auto &db = *lease.db;
        names::ImportReport report;
        std::vector<DictionaryInput> previous;
        {
            storage::Transaction snapshot;
            if (!snapshot.begin(db, false, failure) || !verify_import_source(db, expected, failure) ||
                !read_import_manifest(db, expected.id, previous, failure)) {
                return false;
            }
            auto input = inputs.begin();
            for (const auto &old : previous) {
                while (input != inputs.end() && input->path < old.path) {
                    ++report.changed_files;
                    ++input;
                }
                if (input == inputs.end() || input->path != old.path) {
                    ++report.changed_files;
                    continue;
                }
                if (*input != old) {
                    ++report.changed_files;
                }
                ++input;
            }
            report.changed_files += std::distance(input, inputs.end());
            if (!report.changed_files && !storage::status(db, expected.id, report.status, failure)) {
                return false;
            }
        }
        if (!report.changed_files && expected.content_revision != revision) {
            if (progress) {
                progress({"write_wait", {}, 0, 0});
            }
            storage::Transaction tx;
            if (!begin_import_write(*state, db, tx, failure, stop)) {
                return false;
            }
            if (progress) {
                progress({"write", {}, 0, 0});
            }
            if (!verify_import_base(db, expected, previous, failure) ||
                !mark_import(db, expected, revision, false, failure)) {
                return false;
            }
            if (progress) {
                progress({"commit", {}, 0, 0});
            }
            if (!tx.commit(failure)) {
                return false;
            }
            report.committed = true;
            report.status.commit = revision;
        }
        committed_inputs = std::move(previous);
        output = std::move(report);
        return true;
    }

    struct DictionaryImport::Impl {
        storage::Lease lease;
        // 专用连接不归还池；statement、事务依次析构后关闭并清除 TEMP 文件。
        storage::ConnectionOwner connection;
        storage::Transaction staging;
        storage::Query insert;
    };
    DictionaryImport::DictionaryImport() = default;
    DictionaryImport::~DictionaryImport() = default;
    DictionaryImport::DictionaryImport(DictionaryImport &&) noexcept = default;
    DictionaryImport &DictionaryImport::operator=(DictionaryImport &&) noexcept = default;
    bool DictionaryRepository::prepare_import(
        DictionaryImport &output, diagnostics::Failure &failure, std::stop_token stop) const {
        auto prepared = std::make_unique<DictionaryImport::Impl>();
        if (!prepared->lease.acquire(state, failure, stop)) {
            return false;
        }
        prepared->connection = std::move(prepared->lease.db);
        auto &db = *prepared->connection;
        if (!db.execute(
                "PRAGMA temp_store=FILE;CREATE TEMP TABLE incoming(key_domain TEXT NOT NULL,name_key INTEGER NOT NULL,name TEXT NOT NULL,PRIMARY KEY(key_domain,name_key,name)) WITHOUT ROWID;CREATE TEMP TABLE dictionary_removed(key_domain TEXT,name_key INTEGER,name TEXT,selected INTEGER,PRIMARY KEY(key_domain,name_key,name)) WITHOUT ROWID;",
                failure)) {
            return false;
        }
        auto &charge = *prepared->connection.get_deleter().charge;
        const auto main_cache_bytes = charge.budget->policy().connection / 2;
        constexpr std::uint64_t max_temp_cache_bytes = 512ull * 1024 * 1024;
        memory::SystemHeadroom headroom;
        auto temp_cache_bytes = main_cache_bytes;
        if (memory::system_headroom(headroom)) {
            const auto desired = std::min(max_temp_cache_bytes, std::min(headroom.commit, headroom.physical) / 8);
            diagnostics::Failure growth_failure;
            if (desired > temp_cache_bytes &&
                charge.budget->grow(charge.pages, main_cache_bytes + desired, growth_failure)) {
                temp_cache_bytes = desired;
            }
        }
        // TEMP 后端创建后再设置页缓存。专用连接关闭时结清额度，缓存页仍按需申请。
        const auto cache_sql = "PRAGMA temp.cache_size=-" + std::to_string(temp_cache_bytes / 1024);
        if (!db.execute(cache_sql.c_str(), failure) || !prepared->staging.begin(db, false, failure) ||
            !prepared->insert.prepare(db, "INSERT OR IGNORE INTO temp.incoming VALUES(?,?,?)", failure)) {
            return false;
        }
        output.impl = std::move(prepared);
        return true;
    }
    bool DictionaryImport::append(std::span<const DictionaryEntry> entries, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Database::StageDictionaryEntries);
        for (const auto &entry : entries) {
            auto &insert = impl->insert;
            if (!insert.bind(1, entry.domain, failure) || !insert.bind(2, entry.key, failure) ||
                !insert.bind(3, entry.name, failure) || insert.step(failure) == sqlite::Step::failed ||
                !insert.reset(failure)) {
                return false;
            }
        }
        return true;
    }
    bool DictionaryRepository::replace_source_entries(const DictionarySource &expected,
        DictionaryImport &prepared,
        std::span<const DictionaryInput> committed_inputs,
        std::span<const DictionaryInput> inputs,
        std::string_view revision,
        std::uint64_t changed_files,
        names::ImportReport &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const names::ProgressSink &progress,
        bool allow_discarded_choices) const {
        auto &stage = *prepared.impl;
        auto &db = *stage.connection;
        if (stage.lease.state != state) {
            std::terminate();
        }
        const auto phase = [&](std::string_view name) {
            if (progress) {
                progress({std::string(name), {}, 0, 0});
            }
        };
        const auto execute = [&](std::string_view sql) {
            storage::Query query;
            return query.prepare(db, sql, failure) && query.bind(1, expected.id, failure) &&
                query.step(failure) != sqlite::Step::failed;
        };

        phase("compare");
        names::ImportReport report;
        report.changed_files = changed_files;
        report.status.identity = {expected.source, expected.generation, expected.id};
        report.status.commit = revision;
        bool initial;
        bool origins_changed = false;
        {
            // 仅向 TEMP 写入差集，主库在同一读取视图中保持只读。
            QCODEX_MEASURE_SCOPE(Database::PrepareDictionaryDelta);
            if (!verify_import_base(db, expected, committed_inputs, failure)) {
                return false;
            }
            storage::Query existing;
            if (!existing.prepare(db, "SELECT 1 FROM dictionary_entries WHERE source_id=?1 LIMIT 1", failure) ||
                !existing.bind(1, expected.id, failure)) {
                return false;
            }
            const auto row = existing.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            initial = row == sqlite::Step::done;
            if (!db.execute(
                    "CREATE TEMP TABLE changed_origins(key_domain TEXT,name_key INTEGER,name TEXT,PRIMARY KEY(key_domain,name_key,name)) WITHOUT ROWID",
                    failure) ||
                !execute(
                    R"sql(INSERT INTO temp.changed_origins SELECT key_domain,name_key,name FROM dictionary_discoveries d
            WHERE source_id=?1 AND upstream<>EXISTS(SELECT 1 FROM temp.incoming i WHERE (i.key_domain,i.name_key,i.name)=(d.key_domain,d.name_key,d.name)))sql")) {
                return false;
            }
            origins_changed = sqlite3_changes(db.handle()) != 0;
            if (!execute(
                    "INSERT OR IGNORE INTO temp.incoming SELECT key_domain,name_key,name FROM dictionary_discoveries WHERE source_id=?1")) {
                return false;
            }
            if (initial) {
                if (!db.execute("CREATE TEMP VIEW dictionary_added AS SELECT * FROM incoming;", failure)) {
                    return false;
                }
            } else if (!db.execute(R"sql(
CREATE TEMP TABLE dictionary_added(key_domain TEXT,name_key INTEGER,name TEXT,PRIMARY KEY(key_domain,name_key,name)) WITHOUT ROWID;
)sql",
                           failure) ||
                !execute(R"sql(
INSERT INTO temp.dictionary_added
 SELECT i.* FROM temp.incoming i WHERE NOT EXISTS(SELECT 1 FROM dictionary_entries e
 WHERE e.source_id=?1 AND (e.key_domain,e.name_key,e.name)=(i.key_domain,i.name_key,i.name))
)sql") || !execute(R"sql(
INSERT INTO temp.dictionary_removed
 SELECT e.key_domain,e.name_key,e.name,e.selected FROM dictionary_entries e WHERE e.source_id=?1
 AND NOT EXISTS(SELECT 1 FROM temp.incoming i
 WHERE (i.key_domain,i.name_key,i.name)=(e.key_domain,e.name_key,e.name))
)sql")) {
                return false;
            }
            storage::Query totals;
            if (!totals.prepare(db,
                    R"sql(
SELECT count(*),coalesce(sum(n),0),coalesce(sum(n>1),0),
 (SELECT count(*) FROM dictionary_entries WHERE source_id=?1 AND selected=1)
FROM (SELECT count(*) n FROM temp.incoming GROUP BY key_domain,name_key)
)sql",
                    failure) ||
                !totals.bind(1, expected.id, failure) || totals.step(failure) != sqlite::Step::row) {
                return false;
            }
            report.status.keys = totals.number(0);
            report.status.mappings = totals.number(1);
            report.status.conflicts = totals.number(2);
            report.status.manual = totals.number(3);
            if (initial) {
                report.added_keys = report.status.keys;
                report.added_mappings = report.status.mappings;
            } else {
                storage::Query delta;
                if (!delta.prepare(db,
                        R"sql(
SELECT (SELECT count(*) FROM temp.dictionary_added),
 (SELECT count(*) FROM (SELECT DISTINCT key_domain,name_key FROM temp.dictionary_added) a
  WHERE NOT EXISTS(SELECT 1 FROM dictionary_entries e
   WHERE e.source_id=?1 AND e.key_domain=a.key_domain AND e.name_key=a.name_key)),
 count(*),coalesce(sum(selected),0)
 FROM temp.dictionary_removed
)sql",
                        failure) ||
                    !delta.bind(1, expected.id, failure) || delta.step(failure) != sqlite::Step::row) {
                    return false;
                }
                report.added_mappings = delta.number(0);
                report.added_keys = delta.number(1);
                report.removed_mappings = delta.number(2);
                report.discarded_choices = delta.number(3);
                report.status.manual -= report.discarded_choices;
            }
        }
        if (!allow_discarded_choices && report.discarded_choices) {
            output = std::move(report);
            return true;
        }
        if (!db.execute(
                "CREATE TEMP TABLE incoming_inputs(path TEXT PRIMARY KEY,blob TEXT NOT NULL,rules TEXT NOT NULL) WITHOUT ROWID;",
                failure)) {
            return false;
        }
        storage::Query input_insert;
        if (!input_insert.prepare(db, "INSERT INTO temp.incoming_inputs VALUES(?,?,?)", failure)) {
            return false;
        }
        for (const auto &input : inputs) {
            if (!input_insert.bind(1, input.path, failure) || !input_insert.bind(2, input.blob, failure) ||
                !input_insert.bind(3, input.rules, failure) || input_insert.step(failure) == sqlite::Step::failed ||
                !input_insert.reset(failure)) {
                return false;
            }
        }
        if (!stage.staging.commit(failure)) {
            return false;
        }
        report.content_changed = origins_changed || report.added_mappings || report.removed_mappings;

        phase("write_wait");
        storage::Transaction tx;
        if (!begin_import_write(*state, db, tx, failure, stop)) {
            return false;
        }
        phase("write");
        if (!verify_import_base(db, expected, committed_inputs, failure)) {
            return false;
        }
        if (origins_changed &&
            !execute(
                "UPDATE dictionary_discoveries SET upstream=1-upstream WHERE source_id=?1 AND (key_domain,name_key,name) IN (SELECT * FROM temp.changed_origins)")) {
            return false;
        }
        if (report.content_changed) {
            QCODEX_MEASURE_SCOPE(Database::WriteDictionaryDelta);
            // initial 只表示当前来源为空。持有主库写事务时再核验整张词条表。
            std::int64_t has_entries = 1;
            if (initial &&
                !sqlite::read_scalar(db, "SELECT EXISTS(SELECT 1 FROM dictionary_entries)", has_entries, failure)) {
                return false;
            }
            const bool build_text_index = !has_entries;
            if (!storage::begin_dictionary_search_delta(db, failure) ||
                (!initial && !storage::record_dictionary_search_variants(db, expected.id, true, failure)) ||
                (build_text_index && !db.execute("DROP INDEX IF EXISTS dictionary_text_lookup", failure)) ||
                (report.removed_mappings && !execute(R"sql(
DELETE FROM dictionary_entries WHERE (source_id,key_domain,name_key,name) IN
 (SELECT ?1,key_domain,name_key,name FROM temp.dictionary_removed)
)sql")) ||
                (report.added_mappings &&
                    !execute(
                        "INSERT INTO dictionary_entries SELECT ?1,key_domain,name_key,name,0 FROM temp.dictionary_added")) ||
                (build_text_index && !storage::create_dictionary_text_lookup(db, failure))) {
                return false;
            }
            ++report.status.identity.generation;
        }

        // 只写入变化的清单路径；保留相同域、键和名称的现有选择。
        if (!execute(R"sql(
DELETE FROM dictionary_inputs WHERE source_id=?1 AND path NOT IN (SELECT path FROM temp.incoming_inputs)
)sql") || !execute(R"sql(
INSERT INTO dictionary_inputs SELECT ?1,path,blob,rules FROM temp.incoming_inputs WHERE 1
 ON CONFLICT(source_id,path) DO UPDATE SET blob=excluded.blob,rules=excluded.rules
 WHERE blob<>excluded.blob OR rules<>excluded.rules
)sql") || !mark_import(db, expected, revision, report.content_changed, failure)) {
            return false;
        }
        if (report.content_changed) {
            phase("search");
            if (!build_variants(db, expected.id, state->dictionary_rules, failure, stop, false, true) ||
                !storage::record_dictionary_search_variants(db, expected.id, false, failure) ||
                !storage::record_dictionary_search_entries(db, initial, failure) ||
                !storage::finish_dictionary_search_delta(db, failure)) {
                return false;
            }
        }
        phase("commit");
        {
            QCODEX_MEASURE_SCOPE(Database::CommitDictionaryImport);
            if (!tx.commit(failure)) {
                return false;
            }
        }
        report.committed = true;
        output = std::move(report);
        return true;
    }
    bool storage::dictionary_page(Connection &db,
        Id id,
        std::string_view domain,
        const names::Query &request,
        names::Page &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!request.limit || request.limit > 1000) {
            operation_failure =
                diagnostics::Failure{"invalid_query", "Dictionary page size must be between 1 and 1000"};
            return false;
        }
        if (!id) {
            if (request.cursor) {
                operation_failure = {"stale_cursor", "Dictionary source was removed; reload its first page"};
                return false;
            }
            operation_output = {};
            return true;
        }
        names::Page result;
        std::string revision;
        if (!storage::identity(db, id, result.identity, revision, operation_failure)) {
            return false;
        }
        std::uint64_t offset = 0;
        if (request.cursor) {
            std::vector<std::uint8_t> bytes;
            if (!io::decode_field_token(*request.cursor, bytes, operation_failure)) {
                return false;
            }
            io::FieldReader cursor(bytes);
            std::uint64_t source;
            if (!cursor.number(source, operation_failure)) {
                return false;
            }
            std::uint64_t generation;
            if (!cursor.number(generation, operation_failure)) {
                return false;
            }
            std::string text;
            if (!cursor.text(text, operation_failure)) {
                return false;
            }
            std::string filter;
            if (!cursor.text(filter, operation_failure)) {
                return false;
            }
            std::string key_domain;
            if (!cursor.text(key_domain, operation_failure)) {
                return false;
            }
            std::uint64_t value;
            if (!cursor.number(value, operation_failure)) {
                return false;
            }
            if (!cursor.finish(operation_failure)) {
                return false;
            }

            if (source != id || generation != result.identity.generation || text != request.text ||
                filter != request.filter || key_domain != domain) {
                operation_failure = diagnostics::Failure{"stale_cursor", "Dictionary changed; reload its first page"};
                return false;
            }
            offset = value;
        }
        std::string filter = "";
        if (request.filter == "conflicts") {
            filter = " AND r.candidate_count>1";
        } else if (request.filter == "local") {
            filter =
                " AND EXISTS(SELECT 1 FROM dictionary_discoveries d WHERE (d.source_id,d.key_domain,d.name_key)=(r.source_id,r.key_domain,r.name_key))";
        } else if (request.filter == "manual") {
            filter = " AND r.manual=1";
        } else if (!request.filter.empty() && request.filter != "all") {
            operation_failure = diagnostics::Failure{"invalid_query", "Unknown dictionary filter"};
            return false;
        }
        storage::Query q;
        if (!q.prepare(db,
                "SELECT r.name_key,r.name,r.default_name,r.candidate_count,r.manual FROM resolved_dictionary r WHERE r.source_id=?1 AND r.key_domain=?2 AND (?3='' OR EXISTS(SELECT 1 FROM dictionary_entries e WHERE e.source_id=r.source_id AND e.key_domain=r.key_domain AND e.name_key=r.name_key AND e.name LIKE ?4 ESCAPE '\\'))" +
                    filter + " ORDER BY r.name_key LIMIT ?5 OFFSET ?6",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, id, operation_failure)) {
            return false;
        }

        if (!q.bind(2, domain, operation_failure)) {
            return false;
        }

        if (!q.bind(3, request.text, operation_failure)) {
            return false;
        }

        if (!q.bind(4, storage::like(request.text), operation_failure)) {
            return false;
        }

        if (!q.bind(5, request.limit + 1, operation_failure)) {
            return false;
        }

        if (!q.bind(6, offset, operation_failure)) {
            return false;
        }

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
            if (result.rows.size() == request.limit) {
                io::FieldWriter cursor;
                cursor.number(id);
                cursor.number(result.identity.generation);
                cursor.text(request.text);
                cursor.text(request.filter);
                cursor.text(domain);
                cursor.number(offset + request.limit);
                result.next_cursor = cursor.token();
                break;
            }
            result.rows.push_back({q.number(0), {q.text(1), q.text(2), q.number(3), q.number(4) != 0}});
        }
        operation_output = std::move(result);
        return true;
    }
    bool DictionaryRepository::page(Id id,
        std::string_view domain,
        const names::Query &request,
        names::Page &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, failure, stop)) {
            return false;
        }
        storage::Transaction tx;
        if (!tx.begin(*lease.db, false, failure)) {
            return false;
        }
        return storage::dictionary_page(*lease.db, id, domain, request, output, failure);
    }
} // namespace qcodex::database

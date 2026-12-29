#include "storage.hpp"
#include <algorithm>
#include <unordered_map>
#include <set>
#include <charconv>
#include <map>
#include <tuple>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database {
    namespace storage {
        bool prepare_names(Connection &db, Query &q, diagnostics::Failure &failure) {
            return q.prepare(db,
                "INSERT OR IGNORE INTO asset_names(asset_id,language,name,origin,import_key) VALUES(?,?,?,?,?)",
                failure);
        }
        bool insert_names(Query &q, Id id, std::span<const AssetName> names, diagnostics::Failure &operation_failure) {
            for (const auto &name : names) {
                if (!q.bind(1, id, operation_failure)) {
                    return false;
                }

                if (!q.bind(2, name.language, operation_failure)) {
                    return false;
                }

                if (!q.bind(3, name.name, operation_failure)) {
                    return false;
                }

                if (!q.bind(4, name.origin, operation_failure)) {
                    return false;
                }

                if (!q.bind(5, name.import_key, operation_failure)) {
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
            return true;
        }
        namespace {
            Asset read_asset(const Query &q) {
                Asset asset;
                asset.id = q.number(0);
                asset.file = q.number(1);
                asset.ordinal = q.number(2);
                asset.type_id = q.text(3);
                asset.native_key = q.optional(4);
                asset.key_domain = q.optional(5);
                if (!q.null(6)) {
                    asset.name_key = q.number(6);
                }
                asset.locator = q.bytes(7);
                asset.binding = {q.text(8),
                    q.text(9),
                    q.text(10),
                    q.text(11),
                    q.text(12),
                    q.text(13),
                    q.text(14),
                    q.text(15).empty() ? std::nullopt : std::optional(q.text(15)),
                    q.optional(16)};
                // 数据库路径来自写入时已核验的 UTF-8；失败在调用入口处理，不能访问来源内容。
                asset.installation_root = std::filesystem::u8path(q.text(17));
                asset.relative_path = q.text(18);
                asset.source_path = asset.installation_root / std::filesystem::u8path(asset.relative_path);
                asset.type_name = q.text(19);
                asset.codec = {q.text(20), q.text(21), static_cast<std::uint32_t>(q.number(22))};
                if (!q.null(23)) {
                    asset.unit_ordinal = q.number(23);
                }
                return asset;
            }
            /**
             * @brief 在当前连接的读取快照内，按本批去重的词库复合键解析名称。
             * @param[in] dictionary 当前读取会话选择的词库来源。
             * @param[in,out] assets 仅回填 dictionary_name；调用者在全部读取成功后发布资产。
             * @note 复用词库按键读取的人工选择、派生候选和歧义规则，不建立跨会话名称缓存。
             */
            bool read_dictionary_names(
                Connection &db, std::span<Asset> assets, Id dictionary, diagnostics::Failure &failure) {
                QCODEX_MEASURE_SCOPE(Database::ResolveAssetDictionaryNames);
                std::map<std::string, std::map<names::Key, std::vector<Asset *>>> targets;
                for (auto &asset : assets) {
                    if (asset.key_domain && asset.name_key) {
                        targets[*asset.key_domain][*asset.name_key].push_back(&asset);
                    }
                }
                for (const auto &[domain, keys] : targets) {
                    DictionaryLookup request;
                    request.domain = domain;
                    request.keys.reserve(keys.size());
                    for (const auto &key_targets : keys) {
                        request.keys.push_back(key_targets.first);
                    }
                    QCODEX_MEASURE_COUNT(Database::AssetDictionaryKeys, request.keys.size());
                    names::Snapshot resolved;
                    if (!lookup(db, dictionary, request, resolved, failure)) {
                        return false;
                    }
                    std::size_t index = 0;
                    for (const auto &key_targets : keys) {
                        for (auto *asset : key_targets.second) {
                            asset->dictionary_name = resolved.names[index];
                        }
                        ++index;
                    }
                }
                return true;
            }
            /** @brief 仅装入当前页的名称；每批参数不超过连接实际限制和 256，保留每项证据排序。 */
            bool read_names(Connection &db, std::span<Asset> assets, Id dictionary, diagnostics::Failure &failure) {
                QCODEX_MEASURE_SCOPE(Database::ReadAssetNames);
                if (!read_dictionary_names(db, assets, dictionary, failure)) {
                    return false;
                }
                const auto batch_size = static_cast<std::size_t>(
                    std::min(256, sqlite3_limit(db.handle(), SQLITE_LIMIT_VARIABLE_NUMBER, -1)));
                for (std::size_t start = 0; start < assets.size(); start += batch_size) {
                    auto batch = assets.subspan(start, std::min(batch_size, assets.size() - start));
                    std::string sql =
                        "SELECT a.id,n.language,n.name,n.origin,n.import_key,i.reader_revision,n.asset_id FROM assets a LEFT JOIN asset_names n ON n.asset_id=a.id LEFT JOIN asset_name_indices i ON i.asset_id=a.id WHERE a.id IN (";
                    for (std::size_t i = 0; i < batch.size(); ++i) {
                        sql += i ? ",?" : "?";
                    }
                    sql += ") ORDER BY a.id,n.language,n.name,n.origin,n.import_key";
                    Query query;
                    if (!query.prepare(db, sql, failure)) {
                        return false;
                    }
                    std::unordered_map<Id, Asset *> targets;
                    for (std::size_t i = 0; i < batch.size(); ++i) {
                        targets.emplace(batch[i].id, &batch[i]);
                        if (!query.bind(static_cast<int>(i + 1), batch[i].id, failure)) {
                            return false;
                        }
                    }
                    while (true) {
                        const auto step = query.step(failure);
                        if (step == sqlite::Step::failed) {
                            return false;
                        }
                        if (step == sqlite::Step::done) {
                            break;
                        }
                        auto &asset = *targets.at(query.number(0));
                        asset.display_reader_revision = query.text(5);
                        if (query.number(6)) {
                            asset.names.push_back({query.text(1), query.text(2), query.text(3), query.text(4)});
                        }
                    }
                    std::string detail_sql =
                        "SELECT asset_id,language,text,lookup_key,source_path,source_revision,ordinal,error_code,error_message FROM display_name_details WHERE asset_id IN (";
                    for (std::size_t index = 0; index < batch.size(); ++index) {
                        detail_sql += index ? ",?" : "?";
                    }
                    detail_sql += ") ORDER BY asset_id,position";
                    Query details;
                    if (!details.prepare(db, detail_sql, failure)) {
                        return false;
                    }
                    for (std::size_t index = 0; index < batch.size(); ++index) {
                        if (!details.bind(static_cast<int>(index + 1), batch[index].id, failure)) {
                            return false;
                        }
                    }
                    for (;;) {
                        const auto row = details.step(failure);
                        if (row == sqlite::Step::failed) {
                            return false;
                        }
                        if (row == sqlite::Step::done) {
                            break;
                        }
                        targets.at(details.number(0))
                            ->display_details.push_back({details.text(1),
                                details.text(2),
                                details.text(3),
                                details.text(4),
                                details.text(5),
                                static_cast<std::uint64_t>(details.number(6)),
                                details.text(7),
                                details.text(8)});
                    }
                    for (const bool unit : {false, true}) {
                        std::string location_sql =
                            "SELECT l.asset_id,r.file_id,r.offset,r.stored_size,r.logical_offset,r.logical_size,r.content_token,r.metadata,v.root_path,f.relative_path,r.native_key,r.type_id FROM asset_locations l JOIN source_ranges r ON r.id=l.range_id JOIN version_files f ON f.id=r.file_id JOIN versions v ON v.id=f.version_id WHERE l.asset_id IN (";
                        if (unit) {
                            location_sql =
                                "SELECT a.id,r.file_id,r.offset,r.stored_size,r.logical_offset,r.logical_size,r.content_token,r.metadata,v.root_path,f.relative_path,r.native_key,r.type_id FROM assets a JOIN unit_locations l ON l.unit_id=a.unit_id JOIN source_ranges r ON r.id=l.range_id JOIN version_files f ON f.id=r.file_id JOIN versions v ON v.id=f.version_id WHERE a.id IN (";
                        }
                        for (std::size_t n = 0; n < batch.size(); ++n) {
                            location_sql += n ? ",?" : "?";
                        }
                        location_sql += ") ORDER BY 1,r.file_id,r.offset,r.logical_offset";
                        Query locations;
                        if (!locations.prepare(db, location_sql, failure)) {
                            return false;
                        }
                        for (std::size_t n = 0; n < batch.size(); ++n) {
                            if (!locations.bind(static_cast<int>(n + 1), batch[n].id, failure)) {
                                return false;
                            }
                        }
                        for (;;) {
                            const auto row = locations.step(failure);
                            if (row == sqlite::Step::failed) {
                                return false;
                            }
                            if (row == sqlite::Step::done) {
                                break;
                            }
                            AssetLocation location;
                            location.file = locations.number(1);
                            location.offset = locations.number(2);
                            location.stored_size = locations.number(3);
                            location.logical_offset = locations.number(4);
                            location.logical_size = locations.number(5);
                            location.content_token = locations.bytes(6);
                            location.metadata = locations.bytes(7);
                            location.native_key = locations.text(10);
                            location.type_id = locations.text(11);
                            std::filesystem::path root, relative;
                            if (!io::decode_path(locations.text(8), root, failure) ||
                                !io::decode_path(locations.text(9), relative, failure)) {
                                return false;
                            }
                            location.path = root / relative;
                            auto *asset = targets.at(locations.number(0));
                            (unit ? asset->unit_locations : asset->locations).push_back(std::move(location));
                        }
                    }
                }
                return true;
            }
            // 文本谓词沿用词库解析视图；详情在基础行读取后按本批复合键解析，
            // 避免相关聚合子查询为整份词库建立临时索引。
            const std::string dictionary_key =
                " FROM effective_dictionary WHERE source_id=0 AND ?1>=0 AND key_domain=a.key_domain AND name_key=a.name_key)";
            const std::string dictionary_name = "(SELECT " + effective_name_expression() + dictionary_key;
            const std::string columns =
                "a.id,u.file_id,a.ordinal,a.type_id,a.native_key,a.key_domain,a.name_key,a.locator,u.provider,u.family,u.format_version,u.adapter_revision,u.reader_revision,u.revision,u.format,u.source_key,u.object_revision,v.root_path,f.relative_path,t.display_name,c.provider,c.format,c.version,u.native_ordinal";
            constexpr auto join =
                " FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id JOIN versions v ON v.id=f.version_id JOIN asset_types t ON t.type_id=a.type_id JOIN locator_codecs c ON c.id=a.codec_id ";
        } // namespace
        bool assets(Connection &db,
            const AssetQuery &request,
            AssetPage &operation_output,
            diagnostics::Failure &operation_failure,
            State *state,
            std::uint64_t view) {
            QCODEX_MEASURE_SCOPE(Database::AssetQuery);
            if (!request.limit || request.limit > 10000) {
                operation_failure =
                    diagnostics::Failure{"invalid_query", "Asset page size must be between 1 and 10000"};
                return false;
            }
            Transaction local_view;
            if (sqlite3_get_autocommit(db.handle()) && !local_view.begin(db, false, operation_failure)) {
                return false;
            }
            std::optional<names::Key> native_number;
            if (request.native_hash) {
                std::uint64_t raw;
                const auto &text = *request.native_hash;
                const auto parsed = std::from_chars(text.data(), text.data() + text.size(), raw, 16);
                if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
                    operation_failure = {"invalid_query", "Native hash must contain a complete hexadecimal key"};
                    return false;
                }
                if (raw <= INT64_MAX) {
                    native_number = raw;
                }
            }
            std::string type_predicate;
            std::string where = " WHERE f.version_id=?2";
            int parameter = 3;
            const auto param = [&] {
                return "?" + std::to_string(parameter++);
            };
            if (!request.path_prefix.empty()) {
                where += " AND f.relative_path LIKE " + param() + " ESCAPE '\\' COLLATE NOCASE";
            }
            if (request.directory) {
                where += " AND f.relative_path LIKE " + param() + " ESCAPE '\\' COLLATE NOCASE";
                where += " AND substr(f.relative_path,length(" + param() + ")+1) NOT LIKE '%\\%'";
            }
            if (request.file) {
                where += " AND f.id=" + param();
            }
            if (request.unit_key) {
                where += " AND u.source_key=" + param();
            }
            if (request.ordinals) {
                if (request.ordinals->empty()) {
                    where += " AND 0";
                } else {
                    where += " AND a.ordinal IN (";
                    for (std::size_t n = 0; n < request.ordinals->size(); ++n) {
                        where += n ? "," + param() : param();
                    }
                    where += ')';
                }
            }
            if (request.key_domain) {
                where += " AND a.key_domain=" + param();
            }
            if (request.name_key) {
                where += " AND a.name_key=" + param();
            }
            if (request.identity) {
                where += " AND substr(a.locator,1,32)=" + param();
            }
            if (request.identities) {
                where += " AND substr(a.locator,1,32) IN (";
                for (std::size_t i = 0; i < request.identities->size(); ++i) {
                    where += (i ? "," : "") + param();
                }
                where += ')';
            }
            if (request.native_hash) {
                const auto p = param();
                where += " AND (a.native_key COLLATE NOCASE IN (" + p + ",'0x'||" + p + ")";
                if (native_number) {
                    where += " OR a.name_key=" + param();
                }
                where += ')';
            }
            if (request.native_key) {
                where += " AND a.native_key COLLATE NOCASE=" + param();
            }
            if (request.files) {
                where += " AND f.id IN (";
                bool first = true;
                for (auto id : *request.files) {
                    if (!first) {
                        where += ',';
                    }
                    first = false;
                    where += param();
                }
                where += ')';
            }
            if (request.relative_paths) {
                where += " AND f.relative_path COLLATE NOCASE IN (";
                for (std::size_t i = 0; i < request.relative_paths->size(); ++i) {
                    where += (i ? "," : "") + param();
                }
                where += ')';
            }
            if (!request.excluded_relative_paths.empty()) {
                where += " AND f.relative_path COLLATE NOCASE NOT IN (";
                for (std::size_t i = 0; i < request.excluded_relative_paths.size(); ++i) {
                    where += (i ? "," : "") + param();
                }
                where += ')';
            }
            if (!request.type_ids.empty()) {
                const auto start = where.size();
                where += " AND a.type_id IN (";
                bool first = true;
                for (const auto &type : request.type_ids) {
                    if (!first) {
                        where += ',';
                    }
                    first = false;
                    where += param();
                }
                where += ')';
                type_predicate = where.substr(start);
            }
            // 汇总表只有来源和类型，估算上界时不能拼接依赖资产行号的关系过滤。
            const auto estimate_scope = where;
            if (request.hide_empty_assemblies) {
                where += " AND NOT EXISTS(SELECT 1 FROM assembly_browser r WHERE r.root_asset_id=a.id "
                         "AND r.revision=2 AND r.status='no_assembly')";
            }
            if (request.missing_roster) {
                where +=
                    " AND NOT EXISTS(SELECT 1 FROM assembly_browser r WHERE r.root_asset_id=a.id AND r.revision=2)";
            }
            const auto text_scope = where;
            bool broad_candidates = false;
            std::vector<SearchNode> expression = request.expression;
            if (expression.empty() && !request.text.empty()) {
                expression.push_back({SearchNode::Kind::term, request.text});
            }
            std::vector<std::string> text_parameters;
            std::vector<std::string> special_predicates;
            for (const auto &node : expression) {
                if (node.kind != SearchNode::Kind::term) {
                    continue;
                }
                const auto p = param();
                text_parameters.push_back(p);
                std::string predicate;
                if (node.identity) {
                    predicate = "substr(a.locator,1,32)=" + p;
                } else if (node.native_hash) {
                    predicate =
                        "a.id IN (SELECT id FROM assets WHERE native_key COLLATE NOCASE IN (" + p + ",'0x'||" + p + ")";
                    if (node.name_key) {
                        predicate += " UNION SELECT id FROM assets WHERE name_key=" + param();
                    }
                    predicate += ")";
                }
                if (!node.type_ids.empty()) {
                    predicate += " AND a.type_id IN (";
                    for (std::size_t n = 0; n < node.type_ids.size(); ++n) {
                        predicate += (n ? "," : "") + param();
                    }
                    predicate += ')';
                }
                if (node.impossible) {
                    predicate += " AND 0";
                }
                special_predicates.push_back(std::move(predicate));
            }
            std::vector<std::string> candidate_tables(text_parameters.size());
            const bool assembly_text = !request.assembly_name_language.empty() &&
                std::ranges::any_of(special_predicates, [](const auto &predicate) {
                return predicate.empty();
            });
            const auto text_predicate = [&](bool candidates, bool labels) {
                std::vector<std::string> predicates;
                std::size_t term = 0;
                for (const auto &node : expression) {
                    if (node.kind == SearchNode::Kind::term) {
                        const auto &p = text_parameters[term];
                        const auto &table = candidate_tables[term];
                        const auto &special = special_predicates[term++];
                        if (!special.empty()) {
                            predicates.push_back("(" + special + ")");
                        } else if (candidates && !table.empty()) {
                            predicates.push_back(
                                "(" + p + " IS NOT NULL AND a.id IN (SELECT id FROM temp." + table + "))");
                        } else {
                            predicates.push_back("(COALESCE(a.native_key LIKE " + p + " ESCAPE '\\',0) OR COALESCE(" +
                                (labels ? "(SELECT name FROM temp.search_labels WHERE id=a.id)" : dictionary_name) +
                                " LIKE " + p +
                                " ESCAPE '\\',0) OR EXISTS(SELECT 1 FROM asset_names n WHERE n.asset_id=a.id AND n.name LIKE " +
                                p + " ESCAPE '\\'))");
                        }
                    } else if (node.kind == SearchNode::Kind::negation) {
                        predicates.push_back("(NOT (" + predicates[node.left] + "))");
                    } else {
                        predicates.push_back("(" + predicates[node.left] +
                            (node.kind == SearchNode::Kind::conjunction ? " AND " : " OR ") + predicates[node.right] +
                            ")");
                    }
                }
                return predicates.empty() ? std::string{} : " AND (" + predicates.back() + ")";
            };
            where += text_predicate(false, assembly_text);
            const auto bind = [&](Query &q, diagnostics::Failure &bind_failure, bool include_text = true) {
                if (!q.bind(1, request.dictionary_source, bind_failure)) {
                    return false;
                }

                if (!q.bind(2, request.version, bind_failure)) {
                    return false;
                }

                int n = 3;
                if (!request.path_prefix.empty() && !q.bind(n++, like(request.path_prefix).substr(1), bind_failure)) {
                    return false;
                }
                if (request.directory) {
                    if (!q.bind(n++, like(*request.directory).substr(1), bind_failure) ||
                        !q.bind(n++, *request.directory, bind_failure)) {
                        return false;
                    }
                }
                if (request.file) {
                    if (!q.bind(n++, *request.file, bind_failure)) {
                        return false;
                    }
                }
                if (request.unit_key && !q.bind(n++, *request.unit_key, bind_failure)) {
                    return false;
                }
                if (request.ordinals) {
                    for (auto ordinal : *request.ordinals) {
                        if (!q.bind(n++, ordinal, bind_failure)) {
                            return false;
                        }
                    }
                }
                if (request.key_domain) {
                    if (!q.bind(n++, *request.key_domain, bind_failure)) {
                        return false;
                    }
                }
                if (request.name_key) {
                    if (!q.bind(n++, *request.name_key, bind_failure)) {
                        return false;
                    }
                }
                if (request.identity) {
                    if (!q.blob(n++, *request.identity, bind_failure)) {
                        return false;
                    }
                }
                if (request.identities) {
                    for (const auto &identity : *request.identities) {
                        if (!q.blob(n++, identity, bind_failure)) {
                            return false;
                        }
                    }
                }
                if (request.native_hash) {
                    if (!q.bind(n++, *request.native_hash, bind_failure)) {
                        return false;
                    }
                }
                if (native_number && !q.bind(n++, *native_number, bind_failure)) {
                    return false;
                }
                if (request.native_key && !q.bind(n++, *request.native_key, bind_failure)) {
                    return false;
                }
                if (request.files) {
                    for (auto id : *request.files) {
                        if (!q.bind(n++, id, bind_failure)) {
                            return false;
                        }
                    }
                }
                if (request.relative_paths) {
                    for (const auto &path : *request.relative_paths) {
                        if (!q.bind(n++, path, bind_failure)) {
                            return false;
                        }
                    }
                }
                for (const auto &path : request.excluded_relative_paths) {
                    if (!q.bind(n++, path, bind_failure)) {
                        return false;
                    }
                }
                for (const auto &type : request.type_ids) {
                    if (!q.bind(n++, type, bind_failure)) {
                        return false;
                    }
                }
                if (include_text) {
                    for (const auto &node : expression) {
                        if (node.kind != SearchNode::Kind::term) {
                            continue;
                        }
                        if (node.identity
                                ? !q.blob(n++, *node.identity, bind_failure)
                                : !q.bind(n++, node.native_hash ? *node.native_hash : like(node.text), bind_failure)) {
                            return false;
                        }
                        if (node.name_key && !q.bind(n++, *node.name_key, bind_failure)) {
                            return false;
                        }
                        for (const auto &type : node.type_ids) {
                            if (!q.bind(n++, type, bind_failure)) {
                                return false;
                            }
                        }
                    }
                }
                return true;
            };
            const auto key_join = request.identities
                ? " FROM assets a CROSS JOIN index_units u ON u.id=a.unit_id CROSS JOIN version_files f ON f.id=u.file_id "
                : " FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id ";
            const bool assembly_page = !request.assembly_name_language.empty();
            std::shared_ptr<const AssemblyOrder> order;
            std::optional<AssemblyScope> scope;
            if (assembly_page && state && expression.empty() && !request.file && !request.unit_key &&
                !request.ordinals && !request.files && !request.relative_paths &&
                request.excluded_relative_paths.empty() && !request.key_domain && !request.name_key &&
                !request.identity && !request.identities && !request.native_hash && !request.native_key &&
                !request.missing_roster && !request.directory) {
                scope.emplace(view,
                    request.version,
                    request.dictionary_source,
                    request.path_prefix,
                    request.assembly_name_language,
                    request.hide_empty_assemblies,
                    request.type_ids,
                    request.character_types);
                const std::lock_guard lock(state->search_mutex);
                if (const auto found = state->assembly_orders.find(*scope); found != state->assembly_orders.end()) {
                    order = found->second;
                }
            }
            const auto prepare_labels = [&] {
                QCODEX_MEASURE_SCOPE(Database::ResolveSearchNames);
                // 先按目录和类型缩小范围，再按页详情的同一规则批量反查二进制词库。
                // 仅在本连接本次查询使用，不将名称写回资产，也不枚举整个词库。
                Query roots, insert;
                if (!db.execute(
                        "CREATE TEMP TABLE IF NOT EXISTS search_labels(id INTEGER PRIMARY KEY,name TEXT NOT NULL);DELETE FROM temp.search_labels",
                        operation_failure) ||
                    !roots.prepare(db,
                        "SELECT a.id,a.key_domain,a.name_key" + std::string(key_join) + text_scope +
                            " AND a.key_domain IS NOT NULL AND a.name_key IS NOT NULL",
                        operation_failure) ||
                    !bind(roots, operation_failure, false) ||
                    !insert.prepare(db, "INSERT INTO temp.search_labels VALUES(?,?)", operation_failure)) {
                    return false;
                }
                std::vector<Asset> batch;
                for (;;) {
                    const auto step = roots.step(operation_failure);
                    if (step == sqlite::Step::failed) {
                        return false;
                    }
                    if (step == sqlite::Step::row) {
                        auto &root = batch.emplace_back();
                        root.id = roots.number(0);
                        root.key_domain = roots.text(1);
                        root.name_key = roots.number(2);
                        if (batch.size() < 256) {
                            continue;
                        }
                    }
                    if (!read_dictionary_names(db, batch, request.dictionary_source, operation_failure)) {
                        return false;
                    }
                    for (const auto &root : batch) {
                        if (root.dictionary_name &&
                            (!insert.bind(1, root.id, operation_failure) ||
                                !insert.bind(2, root.dictionary_name->name, operation_failure) ||
                                insert.step(operation_failure) != sqlite::Step::done ||
                                !insert.reset(operation_failure))) {
                            return false;
                        }
                    }
                    if (step == sqlite::Step::done) {
                        break;
                    }
                    batch.clear();
                }
                return true;
            };
            if (assembly_page && !order && !prepare_labels()) {
                return false;
            }
            std::vector<bool> key_restricted;
            for (const auto &node : expression) {
                key_restricted.push_back(node.kind == SearchNode::Kind::term ? bool(node.identity || node.native_hash)
                        : node.kind == SearchNode::Kind::negation            ? false
                        : node.kind == SearchNode::Kind::conjunction
                        ? key_restricted[node.left] || key_restricted[node.right]
                        : key_restricted[node.left] && key_restricted[node.right]);
            }
            // 小范围仍从来源/类型索引读取；宽范围包含搜索先扫描紧凑的覆盖索引，
            // 避免对每个资产随机探测词库和名称证据。短 ASCII 输入通常匹配密集，保留可提前停止的路径。
            // 这里只估算候选规模，不计算文本匹配总数。
            bool narrow_search = false;
            const bool allow_broad_search = request.count_only || std::ranges::all_of(expression, [](const auto &node) {
                return node.kind != SearchNode::Kind::term || node.text.size() >= 3;
            });
            if (!assembly_page && !expression.empty() && !key_restricted.back() &&
                (allow_broad_search || !request.type_ids.empty()) && !request.file && !request.files &&
                !request.identity && !request.identities && !request.native_hash && !request.native_key &&
                !request.key_domain && !request.name_key && !request.ordinals) {
                std::uint64_t scoped_assets;
                {
                    // 先结束估算语句。同一冻结连接再次查询时，后续需要重建 TEMP 候选表。
                    Query scope_count;
                    if (!scope_count.prepare(db,
                            "SELECT COALESCE(sum(a.assets),0) FROM unit_type_counts a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id" +
                                estimate_scope,
                            operation_failure) ||
                        !bind(scope_count, operation_failure, false) ||
                        scope_count.step(operation_failure) != sqlite::Step::row) {
                        return false;
                    }
                    scoped_assets = scope_count.number(0);
                }
                if (scoped_assets <= 4096) {
                    if (!prepare_labels()) {
                        return false;
                    }
                    narrow_search = true;
                    where = text_scope + text_predicate(false, true);
                } else if (allow_broad_search) {
                    QCODEX_MEASURE_SCOPE(Database::SearchCandidates);
                    // 宽范围先从共享文本索引定位候选，词库键在当前快照内解析。
                    // 资产 ID 在 TEMP 主键去重；人工选择和未解析歧义仍沿用词库规则。
                    std::size_t term = 0;
                    for (const auto &node : expression) {
                        if (node.kind != SearchNode::Kind::term) {
                            continue;
                        }
                        if (!special_predicates[term].empty()) {
                            ++term;
                            continue;
                        }
                        const auto table = "qcodex_search_" + std::to_string(term++);
                        const auto cache_key =
                            std::to_string(view) + ":" + std::to_string(request.dictionary_source) + ":" + node.text;
                        std::shared_ptr<const std::vector<Id>> cached;
                        if (state) {
                            const std::lock_guard lock(state->search_mutex);
                            if (const auto found = state->search_candidates.find(cache_key);
                                found != state->search_candidates.end()) {
                                cached = found->second;
                            }
                        }
                        if (!db.execute(("DROP TABLE IF EXISTS temp." + table).c_str(), operation_failure) ||
                            !db.execute(("CREATE TEMP TABLE " + table + "(id INTEGER PRIMARY KEY)").c_str(),
                                operation_failure)) {
                            return false;
                        }
                        if (cached) {
                            QCODEX_MEASURE_SCOPE(Database::CandidateCacheRestore);
                            broad_candidates |= expression.size() == 1 && cached->size() > 65536;
                            Query insert;
                            if (!insert.prepare(db, "INSERT INTO temp." + table + " VALUES(?1)", operation_failure)) {
                                return false;
                            }
                            for (const auto id : *cached) {
                                if (!insert.bind(1, id, operation_failure) ||
                                    insert.step(operation_failure) == sqlite::Step::failed ||
                                    !insert.reset(operation_failure)) {
                                    return false;
                                }
                            }
                        } else {
                            QCODEX_MEASURE_SCOPE(Database::CandidateScan);
                            if (!collect_search_candidates(
                                    db, request.dictionary_source, node.text, table, operation_failure)) {
                                return false;
                            }
                            Query size;
                            if (!size.prepare(db, "SELECT count(*) FROM temp." + table, operation_failure) ||
                                size.step(operation_failure) != sqlite::Step::row) {
                                return false;
                            }
                            broad_candidates |= expression.size() == 1 && size.number(0) > 65536;
                            // 最多保留四份各 8 MiB 的不可变候选；超大集合仍使用本连接临时表。
                            if (state && size.number(0) <= 1024 * 1024) {
                                auto ids = std::make_shared<std::vector<Id>>();
                                ids->reserve(size.number(0));
                                Query read;
                                if (!read.prepare(db, "SELECT id FROM temp." + table, operation_failure)) {
                                    return false;
                                }
                                for (;;) {
                                    const auto step = read.step(operation_failure);
                                    if (step == sqlite::Step::failed) {
                                        return false;
                                    }
                                    if (step == sqlite::Step::done) {
                                        break;
                                    }
                                    ids->push_back(read.number(0));
                                }
                                if (!state->memory->manage(ids, ids->capacity() * sizeof(Id), operation_failure)) {
                                    return false;
                                }
                                const std::lock_guard lock(state->search_mutex);
                                if (state->search_candidates.size() >= 4) {
                                    state->search_candidates.erase(state->search_candidates.begin());
                                }
                                state->search_candidates[cache_key] = std::move(ids);
                            }
                        }
                        candidate_tables[term - 1] = table;
                    }
                    where = text_scope + text_predicate(true, false);
                }
            }
            if (assembly_page && !order) {
                // 在指定来源内按完整角色键分组。命中任一别名就选中整组，分页和计数共用同一代表。
                std::string character = "0";
                if (!request.character_types.empty()) {
                    character = "a.type_id IN (";
                    for (std::size_t i = 0; i < request.character_types.size(); ++i) {
                        if (i) {
                            character += ",";
                        }
                        character += "?" + std::to_string(parameter + i);
                    }
                    character += ")";
                }
                const auto language = request.assembly_name_language == "zh-CN" ? "zh" : "en";
                const auto sql =
                    std::string(
                        "WITH candidates AS (SELECT a.id,a.type_id,f.relative_path,f.id AS file,a.ordinal,CASE WHEN ") +
                    character + " THEN coalesce(l.group_key,a.id) ELSE a.id END AS g,(1" + text_predicate(false, true) +
                    ") AS hit,min(coalesce(l." + language +
                    ",4),CASE WHEN a.id IN (SELECT id FROM temp.search_labels) THEN 2 ELSE 4 END) AS priority" +
                    key_join + " LEFT JOIN assembly_listing l ON l.root_asset_id=a.id " + text_scope +
                    "), ranked AS (SELECT *,first_value(id) OVER (PARTITION BY type_id,g ORDER BY priority,"
                    "relative_path COLLATE NOCASE,file,ordinal,id) AS representative,max(hit) OVER (PARTITION BY type_id,g) AS matched FROM candidates) "
                    "SELECT id,representative,type_id,CASE WHEN id<>representative THEN (SELECT lower(hex(substr(locator,1,32))) FROM assets WHERE assets.id=ranked.id) END "
                    "FROM ranked WHERE matched ORDER BY priority,relative_path COLLATE NOCASE,file,ordinal,id";
                Query groups;
                if (!groups.prepare(db, sql, operation_failure) || !bind(groups, operation_failure)) {
                    return false;
                }
                int index = parameter;
                for (const auto &type : request.character_types) {
                    if (!groups.bind(index++, type, operation_failure)) {
                        return false;
                    }
                }
                auto computed = std::make_shared<AssemblyOrder>();
                std::size_t bytes = sizeof(AssemblyOrder);
                for (;;) {
                    const auto row = groups.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    const auto id = groups.number(0);
                    const auto root = groups.number(1);
                    if (id == root) {
                        computed->roots.push_back(id);
                        ++computed->counts[groups.text(2)];
                    } else {
                        computed->members[root].push_back(groups.text(3));
                        bytes += 192;
                    }
                }
                order = computed;
                if (scope) {
                    bytes += computed->roots.capacity() * sizeof(Id) + computed->counts.size() * 128;
                    if (!state->memory->manage(computed, bytes, operation_failure)) {
                        return false;
                    }
                    const std::lock_guard lock(state->search_mutex);
                    if (state->assembly_orders.size() >= 4) {
                        state->assembly_orders.clear();
                    }
                    state->assembly_orders[*scope] = order;
                }
            }
            AssetPage result;
            const bool fine = !request.assembly_name_language.empty() || request.hide_empty_assemblies ||
                request.missing_roster || request.identity || request.identities || request.native_hash ||
                request.native_key || request.key_domain || request.name_key || request.ordinals || !expression.empty();
            const bool source_counts = !fine && !request.unit_key && request.type_ids.empty();
            result.matched_exact = request.summarize || request.count_by_type;
            if (order) {
                result.matched_exact = true;
                result.matched = order->roots.size();
                if (request.count_by_type) {
                    result.type_counts.assign(order->counts.begin(), order->counts.end());
                }
            } else if (request.count_by_type) {
                QCODEX_MEASURE_SCOPE(Database::ExactCount);
                Query counts;
                const auto sql = fine
                    ? "SELECT a.type_id,count(*)" + std::string(key_join)
                    : "SELECT a.type_id,sum(a.assets) FROM unit_type_counts a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id ";
                if (!counts.prepare(db, sql + where + " GROUP BY a.type_id", operation_failure) ||
                    !bind(counts, operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto step = counts.step(operation_failure);
                    if (step == sqlite::Step::failed) {
                        return false;
                    }
                    if (step == sqlite::Step::done) {
                        break;
                    }
                    const auto count = counts.number(1);
                    if (count > 0) {
                        result.type_counts.emplace_back(counts.text(0), count);
                        result.matched += count;
                    }
                }
            } else if (request.summarize) {
                QCODEX_MEASURE_SCOPE(Database::ExactCount);
                Query count;
                const auto from = fine ? std::string(key_join)
                    : source_counts
                    ? " FROM source_summaries a JOIN version_files f ON f.id=a.file_id "
                    : " FROM unit_type_counts a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id ";
                if (!count.prepare(db,
                        (fine ? "SELECT count(*)" : "SELECT COALESCE(sum(a.assets),0)") + from + where,
                        operation_failure) ||
                    !bind(count, operation_failure) || count.step(operation_failure) == sqlite::Step::failed) {
                    return false;
                }
                result.matched = count.number(0);
            }
            if (result.matched_exact && (!result.matched || request.count_only)) {
                operation_output = std::move(result);
                return true;
            }
            const bool sparse =
                result.matched_exact ? result.matched <= 4096 : request.known_matches && *request.known_matches <= 4096;
            const bool indexed = fine || (!request.type_ids.empty() && sparse);
            const std::string direction = request.reverse ? " DESC" : " ASC";
            std::vector<Id> selected;
            const auto wanted = std::uint64_t(request.limit) + 1;
            // 补集或密集单词按来源顺序提前停止；不为首屏排序整个匹配集合。
            std::vector<bool> unmentioned;
            for (const auto &node : expression) {
                unmentioned.push_back(node.kind == SearchNode::Kind::term ? false
                        : node.kind == SearchNode::Kind::negation         ? !unmentioned[node.left]
                        : node.kind == SearchNode::Kind::conjunction
                        ? unmentioned[node.left] && unmentioned[node.right]
                        : unmentioned[node.left] || unmentioned[node.right]);
            }
            const bool streaming = !narrow_search && request.assembly_name_language.empty() && !expression.empty() &&
                (unmentioned.back() || broad_candidates ||
                    (expression.size() == 1 && expression.front().text.size() < 3));
            if (order) {
                const auto begin = std::min<std::uint64_t>(request.offset, order->roots.size());
                const auto end = std::min<std::uint64_t>(begin + wanted, order->roots.size());
                selected.assign(order->roots.begin() + begin, order->roots.begin() + end);
            } else if (streaming) {
                QCODEX_MEASURE_SCOPE(Database::StreamingPage);
                Query files;
                std::string file_seek;
                if (request.position) {
                    file_seek = " AND (relative_path COLLATE NOCASE,id) " + std::string(request.reverse ? "<=" : ">=") +
                        " ((SELECT relative_path FROM version_files WHERE id=?2),?2)";
                }
                if (!files.prepare(db,
                        "SELECT id FROM version_files WHERE version_id=?1" + file_seek +
                            " ORDER BY relative_path COLLATE NOCASE" + direction + ",id" + direction,
                        operation_failure) ||
                    !files.bind(1, request.version, operation_failure) ||
                    (request.position && !files.bind(2, request.position->file, operation_failure))) {
                    return false;
                }
                auto offset = request.position ? 0 : request.offset;
                while (selected.size() < wanted) {
                    const auto step = files.step(operation_failure);
                    if (step == sqlite::Step::failed) {
                        return false;
                    }
                    if (step == sqlite::Step::done) {
                        break;
                    }
                    const auto file = files.number(0);
                    const auto scoped = where + " AND f.id=?" + std::to_string(parameter);
                    if (offset) {
                        Query count;
                        if (!count.prepare(db, "SELECT count(*)" + std::string(key_join) + scoped, operation_failure) ||
                            !bind(count, operation_failure) || !count.bind(parameter, file, operation_failure) ||
                            count.step(operation_failure) != sqlite::Step::row) {
                            return false;
                        }
                        if (offset >= count.number(0)) {
                            offset -= count.number(0);
                            continue;
                        }
                    }
                    const bool seek = request.position && file == request.position->file;
                    const auto seek_sql = seek ? " AND a.ordinal " + std::string(request.reverse ? "<" : ">") + " ?" +
                            std::to_string(parameter + 3)
                                               : std::string{};
                    Query ids;
                    if (!ids.prepare(db,
                            "SELECT a.id" + std::string(key_join) + scoped + seek_sql + " ORDER BY a.ordinal" +
                                direction + " LIMIT ?" + std::to_string(parameter + 1) + " OFFSET ?" +
                                std::to_string(parameter + 2),
                            operation_failure) ||
                        !bind(ids, operation_failure) || !ids.bind(parameter, file, operation_failure) ||
                        !ids.bind(parameter + 1, wanted - selected.size(), operation_failure) ||
                        !ids.bind(parameter + 2, offset, operation_failure) ||
                        (seek && !ids.bind(parameter + 3, request.position->ordinal, operation_failure))) {
                        return false;
                    }
                    for (;;) {
                        const auto row = ids.step(operation_failure);
                        if (row == sqlite::Step::failed) {
                            return false;
                        }
                        if (row == sqlite::Step::done) {
                            break;
                        }
                        selected.push_back(ids.number(0));
                    }
                    offset = 0;
                }
            } else if (!request.reference_keys.empty()) {
                QCODEX_MEASURE_SCOPE(Database::ReferenceWindow);
                // 以小键表驱动索引查找，名称与原生键逐对相交，不能把两列分别展开成 IN。
                std::string sql = "WITH wanted_keys(slot,k,n) AS (VALUES ";
                for (std::size_t i = 0; i < request.reference_keys.size(); ++i) {
                    if (i) {
                        sql += ',';
                    }
                    const auto key = param();
                    sql += "(" + std::to_string(i) + "," + key + "," + param() + ")";
                }
                sql += ") SELECT a.id FROM wanted_keys w CROSS JOIN assets a "
                       "CROSS JOIN index_units u ON u.id=a.unit_id CROSS JOIN version_files f ON f.id=u.file_id " +
                    where +
                    " AND a.name_key=w.k AND a.native_key COLLATE NOCASE=w.n "
                    "ORDER BY w.slot,f.relative_path COLLATE NOCASE,f.id,a.ordinal LIMIT ?" +
                    std::to_string(parameter);
                Query ids;
                if (!ids.prepare(db, sql, operation_failure) || !bind(ids, operation_failure)) {
                    return false;
                }
                int slot = parameter - static_cast<int>(2 * request.reference_keys.size());
                for (const auto &[key, native] : request.reference_keys) {
                    if (!ids.bind(slot++, key, operation_failure) || !ids.bind(slot++, native, operation_failure)) {
                        return false;
                    }
                }
                if (!ids.bind(parameter, wanted, operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto row = ids.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    selected.push_back(ids.number(0));
                }
            } else if (indexed) {
                QCODEX_MEASURE_SCOPE(Database::IndexedPage);
                std::string seek;
                auto limit_parameter = parameter;
                if (request.position) {
                    const auto file = "?" + std::to_string(parameter);
                    const auto ordinal = "?" + std::to_string(parameter + 1);
                    seek = " AND (f.relative_path COLLATE NOCASE,f.id,a.ordinal) " +
                        std::string(request.reverse ? "<" : ">") +
                        " ((SELECT relative_path FROM version_files WHERE id=" + file + ")," + file + "," + ordinal +
                        ")";
                    limit_parameter += 2;
                }
                Query ids;
                const auto cache_misses = [&] {
                    int current = 0, high = 0;
                    if (measurement::detail::recording.load(std::memory_order_relaxed)) {
                        sqlite3_db_status(db.handle(), SQLITE_DBSTATUS_CACHE_MISS, &current, &high, 0);
                    }
                    return static_cast<unsigned>(current);
                };
                const auto before = cache_misses();
                {
                    QCODEX_MEASURE_SCOPE(Database::PagePrepareBind);
                    if (!ids.prepare(db,
                            "SELECT a.id" + std::string(key_join) + where + seek + " ORDER BY " +
                                "f.relative_path COLLATE NOCASE" + direction + ",f.id" + direction + ",a.ordinal" +
                                direction + " LIMIT ?" + std::to_string(limit_parameter) +
                                (request.position ? "" : " OFFSET ?" + std::to_string(limit_parameter + 1)),
                            operation_failure) ||
                        !bind(ids, operation_failure) ||
                        (request.position &&
                            (!ids.bind(parameter, request.position->file, operation_failure) ||
                                !ids.bind(parameter + 1, request.position->ordinal, operation_failure))) ||
                        !ids.bind(limit_parameter, wanted, operation_failure) ||
                        (!request.position && !ids.bind(limit_parameter + 1, request.offset, operation_failure))) {
                        return false;
                    }
                }
                {
                    QCODEX_MEASURE_SCOPE(Database::PageStep);
                    for (;;) {
                        const auto row = ids.step(operation_failure);
                        if (row == sqlite::Step::failed) {
                            return false;
                        }
                        if (row == sqlite::Step::done) {
                            break;
                        }
                        selected.push_back(ids.number(0));
                    }
                }
                QCODEX_MEASURE_QUEUE(Database::PageMisses, cache_misses() - before);
                QCODEX_MEASURE_QUEUE(
                    Database::PageReprepare, sqlite3_stmt_status(ids.handle(), SQLITE_STMTSTATUS_REPREPARE, 0));
                QCODEX_MEASURE_QUEUE(Database::PageSort, sqlite3_stmt_status(ids.handle(), SQLITE_STMTSTATUS_SORT, 0));
            } else {
                QCODEX_MEASURE_SCOPE(Database::SourceOrderedPage);
                // 先按来源和单元的有序索引推进，最多物化本页候选；详情不参与全源排序。
                const auto source_parameter = parameter;
                const auto ordinal_parameter = parameter + 1;
                const auto limit_parameter = parameter + 2;
                const auto source = "?" + std::to_string(source_parameter);
                const auto limit = "?" + std::to_string(limit_parameter);
                const auto units =
                    " FROM index_units u JOIN unit_type_counts a ON a.unit_id=u.id" + where + " AND u.file_id=f.id";
                std::string file_seek;
                if (request.position) {
                    file_seek = " AND (f.relative_path COLLATE NOCASE,f.id) " +
                        std::string(request.reverse ? "<=" : ">=") +
                        " ((SELECT relative_path FROM version_files WHERE id=" + source + ")," + source + ")";
                }
                Query files;
                const auto file_query = source_counts
                    ? "SELECT f.id,a.assets FROM source_summaries a JOIN version_files f ON f.id=a.file_id" + where +
                        " AND a.assets>0" + file_seek
                    : "SELECT f.id,(SELECT COALESCE(sum(a.assets),0)" + units +
                        ") FROM version_files f WHERE f.version_id=?2 AND EXISTS(SELECT 1" + units + ")" + file_seek;
                if (!files.prepare(db,
                        file_query + " ORDER BY f.relative_path COLLATE NOCASE" + direction + ",f.id" + direction,
                        operation_failure) ||
                    !bind(files, operation_failure) ||
                    (request.position && !files.bind(source_parameter, request.position->file, operation_failure))) {
                    return false;
                }
                auto offset = request.position ? 0 : request.offset;
                while (selected.size() < wanted) {
                    const auto row = files.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    const auto file = files.number(0);
                    if (offset >= files.number(1)) {
                        offset -= files.number(1);
                        continue;
                    }
                    const bool anchored = request.position && request.position->file == file;
                    const auto boundary = anchored ? " AND a.ordinal" + std::string(request.reverse ? "<" : ">") + "?" +
                            std::to_string(ordinal_parameter)
                                                   : std::string{};
                    const auto order = " ORDER BY a.ordinal" + direction;
                    const auto from = std::string(key_join) + where + " AND f.id=" + source;
                    const auto candidates = offset
                        ? "SELECT a.id" + from + order + " LIMIT " + limit + " OFFSET ?" +
                            std::to_string(limit_parameter + 1)
                        : "SELECT a.id,a.ordinal FROM index_units u JOIN version_files f ON f.id=u.file_id CROSS JOIN assets a NOT INDEXED" +
                            where + " AND f.id=" + source +
                            " AND a.id IN (SELECT a.id FROM assets a WHERE a.unit_id=u.id" + type_predicate + boundary +
                            order + " LIMIT " + limit + ")" + order + " LIMIT " + limit;
                    Query ids;
                    if (!ids.prepare(db, candidates, operation_failure) || !bind(ids, operation_failure) ||
                        !ids.bind(source_parameter, file, operation_failure) ||
                        !ids.bind(ordinal_parameter, anchored ? request.position->ordinal : 0, operation_failure) ||
                        !ids.bind(limit_parameter, wanted - selected.size(), operation_failure) ||
                        (offset && !ids.bind(limit_parameter + 1, offset, operation_failure))) {
                        return false;
                    }
                    for (;;) {
                        const auto step = ids.step(operation_failure);
                        if (step == sqlite::Step::failed) {
                            return false;
                        }
                        if (step == sqlite::Step::done) {
                            break;
                        }
                        selected.push_back(ids.number(0));
                    }
                    offset = 0;
                }
            }
            result.has_more = selected.size() > request.limit;
            if (result.has_more) {
                selected.pop_back();
            }
            if (!result.matched_exact) {
                result.matched = request.offset + selected.size() + (result.has_more ? 1 : 0);
                if (!request.reverse && !result.has_more && (!selected.empty() || !request.offset)) {
                    result.matched_exact = true;
                }
            }
            if (request.reverse) {
                std::ranges::reverse(selected);
            }
            if (!selected.empty()) {
                QCODEX_MEASURE_SCOPE(Database::ReadAssetDetails);
                std::string sql = "SELECT " + columns + join + "WHERE a.id IN (";
                std::unordered_map<Id, std::size_t> positions;
                for (std::size_t n = 0; n < selected.size(); ++n) {
                    sql += n ? ",?" : "?";
                    positions.emplace(selected[n], n);
                }
                sql += ')';
                Query details;
                if (!details.prepare(db, sql, operation_failure)) {
                    return false;
                }
                for (std::size_t n = 0; n < selected.size(); ++n) {
                    if (!details.bind(static_cast<int>(n + 1), selected[n], operation_failure)) {
                        return false;
                    }
                }
                result.assets.resize(selected.size());
                std::size_t loaded = 0;
                for (;;) {
                    const auto row = details.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    auto value = read_asset(details);
                    result.assets[positions.at(value.id)] = std::move(value);
                    ++loaded;
                }
                if (loaded != selected.size()) {
                    operation_failure = {"source_changed", "Selected page changed before its details were read"};
                    return false;
                }
                if (order) {
                    for (auto &asset : result.assets) {
                        if (const auto found = order->members.find(asset.id); found != order->members.end()) {
                            asset.assembly_sources = found->second;
                        }
                    }
                }
                if (request.include_details &&
                    !read_names(db, result.assets, request.dictionary_source, operation_failure)) {
                    return false;
                }
            }
            operation_output = std::move(result);
            return true;
        }
        bool asset(Connection &db,
            std::span<const std::uint8_t> identity,
            Id dictionary,
            Asset &operation_output,
            diagnostics::Failure &operation_failure) {
            if (identity.size() != 32) {
                operation_failure = diagnostics::Failure{"invalid_asset_id", "Asset identity must contain 32 bytes"};
                return false;
            }
            Query q;
            if (!q.prepare(db,
                    "SELECT " + std::string(columns) + join + "WHERE substr(a.locator,1,32)=?1",
                    operation_failure)) {
                return false;
            }
            if (!q.blob(1, identity, operation_failure)) {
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
                operation_failure = diagnostics::Failure{"asset_not_found", "Asset occurrence is absent or changed"};
                return false;
            }
            Asset result = read_asset(q);
            if (!read_names(db, std::span(&result, 1), dictionary, operation_failure)) {
                return false;
            }
            diagnostics::Failure duplicate_failure;
            const auto duplicate_state = q.step(duplicate_failure);
            if (duplicate_state == sqlite::Step::failed) {
                operation_failure = duplicate_failure;
                return false;
            }
            const bool duplicate = duplicate_state == sqlite::Step::row;
            if (duplicate) {
                operation_failure = diagnostics::Failure{"ambiguous_asset", "Asset locator identity is not unique"};
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        bool asset_by_id(
            Connection &db, Id id, Id dictionary, Asset &operation_output, diagnostics::Failure &operation_failure) {
            Query q;
            if (!q.prepare(db, "SELECT " + std::string(columns) + join + "WHERE a.id=?1", operation_failure)) {
                return false;
            }
            if (!q.bind(1, id, operation_failure)) {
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
                operation_failure = diagnostics::Failure{"asset_not_found", "Related asset was removed"};
                return false;
            }
            Asset result = read_asset(q);
            if (!read_names(db, std::span(&result, 1), dictionary, operation_failure)) {
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace storage
    std::vector<std::uint8_t> AssetRepository::native_artifact(
        NativeKind kind, std::string_view slot, std::stop_token stop) const {
        storage::Lease lease;
        diagnostics::Failure failure;
        storage::Query q;
        if (!lease.acquire(state, failure, stop) ||
            !q.prepare(*lease.db,
                "SELECT payload FROM native_artifacts WHERE kind=? AND slot=? AND length(payload)<=4194304",
                failure) ||
            !q.bind(1, static_cast<int>(kind), failure) || !q.bind(2, slot, failure) ||
            q.step(failure) != sqlite::Step::row) {
            return {};
        }
        return q.bytes(0);
    }
    bool AssetRepository::store_native_artifacts(
        NativeKind kind, std::span<const std::pair<std::string, std::string>> records, std::stop_token stop) const {
        storage::Write write;
        diagnostics::Failure failure;
        storage::Query q;
        if (!write.begin(state, failure, stop) ||
            !q.prepare(write.db(),
                "INSERT INTO native_artifacts(kind,slot,payload) VALUES(?,?,?) ON CONFLICT(kind,slot) DO UPDATE SET payload=excluded.payload",
                failure)) {
            return false;
        }
        for (const auto &[slot, payload] : records) {
            if (stop.stop_requested() || !q.bind(1, static_cast<int>(kind), failure) || !q.bind(2, slot, failure) ||
                !q.blob(
                    3, std::span(reinterpret_cast<const std::uint8_t *>(payload.data()), payload.size()), failure) ||
                q.step(failure) != sqlite::Step::done || !q.reset(failure)) {
                return false;
            }
        }
        return write.commit(failure);
    }
    bool AssetRepository::query(const AssetQuery &query,
        AssetPage &operation_output,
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
        AssetPage database_value;
        if (!storage::assets(*lease.db, query, database_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(database_value);
        return true;
    }
    bool AssetRepository::asset(std::span<const std::uint8_t> identity,
        Asset &operation_output,
        diagnostics::Failure &operation_failure,
        Id dictionary,
        std::stop_token stop) const {
        storage::Lease lease;
        if (!lease.acquire(state, operation_failure, stop)) {
            return false;
        }
        storage::Transaction tx;
        if (!tx.begin(*lease.db, false, operation_failure)) {
            return false;
        }
        Asset database_value;
        if (!storage::asset(*lease.db, identity, dictionary, database_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(database_value);
        return true;
    }
    namespace {
        /** @brief 仅处理无替换、无派生字段的文件名称。同一写事务内整批核验后插入，沿用原有搜索触发器。 */
        bool insert_file_names(storage::Connection &db,
            std::span<const NameUpdate> updates,
            std::vector<Id> &changed,
            std::set<Id> &files,
            const NameWriteObserver &observe,
            diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Database::InsertFileNames);
            constexpr std::size_t limit = 256;
            storage::Query verify, insert;
            std::size_t prepared = 0;
            for (std::size_t offset = 0; offset < updates.size(); offset += limit) {
                const auto batch = updates.subspan(offset, std::min(limit, updates.size() - offset));
                if (observe) {
                    observe(NameWriteStep::update, offset, updates.size());
                }
                if (prepared != batch.size()) {
                    std::string check = "WITH expected(asset,locator) AS (VALUES ";
                    std::string sql =
                        "INSERT OR IGNORE INTO asset_names(asset_id,language,name,origin,import_key) VALUES ";
                    for (std::size_t i = 0; i < batch.size(); ++i) {
                        if (i) {
                            check += ",";
                            sql += ",";
                        }
                        check += "(?,?)";
                        sql += "(?,'',?,?,'')";
                    }
                    check +=
                        ") SELECT a.id,u.file_id FROM expected e CROSS JOIN assets a ON a.id=e.asset AND a.locator=e.locator CROSS JOIN index_units u ON u.id=a.unit_id";
                    sql += " RETURNING asset_id";
                    if (!verify.prepare(db, check, failure) || !insert.prepare(db, sql, failure)) {
                        return false;
                    }
                    prepared = batch.size();
                }
                int at = 1;
                int slot = 1;
                for (const auto &update : batch) {
                    const auto &name = update.names.front();
                    if (!verify.bind(at++, update.asset, failure) ||
                        !verify.blob_view(at++, update.expected_locator, failure) ||
                        !insert.bind(slot++, update.asset, failure) || !insert.view(slot++, name.name, failure) ||
                        !insert.view(slot++, name.origin, failure)) {
                        return false;
                    }
                }
                std::unordered_map<Id, Id> sources;
                std::size_t matches = 0;
                for (;;) {
                    const auto row = verify.step(failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    ++matches;
                    sources.emplace(verify.number(0), verify.number(1));
                }
                if (matches != batch.size()) {
                    failure = {"source_changed", "Asset changed while preparing names"};
                    return false;
                }
                for (;;) {
                    const auto row = insert.step(failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    const auto id = insert.number(0);
                    changed.push_back(id);
                    files.insert(sources.at(id));
                }
                if (!verify.reset(failure) || !insert.reset(failure)) {
                    return false;
                }
            }
            return true;
        }
    }
    bool AssetRepository::publish_names(std::span<const NameUpdate> updates,
        bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::span<const File> expected_files,
        Id version,
        std::span<const NameReadiness> readiness,
        std::vector<Id> *changed_assets,
        const DefinitionInputs *expected_inputs,
        const NameWriteObserver &observe) const {
        QCODEX_MEASURE_SCOPE(Database::PublishNames);
        if (observe) {
            observe(NameWriteStep::waiting, 0, 0);
        }
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        if (expected_inputs) {
            QCODEX_MEASURE_SCOPE(Database::VerifyNameView);
            storage::Query revision;
            if (!revision.prepare(write.db(), "SELECT catalog_revision FROM versions WHERE id=?", operation_failure) ||
                !revision.bind(1, expected_inputs->version, operation_failure)) {
                return false;
            }
            auto row = revision.step(operation_failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row != sqlite::Step::row || revision.number(0) != expected_inputs->catalog_revision) {
                operation_failure = {"source_changed", "Display name directory changed before publication"};
                return false;
            }
            if (expected_inputs->dictionary) {
                if (!revision.prepare(
                        write.db(), "SELECT generation FROM dictionary_sources WHERE id=?", operation_failure) ||
                    !revision.bind(1, expected_inputs->dictionary, operation_failure)) {
                    return false;
                }
                row = revision.step(operation_failure);
                if (row == sqlite::Step::failed) {
                    return false;
                }
                if (row != sqlite::Step::row || revision.number(0) != expected_inputs->dictionary_generation) {
                    operation_failure = {"name_source_changed", "Display name dictionary changed before publication"};
                    return false;
                }
            } else {
                if (!revision.prepare(write.db(), "SELECT 1 FROM dictionary_sources LIMIT 1", operation_failure)) {
                    return false;
                }
                row = revision.step(operation_failure);
                if (row == sqlite::Step::failed) {
                    return false;
                }
                if (row == sqlite::Step::row) {
                    operation_failure = {"name_source_changed", "A display name dictionary was registered"};
                    return false;
                }
            }
        }
        std::size_t verified = 0;
        for (const auto &file : expected_files) {
            if (observe && verified % 64 == 0) {
                observe(NameWriteStep::verify, verified, expected_files.size());
            }
            ++verified;
            if (!storage::check_file(write.db(), file, operation_failure)) {
                return false;
            }
        }
        if (version) {
            storage::Query members;
            if (!members.prepare(
                    write.db(), "SELECT count(*) FROM version_files WHERE version_id=?", operation_failure) ||
                !members.bind(1, version, operation_failure) || members.step(operation_failure) != sqlite::Step::row) {
                return false;
            }
            if (members.number(0) != expected_files.size()) {
                operation_failure = {"source_changed", "Resource membership changed during name preparation"};
                return false;
            }
        }
        storage::Query current, existing_names, clear_names, name_insert, existing_inputs, clear_inputs, input, ready,
            source, file_ready, existing_details, clear_details, detail_insert;
        if (!existing_details.prepare(write.db(),
                "SELECT language,text,lookup_key,source_path,source_revision,ordinal,error_code,error_message FROM display_name_details WHERE asset_id=? ORDER BY position",
                operation_failure)) {
            return false;
        }
        if (!clear_details.prepare(
                write.db(), "DELETE FROM display_name_details WHERE asset_id=?", operation_failure) ||
            !detail_insert.prepare(
                write.db(), "INSERT INTO display_name_details VALUES(?,?,?,?,?,?,?,?,?,?)", operation_failure)) {
            return false;
        }
        if (!current.prepare(write.db(),
                "SELECT a.locator,u.file_id FROM assets a JOIN index_units u ON u.id=a.unit_id WHERE a.id=?",
                operation_failure) ||
            !existing_names.prepare(write.db(),
                "SELECT language,name,origin,import_key FROM asset_names WHERE asset_id=?",
                operation_failure) ||
            !clear_names.prepare(
                write.db(), "DELETE FROM asset_names WHERE asset_id=? AND language=?", operation_failure) ||
            !storage::prepare_names(write.db(), name_insert, operation_failure) ||
            !existing_inputs.prepare(write.db(),
                "SELECT version_id,relative_path FROM name_dependencies WHERE asset_id=?",
                operation_failure) ||
            !clear_inputs.prepare(write.db(), "DELETE FROM name_dependencies WHERE asset_id=?", operation_failure) ||
            !input.prepare(write.db(), "INSERT OR IGNORE INTO name_dependencies VALUES(?,?,?)", operation_failure) ||
            !ready.prepare(write.db(),
                "INSERT INTO asset_name_indices VALUES(?,?) ON CONFLICT(asset_id) DO UPDATE SET reader_revision=excluded.reader_revision WHERE reader_revision<>excluded.reader_revision",
                operation_failure) ||
            !source.prepare(
                write.db(), "SELECT revision FROM index_units WHERE file_id=? AND source_key=''", operation_failure) ||
            !file_ready.prepare(write.db(),
                "INSERT INTO file_name_indices VALUES(?,?,?) ON CONFLICT(file_id) DO UPDATE SET reader_revision=excluded.reader_revision,revision=excluded.revision WHERE reader_revision<>excluded.reader_revision OR revision<>excluded.revision",
                operation_failure)) {
            return false;
        }
        bool changed = false;
        std::vector<Id> changed_ids;
        std::set<Id> changed_files;
        storage::Query existing_lookups, clear_lookups, lookup;
        if (!existing_lookups.prepare(write.db(),
                "SELECT type_id,key_domain,name_key FROM name_lookup_inputs WHERE asset_id=?",
                operation_failure) ||
            !clear_lookups.prepare(write.db(), "DELETE FROM name_lookup_inputs WHERE asset_id=?", operation_failure) ||
            !lookup.prepare(write.db(), "INSERT INTO name_lookup_inputs VALUES(?,?,?,?)", operation_failure)) {
            return false;
        }
        std::map<const std::vector<NameInput> *, std::set<std::pair<Id, std::string>>> shared_dependencies;
        const bool file_only =
            !readiness.empty() && !expected_inputs && std::ranges::all_of(updates, [](const NameUpdate &update) {
            return update.names.size() == 1 && update.names.front().language.empty() &&
                update.names.front().import_key.empty() && update.replace_languages.empty() &&
                !update.reader_revision && !update.display_details && update.inputs.empty() && !update.shared_inputs;
        });
        if (file_only) {
            if (!insert_file_names(write.db(), updates, changed_ids, changed_files, observe, operation_failure)) {
                return false;
            }
            changed = !changed_ids.empty();
            updates = {};
        }
        std::size_t written = 0;
        for (const auto &update : updates) {
            if (observe && written % 128 == 0) {
                observe(NameWriteStep::update, written, updates.size());
            }
            ++written;
            QCODEX_MEASURE_SCOPE(Database::UpdateAssetNames);
            if (!current.bind(1, update.asset, operation_failure)) {
                return false;
            }
            const auto current_row = current.step(operation_failure);
            if (current_row == sqlite::Step::failed) {
                return false;
            }
            if (current_row != sqlite::Step::row || current.bytes(0) != update.expected_locator) {
                operation_failure = {"source_changed", "Asset changed while preparing names"};
                return false;
            }
            const auto file = current.number(1);
            if (!current.reset(operation_failure)) {
                return false;
            }
            const auto before = sqlite3_total_changes64(write.db().handle());
            std::set<std::string> unchanged_languages;
            if (!update.replace_languages.empty()) {
                using Name = std::tuple<std::string, std::string, std::string>;
                std::map<std::string, std::set<Name>> previous, wanted;
                for (const auto &name : update.names) {
                    wanted[name.language].emplace(name.name, name.origin, name.import_key);
                }
                if (!existing_names.bind(1, update.asset, operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto row = existing_names.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    previous[existing_names.text(0)].emplace(
                        existing_names.text(1), existing_names.text(2), existing_names.text(3));
                }
                if (!existing_names.reset(operation_failure)) {
                    return false;
                }
                for (const auto &language : update.replace_languages) {
                    if (previous[language] == wanted[language]) {
                        unchanged_languages.insert(language);
                    } else {
                        if (!clear_names.bind(1, update.asset, operation_failure) ||
                            !clear_names.bind(2, language, operation_failure) ||
                            clear_names.step(operation_failure) == sqlite::Step::failed ||
                            !clear_names.reset(operation_failure)) {
                            return false;
                        }
                    }
                }
            }
            for (const auto &name : update.names) {
                if (!unchanged_languages.contains(name.language) &&
                    !storage::insert_names(name_insert, update.asset, std::span(&name, 1), operation_failure)) {
                    return false;
                }
            }
            if (update.display_details) {
                std::vector<DisplayNameDetail> previous;
                if (!existing_details.bind(1, update.asset, operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto row = existing_details.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    previous.push_back({existing_details.text(0),
                        existing_details.text(1),
                        existing_details.text(2),
                        existing_details.text(3),
                        existing_details.text(4),
                        static_cast<std::uint64_t>(existing_details.number(5)),
                        existing_details.text(6),
                        existing_details.text(7)});
                }
                if (!existing_details.reset(operation_failure)) {
                    return false;
                }
                if (previous != *update.display_details) {
                    if (!clear_details.bind(1, update.asset, operation_failure) ||
                        clear_details.step(operation_failure) == sqlite::Step::failed ||
                        !clear_details.reset(operation_failure)) {
                        return false;
                    }
                    for (std::size_t position = 0; position < update.display_details->size(); ++position) {
                        const auto &detail = (*update.display_details)[position];
                        if (!detail_insert.bind(1, update.asset, operation_failure) ||
                            !detail_insert.bind(2, position, operation_failure) ||
                            !detail_insert.bind(3, detail.language, operation_failure) ||
                            !detail_insert.bind(4, detail.text, operation_failure) ||
                            !detail_insert.bind(5, detail.key, operation_failure) ||
                            !detail_insert.bind(6, detail.source_path, operation_failure) ||
                            !detail_insert.bind(7, detail.source_revision, operation_failure) ||
                            !detail_insert.bind(8, detail.ordinal, operation_failure) ||
                            !detail_insert.bind(9, detail.error_code, operation_failure) ||
                            !detail_insert.bind(10, detail.error_message, operation_failure) ||
                            detail_insert.step(operation_failure) == sqlite::Step::failed ||
                            !detail_insert.reset(operation_failure)) {
                            return false;
                        }
                    }
                }
            }
            if (update.reader_revision) {
                std::set<std::pair<Id, std::string>> previous, wanted;
                for (const auto &dependency : update.inputs) {
                    wanted.emplace(dependency.version, dependency.relative_path);
                }
                const auto *expected = &wanted;
                if (update.shared_inputs) {
                    auto [shared, inserted] = shared_dependencies.try_emplace(update.shared_inputs.get());
                    if (inserted) {
                        for (const auto &dependency : *update.shared_inputs) {
                            shared->second.emplace(dependency.version, dependency.relative_path);
                        }
                    }
                    if (wanted.empty()) {
                        expected = &shared->second;
                    } else {
                        wanted.insert(shared->second.begin(), shared->second.end());
                    }
                }
                if (!existing_inputs.bind(1, update.asset, operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto row = existing_inputs.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    previous.emplace(existing_inputs.number(0), existing_inputs.text(1));
                }
                if (!existing_inputs.reset(operation_failure)) {
                    return false;
                }
                if (previous != *expected) {
                    if (!clear_inputs.bind(1, update.asset, operation_failure) ||
                        clear_inputs.step(operation_failure) == sqlite::Step::failed ||
                        !clear_inputs.reset(operation_failure)) {
                        return false;
                    }
                    for (const auto &[dependency_version, path] : *expected) {
                        if (!input.bind(1, update.asset, operation_failure) ||
                            !input.bind(2, dependency_version, operation_failure) ||
                            !input.bind(3, path, operation_failure) ||
                            input.step(operation_failure) == sqlite::Step::failed || !input.reset(operation_failure)) {
                            return false;
                        }
                    }
                }
                if (!ready.bind(1, update.asset, operation_failure) ||
                    !ready.bind(2, *update.reader_revision, operation_failure) ||
                    ready.step(operation_failure) == sqlite::Step::failed || !ready.reset(operation_failure)) {
                    return false;
                }
                using Lookup = std::tuple<std::string, std::string, std::uint64_t>;
                std::set<Lookup> old_keys, new_keys;
                for (const auto &key : update.lookups) {
                    new_keys.emplace(key.type, key.domain, key.key);
                }
                if (!existing_lookups.bind(1, update.asset, operation_failure)) {
                    return false;
                }
                for (;;) {
                    const auto row = existing_lookups.step(operation_failure);
                    if (row == sqlite::Step::failed) {
                        return false;
                    }
                    if (row == sqlite::Step::done) {
                        break;
                    }
                    old_keys.emplace(existing_lookups.text(0),
                        existing_lookups.text(1),
                        static_cast<std::uint64_t>(existing_lookups.number(2)));
                }
                if (!existing_lookups.reset(operation_failure)) {
                    return false;
                }
                if (old_keys != new_keys) {
                    if (!clear_lookups.bind(1, update.asset, operation_failure) ||
                        clear_lookups.step(operation_failure) == sqlite::Step::failed ||
                        !clear_lookups.reset(operation_failure)) {
                        return false;
                    }
                    for (const auto &[type, domain, key] : new_keys) {
                        if (!lookup.bind(1, update.asset, operation_failure) ||
                            !lookup.bind(2, type, operation_failure) || !lookup.bind(3, domain, operation_failure) ||
                            !lookup.bind(4, key, operation_failure) ||
                            lookup.step(operation_failure) == sqlite::Step::failed ||
                            !lookup.reset(operation_failure)) {
                            return false;
                        }
                    }
                }
            }
            if (before != sqlite3_total_changes64(write.db().handle())) {
                changed = true;
                changed_ids.push_back(update.asset);
                changed_files.insert(file);
            }
        }
        std::size_t marked = 0;
        for (const auto &completed : readiness) {
            if (observe && marked % 64 == 0) {
                observe(NameWriteStep::readiness, marked, readiness.size());
            }
            ++marked;
            if (!source.bind(1, completed.file, operation_failure)) {
                return false;
            }
            const auto row = source.step(operation_failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row != sqlite::Step::row || source.text(0) != completed.revision) {
                operation_failure = {"source_changed", "Name input was replaced before publication"};
                return false;
            }
            if (!source.reset(operation_failure)) {
                return false;
            }
            const auto before = sqlite3_total_changes64(write.db().handle());
            if (!file_ready.bind(1, completed.file, operation_failure) ||
                !file_ready.bind(2, completed.reader_revision, operation_failure) ||
                !file_ready.bind(3, completed.revision, operation_failure) ||
                file_ready.step(operation_failure) == sqlite::Step::failed || !file_ready.reset(operation_failure)) {
                return false;
            }
            if (before != sqlite3_total_changes64(write.db().handle())) {
                changed = true;
                changed_files.insert(completed.file);
            }
        }
        // 仅刷新名称证据发生变化的已有浏览根。不会因普通名称更新重建原生关系。
        if (!changed_ids.empty()) {
            storage::Query listing;
            if (!listing.prepare(write.db(),
                    "INSERT OR REPLACE INTO assembly_listing SELECT * FROM assembly_listing_input WHERE root_asset_id=?",
                    operation_failure)) {
                return false;
            }
            for (const auto id : changed_ids) {
                if (!listing.bind(1, id, operation_failure) || listing.step(operation_failure) != sqlite::Step::done ||
                    !listing.reset(operation_failure)) {
                    return false;
                }
            }
        }
        const std::vector<Id> named_files(changed_files.begin(), changed_files.end());
        if (!storage::summarize_names(write.db(), named_files, operation_failure, observe)) {
            return false;
        }
        if (observe) {
            observe(NameWriteStep::commit, 0, 0);
        }
        QCODEX_MEASURE_SCOPE(Database::CommitNames);
        if (!write.commit(operation_failure)) {
            return false;
        }
        QCODEX_MEASURE_COUNT(Database::NameTransactions, 1);
        QCODEX_MEASURE_COUNT(Database::ChangedNameAssets, changed_ids.size());
        QCODEX_MEASURE_COUNT(Database::ChangedNameFiles, changed_files.size());
        operation_output = changed;
        if (changed_assets) {
            *changed_assets = std::move(changed_ids);
        }
        return true;
    }
    bool AssetRepository::clear_import(Id version,
        std::string_view key,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        storage::Write write;
        if (!write.begin(state, operation_failure, stop)) {
            return false;
        }
        storage::Query affected;
        if (!affected.prepare(write.db(),
                "SELECT DISTINCT u.file_id FROM asset_names n JOIN assets a ON a.id=n.asset_id JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id WHERE n.origin='imported' AND (?1='' OR n.import_key=?1) AND f.version_id=?2",
                operation_failure) ||
            !affected.bind(1, key, operation_failure) || !affected.bind(2, version, operation_failure)) {
            return false;
        }
        std::vector<Id> affected_files;
        for (;;) {
            const auto row = affected.step(operation_failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            affected_files.push_back(affected.number(0));
        }
        storage::Query q;
        if (!q.prepare(write.db(),
                "DELETE FROM asset_names WHERE origin='imported' AND (?1='' OR import_key=?1) AND asset_id IN (SELECT a.id FROM assets a JOIN index_units u ON u.id=a.unit_id JOIN version_files f ON f.id=u.file_id WHERE f.version_id=?2)",
                operation_failure)) {
            return false;
        }
        if (!q.bind(1, key, operation_failure)) {
            return false;
        }

        if (!q.bind(2, version, operation_failure)) {
            return false;
        }

        diagnostics::Failure query_value_failure;
        if (q.step(query_value_failure) == sqlite::Step::failed) {
            operation_failure = query_value_failure;
            return false;
        }
        const auto count = sqlite3_changes64(write.db().handle());
        if (!storage::summarize_names(write.db(), affected_files, operation_failure) ||
            !write.commit(operation_failure)) {
            return false;
        }

        operation_output = std::move(count);
        return true;
    }
} // namespace qcodex::database

#include "storage.hpp"
#include <array>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database::storage {
    namespace {
        /** @brief 在创建或升级事务内登记内置词库来源，保留已有同仓库分支的记录。 */
        bool seed_dictionary_source(Connection &db, diagnostics::Failure &failure) {
            return db.execute(R"sql(
INSERT INTO dictionary_sources(id,repository,branch)
SELECT (random()&4611686018427387903)+1,'echo000/cod-name-db','main'
WHERE NOT EXISTS (
 SELECT 1 FROM dictionary_sources WHERE repository='echo000/cod-name-db' COLLATE NOCASE AND branch='main'
);
)sql",
                failure);
        }
    }

    bool asset_indexes_ready(Connection &db, bool &ready, diagnostics::Failure &failure) {
        std::int64_t count;
        if (!sqlite::read_scalar(db,
                "SELECT count(*) FROM sqlite_master WHERE type='index' AND name IN ('assets_type','assets_name_key','assets_native_key','asset_locator_identity')",
                count,
                failure)) {
            return false;
        }
        ready = count == 4;
        return true;
    }
    bool ensure_asset_indexes(Connection &db, diagnostics::Failure &failure, const IndexObserver &observe) {
        QCODEX_MEASURE_SCOPE(Database::BuildCatalogIndexes);
        {
            QCODEX_MEASURE_SCOPE(Database::BuildTypeIndex);
            if (observe) {
                observe(IndexStep::type);
            }
            if (!db.execute("CREATE INDEX IF NOT EXISTS assets_type ON assets(type_id,unit_id,ordinal);", failure)) {
                return false;
            }
        }
        {
            QCODEX_MEASURE_SCOPE(Database::BuildNameKeyIndex);
            if (observe) {
                observe(IndexStep::name);
            }
            if (!db.execute("CREATE INDEX IF NOT EXISTS assets_name_key ON assets(name_key,key_domain);", failure)) {
                return false;
            }
        }
        {
            QCODEX_MEASURE_SCOPE(Database::BuildNativeKeyIndex);
            if (observe) {
                observe(IndexStep::native_key);
            }
            if (!db.execute(
                    "CREATE INDEX IF NOT EXISTS assets_native_key ON assets(native_key COLLATE NOCASE);", failure)) {
                return false;
            }
        }
        {
            QCODEX_MEASURE_SCOPE(Database::BuildLocatorIndex);
            if (observe) {
                observe(IndexStep::locator);
            }
            if (!db.execute(
                    "CREATE INDEX IF NOT EXISTS asset_locator_identity ON assets(substr(locator,1,32));", failure)) {
                return false;
            }
        }
        return true;
    }
    /** @brief 创建或核验业务库；v8 分开保存本地名称发现与上游归属。 */
    bool initialize_schema(Connection &db, diagnostics::Failure &failure) {
        constexpr std::int64_t schema_version = 8;
        constexpr std::int64_t application_id = 0x51434442;
        std::int64_t version;
        if (!sqlite::read_scalar(db, "PRAGMA user_version", version, failure)) {
            return false;
        }
        std::int64_t id;
        if (!sqlite::read_scalar(db, "PRAGMA application_id", id, failure)) {
            return false;
        }
        const bool upgrade = id == application_id && version >= 4 && version < schema_version;
        if ((version != schema_version && !upgrade) || id != application_id) {
            std::int64_t tables;
            if (!sqlite::read_scalar(
                    db, "SELECT count(*) FROM sqlite_master WHERE name NOT LIKE 'sqlite_%'", tables, failure)) {
                return false;
            }
            if (version || id || tables) {
                failure = {"unsupported_database", "Unsupported QCoDex business database; no migration is performed"};
                return false;
            }
            if (!db.execute("PRAGMA journal_mode=WAL;", failure)) {
                return false;
            }

            storage::Transaction tx;
            if (!tx.begin(db, true, failure)) {
                return false;
            }
            if (!db.execute(R"sql(
CREATE TABLE versions(id INTEGER PRIMARY KEY,root_path TEXT NOT NULL UNIQUE,catalog_revision INTEGER NOT NULL DEFAULT 0,names_revision INTEGER NOT NULL DEFAULT 0);
CREATE TABLE version_files(id INTEGER PRIMARY KEY,version_id INTEGER NOT NULL REFERENCES versions(id) ON DELETE CASCADE,relative_path TEXT NOT NULL,size INTEGER NOT NULL CHECK(size>=0),modified_time INTEGER NOT NULL,UNIQUE(version_id,relative_path));
CREATE TABLE file_dependencies(file_id INTEGER NOT NULL REFERENCES version_files(id) ON DELETE CASCADE,dependency_file_id INTEGER NOT NULL REFERENCES version_files(id) ON DELETE CASCADE,input_slot INTEGER NOT NULL,PRIMARY KEY(file_id,dependency_file_id),UNIQUE(file_id,input_slot),CHECK(file_id<>dependency_file_id)) WITHOUT ROWID;
CREATE TABLE file_name_indices(file_id INTEGER NOT NULL REFERENCES version_files(id) ON DELETE CASCADE,reader_revision TEXT NOT NULL,revision TEXT NOT NULL,PRIMARY KEY(file_id)) WITHOUT ROWID;
CREATE TABLE index_units(id INTEGER PRIMARY KEY,file_id INTEGER NOT NULL REFERENCES version_files(id) ON DELETE CASCADE,source_key TEXT NOT NULL,provider TEXT NOT NULL,family TEXT NOT NULL,format_version TEXT NOT NULL,adapter_revision TEXT NOT NULL,reader_revision TEXT NOT NULL,revision TEXT NOT NULL,format TEXT NOT NULL,object_revision TEXT,native_ordinal INTEGER,UNIQUE(file_id,source_key));
CREATE TABLE source_summaries(file_id INTEGER PRIMARY KEY REFERENCES version_files(id) ON DELETE CASCADE,assets INTEGER NOT NULL,objects INTEGER NOT NULL,named INTEGER NOT NULL,layout_revision TEXT NOT NULL DEFAULT '');
CREATE TABLE unit_type_counts(unit_id INTEGER NOT NULL REFERENCES index_units(id) ON DELETE CASCADE,type_id TEXT NOT NULL REFERENCES asset_types(type_id),assets INTEGER NOT NULL,PRIMARY KEY(unit_id,type_id)) WITHOUT ROWID;
CREATE INDEX unit_types_type ON unit_type_counts(type_id,unit_id);
CREATE TABLE source_objects(file_id INTEGER NOT NULL REFERENCES version_files(id) ON DELETE CASCADE,object_key TEXT NOT NULL,ordinal INTEGER NOT NULL,format TEXT NOT NULL,offset INTEGER NOT NULL,size INTEGER NOT NULL,remote_only INTEGER NOT NULL CHECK(remote_only IN (0,1)),ordinal_base INTEGER,PRIMARY KEY(file_id,object_key),UNIQUE(file_id,ordinal)) WITHOUT ROWID;
CREATE INDEX source_objects_format ON source_objects(format,file_id,ordinal);
CREATE TABLE asset_types(type_id TEXT PRIMARY KEY,display_name TEXT NOT NULL) WITHOUT ROWID;
CREATE TABLE locator_codecs(id INTEGER PRIMARY KEY,provider TEXT NOT NULL,format TEXT NOT NULL,version INTEGER NOT NULL,UNIQUE(provider,format,version));
CREATE TABLE assets(id INTEGER PRIMARY KEY,unit_id INTEGER NOT NULL REFERENCES index_units(id) ON DELETE CASCADE,ordinal INTEGER NOT NULL CHECK(ordinal>=0),type_id TEXT NOT NULL REFERENCES asset_types(type_id),native_key TEXT,key_domain TEXT,name_key INTEGER CHECK(name_key>=0),locator BLOB NOT NULL,codec_id INTEGER NOT NULL REFERENCES locator_codecs(id),UNIQUE(unit_id,ordinal));
CREATE TABLE source_ranges(id INTEGER PRIMARY KEY,file_id INTEGER NOT NULL REFERENCES version_files(id) ON DELETE CASCADE,offset INTEGER NOT NULL,stored_size INTEGER NOT NULL,logical_offset INTEGER NOT NULL,logical_size INTEGER NOT NULL,content_token BLOB NOT NULL,metadata BLOB NOT NULL,native_key TEXT NOT NULL,type_id TEXT NOT NULL,UNIQUE(file_id,offset,stored_size,logical_offset,logical_size,content_token,metadata,native_key,type_id));
CREATE TABLE unit_locations(unit_id INTEGER NOT NULL REFERENCES index_units(id) ON DELETE CASCADE,range_id INTEGER NOT NULL REFERENCES source_ranges(id) ON DELETE CASCADE,PRIMARY KEY(unit_id,range_id)) WITHOUT ROWID;
CREATE TABLE asset_locations(asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,range_id INTEGER NOT NULL REFERENCES source_ranges(id) ON DELETE CASCADE,PRIMARY KEY(asset_id,range_id)) WITHOUT ROWID;
CREATE INDEX asset_locations_range ON asset_locations(range_id,asset_id);
CREATE TABLE asset_name_indices(asset_id INTEGER PRIMARY KEY REFERENCES assets(id) ON DELETE CASCADE,reader_revision TEXT NOT NULL);
CREATE TABLE name_dependencies(asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,version_id INTEGER NOT NULL REFERENCES versions(id) ON DELETE CASCADE,relative_path TEXT NOT NULL,PRIMARY KEY(asset_id,version_id,relative_path)) WITHOUT ROWID;
CREATE INDEX name_dependencies_input ON name_dependencies(version_id,relative_path,asset_id);
CREATE TABLE asset_names(asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,language TEXT NOT NULL DEFAULT '',name TEXT NOT NULL,origin TEXT NOT NULL CHECK(origin IN ('direct','verified_hash','imported')),import_key TEXT NOT NULL DEFAULT '',PRIMARY KEY(asset_id,language,name,origin,import_key),CHECK((origin='imported' AND length(import_key)>0) OR (origin<>'imported' AND import_key=''))) WITHOUT ROWID;
CREATE TABLE dictionary_sources(id INTEGER PRIMARY KEY,repository TEXT NOT NULL,branch TEXT NOT NULL,content_revision TEXT NOT NULL DEFAULT '',generation INTEGER NOT NULL DEFAULT 1,UNIQUE(repository,branch));
CREATE TABLE dictionary_entries(source_id INTEGER NOT NULL REFERENCES dictionary_sources(id) ON DELETE CASCADE,key_domain TEXT NOT NULL CHECK(length(key_domain)>0),name_key INTEGER NOT NULL CHECK(name_key>=0),name TEXT NOT NULL,selected INTEGER NOT NULL DEFAULT 0 CHECK(selected IN (0,1)),PRIMARY KEY(source_id,key_domain,name_key,name)) WITHOUT ROWID;
CREATE TABLE dictionary_inputs(source_id INTEGER NOT NULL REFERENCES dictionary_sources(id) ON DELETE CASCADE,path TEXT NOT NULL,blob TEXT NOT NULL,rules TEXT NOT NULL,PRIMARY KEY(source_id,path)) WITHOUT ROWID;
CREATE UNIQUE INDEX dictionary_selected ON dictionary_entries(source_id,key_domain,name_key) WHERE selected=1;
CREATE TABLE reference_graphs(id INTEGER PRIMARY KEY,root_asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,part TEXT NOT NULL,coverage TEXT NOT NULL,read_revision TEXT NOT NULL,limitation_code TEXT NOT NULL,limitation_message TEXT NOT NULL,UNIQUE(root_asset_id,part));
CREATE TABLE reference_nodes(graph_id INTEGER NOT NULL REFERENCES reference_graphs(id) ON DELETE CASCADE,node_key TEXT NOT NULL,asset_id INTEGER REFERENCES assets(id) ON DELETE SET NULL,label TEXT,kind TEXT,diagnostic TEXT,PRIMARY KEY(graph_id,node_key)) WITHOUT ROWID;
CREATE TABLE reference_edges(graph_id INTEGER NOT NULL REFERENCES reference_graphs(id) ON DELETE CASCADE,from_key TEXT NOT NULL,to_key TEXT NOT NULL,field TEXT NOT NULL,kind TEXT NOT NULL,PRIMARY KEY(graph_id,from_key,to_key,field,kind),FOREIGN KEY(graph_id,from_key) REFERENCES reference_nodes(graph_id,node_key) ON DELETE CASCADE,FOREIGN KEY(graph_id,to_key) REFERENCES reference_nodes(graph_id,node_key) ON DELETE CASCADE) WITHOUT ROWID;
CREATE INDEX file_dependents ON file_dependencies(dependency_file_id,file_id);
CREATE INDEX files_page_order ON version_files(version_id,relative_path COLLATE NOCASE,id);
CREATE INDEX assets_type ON assets(type_id,unit_id,ordinal);
CREATE INDEX assets_name_key ON assets(name_key,key_domain);
CREATE INDEX assets_native_key ON assets(native_key COLLATE NOCASE);
CREATE INDEX asset_name_import ON asset_names(import_key,asset_id) WHERE import_key<>'';
CREATE INDEX reference_nodes_asset ON reference_nodes(asset_id,graph_id) WHERE asset_id IS NOT NULL;
CREATE INDEX reference_edges_to ON reference_edges(graph_id,to_key);
CREATE INDEX asset_locator_identity ON assets(substr(locator,1,32));

)sql",
                    failure)) {
                return false;
            }

            const auto metadata = "PRAGMA application_id=" + std::to_string(application_id) +
                ";PRAGMA user_version=" + std::to_string(schema_version);
            if (!seed_dictionary_source(db, failure) || !db.execute(metadata.c_str(), failure)) {
                return false;
            }
            if (!tx.commit(failure)) {
                return false;
            }
        }
        // 独立可重建名称证据扩展；保留当前资产、来源与词库，不重建主数据。
        if (!db.execute(
                "CREATE TABLE IF NOT EXISTS display_name_details(asset_id INTEGER NOT NULL REFERENCES assets(id) ON DELETE CASCADE,position INTEGER NOT NULL,language TEXT NOT NULL,text TEXT NOT NULL,lookup_key TEXT NOT NULL,source_path TEXT NOT NULL,source_revision TEXT NOT NULL,ordinal INTEGER NOT NULL,error_code TEXT NOT NULL,error_message TEXT NOT NULL,PRIMARY KEY(asset_id,position)) WITHOUT ROWID;",
                failure)) {
            return false;
        }
        // 新库和已有库共用名称视图。原子刷新，避免其他连接观察到缺少视图的中间状态。
        storage::Transaction dictionary_schema;
        if (!dictionary_schema.begin(db, true, failure)) {
            return false;
        }
        if (!db.execute(R"sql(
CREATE TABLE IF NOT EXISTS dictionary_variants(source_id INTEGER NOT NULL,key_domain TEXT NOT NULL,name_key INTEGER NOT NULL,name TEXT NOT NULL,parent_domain TEXT NOT NULL,parent_key INTEGER NOT NULL,parent_name TEXT NOT NULL,PRIMARY KEY(source_id,key_domain,name_key,name,parent_domain,parent_key,parent_name),FOREIGN KEY(source_id,parent_domain,parent_key,parent_name) REFERENCES dictionary_entries(source_id,key_domain,name_key,name) ON DELETE CASCADE) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS dictionary_variant_states(source_id INTEGER PRIMARY KEY REFERENCES dictionary_sources(id) ON DELETE CASCADE,content_revision TEXT NOT NULL,rules TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS dictionary_discoveries(
 source_id INTEGER NOT NULL,key_domain TEXT NOT NULL,name_key INTEGER NOT NULL,name TEXT NOT NULL,
 upstream INTEGER NOT NULL,method TEXT NOT NULL,asset_id TEXT NOT NULL,revision TEXT NOT NULL,
 PRIMARY KEY(source_id,key_domain,name_key,name),
 FOREIGN KEY(source_id,key_domain,name_key,name) REFERENCES dictionary_entries(source_id,key_domain,name_key,name) ON DELETE CASCADE
) WITHOUT ROWID;
DROP VIEW IF EXISTS dictionary_origins;
CREATE VIEW dictionary_origins AS
 SELECT e.*,coalesce(d.upstream,1) AS upstream FROM dictionary_entries e
 LEFT JOIN dictionary_discoveries d USING(source_id,key_domain,name_key,name);
DROP VIEW IF EXISTS effective_dictionary;
CREATE VIEW effective_dictionary AS
 SELECT source_id,key_domain,name_key,name,selected,1-upstream AS derived FROM dictionary_origins
 UNION ALL
 SELECT v.source_id,v.key_domain,v.name_key,v.name,0,1 FROM dictionary_variants v
 WHERE (NOT EXISTS(SELECT 1 FROM dictionary_entries e WHERE e.source_id=v.source_id AND e.key_domain=v.parent_domain AND e.name_key=v.parent_key AND e.selected=1)
 OR EXISTS(SELECT 1 FROM dictionary_entries e WHERE e.source_id=v.source_id AND e.key_domain=v.parent_domain AND e.name_key=v.parent_key AND e.name=v.parent_name AND e.selected=1))
 AND NOT EXISTS(SELECT 1 FROM dictionary_entries e WHERE e.source_id=v.source_id AND e.key_domain=v.key_domain AND e.name_key=v.name_key AND e.name=v.name);
DROP VIEW IF EXISTS resolved_dictionary;
CREATE VIEW resolved_dictionary AS
 SELECT source_id,key_domain,name_key,COALESCE(MAX(CASE WHEN selected=1 THEN name END),MIN(CASE WHEN upstream THEN name END),CASE WHEN COUNT(*)=1 THEN MIN(name) END) AS name,
        COUNT(*) AS candidate_count,COALESCE(MIN(CASE WHEN upstream THEN name END),CASE WHEN COUNT(*)=1 THEN MIN(name) END) AS default_name,MAX(selected) AS manual
 FROM dictionary_origins GROUP BY source_id,key_domain,name_key;
)sql",
                failure)) {
            return false;
        }
        if (upgrade) {
            if (!sqlite::read_scalar(db, "PRAGMA user_version", version, failure)) {
                return false;
            }
            if (version < 4 || version > schema_version) {
                failure = {"unsupported_database", "Business database version changed before upgrade"};
                return false;
            }
        }
        const bool upgrade_references = upgrade && version == 4;
        const bool upgrade_layout_revision = upgrade && version < 7;
        const std::array<std::pair<const char *, const char *>, 30> layout = {
            {{"dictionary_variants", "source_id,key_domain,name_key,name,parent_domain,parent_key,parent_name"},
                {"dictionary_discoveries", "source_id,key_domain,name_key,name,upstream,method,asset_id,revision"},
                {"dictionary_origins", "source_id,key_domain,name_key,name,selected,upstream"},
                {"dictionary_variant_states", "source_id,content_revision,rules"},
                {"effective_dictionary", "source_id,key_domain,name_key,name,selected,derived"},
                {"versions", "id,root_path,catalog_revision,names_revision"},
                {"version_files", "id,version_id,relative_path,size,modified_time"},
                {"file_dependencies", "file_id,dependency_file_id,input_slot"},
                {"file_name_indices", "file_id,reader_revision,revision"},
                {"index_units",
                    "id,file_id,source_key,provider,family,format_version,adapter_revision,reader_revision,revision,format,object_revision,native_ordinal"},
                {"source_summaries",
                    upgrade_layout_revision ? "file_id,assets,objects,named"
                                            : "file_id,assets,objects,named,layout_revision"},
                {"unit_type_counts", "unit_id,type_id,assets"},
                {"source_objects", "file_id,object_key,ordinal,format,offset,size,remote_only,ordinal_base"},
                {"asset_types", "type_id,display_name"},
                {"locator_codecs", "id,provider,format,version"},
                {"assets", "id,unit_id,ordinal,type_id,native_key,key_domain,name_key,locator,codec_id"},
                {"source_ranges",
                    "id,file_id,offset,stored_size,logical_offset,logical_size,content_token,metadata,native_key,type_id"},
                {"unit_locations", "unit_id,range_id"},
                {"asset_locations", "asset_id,range_id"},
                {"asset_names", "asset_id,language,name,origin,import_key"},
                {"display_name_details",
                    "asset_id,position,language,text,lookup_key,source_path,source_revision,ordinal,error_code,error_message"},
                {"asset_name_indices", "asset_id,reader_revision"},
                {"name_dependencies", "asset_id,version_id,relative_path"},
                {"dictionary_sources", "id,repository,branch,content_revision,generation"},
                {"dictionary_inputs", "source_id,path,blob,rules"},
                {"dictionary_entries", "source_id,key_domain,name_key,name,selected"},
                {"reference_graphs", "id,root_asset_id,part,coverage,read_revision,limitation_code,limitation_message"},
                {"reference_nodes",
                    upgrade_references ? "graph_id,node_key,asset_id,label,kind"
                                       : "graph_id,node_key,asset_id,label,kind,diagnostic"},
                {"reference_edges", "graph_id,from_key,to_key,field,kind"},
                {"resolved_dictionary", "source_id,key_domain,name_key,name,candidate_count,default_name,manual"}}};
        std::int64_t objects;
        // 搜索投影及固定 FTS5 影子表在 initialize_asset_search 中按独立格式维护。
        if (!sqlite::read_scalar(db,
                "SELECT count(*) FROM sqlite_master WHERE type IN ('table','view') AND name NOT LIKE 'sqlite_%' AND name NOT IN ('asset_search_state','asset_search_texts','asset_search','asset_search_data','asset_search_idx','asset_search_config')",
                objects,
                failure)) {
            return false;
        }
        if (objects != static_cast<std::int64_t>(layout.size())) {
            failure = {"unsupported_database", "Business database object count differs from the current schema"};
            return false;
        }
        for (const auto &[table, expected] : layout) {
            storage::Query columns;
            if (!columns.prepare(db, "PRAGMA table_info(" + std::string(table) + ")", failure)) {
                return false;
            }
            std::string actual;
            while (true) {
                const auto row_state = columns.step(failure);
                if (row_state == sqlite::Step::failed) {
                    return false;
                }
                const bool row = row_state == sqlite::Step::row;
                if (!row) {
                    break;
                }
                if (!actual.empty()) {
                    actual += ',';
                }
                actual += columns.text(1);
            }
            if (actual != expected) {
                failure = {"unsupported_database", "Business database structure differs at " + std::string(table)};
                return false;
            }
        }
        if (upgrade) {
            if (upgrade_references && !db.execute("ALTER TABLE reference_nodes ADD COLUMN diagnostic TEXT;", failure)) {
                return false;
            }
            if (upgrade_layout_revision &&
                !db.execute(
                    "ALTER TABLE source_summaries ADD COLUMN layout_revision TEXT NOT NULL DEFAULT '';", failure)) {
                return false;
            }
            if (version != schema_version) {
                const auto metadata = "PRAGMA user_version=" + std::to_string(schema_version);
                if ((version < 6 && !seed_dictionary_source(db, failure)) || !db.execute(metadata.c_str(), failure)) {
                    return false;
                }
            }
        }
        if (!dictionary_schema.commit(failure)) {
            return false;
        }
        storage::Query mode;
        if (!mode.prepare(db, "PRAGMA journal_mode=WAL", failure)) {
            return false;
        }
        if (mode.step(failure) == sqlite::Step::failed) {
            return false;
        }

        if (mode.text(0) != "wal") {
            failure = {"database_wal", "QCoDex requires WAL mode"};
            return false;
        }
        return true;
    }
}

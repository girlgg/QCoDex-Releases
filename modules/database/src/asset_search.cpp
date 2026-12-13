#include "storage.hpp"
#include <algorithm>
#include <array>
#include <set>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database::storage {
    namespace {
        constexpr std::int64_t search_format = 2;
        constexpr std::array<std::pair<std::string_view, std::string_view>, 3> search_sources = {
            {{"assets", "native_key"}, {"asset_names", "name"}, {"dictionary_variants", "name"}}};

        /**
         * @brief 生成至多八个三字符项的交集；不足三字符、NUL 或非法 UTF-8 使用扫描。
         * @note detail=none 仅保存文档命中；交集为必要条件，调用方须以完整 LIKE 再核验字面子串。
         */
        std::string trigram_query(std::string_view text) {
            std::vector<std::size_t> offsets;
            for (std::size_t i = 0; i < text.size();) {
                offsets.push_back(i);
                const auto lead = static_cast<unsigned char>(text[i]);
                const std::size_t length = lead < 0x80 ? 1
                    : lead >= 0xc2 && lead <= 0xdf     ? 2
                    : lead >= 0xe0 && lead <= 0xef     ? 3
                    : lead >= 0xf0 && lead <= 0xf4     ? 4
                                                       : 0;
                if (!lead || !length || i + length > text.size()) {
                    return {};
                }
                for (std::size_t j = 1; j < length; ++j) {
                    const auto byte = static_cast<unsigned char>(text[i + j]);
                    if ((byte & 0xc0) != 0x80 ||
                        (j == 1 &&
                            ((lead == 0xe0 && byte < 0xa0) || (lead == 0xed && byte >= 0xa0) ||
                                (lead == 0xf0 && byte < 0x90) || (lead == 0xf4 && byte >= 0x90)))) {
                        return {};
                    }
                }
                i += length;
            }
            if (offsets.size() < 3) {
                return {};
            }
            offsets.push_back(text.size());
            const auto grams = offsets.size() - 3;
            const auto count = std::min<std::size_t>(8, grams);
            std::set<std::string_view> selected;
            for (std::size_t i = 0; i < count; ++i) {
                const auto position = count == 1 ? 0 : i * (grams - 1) / (count - 1);
                selected.insert(text.substr(offsets[position], offsets[position + 3] - offsets[position]));
            }
            std::string result;
            for (const auto gram : selected) {
                if (!result.empty()) {
                    result += " AND ";
                }
                result += '"';
                for (const auto c : gram) {
                    result += c;
                    if (c == '"') {
                        result += '"';
                    }
                }
                result += '"';
            }
            return result;
        }

        /** @brief 资产键首次登记或最后一次移除时，计入或撤销各来源同键的词库文本引用。 */
        std::string dictionary_key_change(std::string_view row, bool add) {
            const std::string key = std::string(row) + ".name_key";
            const std::string domain = std::string(row) + ".key_domain";
            const auto references = [&](std::string_view table) {
                return "SELECT e.name FROM dictionary_sources s CROSS JOIN " + std::string(table) +
                    " e WHERE e.source_id=s.id AND e.name_key=" + key + " AND e.key_domain=" + domain;
            };
            const auto texts = references("dictionary_entries") + " UNION ALL " + references("dictionary_variants");
            const auto single_key = "NOT EXISTS(SELECT 1 FROM assets a WHERE a.name_key=" + key +
                " AND a.key_domain=" + domain + (add ? " AND a.id<>NEW.id)" : ")");
            const auto grouped = " FROM (" + texts + ") WHERE " + single_key + " GROUP BY name";
            if (add) {
                return "INSERT INTO asset_search_texts(text,refs) SELECT name,count(*)" + grouped +
                    " ON CONFLICT(text) DO UPDATE SET refs=refs+excluded.refs;";
            }
            return "UPDATE asset_search_texts SET refs=asset_search_texts.refs-d.refs FROM (SELECT name,count(*) AS refs" +
                grouped +
                ") d WHERE asset_search_texts.text=d.name;"
                "DELETE FROM asset_search_texts WHERE text IN (" +
                texts + ") AND refs=0 AND " + single_key + ";";
        }

        /** @brief 原生文本直接维护引用；词库文本还须核验目录键是否登记。 */
        bool create_search_triggers(Connection &db, diagnostics::Failure &failure) {
            const std::string ready = "(SELECT ready FROM asset_search_state WHERE id=1)=1";
            for (const auto &[table, column] : search_sources) {
                const auto name = "asset_search_" + std::string(table);
                const auto old_text = "OLD." + std::string(column);
                const auto new_text = "NEW." + std::string(column);
                const auto dictionary = table == "dictionary_variants";
                const auto active =
                    dictionary ? ready + " AND (SELECT variant_updates FROM asset_search_state WHERE id=1)=1" : ready;
                const auto eligible = [&](std::string_view row) {
                    return dictionary ? " AND EXISTS(SELECT 1 FROM assets a WHERE a.name_key=" + std::string(row) +
                            ".name_key AND a.key_domain=" + std::string(row) + ".key_domain)"
                                      : std::string{};
                };
                const auto add = "INSERT INTO asset_search_texts(text,refs) SELECT " + new_text + ",1 WHERE " +
                    new_text + " IS NOT NULL ON CONFLICT(text) DO UPDATE SET refs=refs+1;";
                const auto remove = "UPDATE asset_search_texts SET refs=refs-1 WHERE text=" + old_text +
                    ";DELETE FROM asset_search_texts WHERE text=" + old_text + " AND refs=0;";
                const auto sql = "CREATE TRIGGER IF NOT EXISTS " + name + "_insert AFTER INSERT ON " +
                    std::string(table) + " WHEN " + active + " AND " + new_text + " IS NOT NULL" + eligible("NEW") +
                    " BEGIN " + add + "END;CREATE TRIGGER IF NOT EXISTS " + name + "_delete AFTER DELETE ON " +
                    std::string(table) + " WHEN " + active + " AND " + old_text + " IS NOT NULL" + eligible("OLD") +
                    " BEGIN " + remove + "END;" +
                    (dictionary ? ""
                                : "CREATE TRIGGER IF NOT EXISTS " + name + "_update AFTER UPDATE OF " +
                                std::string(column) + " ON " + std::string(table) + " WHEN " + active + " AND " +
                                old_text + " IS NOT " + new_text + " BEGIN " + remove + add + "END;");
                if (!db.execute(sql.c_str(), failure)) {
                    return false;
                }
            }
            const auto add_key = dictionary_key_change("NEW", true);
            const auto drop_key = dictionary_key_change("OLD", false);
            const auto key_triggers =
                "CREATE TRIGGER IF NOT EXISTS asset_search_key_insert AFTER INSERT ON assets WHEN " + ready +
                " AND NEW.name_key IS NOT NULL AND NEW.key_domain IS NOT NULL BEGIN " + add_key +
                "END;"
                "CREATE TRIGGER IF NOT EXISTS asset_search_key_delete AFTER DELETE ON assets WHEN " +
                ready + " AND OLD.name_key IS NOT NULL AND OLD.key_domain IS NOT NULL BEGIN " + drop_key +
                "END;"
                "CREATE TRIGGER IF NOT EXISTS asset_search_key_update AFTER UPDATE OF name_key,key_domain ON assets WHEN " +
                ready + " AND (OLD.name_key IS NOT NEW.name_key OR OLD.key_domain IS NOT NEW.key_domain) BEGIN " +
                drop_key + add_key + "END;";
            if (!db.execute(key_triggers.c_str(), failure)) {
                return false;
            }
            return db.execute(R"sql(
CREATE TRIGGER IF NOT EXISTS asset_search_text_insert AFTER INSERT ON asset_search_texts
WHEN (SELECT ready FROM asset_search_state WHERE id=1)=1 BEGIN
 INSERT INTO asset_search(rowid,text) VALUES(NEW.id,NEW.text);
END;
CREATE TRIGGER IF NOT EXISTS asset_search_text_delete AFTER DELETE ON asset_search_texts
WHEN (SELECT ready FROM asset_search_state WHERE id=1)=1 BEGIN
 INSERT INTO asset_search(asset_search,rowid,text) VALUES('delete',OLD.id,OLD.text);
END;
)sql",
                failure);
        }
    }

    bool rebuild_asset_search(Connection &db, diagnostics::Failure &failure, const IndexObserver &observe) {
        QCODEX_MEASURE_SCOPE(Database::BuildSearchIndex);
        if (observe) {
            observe(IndexStep::search_texts);
        }
        {
            QCODEX_MEASURE_SCOPE(Database::CollectSearchTexts);
            if (!db.execute(R"sql(
UPDATE asset_search_state SET ready=0 WHERE id=1;
DELETE FROM asset_search_texts;
WITH keys AS MATERIALIZED (
 SELECT DISTINCT name_key,key_domain FROM assets WHERE name_key IS NOT NULL AND key_domain IS NOT NULL
)
INSERT INTO asset_search_texts(text,refs)
 SELECT text,sum(refs) FROM (
  SELECT native_key AS text,count(*) AS refs FROM assets WHERE native_key IS NOT NULL GROUP BY native_key
  UNION ALL SELECT name,count(*) FROM asset_names GROUP BY name
  UNION ALL SELECT e.name,count(*) FROM keys k CROSS JOIN dictionary_sources s
   CROSS JOIN dictionary_entries e ON e.source_id=s.id AND e.key_domain=k.key_domain AND e.name_key=k.name_key
   GROUP BY e.name
  UNION ALL SELECT v.name,count(*) FROM keys k CROSS JOIN dictionary_sources s
   CROSS JOIN dictionary_variants v ON v.source_id=s.id AND v.key_domain=k.key_domain AND v.name_key=k.name_key
   GROUP BY v.name
 ) GROUP BY text;
)sql",
                    failure)) {
                return false;
            }
        }
        if (observe) {
            observe(IndexStep::full_text);
        }
        QCODEX_MEASURE_SCOPE(Database::RebuildFullText);
        return db.execute(R"sql(
INSERT INTO asset_search(asset_search) VALUES('rebuild');
UPDATE asset_search_state SET ready=1 WHERE id=1;
)sql",
            failure);
    }

    bool initialize_asset_search(Connection &db, diagnostics::Failure &failure) {
        Transaction transaction;
        if (!transaction.begin(db, true, failure)) {
            return false;
        }
        Query state;
        if (!state.prepare(
                db, "SELECT 1 FROM sqlite_schema WHERE type='table' AND name='asset_search_state'", failure)) {
            return false;
        }
        const auto present = state.step(failure);
        if (present == sqlite::Step::failed) {
            return false;
        }
        if (!state.reset(failure)) {
            return false;
        }
        bool rebuild = present != sqlite::Step::row;
        if (present == sqlite::Step::row) {
            Query format;
            if (!format.prepare(db, "SELECT format,ready FROM asset_search_state WHERE id=1", failure)) {
                return false;
            }
            const auto row = format.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            const bool current = row == sqlite::Step::row && format.number(0) == search_format;
            rebuild = !current;
            if (!format.reset(failure)) {
                return false;
            }
            if (!current) {
                // 搜索格式单独重建，不修改业务表或其 user_version。
                for (const auto &source : search_sources) {
                    const auto prefix = "asset_search_" + std::string(source.first);
                    const auto drop = "DROP TRIGGER IF EXISTS " + prefix + "_insert;DROP TRIGGER IF EXISTS " + prefix +
                        "_delete;DROP TRIGGER IF EXISTS " + prefix + "_update;";
                    if (!db.execute(drop.c_str(), failure)) {
                        return false;
                    }
                }
                if (!db.execute("DROP TRIGGER IF EXISTS asset_search_dictionary_entries_insert;"
                                "DROP TRIGGER IF EXISTS asset_search_dictionary_entries_delete;"
                                "DROP TRIGGER IF EXISTS asset_search_dictionary_entries_update;"
                                "DROP TRIGGER IF EXISTS asset_search_key_insert;"
                                "DROP TRIGGER IF EXISTS asset_search_key_delete;"
                                "DROP TRIGGER IF EXISTS asset_search_key_update;"
                                "DROP TABLE asset_search;DROP TABLE asset_search_texts;"
                                "DROP TABLE asset_search_state;",
                        failure)) {
                    return false;
                }
            }
        }
        const auto schema = std::string(R"sql(
CREATE TABLE IF NOT EXISTS asset_search_state(id INTEGER PRIMARY KEY CHECK(id=1),format INTEGER NOT NULL,ready INTEGER NOT NULL CHECK(ready IN (0,1)),variant_updates INTEGER NOT NULL DEFAULT 1 CHECK(variant_updates IN (0,1)));
CREATE TABLE IF NOT EXISTS asset_search_texts(id INTEGER PRIMARY KEY,text TEXT NOT NULL UNIQUE,refs INTEGER NOT NULL CHECK(refs>=0));
CREATE VIRTUAL TABLE IF NOT EXISTS asset_search USING fts5(text,content='asset_search_texts',content_rowid='id',tokenize='trigram',detail=none,columnsize=0);
CREATE INDEX IF NOT EXISTS dictionary_variant_text_lookup ON dictionary_variants(name,source_id,key_domain,name_key);
CREATE INDEX IF NOT EXISTS asset_name_text_lookup ON asset_names(name,asset_id);
)sql") + "INSERT OR IGNORE INTO asset_search_state(id,format,ready) VALUES(1," +
            std::to_string(search_format) + ",0);";
        if (!db.execute(schema.c_str(), failure) || !create_dictionary_text_lookup(db, failure) ||
            !create_search_triggers(db, failure) || (rebuild && !rebuild_asset_search(db, failure))) {
            return false;
        }
        return transaction.commit(failure);
    }

    bool create_dictionary_text_lookup(Connection &db, diagnostics::Failure &failure) {
        return db.execute(
            "CREATE INDEX IF NOT EXISTS dictionary_text_lookup ON dictionary_entries(name,source_id,key_domain,name_key)",
            failure);
    }

    bool begin_dictionary_search_delta(Connection &db, diagnostics::Failure &failure) {
        return db.execute(R"sql(
CREATE TEMP TABLE dictionary_search_delta(text TEXT PRIMARY KEY,refs INTEGER NOT NULL) WITHOUT ROWID;
UPDATE asset_search_state SET variant_updates=0 WHERE id=1 AND ready=1;
)sql",
            failure);
    }

    bool record_dictionary_search_variants(Connection &db, Id source, bool before, diagnostics::Failure &failure) {
        Query query;
        return query.prepare(db,
                   R"sql(
INSERT INTO temp.dictionary_search_delta
 SELECT v.name,?2*count(*) FROM dictionary_variants v WHERE v.source_id=?1
 AND (SELECT ready FROM asset_search_state WHERE id=1)=1
 AND EXISTS(SELECT 1 FROM assets a WHERE a.name_key=v.name_key AND a.key_domain=v.key_domain)
 GROUP BY v.name ON CONFLICT(text) DO UPDATE SET refs=refs+excluded.refs
)sql",
                   failure) &&
            query.bind(1, source, failure) && query.bind(2, std::int64_t(before ? -1 : 1), failure) &&
            query.step(failure) != sqlite::Step::failed;
    }

    bool record_dictionary_search_entries(Connection &db, bool initial, diagnostics::Failure &failure) {
        // 首次导入从实际目录键出发；后续只探测差集键。索引暂停时由目录收尾统一重建。
        const auto additions = initial ? R"sql(
SELECT e.name,1 AS delta FROM (SELECT DISTINCT name_key,key_domain FROM assets
 WHERE name_key IS NOT NULL AND key_domain IS NOT NULL) k
 CROSS JOIN temp.dictionary_added e ON e.key_domain=k.key_domain AND e.name_key=k.name_key
)sql"
                                       : R"sql(
SELECT e.name,1 AS delta FROM temp.dictionary_added e
 WHERE EXISTS(SELECT 1 FROM assets a WHERE a.name_key=e.name_key AND a.key_domain=e.key_domain)
UNION ALL
SELECT e.name,-1 FROM temp.dictionary_removed e
 WHERE EXISTS(SELECT 1 FROM assets a WHERE a.name_key=e.name_key AND a.key_domain=e.key_domain)
)sql";
        const auto sql = std::string("INSERT INTO temp.dictionary_search_delta SELECT name,sum(delta) FROM (") +
            additions +
            ") WHERE (SELECT ready FROM asset_search_state WHERE id=1)=1"
            " GROUP BY name ON CONFLICT(text) DO UPDATE SET refs=refs+excluded.refs;";
        return db.execute(sql.c_str(), failure);
    }

    bool record_removed_dictionary_search(Connection &db, Id source, diagnostics::Failure &failure) {
        if (!begin_dictionary_search_delta(db, failure) ||
            !record_dictionary_search_variants(db, source, true, failure)) {
            return false;
        }
        Query query;
        return query.prepare(db,
                   R"sql(
INSERT INTO temp.dictionary_search_delta
 SELECT e.name,-count(*) FROM dictionary_entries e WHERE e.source_id=?1
 AND (SELECT ready FROM asset_search_state WHERE id=1)=1
 AND EXISTS(SELECT 1 FROM assets a WHERE a.name_key=e.name_key AND a.key_domain=e.key_domain)
 GROUP BY e.name ON CONFLICT(text) DO UPDATE SET refs=refs+excluded.refs
)sql",
                   failure) &&
            query.bind(1, source, failure) && query.step(failure) != sqlite::Step::failed;
    }

    bool finish_dictionary_search_delta(Connection &db, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Database::UpdateDictionarySearch);
        return db.execute(R"sql(
INSERT INTO asset_search_texts(text,refs)
 SELECT d.text,coalesce(t.refs,0)+d.refs FROM temp.dictionary_search_delta d
 LEFT JOIN asset_search_texts t ON t.text=d.text WHERE d.refs<>0
 ON CONFLICT(text) DO UPDATE SET refs=excluded.refs;
DELETE FROM asset_search_texts WHERE refs=0 AND text IN (SELECT text FROM temp.dictionary_search_delta WHERE refs<0);
UPDATE asset_search_state SET variant_updates=1 WHERE id=1 AND variant_updates=0;
DROP TABLE temp.dictionary_search_delta;
)sql",
            failure);
    }

    bool collect_search_candidates(
        Connection &db, Id dictionary, std::string_view text, std::string_view table, diagnostics::Failure &failure) {
        const auto target = "temp." + std::string(table);
        const auto pattern = like(text);
        std::int64_t ready;
        if (!sqlite::read_scalar(db, "SELECT ready FROM asset_search_state WHERE id=1", ready, failure)) {
            return false;
        }
        Query keys;
        if (ready) {
            QCODEX_MEASURE_SCOPE(Database::SearchTextMatches);
            if (!db.execute(
                    "CREATE TEMP TABLE IF NOT EXISTS qcodex_search_texts(id INTEGER PRIMARY KEY,text TEXT NOT NULL);"
                    "DELETE FROM temp.qcodex_search_texts;",
                    failure)) {
                return false;
            }
            const auto grams = trigram_query(text);
            Query matches;
            const auto sql = grams.empty()
                ? "INSERT INTO temp.qcodex_search_texts SELECT id,text FROM asset_search_texts WHERE text LIKE ?2 ESCAPE '\\'"
                : "INSERT INTO temp.qcodex_search_texts SELECT t.id,t.text FROM asset_search CROSS JOIN asset_search_texts t ON t.id=asset_search.rowid WHERE asset_search MATCH ?1 AND t.text LIKE ?2 ESCAPE '\\'";
            if (!matches.prepare(db, sql, failure) || (!grams.empty() && !matches.bind(1, grams, failure)) ||
                !matches.bind(2, pattern, failure) || matches.step(failure) == sqlite::Step::failed) {
                return false;
            }
            Query assets;
            if (!assets.prepare(db,
                    "INSERT OR IGNORE INTO " + target +
                        " SELECT a.id FROM temp.qcodex_search_texts m CROSS JOIN assets a ON a.native_key COLLATE NOCASE=m.text"
                        " UNION ALL SELECT n.asset_id FROM temp.qcodex_search_texts m CROSS JOIN asset_names n ON n.name=m.text",
                    failure) ||
                assets.step(failure) == sqlite::Step::failed ||
                !keys.prepare(db,
                    "SELECT e.key_domain,e.name_key FROM temp.qcodex_search_texts m CROSS JOIN dictionary_entries e ON e.name=m.text WHERE e.source_id=?1 AND EXISTS(SELECT 1 FROM assets a WHERE a.name_key=e.name_key AND a.key_domain=e.key_domain)"
                    " UNION SELECT v.key_domain,v.name_key FROM temp.qcodex_search_texts m CROSS JOIN dictionary_variants v ON v.name=m.text WHERE v.source_id=?1 AND EXISTS(SELECT 1 FROM assets a WHERE a.name_key=v.name_key AND a.key_domain=v.key_domain)",
                    failure) ||
                !keys.bind(1, dictionary, failure)) {
                return false;
            }
        } else {
            QCODEX_MEASURE_SCOPE(Database::SearchTextScan);
            Query scan;
            if (!scan.prepare(db,
                    "INSERT OR IGNORE INTO " + target +
                        " SELECT id FROM assets WHERE native_key LIKE ?1 ESCAPE '\\'"
                        " UNION ALL SELECT asset_id FROM asset_names WHERE name LIKE ?1 ESCAPE '\\'",
                    failure) ||
                !scan.bind(1, pattern, failure) || scan.step(failure) == sqlite::Step::failed ||
                !keys.prepare(db,
                    "SELECT DISTINCT e.key_domain,e.name_key FROM effective_dictionary e WHERE e.source_id=?1 AND e.name LIKE ?2 ESCAPE '\\' AND EXISTS(SELECT 1 FROM assets a WHERE a.name_key=e.name_key AND a.key_domain=e.key_domain)",
                    failure) ||
                !keys.bind(1, dictionary, failure) || !keys.bind(2, pattern, failure)) {
                return false;
            }
        }
        QCODEX_MEASURE_SCOPE(Database::SearchDictionaryKeys);
        Query resolve, insert;
        if (!resolve.prepare(db,
                "SELECT " + effective_name_expression() +
                    " AS resolved_name FROM effective_dictionary WHERE source_id=?1 AND key_domain=?2 AND name_key=?3 HAVING resolved_name LIKE ?4 ESCAPE '\\'",
                failure) ||
            !insert.prepare(db,
                "INSERT OR IGNORE INTO " + target + " SELECT id FROM assets WHERE name_key=?1 AND key_domain=?2",
                failure)) {
            return false;
        }
        std::uint64_t key_count = 0;
        while (true) {
            const auto row = keys.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            if (row == sqlite::Step::done) {
                break;
            }
            const auto domain = keys.text(0);
            const auto key = keys.number(1);
            ++key_count;
            if (!resolve.bind(1, dictionary, failure) || !resolve.bind(2, domain, failure) ||
                !resolve.bind(3, key, failure) || !resolve.bind(4, pattern, failure)) {
                return false;
            }
            const auto matched = resolve.step(failure);
            if (matched == sqlite::Step::failed) {
                return false;
            }
            if (matched == sqlite::Step::row &&
                (!insert.bind(1, key, failure) || !insert.bind(2, domain, failure) ||
                    insert.step(failure) == sqlite::Step::failed || !insert.reset(failure))) {
                return false;
            }
            if (!resolve.reset(failure)) {
                return false;
            }
        }
        QCODEX_MEASURE_COUNT(Database::SearchDictionaryKeyCount, key_count);
        return true;
    }
}

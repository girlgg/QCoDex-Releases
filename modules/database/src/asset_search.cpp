#include "storage.hpp"
#include <algorithm>
#include <array>
#include <set>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::database::storage {
    namespace {
        constexpr std::int64_t search_format = 3;
        constexpr std::array<std::pair<std::string_view, std::string_view>, 2> search_sources = {
            {{"assets", "native_key"}, {"asset_names", "name"}}};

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

        bool create_search_triggers(Connection &db, diagnostics::Failure &failure) {
            const std::string ready = "(SELECT ready FROM asset_search_state WHERE id=1)=1";
            for (const auto &[table, column] : search_sources) {
                const auto name = "asset_search_" + std::string(table);
                const auto old_text = "OLD." + std::string(column);
                const auto new_text = "NEW." + std::string(column);
                const auto &active = ready;
                const auto add = "INSERT INTO asset_search_texts(text,refs) SELECT " + new_text + ",1 WHERE " +
                    new_text + " IS NOT NULL ON CONFLICT(text) DO UPDATE SET refs=refs+1;";
                const auto remove = "UPDATE asset_search_texts SET refs=refs-1 WHERE text=" + old_text +
                    ";DELETE FROM asset_search_texts WHERE text=" + old_text + " AND refs=0;";
                const auto sql = "CREATE TRIGGER IF NOT EXISTS " + name + "_insert AFTER INSERT ON " +
                    std::string(table) + " WHEN " + active + " AND " + new_text + " IS NOT NULL" + " BEGIN " + add +
                    "END;CREATE TRIGGER IF NOT EXISTS " + name + "_delete AFTER DELETE ON " + std::string(table) +
                    " WHEN " + active + " AND " + old_text + " IS NOT NULL" + " BEGIN " + remove + "END;" +
                    ("CREATE TRIGGER IF NOT EXISTS " + name + "_update AFTER UPDATE OF " + std::string(column) +
                        " ON " + std::string(table) + " WHEN " + active + " AND " + old_text + " IS NOT " + new_text +
                        " BEGIN " + remove + add + "END;");
                if (!db.execute(sql.c_str(), failure)) {
                    return false;
                }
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
INSERT INTO asset_search_texts(text,refs)
 SELECT text,sum(refs) FROM (
  SELECT native_key AS text,count(*) AS refs FROM assets WHERE native_key IS NOT NULL GROUP BY native_key
  UNION ALL SELECT name,count(*) FROM asset_names GROUP BY name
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

    namespace {
        /// @brief ready=0 允许目录发布暂缓构建。只核对格式及维护搜索所需的结构。
        bool search_status(Connection &db, bool &present, bool &current, diagnostics::Failure &failure) {
            std::int64_t state;
            if (!pin_schema(db, failure) ||
                !sqlite::read_scalar(db,
                    "SELECT EXISTS(SELECT 1 FROM main.sqlite_schema WHERE type='table' AND name='asset_search_state')",
                    state,
                    failure)) {
                return false;
            }
            present = state != 0;
            current = false;
            if (!present) {
                return true;
            }
            Query format;
            if (!format.prepare(db,
                    R"sql(
SELECT format,ready,(SELECT count(*) FROM main.sqlite_schema WHERE
 (type='table' AND name IN ('asset_search','asset_search_texts')) OR
 (type='index' AND name='asset_name_text_lookup') OR
 (type='trigger' AND name IN ('asset_search_text_insert','asset_search_text_delete',
 'asset_search_assets_insert','asset_search_assets_delete','asset_search_assets_update',
 'asset_search_asset_names_insert','asset_search_asset_names_delete','asset_search_asset_names_update')))
FROM asset_search_state WHERE id=1
)sql",
                    failure)) {
                return false;
            }
            const auto row = format.step(failure);
            if (row == sqlite::Step::failed) {
                return false;
            }
            current = row == sqlite::Step::row && format.number(0) == search_format && format.number(2) == 11;
            return true;
        }
    }

    bool initialize_asset_search(Connection &db, diagnostics::Failure &failure) {
        bool present, current;
        Transaction transaction;
        if (!transaction.begin(db, false, failure) || !search_status(db, present, current, failure) ||
            !transaction.commit(failure)) {
            return false;
        }
        if (current) {
            return true;
        }
        if (!transaction.begin(db, true, failure) || !search_status(db, present, current, failure)) {
            return false;
        }
        if (current) {
            return transaction.commit(failure);
        }
        if (present) {
            // 搜索格式单独重建，不修改业务表或其 user_version。
            for (const auto &source : search_sources) {
                const auto prefix = "asset_search_" + std::string(source.first);
                const auto drop = "DROP TRIGGER IF EXISTS " + prefix + "_insert;DROP TRIGGER IF EXISTS " + prefix +
                    "_delete;DROP TRIGGER IF EXISTS " + prefix + "_update;";
                if (!db.execute(drop.c_str(), failure)) {
                    return false;
                }
            }
            if (!db.execute(
                    "DROP TRIGGER IF EXISTS asset_search_dictionary_variants_insert;DROP TRIGGER IF EXISTS asset_search_dictionary_variants_delete;DROP TRIGGER IF EXISTS asset_search_dictionary_entries_insert;"
                    "DROP TRIGGER IF EXISTS asset_search_dictionary_entries_delete;"
                    "DROP TRIGGER IF EXISTS asset_search_dictionary_entries_update;"
                    "DROP TRIGGER IF EXISTS asset_search_key_insert;"
                    "DROP TRIGGER IF EXISTS asset_search_key_delete;"
                    "DROP TRIGGER IF EXISTS asset_search_key_update;"
                    "DROP TABLE IF EXISTS asset_search;DROP TABLE IF EXISTS asset_search_texts;"
                    "DROP TABLE asset_search_state;",
                    failure)) {
                return false;
            }
        }
        const auto schema = std::string(R"sql(
CREATE TABLE IF NOT EXISTS asset_search_state(id INTEGER PRIMARY KEY CHECK(id=1),format INTEGER NOT NULL,ready INTEGER NOT NULL CHECK(ready IN (0,1)),variant_updates INTEGER NOT NULL DEFAULT 1 CHECK(variant_updates IN (0,1)));
CREATE TABLE IF NOT EXISTS asset_search_texts(id INTEGER PRIMARY KEY,text TEXT NOT NULL UNIQUE,refs INTEGER NOT NULL CHECK(refs>=0));
CREATE VIRTUAL TABLE IF NOT EXISTS asset_search USING fts5(text,content='asset_search_texts',content_rowid='id',tokenize='trigram',detail=none,columnsize=0);

CREATE INDEX IF NOT EXISTS asset_name_text_lookup ON asset_names(name,asset_id);
)sql") + "INSERT OR IGNORE INTO asset_search_state(id,format,ready) VALUES(1," +
            std::to_string(search_format) + ",0);";
        if (!db.execute(schema.c_str(), failure) || !create_search_triggers(db, failure) ||
            !rebuild_asset_search(db, failure)) {
            return false;
        }
        return transaction.commit(failure);
    }

    bool collect_search_candidates(
        Connection &db, Id, std::string_view text, std::string_view table, diagnostics::Failure &failure) {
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
                assets.step(failure) == sqlite::Step::failed) {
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
                !scan.bind(1, pattern, failure) || scan.step(failure) == sqlite::Step::failed) {
                return false;
            }
        }
        // 字典名称只在映射段中。先过滤一次字符串池，再按原生域展开命中键。
        if (!keys.prepare(db,
                R"sql(
            WITH hits AS MATERIALIZED (SELECT key_domain,name_key FROM dictionary_binary WHERE name LIKE ?1 ESCAPE '\')
            SELECT CASE key_domain WHEN 'asset:25' THEN 'asset' ELSE key_domain END,name_key FROM hits
            UNION SELECT 'native:24:asset',name_key FROM hits WHERE key_domain='asset'
            UNION SELECT key_domain,name_key FROM dictionary_variants WHERE name LIKE ?1 ESCAPE '\'
        )sql",
                failure) ||
            !keys.bind(1, pattern, failure)) {
            return false;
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
            if (!resolve.bind(1, Id{0}, failure) || !resolve.bind(2, domain, failure) ||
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

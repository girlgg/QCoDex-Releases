#include "asset_ref_json.hpp"
#include <qcodex/composition/index.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <map>
#include <mutex>
#include <qcodex/assets/log.hpp>
#include <set>
#include <format>
#include <qcodex/composition/roster_cache.hpp>
#include <qcodex/database/repositories.hpp>
#include <qcodex/compression/oodle.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <charconv>
#include <qcodex/crypto/sha256.hpp>

namespace qcodex::composition::storage {
    /** @brief 保留原文、消息参数类型和序列，磁盘缓存不冻结当前界面语言。 */
    struct Phrase {
        std::string text;
        int plural = -1;
        std::vector<Phrase> children;
        std::int64_t integer = 0;
        std::uint64_t natural = 0;
        double decimal = 0;
        bool flag = false;
        unsigned kind = 0;
    };
    Phrase encode(const localization::Text &text) {
        Phrase value;
        if (const auto raw = std::get_if<std::string>(&text.value())) {
            value.text = *raw;
        } else if (const auto msg = std::get_if<std::shared_ptr<const localization::Message>>(&text.value())) {
            value.kind = 1;
            value.text = (*msg)->id;
            value.plural = (*msg)->plural_count;
            for (const auto &argument : (*msg)->arguments) {
                auto &child = value.children.emplace_back();
                std::visit([&](const auto &item) {
                    using T = std::decay_t<decltype(item)>;
                    if constexpr (std::is_same_v<T, localization::Text>) {
                        child = encode(item);
                    } else if constexpr (std::is_same_v<T, std::int64_t>) {
                        child.kind = 3;
                        child.integer = item;
                    } else if constexpr (std::is_same_v<T, std::uint64_t>) {
                        child.kind = 4;
                        child.natural = item;
                    } else if constexpr (std::is_same_v<T, double>) {
                        child.kind = 5;
                        child.decimal = item;
                    } else {
                        child.kind = 6;
                        child.flag = item;
                    }
                }, argument.value);
            }
        } else {
            value.kind = 2;
            for (const auto &part : std::get<std::shared_ptr<const localization::TextSequence>>(text.value())->parts) {
                value.children.push_back(encode(part));
            }
        }
        return value;
    }
    bool decode(localization::Text &text, const Phrase &value) {
        if (!value.kind) {
            text = value.text;
            return true;
        }
        if (value.kind == 2) {
            localization::TextSequence sequence;
            for (const auto &child : value.children) {
                if (!decode(sequence.parts.emplace_back(), child)) {
                    return false;
                }
            }
            text = std::move(sequence);
            return true;
        }
        if (value.kind != 1) {
            return false;
        }
        localization::Message message{value.text, {}, value.plural};
        for (const auto &child : value.children) {
            if (child.kind == 3) {
                message.arguments.emplace_back(child.integer);
            } else if (child.kind == 4) {
                message.arguments.emplace_back(child.natural);
            } else if (child.kind == 5) {
                message.arguments.emplace_back(child.decimal);
            } else if (child.kind == 6) {
                message.arguments.emplace_back(child.flag);
            } else {
                localization::Text part;
                if (!decode(part, child)) {
                    return false;
                }
                message.arguments.emplace_back(std::move(part));
            }
        }
        text = std::move(message);
        return true;
    }

    template<class T, auto Member> struct PathField {
        static constexpr auto read = [](T &item, const std::string &path, glz::context &ctx) {
            diagnostics::Failure failure;
            if (!io::decode_path(path, item.*Member, failure)) {
                ctx.error = glz::error_code::syntax_error;
            }
        };
        static constexpr auto write = [](const T &item) {
            auto bytes = (item.*Member).u8string();
            return std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        };
        static constexpr auto value = glz::custom<read, write>;
    };
}
template<> struct glz::meta<qcodex::localization::Text> {
    using T = qcodex::localization::Text;
    static constexpr auto read = [](T &text, const qcodex::composition::storage::Phrase &phrase, glz::context &ctx) {
        if (!qcodex::composition::storage::decode(text, phrase)) {
            ctx.error = glz::error_code::syntax_error;
        }
    };
    static constexpr auto write = [](const T &text) {
        return qcodex::composition::storage::encode(text);
    };
    static constexpr auto value = glz::object("phrase", glz::custom<read, write>);
};
/// @brief 既有直接模型记录没有别名字段，保留其他字段的完整性要求。
template<> struct glz::meta<qcodex::composition::CharacterComponent> {
    static constexpr bool requires_key(std::string_view key, bool) {
        return key != "alias_key";
    }
};

template<> struct glz::meta<qcodex::asset::SourceComponent> {
    using T = qcodex::asset::SourceComponent;
    static constexpr auto value = glz::object("path",
        qcodex::composition::storage::PathField<T, &T::path>::value,
        "size",
        &T::size,
        "revision",
        &T::revision,
        "modified_time",
        &T::modified_time);
};
template<> struct glz::meta<qcodex::asset::SourcePathState> {
    using T = qcodex::asset::SourcePathState;
    static constexpr auto value =
        glz::object("path", qcodex::composition::storage::PathField<T, &T::path>::value, "exists", &T::exists);
};
template<> struct glz::meta<qcodex::asset::DisplayNameText> {
    using T = qcodex::asset::DisplayNameText;
    static constexpr auto value = glz::object("text",
        &T::text,
        "key",
        &T::key,
        "input_sha256",
        &T::input_sha256,
        "source",
        qcodex::composition::storage::PathField<T, &T::source>::value,
        "ordinal",
        &T::ordinal);
};
template<> struct glz::meta<qcodex::asset::DisplayNameLookup> {
    using T = qcodex::asset::DisplayNameLookup;
    static constexpr auto value = glz::object("directory",
        qcodex::composition::storage::PathField<T, &T::directory>::value,
        "type_ids",
        &T::type_ids,
        "domain",
        &T::domain,
        "key",
        &T::key,
        "bit_width",
        &T::bit_width,
        "matches",
        &T::matches,
        "owner_asset_id",
        &T::owner_asset_id);
};
template<> struct glz::meta<qcodex::asset::SourceReceipt> {
    using T = qcodex::asset::SourceReceipt;
    static constexpr auto value = glz::object("identity",
        &T::identity,
        "adapter_revision",
        &T::adapter_revision,
        "reader_revision",
        &T::reader_revision,
        "path",
        qcodex::composition::storage::PathField<T, &T::path>::value,
        "format",
        &T::format,
        "input_sha256",
        &T::input_sha256,
        "components",
        &T::components,
        "membership",
        &T::membership,
        "patched",
        &T::patched,
        "observation_key",
        &T::observation_key,
        "name_dictionary",
        &T::name_dictionary,
        "label_baseline",
        &T::label_baseline,
        "dependencies",
        &T::dependencies,
        "reference_discovery",
        &T::reference_discovery,
        "reference_error",
        &T::reference_error);
};

namespace qcodex::composition {
    namespace storage {
        struct FileState {
            std::string path;
            io::FileObservation observation;
        };
        struct DirectoryState {
            std::string path;
            std::int64_t modified = 0;
        };
        /** @brief 一个根只保留最新的一份关系及其真实输入。持久载荷不持有进程内句柄。 */
        struct Record {
            std::string reader, view_revision;
            asset::AssetRef root;
            std::uint64_t generation = 0;
            std::vector<FileState> files;
            std::vector<std::string> absent;
            std::vector<DirectoryState> directories;
            bool decoder = false;
            std::vector<asset::SourceReceipt> sources;
            std::vector<asset::DisplayNameLookup> lookups;
            std::optional<names::SnapshotState> dictionary;
            std::string revision;
            bool weapon = false;
            std::vector<Character> characters;
            std::vector<Weapon> weapons;
            CharacterCustomization customization;
            std::vector<asset::DisplayNameLookup> candidates;
        };

        bool identity(std::string_view text, std::vector<std::uint8_t> &bytes) {
            if (text.size() != 64) {
                return false;
            }
            for (std::size_t i = 0; i < text.size(); i += 2) {
                std::uint8_t byte = 0;
                const auto result = std::from_chars(text.data() + i, text.data() + i + 2, byte, 16);
                if (result.ec != std::errc{} || result.ptr != text.data() + i + 2) {
                    return false;
                }
                bytes.push_back(byte);
            }
            return true;
        }
        /** @brief 恢复时重新取得拒绝写入的文件句柄，缺席候选及目录成员变化仍会阻止发布。 */
        struct Inputs final : asset::ISourceLease {
            std::vector<io::ReadOnlyFile> files;
            std::vector<std::filesystem::path> absent;
            std::vector<std::pair<std::filesystem::path, std::int64_t>> directories;
            std::optional<compression::Oodle> decoder;
            bool verify(diagnostics::Failure &failure) const override {
                if (decoder && !decoder->verify(failure)) {
                    return false;
                }
                for (const auto &file : files) {
                    if (!file.verify(failure)) {
                        return false;
                    }
                }
                std::error_code error;
                for (const auto &path : absent) {
                    if (std::filesystem::exists(path, error) || error) {
                        failure = {"source_changed", "Assembly input membership changed"};
                        return false;
                    }
                }
                for (const auto &[path, time] : directories) {
                    if (std::filesystem::last_write_time(path, error).time_since_epoch().count() != time || error) {
                        failure = {"source_changed", "Assembly directory membership changed"};
                        return false;
                    }
                }
                return true;
            }
        };
        bool open(const Record &record, Inputs &inputs, diagnostics::Failure &failure, std::stop_token stop) {
            if (record.files.empty()) {
                return false;
            }
            for (const auto &file : record.files) {
                std::filesystem::path path;
                if (stop.stop_requested() || !io::decode_path(file.path, path, failure) ||
                    !io::ReadOnlyFile::open(path, inputs.files.emplace_back(), failure) ||
                    inputs.files.back().opened_observation() != file.observation) {
                    return false;
                }
            }
            for (const auto &path : record.absent) {
                if (!io::decode_path(path, inputs.absent.emplace_back(), failure)) {
                    return false;
                }
            }
            for (const auto &directory : record.directories) {
                auto &entry = inputs.directories.emplace_back();
                if (!io::decode_path(directory.path, entry.first, failure)) {
                    return false;
                }
                entry.second = directory.modified;
            }
            if (record.decoder && !compression::Oodle::open(inputs.decoder.emplace(), failure, stop)) {
                return false;
            }
            return inputs.verify(failure);
        }

        bool matches(
            const catalog::ReadSession &view, asset::DisplayNameLookup &lookup, diagnostics::Failure &failure) {
            catalog::CatalogQuery query;
            query.type_ids = lookup.type_ids;
            query.source_directory = lookup.directory;
            query.name_key = catalog::NameKeyFilter{lookup.domain, lookup.key, lookup.bit_width};
            query.references_only = true;
            query.include_summary = false;
            query.limit = 500;
            lookup.matches.clear();
            do {
                catalog::CatalogPage page;
                if (!view.query(page, failure, query)) {
                    return false;
                }
                for (auto &entry : page.entries) {
                    lookup.matches.push_back(std::move(entry.ref));
                }
                query.cursor = page.next_cursor;
            } while (query.cursor);
            return true;
        }
        /** @brief 保存模型键的完整候选集合，包括空集合。目录改变时只重查这些键。 */
        bool model_inputs(const catalog::ReadSession &view,
            const std::string &type,
            const std::string &domain,
            const std::set<std::string> &keys,
            Record &record,
            std::stop_token stop) {
            diagnostics::Failure failure;
            for (const auto &key : keys) {
                if (stop.stop_requested()) {
                    return false;
                }
                auto &probe = record.candidates.emplace_back();
                probe.type_ids = {type};
                probe.domain = domain;
                probe.key = key;
                probe.bit_width = 63;
                if (!matches(view, probe, failure)) {
                    return false;
                }
            }
            return true;
        }
        bool current(const catalog::ReadSession &view, const asset::AssetRef &ref, diagnostics::Failure &failure) {
            catalog::CatalogEntry entry;
            return view.asset(ref.asset_id, entry, failure) && entry.ref == ref;
        }
        bool validate(
            const catalog::ReadSession &view, const Record &record, bool changed, diagnostics::Failure &failure) {
            const auto check = [&](const auto &part) {
                return !part.asset || current(view, *part.asset, failure);
            };
            if (!current(view, record.root, failure)) {
                return false;
            }
            for (const auto &source : record.sources) {
                for (const auto &dependency : source.dependencies) {
                    if (!current(view, dependency, failure)) {
                        return false;
                    }
                }
            }
            for (const auto &character : record.characters) {
                if (character.asset != record.root) {
                    return false;
                }
                for (const auto &skin : character.skins) {
                    if (!std::ranges::all_of(skin.components, check)) {
                        return false;
                    }
                }
            }
            const auto appearance = [&](const WeaponAppearance &value) {
                if (value.preview) {
                    if (!value.preview->validate(failure)) {
                        return false;
                    }
                    for (const auto &model : value.preview->model_references) {
                        if (!current(view, model, failure)) {
                            return false;
                        }
                    }
                }
                return std::ranges::all_of(value.parts, check);
            };
            for (const auto &weapon : record.weapons) {
                if (weapon.asset != record.root ||
                    (weapon.default_appearance && !appearance(*weapon.default_appearance)) ||
                    !std::ranges::all_of(weapon.default_variants, appearance) ||
                    !std::ranges::all_of(weapon.blueprints, appearance)) {
                    return false;
                }
            }
            if (!changed) {
                return true;
            }
            for (const auto *group : {&record.lookups, &record.candidates}) {
                for (auto lookup : *group) {
                    const auto expected = std::move(lookup.matches);
                    if (!matches(view, lookup, failure) || lookup.matches != expected) {
                        return false;
                    }
                }
            }
            return true;
        }
    }

    RosterCache::RosterCache(const catalog::Service &catalog,
        const catalog::ReadSession &view,
        const asset::AssetRef &root,
        std::string reader,
        std::stop_token stop,
        std::string model_type,
        std::string domain)
        : catalog(catalog), view(view), root(root), model_type(std::move(model_type)), domain(std::move(domain)),
          stop(stop) {
        diagnostics::Failure ignored;
        if (!reader.empty()) {
            crypto::sha256(std::as_bytes(std::span(reader)), this->reader, ignored, stop);
        }
    }

    namespace storage {
        bool load(const catalog::Service &catalog,
            const catalog::ReadSession &view,
            const asset::AssetRef &root,
            const std::string &reader,
            Record &record,
            std::stop_token stop) {
            QCODEX_MEASURE_SCOPE(Composition::RestoreRoster);
            std::vector<std::uint8_t> bytes;
            std::string payload, revision;
            database::DefinitionInputs inputs;
            diagnostics::Failure failure;
            if (reader.empty() || stop.stop_requested() || !identity(root.asset_id, bytes) ||
                !view.definition_revision(revision, inputs, failure) ||
                !catalog.relations().read_roster(inputs.version, bytes, payload, failure, stop) || payload.empty() ||
                glz::read<serialization::JsonReadOptions{}>(record, payload) || record.root != root ||
                record.reader != reader || record.view_revision.empty() || record.sources.empty() ||
                record.revision.empty() ||
                !validate(view, record, record.view_revision != revision, failure)) {
                return false;
            }
            // 词库代次变化只刷新真实引用的显示标签。绑定仍由原资产及候选集合的校验决定。
            if (record.dictionary &&
                (record.dictionary->identity.generation != inputs.dictionary_generation ||
                    record.dictionary->identity.source_id != inputs.dictionary)) {
                names::SnapshotState current_dictionary;
                if (!view.dictionary_state(current_dictionary, failure)) {
                    return false;
                }
                for (auto &character : record.characters) {
                    for (auto &skin : character.skins) {
                        for (auto &part : skin.components) {
                            if (part.asset) {
                                catalog::CatalogEntry entry;
                                if (!view.asset(part.asset->asset_id, entry, failure) || entry.ref != *part.asset) {
                                    return false;
                                }
                                part.name = entry.name;
                            }
                        }
                    }
                }
                record.dictionary = current_dictionary;
                for (auto &source : record.sources) {
                    if (source.name_dictionary) {
                        source.name_dictionary = current_dictionary;
                    }
                }
            }
            auto lease = std::make_shared<Inputs>();
            if (!open(record, *lease, failure, stop) || stop.stop_requested()) {
                return false;
            }
            for (auto &source : record.sources) {
                source.lease = lease;
            }
            QCODEX_MEASURE_COUNT(Composition::RosterHit, 1);
            return true;
        }
        void save(const catalog::Service &catalog,
            const catalog::ReadSession &view,
            const asset::AssetRef &root,
            const std::string &reader,
            Record &record,
            std::stop_token stop) {
            QCODEX_MEASURE_SCOPE(Composition::SaveRoster);
            diagnostics::Failure failure;
            database::DefinitionInputs inputs;
            std::vector<std::uint8_t> bytes;
            std::string revision;
            if (reader.empty() || stop.stop_requested() || !identity(root.asset_id, bytes) ||
                !view.definition_revision(revision, inputs, failure)) {
                return;
            }
            record.reader = reader;
            record.view_revision = std::move(revision);
            record.root = root;
            asset::RelationInputs physical;
            for (const auto &source : record.sources) {
                if (!physical.collect(source.lease)) {
                    return;
                }
            }
            if (physical.files.empty()) {
                return;
            }
            record.decoder = physical.decoder;
            for (const auto &path : physical.files) {
                io::ReadOnlyFile file;
                auto &item = record.files.emplace_back();
                if (stop.stop_requested() || !io::encode_path(path, item.path, failure) ||
                    !io::ReadOnlyFile::open(path, file, failure)) {
                    return;
                }
                item.observation = file.opened_observation();
            }
            for (const auto &path : physical.absent) {
                if (!io::encode_path(path, record.absent.emplace_back(), failure)) {
                    return;
                }
            }
            for (const auto &path : physical.directories) {
                auto &item = record.directories.emplace_back();
                std::error_code error;
                item.modified = std::filesystem::last_write_time(path, error).time_since_epoch().count();
                if (error || !io::encode_path(path, item.path, failure)) {
                    return;
                }
            }
            for (const auto &source : record.sources) {
                if (!source.lease->verify(failure)) {
                    return;
                }
            }
            std::string payload;
            if (!stop.stop_requested() && !glz::write<serialization::JsonWriteOptions{}>(record, payload) &&
                payload.size() <= 16777216 && !stop.stop_requested()) {
                catalog.relations().save_roster(inputs, bytes, payload, failure, stop);
            }
        }
    }

    bool RosterCache::restore(Characters &output) const {
        storage::Record record;
        if (!storage::load(catalog, view, root, reader, record, stop) || record.weapon) {
            return false;
        }
        Characters value;
        static_cast<asset::SourceReceipt &>(value) = std::move(record.sources.back());
        record.sources.pop_back();
        value.name_sources = std::move(record.sources);
        value.name_lookups = std::move(record.lookups);
        value.anchor = root;
        value.catalog_generation = record.generation;
        value.characters = std::move(record.characters);
        value.customization = std::move(record.customization);
        output = std::move(value);
        return true;
    }
    bool RosterCache::restore(Weapons &output) const {
        storage::Record record;
        if (!storage::load(catalog, view, root, reader, record, stop) || !record.weapon) {
            return false;
        }
        Weapons value;
        value.identity = root.identity;
        value.input_sha256 = std::move(record.revision);
        value.lease = record.sources.back().lease;
        value.sources = std::move(record.sources);
        value.name_dictionary = std::move(record.dictionary);
        value.name_lookups = std::move(record.lookups);
        value.weapons = std::move(record.weapons);
        output = std::move(value);
        return true;
    }
    void RosterCache::remember(const Characters &value, std::vector<asset::DisplayNameLookup> candidates) const {
        if (reader.empty() || !value.blocked.empty()) {
            return;
        }
        storage::Record record;
        record.revision = value.input_sha256;
        record.generation = value.catalog_generation;
        record.sources = value.name_sources;
        record.sources.push_back(value);
        record.dictionary = value.name_dictionary;
        record.lookups = value.name_lookups;
        record.characters = value.characters;
        record.customization = value.customization;
        record.candidates = std::move(candidates);
        if (record.candidates.empty()) {
            std::set<std::string> keys;
            for (const auto &character : value.characters) {
                for (const auto &skin : character.skins) {
                    for (const auto &component : skin.components) {
                        if (component.reference) {
                            keys.insert(std::format("{:016x}", *component.reference));
                        }
                    }
                }
            }
            if (!storage::model_inputs(view, model_type, domain, keys, record, stop)) {
                return;
            }
        }
        storage::save(catalog, view, root, reader, record, stop);
    }
    void RosterCache::remember(const Weapons &value) const {
        if (reader.empty() || !value.blocked.empty()) {
            return;
        }
        storage::Record record;
        record.revision = value.input_sha256;
        record.sources = value.sources;
        record.dictionary = value.name_dictionary;
        record.lookups = value.name_lookups;
        record.weapons = value.weapons;
        record.weapon = true;
        std::set<std::string> keys;
        const auto collect = [&](const WeaponAppearance &appearance) {
            for (const auto &part : appearance.parts) {
                if (part.reference.size() == 16 &&
                    part.reference.find_first_not_of("0123456789abcdef") == std::string::npos) {
                    keys.insert(part.reference);
                }
            }
        };
        for (const auto &row : value.weapons) {
            if (row.default_appearance) {
                collect(*row.default_appearance);
            }
            for (const auto &appearance : row.default_variants) {
                collect(appearance);
            }
            for (const auto &appearance : row.blueprints) {
                collect(appearance);
            }
        }
        if (!storage::model_inputs(view, model_type, domain, keys, record, stop)) {
            return;
        }
        storage::save(catalog, view, root, reader, record, stop);
    }

    namespace {
        /// @brief 按槽位和完整选项内容复用。蓝图改变模型、标签或可用性时保留独立表。
        void share_options(BrowserRecord &item) {
            std::map<std::string, std::pair<std::uint32_t, const WeaponSlot *>> first;
            std::uint32_t ordinal = 0;
            const auto equal = [](const WeaponOption &a, const WeaponOption &b) {
                return a.id == b.id && a.label == b.label && a.model_asset_ids == b.model_asset_ids &&
                    a.unavailable == b.unavailable;
            };
            for (auto &appearance : item.appearances) {
                for (auto &slot : appearance.slots) {
                    if (!slot.options.empty()) {
                        const auto [pos, added] = first.try_emplace(slot.id, ordinal, &slot);
                        if (!added && std::ranges::equal(slot.options, pos->second.second->options, equal)) {
                            item.option_links.push_back({ordinal, pos->second.first});
                            slot.options.clear();
                        }
                    }
                    ++ordinal;
                }
            }
        }
        bool expand_options(BrowserRecord &item) {
            if (item.option_links.empty()) {
                return true;
            }
            std::vector<WeaponSlot *> slots;
            for (auto &appearance : item.appearances) {
                for (auto &slot : appearance.slots) {
                    slots.push_back(&slot);
                }
            }
            for (const auto &[target, source] : item.option_links) {
                if (target >= slots.size() || source >= target || slots[target]->id != slots[source]->id ||
                    !slots[target]->options.empty() || slots[source]->options.empty()) {
                    return false;
                }
                slots[target]->options = slots[source]->options;
            }
            item.option_links.clear();
            return true;
        }
    }

    namespace {
        /// @brief 仅影响浏览投影。完整定义、未解析候选和失效依赖保留在存储中。
        bool usable_skin(const CharacterSkin &skin) {
            return std::ranges::any_of(skin.components, [](const CharacterComponent &part) {
                return part.status == ComponentStatus::resolved && part.asset.has_value();
            });
        }
    }

    std::string browser_name(const catalog::CatalogEntry &entry, std::string_view language) {
        if (entry.display_names) {
            const auto &n = *entry.display_names;
            const bool zh = language.starts_with("zh");
            for (const auto *value : {zh ? &n.chinese : &n.english, zh ? &n.english : &n.chinese}) {
                if (*value && !(*value)->text.empty()) {
                    return (*value)->text;
                }
            }
        }
        if (!entry.name_ambiguous && !entry.name_evidence.empty() && !entry.name_evidence.front().name.empty()) {
            return entry.name_evidence.front().name;
        }
        if (entry.shared_name && !entry.shared_name->name.empty()) {
            return entry.shared_name->name;
        }
        return entry.name;
    }

    bool read_browser_groups(const catalog::Service &catalog,
        const source::SourceContext &context,
        std::span<const catalog::CatalogEntry> entries,
        BrowserPage &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::vector<asset::AssetRef> roots;
        {
            catalog::ReadSession view;
            if (!catalog.read_session(context, view, failure, stop)) {
                return false;
            }
            for (const auto &entry : entries) {
                roots.push_back(entry.ref);
                for (const auto &id : entry.assembly_sources) {
                    catalog::CatalogEntry member;
                    if (!view.asset(id, member, failure)) {
                        return false;
                    }
                    if (member.ref.type_id != entry.ref.type_id || !entry.ref.native_key ||
                        member.ref.native_key != entry.ref.native_key ||
                        member.ref.catalog_id != entry.ref.catalog_id || member.ref.identity != entry.ref.identity) {
                        failure = {"source_changed", "Assembly member no longer belongs to the selected character"};
                        return false;
                    }
                    roots.push_back(std::move(member.ref));
                }
            }
        }
        BrowserPage page;
        if (!read_browser_page(catalog, context, roots, page, failure, stop)) {
            return false;
        }
        auto record = page.begin();
        for (const auto &entry : entries) {
            if (entry.assembly_sources.empty()) {
                if (record != page.end() && record->root == entry.ref) {
                    ++record;
                }
                continue;
            }
            std::set<std::pair<std::string, std::string>> seen;
            for (std::size_t i = 0; i <= entry.assembly_sources.size(); ++i) {
                const auto &id = i ? entry.assembly_sources[i - 1] : entry.ref.asset_id;
                if (record == page.end() || record->root.asset_id != id) {
                    failure = {"source_changed", "Grouped assembly member changed during query"};
                    return false;
                }
                for (auto &character : record->characters) {
                    std::erase_if(character.skins, [&](const auto &skin) {
                        return !skin.identity.empty() && !seen.emplace(character.identity, skin.identity).second;
                    });
                }
                ++record;
            }
        }
        output = std::move(page);
        return true;
    }
    bool read_browser_page(const catalog::Service &catalog,
        const source::SourceContext &context,
        std::span<const asset::AssetRef> roots,
        BrowserPage &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        catalog::ReadSession view;
        database::DefinitionInputs inputs;
        std::string revision;
        if (!catalog.read_session(context, view, failure, stop) ||
            !view.definition_revision(revision, inputs, failure)) {
            return false;
        }
        std::vector<database::AssemblyPageRow> rows(roots.size());
        for (std::size_t i = 0; i < roots.size(); ++i) {
            if (!storage::identity(roots[i].asset_id, rows[i].identity)) {
                failure = {"invalid_asset_id", "Invalid assembly root"};
                return false;
            }
        }
        if (!catalog.relations().assembly_page(inputs, rows, failure, stop)) {
            return false;
        }
        BrowserPage page;
        for (std::size_t i = 0; i < roots.size(); ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (rows[i].payload.empty()) {
                continue;
            }
            auto &item = page.emplace_back();
            if (glz::read<serialization::JsonReadOptions{}>(item, rows[i].payload) || item.root != roots[i] ||
                !expand_options(item)) {
                failure = {"invalid_assembly_index", "Assembly browser entry no longer matches its source"};
                return false;
            }
            for (auto &entry : item.characters) {
                std::erase_if(entry.skins, [](const auto &skin) {
                    return !usable_skin(skin);
                });
            }
            std::erase_if(item.characters, [](const auto &entry) {
                return entry.skins.empty();
            });
        }
        std::map<std::string, std::string> labels;
        std::vector<std::pair<std::optional<std::string> *, const std::string *>> destinations;
        const auto parts = [&](auto &items) {
            for (auto &part : items) {
                if (part.asset) {
                    destinations.emplace_back(&part.name, &labels[part.asset->asset_id]);
                }
            }
        };
        for (auto &item : page) {
            for (auto &character : item.characters) {
                for (auto &skin : character.skins) {
                    parts(skin.components);
                }
            }
            for (auto &weapon : item.weapons) {
                if (weapon.default_appearance) {
                    parts(weapon.default_appearance->parts);
                }
                for (auto &variant : weapon.default_variants) {
                    parts(variant.parts);
                }
                for (auto &blueprint : weapon.blueprints) {
                    parts(blueprint.parts);
                }
            }
        }
        if (!view.asset_labels(labels, failure)) {
            return false;
        }
        for (const auto &[name, label] : destinations) {
            if (!label->empty()) {
                *name = *label;
            }
        }
        output = std::move(page);
        return true;
    }

    namespace {
        /// @brief 单根投影只保留浏览及冻结选择所需数据，来源与候选键用于增量失效。
        bool project_browser(const asset::AssetRef &root,
            bool character,
            IDefinitionReader &reader,
            database::AssemblyPageRow &row,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            BrowserRecord result;
            result.root = root;
            std::set<std::string> ids, keys;
            const auto track = [&](const asset::AssetRef &ref) {
                if (!ref.asset_id.empty() && ref.asset_id != root.asset_id) {
                    ids.insert(ref.asset_id);
                }
                if (ref.native_key) {
                    keys.insert(*ref.native_key);
                }
            };
            const auto sources = [&](const auto &receipts, const auto &lookups) {
                for (const auto &source : receipts) {
                    for (const auto &ref : source.dependencies) {
                        track(ref);
                    }
                }
                for (const auto &lookup : lookups) {
                    for (const auto &ref : lookup.matches) {
                        track(ref);
                    }
                    if (!lookup.key.empty()) {
                        keys.insert(lookup.key.starts_with("0x") ? lookup.key : "0x" + lookup.key);
                    }
                }
            };
            diagnostics::Failure issue;
            bool loaded;
            if (character) {
                Characters roster;
                loaded = reader.character(root, roster, issue, stop, {});
                if (loaded) {
                    for (const auto &ref : roster.dependencies) {
                        track(ref);
                    }
                    sources(roster.name_sources, roster.name_lookups);
                    result.characters = std::move(roster.characters);
                    result.customization = std::move(roster.customization);
                    if (!roster.blocked.empty()) {
                        result.error = roster.blocked.front().reason;
                        result.error_code = "character_unavailable";
                    }
                    for (const auto &entry : result.characters) {
                        for (const auto &skin : entry.skins) {
                            for (const auto &part : skin.components) {
                                if (part.asset) {
                                    track(*part.asset);
                                }
                                if (part.alias_key) {
                                    keys.insert(std::format("0x{:016x}", *part.alias_key));
                                }
                                if (part.reference) {
                                    keys.insert(std::format("0x{:016x}", *part.reference));
                                }
                            }
                        }
                    }
                }
            } else {
                WeaponDefinition definition;
                loaded = reader.weapon(root, definition, issue, stop, {});
                if (loaded) {
                    auto &roster = definition.source;
                    sources(roster.sources, roster.name_lookups);
                    result.weapons = std::move(roster.weapons);
                    if (!definition.evidence.reason.empty()) {
                        result.evidence = std::move(definition.evidence);
                    }
                    result.appearances = std::move(definition.appearances);
                    if (!roster.blocked.empty()) {
                        result.error = roster.blocked.front().reason;
                        result.error_code = "weapon_unavailable";
                    }
                    const auto collect = [&](const WeaponAppearance &appearance) {
                        if (appearance.preview) {
                            for (const auto &ref : appearance.preview->model_references) {
                                track(ref);
                            }
                        }
                        for (const auto &part : appearance.parts) {
                            if (part.asset) {
                                track(*part.asset);
                            }
                            if (part.reference.size() == 16) {
                                keys.insert("0x" + part.reference);
                            }
                        }
                    };
                    for (const auto &entry : result.weapons) {
                        if (entry.default_appearance) {
                            collect(*entry.default_appearance);
                        }
                        for (const auto &v : entry.default_variants) {
                            collect(v);
                        }
                        for (const auto &v : entry.blueprints) {
                            collect(v);
                        }
                    }
                    for (const auto &appearance : result.appearances) {
                        for (const auto &slot : appearance.slots) {
                            for (const auto &option : slot.options) {
                                ids.insert(option.model_asset_ids.begin(), option.model_asset_ids.end());
                            }
                        }
                    }
                }
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!loaded) {
                // 仅明确的目录缺项可以作为负结果发布，运行故障留待下次补齐。
                if (issue.code != "dependency_index_incomplete" || issue.system_error ||
                    issue.kind == diagnostics::FailureKind::cancelled) {
                    failure = std::move(issue);
                    return false;
                }
                result.error_code = issue.code;
                result.error = std::move(issue.message);
            }
            result.status = "ready";
            if (character && loaded && std::ranges::none_of(result.characters, [](const auto &entry) {
                return std::ranges::any_of(entry.skins, usable_skin);
            })) {
                result.status = "no_assembly";
            } else if (result.evidence) {
                const auto &reason = result.evidence->reason;
                result.status = reason == "zero_model_keys"                                 ? "no_assembly"
                    : reason == "unresolved_configuration" || reason == "invalid_reference" ? "unresolved"
                                                                                            : "unsupported";
                if (result.error_code.empty() && result.status != "no_assembly") {
                    result.error_code = reason;
                    result.error = localization::message("ui.AssemblyPane." + reason);
                }
            } else if (!result.error_code.empty()) {
                result.status = result.weapons.empty() && result.characters.empty() ? "unresolved" : "partial";
            } else if (result.weapons.empty() && result.characters.empty()) {
                result.status = "unsupported";
            } else if (std::ranges::any_of(result.weapons,
                           [](const auto &weapon) {
                return !weapon.diagnostics.empty() ||
                    (weapon.default_appearance && !weapon.default_appearance->preview) ||
                    std::ranges::any_of(weapon.blueprints, [](const auto &b) {
                    return !b.preview;
                });
            }) ||
                std::ranges::any_of(result.appearances, [](const auto &a) {
                return !a.error_code.empty();
            })) {
                result.status = "partial";
            }
            share_options(result);
            // 依赖目录不完整的记录由目录修订触发重试，前端仍统一显示 unresolved。
            row.status = result.error_code == "dependency_index_incomplete" ? result.error_code : result.status;
            row.keys.assign(keys.begin(), keys.end());
            for (const auto &id : ids) {
                if (!storage::identity(id, row.dependencies.emplace_back())) {
                    failure = {"invalid_asset_id", "Invalid assembly dependency"};
                    return false;
                }
            }
            if (!storage::identity(root.asset_id, row.identity) ||
                glz::write<serialization::JsonWriteOptions{}>(result, row.payload)) {
                failure = {"invalid_assembly_index", "Cannot encode assembly browser entry"};
                return false;
            }
            return true;
        }
    }
    bool IndexService::publish_browser(const source::SourceContext &context,
        const database::DefinitionInputs &inputs,
        IDefinitionReader &reader,
        std::span<const asset::AssetRef> targets,
        const RosterProgressSink &progress,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Composition::BrowserSource);
        using Clock = std::chrono::steady_clock;
        const auto types = characters.root_types(context);
        reader.begin_browser();
        std::vector<database::AssemblyPageRow> rows;
        rows.reserve(64);
        auto started = Clock::now();
        double preparation = reader.preparation_ms();
        for (const auto &ref : targets) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!project_browser(
                    ref, std::ranges::contains(types, ref.type_id), reader, rows.emplace_back(), failure, stop)) {
                return false;
            }
            if (rows.size() != 64 && &ref != &targets.back()) {
                continue;
            }
            const auto projected = Clock::now();
            const auto lease = reader.input_lease();
            if (lease && !lease->verify(failure)) {
                return false;
            }
            const auto verified = Clock::now();
            if (!catalog.relations().publish_assembly(inputs, rows, failure, stop)) {
                return false;
            }
            if (progress) {
                const auto ms = [](Clock::duration duration) {
                    return std::chrono::duration<double, std::milli>(duration).count();
                };
                const double native = reader.preparation_ms() - preparation;
                progress({"assembly_rosters",
                    std::format("native_ms={:.1f} project_ms={:.1f} verify_ms={:.1f} write_ms={:.1f}",
                        native,
                        ms(projected - started) - native,
                        ms(verified - projected),
                        ms(Clock::now() - verified)),
                    rows.size(),
                    {}});
            }
            rows.clear();
            started = Clock::now();
            preparation = reader.preparation_ms();
        }
        return true;
    }
    bool IndexService::prepare_rosters(const source::SourceContext &context,
        const catalog::SourceSelection &selection,
        const IndexExecution &execution,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool force) const {
        if (selection.scope == catalog::SourceScope::none ||
            (selection.scope == catalog::SourceScope::selected && selection.paths.empty())) {
            return true;
        }
        const auto character_types = characters.root_types(context);
        catalog::CatalogQuery query;
        query.type_ids = character_types;
        for (const auto &type : weapons.root_types(context)) {
            if (std::ranges::find(query.type_ids, type) == query.type_ids.end()) {
                query.type_ids.push_back(type);
            }
        }
        if (query.type_ids.empty()) {
            return true;
        }
        if (selection.scope == catalog::SourceScope::selected) {
            query.source_paths = selection.paths;
        }
        query.limit = 1000;
        query.include_summary = false;
        query.references_only = true;
        query.missing_roster = !force;
        std::vector<asset::AssetRef> roots;
        database::DefinitionInputs inputs;
        std::string revision;
        {
            // 先释放分页读事务，避免后台逐根发布时长期阻塞 WAL 回收。
            catalog::ReadSession view;
            if (!catalog.read_session(context, view, failure, stop) ||
                !view.definition_revision(revision, inputs, failure)) {
                return false;
            }
            do {
                catalog::CatalogPage page;
                if (!view.query(page, failure, query)) {
                    return false;
                }
                for (auto &entry : page.entries) {
                    roots.push_back(std::move(entry.ref));
                }
                query.cursor = page.next_cursor;
            } while (query.cursor);
        }

        std::map<std::pair<std::string, std::optional<std::string>>, std::vector<asset::AssetRef>> batches;
        for (auto &ref : roots) {
            batches[{ref.source_id, ref.object_key}].push_back(std::move(ref));
        }

        std::uint64_t completed = 0;
        std::mutex progress_mutex;
        const auto publish = [&](const RosterProgress &batch) {
            const std::lock_guard lock(progress_mutex);
            completed += batch.completed;
            if (execution.progress) {
                execution.progress({"assembly_rosters", batch.message, completed, roots.size()});
            }
        };
        if (batches.empty()) {
            return true;
        }
        publish({});
        const auto prepare = [&](const auto &targets, diagnostics::Failure &issue, std::stop_token cancel) {
            const auto opening = std::chrono::steady_clock::now();
            std::unique_ptr<IDefinitionReader> reader;
            if (!definitions.open(context, targets, reader, issue, cancel)) {
                return;
            }
            const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - opening);
            publish({"assembly_rosters", std::format("open_ms={:.1f}", elapsed.count()), 0, {}});
            if (!publish_browser(context, inputs, *reader, targets, publish, issue, cancel) && issue.code.empty()) {
                issue = {"assembly_incomplete", "Assembly source could not be prepared"};
            }
        };
        // 使用已有的来源执行器。大型原生包共享目录、解码和内存额度，限制同时驻留的来源数。
        std::vector<const std::vector<asset::AssetRef> *> order;
        for (const auto &[key, targets] : batches) {
            order.push_back(&targets);
        }
        // 优先启动根多的来源，避免大蓝图集合集中在最后一个工作线程。
        std::ranges::stable_sort(order, std::greater{}, [](const auto *targets) {
            return targets->size();
        });
        auto next = order.begin();
        SourcePreparations work;
        const auto &policy = catalog.memory_budget()->policy();
        work.byte_limit = policy.in_flight;
        work.safe_point = execution.safe_point;
        work.next = [&](std::uint64_t available, SourcePreparation &job) {
            if (next == order.end() || stop.stop_requested()) {
                return PreparationNext::done;
            }
            const auto &targets = **next;
            const auto cost = source_cost(targets.front().source_path, true);
            if (cost > available) {
                return PreparationNext::blocked;
            }
            ++next;
            job.bytes = cost;
            auto issue = std::make_shared<diagnostics::Failure>();
            job.prepare = [&, issue](std::stop_token cancel) {
                prepare(targets, *issue, cancel);
            };
            job.complete = [&, issue](const std::optional<diagnostics::Failure> &dispatch, bool) {
                if (dispatch && issue->code.empty()) {
                    *issue = *dispatch;
                }
                if (!issue->code.empty()) {
                    assets::log_asset_failure(diagnostics::Severity::error,
                        "Composition.Browser",
                        *issue,
                        targets.front(),
                        "assembly source");
                    if (failure.code.empty()) {
                        failure = *issue;
                    }
                }
            };
            return PreparationNext::ready;
        };
        if (execution.prepare_sources) {
            diagnostics::Failure dispatch;
            if (!execution.prepare_sources(work, dispatch, stop) && failure.code.empty()) {
                failure = std::move(dispatch);
            }
        } else {
            for (const auto &[key, targets] : batches) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                prepare(targets, failure, stop);
                if (!failure.code.empty()) {
                    return false;
                }
            }
        }
        if (stop.stop_requested() && failure.code.empty()) {
            failure = diagnostics::cancellation_failure();
        }
        if (failure.code.empty() && completed != roots.size()) {
            failure = {
                "assembly_incomplete", std::format("Published {} of {} assembly roots", completed, roots.size())};
        }
        return failure.code.empty();
    }
}

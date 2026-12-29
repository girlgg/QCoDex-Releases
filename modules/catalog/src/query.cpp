#include <qcodex/measurement/scope.hpp>
#include "catalog_state.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/names/service.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <set>

namespace qcodex::catalog {
    namespace {
        bool signature(const catalog::CatalogQuery &query,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) {
            io::FieldWriter value;
            value.text(query.text);
            value.flag(query.missing_roster);
            value.flag(query.hide_empty_assemblies);
            value.text(query.assembly_name_language);
            value.number(query.character_types.size());
            for (const auto &type : query.character_types) {
                value.text(type);
            }
            value.text(query.source_id);
            value.flag(query.native_key.has_value());
            if (query.native_key) {
                value.text(*query.native_key);
            }
            value.flag(query.include_source_subdirectories);
            value.flag(query.unit_key.has_value());
            if (query.unit_key) {
                value.text(*query.unit_key);
            }
            value.text(query.domain);
            std::string path;
            if (!io::encode_path(query.source_directory, path, operation_failure)) {
                return false;
            }
            value.text(path);
            value.number(query.source_paths.size());
            for (const auto &source : query.source_paths) {
                if (!io::encode_path(io::path_key(source), path, operation_failure)) {
                    return false;
                }
                value.text(path);
            }
            value.number(query.excluded_source_paths.size());
            for (const auto &source : query.excluded_source_paths) {
                if (!io::encode_path(io::path_key(source), path, operation_failure)) {
                    return false;
                }
                value.text(path);
            }
            for (const auto &type : query.type_ids) {
                value.text(type);
            }
            value.number(query.limit);
            value.flag(query.name_key.has_value());
            if (query.name_key) {
                value.text(query.name_key->domain);
                value.text(query.name_key->key);
                value.number(query.name_key->bit_width);
            }
            std::string hash_value;
            if (!crypto::sha256(std::as_bytes(std::span(value.bytes)), hash_value, operation_failure)) {
                return false;
            }
            operation_output = std::move(hash_value);
            return true;
        }
        std::string cursor(std::uint64_t generation,
            database::Id version,
            database::Id dictionary,
            std::string_view signature,
            std::uint64_t offset,
            database::AssetPosition position = {},
            bool reverse = false) {
            io::FieldWriter fields;
            fields.number(generation);
            fields.number(version);
            fields.number(dictionary);
            fields.text(signature);
            fields.number(offset);
            fields.number(position.file);
            fields.number(position.ordinal);
            fields.flag(reverse);
            return fields.token();
        }
    } // namespace
    struct ReadSession::Impl {
        database::ReadSession view;
        const assets::SourceService &sources;
        source::SourceContext context;
        database::Version version;
        database::Id dictionary = 0;
        std::shared_ptr<CatalogState> state;
        std::stop_token stop;
        std::shared_ptr<const CatalogState::DisplayNames> display_names;
        std::uint64_t dictionary_generation = 0;
        bool dictionary_ready = false;
        std::uint64_t display_revision = 0;
        const std::string catalog_identity;
        std::uint64_t query_generation = 0;
        mutable std::map<std::string, database::Id> source_files;
        mutable bool sources_mapped = false;
        mutable std::map<std::string, std::uint64_t> summaries;
        mutable std::optional<std::vector<std::pair<std::string, std::uint64_t>>> type_counts;
        mutable std::optional<CatalogStatus> status;
        std::shared_ptr<const CatalogState::Scan> scan;
        void name(CatalogEntry &value) const {
            const auto found = display_names->find(value.ref.asset_id);
            if (found != display_names->end() && found->second.entry.asset == value.ref &&
                found->second.inputs.catalog_revision == version.catalog_revision &&
                found->second.inputs.dictionary == dictionary &&
                found->second.inputs.dictionary_generation == dictionary_generation) {
                const source::SourceContext *member = nullptr;
                asset::SourceAdapterDescription description;
                diagnostics::Failure issue;
                if (!sources.context(context, value.ref, member, issue, stop) ||
                    !sources.descriptor(*member, description, issue) ||
                    description.display_name_reader_revision != found->second.reader_revision) {
                    return;
                }
                value.display_names = found->second.entry.names;
                const auto &names = *value.display_names;
                value.name = names.internal_name.empty() ? value.name : names.internal_name;
            }
        }
        bool directory_filter(database::AssetQuery &query,
            const std::filesystem::path &path,
            bool recursive,
            diagnostics::Failure &operation_failure) const {
            if (!path.empty()) {
                std::string directory;
                if (!io::encode_path(detail::relative(path, version.root), directory, operation_failure)) {
                    return false;
                }
                if (directory == ".") {
                    directory.clear();
                }
                if (!directory.empty()) {
                    directory += '\\';
                }
                if (recursive) {
                    query.path_prefix = std::move(directory);
                } else {
                    query.directory = std::move(directory);
                }
            }
            return true;
        }
        bool scope(database::AssetQuery &query, diagnostics::Failure &failure) const {
            if (context.members.empty()) {
                const auto relative = detail::relative(context.asset_root, version.root);
                if (!relative.empty() && relative != L".") {
                    if (*relative.begin() == L"..") {
                        query.files = std::vector<database::Id>{};
                    } else if (!io::encode_path(relative, query.path_prefix, failure)) {
                        return false;
                    } else {
                        query.path_prefix += '\\';
                    }
                }
            }
            return true;
        }
        Impl(database::ReadSession v,
            const assets::SourceService &s,
            source::SourceContext c,
            database::Version ver,
            database::Id d,
            std::uint64_t dictionary_generation,
            bool dictionary_ready,
            std::shared_ptr<CatalogState> st,
            std::stop_token token,
            std::uint64_t generation,
            std::string catalog_identity)
            : view(std::move(v)), sources(s), context(std::move(c)), version(std::move(ver)), dictionary(d),
              state(std::move(st)), stop(token), dictionary_generation(dictionary_generation),
              dictionary_ready(dictionary_ready), catalog_identity(std::move(catalog_identity)),
              query_generation(generation) {
            const std::lock_guard lock(state->mutex);
            if (const auto found = state->scans.find(this->catalog_identity);
                found != state->scans.end() && found->second->matches(version, context)) {
                scan = found->second;
            }
            display_names = state->display_names;
            display_revision = state->display_revision;
            if (state->type_counts && state->type_counts->version == version.id &&
                state->type_counts->view == view.view_id()) {
                type_counts = state->type_counts->values;
            }
        }
    };
    ReadSession::ReadSession() = default;
    ReadSession::ReadSession(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {}
    ReadSession::~ReadSession() = default;
    const std::filesystem::path &ReadSession::installation_root() const {
        return impl->version.root;
    }
    ReadSession::ReadSession(ReadSession &&) noexcept = default;
    ReadSession &ReadSession::operator=(ReadSession &&) noexcept = default;
    const database::ReferenceRepository &Service::relations() const {
        return database.references();
    }
    Service::Service(database::Database &database,
        std::filesystem::path staging,
        const sources::ResourceService &formats,
        const assets::SourceService &sources,
        const names::DictionaryService &names,
        std::shared_ptr<cache::ICache> memory)
        : database(database), state(std::make_shared<CatalogState>()), root(std::move(staging)), formats(formats),
          source_service(sources), names(names), memory(std::move(memory)) {}
    bool Service::initialize(diagnostics::Failure &failure) {
        std::error_code error;
        std::filesystem::create_directories(root, error);
        if (error) {
            failure = {"catalog_io", io::error_message(error)};
            return false;
        }
        return true;
    }
    const asset::DomainDeclaration *Service::domain(const source::SourceContext &context, std::string_view type) const {
        return source_service.domain(context, type);
    }
    bool ReadSession::reference_revision(std::string &output, diagnostics::Failure &failure) const {
        if (impl->stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        io::FieldWriter fields;
        fields.number(impl->state->instance_id);
        fields.number(impl->version.id);
        fields.number(impl->version.catalog_revision);
        fields.text(io::path_scope(impl->context.asset_root));
        fields.flag(impl->context.members.empty());
        output.assign(fields.bytes.begin(), fields.bytes.end());
        return true;
    }
    bool ReadSession::dictionary_state(names::SnapshotState &output, diagnostics::Failure &failure) const {
        names::Snapshot snapshot;
        if (!impl->view.lookup(impl->dictionary, {"asset", {}}, snapshot, failure)) {
            return false;
        }
        output = static_cast<const names::SnapshotState &>(snapshot);
        return true;
    }
    bool ReadSession::definition_revision(
        std::string &output, database::DefinitionInputs &inputs, diagnostics::Failure &failure) const {
        return definition_revision(output, inputs, failure, true);
    }
    bool ReadSession::native_definition_revision(
        std::string &output, database::DefinitionInputs &inputs, diagnostics::Failure &failure) const {
        return definition_revision(output, inputs, failure, false);
    }
    bool ReadSession::definition_revision(std::string &output,
        database::DefinitionInputs &inputs,
        diagnostics::Failure &failure,
        bool with_dictionary) const {
        inputs = {impl->version.id,
            with_dictionary ? impl->dictionary : 0,
            impl->version.catalog_revision,
            with_dictionary ? impl->dictionary_generation : 0};
        io::FieldWriter fields;
        fields.number(impl->version.id);
        fields.number(impl->version.catalog_revision);
        fields.number(inputs.dictionary);
        fields.number(inputs.dictionary_generation);
        fields.flag(with_dictionary && impl->dictionary_ready);
        fields.text(detail::text_encoding_key(impl->context));
        asset::SourceAdapterDescription description;
        if (!impl->sources.descriptor(impl->context, description, failure)) {
            return false;
        }
        fields.text(description.display_name_reader_revision);
        return crypto::sha256(std::as_bytes(std::span(fields.bytes)), output, failure);
    }
    bool Service::read_session(const source::SourceContext &context,
        ReadSession &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        const std::lock_guard names_guard(state->names_view_mutex);
        database::ReadSession view;
        if (!database.read(view, operation_failure, stop)) {
            return false;
        }
        database::Version version_input_value;
        if (!detail::version(view, context, version_input_value, operation_failure)) {
            return false;
        }
        auto version = std::move(version_input_value);
        std::string catalog_identity;
        if (!detail::catalog_id(version, catalog_identity, operation_failure)) {
            return false;
        }
        std::uint64_t dictionary_source;
        if (!names.selected_source_id(view, dictionary_source, operation_failure)) {
            return false;
        }
        names::Snapshot snapshot;
        if (!view.lookup(dictionary_source, {"asset", {}}, snapshot, operation_failure)) {
            return false;
        }
        io::FieldWriter epoch;
        {
            const std::lock_guard lock(state->mutex);
            if (!state->instance_id) {
                state->instance_id = view.view_id();
            }
            epoch.number(state->instance_id);
            epoch.number(state->display_revision);
        }
        epoch.number(version.id);
        epoch.number(version.catalog_revision);
        epoch.number(version.names_revision);
        epoch.number(dictionary_source);
        epoch.number(snapshot.identity.generation);
        epoch.flag(snapshot.ready);
        std::string hash;
        if (!crypto::sha256(std::as_bytes(std::span(epoch.bytes)), hash, operation_failure)) {
            return false;
        }
        std::uint64_t generation = 0;
        std::from_chars(hash.data(), hash.data() + 16, generation, 16);
        generation &= INT64_MAX;
        operation_output = std::move(ReadSession(std::make_unique<ReadSession::Impl>(std::move(view),
            source_service,
            context,
            std::move(version),
            dictionary_source,
            snapshot.identity.generation,
            snapshot.ready,
            state,
            stop,
            generation,
            std::move(catalog_identity))));
        return true;
    }
    bool ReadSession::query(catalog::CatalogPage &operation_output,
        diagnostics::Failure &operation_failure,
        const catalog::CatalogQuery &request) const {
        const auto started = std::chrono::steady_clock::now();
        if (!request.limit || request.limit > 1000) {
            operation_failure = diagnostics::Failure{"invalid_query", "Catalog page size must be between 1 and 1000"};
            return false;
        }
        auto &session = *impl;
        catalog::CatalogPage result;
        result.page_size = request.limit;
        result.status.generation = session.query_generation;
        result.status.catalog_id = session.catalog_identity;
        if (request.include_summary) {
            if (!session.status) {
                CatalogStatus status;
                if (!detail::status(
                        session.view, session.version, session.context, session.sources, status, operation_failure)) {
                    return false;
                }
                session.status = std::move(status);
            }
            result.status = *session.status;
            if (session.scan) {
                const auto &proof = session.scan->status;
                result.status.full_scan = proof.full_scan;
                result.status.complete = proof.complete;
                result.status.source_errors = proof.source_errors;
                result.status.freshness = proof.freshness;
            }
        }
        result.status.generation = session.query_generation;
        if (!request.references_only) {
            names::Snapshot dictionary;
            if (!session.view.lookup(session.dictionary, {"asset", {}}, dictionary, operation_failure)) {
                return false;
            }
            result.name_dictionary = static_cast<const names::SnapshotState &>(dictionary);
        }
        database::AssetQuery query;
        query.version = session.version.id;
        query.dictionary_source = session.dictionary;
        query.text = request.text;
        query.unit_key = request.unit_key;
        query.limit = request.limit;
        if (!database::parse_search(request.text, query.expression, operation_failure)) {
            return false;
        }
        query.text.clear();
        for (auto &node : query.expression) {
            if (node.kind != database::SearchNode::Kind::term || node.quoted) {
                continue;
            }
            database::AssetQuery leaf;
            if (node.text.starts_with("asset:")) {
                std::vector<std::uint8_t> identity_input_value;
                if (!detail::unhex(std::string_view(node.text).substr(6), identity_input_value, operation_failure)) {
                    return false;
                }
                auto identity = std::move(identity_input_value);
                leaf.identity = std::move(identity);
            } else if (!node.text.empty()) {
                std::string_view raw = node.text, type;
                const auto split = raw.rfind('_');
                if (split != std::string_view::npos) {
                    type = raw.substr(0, split);
                    raw.remove_prefix(split + 1);
                }
                const auto original = raw;
                if (raw.starts_with("0x") || raw.starts_with("0X")) {
                    raw.remove_prefix(2);
                }
                std::uint64_t hash = 0;
                const auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), hash, 16);
                if (!raw.empty() && raw.size() <= 16 && (original.size() != raw.size() || raw.size() == 16) &&
                    parsed.ec == std::errc{} && parsed.ptr == raw.data() + raw.size()) {
                    leaf.native_hash = std::format("{:016x}", hash);
                    if (!type.empty()) {
                        std::vector<asset::SourceTypeCount> declared;
                        if (!session.context.identity.provider_id.empty()) {
                            std::vector<asset::SourceTypeCount> declared_input_value;
                            if (!session.sources.declared_types(
                                    session.context, declared_input_value, operation_failure)) {
                                return false;
                            }
                            declared = std::move(declared_input_value);
                        }
                        std::vector<std::string> types;
                        for (const auto &value : declared) {
                            if ((_stricmp(value.display_name.c_str(), std::string(type).c_str()) == 0 ||
                                    (value.native_name &&
                                        _stricmp(value.native_name->c_str(), std::string(type).c_str()) == 0))) {
                                types.push_back(value.type_id);
                            }
                        }
                        if (types.empty()) {
                            leaf.files = std::vector<database::Id>{};
                        }
                        leaf.type_ids = std::move(types);
                    }
                }
            }
            node.native_hash = std::move(leaf.native_hash);
            node.identity = std::move(leaf.identity);
            if (node.native_hash) {
                std::uint64_t raw = 0;
                std::from_chars(node.native_hash->data(), node.native_hash->data() + node.native_hash->size(), raw, 16);
                if (raw <= INT64_MAX) {
                    node.name_key = raw;
                }
            }
            if (leaf.files && leaf.files->empty()) {
                node.impossible = true;
            }
            node.type_ids = std::move(leaf.type_ids);
        }
        // 单叶键查询继续使用原有索引路径；组合表达式保留叶子各自的语义。
        if (query.expression.size() == 1) {
            const auto &node = query.expression.front();
            if (node.native_hash || node.identity) {
                query.native_hash = node.native_hash;
                query.identity = node.identity;
                if (node.impossible) {
                    query.files = std::vector<database::Id>{};
                }
                if (!node.type_ids.empty()) {
                    query.type_ids = node.type_ids;
                }
                query.text.clear();
                query.expression.clear();
            }
        }
        if (!request.domain.empty()) {
            std::vector<asset::SourceTypeCount> declared;
            if (!session.context.identity.provider_id.empty()) {
                std::vector<asset::SourceTypeCount> declared_input_value;
                if (!session.sources.declared_types(session.context, declared_input_value, operation_failure)) {
                    return false;
                }
                declared = std::move(declared_input_value);
            }
            std::vector<std::string> allowed;
            for (const auto &type : declared) {
                if (const auto *domain = session.sources.domain(session.context, type.type_id); domain &&
                    domain->id == request.domain &&
                    (query.type_ids.empty() ||
                        std::ranges::find(query.type_ids, type.type_id) != query.type_ids.end())) {
                    allowed.push_back(type.type_id);
                }
            }
            if (allowed.empty()) {
                query.files = std::vector<database::Id>{};
            }
            query.type_ids = std::move(allowed);
        }
        if (request.name_key) {
            std::uint64_t key = 0;
            std::string_view digits = request.name_key->key;
            if (digits.starts_with("0x")) {
                digits.remove_prefix(2);
            }
            const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), key, 16);
            if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size() || key > INT64_MAX) {
                operation_failure =
                    diagnostics::Failure{"invalid_query", "Name filter requires a normalized 63 bit key"};
                return false;
            }
            query.key_domain = request.name_key->domain;
            query.name_key = key;
        }
        query.native_key = request.native_key;
        if (!session.scope(query, operation_failure)) {
            return false;
        }
        if (!session.directory_filter(
                query, request.source_directory, request.include_source_subdirectories, operation_failure)) {
            return false;
        }
        if (!request.source_paths.empty()) {
            query.relative_paths.emplace();
            for (const auto &path : request.source_paths) {
                std::string relative;
                if (!io::encode_path(detail::relative(path, session.version.root), relative, operation_failure)) {
                    return false;
                }
                query.relative_paths->push_back(std::move(relative));
            }
        }
        for (const auto &path : request.excluded_source_paths) {
            std::string relative;
            if (!io::encode_path(detail::relative(path, session.version.root), relative, operation_failure)) {
                return false;
            }
            query.excluded_relative_paths.push_back(std::move(relative));
        }
        std::string sig;
        const auto ensure_signature = [&] {
            if (sig.empty()) {
                if (!signature(request, sig, operation_failure)) {
                    return false;
                }
                sig += ":" + std::to_string(session.display_revision);
            }
            return true;
        };
        const bool cache_count = !request.references_only || request.count_only;
        if ((cache_count || request.cursor) && !ensure_signature()) {
            return false;
        }
        if (request.cursor) {
            std::vector<std::uint8_t> bytes;
            if (!io::decode_field_token(*request.cursor, bytes, operation_failure)) {
                return false;
            }
            io::FieldReader fields(bytes);
            std::uint64_t generation;
            if (!fields.number(generation, operation_failure)) {
                return false;
            }
            std::uint64_t version;
            if (!fields.number(version, operation_failure)) {
                return false;
            }
            std::uint64_t dictionary;
            if (!fields.number(dictionary, operation_failure)) {
                return false;
            }
            std::string filter;
            if (!fields.text(filter, operation_failure)) {
                return false;
            }
            std::uint64_t offset;
            if (!fields.number(offset, operation_failure)) {
                return false;
            }
            database::AssetPosition position;
            if (!fields.number(position.file, operation_failure) ||
                !fields.number(position.ordinal, operation_failure) || !fields.flag(query.reverse, operation_failure) ||
                !fields.finish(operation_failure)) {
                return false;
            }
            if (position.file) {
                query.position = position;
            }
            if (generation != session.query_generation || version != session.version.id ||
                dictionary != session.dictionary || filter != sig) {
                operation_failure =
                    diagnostics::Failure{"stale_cursor", "Catalog or names changed; reload the first page"};
                return false;
            }
            query.offset = offset;
        }
        if (!request.source_id.empty() && query.position) {
            database::File file;
            std::string source;
            if (!session.view.file(query.position->file, file, operation_failure) ||
                !detail::digest({session.catalog_identity, file.relative_path}, source, operation_failure)) {
                return false;
            }
            if (file.version != session.version.id || source != request.source_id) {
                operation_failure = {"stale_cursor", "Cursor source does not match the query"};
                return false;
            }
            query.file = file.id;
        } else if (!request.source_id.empty()) {
            if (!session.sources_mapped) {
                std::vector<database::File> files;
                if (!session.view.files(session.version.id, files, operation_failure)) {
                    return false;
                }
                for (const auto &file : files) {
                    std::string id;
                    if (!detail::digest({session.catalog_identity, file.relative_path}, id, operation_failure)) {
                        return false;
                    }
                    session.source_files.emplace(std::move(id), file.id);
                }
                session.sources_mapped = true;
            }
            const auto found = session.source_files.find(request.source_id);
            query.file = found == session.source_files.end() ? 0 : found->second;
        }
        std::optional<std::vector<std::pair<std::string, std::uint64_t>>> matching_types;
        std::optional<std::uint64_t> matching_count;
        if (request.include_matching_types && !request.count_only) {
            auto scope = request;
            scope.type_ids.clear();
            scope.limit = 1;
            std::string scope_signature;
            if (!signature(scope, scope_signature, operation_failure)) {
                return false;
            }
            auto key = std::to_string(session.query_generation) + ":" + scope_signature + ":" + query.path_prefix +
                (query.files ? ":empty" : "");
            {
                const std::lock_guard lock(session.state->mutex);
                const auto &cached = session.state->matching_type_counts;
                if (cached && cached->key == key) {
                    matching_types = cached->values;
                }
            }
            if (!matching_types) {
                auto type_query = query;
                type_query.position.reset();
                type_query.offset = 0;
                type_query.count_by_type = type_query.count_only = true;
                database::AssetPage counts;
                if (!session.view.query(type_query, counts, operation_failure)) {
                    return false;
                }
                matching_types = std::move(counts.type_counts);
                const std::lock_guard lock(session.state->mutex);
                session.state->matching_type_counts = CatalogState::MatchingTypeCounts{std::move(key), *matching_types};
            }
            matching_count = 0;
            for (const auto &[type, count] : *matching_types) {
                if (request.type_ids.empty() || std::ranges::find(request.type_ids, type) != request.type_ids.end()) {
                    *matching_count += count;
                }
            }
        }
        if (!request.type_ids.empty()) {
            if (query.type_ids.empty()) {
                query.type_ids = request.type_ids;
            } else {
                std::erase_if(query.type_ids, [&](const auto &type) {
                    return std::ranges::find(request.type_ids, type) == request.type_ids.end();
                });
                if (query.type_ids.empty()) {
                    query.files = std::vector<database::Id>{};
                }
            }
        }
        database::AssetPage page;
        std::string count_key;
        if (cache_count) {
            count_key = std::to_string(session.query_generation) + ":" + sig + ":" + query.path_prefix;
            const std::lock_guard lock(session.state->mutex);
            if (const auto found = session.state->query_counts.find(count_key);
                found != session.state->query_counts.end()) {
                session.summaries[sig] = found->second;
            }
        }
        const auto summary = cache_count ? session.summaries.find(sig) : session.summaries.end();
        query.summarize = cache_count && !matching_count && (query.expression.empty() || request.count_only) &&
            summary == session.summaries.end();
        if (matching_count) {
            query.known_matches = *matching_count;
        } else if (summary != session.summaries.end()) {
            query.known_matches = summary->second;
        }
        query.count_only = request.count_only;
        query.include_details = !request.references_only;
        query.missing_roster = request.missing_roster;
        query.hide_empty_assemblies = request.hide_empty_assemblies;
        if (request.domain == "assembly") {
            // 组装按名称命中分组后，原文件位置不再是全序游标。使用同代次的绝对行偏移。
            query.character_types = request.character_types;
            query.assembly_name_language =
                request.assembly_name_language.empty() ? "zh-CN" : request.assembly_name_language;
            query.position.reset();
            query.reverse = false;
        }
        if (request.count_only && summary != session.summaries.end()) {
            result.matched = summary->second;
            result.query_ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            operation_output = std::move(result);
            return true;
        }
        if (matching_count != 0 && !session.view.query(query, page, operation_failure)) {
            return false;
        }
        if (matching_count) {
            page.matched = *matching_count;
            page.matched_exact = true;
        }
        if (page.matched_exact && cache_count) {
            session.summaries.emplace(sig, page.matched);
            const std::lock_guard lock(session.state->mutex);
            if (session.state->query_counts.size() >= 128) {
                session.state->query_counts.erase(session.state->query_counts.begin());
            }
            session.state->query_counts[count_key] = page.matched;
        } else if (summary != session.summaries.end()) {
            page.matched = summary->second;
            page.matched_exact = true;
        }
        result.matched = page.matched;
        result.matched_exact = page.matched_exact;
        if (request.count_only) {
            result.query_ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
            operation_output = std::move(result);
            return true;
        }
        result.page_number = static_cast<std::uint32_t>(query.offset / request.limit + 1);
        if (request.include_summary) {
            if (!session.type_counts) {
                std::vector<std::pair<std::string, std::uint64_t>> counts;
                if (!session.view.type_counts(session.version.id, counts, operation_failure)) {
                    return false;
                }
                session.type_counts = std::move(counts);
                const std::lock_guard lock(session.state->mutex);
                session.state->type_counts =
                    CatalogState::TypeCounts{session.version.id, session.view.view_id(), *session.type_counts};
            }
        }
        if (matching_types || request.include_summary) {
            std::vector<asset::SourceTypeCount> declared;
            if (!session.context.identity.provider_id.empty()) {
                std::vector<asset::SourceTypeCount> declared_input_value;
                if (!session.sources.declared_types(session.context, declared_input_value, operation_failure)) {
                    return false;
                }
                declared = std::move(declared_input_value);
            }
            const auto describe = [&](const auto &counts, auto &types) {
                for (const auto &[type, count] : counts) {
                    if (!request.domain.empty()) {
                        const auto *domain = session.sources.domain(session.context, type);
                        if (!domain || domain->id != request.domain) {
                            continue;
                        }
                    }
                    const auto found = std::ranges::find(declared, type, &asset::SourceTypeCount::type_id);
                    types.push_back(found == declared.end() ? asset::SourceTypeCount{type, "", {}, type} : *found);
                    types.back().declared_slots = count;
                }
            };
            if (request.include_summary) {
                describe(*session.type_counts, result.types);
            }
            if (matching_types) {
                describe(*matching_types, result.matching_types);
            }
        }
        for (const auto &stored : page.assets) {
            catalog::CatalogEntry value_input_value;
            if (!detail::entry(stored,
                    session.sources,
                    session.context,
                    value_input_value,
                    operation_failure,
                    request.references_only)) {
                return false;
            }
            auto value = std::move(value_input_value);
            if (!request.references_only) {
                session.name(value);
            }
            value.assembly_sources = stored.assembly_sources;
            result.entries.push_back(std::move(value));
        }
        const bool next_page = page.matched_exact ? query.offset + result.entries.size() < result.matched
            : query.reverse                       ? true
                                                  : page.has_more;
        if (((!page.assets.empty() && next_page) || query.offset) && !ensure_signature()) {
            return false;
        }
        if (!page.assets.empty() && next_page) {
            result.next_cursor = cursor(session.query_generation,
                session.version.id,
                session.dictionary,
                sig,
                query.offset + result.entries.size(),
                {page.assets.back().file, page.assets.back().ordinal});
        }
        if (query.offset) {
            result.previous_cursor = cursor(session.query_generation,
                session.version.id,
                session.dictionary,
                sig,
                query.offset > request.limit ? query.offset - request.limit : 0,
                page.assets.empty() ? database::AssetPosition{}
                                    : database::AssetPosition{page.assets.front().file, page.assets.front().ordinal},
                true);
        }
        result.query_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        operation_output = std::move(result);
        return true;
    }
    bool ReadSession::source_status(std::vector<CatalogSource> &output, diagnostics::Failure &operation_failure) const {
        std::vector<database::File> files;
        if (!impl->view.files(impl->version.id, files, operation_failure)) {
            return false;
        }
        std::vector<CatalogSource> result;
        std::vector<std::pair<database::Id, std::uint64_t>> counts;
        if (!impl->view.object_counts(impl->version.id, counts, operation_failure)) {
            return false;
        }
        const std::map<database::Id, std::uint64_t> objects(counts.begin(), counts.end());
        const auto &catalog = impl->catalog_identity;
        for (const auto &file : files) {
            std::string id_input_value;
            if (!detail::digest({catalog, file.relative_path}, id_input_value, operation_failure)) {
                return false;
            }
            auto id = std::move(id_input_value);
            std::filesystem::path relative;
            if (!io::decode_path(file.relative_path, relative, operation_failure)) {
                return false;
            }
            std::string name;
            if (!io::encode_path(relative.filename(), name, operation_failure)) {
                return false;
            }
            catalog::CatalogSource source;
            source.id = std::move(id);
            source.name = std::move(name);
            source.path = impl->version.root / relative;
            source.state = "ready";
            if (const auto found = objects.find(file.id); found != objects.end()) {
                source.objects = found->second;
            }
            result.push_back(std::move(source));
        }
        std::vector<CatalogFailure> failures;
        if (impl->scan) {
            failures = impl->scan->failures;
        }
        for (const auto &failed : failures) {
            bool represented = false;
            for (auto &source : result) {
                const auto relative = detail::relative(source.path, failed.path);
                if (!relative.empty() && *relative.begin() != L"..") {
                    source.state = "failed";
                    source.error_code = failed.failure.code;
                    source.error_message = failed.failure.message;
                    represented = true;
                }
            }
            if (!represented) {
                CatalogSource unavailable;
                unavailable.path = failed.path;
                std::string relative;
                if (!io::encode_path(failed.path.filename(), unavailable.name, operation_failure) ||
                    !io::encode_path(detail::relative(failed.path, impl->version.root), relative, operation_failure) ||
                    !detail::digest({catalog, relative}, unavailable.id, operation_failure)) {
                    return false;
                }
                unavailable.state = "failed";
                unavailable.error_code = failed.failure.code;
                unavailable.error_message = failed.failure.message;
                result.push_back(std::move(unavailable));
            }
        }
        output = std::move(result);
        return true;
    }
    bool Service::source_status(const source::SourceContext &context,
        std::vector<CatalogSource> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        ReadSession session;
        return read_session(context, session, failure, stop) && session.source_status(output, failure);
    }
    bool ReadSession::asset_labels(std::map<std::string, std::string> &labels, diagnostics::Failure &failure) const {
        auto next = labels.begin();
        while (next != labels.end()) {
            database::AssetQuery query;
            query.version = impl->version.id;
            query.dictionary_source = impl->dictionary;
            query.identities.emplace();
            query.limit = 256;
            query.summarize = false;
            while (next != labels.end() && query.identities->size() < query.limit) {
                if (!detail::unhex(next->first, query.identities->emplace_back(), failure)) {
                    return false;
                }
                ++next;
            }
            database::AssetPage page;
            if (!impl->scope(query, failure) || !impl->view.query(query, page, failure)) {
                return false;
            }
            for (const auto &stored : page.assets) {
                CatalogEntry entry;
                if (!detail::entry(stored, impl->sources, impl->context, entry, failure)) {
                    return false;
                }
                impl->name(entry);
                if (const auto found = labels.find(entry.ref.asset_id); found != labels.end()) {
                    found->second = std::move(entry.name);
                }
            }
        }
        return true;
    }
    bool ReadSession::reference_batch(std::span<const asset::AssetRef> batch,
        std::map<std::string, std::pair<asset::AssetRef, std::uint64_t>> &current,
        diagnostics::Failure &failure) const {
        database::AssetQuery query;
        query.version = impl->version.id;
        query.identities.emplace();
        query.limit = 256;
        query.include_details = false;
        query.summarize = false;
        for (const auto &dependency : batch) {
            if (impl->context.members.empty() && impl->context.identity != dependency.identity) {
                failure = {"source_changed", "Catalog dependency source identity changed during reading"};
                return false;
            }
            if (!detail::unhex(dependency.asset_id, query.identities->emplace_back(), failure)) {
                return false;
            }
        }
        database::AssetPage page;
        if (!impl->scope(query, failure) || !impl->view.query(query, page, failure)) {
            return false;
        }
        for (const auto &stored : page.assets) {
            CatalogEntry entry;
            if (!detail::entry(stored, impl->sources, impl->context, entry, failure, true)) {
                return false;
            }
            auto id = entry.ref.asset_id;
            if (!current.try_emplace(std::move(id), std::move(entry.ref), stored.file).second) {
                failure = {"source_changed", "Catalog dependency identity has more than one current occurrence"};
                return false;
            }
        }
        if (page.has_more) {
            failure = {"source_changed", "Catalog dependency identity has more than one current occurrence"};
            return false;
        }
        for (const auto &dependency : batch) {
            const auto match = current.find(dependency.asset_id);
            if (match == current.end()) {
                failure = {"asset_not_found", "Asset does not belong to this resource collection"};
                return false;
            }
            if (match->second.first != dependency) {
                failure = {"source_changed", "Catalog dependency occurrence changed during reading"};
                return false;
            }
        }
        return true;
    }
    bool ReadSession::verify_references(std::span<const asset::AssetRef> batch, diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Catalog::BatchReferences);
        while (!batch.empty()) {
            const auto part = batch.first(std::min<std::size_t>(batch.size(), 256));
            std::map<std::string, std::pair<asset::AssetRef, database::Id>> current;
            QCODEX_MEASURE_QUEUE(Catalog::ReferenceBatchSize, part.size());
            if (!reference_batch(part, current, failure)) {
                return false;
            }
            batch = batch.subspan(part.size());
        }
        return true;
    }
    bool ReadSession::reference(std::string_view id, asset::AssetRef &output, diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Catalog::LocateReference);
        CatalogEntry entry;
        std::uint64_t file = 0;
        if (!locate(id, entry, file, failure, true)) {
            return false;
        }
        output = std::move(entry.ref);
        return true;
    }
    bool ReadSession::asset(
        std::string_view id, catalog::CatalogEntry &operation_output, diagnostics::Failure &operation_failure) const {
        std::uint64_t file = 0;
        return locate(id, operation_output, file, operation_failure);
    }
    bool ReadSession::reference_window(const std::filesystem::path &directory,
        std::string_view type,
        std::string_view domain,
        std::span<const ReferenceKey> keys,
        std::uint32_t limit,
        std::vector<std::vector<asset::AssetRef>> &rows,
        diagnostics::Failure &failure) const {
        QCODEX_MEASURE_SCOPE(Catalog::ReferenceWindow);
        if (keys.empty() || keys.size() > 128 || !limit || limit > 1024 || type.empty() || domain.empty()) {
            failure = {"invalid_query", "Invalid reference window"};
            return false;
        }
        database::AssetQuery query;
        query.version = impl->version.id;
        query.dictionary_source = impl->dictionary;
        query.type_ids.emplace_back(type);
        query.key_domain = domain;
        query.limit = limit;
        query.summarize = false;
        query.include_details = false;
        std::unordered_map<std::uint64_t, std::size_t> positions;
        for (const auto &key : keys) {
            if (key.name > INT64_MAX || !positions.emplace(key.name, query.reference_keys.size()).second) {
                failure = {"invalid_query", "Invalid or duplicate reference key"};
                return false;
            }
            query.reference_keys.emplace_back(key.name, key.native);
        }
        if (!impl->scope(query, failure) || !impl->directory_filter(query, directory, false, failure)) {
            return false;
        }
        database::AssetPage page;
        if (!impl->view.query(query, page, failure)) {
            return false;
        }
        std::vector<std::vector<asset::AssetRef>> result(keys.size());
        std::size_t last = 0;
        for (const auto &item : page.assets) {
            const auto pos = item.name_key ? positions.find(*item.name_key) : positions.end();
            if (pos == positions.end() || pos->second < last) {
                failure = {"invalid_content", "Unexpected reference order"};
                return false;
            }
            last = pos->second;
            CatalogEntry entry;
            if (!detail::entry(item, impl->sources, impl->context, entry, failure, true)) {
                return false;
            }
            result[last].push_back(std::move(entry.ref));
        }
        if (page.has_more) {
            result.resize(last);
        }
        QCODEX_MEASURE_QUEUE(Catalog::WindowFetchedRows, page.assets.size());
        QCODEX_MEASURE_QUEUE(Catalog::WindowCompleteKeys, result.size());
        rows = std::move(result);
        return true;
    }
    bool ReadSession::match_direct_names(const std::filesystem::path &directory,
        std::string_view type,
        std::uint64_t (*hash_name)(std::string_view),
        std::uint64_t key,
        std::vector<std::string> &ids,
        diagnostics::Failure &failure) const {
        const auto relative = detail::relative(directory, impl->version.root);
        database::AssetQuery scope;
        std::string prefix;
        if (!impl->scope(scope, failure) || !io::encode_path(relative, prefix, failure)) {
            return false;
        }
        if (prefix == ".") {
            prefix.clear();
        }
        if (!prefix.empty()) {
            prefix += '\\';
        }
        if (scope.files || !prefix.starts_with(scope.path_prefix) ||
            (!relative.empty() && *relative.begin() == L"..")) {
            failure = {"source_changed", "Direct name lookup outside the selected directory"};
            return false;
        }
        return impl->view.match_direct_names(impl->version.id, prefix, type, hash_name, key, ids, failure);
    }
    bool ReadSession::locate(std::string_view id,
        CatalogEntry &operation_output,
        std::uint64_t &file,
        diagnostics::Failure &operation_failure,
        bool references_only) const {
        std::vector<std::uint8_t> identity_input_value;
        if (!detail::unhex(id, identity_input_value, operation_failure)) {
            return false;
        }
        auto identity = std::move(identity_input_value);
        database::AssetQuery query;
        query.version = impl->version.id;
        query.dictionary_source = impl->dictionary;
        query.identity = std::move(identity);
        query.include_details = !references_only;
        query.limit = 1;
        query.summarize = false;
        if (!impl->scope(query, operation_failure)) {
            return false;
        }
        database::AssetPage page;
        if (!impl->view.query(query, page, operation_failure)) {
            return false;
        }
        if (page.assets.empty()) {
            operation_failure = {"asset_not_found", "Asset does not belong to this resource collection"};
            return false;
        }
        const auto &stored = page.assets.front();
        file = stored.file;
        CatalogEntry entry;
        if (!detail::entry(stored, impl->sources, impl->context, entry, operation_failure, references_only)) {
            return false;
        }
        if (!references_only) {
            impl->name(entry);
        }
        operation_output = std::move(entry);
        return true;
    }
    bool Service::query(const source::SourceContext &context,
        catalog::CatalogPage &operation_output,
        diagnostics::Failure &operation_failure,
        const catalog::CatalogQuery &request,
        std::stop_token stop) const {
        catalog::ReadSession session_input_value;
        if (!read_session(context, session_input_value, operation_failure, stop)) {
            return false;
        }
        auto session = std::move(session_input_value);
        catalog::CatalogPage returned_value_input_value;
        if (!session.query(returned_value_input_value, operation_failure, request)) {
            return false;
        }
        auto returned_value = std::move(returned_value_input_value);
        operation_output = std::move(returned_value);
        return true;
    }
    bool Service::locate_page(const source::SourceContext &context,
        const catalog::CatalogQuery &request,
        std::uint32_t number,
        std::uint64_t generation,
        catalog::CatalogPage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::CatalogProgressSink &progress) const {
        if (!number) {
            operation_failure = diagnostics::Failure{"invalid_query", "Page number must be positive"};
            return false;
        }
        ReadSession session;
        if (!read_session(context, session, operation_failure, stop)) {
            return false;
        }
        // 实时翻页在同一读视图内取得代次和目标页，避免名称发布恰好插入两次查询之间。
        if (!generation) {
            generation = session.impl->query_generation;
        }
        if (session.impl->query_generation != generation) {
            operation_failure = {"stale_cursor", "Catalog changed; reload the first page"};
            return false;
        }
        std::string sig;
        if (!signature(request, sig, operation_failure)) {
            return false;
        }
        sig += ":" + std::to_string(session.impl->display_revision);
        auto scoped = request;
        scoped.cursor = cursor(generation,
            session.impl->version.id,
            session.impl->dictionary,
            sig,
            std::uint64_t(number - 1) * request.limit);
        CatalogPage catalog_value;
        if (!session.query(catalog_value, operation_failure, scoped)) {
            return false;
        }
        operation_output = std::move(catalog_value);
        return true;
    }
    bool Service::check_frozen_source(const source::SourceContext &context,
        const asset::AssetRef &ref,
        std::shared_ptr<const SourceRead> &group,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        CatalogEntry entry;
        if (group && group->sample) {
            const auto &key = *group->sample;
            if (key.identity == ref.identity && key.catalog_id == ref.catalog_id && key.source_id == ref.source_id &&
                key.source_generation == ref.source_generation && key.source_path == ref.source_path &&
                key.source_revision == ref.source_revision && key.source_observation == ref.source_observation &&
                key.adapter_revision == ref.adapter_revision && key.reader_revision == ref.reader_revision) {
                if (!verify_read(context, ref, entry, *group, failure, stop)) {
                    return false;
                }
                asset::SourceCandidate observed;
                if (!source_service.observe(context, ref.source_path, observed, failure, stop)) {
                    return false;
                }
                if (ref.source_observation && ref.source_observation != observed.observation_key) {
                    failure = {"source_changed", "Asset input membership or observation changed"};
                    return false;
                }
                return true;
            }
        }
        auto next = std::make_shared<SourceRead>();
        if (!prepare_read(context, ref, entry, *next, failure, stop)) {
            return false;
        }
        next->sample = ref;
        group = std::move(next);
        return true;
    }
    bool Service::verify_indexed_source(const source::SourceContext &context,
        const asset::AssetRef &ref,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        SourceRead prepared;
        CatalogEntry current;
        return prepare_read(context, ref, current, prepared, failure, stop);
    }
    bool Service::prepare_read(const source::SourceContext &context,
        const asset::AssetRef &ref,
        CatalogEntry &entry,
        SourceRead &prepared,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Catalog::PrepareRead);
        ReadSession session;
        std::uint64_t file = 0;
        if (!read_session(context, session, failure, stop) || !session.locate(ref.asset_id, entry, file, failure)) {
            return false;
        }
        if (entry.ref != ref) {
            failure = {"source_changed", "Catalog occurrence changed before reading"};
            return false;
        }
        if (!session.impl->view.inputs_for_file(file, prepared.inputs, failure) ||
            !session.impl->view.versions(prepared.roots, failure)) {
            return false;
        }
        for (const auto &input : prepared.inputs) {
            const auto root = std::ranges::find(prepared.roots, input.version, &database::Version::id);
            std::filesystem::path relative;
            if (root == prepared.roots.end()) {
                failure = {"source_changed", "Indexed input root was removed"};
                return false;
            }
            if (!io::decode_path(input.relative_path, relative, failure)) {
                return false;
            }
            io::ReadOnlyFile lease;
            if (!io::ReadOnlyFile::open(root->root / relative, lease, failure)) {
                return false;
            }
            const auto &observation = lease.opened_observation();
            if (observation.size != input.size || observation.modified != input.modified_time) {
                failure = {"source_changed", "Input observation changed; refresh its catalog before reading"};
                return false;
            }
            if (!lease.verify(failure)) {
                return false;
            }
            prepared.leases.push_back(std::move(lease));
        }
        asset::SourceCandidate observed;
        if (!source_service.observe(context, ref.source_path, observed, failure, stop)) {
            return false;
        }
        if (ref.source_observation && ref.source_observation != observed.observation_key) {
            failure = {"source_changed", "Asset input membership or observation changed"};
            return false;
        }
        return true;
    }
    bool Service::verify_read(const source::SourceContext &context,
        const asset::AssetRef &ref,
        CatalogEntry &entry,
        const SourceRead &prepared,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Catalog::VerifyRead);
        ReadSession session;
        std::uint64_t file = 0;
        if (!read_session(context, session, failure, stop) || !session.locate(ref.asset_id, entry, file, failure)) {
            return false;
        }
        if (entry.ref != ref) {
            failure = {"source_changed", "Catalog occurrence changed during reading"};
            return false;
        }
        std::vector<database::File> inputs;
        std::vector<database::Version> roots;
        if (!session.impl->view.inputs_for_file(file, inputs, failure) ||
            !session.impl->view.versions(roots, failure)) {
            return false;
        }
        const auto same_input = [](const database::File &a, const database::File &b) {
            return a.id == b.id && a.version == b.version && a.relative_path == b.relative_path && a.size == b.size &&
                a.modified_time == b.modified_time;
        };
        if (!std::ranges::equal(inputs, prepared.inputs, same_input)) {
            failure = {"source_changed", "Indexed dependency members changed during reading"};
            return false;
        }
        for (const auto &input : prepared.inputs) {
            const auto before = std::ranges::find(prepared.roots, input.version, &database::Version::id);
            const auto after = std::ranges::find(roots, input.version, &database::Version::id);
            if (after == roots.end() || before->root != after->root) {
                failure = {"source_changed", "Indexed input root changed during reading"};
                return false;
            }
        }
        for (const auto &lease : prepared.leases) {
            if (!lease.verify(failure)) {
                return false;
            }
        }
        return true;
    }
    bool Service::verify_source_receipt(const source::SourceContext &context,
        const asset::SourceReceipt &receipt,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!receipt.lease) {
            failure = {"invalid_source_receipt", "Source receipt requires a physical input lease"};
            return false;
        }
        SourceRead prepared;
        return verify_receipt(context, receipt, prepared, failure, stop);
    }

    bool Service::verify_receipt(const source::SourceContext &context,
        const asset::SourceReceipt &receipt,
        SourceRead &prepared,
        diagnostics::Failure &failure,
        std::stop_token stop) const {
        QCODEX_MEASURE_SCOPE(Catalog::VerifyReceipt);
        if (!receipt.dependencies.empty()) {
            ReadSession session;
            if (!read_session(context, session, failure, stop)) {
                return false;
            }
            std::vector<database::Version> roots;
            if (!session.impl->view.versions(roots, failure)) {
                return false;
            }
            std::map<database::Id, database::File> inputs;
            std::map<std::filesystem::path, std::optional<std::string>> observations;
            std::set<database::Id> checked_files;
            constexpr std::size_t batch_size = 256;
            for (std::size_t offset = 0; offset < receipt.dependencies.size(); offset += batch_size) {
                const auto batch = std::span(receipt.dependencies)
                                       .subspan(offset, std::min(batch_size, receipt.dependencies.size() - offset));
                std::map<std::string, std::pair<asset::AssetRef, database::Id>> current;
                if (!session.reference_batch(batch, current, failure)) {
                    return false;
                }
                for (const auto &dependency : batch) {
                    const auto match = current.find(dependency.asset_id);
                    const auto key = io::path_key(dependency.source_path);
                    auto [observed, inserted] = observations.try_emplace(key);
                    if (inserted) {
                        asset::SourceCandidate source;
                        if (!source_service.observe(context, dependency.source_path, source, failure, stop)) {
                            return false;
                        }
                        observed->second = std::move(source.observation_key);
                    }
                    if (dependency.source_observation && dependency.source_observation != observed->second) {
                        failure = {"source_changed", "Dependency input membership changed during reading"};
                        return false;
                    }
                    const auto file = match->second.second;
                    if (checked_files.insert(file).second) {
                        std::vector<database::File> members;
                        if (!session.impl->view.inputs_for_file(file, members, failure)) {
                            return false;
                        }
                        for (auto &member : members) {
                            inputs.try_emplace(member.id, std::move(member));
                        }
                    }
                }
            }
            for (const auto &[id, input] : inputs) {
                const auto root = std::ranges::find(roots, input.version, &database::Version::id);
                if (root == roots.end()) {
                    failure = {"source_changed", "Dependency input root was removed"};
                    return false;
                }
                const auto prior = std::ranges::find(prepared.inputs, id, &database::File::id);
                const auto prior_root = std::ranges::find(prepared.roots, input.version, &database::Version::id);
                if (prior != prepared.inputs.end() && prior_root != prepared.roots.end() &&
                    prior_root->root == root->root && prior->size == input.size &&
                    prior->modified_time == input.modified_time && prior->relative_path == input.relative_path) {
                    continue;
                }
                std::filesystem::path relative;
                io::ReadOnlyFile lease;
                if (!io::decode_path(input.relative_path, relative, failure) ||
                    !io::ReadOnlyFile::open(root->root / relative, lease, failure)) {
                    return false;
                }
                if (lease.opened_observation().size != input.size ||
                    lease.opened_observation().modified != input.modified_time) {
                    failure = {"source_changed", "Dependency input observation changed during reading"};
                    return false;
                }
                prepared.leases.push_back(std::move(lease));
            }
        }
        for (const auto &lease : prepared.leases) {
            if (!lease.verify(failure)) {
                return false;
            }
        }
        return receipt.lease->verify(failure);
    }
    bool Service::asset(const source::SourceContext &context,
        std::string_view id,
        catalog::CatalogEntry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        catalog::ReadSession session_input_value;
        if (!read_session(context, session_input_value, operation_failure, stop)) {
            return false;
        }
        auto session = std::move(session_input_value);
        catalog::CatalogEntry entry_input_value;
        if (!session.asset(id, entry_input_value, operation_failure)) {
            return false;
        }
        auto entry = std::move(entry_input_value);
        SourceRead prepared;
        CatalogEntry checked;
        if (!prepare_read(context, entry.ref, checked, prepared, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(entry);
        return true;
    }
    bool ReadSession::sources(catalog::CatalogSources &operation_output,
        diagnostics::Failure &operation_failure,
        const catalog::CatalogSourceQuery &request) const {
        catalog::CatalogSources result;
        catalog::CatalogStatus status_input_value;
        if (!detail::status(
                impl->view, impl->version, impl->context, impl->sources, status_input_value, operation_failure)) {
            return false;
        }
        auto status = std::move(status_input_value);
        result.status = std::move(status);
        std::vector<database::File> files;
        if (!impl->view.files(impl->version.id, files, operation_failure)) {
            return false;
        }
        for (const auto &file : files) {
            if (!request.text.empty() && file.relative_path.find(request.text) == std::string::npos) {
                continue;
            }
            asset::SourceRef source_value;
            if (diagnostics::Failure source_failure;
                !detail::source_ref(impl->view, file, source_value, source_failure)) {
                if (source_failure.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = source_failure;
                    return false;
                }
                continue;
            }
            auto ref = std::move(source_value);
            std::vector<std::pair<std::string, std::uint64_t>> counts;
            if (!impl->view.unit_types(file.id, {}, counts, operation_failure)) {
                return false;
            }
            std::uint64_t assets = 0;
            for (const auto &[type, count] : counts) {
                assets += count;
            }
            result.entries.push_back({std::move(ref), {}, file.relative_path, "ready", assets});
            if (result.entries.size() >= request.limit) {
                break;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool Service::sources(const source::SourceContext &context,
        catalog::CatalogSources &operation_output,
        diagnostics::Failure &operation_failure,
        const catalog::CatalogSourceQuery &request,
        std::stop_token stop) const {
        catalog::ReadSession session_input_value;
        if (!read_session(context, session_input_value, operation_failure, stop)) {
            return false;
        }
        auto session = std::move(session_input_value);
        catalog::CatalogSources returned_value_input_value;
        if (!session.sources(returned_value_input_value, operation_failure, request)) {
            return false;
        }
        auto returned_value = std::move(returned_value_input_value);
        operation_output = std::move(returned_value);
        return true;
    }
    bool Service::objects(const source::SourceContext &context,
        catalog::CatalogObjectPage &operation_output,
        diagnostics::Failure &operation_failure,
        const catalog::CatalogObjectQuery &request,
        std::stop_token stop) const {
        if (!request.limit || request.limit > 1000) {
            operation_failure = diagnostics::Failure{"invalid_query", "Object page size must be between 1 and 1000"};
            return false;
        }
        catalog::ReadSession session;
        if (!read_session(context, session, operation_failure, stop)) {
            return false;
        }
        auto &view = session.impl->view;
        const auto &version = session.impl->version;
        catalog::CatalogObjectPage result;
        if (!detail::status(view, version, context, source_service, result.status, operation_failure)) {
            return false;
        }
        database::SourceObjectQuery query;
        query.version = version.id;
        query.limit = request.limit;
        query.text = request.text;
        query.format = request.format;
        database::AssetQuery scope;
        if (!session.impl->scope(scope, operation_failure)) {
            return false;
        }
        query.files = std::move(scope.files);
        query.path_prefix = std::move(scope.path_prefix);
        std::string catalog;
        if (!detail::catalog_id(version, catalog, operation_failure)) {
            return false;
        }
        if (!request.source_id.empty()) {
            query.file = 0;
            std::vector<database::File> files;
            if (!view.files(version.id, files, operation_failure)) {
                return false;
            }
            for (const auto &file : files) {
                std::string id;
                if (!detail::digest({catalog, file.relative_path}, id, operation_failure)) {
                    return false;
                }
                if (id == request.source_id) {
                    query.file = file.id;
                    break;
                }
            }
        }
        std::uint64_t offset = 0;
        std::string filter;
        if (!detail::digest({request.text, request.source_id, request.format, std::to_string(request.limit)},
                filter,
                operation_failure)) {
            return false;
        }
        if (request.cursor) {
            std::vector<std::uint8_t> bytes;
            if (!io::decode_field_token(*request.cursor, bytes, operation_failure)) {
                return false;
            }
            io::FieldReader cursor(bytes);
            std::uint64_t generation;
            if (!cursor.number(generation, operation_failure)) {
                return false;
            }
            std::string signature;
            if (!cursor.text(signature, operation_failure)) {
                return false;
            }
            std::uint64_t value;
            if (!cursor.number(value, operation_failure)) {
                return false;
            }
            if (!cursor.finish(operation_failure)) {
                return false;
            }

            if (generation != view.view_id() || signature != filter) {
                operation_failure = diagnostics::Failure{"stale_cursor", "Catalog objects changed"};
                return false;
            }
            offset = value;
        }
        query.offset = offset;
        database::SourceObjectPage page;
        if (!view.objects(query, page, operation_failure)) {
            return false;
        }
        result.matched = page.matched;
        std::map<database::Id, std::pair<database::File, asset::SourceRef>> sources;
        for (const auto &object : page.objects) {
            auto found = sources.find(object.file);
            if (found == sources.end()) {
                database::File file;
                asset::SourceRef ref;
                if (!view.file(object.file, file, operation_failure) ||
                    !detail::source_ref(view, file, ref, operation_failure)) {
                    return false;
                }
                found = sources.emplace(object.file, std::pair(std::move(file), std::move(ref))).first;
            }
            const auto &[file, ref] = found->second;
            asset::SourceObject value{
                object.key, object.format, object.ordinal, object.offset, object.size, object.remote_only, {}};
            if (object.ordinal_base) {
                value.content =
                    asset::SourceObjectContent{*object.content_revision, *object.ordinal_base, object.declared_slots};
            }
            std::string id;
            if (!detail::digest({ref.source_id, object.key}, id, operation_failure)) {
                return false;
            }
            result.objects.push_back({std::move(value),
                id,
                ref.source_id,
                file.relative_path,
                object.remote_only ? "remote_only" : "local",
                ref.revision,
                ref.reader_revision,
                ref.path,
                ref.source_generation});
        }
        if (offset + result.objects.size() < result.matched) {
            io::FieldWriter cursor;
            cursor.number(view.view_id());
            cursor.text(filter);
            cursor.number(offset + result.objects.size());
            result.next_cursor = cursor.token();
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::catalog

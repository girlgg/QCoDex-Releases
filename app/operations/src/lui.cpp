#include <qcodex/application/lui.hpp>
#include <qcodex/asset_readers/ff24/lua.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <set>

namespace qcodex::application {
    namespace {
        bool resolve(const catalog::ReadSession &view,
            const LuaRequest &request,
            asset::AssetRef &ref,
            std::string &path,
            diagnostics::Failure &failure) {
            if (!request.module.empty()) {
                return asset_readers::ff24::resolve_lua_module(view, request.module, ref, path, failure);
            }
            catalog::CatalogEntry entry;
            if (!view.asset(request.asset_id, entry, failure)) {
                return false;
            }
            ref = std::move(entry.ref);
            return true;
        }
        bool prepare(const catalog::ReadSession &view,
            const std::shared_ptr<cache::ICache> &cache,
            const source::SourceContext &installation,
            const LuaRequest &request,
            lui::Script &script,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (request.asset_id.empty() == request.module.empty()) {
                failure = {"invalid_arguments", "Specify one LuaFile asset ID or one require module"};
                return false;
            }
            asset::AssetRef ref;
            std::string path;
            if (!resolve(view, request, ref, path, failure)) {
                return false;
            }
            if (request.expected && *request.expected != ref) {
                failure = {"source_changed", "The requested Lua module does not match the selected LuaFile"};
                return false;
            }
            if (!asset_readers::ff24::read_lua(cache, installation, ref, script, failure, stop)) {
                return false;
            }
            script.module_path = std::move(path);
            return true;
        }

        /** @brief 从新视图复核模块命中、来源及租约。只有真实依赖可生成候选。 */
        bool verify(const catalog::ReadSession &view,
            const LuaRequest &request,
            const lui::Session &session,
            std::vector<names::Candidate> &batch,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &calls = session.report().modules;
            auto call = calls.begin();
            std::set<std::pair<std::string, std::string>> seen;
            for (const auto &item : session.modules()) {
                // 只加载入口时没有执行记录。执行期间每次搜索器命中对应一个已加载函数。
                while (call != calls.end() && call->cached) {
                    ++call;
                }
                LuaRequest key = request;
                bool candidate = false;
                if (!calls.empty()) {
                    if (call == calls.end() || !call->completed || call->asset_id != item.asset.asset_id) {
                        failure = {"lua_module_incomplete", "Module initialization incomplete"};
                        return false;
                    }
                    if (call != calls.begin()) {
                        key = {{}, call->request};
                        candidate = !call->initialization && !call->type_lookup;
                    }
                    ++call;
                }
                asset::AssetRef latest;
                std::string path;
                if (!resolve(view, key, latest, path, failure)) {
                    return false;
                }
                if (latest != item.asset || path != item.module_path) {
                    failure = {"source_changed", "LuaFile target changed during loading"};
                    return false;
                }
                if (!item.lease->verify(failure)) {
                    return false;
                }
                if (candidate && seen.emplace(latest.asset_id, path).second) {
                    catalog::CatalogEntry entry;
                    if (!view.asset(latest.asset_id, entry, failure)) {
                        return false;
                    }
                    if (entry.ref != latest) {
                        failure = {"source_changed", "LuaFile reference changed"};
                        return false;
                    }
                    if (entry.normalized_name_key && entry.normalized_name_key->dictionary_key && latest.native_key) {
                        batch.push_back({entry.normalized_name_key->domain,
                            *entry.normalized_name_key->dictionary_key,
                            path,
                            latest.asset_id,
                            latest.source_revision,
                            latest.type_id,
                            *latest.native_key,
                            false});
                    }
                }
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        }
    }

    bool load_lua(const catalog::Service &catalog,
        const std::shared_ptr<cache::ICache> &cache,
        const source::SourceContext &installation,
        const LuaRequest &request,
        std::unique_ptr<lui::Session> &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        catalog::ReadSession view;
        lui::Script script;
        if (!catalog.read_session(installation, view, failure, stop) ||
            !prepare(view, cache, installation, request, script, failure, stop)) {
            return false;
        }
        view = {};
        auto session = std::make_unique<lui::Session>();
        std::vector<names::Candidate> batch;
        if (!session->load(script, failure, stop) || !catalog.read_session(installation, view, failure, stop) ||
            !verify(view, request, *session, batch, failure, stop)) {
            return false;
        }
        output = std::move(session);
        return true;
    }

    namespace {
        bool image_view(const catalog::Service &catalog,
            const source::SourceContext &installation,
            const LuaExecution &document,
            catalog::ReadSession &view,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::string revision;
            if (!catalog.read_session(installation, view, failure, stop) ||
                !view.reference_revision(revision, failure)) {
                return false;
            }
            if (!document.session || document.revision != revision) {
                failure = {"source_changed", "The catalog changed after LUI construction"};
                return false;
            }
            return true;
        }
    }

    bool verify_lui_images(const catalog::Service &catalog,
        const source::SourceContext &installation,
        const LuaExecution &document,
        const LuiImages &images,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        catalog::ReadSession view;
        if (!image_view(catalog, installation, document, view, failure, stop)) {
            return false;
        }
        for (const auto &lease : document.text.leases) {
            if (!lease->verify(failure)) {
                return false;
            }
        }
        for (const auto &module : document.session->modules()) {
            if (!module.lease->verify(failure)) {
                return false;
            }
        }
        for (const auto &[key, item] : images) {
            if (!item.ref) {
                continue;
            }
            asset::AssetRef current;
            if (!asset_readers::ff24::resolve_lui_image(view, key, current, failure)) {
                return false;
            }
            if (current != *item.ref || (item.source && (item.source->asset != current || !item.source->lease))) {
                failure = {"source_changed", "LUI image source changed"};
                return false;
            }
            if (item.source && !item.source->lease->verify(failure)) {
                return false;
            }
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }

    bool read_lui_images(const catalog::Service &catalog,
        const source::SourceContext &installation,
        const LuaExecution &document,
        const lui::WidgetTree &tree,
        LuiImages &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        catalog::ReadSession view;
        if (!image_view(catalog, installation, document, view, failure, stop)) {
            return false;
        }
        LuiImages images;
        std::set<std::uint64_t> visible;
        for (const auto &node : tree.nodes) {
            if (!node.image.key) {
                continue;
            }
            const auto key = *node.image.key;
            if (node.layout.visible || node.image.mask) {
                visible.insert(key);
            }
            auto [it, added] = images.try_emplace(key);
            if (!added) {
                continue;
            }
            auto &item = it->second;
            asset::AssetRef ref;
            if (asset_readers::ff24::resolve_lui_image(view, key, ref, item.failure)) {
                item.ref = std::move(ref);
            } else if (item.failure.code != "lui_image_missing" && item.failure.code != "lui_image_ambiguous") {
                failure = item.failure;
                return false;
            }
        }
        view = {};
        for (auto key : visible) {
            auto &item = images.at(key);
            if (!item.ref) {
                continue;
            }
            if (!catalog.image_shared(installation, *item.ref, item.source, item.failure, {}, stop)) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (item.failure.code == "source_changed") {
                    failure = item.failure;
                    return false;
                }
            }
        }
        if (!verify_lui_images(catalog, installation, document, images, failure, stop)) {
            return false;
        }
        output = std::move(images);
        return true;
    }

    bool execute_lua(const catalog::Service &catalog,
        const std::shared_ptr<cache::ICache> &cache,
        const names::DictionaryService &dictionary,
        const source::SourceContext &installation,
        const LuaRequest &request,
        lui::PreviewInputs inputs,
        LuaExecution &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        output = {};
        names::Snapshot snapshot;
        diagnostics::Failure dictionary_error;
        if (!dictionary.snapshot({}, snapshot, dictionary_error, stop)) {
            output.names.failure = dictionary_error;
        }
        catalog::ReadSession view;
        std::string revision;
        lui::Script script;
        if (!catalog.read_session(installation, view, failure, stop) || !view.reference_revision(revision, failure) ||
            !prepare(view, cache, installation, request, script, failure, stop)) {
            return false;
        }
        auto session = std::make_unique<lui::Session>();
        auto read = [&](std::string_view name, lui::Script &dependency, diagnostics::Failure &error) {
            return prepare(view, cache, installation, {{}, std::string(name)}, dependency, error, stop);
        };
        if (inputs.construct) {
            inputs.find_module = [&view](std::string_view name, bool &found, diagnostics::Failure &error) {
                asset::AssetRef ref;
                std::string path;
                found = asset_readers::ff24::resolve_lua_module(view, name, ref, path, error);
                if (!found && error.code == "lua_module_missing") {
                    error = {};
                    return true;
                }
                return found;
            };
        }
        if (!session->load(script, failure, stop) || !session->execute(request.module, read, inputs, failure, stop)) {
            output.diagnostics = session->report();
            return false;
        }
        lui::TextResources text;
        if (inputs.construct &&
            !asset_readers::ff24::read_lui_text(
                cache, installation, view, script.asset, session->tree(), text, failure, stop)) {
            return false;
        }
        view = {};
        std::string current;
        std::vector<names::Candidate> batch;
        if (!catalog.read_session(installation, view, failure, stop) || !view.reference_revision(current, failure)) {
            return false;
        }
        if (current != revision) {
            failure = {"source_changed", "Catalog changed during Lua execution"};
            return false;
        }
        for (const auto &lease : text.leases) {
            if (!lease->verify(failure)) {
                return false;
            }
        }
        if (!verify(view, request, *session, batch, failure, stop)) {
            return false;
        }
        view = {};
        if (!batch.empty() && !output.names.failure && snapshot.identity.source_id) {
            output.names = dictionary.add_candidates(snapshot.identity, batch, stop);
        }
        output.text = std::move(text);
        output.revision = std::move(revision);
        output.session = std::move(session);
        return true;
    }
}

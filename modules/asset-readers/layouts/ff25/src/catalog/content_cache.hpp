#include <qcodex/io/path.hpp>
#pragma once
#include "../native/fastfile/input_stamp.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <variant>
#include <qcodex/catalog/contracts.hpp>
#include <format>
#include "../read_builds.hpp"
#include "content_cost.hpp"

namespace qcodex::asset_readers::ff25::catalog_detail {
    /// @brief 已知读取请求的值选项；进度回调不参与键编码，也不由缓存保存。
    using ContentOptions = std::variant<std::monostate,
        asset::ImageReadOptions,
        asset::ModelReadOptions,
        asset::SceneReadOptions,
        asset::MaterialReadOptions,
        asset::AnimationReadOptions>;
    /// @brief 原始字段读取绕过预览内容缓存，继续由提供方独立读取和核验。
    bool uncached_content(const ContentOptions &);
    bool cacheable_content(const asset::SourceRecord &, const ContentOptions &);
    bool cacheable_content(const asset::SourceImage &, const ContentOptions &);
    bool cacheable_content(const asset::SourceModel &, const ContentOptions &);
    bool cacheable_content(const asset::SourceScene &, const ContentOptions &);
    bool cacheable_content(const asset::SourceMaterial &, const ContentOptions &);
    bool cacheable_content(const asset::SourceAnimation &, const ContentOptions &);
    bool cacheable_content(const asset::SourceAudio &, const ContentOptions &);

    /**
     * @brief 一个不可变提供方装配内的预览内容缓存；不同完整身份可并行构建。
     * @note 命中和等待复用均重新核验输入、lease 和词库；native_fields 始终独立解码。
     */
    class ContentCache final {
    public:
        explicit ContentCache(std::shared_ptr<cache::ICache>);
        template<class T, class Observe, class Decode>
        bool read(std::string_view kind,
            const source::SourceContext &installation,
            const asset::AssetRef &ref,
            const ContentOptions &options,
            const names::IDictionary &dictionary,
            std::shared_ptr<const T> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            Observe observe,
            Decode decode,
            const catalog::IReferences *references = nullptr) const {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (uncached_content(options)) {
                T value;
                if (!decode(value, operation_failure)) {
                    return false;
                }
                auto owned = std::make_shared<const T>(std::move(value));
                if (!memory->manage(owned, content_cost(*owned), operation_failure)) {
                    return false;
                }
                operation_output = std::move(owned);
                return true;
            }
            const auto cache_scope = io::path_scope(installation.dependency_root);
            const auto cache_epoch = memory->generation(cache_scope);
            qcodex::names::Snapshot names_snapshot_input_value;
            if (!dictionary.snapshot({}, names_snapshot_input_value, operation_failure, stop)) {
                return false;
            }
            auto names_snapshot = std::move(names_snapshot_input_value);
            std::shared_ptr<const native::fastfile::InputStamp> before;
            if (!observe(before, operation_failure)) {
                return false;
            }
            std::string key;
            if (!cache_key(
                    kind, installation, ref, options, names_snapshot.identity, before->key(), key, operation_failure)) {
                return false;
            }
            if (references) {
                catalog::CatalogQuery query;
                query.source_directory = ref.source_path.parent_path();
                query.limit = 1;
                query.include_summary = true;
                catalog::CatalogPage page;
                if (!references->query(page, operation_failure, query)) {
                    return false;
                }
                const auto &status = page.status;
                key += std::format(":catalog:{}:{}:{}:{}:{}:{}",
                    status.catalog_id,
                    status.generation,
                    status.complete,
                    status.source_errors,
                    status.identity_pending_sources,
                    status.freshness);
            }
            const bool admitted = ref.source_observation.has_value() && !names_snapshot.error;
            ReadBuilds::Read<T> build(builds, key, cache_epoch, stop, admitted);
            if (!build.can_read(operation_failure)) {
                return false;
            }
            if (admitted) {
                if (auto cached = build.value ? build.value : memory->get<T>(key, cache_scope);
                    cached && cacheable_content(*cached, options)) {
                    diagnostics::Failure valid_failure;
                    bool valid = before->verify(valid_failure);
                    if (valid) {
                        valid = cached->lease->verify(valid_failure);
                    }
                    if (!valid && valid_failure.code != "source_changed") {
                        operation_failure = valid_failure;
                        return false;
                    }
                    if (valid) {
                        qcodex::names::Snapshot current_names_input_value;
                        if (!dictionary.snapshot({}, current_names_input_value, operation_failure, stop)) {
                            return false;
                        }
                        auto current_names = std::move(current_names_input_value);
                        if (current_names.identity == names_snapshot.identity) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }

                            build.publish(cached);
                            operation_output = std::move(cached);
                            return true;
                        }
                    }
                }
            }
            T decoded;
            if (!decode(decoded, operation_failure)) {
                return false;
            }
            auto value = std::make_shared<T>(std::move(decoded));
            std::shared_ptr<const native::fastfile::InputStamp> after;
            if (!observe(after, operation_failure)) {
                return false;
            }
            if (before->key() != after->key()) {
                operation_failure = diagnostics::Failure{"source_changed",
                    qcodex::localization::message("message.content-cache.content_inputs_changed_while_decoding")};
                return false;
            }
            qcodex::names::Snapshot final_names_input_value;
            if (!dictionary.snapshot({}, final_names_input_value, operation_failure, stop)) {
                return false;
            }
            auto final_names = std::move(final_names_input_value);
            // One source read resolves its labels in one dictionary snapshot. A
            // publication change during decoding makes this result non-cacheable.
            if (!value->name_dictionary) {
                value->name_dictionary = static_cast<const names::SnapshotState &>(names_snapshot);
            }
            if (!before->verify(operation_failure)) {
                return false;
            }

            if (!value->lease->verify(operation_failure)) {
                return false;
            }

            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!memory->manage(value, content_cost(*value), operation_failure)) {
                return false;
            }
            if (admitted && !final_names.error && final_names.identity == names_snapshot.identity &&
                !value->name_dictionary->error && value->name_dictionary->identity == names_snapshot.identity &&
                cacheable_content(*value, options)) {
                memory->retain(key, value, content_cost(*value), cache_epoch, cache_scope);
                if (memory->generation(cache_scope) == cache_epoch) {
                    build.publish(value);
                }
            }
            operation_output = std::move(std::shared_ptr<const T>(std::move(value)));
            return true;
        }

    private:
        bool cache_key(std::string_view,
            const source::SourceContext &,
            const asset::AssetRef &,
            const ContentOptions &,
            const names::Identity &,
            std::string_view,
            std::string &operation_output,
            diagnostics::Failure &operation_failure) const;
        std::shared_ptr<cache::ICache> memory;
        std::string cache_namespace;
        mutable ReadBuilds builds;
    };
} // namespace qcodex::asset_readers::ff25::catalog_detail

#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/factory.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/sequence/scene.hpp>
#include <memory>
#include <span>
#include <string_view>
#include <type_traits>

namespace qcodex::preview {
    std::span<const PreviewerDescriptor> media_previewers();
    /** @brief 按已绑定来源选择既有缩略图滤镜，并显式请求首层/首面和中间深度切片；不改变原生 mip 或来源身份。 */
    void image_display_policy(asset::ImageReadOptions &, const source::FormatIdentity &);
    /**
     * @brief 提供方绑定的媒体预览工厂，拥有参数校验、来源准备与发布合同。
     */
    class MediaPreviewer {
        enum class Kind {
            model,
            scene,
            image,
            material,
            animation,
            audio,
            shape,
            surface_set,
            particle
        };

    public:
        MediaPreviewer() = default;
        static bool open(std::string_view id,
            MediaPreviewer &operation_output,
            diagnostics::Failure &operation_failure,
            Configuration configuration = {});
        /** @brief 按本工厂配置读取原生来源；调用方核验绑定、引用、依赖及发布代次。 */
        bool read_source(const catalog::Service &catalog_service,
            const source::SourceContext &installation,
            const Request &request,
            Snapshot &snapshot,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const ReadProgressSink &progress,
            const asset::SceneLodSelection &select_lods = {},
            const asset::SceneProjectionSelection &select_projection = {},
            const asset::SourceGeometryPreview *map_base = nullptr,
            bool static_decals = true) const;
        const PreviewerDescriptor &descriptor() const;
        SettingsSchema settings_schema() const;
        bool validate_settings(
            const Configuration &, Configuration &operation_output, diagnostics::Failure &operation_failure) const;
        const Configuration &read_configuration() const {
            return this->configuration;
        }

        bool image_options(asset::ImageReadOptions &operation_output,
            diagnostics::Failure &operation_failure,
            asset::ImageReadOptions = {}) const;
        bool model_options(asset::ModelReadOptions &operation_output,
            diagnostics::Failure &operation_failure,
            asset::ModelReadOptions = {}) const;
        bool scene_options(asset::SceneReadOptions &operation_output,
            diagnostics::Failure &operation_failure,
            asset::SceneReadOptions = {}) const;
        bool material_options(asset::MaterialReadOptions &operation_output,
            diagnostics::Failure &operation_failure,
            asset::MaterialReadOptions = {}) const;
        bool animation_options(asset::AnimationReadOptions &operation_output,
            diagnostics::Failure &operation_failure,
            asset::AnimationReadOptions = {}) const;
        template<class T>
        bool prepare(std::shared_ptr<const T> value,
            std::shared_ptr<const T> &operation_output,
            diagnostics::Failure &operation_failure) const {
            constexpr auto kind = [] {
                if constexpr (std::is_same_v<T, asset::SourceModel> || std::is_same_v<T, composition::ModelDocument> ||
                    std::is_same_v<T, sequence::Scene>) {
                    return Kind::model;
                } else if constexpr (std::is_same_v<T, asset::SourceScene>) {
                    return Kind::scene;
                } else if constexpr (std::is_same_v<T, asset::SourceImage>) {
                    return Kind::image;
                } else if constexpr (std::is_same_v<T, asset::SourceMaterial>) {
                    return Kind::material;
                } else if constexpr (std::is_same_v<T, asset::SourceAnimation>) {
                    return Kind::animation;
                } else {
                    static_assert(std::is_same_v<T, asset::SourceAudio>);
                    return Kind::audio;
                }
            }();
            if (!check_input(kind, operation_failure, static_cast<bool>(value))) {
                return false;
            }
            operation_output = std::move(value);
            return true;
        }

    private:
        bool check_input(Kind, diagnostics::Failure &operation_failure, bool = true) const;
        asset::ImageReadOptions appearance_image_options(asset::ImageReadOptions) const;
        Kind kind = Kind::model;
        Configuration configuration;
    };
} // namespace qcodex::preview

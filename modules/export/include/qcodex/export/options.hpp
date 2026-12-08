#pragma once
#include <qcodex/catalog/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/settings.hpp>
#include <any>
#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace qcodex::exporting {
    /**
     * @brief 选择本地最高、允许的最高来源或指定原生 mip。
     */
    enum class ImageQuality {
        local_highest,
        highest,
        mip
    };
    /**
     * @brief 图像导出质量、mip、曝光与通道视图参数。
     */
    struct ImageConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
        ImageQuality quality = ImageQuality::local_highest;
        std::uint32_t mip = 0;
        float exposure = 1;
        bool channel_views = false;
    };
    /**
     * @brief PNG 导出器拥有的图像参数，不读取视口状态。
     */
    struct PngExportOptions : ImageConfiguration {};
    /**
     * @brief DDS 导出器拥有的原生 mip 选择。
     */
    struct DdsExportOptions {
        ImageQuality quality = ImageQuality::local_highest;
        std::uint32_t mip = 0;
        ImageConfiguration image() const {
            ImageConfiguration value;
            value.quality = quality;
            value.mip = mip;
            return value;
        }
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
    };

    /**
     * @brief 模型导出最高、指定或全部已声明 LOD 的策略。
     */
    enum class LodMode {
        highest,
        one,
        all
    };
    /**
     * @brief 模型 / 材质纹理文件采用 PNG 或 DDS。
     */
    enum class TextureFormat {
        png,
        dds
    };
    /**
     * @brief 模型原始导出的比例、LOD 和纹理参数。
     */
    struct ModelConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
        float scale = 1;
        LodMode lod_mode = LodMode::highest;
        std::uint32_t lod = 0;
        bool textures = true;
        TextureFormat texture_format = TextureFormat::png;
        ImageConfiguration image;
        bool allow_missing_textures = false;
        /// @brief 将变形受限或目标无法表达算法的网格作为无蒙皮参考几何导出，并报告实际限制。
        bool allow_reference_pose = false;
        /// @brief 模型依赖的完整来源选择；不按名称或候选顺序隐式消歧。
        std::vector<asset::AssetRef> dependency_selections;
    };
    /**
     * @brief 动画导出比例及明确的模型绑定引用。
     */
    struct AnimationConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
        float scale = 1;
        std::optional<asset::AssetRef> bind_model;
    };
    /**
     * @brief 需要完整骨架绑定的动画导出器参数。
     */
    struct BoundAnimationOptions : AnimationConfiguration {};
    /**
     * @brief 音频导出器的强类型配置值。
     */
    struct AudioConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
    };
    /**
     * @brief 原始格式导出器的强类型配置值。
     */
    struct NativeConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
    };
    /**
     * @brief 文本导出器的强类型配置值。
     */
    struct TextConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
    };
    /**
     * @brief 结构化正文导出的缩进呈现选项。
     */
    struct StructuredConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
        bool pretty = true;
    };
    /**
     * @brief 二进制正文导出器的强类型配置值。
     */
    struct BinaryConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
    };
    /**
     * @brief 材质原始字段与声明图像导出参数，未知纹理语义不推断。
     */
    struct MaterialConfiguration {
        bool values(SettingsValue &operation_output, diagnostics::Failure &operation_failure) const;
        bool textures = true;
        TextureFormat texture_format = TextureFormat::png;
        ImageConfiguration image;
        bool allow_missing_textures = false, pretty = true;
    };

    /**
     * @brief 持有所属导出器不可变强类型值的类型擦除容器，不建立全格式 variant。
     * @note 每种格式拥有可复制的不可变参数值；新增格式不扩展中央 union，只有所属导出器解释存储类型。
     */
    class Options {
    public:
        Options() = default;
        template<class T>
            requires(!std::same_as<std::remove_cvref_t<T>, Options> &&
                        requires(const T &v, SettingsValue &output, diagnostics::Failure &failure) {
                            { v.values(output, failure) } -> std::same_as<bool>;
                        })
        Options(T value)
            : storage(std::move(value)),
              serialize([](const std::any &v, SettingsValue &output, diagnostics::Failure &failure) {
                  return std::any_cast<const T &>(v).values(output, failure);
              }) {}
        bool empty() const {
            return !storage.has_value();
        }
        template<class T> const T *find() const {
            return std::any_cast<T>(&storage);
        }
        template<class T> bool is() const {
            return find<T>() != nullptr;
        }
        template<class T> const T &get() const {
            const auto *value = find<T>();
            if (!value) {
                std::terminate();
            }
            return *value;
        }
        Options with_fields(std::vector<std::string> fields) const {
            auto copy = *this;
            copy.keys = std::move(fields);
            return copy;
        }
        bool values(SettingsValue &output, diagnostics::Failure &failure) const {
            if (!serialize) {
                failure = {"invalid_export", "Export options have not been initialized"};
                return false;
            }
            SettingsValue result;
            if (!serialize(storage, result, failure)) {
                return false;
            }
            if (!keys) {
                output = std::move(result);
                return true;
            }
            auto fields = SettingsValue::object_t{};
            for (const auto &key : *keys) {
                if (!result.contains(key)) {
                    failure = {"invalid_export", "Options do not match export format"};
                    return false;
                }
                fields[key] = result[key];
            }
            output = std::move(fields);
            return true;
        }

    private:
        std::any storage;
        std::optional<std::vector<std::string>> keys;
        bool (*serialize)(const std::any &, SettingsValue &, diagnostics::Failure &) = nullptr;
    };
} // namespace qcodex::exporting

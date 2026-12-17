#pragma once
#include "image_layout.hpp"
#include "material_layout.hpp"
#include "bytes.hpp"
#include "shader_evidence.hpp"
#include "shader_layouts.hpp"
#include "material_world_source.hpp"

namespace qcodex::asset_readers::ff24::native {
    /**
     * @brief FF24 材质证据中的数值字节数组；CBOR 必须是 major type 4。
     * @note 原始 shader 正文另用 Binary，二者不相互宽松转换。
     */
    struct MaterialByteArray : Bytes {
        using Bytes::Bytes;
        MaterialByteArray() = default;
        explicit MaterialByteArray(Bytes value) : Bytes(std::move(value)) {}
    };
    struct MaterialShader {
        std::string stage;
        MaterialByteArray header;
        std::optional<std::string> name;
        ShaderRead program;
        /// @brief 来源描述符的大小与身份字段位置。
        ShaderCoordinates source_layout{};
        const ShaderCoordinates &coordinates() const {
            return source_layout;
        }
    };
    /// @brief 一个 mask 位对应的原始技术；四个 shader 位置保留各自 null。
    struct MaterialTechnique {
        std::uint32_t kind = 0;
        MaterialByteArray header, table_18, table_40, table_78, table_98;
        std::vector<std::optional<MaterialShader>> shaders;
        /// @brief 来源 technique 的状态字和组计数位置。
        TechniqueCoordinates source_layout{};
        const TechniqueCoordinates &coordinates() const {
            return source_layout;
        }
        bool has_header() const;
        std::uint8_t argument_group(std::size_t lane) const {
            return header[coordinates().argument_counts[lane]];
        }
    };
    struct MaterialTechset {
        std::string key;
        MaterialByteArray header;
        std::vector<std::optional<MaterialTechnique>> techniques;
        TechSetCoordinates source_layout{};
        const TechSetCoordinates &coordinates() const {
            return source_layout;
        }
    };
    struct MaterialImageEvidence {
        /// @brief 实际取得的图像或别名原始头；引用为空/不可读时为空，不能解释为已取得图像定义。
        MaterialByteArray header;
        std::vector<MaterialByteArray> stream_rows;
        /// @brief 原槽为导入时直接读取的带高位八字节头；解析成功后仍保留，不从定义头反推。
        std::optional<MaterialByteArray> import_header;
        /// @brief 实际图像定义所属布局的坐标。
        ImageCoordinates source_layout{};

        const ImageCoordinates &coordinates() const {
            return source_layout;
        }
        bool has_header() const {
            return coordinates().root_size != 0 && header.size() == coordinates().root_size;
        }
        std::optional<std::uint8_t> format() const {
            const auto at = coordinates().internal_format;
            return at < header.size() ? std::optional{header[at]} : std::nullopt;
        }
        std::optional<std::uint8_t> mip_count() const {
            const auto at = coordinates().mip_count;
            return at < header.size() ? std::optional{header[at]} : std::nullopt;
        }
        bool asset_key(std::uint64_t &key, diagnostics::Failure &failure) const {
            return u64(header, coordinates().asset_key, key, failure);
        }
        /// @brief 读取配置指定的宽、高、深度和图层数。
        bool dimensions(std::array<std::uint16_t, 4> &output, diagnostics::Failure &failure) const;
    };
    /// @brief ff24.material-fields/1 的原始来源与准入记录，所有图像槽保持原顺序。
    struct MaterialSnapshot {
        MaterialByteArray header;
        std::optional<MaterialTechset> techset;
        std::optional<ShaderDiagnostic> techset_diagnostic;
        std::vector<std::uint16_t> table_28, table_38;
        std::vector<MaterialByteArray> values;
        std::vector<MaterialImageEvidence> images;
        /// @brief 仅由普通 World 预览冻结；原字段导出、独立材质不创建该请求。
        std::optional<WorldMaterialReference> world_reference;
        MaterialCoordinates source_layout{};

        const MaterialCoordinates &coordinates() const {
            return source_layout;
        }
        bool has_header() const;
        /// @brief 读取来源声明中的材质描述符原始字。
        bool descriptor_word(std::uint32_t &, diagnostics::Failure &) const;
    };
}

template<> struct glz::meta<qcodex::asset_readers::ff24::native::MaterialTechnique> {
    using T = qcodex::asset_readers::ff24::native::MaterialTechnique;
    static constexpr auto value = glz::object("kind",
        &T::kind,
        "header",
        &T::header,
        "table_18",
        &T::table_18,
        "table_40",
        &T::table_40,
        "table_78",
        &T::table_78,
        "table_98",
        &T::table_98,
        "shaders",
        &T::shaders,
        "source_layout",
        &T::source_layout);
};

template<> struct glz::meta<qcodex::asset_readers::ff24::native::ShaderRead> {
    static constexpr bool requires_key(std::string_view, bool) {
        return true;
    }
};

template<> struct glz::to<glz::CBOR, qcodex::asset_readers::ff24::native::MaterialByteArray> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        qcodex::serialization::cbor_detail::write_numeric_array<Options>(value, context, buffer, index);
    }
};
template<> struct glz::from<glz::CBOR, qcodex::asset_readers::ff24::native::MaterialByteArray> {
    template<auto Options> static void op(auto &value, auto &context, auto &it, auto end) {
        if (it == end) {
            context.error = glz::error_code::unexpected_end;
            return;
        }
        if ((static_cast<std::uint8_t>(*it) >> 5) != 4) {
            context.error = glz::error_code::syntax_error;
            return;
        }
        std::vector<std::uint16_t> numbers;
        glz::parse<glz::CBOR>::op<Options>(numbers, context, it, end);
        if (context.error != glz::error_code::none) {
            return;
        }
        qcodex::asset_readers::ff24::native::MaterialByteArray candidate;
        candidate.reserve(numbers.size());
        for (const auto number : numbers) {
            if (number > UINT8_MAX) {
                context.error = glz::error_code::syntax_error;
                return;
            }
            candidate.push_back(static_cast<std::uint8_t>(number));
        }
        value = std::move(candidate);
    }
};
template<> struct glz::to<glz::JSON, qcodex::asset_readers::ff24::native::MaterialByteArray> {
    template<auto Options> static void op(const auto &value, auto &context, auto &buffer, auto &index) {
        glz::serialize<glz::JSON>::op<Options>(
            static_cast<const qcodex::asset_readers::ff24::native::Bytes &>(value), context, buffer, index);
    }
};

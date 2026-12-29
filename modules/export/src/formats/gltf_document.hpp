#pragma once
#include <qcodex/serialization/json.hpp>
#include <qcodex/asset/model.hpp>
#include <map>
#include <variant>

namespace qcodex::exporting::gltf_document {
    /// @brief glTF 扩展元数据中的原始蒙皮统计，数值保持整数。
    struct SkinSummary {
        std::string status = "exported", export_method = "linear_blend";
        std::size_t max_influence = 0, influence_cap = 8, skinned_meshes = 0, skinned_vertices = 0;
    };
    using Skinning = std::variant<std::string, SkinSummary>;
    /// @brief glTF 节点变换；平移采用导出比例，旋转保持四元数顺序。
    struct Transform {
        asset::Vec3 translation;
        asset::Vec4 rotation;
    };
    struct Payload {
        std::string provider_id, format;
        std::uint32_t version = 0;
        std::vector<std::uint16_t> bytes;
    };
    struct AnimationInfo {
        std::string name;
        std::size_t sampledFrames = 0;
        float framerate = 0;
        std::string playbackMode = "lerp_to_target";
    };
    struct SceneExtras {
        std::string sourceUpAxis = "Z", pose = "reference";
        bool bindPoseVerified = false;
        Skinning skinning = "unavailable";
        float exportScale = 1;
        std::optional<AnimationInfo> animation;
    };
    struct BoneExtras {
        std::string nodeKind = "reference_bone", sourceIdentifier;
        std::optional<std::string> sourceName;
        Transform defaultLocal, referenceWorld;
        std::string pose = "reference";
        bool bindPoseVerified = false;
        Payload providerPayload;
        Skinning skinning = "unavailable";
        float exportScale = 1;
    };
    /// @brief 导出器拥有的 glTF 节点；未声明的可选属性和空子节点列表不输出。
    struct Node {
        std::string name;
        std::optional<asset::Vec3> translation;
        std::optional<asset::Vec4> rotation;
        std::vector<std::size_t> children;
        std::optional<std::size_t> mesh, skin;
        std::optional<std::variant<SceneExtras, BoneExtras>> extras;
    };
    struct BufferView {
        unsigned buffer = 0;
        std::size_t byteOffset = 0, byteLength = 0;
        std::optional<unsigned> target;
    };
    struct Accessor {
        std::size_t bufferView = 0, count = 0;
        unsigned componentType = 0;
        std::string type;
        std::optional<std::vector<float>> min, max;
        std::optional<bool> normalized;
    };
    struct Buffer {
        std::size_t byteLength = 0;
        std::string uri;
    };
    struct Image {
        std::string name, uri;
    };
    struct DdsSource {
        std::size_t source = 0;
    };
    struct TextureExtensions {
        DdsSource MSFT_texture_dds;
    };
    struct Texture {
        std::optional<std::size_t> source;
        std::optional<TextureExtensions> extensions;
    };
    struct TextureInfo {
        std::size_t index = 0;
        unsigned texCoord = 0;
    };
    struct MetallicRoughness {
        double metallicFactor = 0;
        std::optional<TextureInfo> baseColorTexture;
    };
    struct Material {
        std::string name;
        MetallicRoughness pbrMetallicRoughness;
    };
    struct Primitive {
        std::map<std::string, std::size_t, std::less<>> attributes;
        std::size_t indices = 0;
        unsigned mode = 4;
        std::optional<std::size_t> material;
    };
    struct Mesh {
        std::string name;
        std::vector<Primitive> primitives;
    };
    struct Skin {
        std::string name = "reference_pose";
        std::vector<std::size_t> joints;
        std::size_t inverseBindMatrices = 0;
        std::optional<std::size_t> skeleton;
    };
    struct AnimationSampler {
        std::size_t input = 0, output = 0;
        std::string interpolation = "LINEAR";
    };
    struct AnimationTarget {
        std::size_t node = 0;
        std::string path;
    };
    struct AnimationChannel {
        std::size_t sampler = 0;
        AnimationTarget target;
    };
    struct AnimationExtras {
        std::string sampling, playbackMode = "lerp_to_target";
        float sourceFramerate = 0;
    };
    struct Animation {
        std::string name;
        std::vector<AnimationChannel> channels;
        std::vector<AnimationSampler> samplers;
        AnimationExtras extras;
    };
    struct Asset {
        std::string version = "2.0", generator = "QCoDex";
        SceneExtras extras;
    };
    struct Scene {
        std::vector<std::size_t> nodes;
    };
    /// @brief 模型与动画共用的完整 glTF 2.0 输出；二进制缓冲区由所属导出事务发布。
    struct Document {
        Asset asset;
        std::vector<Node> nodes;
        std::vector<BufferView> bufferViews;
        std::vector<Accessor> accessors;
        std::vector<Buffer> buffers;
        std::vector<Image> images;
        std::vector<Texture> textures;
        std::vector<Material> materials;
        std::vector<Mesh> meshes;
        std::vector<Skin> skins;
        std::vector<Animation> animations;
        std::vector<Scene> scenes;
        unsigned scene = 0;
        std::vector<std::string> extensionsUsed, extensionsRequired;
    };
    struct OmitAbsent {
        template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
            if constexpr (requires { value.has_value(); }) {
                return !value;
            } else if constexpr (requires {
                                     typename T::value_type;
                                     value.empty();
                                 } && !std::is_same_v<T, std::string>) {
                return value.empty();
            }
            return false;
        }
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
}
template<>
struct glz::meta<qcodex::exporting::gltf_document::SceneExtras> : qcodex::exporting::gltf_document::OmitAbsent {};
template<> struct glz::meta<qcodex::exporting::gltf_document::Node> : qcodex::exporting::gltf_document::OmitAbsent {};
template<>
struct glz::meta<qcodex::exporting::gltf_document::BufferView> : qcodex::exporting::gltf_document::OmitAbsent {};
template<>
struct glz::meta<qcodex::exporting::gltf_document::Accessor> : qcodex::exporting::gltf_document::OmitAbsent {};
template<>
struct glz::meta<qcodex::exporting::gltf_document::Texture> : qcodex::exporting::gltf_document::OmitAbsent {};
template<>
struct glz::meta<qcodex::exporting::gltf_document::MetallicRoughness> : qcodex::exporting::gltf_document::OmitAbsent {};
template<>
struct glz::meta<qcodex::exporting::gltf_document::Primitive> : qcodex::exporting::gltf_document::OmitAbsent {};
template<> struct glz::meta<qcodex::exporting::gltf_document::Skin> : qcodex::exporting::gltf_document::OmitAbsent {};
template<>
struct glz::meta<qcodex::exporting::gltf_document::Document> : qcodex::exporting::gltf_document::OmitAbsent {};

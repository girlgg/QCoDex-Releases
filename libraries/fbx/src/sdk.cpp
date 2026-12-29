#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fbxsdk.h>
#include <memory>
#include <mutex>
#include <qcodex/fbx/bridge.hpp>

#include <string>
#include <vector>

namespace {
    std::mutex sdk_mutex;
}
struct qcodex_fbx_scene {
    std::unique_lock<std::mutex> sdk_lock{sdk_mutex};
    FbxError error_code = FbxError::none;
    std::string file_version;
    FbxManager *manager = nullptr;
    FbxScene *scene = nullptr;
    std::vector<FbxSurfacePhong *> materials;
    std::vector<FbxNode *> bones;
    std::vector<FbxNode *> meshes;
    FbxNode *model_parent = nullptr;
    FbxLODGroup *lod_group = nullptr;
    std::size_t material_base = 0, bone_base = 0, mesh_base = 0;
    FbxAnimStack *anim_stack = nullptr;
    FbxAnimLayer *anim_layer = nullptr;
    std::string error;
    ~qcodex_fbx_scene() {
        if (manager) {
            manager->Destroy();
        }
    }
};

namespace {
    using Scene = qcodex_fbx_scene;

    int fail(Scene *scene, FbxError code, const char *operation, const char *detail = "") {
        scene->error_code = code;
        scene->error = std::string(operation) + (detail[0] ? ": " : "") + detail;
        return 0;
    }
#define SDK_REQUIRE(condition) \
    do { \
        if (!(condition)) { \
            return fail(scene, FbxError::sdk_failure, #condition); \
        } \
    } while (false)
#define SDK_OBJECT(variable, expression) \
    auto variable = (expression); \
    SDK_REQUIRE(variable)
} // namespace

extern "C" {
qcodex_fbx_scene *qcodex_fbx_create(const FbxSceneOptions *options, FbxDiagnostic *diagnostic) noexcept {
    auto result = std::make_unique<Scene>();
    auto scene = result.get();
    if (!options || !options->name || !options->file_version || options->axis != FbxSceneOptions::maya_z_up ||
        !std::isfinite(options->unit_centimeters) || options->unit_centimeters <= 0) {
        fail(scene, FbxError::invalid_input, "scene options");
    } else {
        scene->manager = FbxManager::Create();
        if (!scene->manager) {
            fail(scene, FbxError::sdk_failure, "FbxManager::Create");
        } else {
            auto settings = FbxIOSettings::Create(scene->manager, IOSROOT);
            if (!settings) {
                fail(scene, FbxError::sdk_failure, "FbxIOSettings::Create");
            } else {
                scene->manager->SetIOSettings(settings);
                scene->scene = FbxScene::Create(scene->manager, options->name);
                if (!scene->scene) {
                    fail(scene, FbxError::sdk_failure, "FbxScene::Create");
                } else {
                    scene->scene->GetGlobalSettings().SetAxisSystem(FbxAxisSystem::MayaZUp);
                    scene->scene->GetGlobalSettings().SetSystemUnit(FbxSystemUnit(options->unit_centimeters));
                    scene->file_version = options->file_version;
                }
            }
        }
    }
    if (diagnostic) {
        diagnostic->code = scene->error_code;
        std::snprintf(diagnostic->detail, sizeof(diagnostic->detail), "%s", scene->error.c_str());
    }
    return scene->error_code == FbxError::none ? result.release() : nullptr;
}
void qcodex_fbx_destroy(Scene *scene) noexcept {
    delete scene;
}
const char *qcodex_fbx_error(const Scene *scene) noexcept {
    return scene->error.c_str();
}
FbxError qcodex_fbx_error_code(const Scene *scene) noexcept {
    return scene->error_code;
}

int qcodex_fbx_property(Scene *scene, FbxObjectRef target, const FbxPropertyView *value) noexcept {
    FbxObject *object = nullptr;
    if (target.kind == FbxObjectKind::lod) {
        object = scene->model_parent;
    } else if (target.kind == FbxObjectKind::bone && target.local_index >= 0 &&
        target.local_index < static_cast<int>(scene->bones.size() - scene->bone_base)) {
        object = scene->bones[scene->bone_base + target.local_index];
    }
    if (!object || !value || !value->name) {
        return fail(scene, FbxError::invalid_input, "property target/value");
    }
    const auto type = value->type;
    auto property = FbxProperty::Create(object,
        type == FbxPropertyType::text          ? FbxStringDT
            : type == FbxPropertyType::boolean ? FbxBoolDT
            : type == FbxPropertyType::number  ? FbxDoubleDT
                                               : FbxDouble3DT,
        value->name);
    SDK_REQUIRE(property.IsValid());
    property.ModifyFlag(FbxPropertyFlags::eUserDefined, true);
    switch (type) {
    case FbxPropertyType::text:
        SDK_REQUIRE(value->text);
        SDK_REQUIRE(property.Set(FbxString(value->text)));
        break;
    case FbxPropertyType::boolean:
        SDK_REQUIRE(property.Set(value->numbers[0] != 0));
        break;
    case FbxPropertyType::number:
        SDK_REQUIRE(property.Set(value->numbers[0]));
        break;
    case FbxPropertyType::vector3:
        SDK_REQUIRE(property.Set(FbxDouble3(value->numbers[0], value->numbers[1], value->numbers[2])));
        break;
    default:
        return fail(scene, FbxError::invalid_input, "property type");
    }
    return 1;
}

int qcodex_fbx_begin_lod(Scene *scene, const char *name, unsigned level, int grouped) noexcept {
    if (!name) {
        return fail(scene, FbxError::invalid_input, "LOD name");
    }
    scene->material_base = scene->materials.size();
    scene->bone_base = scene->bones.size();
    scene->mesh_base = scene->meshes.size();
    scene->model_parent = scene->scene->GetRootNode();
    if (grouped) {
        if (!scene->lod_group) {
            scene->lod_group = FbxLODGroup::Create(scene->scene, name);
            SDK_REQUIRE(scene->lod_group);
            auto root = FbxNode::Create(scene->scene, name);
            SDK_REQUIRE(root);
            root->SetNodeAttribute(scene->lod_group);
            SDK_REQUIRE(scene->scene->GetRootNode()->AddChild(root));
        }
        const auto label = std::string(name) + "_lod" + std::to_string(level);
        auto node = FbxNode::Create(scene->scene, label.c_str());
        SDK_REQUIRE(node);
        SDK_REQUIRE(scene->lod_group->GetNode()->AddChild(node));
        scene->model_parent = node;
    }
    return 1;
}

int qcodex_fbx_material(Scene *scene, const char *name, const char *image) noexcept {
    if (!name) {
        return fail(scene, FbxError::invalid_input, "material name");
    }

    auto material = FbxSurfacePhong::Create(scene->scene, name);
    SDK_REQUIRE(material);
    material->Diffuse.Set(FbxDouble3(1., 1., 1.));
    material->DiffuseFactor.Set(1.);
    if (image) {
        auto texture = FbxFileTexture::Create(scene->scene, name);
        SDK_REQUIRE(texture);
        SDK_REQUIRE(texture->SetFileName(image));
        SDK_REQUIRE(texture->SetRelativeFileName(image));
        texture->SetTextureUse(FbxTexture::eStandard);
        texture->SetMappingType(FbxTexture::eUV);
        texture->SetMaterialUse(FbxFileTexture::eModelMaterial);
        texture->UVSet.Set(FbxString("UVMap"));
        SDK_REQUIRE(material->Diffuse.ConnectSrcObject(texture));
    }
    scene->materials.push_back(material);
    return 1;
}

int qcodex_fbx_bone(Scene *scene, const FbxBoneView *view) noexcept {
    if (!view || !view->name) {
        return fail(scene, FbxError::invalid_input, "bone view");
    }
    const auto parent = view->parent_local;
    if (parent < -1 || parent >= static_cast<int>(scene->bones.size() - scene->bone_base)) {
        return fail(scene, FbxError::invalid_input, "bone parent_local");
    }
    SDK_OBJECT(node, FbxNode::Create(scene->scene, view->name));
    SDK_OBJECT(skeleton, FbxSkeleton::Create(scene->scene, view->name));
    skeleton->SetSkeletonType(FbxSkeleton::eLimbNode);
    skeleton->Size.Set(1.);
    node->SetNodeAttribute(skeleton);
    const auto &local = view->local;
    node->LclTranslation.Set(FbxDouble3(local.translation[0], local.translation[1], local.translation[2]));
    FbxAMatrix rotation;
    rotation.SetQ(
        FbxQuaternion(local.rotation_xyzw[0], local.rotation_xyzw[1], local.rotation_xyzw[2], local.rotation_xyzw[3]));
    auto euler = rotation.GetR();
    node->LclRotation.Set(FbxDouble3(euler[0], euler[1], euler[2]));
    auto parent_node = parent < 0 ? (scene->model_parent ? scene->model_parent : scene->scene->GetRootNode())
                                  : scene->bones[scene->bone_base + parent];
    SDK_REQUIRE(parent_node->AddChild(node));
    scene->bones.push_back(node);
    return 1;
}

int qcodex_fbx_mesh(Scene *scene, const FbxMeshView *view) noexcept {
    if (!view || !view->name || view->vertex_count <= 0 || view->triangle_count < 0 || !view->positions_xyz ||
        (view->triangle_count && !view->triangle_indices)) {
        return fail(scene, FbxError::invalid_input, "mesh view");
    }
    const auto [name,
        vertices,
        positions,
        normals,
        tangents,
        uvs,
        uv_count,
        colors,
        color_count,
        faces,
        indices,
        material] = *view;
    if (uv_count < 0 || color_count < 0 || (uv_count && !uvs) || (color_count && !colors)) {
        return fail(scene, FbxError::invalid_input, "mesh layers");
    }
    for (std::int64_t i = 0; i < faces * 3LL; ++i) {
        if (indices[i] >= static_cast<unsigned>(vertices)) {
            return fail(scene, FbxError::invalid_input, "triangle control point");
        }
    }
    if (material < -1 || material >= static_cast<int>(scene->materials.size() - scene->material_base)) {
        return fail(scene, FbxError::invalid_input, "invalid_material_index");
    }
    auto mesh = FbxMesh::Create(scene->scene, name);
    SDK_REQUIRE(mesh);
    mesh->InitControlPoints(vertices);
    SDK_REQUIRE(mesh->GetControlPointsCount() == vertices);
    SDK_REQUIRE(mesh->GetControlPoints());
    for (int i = 0; i < vertices; ++i) {
        const auto offset = static_cast<size_t>(i) * 3;
        mesh->SetControlPointAt(FbxVector4(positions[offset], positions[offset + 1], positions[offset + 2]), i);
    }
    if (normals) {
        auto layer = mesh->CreateElementNormal();
        SDK_REQUIRE(layer);
        layer->SetMappingMode(FbxLayerElement::eByControlPoint);
        layer->SetReferenceMode(FbxLayerElement::eDirect);
        for (int i = 0; i < vertices; ++i) {
            const auto offset = static_cast<size_t>(i) * 3;
            SDK_REQUIRE(layer->GetDirectArray().Add(
                            FbxVector4(normals[offset], normals[offset + 1], normals[offset + 2])) >= 0);
        }
    }
    if (tangents) {
        auto layer = mesh->CreateElementTangent();
        SDK_REQUIRE(layer);
        layer->SetMappingMode(FbxLayerElement::eByControlPoint);
        layer->SetReferenceMode(FbxLayerElement::eDirect);
        FbxLayerElementBinormal *binormal = nullptr;
        if (normals) {
            binormal = mesh->CreateElementBinormal();
            SDK_REQUIRE(binormal);
            binormal->SetMappingMode(FbxLayerElement::eByControlPoint);
            binormal->SetReferenceMode(FbxLayerElement::eDirect);
        }
        for (int i = 0; i < vertices; ++i) {
            const auto tangent_offset = static_cast<size_t>(i) * 4;
            const auto normal_offset = static_cast<size_t>(i) * 3;
            const FbxVector4 tangent(
                tangents[tangent_offset], tangents[tangent_offset + 1], tangents[tangent_offset + 2]);
            SDK_REQUIRE(layer->GetDirectArray().Add(tangent) >= 0);
            if (binormal) {
                const FbxVector4 normal(normals[normal_offset], normals[normal_offset + 1], normals[normal_offset + 2]);
                const FbxVector4 cross = normal.CrossProduct(tangent) * tangents[tangent_offset + 3];
                SDK_REQUIRE(binormal->GetDirectArray().Add(cross) >= 0);
            }
        }
    }
    for (int index = 0; index < uv_count; ++index) {
        char label[32] = "UVMap";
        if (index) {
            std::snprintf(label, sizeof(label), "UVMap%d", index);
        }
        auto layer = mesh->CreateElementUV(label);
        SDK_REQUIRE(layer);
        layer->SetMappingMode(FbxLayerElement::eByControlPoint);
        layer->SetReferenceMode(FbxLayerElement::eDirect);
        for (int i = 0; i < vertices; ++i) {
            const auto offset = (static_cast<size_t>(index) * vertices + i) * 2;
            SDK_REQUIRE(layer->GetDirectArray().Add(FbxVector2(uvs[offset], uvs[offset + 1])) >= 0);
        }
    }
    for (int index = 0; index < color_count; ++index) {
        if (!colors[index]) {
            return fail(scene, FbxError::invalid_input, "mesh colors");
        }
        auto layer = mesh->CreateElementVertexColor();
        SDK_REQUIRE(layer);
        layer->SetMappingMode(FbxLayerElement::eByControlPoint);
        layer->SetReferenceMode(FbxLayerElement::eDirect);
        for (int i = 0; i < vertices; ++i) {
            const auto value = colors[index][i];
            const FbxColor color((value & 255u) / 255.0,
                ((value >> 8) & 255u) / 255.0,
                ((value >> 16) & 255u) / 255.0,
                (value >> 24) / 255.0);
            SDK_REQUIRE(layer->GetDirectArray().Add(color) >= 0);
        }
    }
    if (material >= 0) {
        auto layer = mesh->CreateElementMaterial();
        SDK_REQUIRE(layer);
        layer->SetMappingMode(FbxLayerElement::eAllSame);
        layer->SetReferenceMode(FbxLayerElement::eIndexToDirect);
        SDK_REQUIRE(layer->GetIndexArray().Add(0) >= 0);
    }
    for (int face = 0; face < faces; ++face) {
        mesh->BeginPolygon(material >= 0 ? 0 : -1);
        for (int corner = 0; corner < 3; ++corner) {
            mesh->AddPolygon(static_cast<int>(indices[static_cast<size_t>(face) * 3 + corner]));
        }
        mesh->EndPolygon();
    }
    auto node = FbxNode::Create(scene->scene, name);
    SDK_REQUIRE(node);
    node->SetNodeAttribute(mesh);
    if (material >= 0) {
        SDK_REQUIRE(node->AddMaterial(scene->materials[scene->material_base + material]) >= 0);
    }
    SDK_REQUIRE((scene->model_parent ? scene->model_parent : scene->scene->GetRootNode())->AddChild(node));
    scene->meshes.push_back(node);
    return 1;
}

// One FbxSkin per mesh: clusters of control-point weights per bone.
// bone_t holds three doubles and bone_q four doubles per cluster bone; the
// values are the scaled source-space bind world transforms (TransformLink).
int qcodex_fbx_skin(Scene *scene, const FbxSkinView *view) noexcept {
    if (!view || view->bone_count < 0 || view->weight_count < 0 ||
        (view->bone_count && (!view->bones_local || !view->bind_translation_xyz || !view->bind_rotation_xyzw)) ||
        (view->weight_count && (!view->vertices || !view->clusters || !view->weights))) {
        return fail(scene, FbxError::invalid_input, "skin view");
    }
    const auto [mesh_index,
        bone_count,
        bone_ids,
        bone_t,
        bone_q,
        pair_count,
        pair_vertices,
        pair_joints,
        pair_weights] = *view;
    if (mesh_index < 0 || mesh_index >= static_cast<int>(scene->meshes.size() - scene->mesh_base)) {
        return fail(scene, FbxError::invalid_input, "invalid_skinned_mesh_index");
    }
    auto node = scene->meshes[scene->mesh_base + static_cast<size_t>(mesh_index)];
    auto mesh = node->GetMesh();
    if (!mesh) {
        return fail(scene, FbxError::invalid_input, "skinned_node_has_no_mesh_attribute");
    }
    auto skin = FbxSkin::Create(scene->scene, "Skin");
    SDK_REQUIRE(skin);
    skin->SetSkinningType(FbxSkin::eLinear);
    std::vector<std::vector<int>> indices(static_cast<size_t>(bone_count));
    std::vector<std::vector<double>> weights(static_cast<size_t>(bone_count));
    for (int i = 0; i < pair_count; ++i) {
        if (pair_vertices[i] < 0 || pair_vertices[i] >= mesh->GetControlPointsCount() ||
            !std::isfinite(pair_weights[i]) || pair_weights[i] < 0) {
            return fail(scene, FbxError::invalid_input, "skin control point/weight");
        }
        const int joint = pair_joints[i];
        if (joint < 0 || joint >= bone_count) {
            return fail(scene, FbxError::invalid_input, "skin_pair_references_an_unknown_cluster");
        }
        indices[static_cast<size_t>(joint)].push_back(pair_vertices[i]);
        weights[static_cast<size_t>(joint)].push_back(pair_weights[i]);
    }
    for (int b = 0; b < bone_count; ++b) {
        if (indices[static_cast<size_t>(b)].empty()) {
            continue;
        }
        const int bone = bone_ids[b];
        if (bone < 0 || bone >= static_cast<int>(scene->bones.size() - scene->bone_base)) {
            return fail(scene, FbxError::invalid_input, "cluster_references_an_unknown_bone");
        }
        auto cluster = FbxCluster::Create(scene->scene, "Cluster");
        SDK_REQUIRE(cluster);
        cluster->SetLink(scene->bones[scene->bone_base + static_cast<size_t>(bone)]);
        cluster->SetLinkMode(FbxCluster::eTotalOne);
        FbxAMatrix link;
        const auto *t = bone_t + static_cast<size_t>(b) * 3;
        const auto *q = bone_q + static_cast<size_t>(b) * 4;
        link.SetT(FbxVector4(t[0], t[1], t[2]));
        link.SetQ(FbxQuaternion(q[0], q[1], q[2], q[3]));
        cluster->SetTransformLinkMatrix(link);
        cluster->SetTransformMatrix(FbxAMatrix());
        for (size_t i = 0; i < indices[static_cast<size_t>(b)].size(); ++i) {
            cluster->AddControlPointIndex(indices[static_cast<size_t>(b)][i], weights[static_cast<size_t>(b)][i]);
        }
        SDK_REQUIRE(skin->AddCluster(cluster));
    }
    SDK_REQUIRE(mesh->AddDeformer(skin) >= 0);
    return 1;
}

// One animation stack and base layer per scene, ahead of qcodex_fbx_anim_keys.
int qcodex_fbx_anim_stack(Scene *scene, const FbxAnimationView *view) noexcept {
    if (!view || !view->name || !std::isfinite(view->frames_per_second) || view->frames_per_second <= 0 ||
        !std::isfinite(view->start_seconds) || !std::isfinite(view->end_seconds) ||
        view->end_seconds < view->start_seconds) {
        return fail(scene, FbxError::invalid_input, "animation description");
    }
    const auto name = view->name;

    if (scene->anim_stack) {
        return fail(scene, FbxError::invalid_input, "animation_stack_already_created");
    }
    scene->anim_stack = FbxAnimStack::Create(scene->scene, name);
    SDK_REQUIRE(scene->anim_stack);
    scene->anim_layer = FbxAnimLayer::Create(scene->anim_stack, "BaseLayer");
    SDK_REQUIRE(scene->anim_layer);
    SDK_REQUIRE(scene->anim_stack->AddMember(scene->anim_layer));
    FbxTime start, end;
    start.SetSecondDouble(view->start_seconds);
    end.SetSecondDouble(view->end_seconds);
    FbxTimeSpan span(start, end);
    scene->anim_stack->SetLocalTimeSpan(span);
    scene->scene->GetGlobalSettings().SetTimelineDefaultTimeSpan(FbxTimeSpan(start, end));
    scene->scene->GetGlobalSettings().SetTimeMode(FbxTime::eCustom);
    scene->scene->GetGlobalSettings().SetCustomFrameRate(view->frames_per_second);
    return 1;
}

// Local bone channels use seconds and linear interpolation. Quaternion keys
// become three interdependent XYZ Euler curves, then SDK Unroll preserves
// continuity across the principal-angle boundary.
int qcodex_fbx_anim_keys(Scene *scene, const FbxKeysView *view) noexcept {
    if (!view || !view->seconds || !view->values) {
        return fail(scene, FbxError::invalid_input, "animation keys");
    }
    const auto bone_index = view->bone_local;
    const auto property = static_cast<int>(view->channel);
    const auto key_count = view->count;
    const auto times = view->seconds;
    const auto values = view->values;
    for (int i = 0; i < key_count; ++i) {
        if (!std::isfinite(times[i]) || (i && times[i] <= times[i - 1])) {
            return fail(scene, FbxError::invalid_input, "key times must increase");
        }
    }
    if (!scene->anim_layer) {
        return fail(scene, FbxError::invalid_input, "animation_stack_was_not_created");
    }
    if (bone_index < 0 || bone_index >= static_cast<int>(scene->bones.size() - scene->bone_base)) {
        return fail(scene, FbxError::invalid_input, "animation_references_an_unknown_bone");
    }
    if (property < 0 || property > 1) {
        return fail(scene, FbxError::invalid_input, "unknown_animated_property");
    }
    if (key_count <= 0) {
        return fail(scene, FbxError::invalid_input, "animation_requires_keyframes");
    }
    auto node = scene->bones[scene->bone_base + static_cast<size_t>(bone_index)];
    std::vector<FbxVector4> euler;
    if (property == 0) {
        euler.reserve(static_cast<size_t>(key_count));
        for (int i = 0; i < key_count; ++i) {
            const auto offset = static_cast<size_t>(i) * 4;
            FbxAMatrix rotation;
            rotation.SetQ(FbxQuaternion(values[offset], values[offset + 1], values[offset + 2], values[offset + 3]));
            euler.push_back(rotation.GetR());
        }
    }
    FbxAnimCurve *curves[3]{};
    const char *components[3] = {"X", "Y", "Z"};
    for (int c = 0; c < 3; ++c) {
        auto curve = property == 0 ? node->LclRotation.GetCurve(scene->anim_layer, components[c], true)
                                   : node->LclTranslation.GetCurve(scene->anim_layer, components[c], true);
        SDK_REQUIRE(curve);
        curves[c] = curve;
        curve->KeyModifyBegin();
        for (int i = 0; i < key_count; ++i) {
            FbxTime time;
            time.SetSecondDouble(times[i]);
            const int key = curve->KeyAdd(time);
            if (key < 0) {
                curve->KeyModifyEnd();
                return fail(scene, FbxError::sdk_failure, "FbxAnimCurve::KeyAdd");
            }
            const auto offset = static_cast<size_t>(i) * (property == 0 ? 4 : 3);
            const double value = property == 0 ? euler[static_cast<size_t>(i)][c] : values[offset + c];
            // KeySet is void; malformed keys surface through the importer.
            curve->KeySet(key, time, value, FbxAnimCurveDef::eInterpolationLinear);
        }
        curve->KeyModifyEnd();
    }
    if (property == 0) {
        FbxAnimCurveFilterUnroll unroll;
        FbxStatus status;
        if (!unroll.Apply(curves, 3, &status)) {
            return fail(scene, FbxError::sdk_failure, "FbxAnimCurveFilterUnroll::Apply", status.GetErrorString());
        }
    }
    return 1;
}

int qcodex_fbx_write(Scene *scene, const char *path, const FbxWriteControl *control) noexcept {
    if (!path) {
        return fail(scene, FbxError::invalid_input, "output path");
    }
    SDK_OBJECT(exporter, FbxExporter::Create(scene->manager, "Writer"));
    const auto destroy = [](FbxExporter *value) {
        value->Destroy();
    };
    std::unique_ptr<FbxExporter, decltype(destroy)> guard(exporter, destroy);
    struct Callback {
        const FbxWriteControl *control;
        bool cancelled = false;
        static bool report(void *context, float percent, const char *status) {
            auto &self = *static_cast<Callback *>(context);
            if (self.control && self.control->progress &&
                !self.control->progress(self.control->context, percent, status)) {
                self.cancelled = true;
            }
            return !self.cancelled;
        }
    } callback{control};
    if (!Callback::report(&callback, 0, "")) {
        return fail(scene, FbxError::cancelled, "export cancelled");
    }
    if (!exporter->Initialize(path, -1, scene->manager->GetIOSettings())) {
        return fail(scene, FbxError::sdk_failure, "FbxExporter::Initialize", exporter->GetStatus().GetErrorString());
    }
    if (!exporter->SetFileExportVersion(scene->file_version.c_str())) {
        return fail(
            scene, FbxError::sdk_failure, "FbxExporter::SetFileExportVersion", exporter->GetStatus().GetErrorString());
    }
    exporter->SetProgressCallback(&Callback::report, &callback);
    const auto success = exporter->Export(scene->scene);
    if (callback.cancelled) {
        return fail(
            scene, FbxError::cancelled, "FbxExporter::Export cancelled", exporter->GetStatus().GetErrorString());
    }
    if (!success) {
        return fail(scene, FbxError::sdk_failure, "FbxExporter::Export", exporter->GetStatus().GetErrorString());
    }
    return 1;
}
}

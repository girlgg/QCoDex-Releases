#include "Delivery.h"
#include "StaticMeshOperations.h"
#include "Animation/Skeleton.h"
#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "ReferenceSkeleton.h"
#include "SkeletalMeshAttributes.h"
#include "Serialization/MemoryReader.h"
#include "ObjectTools.h"

namespace QCoDex {
    namespace {
        using UE::AnimationCore::FBoneWeight;
        /// @brief 来源 Z 向上，反射 Y 改变手性。平移先转为厘米，再应用选定的导出比例。
        bool Transform(const FObject &value, double scale, FTransform &output) {
            if (!value) {
                return false;
            }
            const auto &p = value->GetArrayField(TEXT("translation"));
            const auto &q = value->GetArrayField(TEXT("rotation"));
            if (p.Num() != 3 || q.Num() != 4) {
                return false;
            }
            FQuat rotation(-q[0]->AsNumber(), q[1]->AsNumber(), -q[2]->AsNumber(), q[3]->AsNumber());
            if (!rotation.IsNormalized()) {
                rotation.Normalize();
            }
            output = FTransform(rotation, FVector(p[0]->AsNumber(), -p[1]->AsNumber(), p[2]->AsNumber()) * scale);
            return output.IsValid();
        }
        FObject OptionalObject(const FObject &object, const TCHAR *name) {
            const FObject *value = nullptr;
            return object->TryGetObjectField(name, value) ? *value : nullptr;
        }

        /// @brief 为 UE 单根和父级优先约束建立来源索引到实际骨骼的映射。标识和原始顺序留在附件。
        bool BuildRig(USkeletalMesh &mesh, const FObject &rig, double scale, TArray<int32> &indices) {
            const auto &bones = rig->GetArrayField(TEXT("bones"));
            if (bones.IsEmpty() || bones.Num() >= 65535) {
                return false;
            }
            TArray<FTransform> worlds;
            TArray<int32> parents;
            int32 roots = 0;
            for (const auto &entry : bones) {
                const auto &item = entry->AsObject();
                if (!item ||
                    !Transform(OptionalObject(item, TEXT("reference_world")), scale, worlds.AddDefaulted_GetRef())) {
                    return false;
                }
                int32 parent = INDEX_NONE;
                if (!item->TryGetNumberField(TEXT("parent"), parent)) {
                    ++roots;
                } else if (!bones.IsValidIndex(parent)) {
                    return false;
                }
                parents.Add(parent);
            }
            indices.Init(INDEX_NONE, bones.Num());
            auto &reference = mesh.GetRefSkeleton();
            FReferenceSkeletonModifier edit(reference, nullptr);
            TSet<FName> used;
            if (roots > 1) {
                const FName root(TEXT("QCoDex_Root"));
                edit.Add(FMeshBoneInfo(root, root.ToString(), INDEX_NONE), FTransform::Identity);
                used.Add(root);
            }
            int32 remaining = bones.Num();
            while (remaining) {
                const int32 previous = remaining;
                for (int32 i = 0; i < bones.Num(); ++i) {
                    const int32 parent = parents[i];
                    if (indices[i] != INDEX_NONE || (parent != INDEX_NONE && indices[parent] == INDEX_NONE)) {
                        continue;
                    }
                    const auto &item = bones[i]->AsObject();
                    FString label;
                    if (!item->TryGetStringField(TEXT("name"), label) || label.IsEmpty()) {
                        label = item->GetStringField(TEXT("identifier"));
                    }
                    label = ObjectTools::SanitizeObjectName(label).Left(120);
                    FName name(*label);
                    while (name.IsNone() || used.Contains(name)) {
                        label += FString::Printf(TEXT("_%d"), i);
                        name = FName(*label);
                    }
                    used.Add(name);
                    const auto local =
                        parent == INDEX_NONE ? worlds[i] : worlds[i].GetRelativeTransform(worlds[parent]);
                    const int32 mapped = parent == INDEX_NONE ? (roots > 1 ? 0 : INDEX_NONE) : indices[parent];
                    indices[i] = reference.GetRawBoneNum();
                    edit.Add(FMeshBoneInfo(name, label, mapped), local);
                    --remaining;
                }
                if (previous == remaining) {
                    return false;
                }
            }
            for (const auto &entry : rig->GetArrayField(TEXT("attachment_frames"))) {
                const auto &frame = entry->AsObject();
                FTransform local;
                if (!frame || !Transform(OptionalObject(frame, TEXT("local")), scale, local)) {
                    return false;
                }
                const int32 bone = frame->GetIntegerField(TEXT("bone"));
                if (!indices.IsValidIndex(bone)) {
                    return false;
                }
                auto *socket = NewObject<USkeletalMeshSocket>(&mesh);
                socket->SocketName = FName(*frame->GetStringField(TEXT("identifier")));
                socket->BoneName = reference.GetRawRefBoneInfo()[indices[bone]].Name;
                socket->RelativeLocation = local.GetTranslation();
                socket->RelativeRotation = local.Rotator();
                mesh.GetMeshOnlySocketList().Add(socket);
            }
            return true;
        }

        /// @brief 只借用当前来源曲面的连续流，长度按剩余字节校验。与 Blender 共用局部通道顺序。
        template<typename T> bool ReadArray(FArchive &reader, TArray<T> &values) {
            uint64 size = 0;
            reader << size;
            if (reader.IsError() || size > MAX_int32 || size > uint64(reader.TotalSize() - reader.Tell()) / sizeof(T)) {
                return false;
            }
            values.SetNumUninitialized(int32(size));
            if (size) {
                reader.Serialize(values.GetData(), size * sizeof(T));
            }
            return !reader.IsError();
        }

        template<typename T> bool ReadLayers(FArchive &reader, TArray<TArray<T>> &layers, int32 vertices) {
            uint64 size = 0;
            reader << size;
            if (reader.IsError() || size > 65536) {
                return false;
            }
            layers.SetNum(int32(size));
            for (auto &layer : layers) {
                if (!ReadArray(reader, layer) || (!layer.IsEmpty() && layer.Num() != vertices)) {
                    return false;
                }
            }
            return true;
        }

        bool Weights(const FObject &skin,
            int32 vertex,
            const FArray *mapping,
            const TArray<int32> &indices,
            TArray<FBoneWeight> &out) {
            out.Reset();
            if (!skin) {
                out.Emplace(0, 1.f);
                return true;
            }
            const auto &weights = skin->GetArrayField(TEXT("weights"));
            const auto &joints = skin->GetArrayField(TEXT("joints"));
            if (!weights.IsValidIndex(vertex) || !joints.IsValidIndex(vertex)) {
                return false;
            }
            const auto &w = weights[vertex]->AsArray();
            const auto &j = joints[vertex]->AsArray();
            if (w.Num() != 8 || j.Num() != 8) {
                return false;
            }
            for (int32 i = 0; i < 8; ++i) {
                float weight = float(w[i]->AsNumber());
                if (weight == 0) {
                    continue;
                }
                int32 index;
                if (!(weight > 0 && weight <= 1) || !j[i]->TryGetNumber(index) ||
                    (mapping && (!mapping->IsValidIndex(index) || !(*mapping)[index]->TryGetNumber(index))) ||
                    !indices.IsValidIndex(index)) {
                    return false;
                }
                const int32 bone = indices[index];
                auto *prior = out.FindByPredicate([bone](const FBoneWeight &entry) {
                    return entry.GetBoneIndex() == bone;
                });
                if (prior) {
                    *prior = FBoneWeight(bone, FMath::Min(1.f, prior->GetWeight() + weight));
                } else {
                    out.Emplace(bone, weight);
                }
            }
            return !out.IsEmpty();
        }

        bool Surface(FArchive &reader,
            FMeshDescription &description,
            const FObject &item,
            const TArray<FObject> &instances,
            const TMap<int32, FTransform> &placements,
            const TArray<int32> &indices,
            double scale,
            FName slotName,
            FBox &bounds,
            bool &normalsMissing,
            bool &tangentsMissing) {
            TArray<FVector3f> positions, normals;
            TArray<FVector4f> tangents;
            TArray<FIntVector> triangles;
            TArray<TArray<FVector2f>> uv;
            TArray<TArray<uint32>> colors;
            if (!ReadArray(reader, positions) || positions.IsEmpty() || !ReadArray(reader, triangles) ||
                triangles.IsEmpty() || !ReadArray(reader, normals) || !ReadArray(reader, tangents) ||
                (!normals.IsEmpty() && normals.Num() != positions.Num()) ||
                (!tangents.IsEmpty() && tangents.Num() != positions.Num()) ||
                !ReadLayers(reader, uv, positions.Num()) || !ReadLayers(reader, colors, positions.Num())) {
                return false;
            }
            normalsMissing |= normals.IsEmpty();
            tangentsMissing |= tangents.IsEmpty();
            FSkeletalMeshAttributes attrs(description);
            auto uvs = attrs.GetVertexInstanceUVs();
            const int32 layers = FMath::Min(uv.Num(), indices.IsEmpty() ? 8 : 4);
            if (uvs.GetNumChannels() < layers) {
                uvs.SetNumChannels(layers);
            }
            const auto group = description.CreatePolygonGroup();
            attrs.GetPolygonGroupMaterialSlotNames()[group] = slotName;
            const auto skin = OptionalObject(item, TEXT("skin"));
            TArray<FBoneWeight> weights;
            for (const auto &node : instances) {
                const auto *placement =
                    node ? placements.Find(node->GetIntegerField(TEXT("id"))) : &FTransform::Identity;
                const FArray *mapping = nullptr;
                if (!placement || (node && !node->TryGetArrayField(TEXT("bone_map"), mapping))) {
                    return false;
                }
                const auto direction = [&](FVector3f v) {
                    v.Y = -v.Y;
                    return FVector3f(placement->TransformVectorNoScale(FVector(v)));
                };
                TArray<FVertexID> vertices;
                vertices.Reserve(positions.Num());
                for (int32 i = 0; i < positions.Num(); ++i) {
                    const auto id = description.CreateVertex();
                    vertices.Add(id);
                    const auto position = FVector(direction(positions[i])) * scale + placement->GetTranslation();
                    if (position.ContainsNaN()) {
                        return false;
                    }
                    bounds += position;
                    attrs.GetVertexPositions()[id] = FVector3f(position);
                    if (!indices.IsEmpty()) {
                        if (!Weights(skin, i, mapping, indices, weights)) {
                            return false;
                        }
                        attrs.GetVertexSkinWeights().Set(id, weights);
                    }
                }
                for (const auto &triangle : triangles) {
                    TArray<FVertexInstanceID, TInlineAllocator<3>> corners;
                    for (int32 corner = 0; corner < 3; ++corner) {
                        const int32 i = triangle[corner];
                        if (!vertices.IsValidIndex(i)) {
                            return false;
                        }
                        const auto id = description.CreateVertexInstance(vertices[i]);
                        corners.Add(id);
                        if (!normals.IsEmpty()) {
                            attrs.GetVertexInstanceNormals()[id] = direction(normals[i]);
                        }
                        if (!tangents.IsEmpty()) {
                            attrs.GetVertexInstanceTangents()[id] = direction(FVector3f(tangents[i]));
                            attrs.GetVertexInstanceBinormalSigns()[id] = -tangents[i].W;
                        }
                        for (int32 layer = 0; layer < layers; ++layer) {
                            if (!uv[layer].IsEmpty()) {
                                uvs.Set(id, layer, uv[layer][i]);
                            }
                        }
                        if (!colors.IsEmpty() && !colors[0].IsEmpty()) {
                            const uint32 c = colors[0][i];
                            attrs.GetVertexInstanceColors()[id] =
                                FVector4f(c & 255, (c >> 8) & 255, (c >> 16) & 255, c >> 24) / 255.f;
                        }
                    }
                    description.CreateTriangle(group, corners);
                }
            }
            return true;
        }
    }

    UStaticMesh *FDelivery::MapMesh(FArchive &reader, const FObject &item, int32 index, double scale) {
        FMeshDescription description;
        FStaticMeshAttributes attributes(description);
        attributes.Register();
        bool normalsMissing = false, tangentsMissing = false;
        FBox bounds(ForceInit);
        const FName slot(*FString::Printf(TEXT("Slot_%d"), item->GetIntegerField(TEXT("slot"))));
        if (!Surface(
                reader, description, item, {FObject{}}, {}, {}, scale, slot, bounds, normalsMissing, tangentsMissing) ||
            description.Vertices().Num() != item->GetIntegerField(TEXT("vertices")) ||
            description.Triangles().Num() != item->GetIntegerField(TEXT("triangles"))) {
            return nullptr;
        }
        const FString name = FString::Printf(TEXT("Mesh_%d"), index);
        auto *package = Package(name);
        if (!package) {
            return nullptr;
        }
        auto *mesh = NewObject<UStaticMesh>(package, *name, RF_Public | RF_Standalone);
        Assets.Emplace(mesh);
        int32 binding = item->GetIntegerField(TEXT("slot"));
        if (!MapSlots.IsEmpty() && !MapSlots.IsValidIndex(binding)) {
            return nullptr;
        }
        auto *material = MapSlots.IsEmpty() ? nullptr : MapSlots[binding];
        mesh->GetStaticMaterials().Emplace(material ? material : UMaterial::GetDefaultMaterial(MD_Surface), slot, slot);
        auto &settings = mesh->AddSourceModel().BuildSettings;
        settings.bRecomputeNormals = normalsMissing;
        settings.bRecomputeTangents = tangentsMissing;
        settings.bGenerateLightmapUVs = false;
        settings.bRemoveDegenerates = false;
        settings.bUseFullPrecisionUVs = true;
        mesh->CreateMeshDescription(0, MoveTemp(description));
        mesh->CommitMeshDescription(0);
        mesh->Build(true);
        return mesh;
    }

    bool FDelivery::BuildMesh(FString &message) {
        message = TEXT("Invalid model coordinate system or skeleton");
        const auto first = Documents[0]->AsObject();
        if (!first) {
            return false;
        }
        const double units = first->GetNumberField(TEXT("units_per_meter"));
        if (units <= 0 || first->GetIntegerField(TEXT("source_up_axis")) != 2) {
            return false;
        }
        const double scale = first->GetNumberField(TEXT("scale")) * 100.0 / units;
        FObject rig;
        TMap<int32, FObject> nodes;
        if (Graph) {
            rig = OptionalObject(Graph, TEXT("character_skeleton"));
            if (!rig) {
                rig = OptionalObject(Graph, TEXT("weapon_skeleton"));
            }
            for (const auto &entry : Graph->GetArrayField(TEXT("nodes"))) {
                auto node = entry->AsObject();
                if (!node) {
                    return false;
                }
                const int32 id = node->GetIntegerField(TEXT("id"));
                if (nodes.Contains(id)) {
                    return false;
                }
                nodes.Add(id, node);
                if (auto placement = OptionalObject(node, TEXT("placement"))) {
                    if (!Transform(placement, scale, Raw->NodePlacements.Add(id))) {
                        return false;
                    }
                }
            }
            if (!rig) {
                return false;
            }
        } else {
            rig = OptionalObject(first, TEXT("skeleton"));
        }
        USkeletalMesh *skinned = nullptr;
        UStaticMesh *fixed = nullptr;
        USkeleton *skeleton = nullptr;
        TArray<int32> indices;
        const int32 retained = Previous ? Previous->SourceLods.Num() : 0;
        if (Existing) {
            message = TEXT("Incompatible local mesh, skeleton or LOD structure");
            skinned = Cast<USkeletalMesh>(Existing);
            fixed = Cast<UStaticMesh>(Existing);
            if (skinned) {
                if (skinned->GetLODNum() != retained || skinned->GetMaterials().Num() != Previous->SlotKeys.Num()) {
                    return false;
                }
                Raw->SourceBoneNames = Previous->SourceBoneNames;
                for (auto name : Raw->SourceBoneNames) {
                    auto index = skinned->GetRefSkeleton().FindRawBoneIndex(name);
                    if (index == INDEX_NONE) {
                        return false;
                    }
                    indices.Add(index);
                }
            } else if (!fixed || fixed->GetNumSourceModels() != retained ||
                fixed->GetStaticMaterials().Num() != Previous->SlotKeys.Num()) {
                return false;
            }
        } else {
            auto *package = Package(TEXT("Mesh"));
            if (!package) {
                return false;
            }
            if (rig && !rig->GetArrayField(TEXT("bones")).IsEmpty()) {
                auto *skeletonPackage = Package(TEXT("Skeleton"));
                if (!skeletonPackage) {
                    return false;
                }
                skeleton = NewObject<USkeleton>(skeletonPackage, TEXT("Skeleton"), RF_Public | RF_Standalone);
                skinned = NewObject<USkeletalMesh>(package, TEXT("Mesh"), RF_Public | RF_Standalone);
                Assets.Emplace(skeleton);
                Assets.Emplace(skinned);
                if (!BuildRig(*skinned, rig, scale, indices)) {
                    return false;
                }
                for (int32 index : indices) {
                    Raw->SourceBoneNames.Add(skinned->GetRefSkeleton().GetBoneName(index));
                }
                skinned->SetSkeleton(skeleton);
                skinned->CalculateInvRefMatrices();
            } else {
                fixed = NewObject<UStaticMesh>(package, TEXT("Mesh"), RF_Public | RF_Standalone);
                Assets.Emplace(fixed);
            }
        }
        // 复用首次导入的姿态换算。只更新当前网格的绑定姿态，不改共享 USkeleton。
        TArray<FTransform> poses;
        TStrongObjectPtr<USkeletalMesh> oldRig, newRig;
        if (PreviousRig && skinned) {
            message = TEXT("Incompatible hierarchy or locally edited reference pose");
            oldRig.Reset(NewObject<USkeletalMesh>());
            newRig.Reset(NewObject<USkeletalMesh>());
            TArray<int32> oldMap, newMap;
            if (!rig || !BuildRig(*oldRig, PreviousRig, PreviousScale, oldMap) ||
                !BuildRig(*newRig, rig, scale, newMap) || oldMap != indices || newMap != indices) {
                return false;
            }
            const auto &oldBones = PreviousRig->GetArrayField(TEXT("bones"));
            const auto &newBones = rig->GetArrayField(TEXT("bones"));
            const auto &local = skinned->GetRefSkeleton();
            const auto &prior = oldRig->GetRefSkeleton();
            const auto &updated = newRig->GetRefSkeleton();
            poses = local.GetRawRefBonePose();
            for (int32 i = 0; i < indices.Num(); ++i) {
                const int32 bone = indices[i];
                if (oldBones[i]->AsObject()->GetStringField(TEXT("identifier")) !=
                        newBones[i]->AsObject()->GetStringField(TEXT("identifier")) ||
                    prior.GetRawParentIndex(bone) != updated.GetRawParentIndex(bone) ||
                    local.GetRawParentIndex(bone) != prior.GetRawParentIndex(bone)) {
                    return false;
                }
                const auto &before = prior.GetRawRefBonePose()[bone];
                const auto &after = updated.GetRawRefBonePose()[bone];
                if (!before.Equals(after)) {
                    if (!poses[bone].Equals(before)) {
                        return false;
                    }
                    poses[bone] = after;
                }
            }
        }
        const auto hash = [&](int32 lod) {
            const auto *description = skinned ? skinned->GetMeshDescription(lod) : fixed->GetMeshDescription(lod);
            return description ? FStaticMeshOperations::ComputeSHAHash(*description, true).ToString() : FString();
        };
        Raw->MeshHashes.SetNum(Levels);
        for (int32 lod = 0; lod < retained; ++lod) {
            if (Previous->MeshHashes.IsValidIndex(lod)) {
                Raw->MeshHashes[lod] = Previous->MeshHashes[lod];
            }
            if (Changed.Contains(lod) && (Raw->MeshHashes[lod].IsEmpty() || Raw->MeshHashes[lod] != hash(lod))) {
                message = TEXT("Incompatible local mesh edits. Keep your edits or select another destination");
                return false;
            }
        }
        TMap<int32, FMeshDescription> additions;
        TArray<bool> needNormals, needTangents;
        needNormals.SetNumZeroed(Levels);
        needTangents.SetNumZeroed(Levels);
        TArray<UMaterial *> bindings;
        FMemoryReader reader(Raw->Geometry);
        FBox bounds(ForceInit);
        TMap<UMaterial *, FName> names;
        TArray<int32> triangleCounts;
        triangleCounts.SetNumZeroed(Levels);
        int32 previous = INDEX_NONE;
        for (int32 lod = 0; lod < Levels; ++lod) {
            message = FString::Printf(TEXT("Invalid geometry or binding at LOD %d"), lod);
            FMeshDescription description;
            FSkeletalMeshAttributes attributes(description);
            if (skinned) {
                attributes.Register();
                const auto &ref = skinned->GetRefSkeleton();
                for (int32 i = 0; i < ref.GetRawBoneNum(); ++i) {
                    const auto bone = attributes.CreateBone();
                    attributes.GetBoneNames()[bone] = ref.GetBoneName(i);
                    attributes.GetBoneParentIndices()[bone] = ref.GetParentIndex(i);
                    attributes.GetBonePoses()[bone] = poses.IsEmpty() ? ref.GetRawRefBonePose()[i] : poses[i];
                }
            } else {
                attributes.FStaticMeshAttributes::Register();
            }
            bool normalsMissing = false, tangentsMissing = false;
            for (int32 part = 0; part < Parts; ++part) {
                const auto doc = Documents[lod * Parts + part]->AsObject();
                if (!doc) {
                    return false;
                }
                const int32 number = doc->GetIntegerField(TEXT("lod"));
                if ((part == 0 && number <= previous) || (part != 0 && number != previous)) {
                    return false;
                }
                previous = number;
                if (!part) {
                    Raw->SourceLods.Add(number);
                }
                TArray<FObject> instances;
                if (Graph) {
                    for (const auto &id : doc->GetArrayField(TEXT("node_ids"))) {
                        auto node = nodes.FindRef(int32(id->AsNumber()));
                        if (!node || node->GetStringField(TEXT("asset_id")) != doc->GetStringField(TEXT("asset_id"))) {
                            return false;
                        }
                        instances.Add(node);
                    }
                } else {
                    instances.Add(nullptr);
                }
                TArray<UMaterial *> slots;
                if (instances.IsEmpty() || !ReadMaterials(doc, slots)) {
                    return false;
                }
                for (const auto &entry : doc->GetArrayField(TEXT("meshes"))) {
                    auto item = entry->AsObject();
                    if (!item) {
                        return false;
                    }
                    const int32 slot = item->GetIntegerField(TEXT("material_slot"));
                    if (!slots.IsValidIndex(slot)) {
                        return false;
                    }
                    auto *material = slots[slot];
                    if (!names.Contains(material)) {
                        const int32 index = bindings.Add(material);
                        const auto key = MaterialKeys.FindRef(material);
                        Raw->SlotKeys.Add(key);
                        FName name = material ? material->GetFName() : FName(TEXT("Unbound"));
                        if (Previous && Previous->SlotKeys.IsValidIndex(index)) {
                            const auto &prior = Previous->SlotKeys[index];
                            if (prior.Left(prior.Find(TEXT("|"))) != key.Left(key.Find(TEXT("|")))) {
                                message = TEXT("Incompatible material slot order");
                                return false;
                            }
                            name = skinned ? skinned->GetMaterials()[index].ImportedMaterialSlotName
                                           : fixed->GetStaticMaterials()[index].ImportedMaterialSlotName;
                        }
                        names.Add(material, name);
                    }
                    if (Changed.Contains(lod) &&
                        !Surface(reader,
                            description,
                            item,
                            instances,
                            Raw->NodePlacements,
                            indices,
                            scale,
                            names[material],
                            bounds,
                            normalsMissing,
                            tangentsMissing)) {
                        return false;
                    }
                }
            }
            if (!Raw->GeometryEnds.IsEmpty()) {
                if (!Changed.Contains(lod)) {
                    reader.Seek(Raw->GeometryEnds[lod]);
                } else if (reader.Tell() != Raw->GeometryEnds[lod]) {
                    return false;
                }
            }
            if (!Changed.Contains(lod)) {
                continue;
            }
            if (description.Triangles().Num() == 0) {
                return false;
            }
            UE_LOG(LogTemp,
                Display,
                TEXT("QCoDex: source LOD %d -> %d: %d vertices, %d triangles, %d bones"),
                previous,
                lod,
                description.Vertices().Num(),
                description.Triangles().Num(),
                indices.Num());
            triangleCounts[lod] = description.Triangles().Num();
            additions.Add(lod, MoveTemp(description));
            needNormals[lod] = normalsMissing;
            needTangents[lod] = tangentsMissing;
        }
        if (reader.IsError() || !reader.AtEnd() || (Previous && bindings.Num() < Previous->SlotKeys.Num())) {
            return false;
        }
        // 先完整验证来源与层映射，保留已有 MeshDescription、插槽替换和编辑过的材质。
        if (Existing) {
            Existing->Modify();
        }
        if (!poses.IsEmpty()) {
            {
                FReferenceSkeletonModifier edit(skinned->GetRefSkeleton(), skinned->GetSkeleton());
                for (int32 index : indices) {
                    edit.UpdateRefPoseTransform(index, poses[index]);
                }
            }
            skinned->GetRefBasesInvMatrix().Reset();
            skinned->CalculateInvRefMatrices();
            const auto &prior = oldRig->GetMeshOnlySocketList();
            const auto &next = newRig->GetMeshOnlySocketList();
            for (USkeletalMeshSocket *socket : skinned->GetMeshOnlySocketList()) {
                for (int32 i = 0; i < prior.Num() && i < next.Num(); ++i) {
                    if (socket && socket->SocketName == prior[i]->SocketName &&
                        socket->SocketName == next[i]->SocketName && socket->BoneName == prior[i]->BoneName &&
                        socket->RelativeLocation.Equals(prior[i]->RelativeLocation) &&
                        socket->RelativeRotation.Equals(prior[i]->RelativeRotation)) {
                        socket->RelativeLocation = next[i]->RelativeLocation;
                        socket->RelativeRotation = next[i]->RelativeRotation;
                        socket->BoneName = next[i]->BoneName;
                    }
                }
            }
        }
        for (int32 index = 0; index < bindings.Num(); ++index) {
            auto *material = bindings[index];
            if (Previous && Previous->SlotKeys.IsValidIndex(index)) {
                const auto &key = Previous->SlotKeys[index];
                auto *old = Previous->ImportedMaterials.FindRef(key).Get();
                if (old && !old->GetOutermost()->IsDirty() && old->StateId == Previous->MaterialStates.FindRef(key)) {
                    if (skinned && skinned->GetMaterials()[index].MaterialInterface == old) {
                        skinned->GetMaterials()[index].MaterialInterface = material;
                    } else if (fixed && fixed->GetStaticMaterials()[index].MaterialInterface == old) {
                        fixed->GetStaticMaterials()[index].MaterialInterface = material;
                    }
                }
                continue;
            }
            if (skinned) {
                skinned->GetMaterials().Emplace(material, names[material], names[material]);
            } else {
                fixed->GetStaticMaterials().Emplace(material, names[material], names[material]);
            }
        }
        for (int32 lod = 0; lod < Levels; ++lod) {
            if (!Changed.Contains(lod)) {
                continue;
            }
            auto &description = additions[lod];
            const bool normalsMissing = needNormals[lod];
            const bool tangentsMissing = needTangents[lod];
            if (skinned) {
                if (lod >= retained) {
                    skinned->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel());
                    auto &info = skinned->AddLODInfo();
                    info.ScreenSize.Default = FMath::Pow(0.5f, float(lod));
                    info.BuildSettings.bRecomputeNormals = normalsMissing;
                    info.BuildSettings.bRecomputeTangents = tangentsMissing;
                    // UE 的默认减面比例为 0.5，每层都必须明确使用本层实际导入的拓扑。
                    info.ReductionSettings.BaseLOD = lod;
                    info.ReductionSettings.NumOfTrianglesPercentage = 1;
                    info.ReductionSettings.NumOfVertPercentage = 1;
                    info.ReductionSettings.MaxDeviationPercentage = 0;
                    info.ReductionSettings.MaxBonesPerVertex = 8;
                    info.BuildSettings.BoneInfluenceLimit = 8;
                    info.BuildSettings.bRemoveDegenerates = false;
                    info.BuildSettings.bUseHighPrecisionTangentBasis = true;
                    info.BuildSettings.bUseHighPrecisionSkinWeights = true;
                    info.BuildSettings.bUseFullPrecisionUVs = true;
                }
                if (!skinned->CreateMeshDescription(lod, MoveTemp(description)) ||
                    !skinned->CommitMeshDescription(lod)) {
                    return false;
                }
            } else {
                if (lod >= retained) {
                    auto &model = fixed->AddSourceModel();
                    model.ReductionSettings.BaseLODModel = lod;
                    model.ReductionSettings.PercentTriangles = 1;
                    model.ReductionSettings.PercentVertices = 1;
                    model.BuildSettings.bRecomputeNormals = normalsMissing;
                    model.BuildSettings.bRecomputeTangents = tangentsMissing;
                    model.BuildSettings.bGenerateLightmapUVs = false;
                    model.BuildSettings.bRemoveDegenerates = false;
                    model.BuildSettings.bUseHighPrecisionTangentBasis = true;
                    model.BuildSettings.bUseFullPrecisionUVs = true;
                }
                fixed->CreateMeshDescription(lod, MoveTemp(description));
                fixed->CommitMeshDescription(lod);
            }
        }
        if (Existing) {
            Assets.Emplace(Existing);
        }
        message = TEXT("Unreal mesh build failed");
        if (skinned) {
            if (!Existing || Changed.Num() == Levels) {
                skinned->SetImportedBounds(FBoxSphereBounds(bounds));
            }
            if (!Existing) {
                if (!skeleton->MergeAllBonesToBoneTree(skinned, false)) {
                    return false;
                }
            }
            skinned->PostEditChange();
            FAssetCompilingManager::Get().FinishAllCompilation();
            auto *render = skinned->GetResourceForRendering();
            if (!render || render->LODRenderData.Num() != Levels) {
                return false;
            }
            for (int32 lod = 0; lod < Levels; ++lod) {
                if (!Changed.Contains(lod)) {
                    continue;
                }
                const auto &data = render->LODRenderData[lod];
                UE_LOG(LogTemp,
                    Display,
                    TEXT("QCoDex: built LOD %d: %u vertices, %d triangles, %d sections"),
                    lod,
                    data.GetNumVertices(),
                    data.GetTotalFaces(),
                    data.RenderSections.Num());
                if (data.GetTotalFaces() != triangleCounts[lod]) {
                    message = FString::Printf(TEXT("Unreal changed LOD %d triangle count (%d -> %d)"),
                        lod,
                        triangleCounts[lod],
                        data.GetTotalFaces());
                    return false;
                }
            }

        } else {
            fixed->Build(true);
            if (fixed->GetNumLODs() != Levels) {
                return false;
            }
        }
        for (int32 lod : Changed) {
            Raw->MeshHashes[lod] = hash(lod);
        }
        if (skinned) {
            Raw->Rename(nullptr, skinned, REN_DontCreateRedirectors);
            skinned->AddAssetUserData(Raw.Get());
        } else {
            Raw->Rename(nullptr, fixed, REN_DontCreateRedirectors);
            fixed->AddAssetUserData(Raw.Get());
        }
        return true;
    }
}

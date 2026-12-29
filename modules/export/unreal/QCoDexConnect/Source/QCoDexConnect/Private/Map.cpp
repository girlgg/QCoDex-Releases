#include "Delivery.h"
#include "AssetCompilingManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "StaticMeshResources.h"
#include "StaticMeshAttributes.h"

namespace QCoDex {
    namespace {
        /// @brief 同一原生分区内按网格和镜像分组，保留布局号供回读校验。
        struct FMapGroup {
            TArray<FTransform> Transforms;
            TArray<int32> Placements;
        };
        /// @brief 将 QCI1 列向量仿射矩阵换基到 UE 行向量、反射 Y，并仅换算平移单位。
        bool MapTransform(const float *m, double scale, FTransform &result) {
            const FMatrix matrix(FPlane(m[0], -m[4], m[8], 0),
                FPlane(-m[1], m[5], -m[9], 0),
                FPlane(m[2], -m[6], m[10], 0),
                FPlane(m[3] * scale, -m[7] * scale, m[11] * scale, 1));
            if (matrix.ContainsNaN() || matrix.Determinant() == 0) {
                return false;
            }
            result = FTransform(matrix);
            return !result.ContainsNaN() && result.ToMatrixWithScale().Equals(matrix, 1.e-4);
        }
    }
    bool FDelivery::BuildMap(const FObject &manifest, FArchive &reader, TArray<uint8> &layout, FString &message) {
        const double units = manifest->GetNumberField(TEXT("units_per_meter"));
        const int32 count = manifest->GetIntegerField(TEXT("placements"));
        const int32 direct = manifest->GetIntegerField(TEXT("direct"));
        const FArray *meshes = nullptr, *prototypes = nullptr, *partitions = nullptr;
        if (!FMath::IsFinite(units) || units <= 0 || count <= 0 || direct < 0 || direct > count ||
            count - direct != manifest->GetIntegerField(TEXT("models")) || layout.Num() != 16 + 80LL * count ||
            !manifest->TryGetArrayField(TEXT("meshes"), meshes) || meshes->IsEmpty() ||
            !manifest->TryGetArrayField(TEXT("prototypes"), prototypes) ||
            !manifest->TryGetArrayField(TEXT("partitions"), partitions)) {
            return false;
        }
        const double scale = 100. / units;
        FMemoryReader records(layout);
        uint32 magic = 0, stride = 0;
        uint64 total = 0;
        records << magic << stride << total;
        if (magic != 0x31494351u || stride != 80 || total != uint64(count)) {
            return false;
        }
        TSet<int32> cover;
        const FArray *indices = nullptr;
        if (manifest->TryGetArrayField(TEXT("ground_cover"), indices)) {
            for (const auto &index : *indices) {
                int32 id;
                if (!index->TryGetNumber(id) || id < 0 || id >= count - direct) {
                    return false;
                }
                cover.Add(id + direct);
            }
        }
        TMap<FIntVector, FMapGroup> groups;
        int64 instances = 0;
        for (int32 i = 0; i < count; ++i) {
            message = FString::Printf(TEXT("Invalid map placement %d"), i);
            uint32 fields[8];
            float affine[12];
            records.Serialize(fields, sizeof(fields));
            records.Serialize(affine, sizeof(affine));
            FTransform transform;
            if (fields[0] != uint32(i) || fields[1] >= uint32(prototypes->Num()) || fields[2] != MAX_uint32 ||
                fields[3] >= uint32(partitions->Num()) || fields[4] != uint32(i >= direct) || fields[5] ||
                fields[6] != MAX_uint32 || fields[7] != MAX_uint32 || !MapTransform(affine, scale, transform)) {
                return false;
            }
            const auto &proto = (*prototypes)[fields[1]];
            const FArray *parts = nullptr;
            if (proto->Type != EJson::Object || !proto->AsObject()->TryGetArrayField(TEXT("meshes"), parts) ||
                parts->IsEmpty()) {
                return false;
            }
            for (const auto &part : *parts) {
                int32 mesh = 0;
                if (!part->TryGetNumber(mesh) || !meshes->IsValidIndex(mesh)) {
                    return false;
                }
                auto &group = groups.FindOrAdd(FIntVector(
                    mesh, fields[3], (transform.GetDeterminant() < 0 ? 1 : 0) + (cover.Contains(i) ? 2 : 0)));
                group.Transforms.Add(transform);
                group.Placements.Add(i);
                ++instances;
            }
        }

        TArray<UStaticMesh *> library;
        for (int32 i = 0; i < meshes->Num(); ++i) {
            message = FString::Printf(TEXT("Invalid map mesh %d"), i);
            const auto &item = (*meshes)[i];
            if (item->Type != EJson::Object) {
                return false;
            }
            auto *mesh = MapMesh(reader, item->AsObject(), i, scale);
            if (!mesh) {
                return false;
            }
            library.Add(mesh);
        }
        if (reader.IsError() || !reader.AtEnd()) {
            return false;
        }
        FAssetCompilingManager::Get().FinishAllCompilation();
        int64 triangles = 0, omitted = 0;
        for (int32 i = 0; i < library.Num(); ++i) {
            const auto *data = library[i]->GetRenderData();
            const auto *description = library[i]->GetMeshDescription(0);
            const int32 expected = (*meshes)[i]->AsObject()->GetIntegerField(TEXT("triangles"));
            if (!description || description->Triangles().Num() != expected || !data || data->LODResources.IsEmpty()) {
                message = FString::Printf(TEXT("Map mesh %d lost source geometry"), i);
                return false;
            }
            const int32 actual = data->LODResources[0].GetNumTriangles();
            if (actual != expected) {
                // UE 构建渲染索引时会剔除重合顶点面。源 MeshDescription 仍须保留全部面。
                const auto positions = FStaticMeshConstAttributes(*description).GetVertexPositions();
                int32 coincident = 0;
                for (const auto id : description->Triangles().GetElementIDs()) {
                    const auto vertices = description->GetTriangleVertices(id);
                    const auto a = positions[vertices[0]], b = positions[vertices[1]], c = positions[vertices[2]];
                    if (a == b || a == c || b == c) {
                        ++coincident;
                    }
                }
                if (!actual || expected - actual != coincident) {
                    message = FString::Printf(TEXT("Map mesh %d changed triangle count (%d -> %d, %d coincident)"),
                        i,
                        expected,
                        actual,
                        coincident);
                    return false;
                }
                omitted += coincident;
            }
            triangles += actual;
        }
        message = TEXT("Could not construct map level");
        auto *package = Package(TEXT("Map"));
        if (!package) {
            return false;
        }
        auto *world = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), package, false);
        if (!world) {
            return false;
        }
        ON_SCOPE_EXIT {
            world->DestroyWorld(false);
        };
        world->SetFlags(RF_Public | RF_Standalone);
        Assets.Emplace(world);
        TMap<int32, AActor *> actors;
        for (const auto &pair : groups) {
            const auto &key = pair.Key;
            auto *&actor = actors.FindOrAdd(key.Y);
            if (!actor) {
                actor = world->SpawnActor<AActor>();
                if (!actor) {
                    return false;
                }
                actor->SetActorLabel(FString::Printf(TEXT("QC_%d "), key.Y) + (*partitions)[key.Y]->AsString());
                auto *root = NewObject<USceneComponent>(actor);
                root->SetMobility(EComponentMobility::Static);
                actor->SetRootComponent(root);
                actor->AddInstanceComponent(root);
                root->RegisterComponent();
            }
            auto *component = NewObject<UInstancedStaticMeshComponent>(actor);
            component->SetMobility(EComponentMobility::Static);
            component->SetupAttachment(actor->GetRootComponent());
            component->SetStaticMesh(library[key.X]);
            component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            component->SetCanEverAffectNavigation(false);
            if (key.Z & 2) {
                component->ComponentTags.Add(FName(TEXT("GroundCover")));
            }
            component->ComponentTags.Add(FName(*FString::Printf(TEXT("QC_Mesh_%d"), key.X)));
            actor->AddInstanceComponent(component);
            component->NumCustomDataFloats = 1;
            component->AddInstances(pair.Value.Transforms, false, false, false);
            if (component->GetInstanceCount() != pair.Value.Transforms.Num()) {
                return false;
            }
            for (int32 i = 0; i < pair.Value.Placements.Num(); ++i) {
                component->SetCustomDataValue(i, 0, float(pair.Value.Placements[i]), false);
            }
            component->RegisterComponent();
        }
        if (!Save(message)) {
            return false;
        }
        message = FString::Printf(
            TEXT(
                "%s/Map: %d meshes, %lld render triangles (%lld coincident omitted), %d placements, %lld instances, %d groups"),
            *Folder,
            library.Num(),
            triangles,
            omitted,
            count,
            instances,
            groups.Num());
        return true;
    }
}

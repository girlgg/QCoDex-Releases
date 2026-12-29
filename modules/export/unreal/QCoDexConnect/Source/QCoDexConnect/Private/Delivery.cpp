#include "Delivery.h"
#include "Engine/World.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "ImageUtils.h"
#include "ImageCore.h"
#include "ObjectTools.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "MaterialEditingLibrary.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/SavePackage.h"
#include "Windows/WindowsHWrapper.h"
#include <bcrypt.h>

namespace QCoDex {
    namespace {
        bool Verify(const TArray<uint8> &bytes, const FString &digest) {
            uint8 hash[32];
            return BCryptHash(BCRYPT_SHA256_ALG_HANDLE,
                       nullptr,
                       0,
                       const_cast<uint8 *>(bytes.GetData()),
                       bytes.Num(),
                       hash,
                       sizeof(hash)) == 0 &&
                BytesToHex(hash, sizeof(hash)).Equals(digest, ESearchCase::IgnoreCase);
        }
        /// @brief 校验后复用同一只读句柄，模型库和纹理库无需装入单个 32 位数组。
        bool OpenAttachment(const FString &path, const FObject &record, TUniquePtr<FArchive> &reader) {
            if (reader) {
                return false;
            }
            reader.Reset(IFileManager::Get().CreateFileReader(*path));
            int64 size;
            if (!reader || !record->TryGetNumberField(TEXT("bytes"), size) || size <= 0 ||
                reader->TotalSize() != size) {
                return false;
            }
            BCRYPT_HASH_HANDLE handle = nullptr;
            if (BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE, &handle, nullptr, 0, nullptr, 0, 0) != 0) {
                return false;
            }
            ON_SCOPE_EXIT {
                BCryptDestroyHash(handle);
            };
            TArray<uint8> block;
            block.SetNumUninitialized(1024 * 1024);
            while (size > 0) {
                int32 count = int32(FMath::Min<int64>(size, block.Num()));
                reader->Serialize(block.GetData(), count);
                if (reader->IsError() || BCryptHashData(handle, block.GetData(), count, 0) != 0) {
                    return false;
                }
                size -= count;
            }
            reader->Seek(0);
            uint8 digest[32];
            return !reader->IsError() && BCryptFinishHash(handle, digest, sizeof(digest), 0) == 0 &&
                BytesToHex(digest, sizeof(digest))
                    .Equals(record->GetStringField(TEXT("sha256")), ESearchCase::IgnoreCase);
        }
        FString Relative(FString value) {
            value.ReplaceInline(TEXT("\\"), TEXT("/"));
            return value;
        }
        bool Decode(const TArray<uint8> &data, TSharedPtr<FJsonValue> &value) {
            FString json;
            FFileHelper::BufferToString(json, data.GetData(), data.Num());
            return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(json), value) && value.IsValid();
        }
    }

    UPackage *FDelivery::Package(const FString &name) const {
        const FString path = Folder / name;
        auto *existing = FindPackage(nullptr, *path);
        if (!FPackageName::IsValidLongPackageName(path) || (existing && !UPackage::IsEmptyPackage(existing)) ||
            FPackageName::DoesPackageExist(path)) {
            return nullptr;
        }
        return CreatePackage(*path);
    }

    bool FDelivery::Read(const FString &path, FString &message) {
        if (!Raw) {
            Raw.Reset(NewObject<UQCoDexSourceData>());
            if (!FFileHelper::LoadFileToArray(Raw->Manifest, *path)) {
                message = TEXT("Cannot open QCoDex manifest");
                return false;
            }
        }
        TSharedPtr<FJsonValue> root;
        message = TEXT("Invalid QCoDex manifest");
        if (!Decode(Raw->Manifest, root) || root->Type != EJson::Object) {
            return false;
        }
        const auto &manifest = root->AsObject();
        const bool delta = manifest->GetStringField(TEXT("schema")) == TEXT("qcodex.live/2");
        if (!delta && manifest->GetStringField(TEXT("schema")) != TEXT("qcodex.unreal/1")) {
            return false;
        }
        Raw->SourceAssetId = manifest->GetStringField(TEXT("asset_id"));
        Parts = manifest->GetIntegerField(TEXT("parts"));
        Levels = manifest->GetIntegerField(TEXT("lod_count"));
        if (Parts < 1 || Levels < 1 || Levels > MAX_STATIC_MESH_LODS) {
            message = TEXT("Invalid part count or unsupported LOD count");
            return false;
        }
        const FString directory = FPaths::GetPath(path);
        TSet<FString> seen;
        TArray<uint8> bindings;
        int32 records = 0;
        int32 geometryCount = 0;
        TArray<TPair<FObject, TArray<uint8>>> images;
        for (const auto &entry : manifest->GetArrayField(TEXT("files"))) {
            const auto &item = entry->AsObject();
            if (!item) {
                return false;
            }
            const auto file = Relative(item->GetStringField(TEXT("path")));
            const auto role = item->GetStringField(TEXT("role"));
            message = TEXT("Invalid or changed delivery file: ") + file;
            if (file.IsEmpty() || !FPaths::IsRelative(file) || file.Contains(TEXT("..")) || file.Contains(TEXT(":")) ||
                file.StartsWith(TEXT("/")) || seen.Contains(file)) {
                return false;
            }
            FString local = directory;
            TArray<FString> components;
            file.ParseIntoArray(components, TEXT("/"));
            for (const auto &component : components) {
                local = local / component;
                if (GetFileAttributesW(*local) & FILE_ATTRIBUTE_REPARSE_POINT) {
                    return false;
                }
            }
            seen.Add(file);
            TArray<uint8> bytes;
            if (!FFileHelper::LoadFileToArray(bytes, *(directory / file)) ||
                bytes.Num() != item->GetNumberField(TEXT("bytes")) ||
                !Verify(bytes, item->GetStringField(TEXT("sha256")))) {
                return false;
            }
            if (delta && role == TEXT("bindings") && bindings.IsEmpty() &&
                file == FString::FromInt(records) + TEXT(".bindings")) {
                bindings = MoveTemp(bytes);
            } else if (delta && role == TEXT("source") && !bindings.IsEmpty() &&
                file == FString::FromInt(records) + TEXT(".source")) {
                // 紧凑来源记录最后一个字段为 meshes。直接拼回原始 JSON，保留整数宽度和原始浮点文本。
                constexpr ANSICHAR tail[] = "\"meshes\":[]}";
                if (bytes.Num() < int32(sizeof(tail) - 1) ||
                    FMemory::Memcmp(bytes.GetData() + bytes.Num() - (sizeof(tail) - 1), tail, sizeof(tail) - 1)) {
                    return false;
                }
                Raw->Sources.Add(records ? ',' : '[');
                Raw->Sources.Append(bytes.GetData(), bytes.Num() - 3);
                Raw->Sources.Append(bindings);
                Raw->Sources.Add('}');
                bindings.Reset();
                ++records;
            } else if (delta && role == TEXT("geometry") && file == FString::FromInt(geometryCount) + TEXT(".qcgeo")) {
                if (bytes.Num() > MAX_int32 - Raw->Geometry.Num()) {
                    return false;
                }
                Raw->Geometry.Append(bytes);
                if (++geometryCount % Parts == 0) {
                    Raw->GeometryEnds.Add(Raw->Geometry.Num());
                }
            } else if (!delta && role == TEXT("sources") && Raw->Sources.IsEmpty()) {
                Raw->Sources = MoveTemp(bytes);
            } else if (role == TEXT("composition") && Raw->Composition.IsEmpty()) {
                Raw->Composition = MoveTemp(bytes);
            } else if (!delta && role == TEXT("geometry") && Raw->Geometry.IsEmpty()) {
                Raw->Geometry = MoveTemp(bytes);
            } else if (role == TEXT("dependency")) {
                images.Emplace(item, MoveTemp(bytes));
            } else {
                return false;
            }
        }
        if (delta) {
            if (geometryCount != int64(Parts) * Levels || records != geometryCount || !bindings.IsEmpty()) {
                return false;
            }
            Raw->Sources.Add(']');
        }
        TSharedPtr<FJsonValue> sources;
        message = TEXT("Incomplete or incompatible source records");
        if (Raw->Geometry.IsEmpty() || !Decode(Raw->Sources, sources) || sources->Type != EJson::Array ||
            sources->AsArray().Num() != int64(Parts) * Levels) {
            return false;
        }
        Documents = sources->AsArray();
        if (manifest->GetBoolField(TEXT("assembly"))) {
            TSharedPtr<FJsonValue> graph;
            if (!Decode(Raw->Composition, graph) || graph->Type != EJson::Object) {
                return false;
            }
            Graph = graph->AsObject();
        }
        if (Previous) {
            message = TEXT("Incompatible source, skeleton or LOD structure");
            TSharedPtr<FJsonValue> prior;
            const int32 retained = Previous->SourceLods.Num();
            if (!delta || Previous->SourceAssetId != Raw->SourceAssetId || retained > Levels ||
                !Decode(Previous->Sources, prior) || prior->AsArray().Num() != retained * Parts) {
                return false;
            }
            const auto equal = [](const FObject &a, const FObject &b, const TCHAR *key) {
                auto left = a->TryGetField(key);
                auto right = b->TryGetField(key);
                return left && right ? FJsonValue::CompareEqual(*left, *right) : left == right;
            };
            const auto first = prior->AsArray()[0]->AsObject();
            PreviousScale =
                first->GetNumberField(TEXT("scale")) * 100.0 / first->GetNumberField(TEXT("units_per_meter"));
            const auto next = Documents[0]->AsObject();
            const bool resized = !equal(first, next, TEXT("scale")) || !equal(first, next, TEXT("units_per_meter"));
            if (!Graph && (resized || !equal(first, next, TEXT("skeleton")))) {
                const FObject *rig = nullptr;
                if (first->TryGetObjectField(TEXT("skeleton"), rig)) {
                    PreviousRig = *rig;
                } else if (!equal(first, next, TEXT("skeleton"))) {
                    return false;
                }
            }
            TSet<int32> nodes;
            if (Previous->Composition != Raw->Composition || (Graph && resized)) {
                TSharedPtr<FJsonValue> graph;
                if (!Graph || !Decode(Previous->Composition, graph)) {
                    return false;
                }
                for (const auto *field : {TEXT("weapon_skeleton"), TEXT("character_skeleton")}) {
                    const auto old = graph->AsObject();
                    const FObject *rig = nullptr;
                    if ((resized || !equal(old, Graph, field)) && old->TryGetObjectField(field, rig)) {
                        PreviousRig = *rig;
                    }
                }
                TMap<int32, FObject> before;
                for (const auto &value : graph->AsObject()->GetArrayField(TEXT("nodes"))) {
                    before.Add(value->AsObject()->GetIntegerField(TEXT("id")), value->AsObject());
                }
                for (const auto &value : Graph->GetArrayField(TEXT("nodes"))) {
                    auto node = value->AsObject();
                    const auto id = node->GetIntegerField(TEXT("id"));
                    auto old = before.FindRef(id);
                    if (!old || !equal(old, node, TEXT("asset_id"))) {
                        return false;
                    }
                    if (!equal(old, node, TEXT("placement")) || !equal(old, node, TEXT("bone_map"))) {
                        nodes.Add(id);
                    }
                }
            }
            if (Previous->GeometryEnds.Num() != retained) {
                if (Previous->Geometry.Num() > Raw->Geometry.Num() ||
                    FMemory::Memcmp(Previous->Geometry.GetData(), Raw->Geometry.GetData(), Previous->Geometry.Num())) {
                    return false;
                }
            } else {
                for (int32 lod = 0; lod < retained; ++lod) {
                    const int32 start = lod ? Raw->GeometryEnds[lod - 1] : 0;
                    const int32 old = lod ? Previous->GeometryEnds[lod - 1] : 0;
                    const int32 count = Raw->GeometryEnds[lod] - start;
                    if (Previous->GeometryEnds[lod] - old != count || old < 0 ||
                        Previous->GeometryEnds[lod] > Previous->Geometry.Num() ||
                        FMemory::Memcmp(Previous->Geometry.GetData() + old, Raw->Geometry.GetData() + start, count)) {
                        Changed.Add(lod);
                    }
                }
            }
            for (int32 i = 0; i < prior->AsArray().Num(); ++i) {
                auto a = prior->AsArray()[i]->AsObject();
                auto b = Documents[i]->AsObject();
                if (!a || !b || !equal(a, b, TEXT("asset_id")) || !equal(a, b, TEXT("lod")) ||
                    !equal(a, b, TEXT("node_ids"))) {
                    return false;
                }
                if (PreviousRig || !equal(a, b, TEXT("meshes")) || !equal(a, b, TEXT("scale")) ||
                    !equal(a, b, TEXT("units_per_meter"))) {
                    Changed.Add(i / Parts);
                }
                for (const auto &node : b->GetArrayField(TEXT("node_ids"))) {
                    if (nodes.Contains(int32(node->AsNumber()))) {
                        Changed.Add(i / Parts);
                    }
                }
            }
        }
        for (int32 lod = Previous ? Previous->SourceLods.Num() : 0; lod < Levels; ++lod) {
            Changed.Add(lod);
        }
        // 全部附件核验后才开始创建工程对象。
        for (const auto &pair : images) {
            const auto &item = pair.Key;
            const auto &bytes = pair.Value;
            const auto file = Relative(item->GetStringField(TEXT("path")));
            bool srgb = false;
            const FObject *metadata = nullptr;
            const bool hasColorSpace =
                item->TryGetObjectField(TEXT("metadata"), metadata) && (*metadata)->TryGetBoolField(TEXT("srgb"), srgb);
            const auto digest = item->GetStringField(TEXT("sha256")) +
                (hasColorSpace ? (srgb ? TEXT(":srgb") : TEXT(":linear")) : TEXT(":auto"));
            ImageDigests.Add(file, digest);
            auto *cached = Raw->ImportedImages.FindRef(digest).Get();
            if (!cached && Previous) {
                cached = Previous->ImportedImages.FindRef(digest).Get();
            }
            if (cached) {
                Images.Add(file, cached);
                Raw->ImportedImages.Add(digest, cached);
                continue;
            }
            message = TEXT("Cannot create texture: ") + file;
            FImage image;
            if (!FImageUtils::DecompressImage(bytes.GetData(), bytes.Num(), image)) {
                message = TEXT("Unable to decode texture: ") + file;
                return false;
            }
            const auto name = FString::Printf(TEXT("T_%04d_"), Images.Num()) + digest.Left(12) + Suffix;
            auto *package = Package(name);
            if (!package) {
                return false;
            }
            auto *texture = Cast<UTexture2D>(FImageUtils::CreateTexture(
                ETextureClass::TwoD, image, package, name, RF_Public | RF_Standalone, false));
            if (!texture) {
                return false;
            }
            if (hasColorSpace) {
                texture->SRGB = srgb;
            }
            texture->PostEditChange();
            Assets.Emplace(texture);
            Raw->ImportedImages.Add(digest, texture);
            Images.Add(file, texture);
        }
        return true;
    }

    /// @brief 读取已经校验摘要的连续 PNG 范围。按采样方式分开缓存同一张纹理。
    bool FDelivery::MapMaterials(const FObject &data, FArchive &bytes) {
        char magic[4];
        bytes.Serialize(magic, 4);
        if (bytes.IsError() || FMemory::Memcmp(magic, "QCT1", 4)) {
            return false;
        }
        const auto &images = data->GetArrayField(TEXT("images"));
        int64 cursor = 4;
        for (auto &record : images) {
            if (record->Type != EJson::Object) {
                return false;
            }
            auto obj = record->AsObject();
            int64 start, length;
            if (!obj->TryGetNumberField(TEXT("offset"), start) || !obj->TryGetNumberField(TEXT("bytes"), length) ||
                length < 0 || length > MAX_int32 || length > bytes.TotalSize() - cursor ||
                start != (length ? cursor : 0)) {
                return false;
            }
            cursor += length;
        }
        if (cursor != bytes.TotalSize()) {
            return false;
        }
        TArray<UMaterial *> library;
        for (auto &record : data->GetArrayField(TEXT("materials"))) {
            if (record->Type != EJson::Object) {
                return false;
            }
            auto obj = record->AsObject();
            auto name = FString::Printf(TEXT("M_Map_%d"), library.Num());
            auto *package = Package(name);
            if (!package) {
                return false;
            }
            auto *mat = NewObject<UMaterial>(package, *name, RF_Public | RF_Standalone);
            Assets.Emplace(mat);
            library.Add(mat);
            TSet<int32> linked;
            int32 row = 0;
            auto bind = [&](int32 index, const FString &key, EMaterialProperty property) {
                if (index == -1) {
                    return true;
                }
                if (!images.IsValidIndex(index)) {
                    return false;
                }
                linked.Add(index);
                const auto &meta = images[index]->AsObject();
                int32 size = meta->GetIntegerField(TEXT("bytes"));
                if (!size) {
                    return true;
                }
                bool color = property == MP_BaseColor, normal = property == MP_Normal;
                const auto id = FString::Printf(TEXT("T_Map_%d_%d"), index, color ? 1 : normal ? 2 : 0);
                auto *texture = Images.FindRef(id);
                if (!texture) {
                    FImage image;
                    TArray<uint8> png;
                    int64 offset;
                    if (!meta->TryGetNumberField(TEXT("offset"), offset)) {
                        return false;
                    }
                    png.SetNumUninitialized(size);
                    bytes.Seek(offset);
                    bytes.Serialize(png.GetData(), size);
                    if (bytes.IsError() || !FImageUtils::DecompressImage(png.GetData(), size, image)) {
                        return false;
                    }
                    auto *target = Package(id);
                    if (!target) {
                        return false;
                    }
                    texture = Cast<UTexture2D>(FImageUtils::CreateTexture(
                        ETextureClass::TwoD, image, target, id, RF_Public | RF_Standalone, false));
                    if (!texture) {
                        return false;
                    }
                    Assets.Emplace(texture);
                    texture->SRGB = color;
                    if (normal) {
                        texture->CompressionSettings = TC_Normalmap;
                        texture->bFlipGreenChannel = true;
                    } else if (!color) {
                        texture->CompressionSettings = TC_Masks;
                    }
                    texture->PostEditChange();
                    Images.Add(id, texture);
                }
                auto *node = Cast<UMaterialExpressionTextureSampleParameter2D>(
                    UMaterialEditingLibrary::CreateMaterialExpression(mat,
                        UMaterialExpressionTextureSampleParameter2D::StaticClass(),
                        -550 - 350 * (row / 5),
                        330 * (row % 5)));
                if (!node) {
                    return false;
                }
                ++row;
                node->ParameterName = FName(*key);
                node->Texture = texture;
                node->AutoSetSampleType();
                if (property == MP_OpacityMask) {
                    mat->BlendMode = BLEND_Masked;
                    mat->TwoSided = true;
                    mat->OpacityMaskClipValue = .5f;
                }
                return property == MP_MAX ||
                    UMaterialEditingLibrary::ConnectMaterialProperty(
                        node, color || normal ? TEXT("RGB") : TEXT("R"), property);
            };
            auto channel = [&](const TCHAR *key, EMaterialProperty property) {
                int32 index;
                return obj->TryGetNumberField(key, index) && bind(index, key, property);
            };
            if (!channel(TEXT("base_color"), MP_BaseColor) || !channel(TEXT("normal"), MP_Normal) ||
                !channel(TEXT("roughness"), MP_Roughness) || !channel(TEXT("occlusion"), MP_AmbientOcclusion) ||
                !channel(TEXT("mask"), MP_OpacityMask)) {
                return false;
            }
            for (auto &slot : obj->GetArrayField(TEXT("textures"))) {
                if (slot->Type != EJson::Object) {
                    return false;
                }
                auto entry = slot->AsObject();
                int32 index = entry->GetIntegerField(TEXT("image"));
                if (!linked.Contains(index) &&
                    !bind(index, FString::Printf(TEXT("Slot_%d"), entry->GetIntegerField(TEXT("slot"))), MP_MAX)) {
                    return false;
                }
            }
            mat->PostEditChange();
        }
        for (auto &slot : data->GetArrayField(TEXT("slots"))) {
            int32 index;
            if (!slot->TryGetNumber(index) || (index != -1 && !library.IsValidIndex(index))) {
                return false;
            }
            MapSlots.Add(index == -1 ? nullptr : library[index]);
        }
        return true;
    }
    bool FDelivery::ReadMaterials(const FObject &doc, TArray<UMaterial *> &slots) {
        const auto &images = doc->GetArrayField(TEXT("image_paths"));
        TArray<UMaterial *> materials;
        for (const auto &record : doc->GetArrayField(TEXT("materials"))) {
            auto item = record->AsObject();
            if (!item) {
                return false;
            }
            const auto &bindings = item->GetObjectField(TEXT("texture_slots"));
            if (!bindings) {
                return false;
            }
            FString key = item->GetStringField(TEXT("logical_key"));
            int32 baseColor = INDEX_NONE;
            item->TryGetNumberField(TEXT("base_color"), baseColor);
            key += FString::Printf(TEXT("|%d"), baseColor);
            for (const auto &slot : bindings->Values) {
                int32 index;
                if (slot.Value->TryGetNumber(index)) {
                    if (!images.IsValidIndex(index)) {
                        return false;
                    }
                    if (!images[index]->IsNull()) {
                        key += TEXT("|") + FString(slot.Key) + TEXT("=") +
                            ImageDigests.FindRef(Relative(images[index]->AsString()));
                    }
                }
            }
            if (auto **existing = Materials.Find(key)) {
                materials.Add(*existing);
                continue;
            }
            if (Previous) {
                if (auto *prior = Previous->ImportedMaterials.FindRef(key).Get()) {
                    materials.Add(prior);
                    Materials.Add(key, prior);
                    MaterialKeys.Add(prior, key);
                    Raw->ImportedMaterials.Add(key, prior);
                    Raw->MaterialStates.Add(key, Previous->MaterialStates.FindRef(key));
                    continue;
                }
            }
            const auto name = FString::Printf(TEXT("M_%04d"), Materials.Num()) + Suffix;
            auto *package = Package(name);
            if (!package) {
                return false;
            }
            auto *material = NewObject<UMaterial>(package, *name, RF_Public | RF_Standalone);
            Assets.Emplace(material);
            Materials.Add(key, material);
            materials.Add(material);
            int32 row = 0;
            for (const auto &slot : bindings->Values) {
                int32 index;
                if (!slot.Value->TryGetNumber(index) || images[index]->IsNull()) {
                    continue;
                }
                auto *texture = Images.FindRef(Relative(images[index]->AsString()));
                if (!texture) {
                    return false;
                }
                auto *node = Cast<UMaterialExpressionTextureSampleParameter2D>(
                    UMaterialEditingLibrary::CreateMaterialExpression(material,
                        UMaterialExpressionTextureSampleParameter2D::StaticClass(),
                        -600 - (row / 5) * 350,
                        (row % 5) * 330));
                if (!node) {
                    return false;
                }
                ++row;
                node->Texture = texture;
                node->ParameterName = FName(*(TEXT("Slot_") + FString(slot.Key)));
                node->AutoSetSampleType();
                if (index == baseColor &&
                    !UMaterialEditingLibrary::ConnectMaterialProperty(node, TEXT("RGB"), MP_BaseColor)) {
                    return false;
                }
            }
            material->PostEditChange();
            MaterialKeys.Add(material, key);
            Raw->ImportedMaterials.Add(key, material);
            Raw->MaterialStates.Add(key, material->StateId);
        }
        for (const auto &binding : doc->GetArrayField(TEXT("model_slots"))) {
            int32 index = INDEX_NONE;
            if (!binding->AsObject() ||
                (binding->AsObject()->TryGetNumberField(TEXT("material"), index) && !materials.IsValidIndex(index))) {
                return false;
            }
            slots.Add(index == INDEX_NONE ? nullptr : materials[index]);
        }
        return true;
    }

    bool FDelivery::Save(FString &message) {
        FAssetCompilingManager::Get().FinishAllCompilation();
        for (const auto &object : Assets) {
            auto *package = object->GetOutermost();
            const auto filename = FPackageName::LongPackageNameToFilename(package->GetName(),
                object->IsA<UWorld>() ? FPackageName::GetMapPackageExtension()
                                      : FPackageName::GetAssetPackageExtension());
            FSavePackageArgs args;
            args.TopLevelFlags = RF_Public | RF_Standalone;
            args.SaveFlags = SAVE_NoError;
            if ((object.Get() != Existing && IFileManager::Get().FileExists(*filename)) ||
                !UPackage::SavePackage(package, object.Get(), *filename, args)) {
                message = TEXT("Cannot save ") + filename + TEXT("; earlier packages may already be saved");
                return false;
            }
            if (object.Get() != Existing) {
                FAssetRegistryModule::AssetCreated(object.Get());
            }
        }
        message = FString::Printf(TEXT("%s (%d LODs, %d materials, %d textures, %d assets)"),
            *Folder,
            Levels,
            Materials.Num(),
            Images.Num(),
            Assets.Num());
        return true;
    }

    static bool Commit(FDelivery &delivery, const FString &file, FString &message) {
        if (!delivery.Read(file, message) || !delivery.BuildMesh(message)) {
            if (delivery.Existing && delivery.Existing->GetOutermost()->IsDirty()) {
                message += TEXT(". Local changes may remain in memory. Inspect or reload the mesh before saving.");
                return false;
            }
            if (!delivery.Assets.IsEmpty()) {
                FAssetCompilingManager::Get().FinishAllCompilation();
                for (const auto &asset : delivery.Assets) {
                    if (asset.Get() != delivery.Existing) {
                        asset->GetOutermost()->SetDirtyFlag(false);
                        asset->ClearFlags(RF_Public | RF_Standalone);
                        asset->MarkAsGarbage();
                    }
                }
            }
            return false;
        }
        return delivery.Save(message);
    }
    FString Apply(const FString &file, const FString &destination, const FString &revision, FString &message) {
        TArray<uint8> bytes;
        TSharedPtr<FJsonValue> manifest;
        message = TEXT("Invalid live delivery");
        if (!FFileHelper::LoadFileToArray(bytes, *file) || !Verify(bytes, revision) || !Decode(bytes, manifest) ||
            manifest->Type != EJson::Object) {
            return TEXT("error");
        }
        const auto source = manifest->AsObject()->GetStringField(TEXT("asset_id"));
        FDelivery delivery;
        delivery.Folder = destination / (TEXT("QC_") + source.Left(20));
        if (source.IsEmpty() || !delivery.Folder.StartsWith(TEXT("/Game/")) ||
            !FPackageName::IsValidLongPackageName(delivery.Folder)) {
            return TEXT("error");
        }
        TArray<FAssetData> entries;
        auto &registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
        if (IFileManager::Get().DirectoryExists(*FPackageName::LongPackageNameToFilename(delivery.Folder))) {
            registry.ScanPathsSynchronous({delivery.Folder});
        }
        registry.GetAssetsByPath(FName(*delivery.Folder), entries);
        for (const auto &entry : entries) {
            if (entry.AssetClassPath != USkeletalMesh::StaticClass()->GetClassPathName() &&
                entry.AssetClassPath != UStaticMesh::StaticClass()->GetClassPathName()) {
                continue;
            }
            auto *asset = entry.GetAsset();
            auto *owner = Cast<IInterface_AssetUserData>(asset);
            auto *raw = owner
                ? Cast<UQCoDexSourceData>(owner->GetAssetUserDataOfClass(UQCoDexSourceData::StaticClass()))
                : nullptr;
            if (raw && raw->SourceAssetId == source) {
                if (delivery.Previous) {
                    message = TEXT("Ambiguous mesh identity");
                    return TEXT("conflict");
                }
                delivery.Existing = asset;
                delivery.Previous = raw;
            }
        }
        if (delivery.Previous) {
            auto *package = delivery.Existing->GetOutermost();
            message = TEXT("Save the managed mesh before updating: ") + package->GetName();
            if (package->IsDirty()) {
                return TEXT("conflict");
            }
            if (delivery.Previous->Manifest == bytes) {
                message = delivery.Existing->GetPathName();
                return TEXT("unchanged");
            }
            delivery.Suffix = TEXT("_") + FGuid::NewGuid().ToString().Left(10);
        } else if (!entries.IsEmpty()) {
            message = TEXT("No unique managed mesh in ") + delivery.Folder;
            return TEXT("conflict");
        }
        delivery.Raw.Reset(NewObject<UQCoDexSourceData>());
        delivery.Raw->Manifest = MoveTemp(bytes);
        if (!Commit(delivery, file, message)) {
            return message.StartsWith(TEXT("Incompatible")) ? TEXT("conflict") : TEXT("error");
        }
        return delivery.Previous ? TEXT("updated") : TEXT("created");
    }

    bool Import(const FString &file, const FString &destination, FString &message) {
        FDelivery delivery;
        delivery.Folder = destination / ObjectTools::SanitizeObjectName(FPaths::GetBaseFilename(file));
        if (!delivery.Folder.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(delivery.Folder) ||
            IFileManager::Get().DirectoryExists(*FPackageName::LongPackageNameToFilename(delivery.Folder))) {
            message = TEXT("Select an unused content destination under /Game: ") + delivery.Folder;
            return false;
        }
        if (file.EndsWith(TEXT(".qcmap"))) {
            message = TEXT("Invalid map or changed attachments");
            TArray<uint8> bytes, layout;
            TUniquePtr<FArchive> geometry, textures;
            TSharedPtr<FJsonValue> json;
            if (!FFileHelper::LoadFileToArray(bytes, *file) || !Decode(bytes, json) || json->Type != EJson::Object) {
                return false;
            }
            const auto &root = json->AsObject();
            const FArray *files = nullptr;

            bool v2 = root->GetStringField(TEXT("schema")) == TEXT("qcodex.map/2");
            if ((!v2 && root->GetStringField(TEXT("schema")) != TEXT("qcodex.map/1")) ||
                !root->TryGetArrayField(TEXT("files"), files) || files->Num() != (v2 ? 3 : 2)) {
                return false;
            }
            for (const auto &value : *files) {
                if (value->Type != EJson::Object) {
                    return false;
                }
                const auto &item = value->AsObject();
                const bool mesh = item->GetStringField(TEXT("role")) == TEXT("geometry");
                bool texture = v2 && item->GetStringField(TEXT("role")) == TEXT("textures");

                const FString local = FPaths::ChangeExtension(file,
                    mesh          ? TEXT("qcgeo")
                        : texture ? TEXT("qctex")
                                  : TEXT("qci"));
                if (item->GetStringField(TEXT("path")) != FPaths::GetCleanFilename(local) ||
                    (GetFileAttributesW(*local) & FILE_ATTRIBUTE_REPARSE_POINT)) {
                    return false;
                }
                if (mesh || texture) {
                    if (!OpenAttachment(local, item, mesh ? geometry : textures)) {
                        return false;
                    }
                } else if (!layout.IsEmpty() || item->GetStringField(TEXT("role")) != TEXT("layout") ||
                    !FFileHelper::LoadFileToArray(layout, *local) || layout.IsEmpty() ||
                    layout.Num() != item->GetNumberField(TEXT("bytes")) ||
                    !Verify(layout, item->GetStringField(TEXT("sha256")))) {
                    return false;
                }
            }
            if (!geometry || layout.IsEmpty() || (v2 && !textures)) {
                return false;
            }
            if (v2) {
                message = TEXT("Invalid map surfaces");
                const FObject *surfaces = nullptr;
                if (!root->TryGetObjectField(TEXT("surfaces"), surfaces) ||
                    !delivery.MapMaterials(*surfaces, *textures) || delivery.MapSlots.IsEmpty()) {
                    return false;
                }
            }
            return delivery.BuildMap(root, *geometry, layout, message);
        }
        return Commit(delivery, file, message);
    }
}

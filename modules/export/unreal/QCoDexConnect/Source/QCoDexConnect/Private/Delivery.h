#pragma once
#include "QCoDexConnectCommandlet.h"
#include "Dom/JsonObject.h"
#include "Serialization/MemoryReader.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"

namespace QCoDex {
    using FObject = TSharedPtr<FJsonObject>;
    using FArray = TArray<TSharedPtr<FJsonValue>>;

    /// @brief 一次导入借用 JSON 原始记录，保留新建资产直至保存完成。
    struct FDelivery {
        FString Folder;
        TArray<TStrongObjectPtr<UObject>> Assets;
        TMap<FString, UTexture2D *> Images;
        TMap<FString, UMaterial *> Materials;
        FArray Documents;
        FObject Graph;
        TStrongObjectPtr<UQCoDexSourceData> Raw;
        /// @brief 更新时借用已加载的网格与来源，仅保存新增依赖及这个网格。
        UQCoDexSourceData *Previous = nullptr;
        UObject *Existing = nullptr;
        TMap<FString, FString> ImageDigests;
        TMap<UMaterial *, FString> MaterialKeys;
        FString Suffix;
        /// @brief 只重建放置、绑定或局部几何变化的层。
        TSet<int32> Changed;
        /// @brief 仅参考姿态或单位改变时，借用上一版原始骨架核对本地编辑。
        FObject PreviousRig;
        double PreviousScale = 1;
        int32 Parts = 0;
        int32 Levels = 0;

        UPackage *Package(const FString &name) const;
        bool Read(const FString &path, FString &message);
        bool Save(FString &message);
        bool BuildMesh(FString &message);
        /// @brief 从已校验的离线库创建静态网格和独立关卡，仅在新目录发布。
        bool BuildMap(const FObject &manifest, FArchive &reader, TArray<uint8> &layout, FString &message);
        UStaticMesh *MapMesh(FArchive &reader, const FObject &item, int32 index, double scale);
        TArray<UMaterial *> MapSlots;
        bool MapMaterials(const FObject &data, FArchive &bytes);
        bool ReadMaterials(const FObject &doc, TArray<UMaterial *> &slots);
    };
}

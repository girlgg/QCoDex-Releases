#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "Engine/AssetUserData.h"
#include "QCoDexConnectCommandlet.generated.h"

/** @brief 随网格保存精确来源与局部拓扑，编辑器重建不依赖原导出目录。 */
UCLASS()
class UQCoDexSourceData : public UAssetUserData {
    GENERATED_BODY()
public:
    /** @brief 目录根身份，名称变更不影响该值。 */
    UPROPERTY(VisibleAnywhere, Category = "QCoDex")
    FString SourceAssetId;
    /** @brief 按 UE 层号索引的来源 LOD 编号。 */
    UPROPERTY(VisibleAnywhere, Category = "QCoDex")
    TArray<int32> SourceLods;
    /** @brief 已应用到顶点的节点放置，按原始节点号索引，使用 UE 厘米空间。 */
    UPROPERTY(VisibleAnywhere, Category = "QCoDex")
    TMap<int32, FTransform> NodePlacements;
    /** @brief 按原始组合骨骼顺序保留 UE 最终名称，含重名消歧。 */
    UPROPERTY(VisibleAnywhere, Category = "QCoDex")
    TArray<FName> SourceBoneNames;
    /// @brief 按原始内容复用图像与材质。记录导入时的材质版本以识别用户修改。
    UPROPERTY()
    TMap<FString, TObjectPtr<UTexture2D>> ImportedImages;
    UPROPERTY()
    TMap<FString, TObjectPtr<UMaterial>> ImportedMaterials;
    UPROPERTY()
    TMap<FString, FGuid> MaterialStates;
    UPROPERTY()
    TArray<FString> SlotKeys;
    UPROPERTY()
    TArray<uint8> Manifest;
    UPROPERTY()
    TArray<uint8> Sources;
    UPROPERTY()
    TArray<uint8> Composition;
    UPROPERTY()
    TArray<uint8> Geometry;
    /// @brief 按层保留原始几何结束偏移和工程网格基线。局部编辑与来源同时改变时拒绝覆盖。
    UPROPERTY()
    TArray<int32> GeometryEnds;
    UPROPERTY()
    TArray<FString> MeshHashes;
    virtual bool IsEditorOnly() const override {
        return true;
    }
};

/** @brief 无界面的工程接收入口，与编辑器菜单共用导入和保存流程。 */
UCLASS()
class UQCoDexConnectCommandlet : public UCommandlet {
    GENERATED_BODY()
public:
    UQCoDexConnectCommandlet();
    int32 Main(const FString &params) override;
};

namespace QCoDex {
    /// @brief 从可信的 qcue 交付在指定 /Game 子目录创建资产，不覆盖已有包。
    bool Import(const FString &file, const FString &destination, FString &message);
    /// @brief 在已连接的工程中按来源更新，返回实际提交状态。
    FString Apply(const FString &file, const FString &destination, const FString &revision, FString &message);
}

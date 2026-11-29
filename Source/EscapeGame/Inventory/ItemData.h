#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ItemData.generated.h"

class UItemDefinition; // 指向道具逻辑/资源的DataAsset

UENUM(BlueprintType)
enum class EItemType : uint8
{
    // 工具类：用来解谜、触发机关
    Key        UMETA(DisplayName = "钥匙"),           // 钥匙
    Tool       UMETA(DisplayName = "工具"),          // 一般工具（手电筒、撬棍等）

    // 消耗品：回血、增益、临时道具
    Consumable UMETA(DisplayName = "消耗品"),    // 药水、食物
    BuffItem   UMETA(DisplayName = "增益物品"),     // 暂时增强能力（加速度、夜视等）

    // 装备类：武器/防具/护符
    Weapon     UMETA(DisplayName = "武器"),        // 武器（近战或远程）
    Armor      UMETA(DisplayName = "防具"),         // 防具
    Accessory  UMETA(DisplayName = "饰品"),    // 饰品/护符（增强属性）

    // 任务道具：剧情或解谜必需品
    QuestItem  UMETA(DisplayName = "任务物品")     // 关键任务物品
};

USTRUCT(BlueprintType)
struct FItemText
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Item Text", meta = (DisplayName = "物品名称"))
    FText Name;         // 道具名字

    UPROPERTY(EditAnywhere, Category = "Item Text", meta = (DisplayName = "物品说明"))
    FText Description;  // 道具描述
};

USTRUCT(BlueprintType)
struct FItemData : public FTableRowBase
{
    GENERATED_BODY()

    // 道具类型
    UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品类型"))
    EItemType ItemType;

    // 道具唯一ID
    UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品标识"))
    FName ID;

    // 道具名字/描述
    UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品名称与说明"))
    FItemText ItemText;

    // 道具图标
    UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品图标"))
    UTexture2D* Icon=nullptr;

    // 道具数量（默认1）
    UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "默认数量"))
    int32 DefaultCount = 1;

    // 道具逻辑/行为DataAsset
    UPROPERTY(EditAnywhere, Category = "Item Data", meta = (DisplayName = "物品行为配置"))
    TObjectPtr<UItemDefinition> ItemLogic;

    // 回复多少血？
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "生命恢复量"))
    float RestoreHealthAmount=0;

    // 增加多少移动速度？
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "移动速度提升量"))
    float SpeedBoostAmount=0;

    // 增加多少移动速度？
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "伤害提升量"))
    float DamageBoostAmount = 0;

    // 持续多长时间
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item Usage", meta = (EditCondition = "ItemType==EItemType::Consumable", DisplayName = "伤害增益持续时长"))
    float DamageBoostTime = 0.0f;

    UPROPERTY(EditAnywhere, Category = "Item Representation", meta = (DisplayName = "场景显示网格"))
    TObjectPtr<UStaticMesh> WorldMesh;

};
// --- 必须补上这个：背包里的堆叠数据 ---
USTRUCT(BlueprintType)
struct FItemStack
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "物品数据"))
    FItemData ItemData;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (DisplayName = "堆叠数量"))
    int32 Count=0;

    // 玩家标记的堆叠；随堆叠交换移动，用于筛选和醒目提示。
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory", meta = (DisplayName = "已标记"))
    bool bMarked = false;
};

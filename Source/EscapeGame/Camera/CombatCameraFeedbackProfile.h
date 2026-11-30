#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Camera/CameraShakeBase.h"
#include "CombatCameraFeedbackProfile.generated.h"

/** 只表达表现事件，不作为伤害或弹反判定条件。 */
UENUM(BlueprintType)
enum class ECombatCameraFeedback : uint8
{
	LightHit UMETA(DisplayName = "轻击命中"),
	HeavyHit UMETA(DisplayName = "重击命中"),
	ParrySuccess UMETA(DisplayName = "弹反成功"),
	PlayerHurt UMETA(DisplayName = "玩家受击")
};

USTRUCT(BlueprintType)
struct ESCAPEGAME_API FCombatCameraShakeSettings
{
	GENERATED_BODY()

	/** 由编辑器创建的震动蓝图类；空值表示关闭这一项反馈。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "镜头反馈", meta = (DisplayName = "摄像机震动蓝图"))
	TSubclassOf<UCameraShakeBase> ShakeClass;

	/** 在震动蓝图自身振幅之上应用的倍率。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "镜头反馈", meta = (DisplayName = "播放强度倍率", ClampMin = "0.0"))
	float Scale = 1.f;

	/** 同类事件的最短播放间隔，避免一次横扫反复重启镜头。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "镜头反馈", meta = (DisplayName = "最短播放间隔（秒）", ClampMin = "0.0"))
	float MinInterval = 0.08f;

	/** 高优先级可替换正在播放的反馈；低优先级等待下次事件，不排队。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "镜头反馈", meta = (DisplayName = "播放优先级", ClampMin = "0"))
	int32 Priority = 0;
};

/** 把战斗事件映射到震动蓝图；运行时只读取，不修改共享资产。 */
UCLASS(BlueprintType, meta = (DisplayName = "战斗摄像机反馈配置"))
class ESCAPEGAME_API UCombatCameraFeedbackProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 普通攻击以及未单独归类动作的命中反馈。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "战斗镜头", meta = (DisplayName = "轻击命中"))
	FCombatCameraShakeSettings LightHit;

	/** 重击动作的命中反馈。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "战斗镜头", meta = (DisplayName = "重击命中"))
	FCombatCameraShakeSettings HeavyHit;

	/** 成功拦截敌人攻击后播放，不在按下弹反键时播放。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "战斗镜头", meta = (DisplayName = "弹反成功"))
	FCombatCameraShakeSettings ParrySuccess;

	/** GAS 生命值实际减少时播放。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "战斗镜头", meta = (DisplayName = "玩家受击"))
	FCombatCameraShakeSettings PlayerHurt;

	const FCombatCameraShakeSettings* FindSettings(ECombatCameraFeedback Feedback) const;
};

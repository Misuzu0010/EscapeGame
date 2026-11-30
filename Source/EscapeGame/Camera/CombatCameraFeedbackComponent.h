#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/CombatCameraFeedbackProfile.h"
#include "CombatCameraFeedbackComponent.generated.h"

class APlayerCameraManager;
class UEscapeAbilitySystemComponent;
struct FEscapeCombatHitResolvedData;
struct FOnAttributeChangeData;

/** 观察 GAS 结果并播放本地镜头反馈，不参与伤害、弹反或角色朝向判定。 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent, DisplayName = "战斗摄像机反馈组件"))
class ESCAPEGAME_API UCombatCameraFeedbackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCombatCameraFeedbackComponent();

	/** 统一开关；关闭后不会接受新的震动请求。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "启用战斗镜头反馈"))
	bool bFeedbackEnabled = true;

	/** 各类事件对应的蓝图、强度、间隔与优先级。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "摄像机反馈配置"))
	TObjectPtr<UCombatCameraFeedbackProfile> FeedbackProfile;

	/** 玩家可调总倍率；零表示静音式关闭镜头震动。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "全局震动强度倍率", ClampMin = "0.0"))
	float GlobalScale = 1.f;

	/** 对最终 Scale 设置上限，不修改蓝图内部的振幅配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "最大播放强度倍率", ClampMin = "0.0"))
	float MaxPlaybackScale = 2.f;

	/** 开启时仅造成架势伤害的命中也会产生反馈。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "仅架势伤害也播放命中反馈"))
	bool bIncludePostureOnlyHits = true;

	/** 空中跳劈默认采用重击配置，可关闭后改用轻击配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "空中攻击使用重击反馈"))
	bool bAirAttackUsesHeavyFeedback = true;

	/** 小于此生命减少量时不触发受击反馈，单位为属性点。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头", meta = (DisplayName = "触发受击的最小生命减少量", ClampMin = "0.0"))
	float MinimumHealthLoss = 0.01f;

	/** 调参时记录实际开始播放的事件与倍率，默认关闭避免刷日志。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "战斗镜头|调试", meta = (DisplayName = "输出镜头反馈调试日志"))
	bool bLogFeedback = false;

	/** 可从蓝图主动预览四类反馈；返回是否实际开始播放。 */
	UFUNCTION(BlueprintCallable, Category = "战斗镜头", meta = (DisplayName = "播放战斗镜头反馈"))
	bool PlayFeedback(UPARAM(DisplayName = "反馈类型") ECombatCameraFeedback Feedback);

	/** 只停止本组件持有的震动，不影响环境或其他系统。 */
	UFUNCTION(BlueprintCallable, Category = "战斗镜头", meta = (DisplayName = "停止战斗镜头反馈"))
	void StopFeedback(UPARAM(DisplayName = "立即停止") bool bImmediately = false);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 监听自身 ASC 已完成的命中结果。 */
	UFUNCTION()
	void HandleCombatHitResolved(FEscapeCombatHitResolvedData HitData);

	/** 监听自身 ASC 成功拦截来袭攻击后的通知。 */
	UFUNCTION()
	void HandleParrySucceeded(AActor* AttackerActor);

	/** 只处理生命下降，治疗及最大生命变化不会直接触发。 */
	void HandleHealthChanged(const FOnAttributeChangeData& Data);

	/** 解绑时使用原 ASC，不重新查找或误删其他监听。 */
	TWeakObjectPtr<UEscapeAbilitySystemComponent> BoundASC;

	/** 生命变化原生委托的精确注销句柄。 */
	FDelegateHandle HealthChangedHandle;

	/** 每类反馈上次成功播放的时间，最多四项。 */
	TMap<ECombatCameraFeedback, double> LastPlayedTimes;

	/** 仅持有本组件启动的当前震动实例。 */
	TWeakObjectPtr<UCameraShakeBase> ActiveShake;

	/** 当前震动所属摄像机，用于 Possess 或视角变化后的正确清理。 */
	TWeakObjectPtr<APlayerCameraManager> ActiveCameraManager;

	/** 当前实例的优先级；实例结束后不再参与屏蔽。 */
	int32 ActivePriority = 0;
};

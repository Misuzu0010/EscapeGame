// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/GameModeBase.h"
#include "Inventory/ItemData.h"
#include "EscapeGameGameMode.generated.h"

class AController;
class AEscapeGameCharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEscapePlayerRespawned, AEscapeGameCharacter*, RespawnedCharacter);

/**
 * 项目主 GameMode。
 * 负责确定性开局出生点选择（PreferredPlayerStartTag）、开局 Z0 默认检查点初始化、
 * 背包入包到任务系统的事件桥接，以及玩家死亡后的防重入延迟事务复活闭环。
 */
UCLASS()
class ESCAPEGAME_API AEscapeGameGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AEscapeGameGameMode();

	/** 优先匹配的开局 PlayerStartTag（亚坛高原为 Altus_Z0_Start；未找到时回退引擎默认逻辑，兼容 BattleScene）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Respawn", meta = (DisplayName = "首选开局出生点标签"))
	FName PreferredPlayerStartTag = TEXT("Altus_Z0_Start");

	/** 玩家进入死亡状态后自动传送复活的延迟时长（秒）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Respawn", meta = (ClampMin = "0.0", DisplayName = "死亡复活延迟（秒）"))
	float RespawnDelaySeconds = 3.0f;

	/** 玩家完成传送与状态重置复活后广播，供 BossArenaController 同步重置 Boss 遭遇与降下雾墙。 */
	UPROPERTY(BlueprintAssignable, Category = "Respawn", meta = (DisplayName = "玩家复活完成事件"))
	FOnEscapePlayerRespawned OnPlayerRespawned;

	/** 优先选择带有 PreferredPlayerStartTag 的 APlayerStart，未命中时回退 Super。 */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	/** 幂等注册玩家角色：绑定死亡与背包入包事件，并在尚未配置检查点时写入 Z0 默认检查点。 */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	void RegisterPlayerCharacter(AEscapeGameCharacter* PlayerChar);

	/** 立即执行单次事务化复活：清计时器、校验对象有效、清速度并 TeleportPhysics 传送至激活检查点、重设状态与清理 Boss HUD。 */
	UFUNCTION(BlueprintCallable, Category = "Respawn")
	bool RespawnPlayerNow(AEscapeGameCharacter* PlayerChar);

	/** 查询当前是否正处于死亡复活倒计时中（防重入与自动化测试断言用）。 */
	UFUNCTION(BlueprintPure, Category = "Respawn")
	bool IsRespawnPending() const;

protected:
	/** 关卡退出前清理复活倒计时句柄并对称解绑已注册玩家的死亡/背包委托。 */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 响应玩家进入 Action.State.Dead 事件，启动防重入延迟复活计时器。 */
	UFUNCTION()
	void HandlePlayerDied(AEscapeGameCharacter* DeadChar);

	/** 延迟复活计时器到期回调：校验弱引用后调用 RespawnPlayerNow。 */
	void HandlePendingRespawnTimer();

	/** 桥接背包物品入包事件到 UDialogueQuestSubsystem::NotifyItemCollected。 */
	UFUNCTION()
	void HandlePlayerItemAdded(const FItemData& ItemData, int32 AddedCount);

	/** 已注册玩家角色弱指针列表，用于 EndPlay 对称解绑。 */
	TArray<TWeakObjectPtr<AEscapeGameCharacter>> RegisteredPlayers;

	/** 等待延迟复活的玩家弱引用，防止计时器回调期间访问已销毁角色。 */
	TWeakObjectPtr<AEscapeGameCharacter> PendingRespawnCharacter;

	/** 死亡延迟复活计时器句柄。 */
	FTimerHandle PendingRespawnTimerHandle;
};

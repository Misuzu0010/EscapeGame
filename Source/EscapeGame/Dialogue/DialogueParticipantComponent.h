// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Dialogue/EscapeDialogueTypes.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "DialogueParticipantComponent.generated.h"

class UDialogueDefinition;
class UTexture2D;

// 可挂在任意 Actor 上的对话参与者组件。
// 普通 NPC、敌人、Boss、机关都可以用它来复用同一套对话身份、距离约束与触发配置。
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class ESCAPEGAME_API UDialogueParticipantComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDialogueParticipantComponent();

	// 参与者唯一 ID。例：NPC.Village.OldMan、Enemy.Boss.Butcher。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "参与者标识"))
	FGameplayTag ParticipantID;

	// 对外显示的名字。例：“老村民”“屠夫”。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "显示名称"))
	FText DisplayName;

	// 对话头像。用于 UI 左上角头像显示。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "对话头像"))
	TSoftObjectPtr<UTexture2D> Portrait;

	// 默认从哪个节点开始说；未配置时回退至 DialogueDefinition->StartNodeID。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "默认起始节点标识"))
	FGameplayTag DefaultStartNodeID;

	// 默认使用哪份对话资产。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "对话配置资产"))
	TSoftObjectPtr<UDialogueDefinition> DialogueDefinition;

	// 这个参与者默认遵守的中断规则。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "默认中断规则"))
	FInterruptPolicy DefaultInterruptPolicy;

	// 触发方式。手动交互、靠近自动触发、战斗前强制对白都在这里区分。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "对话触发方式"))
	EDialogueTriggerMode TriggerMode = EDialogueTriggerMode::ManualInteract;

	// 对话期间允许保持的最大三维距离（厘米）；<= 0 时不启用离开范围自动中断检测。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "最大对话距离", ClampMin = "0.0"))
	float MaxTalkDistance = 0.0f;

	// true：当前这个参与者允许开始对话；默认 true 保证组件挂载即可交互。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "允许对话"))
	bool bCanTalk = true;

	// true：对话开始时朝向触发者或玩家；默认 false 由具体表现逻辑按需启用。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "面向对话触发者"))
	bool bFaceInstigator = false;

	// true：对话期间锁住玩家输入或移动；默认 false 不强制锁死移动。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "锁定玩家操作"))
	bool bLockPlayer = false;

	// true：允许玩家跳过这段对话；默认 true 防止普通对白卡住玩家流程。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "允许跳过对话"))
	bool bCanSkip = true;

	// true：进入触发范围后自动开对话；默认 false 需显式配置触发器。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "进入范围自动开始对话"))
	bool bAutoStartConversation = false;

	// true：Boss 或敌人进入战斗前必须先播这段对白；默认 false 遵循战斗仲裁拦截。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "战斗前强制对话"))
	bool bForceDialogueBeforeCombat = false;

	// true：这段战斗前强制对白仅播放一次，已看过后不再重复触发；默认 false。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "强制对话仅播放一次"))
	bool bOnlyForceOnce = false;

	// true：对话结束后自动进入遭遇战或战斗状态；默认 false。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "对话后开始遭遇战"))
	bool bStartEncounterAfterDialogue = false;

	// 关联的 Boss 或遭遇战 ID。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "关联遭遇战标签"))
	FGameplayTag LinkedEncounterTag;

	// 记录“战斗前强制对白是否已播过”的全局旗标。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="NPC", meta = (DisplayName = "强制对话已播放旗标"))
	FGameplayTag ForcedDialoguePlayedFlag;
};

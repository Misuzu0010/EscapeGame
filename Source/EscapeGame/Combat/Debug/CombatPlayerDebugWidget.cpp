#include "Combat/Debug/CombatPlayerDebugWidget.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "Animation/AnimInstance.h"
#include "Combat/CombatReactionProfileDataAsset.h"
#include "Combat/FSM/ActionRequestComponent.h"
#include "Combat/FSM/CombatActionArbiterComponent.h"
#include "Combat/FSM/CombatWindowComponent.h"
#include "Combat/GAS/EscapeAbilitySystemComponent.h"
#include "Combat/GAS/EscapeAttributeSet.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FString DescribeHitMontages(const FHitReactionMontageSet& Montages)
	{
		return FString::Printf(TEXT("前:%s 后:%s 左:%s 右:%s"),
			Montages.Front ? TEXT("有") : TEXT("缺"), Montages.Back ? TEXT("有") : TEXT("缺"),
			Montages.Left ? TEXT("有") : TEXT("缺"), Montages.Right ? TEXT("有") : TEXT("缺"));
	}
}

TSharedRef<SWidget> UCombatPlayerDebugWidget::RebuildWidget()
{
	return SNew(SOverlay)
		+ SOverlay::Slot().Padding(FMargin(24.f, 180.f, 24.f, 24.f))
		[
			// 小尺寸 PIE 窗口缩小整个面板，避免三条受击记录被底边裁掉。
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			.HAlign(HAlign_Left).VAlign(VAlign_Top)
			[
				SNew(SBox).WidthOverride(560.f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.015f, 0.02f, 0.03f, 0.85f))
					.Padding(12.f)
					[
						SAssignNew(DebugText, STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
						.ColorAndOpacity(FLinearColor(0.85f, 0.95f, 1.f))
						.WrapTextAt(536.f)
					]
				]
			]
		];
}

void UCombatPlayerDebugWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	DebugText.Reset();
}

void UCombatPlayerDebugWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// 纯显示面板穿透鼠标，不抢夺战斗输入或菜单焦点。
	SetVisibility(ESlateVisibility::HitTestInvisible);
	RefreshDisplay();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimerHandle, this,
			&UCombatPlayerDebugWidget::RefreshDisplay, 0.1f, true);
	}
}

void UCombatPlayerDebugWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimerHandle);
	}
	UnbindPlayer();
	Super::NativeDestruct();
}

void UCombatPlayerDebugWidget::UnbindPlayer()
{
	if (UEscapeAbilitySystemComponent* EscapeASC = ObservedASC.Get())
	{
		EscapeASC->OnDamageReactionSelected.RemoveDynamic(this, &UCombatPlayerDebugWidget::HandleReactionSelected);
	}
	ObservedPawn.Reset();
	ObservedASC.Reset();
}

void UCombatPlayerDebugWidget::RefreshDisplay()
{
	const APlayerController* PlayerController = GetOwningPlayer();
	APawn* Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
	UEscapeAbilitySystemComponent* EscapeASC = Pawn ? Pawn->FindComponentByClass<UEscapeAbilitySystemComponent>() : nullptr;
	if (ObservedPawn.Get() != Pawn || ObservedASC.Get() != EscapeASC)
	{
		UnbindPlayer();
		ObservedPawn = Pawn;
		ObservedASC = EscapeASC;
		RecentReactions.Reset();
		ReactionCount = HitBreakCount = KnockDownCount = 0;
		if (EscapeASC)
		{
			EscapeASC->OnDamageReactionSelected.AddUniqueDynamic(this, &UCombatPlayerDebugWidget::HandleReactionSelected);
		}
	}
	if (!DebugText.IsValid() || GetVisibility() == ESlateVisibility::Collapsed)
	{
		return;
	}

	FString Display = FString::Printf(TEXT("战斗调试 HUD  |  控制台 ToggleCombatDebugHUD 开关\n玩家：%s\n"), *GetNameSafe(Pawn));
	const UAbilitySystemComponent* ASC = EscapeASC ? static_cast<const UAbilitySystemComponent*>(EscapeASC)
		: (Pawn ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Pawn) : nullptr);
	const UEscapeAttributeSet* Attributes = ASC ? ASC->GetSet<UEscapeAttributeSet>() : nullptr;
	if (Attributes)
	{
		Display += FString::Printf(TEXT("生命：%.1f / %.1f    耐力：%.1f / %.1f\n架势：%.1f / %.1f\n攻击：%.1f    防御：%.1f    暴击：%.1f%% / %.1f%%\n"),
			Attributes->GetHealth(), Attributes->GetMaxHealth(), Attributes->GetStamina(), Attributes->GetMaxStamina(),
			Attributes->GetPosture(), Attributes->GetMaxPosture(), Attributes->GetAttackPower(), Attributes->GetDefense(),
			Attributes->GetCriticalChance(), Attributes->GetCriticalDamage());
	}
	else
	{
		Display += TEXT("属性：未找到 GAS / EscapeAttributeSet\n");
	}
	if (const UCombatReactionProfileDataAsset* Profile = EscapeASC ? EscapeASC->GetReactionProfile() : nullptr)
	{
		Display += FString::Printf(TEXT("反应配置：%s\n架势反应：%s    破势阈值：%.1f\n破势蒙太奇：%s\n普通受击配置  %s\n大型受击配置  %s\n倒地配置  整合:%s  旧回退(起始:%s 循环:%s 结束:%s)\n"),
			*GetNameSafe(Profile),
			Profile->bPostureReactionEnabled ? TEXT("启用") : TEXT("关闭"), Profile->HitBreakThreshold,
			*GetNameSafe(Profile->HitBreakMontage.Get()), *DescribeHitMontages(Profile->NormalHitMontages),
			*DescribeHitMontages(Profile->LargeHitMontages),
			Profile->HasValidUnifiedKnockDownMontage() ? *GetNameSafe(Profile->KnockDownMontage.Get()) : TEXT("缺"),
			Profile->KnockDownStartMontage ? TEXT("有") : TEXT("缺"),
			Profile->KnockDownLoopMontage ? TEXT("有") : TEXT("缺"),
			Profile->KnockDownEndMontage ? TEXT("有") : TEXT("缺"));
	}
	else
	{
		Display += TEXT("反应配置：未绑定 ReactionProfile\n");
	}

	if (const UCombatActionArbiterComponent* Arbiter = Pawn ? Pawn->FindComponentByClass<UCombatActionArbiterComponent>() : nullptr)
	{
		const FCombatComboRuntimeContext& ComboCtx = Arbiter->GetComboContext();
		Display += FString::Printf(TEXT("FSM 主态：%s  |  模式：%s  |  连段:%d  连击受击:%d  架势派生:%s\n"),
			*StaticEnum<EMasterCombatState>()->GetDisplayNameTextByValue(static_cast<int64>(Arbiter->GetMasterState())).ToString(),
			Arbiter->IsInCombat() ? TEXT("交战警戒") : TEXT("探索脱战"),
			ComboCtx.LightComboIndex,
			ComboCtx.ConsecutiveHitCount,
			ComboCtx.bDerivedFromStance ? TEXT("是") : TEXT("否"));
	}
	if (const UActionRequestComponent* ActionReq = Pawn ? Pawn->FindComponentByClass<UActionRequestComponent>() : nullptr)
	{
		Display += FString::Printf(TEXT("输入掩码：Raw=0x%X  Buffer=0x%X  Active=0x%X  Suppress=0x%X\n"),
			ActionReq->GetRawInputMask(), ActionReq->GetBufferedMask(),
			ActionReq->GetActiveRequestMask(), ActionReq->GetSuppressMask());
	}
	if (const UCombatWindowComponent* WindowComp = Pawn ? Pawn->FindComponentByClass<UCombatWindowComponent>() : nullptr)
	{
		const FGameplayTagContainer OpenWindows = WindowComp->GetOpenWindowTags();
		Display += FString::Printf(TEXT("心跳窗口(%d)：%s\n"),
			WindowComp->GetActiveWindowEntryCount(),
			OpenWindows.IsEmpty() ? TEXT("无") : *OpenWindows.ToStringSimple());
	}

	const ACharacter* Character = Cast<ACharacter>(Pawn);
	const UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
	Display += FString::Printf(TEXT("动画实例：%s\n当前蒙太奇：%s  [%.2fs]\n"),
		*GetNameSafe(Anim ? Anim->GetClass() : nullptr), *GetNameSafe(Montage),
		Montage ? Anim->Montage_GetPosition(Montage) : 0.f);
	if (ASC)
	{
		FGameplayTagContainer Tags;
		ASC->GetOwnedGameplayTags(Tags);
		Display += FString::Printf(TEXT("GAS 标签：%s\n"), Tags.IsEmpty() ? TEXT("无") : *Tags.ToStringSimple());
	}
	Display += FString::Printf(TEXT("受击选择:%d  破势启动请求:%d  倒地启动请求:%d\n最近受击（保留三条，时间为游戏秒）：\n"),
		ReactionCount, HitBreakCount, KnockDownCount);
	Display += RecentReactions.IsEmpty() ? TEXT("尚未收到受击选择事件") : FString::Join(RecentReactions, TEXT("\n"));
	DebugText->SetText(FText::FromString(Display));
}

void UCombatPlayerDebugWidget::HandleReactionSelected(FCombatDamageContext DamageContext,
	FCombatDamageResult DamageResult, FDamageReactionSelection Selection)
{
	++ReactionCount;
	if (Selection.bShouldStartReaction)
	{
		HitBreakCount += Selection.ReactionType == EDamageReactionType::HitBreak ? 1 : 0;
		KnockDownCount += Selection.ReactionType == EDamageReactionType::KnockDown ? 1 : 0;
	}
	const ACharacter* Character = Cast<ACharacter>(ObservedPawn.Get());
	const UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	// 这里只记录选择后的播放观察值，不将 Montage 正在播放等同于骨骼最终输出了受击姿势。
	const bool bSelectedMontagePlaying = Anim && Selection.ReactionMontage && Anim->Montage_IsPlaying(Selection.ReactionMontage);
	const FString Record = FString::Printf(TEXT("[%.2f] %s / %s / %s  来源:%s\n生命伤害:%.1f / 动作倍率:%.2f  架势伤害:%.1f / 请求:%.1f\n启动请求:%s  所选蒙太奇:%s  播放中:%s"),
		GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f,
		*StaticEnum<EDamageReactionType>()->GetDisplayNameTextByValue(static_cast<int64>(Selection.ReactionType)).ToString(),
		*StaticEnum<ECombatHitSize>()->GetDisplayNameTextByValue(static_cast<int64>(Selection.HitSize)).ToString(),
		*StaticEnum<EDamageReactionDirection>()->GetDisplayNameTextByValue(static_cast<int64>(Selection.Direction)).ToString(),
		*GetNameSafe(DamageContext.InstigatorActor.Get()), DamageResult.ActualDamage, DamageContext.DamageMultiplier,
		DamageResult.ActualPostureDamage, DamageContext.PostureDamageValue,
		Selection.bShouldStartReaction ? TEXT("是") : TEXT("否"), *GetNameSafe(Selection.ReactionMontage.Get()),
		Selection.ReactionMontage ? (bSelectedMontagePlaying ? TEXT("是") : TEXT("否")) : TEXT("未指定"));
	RecentReactions.Insert(Record, 0);
	if (RecentReactions.Num() > 3)
	{
		RecentReactions.SetNum(3, EAllowShrinking::No);
	}
}

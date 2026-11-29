#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Containers/StaticArray.h"
#include "Combat/FSM/CombatFSMTypes.h"
#include "ActionRequestComponent.generated.h"

/**
 * Layer 1：动作请求与双门控脉冲预输入组件。
 * 统一托管人类玩家独立分键/架势长按边沿以及 AI 行为树提交的动作请求：
 * 1. Rising/Falling Edge 边沿采样 + SuppressMask（松键自解封，按住防连发）；
 * 2. 双门控预输入（AllowLatch 写入缓冲 -> AllowEmit 放行至仲裁）；
 * 3. 延迟清栈（bPendingReset 留待下一帧 HoldDuration 累加后再清理缓冲）；
 * 4. 条件销毁（体力不足销毁缓冲防误触；时机未到保留缓冲实现提前接招）。
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class ESCAPEGAME_API UActionRequestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UActionRequestComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 离散预输入在 BufferedMask 中的最大驻留秒数（<= 0 表示不自动过期；MoveCancel 持续摇杆意图不受此限）。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat|Input", meta = (DisplayName = "预输入最大驻留时长", ClampMin = "0.0"))
	float MaxBufferHoldSeconds = 0.30f;

	/** 由 Arbiter 接管步进驱动；开启后关闭自身重复 Tick 避免同帧双采。 */
	void SetManagedByArbiter(bool bInManaged);

	/**
	 * 推进一帧输入采样与双门控计算（HoldDuration -> 延迟清栈 -> 边沿 -> Latch -> Emit）。
	 * 允许单元测试在不启动完整 Arbiter 的情况下直接验证双门控行为。
	 */
	void AdvanceFrame(float DeltaTime, uint32 AllowLatchMask, uint32 AllowEmitMask);

	/** 帧末收尾：滚动上一帧输入镜像，清空瞬时脉冲并令松开的按键自动解除 SuppressMask。 */
	void FinalizeFrame();

	/** 统一输入入口：记录指定动作按下。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Input")
	void NotifyActionPressed(ECombatActionRequest Request);

	/** 统一输入入口：记录指定动作松开。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Input")
	void NotifyActionReleased(ECombatActionRequest Request);

	/** 统一输入入口：显式设置动作当前是否处于按住态（适合 Triggered/Completed 映射）。 */
	void SetActionHeld(ECombatActionRequest Request, bool bHeld);

	/** 记录帧内一次瞬时 AI 动作请求脉冲（不持续占键，走同一套双门控与仲裁路径）。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Input")
	void SubmitAIActionRequest(ECombatActionRequest Request);

	// 魂系独立分键快捷入口，供 Enhanced Input 绑定调用
	void NotifyLightAttackPressed() { NotifyActionPressed(ECombatActionRequest::LightAttack); }
	void NotifyLightAttackReleased() { NotifyActionReleased(ECombatActionRequest::LightAttack); }
	void NotifyHeavyAttackPressed() { NotifyActionPressed(ECombatActionRequest::HeavyAttack); }
	void NotifyHeavyAttackReleased() { NotifyActionReleased(ECombatActionRequest::HeavyAttack); }
	void NotifyStancePressed() { NotifyActionPressed(ECombatActionRequest::Stance); }
	void NotifyStanceReleased() { NotifyActionReleased(ECombatActionRequest::Stance); }
	void NotifyDodgePressed() { NotifyActionPressed(ECombatActionRequest::Dodge); }
	void NotifyDodgeReleased() { NotifyActionReleased(ECombatActionRequest::Dodge); }
	void NotifyRollPressed() { NotifyActionPressed(ECombatActionRequest::Roll); }
	void NotifyRollReleased() { NotifyActionReleased(ECombatActionRequest::Roll); }
	void NotifyParryPressed() { NotifyActionPressed(ECombatActionRequest::Parry); }
	void NotifyParryReleased() { NotifyActionReleased(ECombatActionRequest::Parry); }
	void NotifyJumpPressed() { NotifyActionPressed(ECombatActionRequest::Jump); }
	void NotifyJumpReleased() { NotifyActionReleased(ECombatActionRequest::Jump); }
	void NotifyUseItemPressed() { NotifyActionPressed(ECombatActionRequest::UseItem); }
	void NotifyUseItemReleased() { NotifyActionReleased(ECombatActionRequest::UseItem); }
	void NotifyBuffPressed() { NotifyActionPressed(ECombatActionRequest::Buff); }
	void NotifyBuffReleased() { NotifyActionReleased(ECombatActionRequest::Buff); }
	void NotifyExecutionPressed() { NotifyActionPressed(ECombatActionRequest::Execution); }
	void NotifyExecutionReleased() { NotifyActionReleased(ECombatActionRequest::Execution); }
	void NotifyInteractPressed() { NotifyActionPressed(ECombatActionRequest::Interact); }
	void NotifyInteractReleased() { NotifyActionReleased(ECombatActionRequest::Interact); }

	/** 同步当前帧移动输入向量，驱动移动取消意图判定与方向性读取。 */
	UFUNCTION(BlueprintCallable, Category = "Combat|Input")
	void SetMovementInputVector(const FVector2D& InMovementVector);

	/** 返回当前缓存的移动输入向量。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Input")
	FVector2D GetMovementInputVector() const { return CachedMovementInput; }

	/** 判断本帧是否有非零移动输入意图。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Input")
	bool HasMovementIntent() const { return !CachedMovementInput.IsNearlyZero(0.05f); }

	/** 消费一个已发射的活跃请求：清出当前槽位，按住则屏蔽连发，并置位下一帧延迟清栈。 */
	void ConsumeRequest(ECombatActionRequest Request);

	/**
	 * 拒绝一个活跃或已锁存请求。
	 * ResourceOrStateBlocked 会彻底销毁缓冲防止回精瞬间误触；TimingNotReady 会保留缓冲等待时机。
	 */
	void RejectRequest(ECombatActionRequest Request, EActionRejectReason Reason);

	/** 强制清空全部输入缓冲与待发请求（通常在进入硬控/受击/死亡被动抢占时调用）。 */
	void ClearAllBuffers(bool bSuppressHeldInputs = true);

	/** 置位延迟清栈标记（下帧累加 HoldDurations 之后再清空 BufferedMask）。 */
	void RequestReset() { bPendingReset = true; }

	/** 注入无 Arbiter 模式下单步测试用的双门控掩码。 */
	void InjectTestWindowMasks(uint32 InAllowLatchMask, uint32 InAllowEmitMask)
	{
		StandaloneAllowLatchMask = InAllowLatchMask;
		StandaloneAllowEmitMask = InAllowEmitMask;
	}

	/** 判断指定请求本帧是否已被放行至活跃队列。 */
	bool HasActiveRequest(ECombatActionRequest Request) const
	{
		return CombatFSMHelpers::HasActionMaskBit(ActiveRequestMask, Request);
	}

	/** 判断指定请求当前是否仍被锁存在预输入缓冲中。 */
	bool HasBufferedRequest(ECombatActionRequest Request) const
	{
		return CombatFSMHelpers::HasActionMaskBit(BufferedMask, Request);
	}

	/** 判断指定键位当前是否正被玩家按住。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Input")
	bool IsActionHeld(ECombatActionRequest Request) const
	{
		return CombatFSMHelpers::HasActionMaskBit(RawInputMask, Request);
	}

	/** 查询指定键位的累计长按秒数（即使触发延迟清栈也不会被打断清零）。 */
	UFUNCTION(BlueprintPure, Category = "Combat|Input")
	float GetActionHoldDuration(ECombatActionRequest Request) const;

	uint32 GetRawInputMask() const { return RawInputMask; }
	uint32 GetPressedEdgeMask() const { return PressedEdgeMask; }
	uint32 GetReleasedEdgeMask() const { return ReleasedEdgeMask; }
	uint32 GetSuppressMask() const { return SuppressMask; }
	uint32 GetBufferedMask() const { return BufferedMask; }
	uint32 GetActiveRequestMask() const { return ActiveRequestMask; }
	bool IsPendingReset() const { return bPendingReset; }

private:
	static constexpr uint32 MaxRequestSlots = static_cast<uint32>(ECombatActionRequest::Max);

	/** 当前处于按住状态的原始动作位图。 */
	uint32 RawInputMask = 0u;

	/** 上一帧已确认的原始动作位图，用于提取上升/下降沿。 */
	uint32 PrevRawInputMask = 0u;

	/** 帧内瞬时点击脉冲位图（确保单帧内按下又抬起或 AI 单帧请求不漏采）。 */
	uint32 OneShotRequestMask = 0u;

	/** 本帧 AdvanceFrame 实际采样到的瞬时脉冲位图；FinalizeFrame 仅清除这些位，避免误丢帧中新增脉冲。 */
	uint32 SampledOneShotMask = 0u;

	/** 当前拥有非零长按计时的槽位位图；无按住且无活跃计时时跳过全槽位循环。 */
	uint32 ActiveHoldDurationMask = 0u;

	/** 本帧经过屏蔽筛选后的有效按下边沿位图。 */
	uint32 PressedEdgeMask = 0u;

	/** 本帧松开动作的下降沿位图。 */
	uint32 ReleasedEdgeMask = 0u;

	/** 防连发与屏蔽掩码；帧末执行 SuppressMask &= RawInputMask，松键即解封。 */
	uint32 SuppressMask = 0u;

	/** 本帧通过 AllowLatch 门控锁存等待时机发射的预输入缓冲位图。 */
	uint32 BufferedMask = 0u;

	/** 本帧通过 AllowEmit 门控放行给仲裁器消费的活跃请求位图。 */
	uint32 ActiveRequestMask = 0u;

	/** 独立测试或无 Arbiter 模式下注入的采集门控掩码。 */
	uint32 StandaloneAllowLatchMask = 0u;

	/** 独立测试或无 Arbiter 模式下注入的发射门控掩码。 */
	uint32 StandaloneAllowEmitMask = 0u;

	/** 是否在下一帧 HoldDurations 累加之后清空 BufferedMask。 */
	bool bPendingReset = false;

	/** 是否由 Arbiter 在其有序管线中显式调用 AdvanceFrame/FinalizeFrame。 */
	bool bManagedByArbiter = false;

	/** 各输入槽位当前连续按住时长（秒）。 */
	TStaticArray<float, 16> HoldDurations;

	/** 当前拥有活跃驻留计时的离散缓冲槽位位图。 */
	uint32 ActiveBufferAgeMask = 0u;

	/** 各离散预输入槽位已在 BufferedMask 中驻留的秒数，超过 MaxBufferHoldSeconds 自动过期。 */
	TStaticArray<float, 16> BufferAges;

	/** 缓存当前帧移动输入二维向量，用于 MoveCancel 意图生成。 */
	FVector2D CachedMovementInput = FVector2D::ZeroVector;
};

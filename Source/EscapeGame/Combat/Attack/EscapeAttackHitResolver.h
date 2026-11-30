#pragma once

#include "CoreMinimal.h"
#include "Combat/Attack/EscapeAttackTypes.h"

/** 无几何、无跨攻击可变状态的结算入口；数值仍交给既有 GAS 后端。 */
class ESCAPEGAME_API FEscapeAttackHitResolver
{
public:
	/** 防御回调后重验本次准入，已提交的 Effect 不因后续取消而回滚。 */
	static FEscapeAttackResult Resolve(const FEscapeAttackContext& Context,
		const FEscapeAttackCandidate& Candidate, TFunctionRef<bool()> IsStillActive);
};

#include "Interfaces/EscapeCombatWeaponProvider.h"

#include "Combat/WeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
	FName ResolveDesiredWeaponSocket(
		const USkeletalMeshComponent* OwnerMesh,
		const UWeaponDefinition* WeaponDef,
		bool bUseSheathedWeaponSocket)
	{
		if (!OwnerMesh || !WeaponDef)
		{
			return NAME_None;
		}

		const bool bCanUseSheathedSocket =
			bUseSheathedWeaponSocket &&
			WeaponDef->bSheatheWeaponOutOfCombat &&
			WeaponDef->SheathedWeaponSocketName != NAME_None &&
			OwnerMesh->DoesSocketExist(WeaponDef->SheathedWeaponSocketName);
		return bCanUseSheathedSocket
			? WeaponDef->SheathedWeaponSocketName
			: WeaponDef->AttachSocketName;
	}
}

bool FEscapeWeaponAttachmentHelper::ApplyWeaponAndSheathMeshes(
	USkeletalMeshComponent* OwnerMesh,
	UStaticMeshComponent* WeaponMeshComp,
	UStaticMeshComponent* SheathMeshComp,
	const UWeaponDefinition* WeaponDef,
	const FAttachmentTransformRules& AttachRules,
	bool bUseSheathedWeaponSocket,
	bool bRequireValidSheathSocket,
	FString* OutFailReason)
{
	if (!WeaponDef || !WeaponDef->WeaponMesh || !WeaponMeshComp || !OwnerMesh)
	{
		if (OutFailReason)
		{
			*OutFailReason = TEXT("武器定义、武器静态网格或角色骨骼网格无效");
		}
		return false;
	}

	if (WeaponDef->AttachSocketName.IsNone() || !OwnerMesh->DoesSocketExist(WeaponDef->AttachSocketName))
	{
		if (OutFailReason)
		{
			*OutFailReason = FString::Printf(TEXT("角色缺少主武器挂点 [%s]"), *WeaponDef->AttachSocketName.ToString());
		}
		return false;
	}

	const bool bHasValidSheathSocket =
		SheathMeshComp != nullptr &&
		!WeaponDef->SheathAttachSocketName.IsNone() &&
		OwnerMesh->DoesSocketExist(WeaponDef->SheathAttachSocketName);
	if (WeaponDef->SheathMesh && bRequireValidSheathSocket && !bHasValidSheathSocket)
	{
		if (OutFailReason)
		{
			*OutFailReason = FString::Printf(TEXT("剑鞘组件不可用或角色缺少剑鞘挂点 [%s]"), *WeaponDef->SheathAttachSocketName.ToString());
		}
		return false;
	}

	const FName WeaponSocket = ResolveDesiredWeaponSocket(OwnerMesh, WeaponDef, bUseSheathedWeaponSocket);
	WeaponMeshComp->SetStaticMesh(WeaponDef->WeaponMesh);
	WeaponMeshComp->AttachToComponent(OwnerMesh, AttachRules, WeaponSocket);

	if (SheathMeshComp)
	{
		if (WeaponDef->SheathMesh && bHasValidSheathSocket)
		{
			SheathMeshComp->AttachToComponent(OwnerMesh, AttachRules, WeaponDef->SheathAttachSocketName);
			SheathMeshComp->SetStaticMesh(WeaponDef->SheathMesh);
		}
		else
		{
			SheathMeshComp->SetStaticMesh(nullptr);
			if (WeaponDef->SheathMesh && OutFailReason)
			{
				*OutFailReason = FString::Printf(TEXT("剑鞘挂点 [%s] 缺失，已跳过剑鞘装配"), *WeaponDef->SheathAttachSocketName.ToString());
			}
		}
	}

	return true;
}

bool FEscapeWeaponAttachmentHelper::RefreshWeaponSocketAttachment(
	USkeletalMeshComponent* OwnerMesh,
	UStaticMeshComponent* WeaponMeshComp,
	const UWeaponDefinition* WeaponDef,
	const FAttachmentTransformRules& AttachRules,
	bool bUseSheathedWeaponSocket)
{
	if (!OwnerMesh || !WeaponMeshComp || !WeaponDef)
	{
		return false;
	}

	const FName DesiredSocket = ResolveDesiredWeaponSocket(OwnerMesh, WeaponDef, bUseSheathedWeaponSocket);
	if (DesiredSocket.IsNone() || !OwnerMesh->DoesSocketExist(DesiredSocket))
	{
		return false;
	}

	WeaponMeshComp->AttachToComponent(OwnerMesh, AttachRules, DesiredSocket);
	return true;
}

void FEscapeWeaponAttachmentHelper::ClearWeaponAndSheathMeshes(
	UStaticMeshComponent* WeaponMeshComp,
	UStaticMeshComponent* SheathMeshComp)
{
	if (WeaponMeshComp)
	{
		WeaponMeshComp->SetStaticMesh(nullptr);
	}
	if (SheathMeshComp)
	{
		SheathMeshComp->SetStaticMesh(nullptr);
	}
}

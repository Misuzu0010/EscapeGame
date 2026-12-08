// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SpringArmComponent.h"
#include "EscapeSpringArmComponent.generated.h"

/**
 * 项目定制第三人称弹簧臂组件。
 * 改进原生 USpringArmComponent：
 * 1. 防穿墙扫掠默认只检测场景静态环境（WorldStatic），彻底忽略敌人、Boss 与 NPC 的 Pawn 碰撞体，
 *    避免玩家靠近敌人时把敌人误判为墙壁导致镜头异常弹跳或上抬；
 * 2. 拉近快速防穿模、离开障碍时按速度平滑恢复臂长，减少镜头突兀跳变。
 */
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent, DisplayName = "项目防穿墙摄像机弹簧臂"))
class ESCAPEGAME_API UEscapeSpringArmComponent : public USpringArmComponent
{
	GENERATED_BODY()

public:
	UEscapeSpringArmComponent(const FObjectInitializer& ObjectInitializer);

	/** 开启后，防穿墙只检测静态场景（WorldStatic），忽略所有角色、敌人、NPC 与动态小物体。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraCollision", meta = (DisplayName = "防穿墙仅检测静态墙体"))
	bool bOnlyCollideWithWorldStatic = true;

	/** 关闭“仅静态墙体”时，依然自动跳过所有 APawn 及其附属物体，避免敌人把镜头顶偏。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraCollision", meta = (DisplayName = "防穿墙忽略所有角色与敌人"))
	bool bIgnorePawnsInCameraCollision = true;

	/** 开启后离开墙面时平滑恢复臂长，避免单帧瞬移回弹。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraCollision", meta = (DisplayName = "防穿墙平滑恢复"))
	bool bSmoothCollisionRecovery = true;

	/** 撞墙时的拉近插值速度；设为 0 表示立即拉近（零穿墙帧）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraCollision", meta = (ClampMin = "0.0", UIMin = "0.0", UIMax = "60.0", DisplayName = "撞墙拉近速度"))
	float CollisionPullInSpeed = 30.f;

	/** 离开墙面后恢复至目标臂长的插值速度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CameraCollision", meta = (ClampMin = "0.1", UIMin = "1.0", UIMax = "30.0", DisplayName = "离墙恢复速度"))
	float CollisionRecoverySpeed = 8.f;

	/** 纯计算辅助：根据理想臂长、命中状态与上帧缓存距离输出平滑后的本帧臂长（供单元测试直验）。 */
	double ComputeBlendedArmDistance(double DesiredDistance, double HitDistance, bool bHitSomething, float DeltaTime);

	/** 重置内部平滑缓存距离（切角色/传送后可调用）。 */
	void ResetCollisionBlendState() { bHasCachedArmDistance = false; }

protected:
	virtual void UpdateDesiredArmLocation(bool bDoTrace, bool bDoLocationLag, bool bDoRotationLag, float DeltaTime) override;
	virtual FVector BlendLocations(const FVector& DesiredArmLocation, const FVector& TraceHitLocation, bool bHitSomething, float DeltaTime) override;

private:
	/** 执行过滤 Pawn 后的环境防穿墙球形扫掠。 */
	bool PerformEnvironmentCameraSweep(const FVector& ArmOrigin, const FVector& DesiredLoc, FHitResult& OutHit) const;

	/** 判断命中 Actor 是否属于角色/敌人及其附着物。 */
	static bool IsPawnOrAttachedToPawn(const AActor* Actor);

	/** 当前平滑后的实际臂长缓存。 */
	double CachedArmDistance = 0.0;
	bool bHasCachedArmDistance = false;
};

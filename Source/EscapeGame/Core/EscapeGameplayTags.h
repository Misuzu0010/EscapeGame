#pragma once

#include "CoreMinimal.h"
#include "NativeGameplayTags.h" // 香子兰认证：这个头文件是神！

// 绝对命令：这里必须用 namespace，不能用 struct 喵！
namespace EscapeGameplayTags
{
    // ==========================================
    // 1. 输入标签 (Input)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_LightAttack);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_HeavyAttack);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_Dodge);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_Jump);
    //1技能
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_Skill_1);
    //2技能
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_Skill_2);
    //用药水
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Input_Action_UseItem);

    // ==========================================
    // 2. 动作标签 (Actions)
    // ==========================================
    
    //攻击
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_Attacking);
    //闪避
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_Dodging);
    // 翻滚能力存续期间持有，用于禁止起跳；结束或中断时由 GAS 自动移除。
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_Rolling);
    // 弹反动作存续期间持有，用于状态互斥与输入阻断。
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_Parrying);
    // 使用道具（如喝药）期间持有。
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_UsingItem);
    // 战技架势（L2 居合/战姿）持续期间持有。
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_Stance);
    //死亡
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_State_Dead);
    //4轻击
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_Combat_Light_1);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_Combat_Light_2);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_Combat_Light_3);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_Combat_Light_4);
    //释放
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_ChargedAttack_Release);
    //重击蓄力
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_Combat_Heavy_Charge);
    //跳劈
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Action_Combat_AirAttack);
	// 玩家四段轻攻击能力。
	// 所有战斗 Ability 的父标签；处决期间用于一次性封锁其他战斗 Ability。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat);
	// 玩家四段轻攻击能力。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_LightCombo);
	// 第四段命中后可用的一次性重击能力。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_PowerAttack);
	// 玩家闪避能力。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Dodge);
	/** 双击闪避键触发的八向翻滚。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Roll);
	/** 空中起手、落地劈砍的攻击。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_AirAttack);
	// 玩家主动弹反能力。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Parry);
	// 对失衡目标使用的处决能力。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Execution);
	// 战技架势能力（按住 L2 进入，派生 R1/R2 战技）。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Stance);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_Buff);
	/** 所有帧同步消耗品共用的喝药 Ability 标签。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_DrinkPotion);
	// 供行为树激活的 Boss 基础攻击能力。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_BossAttack);
	/** 普通近战敌人的单次攻击，不沿用 Boss 的弹反分类。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Combat_EnemyMelee);
	/** 所有被动受击/控制/死亡 GAS 能力的父标签（与主动 Ability.Combat.* 层级正交，互不误取消）。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Reaction);
	/** 被动受击能力：承接普通受击、破势硬直（HitBreak）、被弹反硬直（Parried）与空中三段大型受击。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Reaction_HitReact);
	/** 被动独立眩晕能力：唯一授予 State.Debuff.Stun 并驱动 AnimBP 眩晕态。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Reaction_Stun);
	/** 被动倒地能力：托管统一三段式 AM_KnockDown、旧回退三段蒙太奇与起身回满架势闭环。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Reaction_KnockDown);
	/** 被动死亡能力：唯一负责死亡停机、死亡蒙太奇与延迟死亡结算闭环。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Reaction_Death);
	// 允许锁存预输入（AllowLatchMask）的通用动画脉冲窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_InputLatch);
	// 允许缓存下一段轻攻击输入的动画窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_Combo);
	// 允许闪避取消当前攻击的动画窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_DodgeCancel);
	// 允许移动提前取消收招后摇的动画脉冲窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_MoveCancel);
	// 闪避动作中的无敌帧动画窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_DodgeIFrame);
	// 接受弹反判定的动画窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_Parry);
	// 允许响应攻击 Trace Notify 的动画窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_AttackTrace);
	// 近战武器射线检测开启期间的动画脉冲窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_MeleeDetection);
	// 预留给处决对位与命中时机的动画窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_Execution);
	// 动画时间轴局部霸体窗口（供 Boss/重招在挥击核心帧期间开启霸体）。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_Combat_SuperArmor);
	// Boss 招中动态派生决策窗口（对应法环 TAE JumpTable 连招派生点）。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Window_AI_ComboBranch);
	// 玩家当前持有一次 PowerAttack 使用资格。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Combat_PowerAttackReady);

    // ==========================================
    // 3. 角色状态 (States)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Grounded);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Movement_Airborne);
    //无敌帧
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Status_Invincible);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Status_HyperArmor);
	// Boss 转阶段期间使用的霸体状态，可按配置延续到阶段三。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Status_SuperArmor);
	// 当前处于可成功响应攻击的弹反窗口。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Status_Parrying);
	// Posture 归零后可被处决的派生状态。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Status_Executable);
    //被控（旧被弹反后摇兼容标签，逐步由 State.Debuff.Parried 取代）
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Status_Blocking);
	/** 常规受击硬直态（可经闪避脱出窗口/连击脱出保护打断）。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Control_HitReact);
	/** 韧性破势硬直态（独立于 State.Debuff.Stun，避免误触发 ABP MainLocomotion::Stunned）。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Debuff_HitBreak);
	/** 攻击被玩家弹反后的硬直态（独立于 State.Debuff.Stun，语义清晰）。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Debuff_Parried);
    //独立眩晕（唯一驱动 CharacterAnimInstance::bIsStunned）
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Debuff_Stun);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Debuff_Knockdown);
    //燃烧
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Debuff_Burn);

	// ==========================================
	// 3.5 FSM 主态事实源与跨层锁标签 (仅 Arbiter / GE 可写)
	// ==========================================
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Idle);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Moving);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Crouching);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Sprinting);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Jumping);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Interacting);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Stance);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Attacking);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Dodging);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Parrying);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_UsingItem);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_HitReact);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_KnockDown);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Stunned);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Execution);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Master_Dead);
	// 上层探索/交战模式标签（脱战冲刺免耐/纳刀 vs 交战态）。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_CombatMode_OutOfCombat);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_CombatMode_InCombat);
	// 处决/演出期间暂缓 Boss 转阶段。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Lock_PhaseTransition);
	// 处决/抓投演出期间延迟死亡结算。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Lock_DeathDeferred);

    // ==========================================
    // 4. 事件与属性 (Events & Data)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Montage_ComboWindow_Open);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Montage_ComboWindow_Close);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Hit);
	/** 经 SendGameplayEventToActor 触发被动受击反应能力族的规范事件标签。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Reaction_Hit);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Reaction_HitBreak);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Reaction_Parried);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Reaction_Stun);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Reaction_KnockDown);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Event_Combat_Reaction_Death);
	/** 独立眩晕时长 SetByCaller 键（秒）。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_StunDuration);

    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage_Physical);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage_Fire);
	// 普通攻击只传动作倍率，生命伤害由属性集参与计算。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_DamageMultiplier);
	// 处决暂时沿用已有伤害规则，与普通属性攻击分开。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_ExecutionDamage);
	// GameplayEffect 的架势伤害 SetByCaller 键。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_PostureDamage);
	// GameplayEffect 的架势恢复 SetByCaller 键。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_PostureRecovery);
	// GameplayEffect 的生命恢复 SetByCaller 键。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_HealthRecovery);
	// GameplayEffect 的耐力消耗 SetByCaller 键。
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_StaminaCost);
	// 装备常驻属性加成的 SetByCaller 键集合。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_MaxHealth);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_MaxStamina);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_MaxPosture);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_AttackPower);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_Defense);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_CriticalChance);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Equipment_CriticalDamage);
	/** 敌人动态属性缩放的 SetByCaller 键（生命上限倍率与攻击力倍率）。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_EnemyScale_MaxHealth);
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_EnemyScale_AttackPower);
	/** 任务永久生命上限奖励的 SetByCaller 键。 */
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_SetByCaller_Reward_MaxHealth);
	// Boss 当前处于基础战斗阶段。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Boss_Phase_2);
	// Boss 当前处于追加技能阶段。
	ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Boss_Phase_3);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_HitDirection_Front);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_HitDirection_Back);

    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Skill_1);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Dodge);

    // ==========================================
    // 5. 对话系统 (Dialogue)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Gatekeeper_Intro);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Gatekeeper_Root);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Gatekeeper_KeyHint);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Gatekeeper_OpenGate);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Gatekeeper_AskKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Gatekeeper_TurnInKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Gatekeeper_Leave);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_NPC01_Intro);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_NPC01_Root);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_NPC01_Danger);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_AskDanger);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_Back);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_Leave);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_LeaveAfterHint);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_NPC01_QuestTest);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_NPC01_QuestOffer);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_NPC01_QuestAccepted);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_NPC01_QuestInProgress);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_NPC01_QuestComplete);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_AcceptQuest);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_DeclineQuest);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_AskProgress);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_NPC01_TurnInQuest);

    // ==========================================
    // 6. 对话参与者与任务 (NPC / Quest)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(NPC_Village_Gatekeeper);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(NPC_NPC01);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Boss_Gatekeeper);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Main_FindGateKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Objective_FindGateKey_CollectKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_NPC01_FindTestKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Objective_NPC01_CollectTestKey);

    // ==========================================
    // 7. 物品、旗标、遭遇战与奖励 (Item / Flag / Encounter / Reward)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Item_Key_MainGate);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Item_Key_NPC01_TestKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_World_MainGateUnlocked);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Dialogue_Gatekeeper_IntroSeen);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Dialogue_NPC01_IntroSeen);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Quest_NPC01_Accepted);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Combat_GatekeeperIntroPlayed);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Encounter_Boss_Gatekeeper);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Puzzle_Courtyard_StatueOrder);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reward_Item_GateKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reward_Item_NPC01_TestKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reward_Message_NPC01_Thanks);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Reward_Unlock_MainGate);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(WorldEvent_MainGate_Opened);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Unlock_Area_MainGate);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Attribute_Player_MaxHealth);

    // ==========================================
    // 8. 人物表现预留 (Character Presentation)
    // ==========================================
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Expression_Neutral);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Expression_Happy);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Expression_Worried);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Gesture_Idle);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Gesture_Talk);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Gesture_Point);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Character_Focus_Player);

    // ==========================================
    // 9. 亚坛高原关卡闭环 (Altus Plateau Gameplay Loop)
    // ==========================================
    /** 亚坛主线任务与分阶段目标。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Altus_ClearArena);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Objective_Altus_ExploreWarmup);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Objective_Altus_FindRelicKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Objective_Altus_UnlockBossGate);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Quest_Objective_Altus_DefeatGodefroy);

    /** 亚坛营地 NPC 与对话资产标识。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(NPC_Altus_Guide);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(NPC_Altus_Merchant);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Altus_Guide);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Altus_Merchant);

    /** 亚坛向导（艾尔文）对话节点与选项标识。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_Router);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_Offer);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_Accepted);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_InProgressNoKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_HasKeyNotOpen);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_GateOpened);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_TurnIn);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Guide_PostClear);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Branch_PostClear);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Branch_TurnIn);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Branch_GateOpened);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Branch_HasKey);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Branch_InProgress);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Branch_Offer);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_AcceptQuest);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_AskTips);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_TurnInQuest);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Guide_Leave);

    /** 亚坛流浪商人（马洛）对话节点与选项标识。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Merchant_Router);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Merchant_Root);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Merchant_RootPostClear);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Merchant_ShopPlaceholder);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Merchant_TreasureHints);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Node_Altus_Merchant_Lore);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_Branch_PostClear);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_Branch_Default);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_OpenShop);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_AskHints);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_AskLore);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_Back);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Dialogue_Option_Altus_Merchant_Leave);

    /** 亚坛敌人层级与 Boss 遭遇战标识。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Altus);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Altus_Katana);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Altus_EliteGuard);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Enemy_Boss_AltusGodefroy);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Encounter_Boss_AltusGodefroy);

    /** 亚坛关键任务物品与传说奖励装备标识（与 DT_ItemData RowName 一致）。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Item_Key_AltusRelic);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Item_Equip_RelicBelt_GodefroyCrest);

    /** 亚坛全局旗标、世界事件与区域地点标签。 */
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_GuideMet);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_BossGateUnlocked);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_BossDefeated);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_MainLoopCompleted);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_Chest_POI1);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_Chest_POI2);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_Chest_POI3);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Flag_Altus_Chest_POI4);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(WorldEvent_Altus_BossGateUnlocked);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(WorldEvent_Altus_BossDefeated);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_SafeCamp);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_POI1);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_POI2);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_POI3);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_POI4);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_BossForecourt);
    ESCAPEGAME_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Location_Altus_BossArena);
}

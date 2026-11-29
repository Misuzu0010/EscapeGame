# 玩家资产迁移与旧太刀资源整理（2026-11-10）

本记录接续同日的玩家动画阶段总结。当前有效资源以 `/Game/ThirdPerson` 为准；此前日志中的 `/Game/临时目录` 路径是历史位置。

## 已完成的迁移

使用 Editor 原生资产重命名与重定向修复接口，将临时目录 371 项资产迁入 ThirdPerson，更新引用并保存迁移涉及的资源。没有用文件系统直接移动 `.uasset`。

| 用途 | 当前目录 |
| --- | --- |
| 玩家动画序列 | `/Game/ThirdPerson/AnimationAsset/Sequences` |
| Montage | `/Game/ThirdPerson/AnimationAsset/Montages` |
| 移动混合空间 | `/Game/ThirdPerson/AnimationAsset/Locomotion` |
| AnimBP | `/Game/ThirdPerson/AnimationAsset` |
| 玩家 Ability 蓝图 | `/Game/ThirdPerson/Blueprints/Abilities` |
| 动画通知蓝图 | `/Game/ThirdPerson/AnimNotifyForEscape` |
| 动画数据 | `/Game/ThirdPerson/Data` |
| 武器定义 | `/Game/ThirdPerson/Weapon` |
| 物品 | `/Game/ThirdPerson/Items` |
| 原版剑、剑鞘及重定向所需模板资源 | `/Game/ThirdPerson/KatanaDemo` |
| 玩家重定向器 | `/Game/ThirdPerson/PersonalCharacter/Yuno/Retargeting` |

主人物 `BP_Yuno.EscapeCombatComp.CharacterAnimData` 与轻击 Ability 的 `CombatData` 统一指向 `/Game/ThirdPerson/Data/DA_Anim_LightCombo_Yuno`。武器定义为 `/Game/ThirdPerson/Weapon/DA_Weapon_Katana_Yuno`，剑和剑鞘位于 `KatanaDemo/Mannequin/Character/Mesh`。

迁移前后 371 项元数据按新旧路径归一化比较，差异为 0；54 个 Montage 的 Section 与 SlotAnimTracks 原生反射数据比较，差异为 0。没有调整动画时长、帧率、通知时间、战斗规则或身体动作。

迁移证据及 652 个文件备份位于项目 `Saved/UE_MCP_Bridge/thirdperson-migration-20261110/`，包含映射清单、SHA256 索引、前后快照、Montage 结构与引用审计。

## 旧资源清理范围与依据

用户明确旧资源不要，只保留新的。已审计以下删除集合的全部外部引用，清单之外引用为 0：

- `/Game/Katana_Animations`。
- `/Game/Katana_Animations_temp`。
- `/Game/ThirdPerson/AnimationAsset/ABP_SamuraiYuno`：无外部引用的旧 AnimBP，仍引用旧目录动画。
- `/Game/ThirdPerson/KatanaDemo/Maps/Demo_map` 及 `Demo_map_BuiltData`：只用于原版模板动作演示；地图仍引用旧目录 274 项动作，没有把不同骨架的玩家动作强塞给模板演示角色。

清单共 870 个资产对象、868 个包。删除前备份 869 个磁盘文件（包括保留的当前 AnimBP 保存前版本），共 726,450,346 字节，逐份核对 SHA256。备份与清单位于项目 `Saved/UE_MCP_Bridge/legacy-katana-cleanup-20261110/`。备份不在 Content 下，不参与游戏资源引用。

备份记录的是磁盘状态。旧临时目录的 `AnimationForYuno/AS_Idle_Seq` 原有未保存状态已列入清单，按旧资源清理处理；没有保存所有 dirty 资源。当前 `ABP_Final_Samurai` 只保存迁移引起的引用变化，没有手动编译。

剑鞘配置工具 `Tools/Editor/configure_katana_sheath.py` 已改为新 DA 与剑鞘路径。本轮没有重新运行装配脚本，不覆盖用户已微调的挂点。

## 批量删除与残留处理

原生 `delete_loaded_assets` 返回成功，两个旧目录的注册表资产数均为 0，额外旧 AnimBP、演示地图及 BuiltData 也已删除。批量调用超过桥接默认超时后仍在 Editor 内执行；等待结果文件完成后才继续，没有重复发送整批删除。

磁盘复核发现旧 `Katana_Animations_temp/AnimationForYuno/AS_Idle_Seq.uasset` 仍残留。尝试在同一会话重扫并重新加载该残留时，触发 `AnimationData` 调用栈中的 `SharedPointer.h:1112 / IsValid()` 断言，Editor 崩溃退出。没有把这次失败描述为验证通过。

Editor 退出后，核对残留文件 SHA256 与清理备份一致，将该单一文件移入 `Saved/UE_MCP_Bridge/legacy-katana-cleanup-20261110/quarantine/`，没有覆盖或删除备份。随后直接启动已有 Editor 可执行文件恢复项目，没有启动 C++ 构建。崩溃证据位于 `Saved/Crashes/UECC-Windows-34D00DD24025CEEC6A861BA995BCB146_0000/`。

## 重启后的最终核验

- Editor 与桥接已恢复。自动保存恢复列表只有上述弃用待机动画，按用户清理旧资源的要求跳过恢复。
- 两个旧目录的注册表资产数均为 0，空目录也已清除；旧 AnimBP、Demo 地图及 BuiltData 均不存在。
- 迁入的 371 项中丢弃 Demo 地图及 BuiltData 两项，保留 369 项；逐项可加载，无缺失，元数据与迁移完成快照相比差异为 0。
- 从玩家 BP、主动画 DA、BattleScene、RTG_Samurai 分别递归检查 254、97、175、107 个项目内依赖包，没有已删除包引用或缺失依赖。
- 回读确认玩家动画数据与轻击 Ability 数据均为新的 `DA_Anim_LightCombo_Yuno`；武器和剑鞘仍引用 ThirdPerson 下的网格，挂点分别为 `WeaponSocket`、`SheathSocket`。
- 核验结束时 dirty content 与 dirty map 列表均为空。完整结果见清理备份目录中的 `verification.json`。

## 验证边界

没有手动启动 UE/C++ 编译、蓝图编译、自动化测试或 PIE。动画播放、连段衔接、挥刀伤害、剑鞘混合过渡仍需实际运行验收。加载与删除旧动画时 Editor 可能自行构建压缩数据，这不代表代码编译或运行验收通过。

继续保持未暂存、未提交，等待用户完成版本文件整理。

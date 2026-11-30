# 文档迁移记录

整理日期：2026-11-13。下表路径均相对项目根目录；每一份原文都有独立目标，没有删除或合并正文。旧入口 `Source/EscapeGame/Docs/README.md` 保留跳转。整理前原件额外备份在本机临时目录，备份位置：`D:/vcpkg_temp/Temp/escape_docs_20261113_o_3xrik6`。

[返回文档导航](README.md)

## 迁移规则

- 两处文档合并至项目根目录 `Docs/`。
- `superpowers/specs` → `Designs/<系统>`；`superpowers/plans` → `Plans/<系统>`，其中三篇记录转入开发日志。
- `thinking` → `Notes`；`Plan` 中旧架构 → `Archive/Architecture`；原 `Plans/Archive` → `Archive/Plans`。
- 相对源码链接和可明确定位的旧文档引用随迁移更新。历史命令属于记录，不表示应直接重跑。
- 2026-06-24 与 2026-07-01 两份 Dialogue 架构正文不同，旧版归档、新版保留在架构目录。
- 整理前主导航和日志规范原文保留在归档中；其目录树、命名约定和迁移描述只供回溯。
- `Source/EscapeGame/Docs/.vscode/settings.json` 属于本地编辑器设置，保留原位。

## 文件位置对照

| 整理前 | 整理后 |
| --- | --- |
| `Docs/superpowers/plans/2026-07-23-resource-importer-euw-builder.md` | [Plans/Tools/2026-07-23-resource-importer-euw-builder.md](Plans/Tools/2026-07-23-resource-importer-euw-builder.md) |
| `Docs/superpowers/specs/2026-07-23-resource-importer-euw-builder-design.md` | [Designs/Tools/2026-07-23-resource-importer-euw-builder-design.md](Designs/Tools/2026-07-23-resource-importer-euw-builder-design.md) |
| `Source/EscapeGame/Docs/AI_Memory/architecture.md` | [AI_Memory/architecture.md](AI_Memory/architecture.md) |
| `Source/EscapeGame/Docs/AI_Memory/code_review_bugs.md` | [AI_Memory/code_review_bugs.md](AI_Memory/code_review_bugs.md) |
| `Source/EscapeGame/Docs/AI_Memory/collaboration_rules.md` | [AI_Memory/collaboration_rules.md](AI_Memory/collaboration_rules.md) |
| `Source/EscapeGame/Docs/AI_Memory/README.md` | [AI_Memory/README.md](AI_Memory/README.md) |
| `Source/EscapeGame/Docs/Architecture/Dialogue/dialogue_system_overview.md` | [Architecture/Dialogue/dialogue_system_overview.md](Architecture/Dialogue/dialogue_system_overview.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/01-角色与ASC.md` | [Architecture/GAS/01-角色与ASC.md](Architecture/GAS/01-角色与ASC.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/02-属性与GameplayEffect.md` | [Architecture/GAS/02-属性与GameplayEffect.md](Architecture/GAS/02-属性与GameplayEffect.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/03-Ability与动画事件.md` | [Architecture/GAS/03-Ability与动画事件.md](Architecture/GAS/03-Ability与动画事件.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/04-敌人Boss与AI桥接.md` | [Architecture/GAS/04-敌人Boss与AI桥接.md](Architecture/GAS/04-敌人Boss与AI桥接.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/05-特殊状态与处决.md` | [Architecture/GAS/05-特殊状态与处决.md](Architecture/GAS/05-特殊状态与处决.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/06-调试测试与常见误区.md` | [Architecture/GAS/06-调试测试与常见误区.md](Architecture/GAS/06-调试测试与常见误区.md) |
| `Source/EscapeGame/Docs/Architecture/GAS/README.md` | [Architecture/GAS/README.md](Architecture/GAS/README.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-06-27.md` | [DevelopmentLogs/2026-06-27.md](DevelopmentLogs/2026-06-27.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-06-29.md` | [DevelopmentLogs/2026-06-29.md](DevelopmentLogs/2026-06-29.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-07-02.md` | [DevelopmentLogs/2026-07-02.md](DevelopmentLogs/2026-07-02.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-07-11.md` | [DevelopmentLogs/2026-07-11.md](DevelopmentLogs/2026-07-11.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-07-14.md` | [DevelopmentLogs/2026-07-14.md](DevelopmentLogs/2026-07-14.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-07-26.md` | [DevelopmentLogs/2026-07-26.md](DevelopmentLogs/2026-07-26.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-07-28.md` | [DevelopmentLogs/2026-07-28.md](DevelopmentLogs/2026-07-28.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-07-30.md` | [DevelopmentLogs/2026-07-30.md](DevelopmentLogs/2026-07-30.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-08-28.md` | [DevelopmentLogs/2026-08-28.md](DevelopmentLogs/2026-08-28.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-08-30.md` | [DevelopmentLogs/2026-08-30.md](DevelopmentLogs/2026-08-30.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-08-31.md` | [DevelopmentLogs/2026-08-31.md](DevelopmentLogs/2026-08-31.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-09-17.md` | [DevelopmentLogs/2026-09-17.md](DevelopmentLogs/2026-09-17.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-10-jump-cancel-and-dodge-run.md` | [DevelopmentLogs/2026-11-10-jump-cancel-and-dodge-run.md](DevelopmentLogs/2026-11-10-jump-cancel-and-dodge-run.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-10-player-animation-checkpoint.md` | [DevelopmentLogs/2026-11-10-player-animation-checkpoint.md](DevelopmentLogs/2026-11-10-player-animation-checkpoint.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-10-player-assets-migration.md` | [DevelopmentLogs/2026-11-10-player-assets-migration.md](DevelopmentLogs/2026-11-10-player-assets-migration.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-10-player-power-attack-input.md` | [DevelopmentLogs/2026-11-10-player-power-attack-input.md](DevelopmentLogs/2026-11-10-player-power-attack-input.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-10-w-key-jump-fix.md` | [DevelopmentLogs/2026-11-10-w-key-jump-fix.md](DevelopmentLogs/2026-11-10-w-key-jump-fix.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-12-normal-enemy-melee.md` | [DevelopmentLogs/2026-11-12-normal-enemy-melee.md](DevelopmentLogs/2026-11-12-normal-enemy-melee.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-12-player-air-roll-jump.md` | [DevelopmentLogs/2026-11-12-player-air-roll-jump.md](DevelopmentLogs/2026-11-12-player-air-roll-jump.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-12-quest-ui-reassembly.md` | [DevelopmentLogs/2026-11-12-quest-ui-reassembly.md](DevelopmentLogs/2026-11-12-quest-ui-reassembly.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/2026-11-13.md` | [DevelopmentLogs/2026-11-13.md](DevelopmentLogs/2026-11-13.md) |
| `Source/EscapeGame/Docs/DevelopmentLogs/README.md` | [Archive/Navigation/2026-11-13-development-logs-readme.md](Archive/Navigation/2026-11-13-development-logs-readme.md) |
| `Source/EscapeGame/Docs/Plan/dialogue_folder_architecture_overview.md` | [Archive/Architecture/Dialogue/2026-06-24-dialogue-folder-architecture-overview.md](Archive/Architecture/Dialogue/2026-06-24-dialogue-folder-architecture-overview.md) |
| `Source/EscapeGame/Docs/Plans/Archive/Dialogue/dialogue_select_option_execution_plan.md` | [Archive/Plans/Dialogue/dialogue_select_option_execution_plan.md](Archive/Plans/Dialogue/dialogue_select_option_execution_plan.md) |
| `Source/EscapeGame/Docs/Plans/Archive/Dialogue/minimum_mission_and_dialogue_request.md` | [Archive/Plans/Dialogue/minimum_mission_and_dialogue_request.md](Archive/Plans/Dialogue/minimum_mission_and_dialogue_request.md) |
| `Source/EscapeGame/Docs/Plans/Archive/Dialogue/mission_and_dialogue.md` | [Archive/Plans/Dialogue/mission_and_dialogue.md](Archive/Plans/Dialogue/mission_and_dialogue.md) |
| `Source/EscapeGame/Docs/Plans/Combat/combat_input_window_refactor_guide.md` | [Plans/Combat/combat_input_window_refactor_guide.md](Plans/Combat/combat_input_window_refactor_guide.md) |
| `Source/EscapeGame/Docs/Plans/Combat/combat_system_plan.md` | [Plans/Combat/combat_system_plan.md](Plans/Combat/combat_system_plan.md) |
| `Source/EscapeGame/Docs/Plans/Dialogue/2026-08-29-quest-journal-runtime-design.md` | [Designs/Dialogue/2026-08-29-quest-journal-runtime-design.md](Designs/Dialogue/2026-08-29-quest-journal-runtime-design.md) |
| `Source/EscapeGame/Docs/Plans/Dialogue/2026-08-29-quest-journal-runtime-plan.md` | [Plans/Dialogue/2026-08-29-quest-journal-runtime-plan.md](Plans/Dialogue/2026-08-29-quest-journal-runtime-plan.md) |
| `Source/EscapeGame/Docs/Plans/Dialogue/dialogue_prototype_verification_plan.md` | [Plans/Dialogue/dialogue_prototype_verification_plan.md](Plans/Dialogue/dialogue_prototype_verification_plan.md) |
| `Source/EscapeGame/Docs/README.md` | [Archive/Navigation/2026-11-13-source-docs-readme.md](Archive/Navigation/2026-11-13-source-docs-readme.md) |
| `Source/EscapeGame/Docs/Reference/Api/dialogue_quest_api_quick_reference.md` | [Reference/Api/dialogue_quest_api_quick_reference.md](Reference/Api/dialogue_quest_api_quick_reference.md) |
| `Source/EscapeGame/Docs/Reference/Api/ue_automation_test_quick_reference.md` | [Reference/Api/ue_automation_test_quick_reference.md](Reference/Api/ue_automation_test_quick_reference.md) |
| `Source/EscapeGame/Docs/Reference/Api/ue_delegate_multicast_api_quick_reference.md` | [Reference/Api/ue_delegate_multicast_api_quick_reference.md](Reference/Api/ue_delegate_multicast_api_quick_reference.md) |
| `Source/EscapeGame/Docs/Reference/Build/advanced-combat-acceptance-checklist.md` | [Reference/Build/advanced-combat-acceptance-checklist.md](Reference/Build/advanced-combat-acceptance-checklist.md) |
| `Source/EscapeGame/Docs/Reference/Build/advanced-combat-asset-assembly-matrix.md` | [Reference/Build/advanced-combat-asset-assembly-matrix.md](Reference/Build/advanced-combat-asset-assembly-matrix.md) |
| `Source/EscapeGame/Docs/Reference/Build/gas_combat_validation_runbook.md` | [Reference/Build/gas_combat_validation_runbook.md](Reference/Build/gas_combat_validation_runbook.md) |
| `Source/EscapeGame/Docs/Reference/Build/ue_build_pipeline.md` | [Reference/Build/ue_build_pipeline.md](Reference/Build/ue_build_pipeline.md) |
| `Source/EscapeGame/Docs/Reference/Debugging/combat_refactor_notes.md` | [Reference/Debugging/combat_refactor_notes.md](Reference/Debugging/combat_refactor_notes.md) |
| `Source/EscapeGame/Docs/Reference/Debugging/hud_sprint_combat_debug_lessons.md` | [Reference/Debugging/hud_sprint_combat_debug_lessons.md](Reference/Debugging/hud_sprint_combat_debug_lessons.md) |
| `Source/EscapeGame/Docs/Reference/Debugging/umg_builder_and_reflection_debug_lessons.md` | [Reference/Debugging/umg_builder_and_reflection_debug_lessons.md](Reference/Debugging/umg_builder_and_reflection_debug_lessons.md) |
| `Source/EscapeGame/Docs/Reference/Guides/batch_anim_root_motion_tool.md` | [Reference/Guides/batch_anim_root_motion_tool.md](Reference/Guides/batch_anim_root_motion_tool.md) |
| `Source/EscapeGame/Docs/Reference/Guides/character_attribute_defaults.md` | [Reference/Guides/character_attribute_defaults.md](Reference/Guides/character_attribute_defaults.md) |
| `Source/EscapeGame/Docs/Reference/Guides/combat_player_debug_hud.md` | [Reference/Guides/combat_player_debug_hud.md](Reference/Guides/combat_player_debug_hud.md) |
| `Source/EscapeGame/Docs/Reference/Guides/inventory_ui_interactions.md` | [Reference/Guides/inventory_ui_interactions.md](Reference/Guides/inventory_ui_interactions.md) |
| `Source/EscapeGame/Docs/Reference/Guides/lyra_project_guide.md` | [Reference/Guides/lyra_project_guide.md](Reference/Guides/lyra_project_guide.md) |
| `Source/EscapeGame/Docs/Reference/Guides/resource_importer_euw_setup.md` | [Reference/Guides/resource_importer_euw_setup.md](Reference/Guides/resource_importer_euw_setup.md) |
| `Source/EscapeGame/Docs/Reference/Guides/weapon_importer_euw_setup.md` | [Reference/Guides/weapon_importer_euw_setup.md](Reference/Guides/weapon_importer_euw_setup.md) |
| `Source/EscapeGame/Docs/Reference/Patterns/combat_runtime_state_patterns.md` | [Reference/Patterns/combat_runtime_state_patterns.md](Reference/Patterns/combat_runtime_state_patterns.md) |
| `Source/EscapeGame/Docs/Reference/Patterns/threading_snapshot_and_wind_patterns.md` | [Reference/Patterns/threading_snapshot_and_wind_patterns.md](Reference/Patterns/threading_snapshot_and_wind_patterns.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-06-03-weapon-importer.md` | [Plans/Tools/2026-06-03-weapon-importer.md](Plans/Tools/2026-06-03-weapon-importer.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-11-disable-hardware-ray-tracing.md` | [Plans/Rendering/2026-07-11-disable-hardware-ray-tracing.md](Plans/Rendering/2026-07-11-disable-hardware-ray-tracing.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-23-resource-importer.md` | [Plans/Tools/2026-07-23-resource-importer.md](Plans/Tools/2026-07-23-resource-importer.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-26-quest-journal.md` | [Plans/Dialogue/2026-07-26-quest-journal.md](Plans/Dialogue/2026-07-26-quest-journal.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-26-resource-importer-plugin-migration.md` | [Plans/Tools/2026-07-26-resource-importer-plugin-migration.md](Plans/Tools/2026-07-26-resource-importer-plugin-migration.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-26-resource-importer-recursive-folder-import.md` | [Plans/Tools/2026-07-26-resource-importer-recursive-folder-import.md](Plans/Tools/2026-07-26-resource-importer-recursive-folder-import.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-26-unified-character-attributes.md` | [Plans/Character/2026-07-26-unified-character-attributes.md](Plans/Character/2026-07-26-unified-character-attributes.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-28-character-attributes-static-wbp-plan.md` | [Plans/UI/2026-07-28-character-attributes-static-wbp-plan.md](Plans/UI/2026-07-28-character-attributes-static-wbp-plan.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-28-dialogue-ui-assembly.md` | [Plans/Dialogue/2026-07-28-dialogue-ui-assembly.md](Plans/Dialogue/2026-07-28-dialogue-ui-assembly.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-28-inventory-umg-builder.md` | [Plans/UI/2026-07-28-inventory-umg-builder.md](Plans/UI/2026-07-28-inventory-umg-builder.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-28-quest-tracker-umg-builder.md` | [Plans/Dialogue/2026-07-28-quest-tracker-umg-builder.md](Plans/Dialogue/2026-07-28-quest-tracker-umg-builder.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-07-30-quest-tracker-reference-reassembly.md` | [Plans/Dialogue/2026-07-30-quest-tracker-reference-reassembly.md](Plans/Dialogue/2026-07-30-quest-tracker-reference-reassembly.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-08-02-quest-journal-python-assembly.md` | [Plans/Dialogue/2026-08-02-quest-journal-python-assembly.md](Plans/Dialogue/2026-08-02-quest-journal-python-assembly.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-08-03-quest-journal-dynamic-ready-assembly.md` | [Plans/Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly.md](Plans/Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-08-03-wbp-native-parent-placeholders.md` | [Plans/UI/2026-08-03-wbp-native-parent-placeholders.md](Plans/UI/2026-08-03-wbp-native-parent-placeholders.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-08-31-advanced-combat-boss-demo-plan.md` | [Plans/Combat/2026-08-31-advanced-combat-boss-demo-plan.md](Plans/Combat/2026-08-31-advanced-combat-boss-demo-plan.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-09-17-advanced-combat-boss-demo-atomic-development-plan.md` | [Plans/Combat/2026-09-17-advanced-combat-boss-demo-atomic-development-plan.md](Plans/Combat/2026-09-17-advanced-combat-boss-demo-atomic-development-plan.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-10-22-animation-notify-and-reaction-state-atomic-plan.md` | [Plans/Combat/2026-10-22-animation-notify-and-reaction-state-atomic-plan.md](Plans/Combat/2026-10-22-animation-notify-and-reaction-state-atomic-plan.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-10-23-animation-notify-montage-editor-audit.md` | [DevelopmentLogs/2026-10-23-animation-notify-montage-editor-audit.md](DevelopmentLogs/2026-10-23-animation-notify-montage-editor-audit.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-10-23-attack-detection-decoupling-atomic-plan.md` | [Plans/Combat/2026-10-23-attack-detection-decoupling-atomic-plan.md](Plans/Combat/2026-10-23-attack-detection-decoupling-atomic-plan.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-10-23-item-animation-bridge-checklist.md` | [Plans/Combat/2026-10-23-item-animation-bridge-checklist.md](Plans/Combat/2026-10-23-item-animation-bridge-checklist.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-11-09-player-melee-lifecycle-followup.md` | [DevelopmentLogs/2026-11-09-player-melee-lifecycle-followup.md](DevelopmentLogs/2026-11-09-player-melee-lifecycle-followup.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-11-10-katana-retarget-recovery.md` | [DevelopmentLogs/2026-11-10-katana-retarget-recovery.md](DevelopmentLogs/2026-11-10-katana-retarget-recovery.md) |
| `Source/EscapeGame/Docs/superpowers/plans/2026-11-12-normal-enemy-melee-continuation.md` | [Plans/Combat/2026-11-12-normal-enemy-melee-continuation.md](Plans/Combat/2026-11-12-normal-enemy-melee-continuation.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-06-03-weapon-importer-design.md` | [Designs/Tools/2026-06-03-weapon-importer-design.md](Designs/Tools/2026-06-03-weapon-importer-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-11-disable-hardware-ray-tracing-design.md` | [Designs/Rendering/2026-07-11-disable-hardware-ray-tracing-design.md](Designs/Rendering/2026-07-11-disable-hardware-ray-tracing-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-13-quest-hud-design.md` | [Designs/Dialogue/2026-07-13-quest-hud-design.md](Designs/Dialogue/2026-07-13-quest-hud-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-23-resource-importer-design.md` | [Designs/Tools/2026-07-23-resource-importer-design.md](Designs/Tools/2026-07-23-resource-importer-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-26-quest-journal-design.md` | [Designs/Dialogue/2026-07-26-quest-journal-design.md](Designs/Dialogue/2026-07-26-quest-journal-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-26-resource-importer-plugin-migration-design.md` | [Designs/Tools/2026-07-26-resource-importer-plugin-migration-design.md](Designs/Tools/2026-07-26-resource-importer-plugin-migration-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-26-resource-importer-recursive-folder-import-design.md` | [Designs/Tools/2026-07-26-resource-importer-recursive-folder-import-design.md](Designs/Tools/2026-07-26-resource-importer-recursive-folder-import-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-26-unified-character-attributes-design.md` | [Designs/Character/2026-07-26-unified-character-attributes-design.md](Designs/Character/2026-07-26-unified-character-attributes-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-28-character-attributes-menu-design.md` | [Designs/UI/2026-07-28-character-attributes-menu-design.md](Designs/UI/2026-07-28-character-attributes-menu-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-28-dialogue-ui-design.md` | [Designs/Dialogue/2026-07-28-dialogue-ui-design.md](Designs/Dialogue/2026-07-28-dialogue-ui-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-28-inventory-umg-builder-design.md` | [Designs/UI/2026-07-28-inventory-umg-builder-design.md](Designs/UI/2026-07-28-inventory-umg-builder-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-07-30-quest-tracker-reference-reassembly-design.md` | [Designs/Dialogue/2026-07-30-quest-tracker-reference-reassembly-design.md](Designs/Dialogue/2026-07-30-quest-tracker-reference-reassembly-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-08-02-quest-journal-static-assembly-design.md` | [Designs/Dialogue/2026-08-02-quest-journal-static-assembly-design.md](Designs/Dialogue/2026-08-02-quest-journal-static-assembly-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-08-03-quest-journal-dynamic-ready-assembly-design.md` | [Designs/Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly-design.md](Designs/Dialogue/2026-08-03-quest-journal-dynamic-ready-assembly-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-08-03-wbp-native-parent-placeholders-design.md` | [Designs/UI/2026-08-03-wbp-native-parent-placeholders-design.md](Designs/UI/2026-08-03-wbp-native-parent-placeholders-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-08-31-advanced-combat-boss-demo-design.md` | [Designs/Combat/2026-08-31-advanced-combat-boss-demo-design.md](Designs/Combat/2026-08-31-advanced-combat-boss-demo-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-10-22-animation-notify-and-reaction-state-design.md` | [Designs/Combat/2026-10-22-animation-notify-and-reaction-state-design.md](Designs/Combat/2026-10-22-animation-notify-and-reaction-state-design.md) |
| `Source/EscapeGame/Docs/superpowers/specs/2026-10-23-attack-detection-decoupling-design.md` | [Designs/Combat/2026-10-23-attack-detection-decoupling-design.md](Designs/Combat/2026-10-23-attack-detection-decoupling-design.md) |
| `Source/EscapeGame/Docs/thinking/1.md` | [Notes/Dialogue/quest_tracker_slices.md](Notes/Dialogue/quest_tracker_slices.md) |
| `Source/EscapeGame/Docs/thinking/AdvancedCombatSystem--BOSS战设计Demo.md` | [Notes/Combat/advanced_combat_boss_demo_notes.md](Notes/Combat/advanced_combat_boss_demo_notes.md) |
| `Source/EscapeGame/Docs/thinking/AttributeMenu设计.md` | [Notes/UI/attribute_menu_notes.md](Notes/UI/attribute_menu_notes.md) |
| `Source/EscapeGame/Docs/thinking/CombatSystem代码理解/Ability/EscapeBossAttackAbility.md` | [Notes/Combat/CodeReading/Abilities/EscapeBossAttackAbility.md](Notes/Combat/CodeReading/Abilities/EscapeBossAttackAbility.md) |
| `Source/EscapeGame/Docs/thinking/CombatSystem代码理解/Encounter/CombatEncounterDirector.md` | [Notes/Combat/CodeReading/Encounter/CombatEncounterDirector.md](Notes/Combat/CodeReading/Encounter/CombatEncounterDirector.md) |
| `Source/EscapeGame/Docs/thinking/CombatSystem代码理解/GAS部分/EscapeAbilitySystemComponent.md` | [Notes/Combat/CodeReading/GAS/EscapeAbilitySystemComponent.md](Notes/Combat/CodeReading/GAS/EscapeAbilitySystemComponent.md) |
| `Source/EscapeGame/Docs/thinking/Journal设计.md` | [Notes/UI/quest_journal_notes.md](Notes/UI/quest_journal_notes.md) |

## 第二轮：Legacy / Repeat 内容整合（2026-11-13）

第一轮迁移表保持不变。本轮按用户要求，一位子代理负责一份，共整理 20 份重点文档，再由主代理合并历史、复核事实并维护导航。

- 旧属性迁移、早期战斗路线与输入草案、早期 Journal 及静态装配等改为历史入口，原路径继续可用。
- 架构记忆、Dialogue 总览更新为当前职责；原子计划保留任务 ID 与有效契约，日志保留独特事故、读数及报告路径。
- 旧方案和阶段状态统一汇入[项目技术迭代过程](History/project_technical_evolution.md)，当前战斗分工集中在[战斗运行时](Architecture/Combat/combat_runtime_overview.md)。

完整原文备份位于本机 `D:/vcpkg_temp/Temp/escape_docs_team_originals_20261113_5ehhnth5/Docs/`，不在仓库中复制第二套旧正文。备份只用于本次追溯，其他机器不会自动拥有它。本轮仅维护文档，没有修改源码或资产，没有调用 UE 编译、测试或运行验收。

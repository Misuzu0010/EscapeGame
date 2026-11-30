"""修整按钮换行和面板比例，仅更新既有控件属性。"""
import unreal

tracker = unreal.load_asset('/Game/UI/Quest/QuestTrack/WBP_QuestTracker')
label = unreal.EditorUtilityLibrary.find_source_widget_by_name(tracker, 'Text_TrackQuestLabel')
label.set_auto_wrap_text(False)
slot = label.get_editor_property('slot')
slot.set_horizontal_alignment(unreal.HorizontalAlignment.H_ALIGN_FILL)
slot.set_vertical_alignment(unreal.VerticalAlignment.V_ALIGN_CENTER)
title = unreal.EditorUtilityLibrary.find_source_widget_by_name(tracker, 'Text_QuestTitle')
slot = title.get_editor_property('slot')
slot.set_position(unreal.Vector2D(68, 92))
slot.set_size(unreal.Vector2D(360, 62))
for name, position, size in [
    ('ScrollBox_Objectives', (30, 480), (436, 204)),
    ('Image_Divider', (36, 700), (424, 24)),
    ('Button_TrackQuest', (30, 734), (436, 60)),
]:
    widget = unreal.EditorUtilityLibrary.find_source_widget_by_name(tracker, name)
    slot = widget.get_editor_property('slot')
    slot.set_position(unreal.Vector2D(*position))
    slot.set_size(unreal.Vector2D(*size))
unreal.EditorAssetLibrary.save_loaded_asset(tracker, only_if_is_dirty=False)

journal = unreal.load_asset('/Game/UI/Quest/QuestJournal/WBP_QuestJournal')
panel = unreal.EditorUtilityLibrary.find_source_widget_by_name(journal, 'Image_QuestListPanel')
panel.set_brush_from_texture(unreal.load_asset('/Game/UI/Quest/QuestTrack/panels/T_main_quest_card'))
preview = unreal.EditorUtilityLibrary.find_source_widget_by_name(journal, 'QuestTrackWidget')
slot = preview.get_editor_property('slot')
slot.set_position(unreal.Vector2D(1040, 112))
slot.set_size(unreal.Vector2D(448, 688))
unreal.EditorAssetLibrary.save_loaded_asset(journal, only_if_is_dirty=False)
print('已修正按钮换行、面板比例及右栏底部留白。')

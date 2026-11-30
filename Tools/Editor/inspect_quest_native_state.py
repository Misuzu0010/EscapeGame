"""只读列出编辑器暴露的界面接口，定位热重载依赖。"""
import unreal, json
result = {}
for name in ['WidgetBlueprint', 'WidgetBlueprintLibrary', 'EditorUtilityLibrary', 'WidgetLayoutLibrary', 'SlateBlueprintLibrary', 'GameHUDWidget', 'EditorAssetSubsystem']:
    cls = getattr(unreal, name, None)
    result[name] = [n for n in dir(cls) if any(k in n.lower() for k in ['widget', 'render', 'parent', 'reload', 'preview'])] if cls else []
bp = unreal.load_asset('/Game/UI/Inventory/WBP_HotBar')
cdo = unreal.get_default_object(bp.generated_class())
result['hotbar_type'] = str(type(cdo))
result['hotbar_native'] = isinstance(cdo, unreal.InventoryHotbarWidget)
result['loaded_hotbar_classes'] = [c.get_path_name() for c in unreal.ObjectIterator(unreal.Class) if 'HotbarWidget' in c.get_name() or 'HotbarWidget' in c.get_name().replace('HotBar', 'Hotbar')]
print(json.dumps(result, ensure_ascii=False))

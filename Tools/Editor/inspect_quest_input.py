"""读取实际角色类、任务输入和 HUD 热重载状态。"""
import unreal, json
result = {'characters': [], 'input': [], 'classes': []}
registry = unreal.AssetRegistryHelpers.get_asset_registry()
for data in registry.get_assets_by_class(unreal.TopLevelAssetPath('/Script/Engine', 'Blueprint'), True):
    path = str(data.package_name)
    if not path.startswith('/Game/'):
        continue
    if any(k in path.lower() for k in ['character', 'yuno', 'samurai', 'gamemode']):
        bp = unreal.load_asset(path)
        if not hasattr(bp, 'generated_class') or not bp.generated_class():
            continue
        cdo = unreal.get_default_object(bp.generated_class())
        record = {'asset': path, 'type': str(type(cdo))}
        for prop in ['QuestAction', 'DefaultPawnClass', 'HUDWidgetClass', 'GameHUDWidgetClass', 'HUDClass']:
            try:
                value = cdo.get_editor_property(prop)
                record[prop] = value.get_path_name() if value else None
            except Exception:
                pass
        if len(record) > 2:
            result['characters'].append(record)
for data in registry.get_assets_by_class(unreal.TopLevelAssetPath('/Script/EnhancedInput', 'InputMappingContext'), True):
    path = str(data.package_name)
    if path.startswith('/Game/'):
        obj = unreal.load_asset(path)
        result['input'].append({'asset': path, 'mappings': [{'action': str(m.get_editor_property('action')), 'key': str(m.get_editor_property('key'))} for m in obj.get_editor_property('mappings')]})
for name in ['GameHUDWidget', 'InventoryHotbarWidget', 'QuestTrackerWidget']:
    cls = unreal.load_class(None, '/Script/EscapeGame.'+name)
    cdo = unreal.get_default_object(cls)
    result['classes'].append({'class': str(cls), 'type': str(type(cdo))})
print(json.dumps(result, ensure_ascii=False))

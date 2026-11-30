"""用户编译新增剑鞘字段并重启 Editor 后执行；只配置现有太刀 DA。"""
import json
import unreal


def stable_value(value):
    if isinstance(value, unreal.Object):
        return value.get_path_name()
    if hasattr(value, 'export_text'):
        return value.export_text()
    return str(value)


def configure_katana_sheath():
    definition = unreal.load_asset('/Game/ThirdPerson/Weapon/DA_Weapon_Katana_Yuno')
    mesh = unreal.load_asset('/Game/ThirdPerson/PersonalCharacter/Yuno/SK_尤诺')
    sheath = unreal.load_asset('/Game/ThirdPerson/KatanaDemo/Mannequin/Character/Mesh/Katana_sheath')
    assert definition and mesh and sheath, '太刀 DA、角色网格或剑鞘网格不存在'
    # 先检查反射字段与插槽，旧模块尚未重启时不得写入其他字段。
    definition.get_editor_property('sheath_mesh')
    definition.get_editor_property('sheath_attach_socket_name')
    socket = mesh.find_socket('SheathSocket')
    assert socket and str(socket.bone_name).casefold() == 'katana_sheath_01', '剑鞘插槽未装配'
    preserved_fields = ['weapon_mesh', 'attach_socket_name', 'trace_start_socket_name',
                        'trace_end_socket_name', 'trace_radius', 'trace_max_sample_spacing',
                        'trace_soft_query_budget', 'damage_type_tag']
    before = {name: stable_value(definition.get_editor_property(name)) for name in preserved_fields}
    with unreal.ScopedEditorTransaction('配置尤诺太刀剑鞘'):
        definition.modify()
        definition.set_editor_property('sheath_mesh', sheath)
        definition.set_editor_property('sheath_attach_socket_name', 'SheathSocket')
        assert before == {name: stable_value(definition.get_editor_property(name)) for name in preserved_fields}
        assert unreal.EditorAssetLibrary.save_loaded_asset(definition, only_if_is_dirty=True)
    result = {'definition': definition.get_path_name(), 'sheath': definition.get_editor_property('sheath_mesh').get_path_name(),
              'socket': str(definition.get_editor_property('sheath_attach_socket_name')), 'combatSettingsPreserved': True}
    unreal.log(json.dumps(result, ensure_ascii=False))
    return result


if __name__ == '__main__':
    configure_katana_sheath()

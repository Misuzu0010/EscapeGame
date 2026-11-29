"""批量启用当前内容浏览器所选 Anim Sequence 的 Root Motion。

可从 UE 的 Tools -> Execute Python Script 直接运行，也可由 EUW 按钮调用。
只处理当前选中的 UAnimSequence，不递归扫描目录，不修改其他动画设置。
"""

import unreal


def enable_selected_anim_root_motion():
    """启用所选动画序列的 Root Motion，保存实际发生变化的资源。"""
    selected_assets = unreal.EditorUtilityLibrary.get_selected_assets()
    changed_count = 0
    already_enabled_count = 0
    skipped_count = 0
    failed_count = 0
    result_lines = []

    if not selected_assets:
        message = "没有选中资源。请在内容浏览器中选中一个或多个 Anim Sequence。"
        unreal.log_warning(message)
        return message

    for asset in selected_assets:
        if not isinstance(asset, unreal.AnimSequence):
            skipped_count += 1
            result_lines.append(f"跳过（不是 Anim Sequence）：{asset.get_path_name()}")
            continue

        try:
            if asset.get_editor_property("enable_root_motion"):
                already_enabled_count += 1
                result_lines.append(f"已启用，无需修改：{asset.get_path_name()}")
                continue

            asset.modify()
            asset.set_editor_property("enable_root_motion", True)
            if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=True):
                failed_count += 1
                result_lines.append(f"保存失败：{asset.get_path_name()}")
                continue

            changed_count += 1
            result_lines.append(f"已启用并保存：{asset.get_path_name()}")
        except Exception as error:
            failed_count += 1
            result_lines.append(f"处理失败：{asset.get_path_name()}；{error}")

    summary = (
        f"Root Motion 批处理完成：修改并保存 {changed_count}，"
        f"原已启用 {already_enabled_count}，跳过 {skipped_count}，失败 {failed_count}。"
    )
    unreal.log(summary)
    for line in result_lines:
        unreal.log(line)
    return summary + "\n" + "\n".join(result_lines)


if __name__ == "__main__":
    enable_selected_anim_root_motion()

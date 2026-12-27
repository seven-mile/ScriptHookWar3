# 用 Lua 画本地界面

[Session](session.md) · [API 参考](../api/lua-runtime.md) · [双包示例](../../examples/ui)

把 [selection](../../examples/ui/selection) 和 [squad](../../examples/ui/squad) 两个目录直接放进 `mods/`。单机进入普通地图，框选几名同类单位。两个窗口都叫 Field kit，左侧可以固定一名伤员并治疗，右侧可以只显示受伤成员，点击 Focus 切换选择。固定后改变选择，左侧仍显示原来的单位。读档后局部选择和界面状态重新开始。

## 每次更新都描述当前界面

```lua
return function()
    local showMana = false
    return {
        schema = 1,
        on_ui = function()
            ui.window("Vitals", function()
                local _, enabled = ui.checkbox("Show mana", showMana)
                showMana = enabled
                local u = selection.focus()
                if not u or u.kind ~= "unit" then
                    ui.text("Select a unit")
                    return
                end
                local v = showMana and u.mana or u.life
                ui.text(string.format("%.0f / %.0f", v.current, v.max))
                if not u.dead and ui.button("Restore") then
                    v.current = v.max
                end
            end)
        end,
    }
end
```

`on_ui` 在所有包的普通帧逻辑执行后运行，使用同一个 Session VM。控件按代码顺序执行。上例点击 Restore 时立刻写入当前值，已提交的文本在下一次界面更新才显示新值。希望同次显示结果，可以把文字移到按钮后。

`ui.checkbox` 返回两个布尔值。局部变量可以每次都接收新值。若写入游戏对象会触发额外更新，可用 `local changed, value = ui.checkbox(...)`，只在 changed 时执行写入。

可以传入第三个参数指定首次显示时的客户区像素位置和大小，例如 `ui.window("Vitals", draw, {x = 32, y = 80, width = 360, height = 190})`。四项须为有限数值，宽高须为正。后续帧保留玩家拖动和缩放的结果。省略时由 ImGui 决定，多个包的窗口可能重叠。

窗口折叠后跳过其内容。设备未就绪、窗口最小化或图形路径不受支持时，整个 `on_ui` 也可能跳过。计时和必须执行的工作应当留在 [Session 回调](session.md)。未捕获的 UI 错误会停用这个包本局的 `on_ui`，已生效的游戏写入不会撤销。

## 同名控件

每个包以自己的 ID 和标题标识窗口。不同包可以使用相同标题。同一窗口循环创建同名按钮时，为每行分配稳定的键。

```lua
for _, id in ipairs({"hfoo", "hpea"}) do
    ui.id(id, function()
        ui.text(id)
        if ui.button("Choose") then game.log(id) end
    end)
end
```

`ui.id` 可以嵌套。整数按十进制文本处理，`1` 和 `"1"` 指向同一个作用域。标题、按钮、复选框标签和 ID 使用 1 至 256 字节文本，不能包含 NUL 或保留分隔符 `###`。Dear ImGui 将 `##` 后的部分只用作身份。普通文本不解释这些标记。当前内置字体适合 ASCII 标签。

## 输入和平台边界

窗口区域内按下的左、中、右键由界面处理，拖出面板仍保持归属，直到松开或失去焦点。在游戏区开始拖动再经过面板，仍交给游戏。滚轮跟随手势或光标所在区域。游戏在面板下方绘制自己的光标。窗口处于前台时，面板上方和界面拖动过程中会额外绘制 ImGui 光标，不改变 Windows 光标的显示状态。当前不接管键盘。仅覆盖游戏窗口的标准鼠标消息。

适用 [客户端矩阵](clients.md) 中 D3D8 与 D3D9 路径。1.31 请选择 Direct3D9。OpenGL 和 D3D11 暂不支持。界面输入和选择属于本地玩家，示例里的游戏写入只适合单机，不能保证多人同步。

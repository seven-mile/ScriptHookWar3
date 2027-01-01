# 用 Lua 画本地界面

[Session](session.md) · [API 参考](../api/lua-runtime.md) · [双包示例](../../examples/ui)

把 [selection](../../examples/ui/selection) 和 [squad](../../examples/ui/squad) 两个目录直接放进 `mods/`。单机进入普通地图，框选几名同类单位。两个窗口都叫 Field kit，左侧可以固定一名伤员并治疗，右侧可以只显示受伤成员，点击 Focus 切换选择。固定后改变选择，左侧仍显示原来的单位。读档后局部选择和界面状态重新开始。

## 字号和界面缩放

默认跟随游戏窗口报告的 DPI。可以在插件旁新建 `ScriptHookWar3.ini`，下一局生效。两个配置项都是整数，下例的数字也是默认值。

```ini
[UI]
Scale=100
FontSize=16
```

`Scale` 是在窗口 DPI 基础上再缩放的百分比，接受 75 到 300。想把整个界面放大四分之一就设为 125。`FontSize` 单独调整字体的逻辑字号，接受 12 到 24。超出范围回到默认值。字号较大时面板可能需要拖宽。配置由同一客户端上的 UI 共享。

Lua 使用逻辑坐标，窗口、文字、裁剪和鼠标命中使用同一套换算。不要在 Lua 里再乘桌面缩放。比如 200% 桌面上的 280 单位宽窗口，在报告 192 DPI 的游戏里占 560 个客户区像素。在被 Windows 虚拟化为 96 DPI 的游戏里仍占 280 个客户区像素，由系统放大。

用 UTF-8 编写脚本和标签。插件按顺序尝试 Windows 字体目录中的微软雅黑、微软正黑体、宋体和 Segoe UI，均不可用时使用 ImGui 默认字体。缺少中文字形时请安装 Windows 中文补充字体。UI 不猜测旧地图的代码页。显示未知来源的字符串时可以先用 `utf8.len(text)` 检查，失败时显示 rawcode。

## 用 Studio 比较实例和公开类型

把 [Studio](../../examples/studio) 目录整体复制到 `mods/studio`，在单机 JASS 地图开新局。这个独立 Lua 包使用与其它 Mod 相同的公开接口。浏览列表把 rawcode 和名称并排显示，点击 rawcode 查看公开类型。科技列表使用第一级名称，详情随等级切换。其他 Mod 发布改动后点击 Refresh 重新读取列表。请先备份存档。

1. 选中一个步兵，在 Selection Inspector 横向拖动 HP max，再选另一个步兵。只有刚才的单位改变。Pin 可以把左侧面板固定到当前实例。移除对象后会解除固定。
2. 点击 Browse hfoo，右侧 Object Browser 切换到公开类型。用 Fields 翻页找到 `uhpm HP`，横向拖动数值。改动先留在面板内，Discard 放弃本次草稿，Apply to type 把本行多个字段放进一次物编事务。提交完成后再训练一个步兵，比较它与之前两个实例。公开定义不会自动迁移全部实例属性。
3. 点击 Back 返回列表。切换 units、items、abilities 或 upgrades，用左右按钮翻页或水平拖动 Page 快进。Refresh 重新读取 ID 列表，包含其他 Mod 新建的对象。技能和科技的 Level 0 表示基础行，1 起为等级行。

左侧面板只对有相应组件的存活单位提供生命、魔法、基础移速和武器参数编辑。地面物品可以查看授予列表、修改使用次数。左侧写入立即交给游戏，不能通过右侧的 Discard 撤销。右侧只编辑已有数值的 int、real、unreal 字段，等级数量只读。它直接操作公开物编数据，不会推断地图自定义规则、科技效果参数的业务约束或推荐数值范围。

有草稿时请先应用或放弃，再切换对象或等级。若其他 Mod 在此期间改了同一字段，Studio 会拒绝覆盖，请放弃草稿后重试。`applied` 表示整批发布完成，回读值以后续视图为准。`rejected` 或 `fault` 见[事务边界](objects.md#事务和生命周期)。选中状态和草稿不随存档恢复，已发布物编遵循框架的存读档规则。

在 Object Browser 的 Search 输入 rawcode 或名称的一部分。匹配忽略英文字母大小写，支持中文和字面标点。搜索按当前类别分批扫描，每次最多前进 64 条，显示 Searching 时结果还在增加。清空输入恢复全部列表。名称缓存只保存普通字符串，切换类别会清空搜索，Refresh 保留搜索词并重读数据。

## Studio 控制台

安装同一版本的 ASI 和完整的 Studio 包即可。若用过实验版，先移走旧的 `mods/console`。在单机地图按 **Shift + ~**（美式键盘 Esc 下方的键加 Shift）打开，按相同组合或 Esc 隐藏。游戏继续运行，控制台占用普通键鼠输入，其他面板暂时隐藏。Alt+Tab 等系统快捷键仍交给系统。

选中一名存活的步兵，逐行输入，每行按 Enter。第一行把当前选择保存在变量里，之后改变选择也可以继续操作这名步兵。

```lua
u = selection.focus()
u.type_id
u.life.current, u.life.max
u.life.current = u.life.max
data.units.hfoo.life.max
```

最后一行读的是公开类型。输入 `data.units.hf` 时会显示至多五个 rawcode 和名称，在行尾按 Tab 补全第一项。以 `data.` 开头的表达式自动包在一次 `ctx.objects.read` 中。要写公开类型，显式提交[物编事务](objects.md)，遵循相同的延迟发布规则。

```lua
ctx.objects.edit(function(d) d.units.hfoo.life.max = 800 end)
```

表会自动展开，遇到循环或过大的结构会截断。试试下面几行。普通 Lua 表可以用 `keys` 看键，原生句柄的成员请查 [API 参考](../api/lua-runtime.md)。

```lua
t = {unit = u.type_id, stats = {life = u.life.current}}
t
keys(t)
inspect(t, 1)
```

上下键回看最近 64 条命令，下移到底恢复输入草稿。隐藏保留草稿、变量和输出。读档或换图会重新开始，控制台历史不写入存档。输入和结果也会写进插件日志。

[控制台模块](../../examples/studio/lua/console.lua) 在 `on_ui` 收集命令，交给下一次 `on_frame` 求值。先尝试表达式，只有语法不成立时才尝试语句。运行中报错不会重试，也不会撤销已发生的游戏操作。命令有 Lua 指令预算，但原生调用仍能改变甚至中断游戏，只执行自己信任的内容。

## 文本框与独占窗口

搜索和命令行都用 `ui.input_text`。普通输入框只在编辑时接管键盘，地图上的鼠标操作仍然可用。每帧传入当前字符串，取回新字符串，和数值控件一样。下面的例子把搜索词留在当前 Session 中。

```lua
local query = ""
local function search()
    local changed, text = ui.input_text("Search", query)
    if changed then query = text end
end
```

第三个返回值是事件。Enter 返回 `"submit"`，选择 `history=true` 后上下键返回 `"previous"`、`"next"`，选择 `completion=true` 后在行尾按 Tab 返回 `"complete"`。Mod 决定下一帧传入什么字符串。外部替换活动文本会把光标移到末尾。用 `focus=true` 请求一次焦点，同一帧优先保留先遇到的活动输入框或焦点请求，用 `fill=true` 填满余宽。

如果需要独占游戏输入，在 `on_ui` 的窗口外调用 `ui.modal`。例如用 F3 打开独占搜索，Esc 隐藏。把下面的变量和函数与上面的 search 放在同一 Session 工厂中。

```lua
local open = false
local function on_ui()
    if ui.shortcut("F3") then open = not open end
    if open and ui.shortcut("Escape") then open = false end
    if open then
        local w, h = ui.display_size()
        ui.modal("Find", search, {x=w*0.25, y=h*0.3, width=w*0.5, height=120})
    end
end
```

- `ui.shortcut` 每帧声明并读取一次。支持 F1 到 F12、Grave、Escape，可加 Ctrl+ 和 Shift+ 前缀，字母 A 到 Z 需要 Ctrl+。同时使用两个修饰键时写 Ctrl+Shift+。正在编辑普通文本时，保留文本编辑组合键，功能键和 Grave 仍可触发。按住不重复触发。
- 消息按上一完整帧的声明路由。同一组合键由最先声明的包接收。独占期间只有所属包的快捷键参与。按下和松开配对，即使中途切换窗口也不会把另一半手势送给游戏。
- 空闲时第一个 Modal 请求从下一帧生效。持续调用同一包、同一标题的 `ui.modal` 即可保持独占。其他窗口暂停执行绘制闭包，其他包仍运行 `on_ui`。停止声明后在帧边界释放，等待的包需继续请求。Modal 不暂停模拟。
- 需要滚动区域时用 `ui.child("log", draw, 1)` 在末尾为输入框留一行。追加内容时在 draw 末尾调用 `ui.scroll_to_bottom()`。完整例子见 [Console](../../examples/studio/lua/console.lua)。

所有包都能在 `on_frame` 调用 `ctx.evaluate(source, env)`。只接受文本，显式提供变量环境。成功返回 `"ok"` 和最多 16 个结果，失败返回 `"syntax"` 或 `"error"` 和错误对象。环境中放入的函数保留原有权限。Lua 指令预算无法限制原生调用耗时。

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

可以传入第三个参数指定首次显示时的客户区逻辑位置和大小，例如 `ui.window("Vitals", draw, {x = 32, y = 80, width = 360, height = 190})`。四项须为有限数值，宽高须为正。后续帧保留玩家拖动和缩放的结果。省略时由 ImGui 决定，多个包的窗口可能重叠。

窗口折叠后跳过其内容。设备未就绪、窗口最小化或图形路径不受支持时，整个 `on_ui` 也可能跳过。计时和必须执行的工作应当留在 [Session 回调](session.md)。未捕获的 UI 错误会停用这个包本局的 `on_ui`，已生效的游戏写入不会撤销。

## 数值和布局

`ui.drag_int` 和 `ui.drag_float` 返回本帧是否改变及操作后的值。水平拖动的速度按每个逻辑单位的增量传入，必须为正有限数。可省略上下限，提供时要求上限大于下限。控件不会在静止时把原值改到范围内。取消输入不会回滚先前已经执行的实例写入。

```lua
local changed, range = ui.drag_float("Range", weapon.range, 1, 0, 100000)
if changed then weapon.range = range end
ui.same_line()
if ui.button("Reset") then weapon.range = original end
ui.separator()
```

用 `ui.same_line()` 把下一个控件放到上一项右侧，`ui.separator()` 在当前窗口画分隔线。公开物编发布可能阻塞游戏线程。像 Studio 一样用普通 Lua 值保存草稿，点击确认再写入，避免每帧重建类型。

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

`ui.id` 可以嵌套。整数按十进制文本处理，`1` 和 `"1"` 指向同一个作用域。标题、按钮、复选框标签和 ID 使用 1 至 256 字节文本，不能包含 NUL 或保留分隔符 `###`。Dear ImGui 将 `##` 后的部分只用作身份。普通文本不解释这些标记。

## 输入和平台边界

窗口区域内按下的左、中、右键由界面处理，拖出面板仍保持归属，直到松开或失去焦点。在游戏区开始拖动再经过面板，仍交给游戏。滚轮跟随手势或光标所在区域。游戏在面板下方绘制自己的光标。窗口处于前台时，面板上方和界面拖动过程中会额外绘制 ImGui 光标，不改变 Windows 光标的显示状态。普通面板不接管键盘。控制台打开期间另行处理游戏窗口的标准键鼠消息。

适用 [客户端矩阵](clients.md) 中 D3D8 与 D3D9 路径。1.31 请选择 Direct3D9。OpenGL 和 D3D11 暂不支持。界面输入和选择属于本地玩家，示例里的游戏写入只适合单机，不能保证多人同步。

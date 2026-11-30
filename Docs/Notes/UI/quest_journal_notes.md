## 跑通mvp的验收标准

点击j键->收到信息，调用刷新显示的函数，传入this指针，寻找当前角色身上的QuestID 一个Quest ID 对应一个DataDefinition

获取到之后 使用TArray Pair对 分别存储 标题与距离，右侧栏则接收DataDefinition中的信息，或许此处可以调用TrackWidget中的刷新函数

再显示当前任务状态

左栏根据已有的标题和距离 创建一个Quest子控件 标记当前的任务名称和距离交付点的距离

问题1 滚动栏的UI刷新是怎么实现的

问题2 采用的刷新策略是什么

先检查各个子控件是否绑定 未绑定 截断刷新 输出日志

刷新的方式？


需要的资产：

QuestRow

QuestTrack

QuestRow会在VerticalBox_QuestList中动态生成

QuestTrack则是根据选中的 QuestRow 对应的QuestID 生成对应的Track栏

Track栏应该怎么存储到Journal中呢？？

总体的步骤可以抽象为入口函数
**RefreshQuestJournal()**

**ApplyQuestDisplayData()**

之后调用Track的InitialTrack函数 申请一次刷新即可








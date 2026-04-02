# 对话一
【当前上下文】
程序使用 Piece Table 存储文本。目前每个 Piece 仅包含 BufferType, Start, Length 三个属性。

【核心任务】
请扩展 Piece Table 以支持基础富文本属性（粗体、斜体），并实现相应的渲染逻辑。

【技术规格】

数据结构重构： >    * 在 struct Piece 中增加一个位域（Bit-field）属性 Style（例如：uint8_t style），用位掩码表示 BOLD (0x01) 和 ITALIC (0x02)。

片段拆分逻辑（Piece Splitting）： >    * 实现样式应用函数 ApplyStyle(range, style_type)。

当对某个 Piece 的中间部分应用样式时，需将原 Piece 拆分为最多三个新 Piece（前缀、目标样式段、后缀），并保持逻辑序列连贯。

渲染层适配 (Win32 GDI)： >    * 修改渲染循环。在绘制每个 Piece 之前，根据其 style 属性动态切换逻辑字体（HFONT）。

实现简单的字体缓存池（Font Cache），避免在 OnPaint 中重复创建和销毁 CreateFont 句柄，确保渲染性能。

交互逻辑： >    * 拦截 Ctrl+B（粗体）和 Ctrl+I（斜体）快捷键。

获取当前选区（Selection Range），并对该范围内的所有 Pieces 执行样式变更与重组。

【输出要求】

提供更新后的 Piece 结构体定义。

提供 ApplyStyle 函数的核心实现逻辑（重点展示如何处理 Piece 的切分）。

提供渲染循环中切换 GDI 对象（SelectObject）的代码片段。


2
现在什么都显示不出来了，一片空白。

3
现在，在粗体或斜体文本中间输入中文或特殊字符，刚刚输入的字符会乱码。
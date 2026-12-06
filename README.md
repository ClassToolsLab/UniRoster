# UniRoster

UniRoster 用于维护一份统一的班级名单，并让投票、排座、抽签等工具共用同一份数据，避免在每个工具里重复录入。

## 主要功能

- **统一名单**：集中维护学生信息，作为其他工具的共同数据源。
- **表格编辑**：直接编辑姓名、分组等字段，支持批量录入。
- **分组管理**：为名单设置小组，便于分组活动与抽签。
- **跨工具共享**：其他插件通过统一的名单核心库读取，不必各自保存一份。
- **设置**：可打开框架全局设置（语言、缩放、字体与主题等）。

## 快速开始

1. 运行 `WidgetExplorer.exe`。
2. 在名单页录入或粘贴学生名单。
3. 需要分组时，在名单中设置小组。
4. 打开的投票、排座、抽签等工具会使用同一份名单数据。

## 许可证

本项目采用 LGPLv3 许可证，详情参见 [LICENSE](LICENSE) 与 [LICENSE.LESSER](LICENSE.LESSER) 文件。

第三方许可证：

- WECore: [Apache License 2.0](licenses/Apache-2.0.txt)
- WidgetExplorer: [Apache License 2.0](licenses/Apache-2.0.txt)
- Qt: [LGPLv3 许可证](licenses/LGPL-3.0.txt)、[GPLv3 许可证](licenses/GPL-3.0.txt)

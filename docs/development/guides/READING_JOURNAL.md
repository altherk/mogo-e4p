<!--
SPDX-FileCopyrightText: 2026 chopper1026
SPDX-License-Identifier: GPL-3.0-only
-->

# 阅读统计 / Reading Statistics

## 使用 / Use

「设置 → 个性化功能 → 组件库 → 显示连续阅读」单独控制首页题头打卡，默认开启。隐藏不占上下组件位、不移动头像或状态栏，也不停止统计；重新显示时读取当前记录。

**Show reading streak** in the Home widget library toggles only the header (on by default). Tracking continues; neither slot, the avatar nor the status bar moves. Showing it again displays the current records.

首页题头按「连续天数 → 七本书脊 → 连续阅读与今日状态」靠左排列，替代原来的「首页」文字。七本窄书脊紧贴，从左到右逐渐增高，对应最近七天，最右为今天。每天有效正文阅读累计满30分钟即达标：今日达标为黑色，往日达标为灰色，未达标为虚线。今天尚未达标时，连续天数保留截至昨天的连续段；昨天也未达标则为0。

The Home title is replaced by a left-aligned sequence of streak days, seven touching ascending book spines, and today's status. The spines represent the last seven days, with Today at the right. Thirty minutes of eligible body time completes a day: black for a completed Today, gray for completed earlier days, and dashed otherwise. An incomplete Today retains the run through yesterday; an incomplete yesterday yields zero.

在首页长按组件区域，或从设置的「组件库」选择「阅读统计」。它占用一个 684×472 区域，同类组件不能重复；移除原 6 幅像素插画，采用瑞士极简编辑风 4bpp 纯数据可视化，支持三种首页样式：
- **热力图**：近 16 周（7×16 网格，5 档墨韵灰阶，呼应 30 分钟打卡线）
- **柱状图**：近 14 天每日阅读时长（圆顶柱条、虚线均线、今日高亮）
- **趋势图**：近 30 天阅读趋势曲线（抗锯齿平滑曲线 + 4×4 拜耳抖动柔和灰阶面积填充）

首页组件右上角提供极简三图标分段胶囊一键切换样式，「组件库 → 阅读统计样式」同步可选，偏好保存于 NVS `read_pico/stats_style` 并随 v60 配置备份迁移。点击样式胶囊以外的组件主体进入全屏「阅读统计」详情页。

Choose **Reading statistics** by holding a Home region or opening the component library in Settings. It occupies one 684×472 region and cannot be duplicated. Legacy pixel art scenes are removed in favor of three 4bpp Swiss-editorial data styles: 16-week Heatmap, 14-day Bar Chart, and 30-day Trend Curve. Switch styles directly from the top-right three-icon pill or in Settings → Component Library (`read_pico/stats_style`, backed up from v60). Tap the widget body to open full-screen details.

全屏「阅读统计」详情页顶部提供三标签胶囊：**月历 | 图表 | 书籍**：
- **月历**（默认）：支持 `< 上月 / 下月 >` 自由回溯任意历史月份；展示月度 KPI、6 行强弱灰阶月历，以及底部的「当日 / 本月」切换列表（每本书展示时长、整数起止进度、章节数与翻页数）。点击任意书目进入「单书统计详情」。
- **图表**：大屏切换「热力图 / 柱状图 / 趋势图」、时间跨度（近 14 天 / 近 30 天 / 近 12 月，热力图为近 16 周 / 近 24 周）与主指标（阅读时长 / 翻页次数），底部附 2×2 核心 KPI 卡片。
- **书籍**：全历史已统计书单，支持按「最近 / 时长 / 翻页」排序，展示进度条、总时长、阅读天数、总翻页与总章数。点击进入二级页 **「单书统计详情」**：展示首读与最近日期、总进度条与累计进度区间、四列总览指标，以及可翻月的专属「阅读日历」（高亮标注在哪几天看过这本书，点选具体日期查看当日时长、进度变化、翻页与章数）；原书文件仍在时提供「打开阅读」直达入口，删书后仍保留完整历史统计。

The full-screen detail view offers three top tabs (**Calendar | Charts | Books**): multi-month calendar history with Day/Month book lists, full-screen multi-metric charts, and a sortable full-history book list drilling down into per-book detail pages (with a dedicated navigable reading calendar and direct Read Now button when the file exists; deleted books retain their historical stats).

## 统计口径 / Measurement

- 新记录按设备时区分日，切换时区不重新归类历史数据，有效年份 2024–2099，未校准时显示提示，不虚构历史日期。/ New dates use the device zone without rebucketing history (2024–2099); invalid time displays a notice without inventing history.
- 成功开书才建立书目记录，成功翻页才增加翻页计数；书籍按完整路径与文件大小关联，分类移书/改名时跨所有历史月份同步迁移身份与路径。/ Successful opens/turns record rows; books are keyed by path plus file size and relocated across all stored months during category moves or renames.
- **进度**：记录每本书每日首读起点与末次整数百分比（0–100%），展示为 `12%→25% (+13%)`（单日有阅读但不足 1% 显示 `<1%`，回翻不展示负增量）；单书总进度展示当前进度条与累计区间。/ Integer whole-book percentage (0–100%) records daily start/end spans (`12%→25% (+13%)`, `<1%` when under 1%, never negative on backward lookup).
- **章节数**：保留每日每书不同到访章节数口径作为辅助统计展示。/ Distinct visited chapters per book/day are retained as a supplementary metric.
- **时长**：沿用正文计时准入（仅已加载正文，排除工具栏/滑块/书架/锁屏/睡眠，5 分钟无活动停止，单次采样 >5 秒或时间倒退不补算）。午夜两侧分别计入对应日期的单书分片、日汇总和打卡，月界也一样。/ Active-body duration follows existing eligibility rules with a 5-minute idle cutoff. Midnight samples are split across both per-book rows, daily totals and streak days, including month boundaries.

## 持久化与边界 / Persistence And Limits

`reading_journal_model` 管理纯日期、多月记录、书目目录、全历史日汇总、七日打卡与 `MGS1`/`MGM1`/`KJR1`/`KJR2` 编解码；`reading_journal` 由 UI 任务独占，负责时钟与 TF 卡持久化；`ui_reading_journal` 与 `ui_reading_streak` 为纯绘制，不读卡、不分配动态内存、不保存。

数据统一存储在 TF 卡 `/sdcard/.readpico/reading-stats/`：
- `index.bin`（`MGS1`）：七日连续阅读打卡、全历史书目汇总表（最多 512 本）、全历史日汇总表（最多 4096 天）与已有月份目录，供首页图表、详情图表与书单零 I/O 瞬时渲染。
- `mYYYYMM.bin`（`MGM1`）：按月归档的逐日逐书明细（含起止进度与章节去重位图），跨月自动归档旧月永不抹除。
- **写入与恢复**：先同步独立的 `.new` 数据文件和校验清单 `commit.tmp`，确认卡上留有足够的正式文件安装空间，再同步空标记 `commit.bin`。启动或重试看到标记，用独立副本修复并校验月分片和索引；正式文件全部验证通过后才清理标记与副本。数据文件不靠 FAT 改名替换，清单尚未提交时不改正式文件。目标月应有的分片缺失或损坏时提示错误，不当成空月覆盖。复制备份时保留整个 `reading-stats/` 目录，不混用不同时间点的索引和分片。/ Sync independent `.new` copies and the checksummed `commit.tmp` manifest and check that the card has room for installation before syncing the empty `commit.bin` flag. Boot and retries repair and verify the month shards and index from those copies, then clear the flag and copies. The protocol does not use FAT rename to replace data files or touch live files before committing. Missing or damaged expected shards are not treated as empty. Back up the entire directory together, not files from different snapshots.
- **升级迁移**：首次挂卡且无 `index.bin` 时读取旧机内 `/flash/reading-journal-{0,1}.bin`（`KJR1`/`KJR2`）最新有效快照；索引和月明细一起提交，保留旧机内文件。/ When no TF index exists, import the latest valid internal snapshot in the same commit as its shard and leave the original files intact.
- **书籍身份**：设备内移书或改名同步迁移 ID；旧记录和「打开阅读」都按路径与大小验证，不用书名推断。电脑移书不会自动转移统计历史；如果在同一路径覆盖成等长文件，现有 ID 无法区分两个文件。想保留原书统计，换书时请使用不同路径。/ On-device moves preserve stats under the new ID. Path and file size are checked for legacy recovery and direct opening; titles are not used to guess. Host moves do not transfer history. Equal-length replacements at the same path are indistinguishable under the existing ID scheme; use a different path to keep the histories separate.
- **介质交接**：USB 导出前先保存，失败不交出 TF 卡；归还后从 TF 重新加载。突然拔卡可能丢失尚未提交的内存记录，不将旧缓存写到另一张卡。/ USB export requires a successful flush and reloads after remount. Physical removal may lose uncommitted RAM data; old cache is not carried onto another card.
- **配置备份**：`Pico-settings.backup` v60 保存并恢复 `read_pico/stats_style`（原值与反码），不打包 TF 历史。恢复旧版 v48–v59 的 `KJR2` 时仅补入缺少的「书籍 ID × 日期」记录，已有 TF 行优先，设备内移书后重试也不重复累加；介质或写入失败会返回错误。/ V60 backs up the widget style, not TF history. Legacy KJR2 restore adds missing book-ID/day rows without overwriting or double-counting existing rows, even after an on-device move; write and media failures propagate.


## 验证 / Verification

```sh
python3 tools/check_architecture.py
python3 tools/run_reader_baseline.py journal journal_reader journal_ui dashboard_home reading_origin architecture settings_backup routing toc_progress_jump usb_storage
python3 tools/reading_journal_ui_host_test.py --output build/reading-stats-preview
idf.py --preview build
```

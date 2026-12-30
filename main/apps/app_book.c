/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * 图书书架、阅读、目录与页内进度；文件解析和排版由book模块负责。
 * Book shelf, reader, TOC and progress; book modules own parsing and pagination.
 *
 * 用户2026-11-08修订：功能增多后底栏改为目录/书签/排版/设置/更多五项；排版采用整行，阅读设置按操作/页面/刷新分组，避免拥挤。
 * User revision 2026-11-08: growing controls use five tools (TOC/bookmark/typography/settings/more), full-width typography rows and input/page/refresh groups for space.
 * 用户同日反馈修订：「标题样式」移至排版主面板，紧接字体与字重，减少入口层级；返回按钮回到排版主面板。
 * Same-day feedback revision: move Heading style beside face and weight on the typography sheet, reducing navigation depth; return there from the picker.
 * 用户同日反馈修订：阅读设置面板取消底部完成/继续阅读长按钮，只保留左上返回；释放高度用于整行控件、预览和列表，返回统一使用带按压反馈的64像素命中区域。
 * Same-day feedback revision: reader sheets drop footer Done/Continue buttons, retain top-left Back and reclaim height for controls, previews and lists; Back shares 64 px paint/hit bounds with press feedback.
 * 用户2026-11-08修订：阅读设置新增关闭触摸，须先绑定触摸开关；正文与阅读弹层屏蔽屏幕，保留底部三键和实体键，离开阅读恢复。
 * User revision 2026-11-08: reader touch lock requires a touch-toggle binding; suppress screen input in the body and reader sheets, retain panel/physical keys, and restore touch outside reading.
 * 用户 2026-12-12 修订：为避免重复入口，精排设置仅放在「排版」；关闭触摸仍在「操作」。
 * User revision 2026-12-12: keep Book formatting only under Typography to avoid duplicate entries; touch lock stays under Input.
 * 用户同日修订：提示改用白底黑框大字卡片，分行说明恢复方法；触摸提示显示2秒，收起时整屏归一一次，解决停留过长与墨色不匀。
 * Same-day user revision: use a large white/black card with separate recovery instructions; show touch feedback for two seconds and normalize once on dismissal to fix long waits and uneven ink.
 * 用户 2026-11-06 修订：正文长按仅用于临时选字查词，留白不再打开目录，避免同一手势冲突；目录保留工具栏入口。
 * User revision 2026-11-06: body holds select dictionary text; blank holds no longer open the TOC, avoiding a gesture conflict; the toolbar retains the TOC.
 * 冻结修订：排版滑杆起手优先于侧滑返回，避免边缘重叠处无法拖动；其他侧边内滑仍退一层，纯正文保存后回首页。同一退层动作可绑按键，不改默认映射。
 * Frozen revision: typography rails capture starts before edge Back so their overlapping ends stay draggable. Other edge swipes still unwind one layer; bare text exits to Home. Back bindings and defaults are unchanged.
 * 冻结：Phase4b统一手势入口并接管三键为上页/工具条/下页；工具栏开关只对底部工具与悬浮章节带做 GL16 差分。屏幕翻页在抬起提交，不画按下态。
 * 冻结修订：正文首屏只用当前章或已就绪的选中目录标题；恢复书缺失的目录在开书时准备，避免首次切章等待。
 * Frozen revision: first paint uses the current chapter or a ready selected TOC title. Prepare missing TOCs for recovered books on open to avoid a wait on the first chapter jump.
 * 冻结修订（2026-12-05）：应用户要求在标准固件提供夜间模式，不增设系统显示开关。阅读按键仅在纯正文切换，保留竖屏开启限制；不加入全局或九宫格。
 * Frozen revision (2026-12-05): provide Night mode in standard firmware at the user’s request, with no system display setting. Reader keys toggle it only in the bare reader; preserve portrait-only activation and exclude global shortcuts and the tap grid.
 * 冻结修订（2026-12-05）：夜间纯正文按键跳章沿用普通夜间翻页波形，避免走日间差分留下残影；工具栏跳章不变。
 * Frozen revision (2026-12-05): bare-reader chapter keys use the ordinary night turn waveform to avoid ghosting from the daylight differential; toolbar jumps are unchanged.
 * 冻结修订（2026-12-02）：仅在上键的动作选择器增加「锁屏」，使实体上键可进入锁屏并在待机时唤醒；其余三键与九宫格不增加该项。
 * Frozen revision (2026-12-02): add Lock only to the physical Up key so it can lock and wake from standby; leave the other keys and tap grid unchanged.
 * 冻结修订（2026-11-28）：为让四键平等可配置，按机身顺序选中、左、右或上键，再独立设置单击、双击、长按；保留旧绑定与音量开关。正文可直接换章；为缩短长列表，动作面板用半屏双列，不增加翻页步骤。
 * Frozen revision (2026-11-28): select Middle, Left, Right or Up, then assign tap, double tap and hold independently; retain existing bindings and volume switches. Body keys may jump chapters directly; a half-height paired picker avoids a long list or extra paging.
 * 用户2026-11-27修订：横屏阅读提示改为带「今后不再提示」选项与「确认」按钮的确认卡；按键控制增加「音量键反向」开关（五行首屏同显）；阅读工具栏上方增加悬浮式「上一章 / 下一章」快捷跳转栏，工具栏开关差分带向上扩展以覆盖悬浮栏。
 * User revision 2026-11-27: landscape reading prompt now includes a "don't show again" checkbox and Confirm button; key settings add a volume-key reverse switch with all five rows visible on one sheet; a floating previous/next chapter jump bar sits above the reader toolbar and shares its toggle diff band.
 * 冻结修订（2026-12-15 用户确认）：悬浮跳章栏中间区在可章内跳转时显示章名、章内页码/切片百分比与底部细进度线（单页章保持原单行章名）；点按中间区后悬浮栏原地向上微扩至 152px 变身为章内进度条（上行 72px 放大按钮与字号，保留下方工具栏、横屏不转竖屏），支持拖动局刷预览、松手/点轨/±1微调即刻翻正文并保留进度条、提供「回第N页 / 回原位」与「返回」切回跳章栏，边缘返回先收起进度条再收工具栏；目录页进度跳转滑杆同步采用 on_tick 合并快刷预览与松手精刷落定。
 * Frozen revision (2026-12-15 user-approved): when intra-chapter seeking is available, the floating chapter bar center shows the title, page/sliced percent and a thin bottom progress line (single-page chapters stay single-line); tapping the center expands the bar in place to 152 px as a chapter scrubber (72 px top row with larger controls/text, keeping the bottom toolbar and current orientation), with local-only drag preview, immediate body turn on release/track-tap/±1 step while staying open, origin restore and Back to chapter bar; edge Back collapses the scrubber first. TOC progress-jump slider adopts the same on_tick coalesced fast capsule preview with settled release repaint.
 * 用户2026-11-27续定：目录页选中项改为纯白底、加粗黑框与右侧实心黑圆点（同步去除页码胶囊和跳转预览卡灰底以减轻正文残影）；底栏升级为全书百分比进度跳转（0%–100%直接跳至对应正文页，兼容同章快速定位与跨章加载回滚），分页栏中间页码胶囊保留目录跳页入口。
 * User follow-up 2026-11-27: TOC active rows use pure white with a thicker black border and right-side solid black dot (also removing gray fills from the page pill and jump preview card to reduce body ghosting); the TOC footer opens whole-book percentage jump directly to the body page with fast same-chapter seek and cross-chapter rollback, while the center page pill retains TOC-page jump.
 * 用户修订：图文混排原样采用 PR9 的 book_layout；调用侧只适配图片缓存与上下文生命周期。
 * 晃动默认关；横向左晃上一页、右晃下一页，触摸与回弹不触发；离页恢复加速度配置并休眠。render只绘图。
 * 预渲染与同步推屏重叠、按行可停；推屏返回前交还字体与章节资源。
 * 普通翻页优先刷新正文，再更新页脚和有变化的顶部；手动与周期清残影共用整屏 GC16。
 * Ordinary turns present the body before the footer and changed status; manual and periodic cleanup share whole-screen GC16.
 * 用户 2026-10-30 修订：时间与电量随翻页更新，静置不单刷顶部；为缩短顶底栏刷新，顶部恢复默认 GL16，普通页脚恢复短 DU，换章与插图页脚保留默认 GL16 清理，正文仍优先。
 * User revision 2026-10-30: update time/power with page turns, without idle top-band output;
 * shorten chrome output with default GL16 status and short-DU ordinary footers, retain default GL16
 * cleanup for chapter/illustration footers, and keep body-first presentation.
 * 用户2026-11-23实屏反馈同灰保持会削弱漫画墨色：普通漫画翻页在正文恢复完整 GC16，栏位只驱动变化像素，同帧完成。
 * Panel feedback on 2026-11-23 found held grays weakened comic ink. Ordinary turns restore full GC16 in the body and drive only changed chrome pixels in the same scan.
 * 用户2026-11-10修订：正文点按保留左右/上下模式，新增九宫格自定义动作；半透明正文编辑器草稿在保存成功后启用，取消不改变配置，底部提示移除。
 * User revision 2026-11-10: retain horizontal/vertical taps and add nine independently assigned body regions; the translucent editor activates only successfully saved drafts and removes the footer hint.
 * 用户2026-11-23实屏反馈：九宫格隐藏页眉后，首行轻点延伸到屏顶，即使状态栏仍显示；下拉仍归快捷栏。隐藏页脚后，末行延伸到屏底。
 * Device feedback, 2026-11-23: with the header hidden, top-row taps reach the screen edge even over a visible status bar; a pull still opens quick settings. Hiding the footer extends the last row to the bottom.
 * 冻结修订（2026-12-16）：为适配不同字号与纸面反差，阅读线日间深浅分五档，虚线和点线各自保存大小与密度。
 * 保留旧版默认外观；夜间仍跟随正文纯白，不覆盖日间深浅。仅改变绘制，不重新分页。
 * Frozen revision (2026-12-16): accommodate font sizes and paper contrast with five daytime tones and independent
 * dash/dot dimensions and densities. Preserve legacy defaults, white night ink and pagination; never overwrite day tone at night.
 * 用户同日修订：阅读线新增实线和跟随正文开关，缩短到实际文字范围；默认保留铺满正文区域。
 * Same-day user revision: add solid guides and a text-follow switch for actual text spans; retain full-body spans by default.
 * 用户 2026-10-17 修订：移除按键控制的两套推荐设置，新增中键双击动作，默认不操作；绑定后单击等待 340ms 双击窗口。
 * User revision 2026-10-17: drop the two key presets and add a configurable middle double press, defaulting to no action; once bound, a single click waits through the 340 ms window.
 * 用户 2026-10-21 修订：按键控制示意图按本板实体顺序摆成中、左、右（中键最左），中键双击下新增音量键翻页开关。
 * User revision 2026-10-21: the key sheet follows the board's physical key order (middle, left, right), and a volume-key page-turn switch sits under the middle double press.
 * 用户 2026-10-22 修订：中键双击行与中键长按同高；音量键翻页上方新增上键单击，列表超出视口一行时按行滚动。
 * User revision 2026-10-22: the double-press row matches the hold row, a new up-key single press sits above the
 * volume-key switch, and the list scrolls a whole row at a time because it outgrows the viewport by one row.
 * 用户 2026-10-22 修订：按键控制的动作列表新增「前光开关」，可绑给任一单键、长按、双击或上键。
 * User revision 2026-10-22: the key-control action list gains a frontlight toggle that can be bound
 * to any short key, the middle hold, the middle double press or the up key.
 * 冻结修订（2026-12-13）：为减轻大幅插图发淡与进出页残影，翻页时新旧大图区域同帧完整 GC16，
 * 区外只驱动变化像素，不追加清白；小图、漫画、手动及周期清理保留各自策略。
 * Frozen revision (2026-12-13): counter faded art and ghosts on both sides of a turn with full GC16 in old/new
 * large artwork and differences elsewhere in one scan. No pre-clear; retain small-art, comic and cleanup paths.
 * 用户 2026-10-27 修订：阅读背景加水波纹时插图页残留上一页字影；插图页改用独立波形表（深色对
 * 保留前导擦白、相等对保持），背景派生表只留给纯文字页。
 * User revision 2026-10-27: with a reading background the ripple left the previous page's glyphs on
 * illustration pages; those frames now take their own waveform (dark pairs keep the leading erase,
 * equal pairs hold), and the background derivative serves text pages only.
 * 四键均支持单击、双击与长按；中键长按默认返回主页，阅读页不画右下角菜单图标。
 * 用户授权基础管理：长按书架先看完整详情，清进度与删文件分别确认；失败保留待重试记录，不自动回收其他书进度。
 * 用户2026-11-23修订：为与电脑目录一致，分类使用 TF books 一级文件夹，归类实际移动原书；新建后立即选书，归类勾选跨搜索/筛选保留，避免反复重选。
 * 单本管理仍为书架弹窗；原文件批量管理保留其筛选、搜索及重扫清除勾选的语义。
 * 失败进度仅按变更路径失效；删除后的清理重试保留到本次开机结束，不随切页释放。
 * 卡失效时先保存进度并关闭阅读资源，再由主循环回退字体；禁止自动续读失效挂载。
 * 周期与跨章翻页进度保存等正文出屏、输入空闲后再合并写入；换章翻页立即标满待保存并在停翻后落盘，离开、锁屏、失卡及跨章加载失败退回目录仍同步提交待保存的位置。
 * 冻结修订（2026-12-12）：为避免写卡阻塞切章，手动上/下一章在内存暂存起点，成功以落点替换并在出屏空闲后合并保存，失败仍同步提交起点。
 * Frozen revision (2026-12-12): keep storage off the jump path. Replace the staged origin with the landing for an idle post-frame save; still flush the origin on failure.
 * 已确认且未变的书位不重复写；跨页退出由离页回调保存，避免返回时重复写盘。
 * Periodic and cross-chapter turn progress waits for body presentation and quiet input: a chapter turn immediately arms the idle checkpoint so the new chapter renders first, while exit, lock, media loss and failed-load TOC fallback still commit pending positions synchronously.
 * Do not rewrite an unchanged, confirmed checkpoint. The exit callback owns cross-page saves to avoid duplicate writes on return.
 * 用户2026-11-22修订：在封面和列表样式之外增加便签本，白底每页十本，不加载封面，作者列统一左对齐；不改变收录与移出规则。
 * 冻结修订：连续逐行局刷会削弱静止书名的墨色。便签本首屏仍不等冷书，逐本核对后只合并刷新当前页的作者列。
 * Frozen revision: repeated row scans fade resting titles. Keep first paint independent of cold books; resolve one at a time and reveal only the current author column in one update.
 * 冻结修订（2026-11-30）：书多时优先显示完整书目和导航；便签本和列表的缺失作者仅在当前页空闲时分批补齐，书目搜索、分类和排序不受分页限制。
 * Frozen revision (2026-11-30): prioritize the complete catalog and navigation for large libraries; resolve missing notepad and list authors only on the idle visible page, without limiting search, categories or ordering to that page.
 * 底栏保留首页/书架/文件/设置，设置直接进入设置页；用户2026-11-05确认多选时以宽松批量操作栏替换导航，取消后恢复，解决误触与拥挤。
 * 用户修订：长按图书可用本机拼音输入编辑书名；阅读时长与翻页真实记录，供票根锁屏使用。
 * 用户最新修订：书名编辑可点选插入位置并用左右键微调，支持在文字中间插入和删除。
 * 用户授权新输入法：书名和搜索共用九宫格/全键盘、中英文及离线词语候选，不改正文排版。
 * 用户修订：首页、书架、文件、设置四栏导航；切换界面采用 GL16。
 * 2026-12-10 阅读引擎重构：目录章名仅供界面显示，正文保留原题头和旧字节；装饰仅使用语义标题，避免吞掉引言或链接。
 * 用户修订：阅读进度条无外伸刻度并使用圆角；继续阅读区显示最近书籍封面。
 * 用户修订：书架整页读取成品缓存后一次显示；首次生成有界分批处理，但整页封面一起显现，不逐本推屏。
 * User revision: read the page's finished caches before its first frame; cold generation is bounded, but cover artwork is revealed together.
 * 用户修订：字号和间距重排只保存最终进度，字号使用现有闲置灰阶整理。
 * 用户修订：阅读设置滑杆可拖动并在松手后重排；字体选择可纵向翻页；统计入口显示真实明细与近30天数据。
 * 用户修复：间距滑杆点按和拖动共用完整档位，字间距每次1px，段距按显示档位递进。
 * User fix: spacing taps and drags share the full ladders; tracking steps by 1px and paragraph spacing follows the displayed stops.
 * 用户修订：前后均为纯文字的普通翻页采用柔和 GL16 差分，仅白底灰边提前少量回浅，不改字形或灰度目标；插图、混排、周期全刷及水波纹保留原规则。
 * User revision: soften ordinary pure-text GL16 turns by advancing a few white-to-gray settling pulses; preserve glyph targets, images, mixed pages, cleanup and ripple.
 * 用户 2026-10-16 修订：周期清残影改走整屏 GC16，原从白重绘的黑闪次数过多。
 * User revision 2026-10-16: periodic cleanup now uses whole-screen GC16; the from-white redraw flashed too many times.
 * 用户修订：目录由独立模块整页绘制与命中；目录标题清理换行并限制为单行，翻页不再沿用书架的局部刷新。
 * 冻结修订（2026-12-15）：为让开书反馈一致，TXT 与其他格式共用书架封面上移动效，便签本仍只画笔迹。
 * TXT 首帧先推屏，预绘交还后同一轮同步保存，失败仍重试。
 * Frozen revision (2026-12-15): for consistent press feedback, TXT shares the shelf cover lift with other formats.
 * Notepad keeps ink only. Save TXT synchronously after first output and prefetch join, retaining retries.
 * 冻结修订（2026-12-17）：为避免复开时重复写进度阻塞正文，EPUB 沿用 TXT 的首帧后同步保存与完整书位核对。
 * Frozen revision (2026-12-17): EPUB shares TXT's synchronous post-frame checkpoint and exact reopen check
 * so duplicate progress writes no longer block the first page.
 * 用户修订：书架封面抽出与取消仅驱动变化像素，保持灰阶，不在点按时强制清屏。
 * 用户修订：列表封面上弹8px，松手先回位再开书；只重画两位置的并集，复用缓存，不触碰文字/边框/分隔线。快刷用跟随DU，其他模式保留灰阶差分。
 * User revision: list covers bounce up 8px and settle before opening; repaint only the position union using cached artwork, preserving text, frames and separators. Fast uses FOLLOW DU; other modes retain gray differentials.
 * 用户确认：列表封面缩至120×156，保留原中心点与右侧文字位置，等比填充并居中裁切。
 * User approval: list covers use 120×156 boxes, retaining their center and right-side text positions with aspect fill and centered cropping.
 * 用户修订：快刷亚克力采用规则一像素棋盘格，与已缓存封面合并输出，不注册灰区或等待框架先显示；未缓存封面继续有界延后解码。普通及水波纹保留灰阶，切页/锁屏取消旧目标。
 * 用户修订：书架读取最多当前整页缓存；未缓存封面限时准备，整组显现后才确认待刷标记，文件间检查导航，不新增整页缓存。
 * 用户修订：阅读背景先列pictures图片、忽略隐藏文件，点开预览上下切换，返回目录；背景按整屏坐标固定，不随文字边距或信息栏显隐缩放。
 * User revision: fast acrylic uses a regular one-pixel checkerboard in the same output as cached covers, without gray registration or a furniture-first wait; uncached covers retain bounded lazy decoding. Ordinary/water retain grays; page/lock changes cancel stale targets.
 * 用户要求采用PR17的快速水波纹，并最新指定8条带、每拍11090us；每次显式设置，结束恢复先前节拍，避免影响主页动画。全刷、插图及失败恢复保留原优先级。
 * User requests PR17 fast ripple with the latest 8 bands at 11090us; explicitly select pacing per turn and restore it afterward so main animations remain independent. Retain cleanup, image and recovery priority.
 * 用户增加管理/导入按压态：复用现有抬起确认流程，按下灰底加深并下沉2px，只推按钮区域。
 * User adds management/import feedback: retain release-confirmed actions, darken and depress controls 2px on press, presenting only their region.
 * 用户修订：快刷封面保留轻量减黑并按最新要求略增黑点密度，在PSRAM缓存最多九张1位缩略图（约40KiB）；进度未改变时不重复丢弃封面。缓存只画封面，收藏与界面文字实时绘制，开书或卡失效时释放。
 * Frozen: Phase4b uses the shared gesture entry and owns previous/tools/next keys; a tools toggle runs a GL16 differential over the bottom tools and floating chapter band. Screen turns commit on release without pressed decoration.
 * User revision: adopt PR9's book_layout unchanged; callers only adapt bitmap caching and context lifetimes.
 * Authorized keyboard revision: titles and search share T9/QWERTY, bilingual offline phrase candidates; body layout stays intact.
 * 用户修订：输入不重画题头、封面或正文，只刷新输入变化区域，退出后释放查字缓存。
 * 状态栏、页眉、页脚独立显隐，不恢复全屏模式。按用户修订，「页脚进度条」只控制当前样式：
 * 页脚开启时控制栏顶 6px 进度条，关闭时控制屏底 3px 细线；关闭进度条回收对应预留带。
 * Status, header and footer visibility remain independent, without a full-screen mode. Per user
 * revision, the footer progress switch controls only the current style: the 6px bar at the top of
 * a visible footer or the 3px bottom line when hidden. Turning it off reclaims that strip.
 * 用户修订：为扩大正文区域，取消可见页眉下的基础留白，书签无处落笔时借用页眉右侧空位；无页眉时上方及所有底部仍留 9px，用户边距另加。
 * User revision: remove the gap below a visible header to expand the body. Use the header’s right edge for bookmarks when both gutters are too small. Keep 9px above without a header and below in all cases, plus user margins.
 * 翻页收起工具栏与滑块，不改变显隐；重排以已选目标页的文字位置为锚，不跳过未读文字。
 * Turns dismiss tools/sliders without changing visibility; reflow anchors the selected destination so unread text is not skipped.
 * 用户修订：字重用横向减/加胶囊，每次微调1/16像素覆盖率；保持字形比例/字宽，不加载额外整份字库。
 * User revision: a horizontal minus/plus pill adjusts coverage by 1/16 pixel per tap, preserving advances/proportions without another font.
 * 排版原书内字体开关改为精排设置入口，返回时保留入口上下文。/ Replace the typography font toggle with Book formatting and return to its opener.
 * 用户 2026-10-25 修订：阅读背景入口迁至设置页「个性化功能」，本文件不再保留选择面板；背景的解码与绘制路径不变。
 * User revision of 2026-10-25: the reading-background entry moves to Settings personalization, so this file keeps no picker panel; decoding and painting paths stay unchanged.
 * 用户 2026-10-25 续定：背景下恢复下一页预渲染与水波纹；水波纹门改用「稳定文字帧」（含背景），
 * 文字软化波形仍只认纯文字帧，插图页与失败恢复维持原优先级。
 * User follow-up of 2026-10-25: backgrounds re-enable next-page prefetch and the water
 * ripple; the ripple gate now uses a stable text frame (backgrounds included) while the
 * softened text waveform stays pure-text, with image pages and failure recovery unchanged.
 * 用户增加阅读抗锯齿开关，默认开；书架整页封面合并显示；正文底部上滑固定呼出工具栏，不受翻页/按键设置影响。
 * User adds default-on reading AA and grouped shelf artwork; upward swipes from the body bottom always open tools independently of tap/key modes.
 * 用户修订：底部上滑固定呼出工具栏，不随按键及翻页模式变化；取消短按或长按必须保留工具栏的限制。
 * User revision: bottom-edge swipes always open tools independently of key/tap modes; short and hold actions no longer require a toolbar mapping.
 * User revision: input refreshes changed regions without repainting headers, covers or body; release lookup caches on exit.
 * Shake is off by default: left/right impulses turn back/forward, suppressing touch and rebound; exit restores the sensor and sleeps it. Render only paints.
 * Prefetch overlaps synchronous output and stops between rows; no font/chapter resources survive presentation.
 * Ordinary turns refresh only body and footer; manual and periodic ghost cleanup share one whole-screen GC16 output.
 * User revision: single body taps use halves or upper 1/3/lower 2/3 independently of key mappings; center double taps have no action.
 * Short key actions are configurable with two presets; middle holds are configurable and default to home. The reader has no bottom-right menu icon.
 * User-authorized management shows full details before separate clear/delete confirmations; retain failed saves for retry without pruning other books.
 * User revision 2026-11-23: match computer-visible TF books folders by moving the actual book; create then pick books, retaining classification selections across search/filters to avoid repeated selection.
 * Single-book actions remain a shelf dialog; existing file-batch filters, applied searches and rescans still clear selections.
 * Invalidate failed progress only for changed paths; retain deletion cleanup retries across page exits for this boot.
 * Lost media saves progress and closes reader resources before global font fallback; never auto-resume an invalid mount.
 * User revision 2026-11-22: add a cover-free ten-book notepad with a shared left author anchor beside existing layouts; retain inclusion and removal rules.
 * 用户续定：便签纸面保持白底，只加深卷边、纸边和行间虚线。
 * User follow-up: keep the paper face white and deepen only the curl, paper edges and dashed row rules.
 * 用户续定：便签普通开书短按抬起时用短 DU 在书名中间描横向椭圆，画完即开书；不画整行按压态，不改变分页。
 * User follow-up: a confirmed notepad tap draws a horizontal oval over the title center with short DU before opening, with no row press decoration or pagination change.
 * The fourth tab opens Settings directly; user approval2026-11-05 replaces navigation with roomy batch actions while selecting and restores it on cancel to prevent cramped targets.
 * User revision: book details lead to an on-device Pinyin title editor; measured reading time and turns feed the ticket lock face.
 * Latest user revision: the title editor can place and move an insertion caret for edits in the middle of text.
 * 用户统一修订：书名与搜索采用共用常亮光标；点文字或箭头定位，按系统字体测量。
 * User-wide revision: title/search share a steady caret, text/arrow positioning and system-font measurement.
 * User revision: home, shelf, files and settings have four-tab navigation; view changes use GL16.
 * Reader engine refactor 2026-12-10: TOC titles serve chrome only. Keep body headings and legacy bytes; decorate semantic headings only, without consuming front matter or links.
 * User revision: the reader bar is rounded without protruding ticks; continue reading displays the latest cover.
 * User revision: the shelf retains its title layout, reads a complete cached page before painting, and reveals cold artwork only after the page is prepared.
 * 用户修订：字号和间距只在重排成功后保存最终进度。/ User revision: size and spacing reflow save final progress only on success.
 * 冻结：排版滑杆只局部预览最新档位，正常松手才重排；区别短拖和真实取消，避免反弹和积压闪动。
 * Frozen: typography rails preview only the latest value locally and reflow on normal release; distinguish short drags from cancellations to prevent snapback and queued flashes.
 * User revision: font selection pages vertically; statistics entries show real details and recent-30-day data.
 * User revision: pure-text turns use softened gray-edge differential GL16; images, mixed pages and water turns retain their policies, while periodic cleanup uses whole-screen GC16.
 * User revision: a standalone module owns full-page TOC rendering and hit testing; normalized single-line titles cannot leak into another row.
 * User revision: cover lift and cancellation drive changed pixels in grayscale, without forced cleanup during a tap.
 * 用户修订：快刷仅常驻黑白缩略图；灰阶解码缓冲转好即释放，灰阶模式按需重建，收藏白边单独记录。
 * User revision: fast mode retains only packed monochrome thumbnails, frees gray decoding buffers immediately after conversion, rebuilds gray on demand, and stores favorite-edge contrast separately.
 * User revision: fast covers retain a light white lift with slightly denser blacks per the latest request and cache at most nine 1-bit thumbnails in PSRAM (about 40 KiB); unchanged progress no longer discards covers. Cache artwork only, draw favorites and UI text live, and release on book opening or media loss.
 * 用户 2026-12-18 修订：阅读工具和设置文案用选定的系统字体，解决内建字库缺字；只在面板期间借用流式字库，不替换正文、章名和字重示例字体。
 * User revision 2026-12-18: reader controls borrow the selected system face to cover missing UI glyphs. Keep body, chapter and weight samples on the reader face.
 * 用户最新修订：阅读书名与章节标题复用当前阅读字体，以原32/48px直接光栅化；首页另用其活动系统字体，不同时加载两份字库。
 * Latest user revision: book/chapter titles reuse the current reader face at the original 32/48px; Home uses its active system face, never retaining both fonts.
 * 用户2026-11-23修订：题头下拉切换真实目录，旧逻辑分类仅经预览确认后迁移；各类别/布局记住页码，普通浏览主体不变，多选单独留出筛选与操作带。
 * User revision 2026-11-23: title choices are real folders; legacy assignments require a confirmed migration; retain per-category/layout pages and browsing geometry, reserving separate selection/filter bands while selecting.
 * 用户2026-11-06修订：普通书架移除题头下重复数量，搜索、选择、管理、导入同排等距；分类标题与按钮命中互不重叠，保留底部分页数量。
 * User revision2026-11-06: remove the duplicate header count, evenly space search/select/manage/import in one row, isolate title hits and retain the pager count.
 * 用户2026-12-15修订：删除与文件管理重复的「导入」入口及视图，书架顶栏保留搜索、选择、管理三键右对齐（无框）并扩宽分类标题；「管理书架」改为极简无框7行清单（纯白底细分隔线、左竖条+实心勾选框减轻残影、展示格式/大小/来源分类/进度）、统一四向分页、底部无框四项操作栏（归类/清进度/移出/删除）与底部弹出确认面板；排序扩展为按最近阅读、按最近添加（文件修改时间）、按名称三档，切排序与翻页保留勾选，切来源/搜索/重扫清空勾选。
 * User revision 2026-12-15: remove the redundant Import entry/view, right-align borderless Search/Select/Manage in the shelf header to widen the category title; redesign Manage Shelf as a frameless 7-row editorial list (white ground with hairlines, left bar + solid check to avoid gray ghosting, showing format/size/source/category/progress), unified 4-way pager, borderless 4-action dock (Classify/Clear/Hide/Delete) and bottom confirmation sheet; add Recently Added sort alongside Recent Read and Name, preserving selection across paging and sort switches while clearing it on source filter, search or rescan.
 * 用户2026-12-15续定：点击书架或管理页搜索图标原地弹出底部4×7首字母快捷抽屉（长按搜索或点抽屉内「全键盘」进完整搜索页），按首字起连续首字母前缀即时筛选上方原样书架并动态灰显无匹配字母；收起抽屉后书架分页下显示当前筛选胶囊并支持一键清除，「按名称」排序同步升级为拼音字母序。
 * User follow-up 2026-12-15: tapping Search on Shelf or Manage Shelf opens an in-place bottom 4x7 quick-initials drawer (long-press Search or tap QWERTY for full search), filtering the live shelf in place by consecutive initials prefix while dimming unmatched next letters; when collapsed, show a bottom filter pill with one-tap clear and upgrade Name sort to pinyin alphabetical order.
 * 用户2026-11-08修订：普通书架移除题头下添加图书、新增归类提示和底部归类结果栏，避免挤占书架；取消分类会话撤回，添加图书仍从管理分类进入。
 * User revision2026-11-08: remove the add-books shortcut, new-book classification prompt and result band from ordinary shelves to preserve their geometry; remove session undo and retain add-books in category management.
 * 用户修订：页眉去掉返回钮与收藏图标，书名左置；右侧改画状态栏同款时间与电池；三键新增「返回」动作（按来路回退），收藏开关移到书架详情页。
 * User revision: drop the header back/favorite controls and left-align the title; the right side draws the status-bar clock and battery; key actions gain "back" (undoing the entry path) and the favorite toggle moves to the shelf details panel.
 * 用户修订：工具栏展开时点按正文只收起工具栏，不再顺带翻页；滑动、按键与电源键仍翻页。
 * User revision: a body tap with the tools bar open only dismisses it; swipes, keys and the power key still turn pages.
 * 用户 2026-10-31 修订：页眉页脚各分左中右三槽，内容在阅读设置内自选；默认页眉变为
 * 书名/时间/电量图标，页脚保持章节名/空/页码·进度。页眉合成文本和栏内书签指纹随翻页对比，
 * 内容变化才推顶部差分带，静置仍不单刷。
 * User revision of 2026-10-31: each bar splits into left/center/right slots picked in the reading
 * sheet; the default header becomes title/clock/battery icon while the footer keeps
 * chapter/blank/page·progress. The header fingerprint (including any bookmark in the header) is compared per turn and the top
 * diff band only presents when it changed; idle stays silent.
 * 用户 2026-11-02 修订：页眉页脚高度独立调节，默认几何不变；正文、信息栏绘制与刷新边界同步重排；隐藏栏不预留高度。
 * User revision 2026-11-02: independent bar heights retain default geometry; body, chrome and refresh bounds reflow together, reserving no height for hidden bars.
 * 用户 2026-12-18 修订：为正文腾出空间，下限降至页眉 40、页脚 41 px。紧凑页脚缩小进度条与文字间距并借用部分底部留白，局刷覆盖整行；旧档不变。
 * User revision 2026-12-18: lower minima to 40/41 px for more body space. Compact footers narrow the progress-to-text gap and refresh into the bottom inset; existing levels are unchanged.
 * 用户 2026-11-14 修订：页眉页脚独立显示/隐藏，隐藏整栏后回收正文空间并保持阅读位置；显隐与高度同行，设置主面板一屏显示。
 * User revision 2026-11-14: independently hide each bar and reclaim its body space around the reading anchor; inline visibility and height controls keep the settings on one sheet.
 * 用户 2026-12-18 修订：原十行列表过密，改为全屏点选预览；六格与内容选项同屏，点选即存，返回直接回到页面组。
 * User revision 2026-12-18: replace ten crowded rows with a full-screen preview, inline choices and immediate saves; Back returns to Page.
 * 用户 2026-11-07 修订：栏内进度条从12px减为6px；进度条开关默认开启。实屏反馈后改为隐藏时回收进度带并按当前文字位置重排，保留页脚文字位置和用户边距。
 * User revision 2026-11-07: halve the in-footer bar to 6px and default the progress switch to on. After screen feedback, hiding reclaims the progress band and reflows around the current text position, preserving footer text placement and user margins.
 * 用户 2026-10-21 修订：工具栏开关恢复为带内 GL16 差分；此前改 GC16 只因实心进度条擦除后留轮廓，
 * 差分脏区膨胀已补推边缘邻行/邻列，不再需要整块全像素驱动。
 * User revision 2026-10-21: the tools toggle returns to a band GL16 differential. GC16 was only
 * needed while erasing the solid progress bar left an outline; dirty-mask dilation now re-drives
 * the neighbouring rows/columns, so the full-pixel pass is no longer required.
 * 冻结修订（2026-12-16）：为容纳指腹轻微滑移，仅阅读正文可放宽短点按至 40 px；长按、滑动和其他界面保持原阈值。
 * Frozen revision (2026-12-16): allow 40 px of finger drift for short reader body taps only. Keep long-press, swipe and other UI thresholds unchanged.
 */
#include "../ui/ui_locale.h"
#include "../app/app_screenshot.h"
#include "../book/reader_selection.h"
#include "../book/reader_sweep.h"
#include "../book/book_highlight_store.h"
#include "../ui/ui_reader_dictionary.h"
#include "../ui/ui_reader_highlight.h"
#include "../diagnostics/reader_perf.h"
#include "../diagnostics/reader_memory.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "touch_diag.h"
#include "app_content_open.h"
#include "boot_state.h"
#include "app_registry.h"
#include "ble_page_turner.h"
#include "book_layout.h"
#include "reader_chrome.h"
#include "book_cover.h"
#include "book_shelf_covers.h"
#include "book_lock_collage.h"
#include "book_epub.h"
#include "book_policy.h"
#include "book_file_path.h"
#include "memory_peak.h"
#include "book_progress.h"
#include "book_bookmark_format.h"
#include "book_bookmark_compat.h"
#include "book_bookmark_store.h"
#include "book_category_ops.h"
#include "book_category_ui.h"
#include "book_selection_ui.h"
#include "usb_storage.h"
#include "book_font_size.h"
#include "book_title.h"
#include "book_ticket.h"
#include "reading_journal.h"
#include "book_excerpt.h"
#include "book_toc.h"
#include "app_font_context.h"
#include "ttf_font_preview.h"
#include "book_source.h"
#include "../reader_engine/re_doc.h"
#include "../reader_engine/re_chapter.h"
#include "../reader_engine/re_html.h"
#include "reader_controller.h"
#include "reader_controller_input.h"
#include "reader_footnote_ui.h"
#include "reader_view.h"
#include "reader_selection_ui.h"
#include "reader_annotations.h"
#include "reader_controls_ui.h"
#include "reader_controls_settings.h"
#include "reader_style_settings.h"
#include "reader_typography_ui.h"
#include "reader_font_picker.h"
#include "book_hyphen_en.h"
#include "reader_session.h"
#include "reader_art.h"
#include "reader_turn.h"
#include "reader_reflow.h"
#include "reader_font_reflow.h"
#include "reader_orientation.h"
#include "reader_motion.h"
#include "reader_open.h"
#include "book/book_layout_profile.h"
#include "reader_progress_queue.h"
#include "reader_session_layout.h"
#include "reader_chapter.h"
#include "reader_prefetch.h"
#include "system_log.h"
#include "reader_present.h"
#include "book_store.h"
#include "book_shelf_category_state.h"
#include "book_shelf_categories.h"
#include "book_shelf_scan.h"
#include "book_shelf_manage.h"
#include "book_shelf_model.h"
#include "display.h"
#include "display_refresh.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#endif
#ifndef EXT_RAM_BSS_ATTR
#define EXT_RAM_BSS_ATTR
#endif
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "frontlight.h"
#include "device_power.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "board_init.h"
#include "board_hardware.h"
#include "board_sd.h"
#include "network_local_wifi.h"
#include "weather_service.h"
#include "book_search.h"
#include "settings.h"
#include "reader_presets.h"
#include "reader_presets_panel.h"
#include "reader_preset_apply.h"
#include "reader_bookmarks_panel.h"
#include "book/book_reader_input.h"
#include "ttf_font.h"
#include "ui_kit.h"
#include "ui_shelf_initials.h"
#include "ui_shelf_notepad.h"
#include "ui_reader_settings.h"
#include "ui_reader_presets.h"
#include "ui_reader_notice.h"
#include "ui_text_input.h"
#include "ui_keyboard.h"
#include "ui_image_dither.h"
#include "ui_reader_background.h"
#include "ui_reader_bg_settings.h"
#include "ui_gesture.h"
#include "ui_menu.h"
#include "ui_nav.h"
#include "ui_header_bg.h"
#include "ui_click_feedback.h"

// 五项底栏共用图标尺寸；坐标随阅读方向计算。
// Five tools share an icon size and follow the reader orientation.
// 二级面板返回键里的箭头边长；圆底半径 24，原来的箭头是 20 像素高。
// Chevron box inside a secondary panel's back control; the old arrow was 20 px tall.
#define READER_SHEET_BACK_PX 52

#define BOOK_ROWS 13
#define BOOK_GRID_ROWS 9
#define BOOK_BULK_ROWS 7
#define BOOK_PX_MIN BOOK_READER_PX_MIN
#define BOOK_PX_MAX BOOK_READER_PX_MAX
#define BOOK_PX_STEP 1
#define BOOK_MARGIN_MIN 0
#define BOOK_MARGIN_MAX 96
#define BOOK_MARGIN_V_MAX 138
#define BOOK_MARGIN_STEP 6
#define BOOK_MARGIN_CHOICES ((BOOK_MARGIN_MAX - BOOK_MARGIN_MIN) / BOOK_MARGIN_STEP + 1)
#define BOOK_MARGIN_V_CHOICES ((BOOK_MARGIN_V_MAX - BOOK_MARGIN_MIN) / BOOK_MARGIN_STEP + 1)
// 四向边距的顺序：状态、滑杆索引和持久化都按这个次序。/ Four margins share one order for state, rails and persistence.
enum { MARGIN_LEFT, MARGIN_RIGHT, MARGIN_TOP, MARGIN_BOTTOM, MARGIN_COUNT };

typedef enum { SHELF, READING, TOC, MANAGE, BULK, SEARCH, EDIT, CATEGORIES, HIGHLIGHT_NOTE, PRESET_RENAME, DICT_EDIT, OPENING } book_view_t;
typedef enum {
    READER_PANEL_NONE,
    READER_PANEL_TOOLS,
    READER_PANEL_FONT_SETTINGS,
    READER_PANEL_TYPOGRAPHY_PRESETS,
    READER_PANEL_LAYOUT_SETTINGS,
    READER_PANEL_WEIGHT_SETTINGS,
    READER_PANEL_RULE_SETTINGS,
    READER_PANEL_FONT_PICKER,
    READER_PANEL_STATS,
    READER_PANEL_STATS_RECENT,
    READER_PANEL_REFRESH_SETTINGS,
    READER_PANEL_BOOK_DISPLAY,
    READER_PANEL_TURN_SETTINGS,
    READER_PANEL_AUTO_TURN_SETTINGS,
    READER_PANEL_TAP_GRID,
    READER_PANEL_KEY_SETTINGS,
    READER_PANEL_KEY_PICKER,
    READER_PANEL_CHROME_SETTINGS,
    READER_PANEL_TITLE_STYLE,
    READER_PANEL_NOTE,
    READER_PANEL_MORE,
    READER_PANEL_BACKGROUND,
} reader_panel_t;
typedef book_shelf_entry_t shelf_entry_t;

static const char* TAG = "book";
static book_view_t s_view;
static int s_presented_view = -1;
static bool s_reader_image_refresh_pending;
static bool s_reader_turn_pending;
#if MOGO_READER_NIGHT_27
static bool s_night_enabled;
static bool s_night_turn_pending;
static bool s_night_manual_clean_pending;
static int s_night_prep_dir = 1;
#endif
// 只记录成功推屏的纯正文基准，避免跨章或退出插图时误用文字波形。
// Track only successfully presented text-only bodies, protecting chapter and image transitions.
static bool s_reader_text_frame;
// 稳定文字帧再放行阅读背景：水波纹的原厂表按灰阶对迁移，背景不需要排除；
// 文字软化波形仍只认纯文字的 s_reader_text_frame。
// A stable text frame additionally admits reading backgrounds: the ripple's vendor table
// migrates per gray pair, so backgrounds need no exclusion; the softened text waveform
// still requires the pure-text s_reader_text_frame.
static bool s_reader_stable_frame;
static bool s_excerpt_forward;
// 工具栏开关只改底部一条带；这一帧只对带内做 GL16 差分，脏区膨胀负责擦掉进度条边缘。
// A tools toggle changes only the bottom band; that frame runs a GL16 differential inside
// the band, with dirty-mask dilation erasing the progress bar edges.
static bool s_reader_tools_toggle;
// 上一次推上屏的面板状态；从有面板变回无面板就是一次收起，要走整屏归一。
// Panel state of the last presented frame; going from a panel back to none is a close and
// takes the whole-screen normalize pass.
static int s_presented_panel;
// 字典独立于设置面板，保留成功显示状态，直到收起后的整页归一成功。
// The dictionary is separate from settings; retain its displayed state until closing normalization succeeds.
static bool s_dictionary_presented;
// 提示真正显示后才登记；收起归一成功后清除，刷新失败时保留重试。
// Track a successfully shown notice until dismissal normalization succeeds; retain it after output errors.
static bool s_reader_notice_presented;
static char s_requested_open[BOOK_STORE_PATH_MAX];
static bool s_requested_open_home;
static bool s_requested_resume;
static int64_t s_resume_next_ms, s_resume_deadline_ms;

static void cancel_auto_resume(void) {
    if (!s_requested_resume) return;
    s_requested_open[0] = 0;
    s_requested_open_home = s_requested_resume = false;
}
static bool s_reader_return_home;
static bool s_requested_manage;
static shelf_entry_t* s_shelf;
static book_shelf_covers_t s_shelf_covers;
_Static_assert(BOOK_ROWS == BOOK_SHELF_COVER_SLOTS, "shelf cover slots");
static size_t s_shelf_capacity;
static int s_count, s_visible_count, s_filter;
static book_shelf_sort_t s_sort_mode;
// 目录记录有界增长；同一开机周期按完整路径保存两种布局的页码。
// Bounded folder records retain pages by full path for the two layouts during this boot.
#define SHELF_CATEGORY_ROWS BOOK_SHELF_CATEGORY_MENU_ROWS
// 菜单顶部固定两行默认分类：已读、未读（含未读完）。/ Two fixed built-in rows at the top of the category menu.
#define SHELF_READ_ROWS 2
static uint8_t s_shelf_read_state;
static book_shelf_categories_t s_shelf_categories;
static book_shelf_categories_t s_scan_categories;
static book_collection_t s_collection;
static book_collection_t s_legacy_collection;
static book_folder_plan_t s_folder_preview;
static bool s_folder_ready, s_restore_folder;
static const char *s_folder_old, *s_folder_next;
static uint32_t s_collection_backup_revision;
static char s_collection_library[40];

static book_shelf_covers_t s_category_covers;
static uint32_t s_category_cover_key;
static bool s_shelf_selecting;
static char s_cache_library[40];
static bool shelf_collection_load(bool retry);
static bool shelf_collection_sync(bool complete);
static book_shelf_query_t shelf_query(void);
static void category_start_books(app_ctx_t *ctx, uint32_t target, bool review);
static void category_close(app_ctx_t *ctx);
static void category_cover_draw(uint8_t *fb, int row, int index, EpdRect rect);
static void shelf_label(uint8_t *fb, EpdRect rect, int px, const char *text, bool center);
static bool shelf_filter_active(void);
static void draw_shelf_filter_pill(uint8_t *fb);
static void shelf_category_init(void);
static void shelf_category_remember(app_ctx_t *ctx);
static void shelf_category_restore(app_ctx_t *ctx);
static void shelf_category_selection_save(void);
static void shelf_categories_recount(void);
static void draw_category_menu(uint8_t *fb);
static const char *shelf_category_name(int index);
static const char *shelf_read_name(uint8_t state);
static const char *shelf_current_name(void);
static int shelf_category_add(const char *path);
static app_redraw_t shelf_category_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev);
// 前置声明：滑条跨度、词典改词视图与词典重查封装在文件后部定义。
// Forward declarations for helpers defined later in this file.
static int reader_slider_span(EpdRect rect);
static void draw_dict_edit(uint8_t *fb);
static void dictionary_query_replace(const char *next);
static void category_begin(app_ctx_t *ctx, bool picker, bool bulk);
static void category_draw(uint8_t *fb);
static app_redraw_t category_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev);
static app_redraw_t category_tick(app_ctx_t *ctx);
static app_redraw_t category_back(app_ctx_t *ctx);
static void category_reset(void);
static bool category_storage_ready(void);
static esp_err_t category_extra_state(const char *old_path, const char *new_path, uint32_t size);
static book_category_ui_t s_category_ui;
static book_view_t s_category_parent;
static bool s_category_bulk;
static shelf_entry_t s_managed;
static bool s_delete_confirm, s_file_removed;
static char s_shelf_warning[128], s_manage_message[128];
static char s_query[65], s_search_draft[65], s_batch_message[128];
static char s_initials[17];
static bool s_initials_open;
static uint32_t s_initials_avail;
static int s_initials_pressed = UI_SHELF_INITIALS_NONE;
static ui_text_edit_t s_search_input;
static book_view_t s_search_parent;
// 批量操作需要二次确认的三类：删文件、清进度、从书架移除。前两类动数据，后一类只动书架。
// Three batch actions need confirmation: delete files, clear progress, remove from the shelf.
// The first two touch stored data; the last one only touches shelf membership.
typedef enum {
    BATCH_DELETE,
    BATCH_CLEAR,
    BATCH_UNSHELF,
} batch_kind_t;
static bool s_batch_confirm;
static batch_kind_t s_batch_kind;
typedef book_shelf_retry_t delete_retry_t;
static delete_retry_t* s_delete_retries;
static char s_editor_title[121], s_editor_notice[96];
static ui_text_edit_t s_editor_input;
static char s_dict_edit_query[129];
static ui_text_edit_t s_dict_edit_input;
static uint8_t* s_editor_cover;
static reader_checkpoint_t s_checkpoint;
static unsigned s_store_revision;
static uint32_t s_progress_revision=UINT32_MAX;
static bool s_shelf_cache_valid, s_cache_sd_present, s_cache_sd_mounted;
static char s_bookmark_migrated_card[48];
static uint8_t s_cache_shelf_style;
static bool s_scan_pending, s_clear_confirm;
static reader_panel_t s_reader_panel;
// 微调长按只更新预览，松手后统一重排和保存；离开控件即取消。
// Held indent adjustments update the preview only; release reflows/saves once and leaving the control cancels.
static struct {
    bool active, cancelled, repeated;
    int control, value;
    int64_t next_ms, last_ms;
} s_indent_hold;
static bool s_indent_feedback_pending;
static void reader_indent_hold_cancel(void);
static reader_orientation_t s_orientation;
// 记住本次开机内最近一次手动锁定；自动转向不覆盖它。/ Remember the last explicit lock until restart; automatic turns do not replace it.
static display_orientation_t s_reader_locked_orientation = DISPLAY_ORIENTATION_PORTRAIT;
static int64_t s_orientation_retry_ms;
static bool reader_orientation_apply(display_orientation_t orientation);
static bool reader_orientation_sync(void);
static bool reader_orientation_portrait(void);
static bool s_shelf_key_mode,s_shelf_key_paint_pending;
static int s_shelf_key_pressed,s_shelf_key_delta;
static int64_t s_shelf_key_until;
static int64_t s_reader_clock_minute = -1;
static int s_reader_power = -1;
// 已推屏页眉内容的指纹；内容不变时不随翻页重复推顶部带。
// Fingerprint of the presented header content; unchanged content never re-presents the top band on turns.
static uint32_t s_reader_chrome_fp;
static bool s_reader_chrome_fp_valid;
static char s_message[128], s_storage[128];
static char s_open_error[128];

typedef enum { BOOK_OPEN_FAILED, BOOK_OPEN_READY, BOOK_OPEN_PENDING } book_open_status_t;
typedef struct {
    memory_peak_token_t peak;
    reader_open_scan_t scan;
    int leaf;
    bool return_home;
} reader_open_pending_t;
static reader_open_pending_t s_open_pending;

static char s_chapter_heading_title[128],s_chapter_heading_label[32];
static reader_font_layout_t s_font_layout;
static reader_session_t s_reader_session;
// 迁移期间保留页面的借用视图；已接收章节只由会话释放，交接后统一重绑定。
// Keep borrowed page views during migration; only the session frees adopted chapters and handoffs rebind together.
static char* s_text;
static reader_selection_t s_dictionary_selection;
// 划线模式：按键控制绑定「划线模式」后进入，滑动划线（可跨页），抬手弹「保存/取消」，选择后自动退出。
// Sweep highlight: armed by the bound Highlight action, sweep to select (cross-page), Save/Cancel on release.
static reader_sweep_t s_sweep;
static reader_selection_t s_sweep_selection; ///< 划线预览选区（独立于查词选区）/ Sweep preview selection, separate from dictionary
static bool s_sweep_confirm;      ///< 确认划线弹窗 / Confirm-highlight dialog
static uint32_t s_sweep_sel_start, s_sweep_sel_end; ///< 扩到句/段后的待确认区间 / Resolved pending range
static int64_t s_sweep_turn_ms;   ///< 边缘自动翻页节流 / Edge auto-turn throttle
static int64_t s_sweep_preview_ms; ///< 拖动预览节流 / Drag preview throttle
static int s_sweep_x0, s_sweep_y0; ///< 本次划线起点 / Stroke press origin
static bool s_sweep_moved;        ///< 本次划线已超过点击容差 / Stroke moved past tap slop
static ui_reader_dictionary_t s_dictionary_view;
// 只把界面持有的查词结果放在 PSRAM，不改变后台查询的交还顺序。
// Place only the UI-owned dictionary result in PSRAM; keep worker handoff unchanged.
static EXT_RAM_BSS_ATTR book_dictionary_result_t s_dictionary_result;
static int64_t s_dictionary_notice_until;
static bool s_dictionary_feedback_pending;
static ui_reader_highlight_menu_t s_highlight_menu;
static uint32_t s_highlight_active_id;
static bool s_highlight_rehighlight_mode;
static void dictionary_cancel(void);
static app_redraw_t dictionary_dismiss(void);
static app_redraw_t dictionary_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev, bool *handled);
static app_redraw_t dictionary_tick(app_ctx_t *ctx);
static void dictionary_query_replace(const char *next);
static void set_reader_view_ex(book_view_t view, bool keep_dictionary);
static bool reader_text_body(void);
static bool normalize_hold_gray(app_ctx_t* ctx);
static bool s_landscape_notice_open;
static bool s_landscape_notice_mute;
bool app_book_reader_body_visible(void) {
    return s_view == READING && s_text && s_reader_panel == READER_PANEL_NONE && !s_clear_confirm &&
        !s_dictionary_selection.active && !s_landscape_notice_open && !s_sweep_confirm && !s_sweep.active;
}
#ifdef ESP_PLATFORM
static reader_footnote_ui_t s_rich_note;
static bool reader_structural_land(app_ctx_t *ctx,reader_jump_mode_t mode,const re_xpointer_t *target);
#endif
// 上一次排版用的书内字体开关：字体页改过之后，回阅读页要重排当前章才看得出来。
// The embedded-face setting the current layout was built with: after the font page changes
// it, the reader must re-typeset the chapter before the change is visible.
static bool s_book_fonts_applied;
// 字体开关改了之后要重排当前章，但那次重排不能在触摸回调里做：栈太深。
// The font switch needs the current chapter re-typeset, but not from the touch callback: the
// stack there is too deep.
static bool s_fonts_reload_pending;
static char** s_images;
static size_t s_image_count;
static size_t s_text_len;
static size_t s_selected_toc = SIZE_MAX, s_toc_current = SIZE_MAX;
static book_toc_tab_t s_toc_tab = BOOK_TOC_TAB_CHAPTERS;
static bool s_toc_jump_open, s_toc_jump_drag, s_toc_partial_pending;
static bool s_toc_jump_preview_pending, s_toc_jump_preview_painted;
static uint8_t s_toc_jump_preview_mode;
static int s_toc_jump_percent, s_toc_jump_shown;
static int64_t s_toc_jump_next_preview_ms;
static book_toc_jump_mode_t s_toc_jump_mode;
static char s_toc_jump_label[64], s_toc_jump_title[160];
static size_t s_jump_offset = SIZE_MAX, s_jump_page;
static reader_controller_t s_reader_controller;
static int s_px, s_margin[MARGIN_COUNT], s_line_spacing, s_turns;
static int64_t s_poll_ms, s_last_turn_ms;
static int64_t s_stats_last_ms, s_stats_activity_ms;
// 晃动翻页状态：判定门槛、触摸静默时间与传感器供电标志，采样和生命周期钩子共同维护。
// Shake-turn state: the gate, touch-quiet timestamp and sensor-power flag, maintained by
// sampling and the lifecycle hooks together.
static uint32_t s_stats_pending_ms, s_stats_pending_turns;
static uint32_t s_session_read_ms, s_session_turns;
static int s_reader_slider = -1;
static bool s_reader_slider_dragged, s_reader_slider_feedback_pending;
static int s_reader_slider_origin_x, s_reader_slider_shown;
static int64_t s_reader_slider_next_preview_ms;
static bool s_chapter_scrubber_open, s_chapter_scrubber_presented;
static bool s_chapter_scrubber_dragging, s_chapter_scrubber_preview_painted, s_chapter_scrubber_feedback_pending;
static bool s_chapter_scrubber_feedback_settle;
static bool s_chapter_scrubber_sliced;
static unsigned s_chapter_scrubber_preview, s_chapter_scrubber_shown, s_chapter_scrubber_origin;
static size_t s_chapter_scrubber_origin_chapter, s_chapter_scrubber_origin_page;
static int64_t s_chapter_scrubber_next_preview_ms;
static int s_reader_preview_px, s_reader_preview_margin[MARGIN_COUNT], s_reader_preview_line, s_reader_preview_para;
static int s_reader_preview_tracking;
static uint32_t s_recent_days[30];
static bool s_recent_days_valid;
static const char s_landscape_turn_notice[] = "横屏阅读\n仅支持普通翻页";
static char s_reader_notice[128];
static int64_t s_reader_notice_until;
static EpdRect s_area;
static enum EpdDrawMode s_mode = MODE_GL16;
static bool s_input_settle;
static bool s_reader_cleanup;
// 开书首帧：上一页的深灰边线和文字靠差分擦不干净，首帧改走整屏 GC16。
// Opening frame: a differential cannot fully erase the previous page's dark frame lines and
// text, so the first frame takes a whole-screen GC16 instead.
static bool s_reader_entry_full;
static bool s_reader_footer_pending;
// 换章这一次页脚改用 37 相 GL16 差分，其余翻页仍是 8 相 DU。
// A chapter-change turn presents the footer with the 37-phase GL16 differential; other turns keep the 8-phase DU.
static bool s_reader_footer_strong;
static bool s_reader_turn_backward;
static int s_turn_cached = -1;
static const char *s_turn_op;
static unsigned s_turn_paint_ms;
static bool s_water_turn_pending;
static e0470_turn_dir_t s_water_turn_dir;
static int s_pressed_control = -1;
static bool s_shelf_feedback_pending;
static unsigned s_shelf_author_rows; // 仅本次同步推屏借用行号。/ Row mask for the immediate synchronous present only.
static int64_t s_shelf_author_retry_ms;
static bool s_cover_batch_present_pending;
static bool s_shelf_page_pending;
// 正文与预览使用同一份信息栏几何。/ Body layout and the preview share the same chrome geometry.
static reader_style_chrome_geometry_t s_reader_chrome = {
    .heights = {APP_READER_HEADER_HEIGHT_DEFAULT, APP_READER_FOOTER_HEIGHT_DEFAULT},
    .visible = {true, true}, .progress = true,
};
#define s_chrome_height (s_reader_chrome.heights)
#define s_chrome_visible (s_reader_chrome.visible)
#define s_reader_progress_bar (s_reader_chrome.progress)
static int64_t s_du_ms;
static unsigned s_du_count;
static EpdRect s_du_area;

static ui_reader_settings_group_t s_reader_settings_group;
typedef struct {
    bool active;
    int64_t next_ms;
    int64_t last_tick_ms;
} reader_auto_turn_t;
static reader_auto_turn_t s_auto_turn;
static bool reader_auto_turn_active(void) { return s_auto_turn.active; }
static void reader_auto_turn_reset(void) { s_auto_turn.next_ms = 0; s_auto_turn.last_tick_ms = 0; }
static void reader_auto_turn_stop(void) { s_auto_turn = (reader_auto_turn_t){0}; }
// 暂停或被系统覆盖层打断后重新起算整段间隔，不把刷新或弹层停留计入倒计时。
// Re-arm a full interval after pauses or system overlays so refresh and overlay time never cut it short.
static bool reader_auto_turn_step(reader_auto_turn_t *state, int64_t now_ms, uint8_t interval_sec, bool eligible) {
    if (!state->active || !eligible) {
        state->next_ms = 0;
        state->last_tick_ms = 0;
        return false;
    }
    int64_t interval_ms = (int64_t)(interval_sec ? interval_sec : APP_READER_AUTO_TURN_DEFAULT_SEC) * 1000;
    if (!state->next_ms || state->last_tick_ms <= 0 || now_ms < state->last_tick_ms ||
        now_ms - state->last_tick_ms > 1000) {
        state->next_ms = now_ms + interval_ms;
        state->last_tick_ms = now_ms;
        return false;
    }
    state->last_tick_ms = now_ms;
    if (now_ms < state->next_ms) return false;
    state->next_ms = 0;
    state->last_tick_ms = 0;
    return true;
}
static app_back_result_t book_edge_back(app_ctx_t *ctx);
static app_redraw_t reader_presets_dispatch(app_ctx_t *ctx, reader_presets_input_t input);
static app_redraw_t reader_key_action(app_ctx_t *ctx, app_reader_key_action_t action);
#define s_toolbar (s_reader_panel != READER_PANEL_NONE)

static void render(app_ctx_t* ctx, uint8_t* fb);
static void draw_reader_panel(uint8_t* fb);
static void scan_shelf(app_ctx_t* ctx);
static void rescan_shelf(app_ctx_t* ctx);
static void copy_text(char* dst, size_t cap, const char* src);
static size_t reader_page_offset(size_t page);
static void fit_text(char* text, int px, int width);
static void fit_fixed_text(char* text, int px, int width);
static void free_book(void);
static void save_progress(void);
static void reader_persist_book_layout(void);
static void invalidate_prep(void);
static bool reader_sync_font_layout(bool force);
static void prepare_inline_image(void);
static void release_page_images(void);
static void sort_shelf(app_ctx_t* ctx);
static void prepare_covers(app_ctx_t* ctx);
bool app_book_request_open(const char* path) {
    if (!path || !path[0] || strnlen(path, sizeof(s_requested_open)) >= sizeof(s_requested_open)) return false;
    if (!book_file_path_supported(path)) return false;
    copy_text(s_requested_open, sizeof(s_requested_open), path);
    s_requested_open_home = s_requested_resume = false;
    s_resume_next_ms = s_resume_deadline_ms = 0;
    return true;
}
bool app_book_request_open_from_home(const char* path) {
    if (!app_book_request_open(path)) return false;
    s_requested_open_home = true;
    return true;
}
bool app_book_request_resume(const char *path) {
    if (!app_book_request_open_from_home(path)) return false;
    s_requested_resume = true;
    return true;
}
bool app_book_request_return_to_body(const char *path) {
    // 走普通开书来源：正文的返回仍是书架，不继承深睡恢复的「回首页」语义。
    // Use the ordinary open origin: the body still returns to the shelf, unlike the
    // deep-sleep resume's "back to home" semantics.
    if (!app_book_request_open(path)) return false;
    return true;
}
bool app_book_resume_context(char *path, size_t capacity) {
    if (!s_text || !s_reader_session.book.path[0] || s_view == OPENING || s_view == SHELF || s_view == MANAGE || s_view == BULK ||
        !path || strlen(s_reader_session.book.path) >= capacity || s_checkpoint.failed) return false;
    copy_text(path, capacity, s_reader_session.book.path);
    return true;
}
void app_book_request_manage(void) { s_requested_manage = true; }
static void draw_control(uint8_t* fb, EpdRect rect, const char* label, int id) {
    if (id == 112 && s_query[0]) {
        ui_fill_round_rect(fb, rect, UI_BTN_RADIUS, UI_GRAY_BLACK);
        ui_text_vc(fb, rect.x + rect.width / 2, rect.y + rect.height / 2,
                   UI_PX_BTN, label, EPD_DRAW_ALIGN_CENTER, true);
        return;
    }
    if (s_pressed_control == id) ui_draw_pressed_round_rect(fb, rect, UI_BTN_RADIUS);
    ui_draw_button(fb, rect, label, false);
}
static void lock_draw(void) {
    reader_prefetch_lock();
}
static void unlock_draw(void) { reader_prefetch_unlock(); }
static size_t fb_bytes(void) { return (size_t)epd_width() * epd_height() / 2; }
#define READER_WIDTH epd_rotated_display_width()
#define READER_HEIGHT epd_rotated_display_height()
#define READER_BAR_TOP (READER_HEIGHT - UI_BAR_MARGIN - UI_BAR_H)
#define READER_CHAPTER_BAR_HEIGHT 84
#define READER_CHAPTER_SCRUBBER_HEIGHT 152
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_BAR_HEIGHT)
#define READER_CHAPTER_SCRUBBER_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_SCRUBBER_HEIGHT)
#define READER_EDGE_PROGRESS_SPACE 12
// 隐藏页脚进度条只回收条形预留；独立隐藏页眉/页脚时回收整个信息栏。
// Hiding only the footer progress bar reclaims its strip; hiding a chrome bar reclaims its full band.
static int reader_footer_height(void) {
    if (!s_chrome_visible[1]) return 0;
    return s_chrome_height[1] - (s_reader_progress_bar ? 0 : READER_FOOTER_PROGRESS_SPACE);
}
// 正文绘制与清理带包含基础留白，边界随信息栏与屏底细线显隐变化。
// The body paint/clear band includes its gaps and follows chrome and bottom-line visibility.
static EpdRect reader_area(void) {
    const int top = (app_settings_reader_statusbar() ? 80 : 0) +
        (s_chrome_visible[0] ? s_chrome_height[0] : 0);
    const int footer_space = s_chrome_visible[1] ? UI_BAR_MARGIN + reader_footer_height()
        : (s_reader_progress_bar ? READER_EDGE_PROGRESS_SPACE : 0);
    const int bottom = READER_HEIGHT - footer_space;
    return (EpdRect){0, top, READER_WIDTH, bottom - top};
}
// 状态栏只影响排版；无页眉时九格轻点可穿过它，滑动与编辑器仍用原阅读区域。
// With no header, grid taps extend through the status bar; layout, swipes and the editor keep their original bounds.
static EpdRect reader_grid_tap_area(void) {
    EpdRect area = reader_area();
    // 裸露的细线没有按钮，屏底仍归九宫格末行。/ The bare progress line has no controls; the bottom edge still maps to the last grid row.
    if (!s_chrome_visible[1]) area.height = READER_HEIGHT - area.y;
    if (!s_chrome_visible[0]) {
        area.height += area.y;
        area.y = 0;
    }
    return area;
}
// 工具栏覆盖底部 120px 及其上方悬浮章节栏/章内进度条（含阴影与间距）；默认页脚带仍在其内。
// The tools band covers the bottom 120 px plus the floating chapter bar or expanded scrubber above it.
static EpdRect reader_tools_area(void) {
    const int top = (s_chapter_scrubber_open || s_chapter_scrubber_presented)
        ? (READER_CHAPTER_SCRUBBER_TOP - 2)
        : (READER_CHAPTER_BAR_TOP - 2);
    return (EpdRect){0, top, READER_WIDTH, READER_HEIGHT - top};
}
static EpdRect body_rect_for_tracking(int tracking_index) {
    (void)tracking_index;
    const EpdRect area = reader_area();
    const int top = area.y + (s_chrome_visible[0] ? 0 : 9);
    const int bottom = area.y + area.height - 9;
    // 四向留白是屏幕边距，横排竖排同一套：左右缩栏宽，上下缩页高。
    // 不吸附整字格，完整行把余量摊到字间。
    // The four insets are screen-side margins shared by both writing modes: left/right narrow the
    // column, top/bottom shorten the page. They never snap to glyph cells; full lines spread the
    // remainder into the tracking.
    return (EpdRect){s_margin[MARGIN_LEFT], top + s_margin[MARGIN_TOP],
                     READER_WIDTH - s_margin[MARGIN_LEFT] - s_margin[MARGIN_RIGHT],
                     bottom - top - s_margin[MARGIN_TOP] - s_margin[MARGIN_BOTTOM]};
}
static EpdRect body_rect(void) {
    return body_rect_for_tracking(app_settings_book_tracking());
}
// 左右 0..96（17 档）、上下 0..138（24 档），统一按 6 px 台阶就近吸附。
// Horizontal 0..96 (17 stops) and vertical 0..138 (24 stops) share the 6 px snap ladder.
static int reader_margin_choices(int side) {
    return (side == MARGIN_TOP || side == MARGIN_BOTTOM) ? BOOK_MARGIN_V_CHOICES : BOOK_MARGIN_CHOICES;
}
static int reader_margin_level_for(int side, int px) {
    const int choices = reader_margin_choices(side);
    int level = (px + BOOK_MARGIN_STEP / 2) / BOOK_MARGIN_STEP;
    if (level < 0) level = 0;
    if (level >= choices) level = choices - 1;
    return level;
}
static int reader_margin_value_for(int side, int level) {
    const int choices = reader_margin_choices(side);
    if (level < 0) level = 0;
    if (level >= choices) level = choices - 1;
    return BOOK_MARGIN_MIN + level * BOOK_MARGIN_STEP;
}
static EpdRect progress_rect(void) {
    if (!s_chrome_visible[1]) {
        const int height = s_reader_progress_bar ? READER_EDGE_PROGRESS_SPACE : 0;
        return (EpdRect){36, READER_HEIGHT - height, READER_WIDTH - 72, height};
    }
    // 紧凑档每缩短 8 px，进度条与文字间距收紧 3 px，另 5 px 从底部留白借给绘制和局刷；正文按完整 8 px 回收。
    // Per compact step, close the gap by 3 px and extend paint/refresh 5 px into the bottom inset. The body gains all 8 px.
    const int height = reader_footer_height();
    const int steps = (APP_READER_FOOTER_HEIGHT_DEFAULT - s_chrome_height[1]) / APP_READER_CHROME_HEIGHT_STEP;
    const int extra = steps > 0 ? steps * 5 : 0;
    return (EpdRect){36, READER_BAR_TOP + UI_BAR_H - height, READER_WIDTH - 72, height + extra};
}
static book_shelf_layout_t shelf_layout(void) {
    const uint8_t style = app_settings_shelf_style();
    return style == APP_SHELF_STYLE_NOTEPAD ? BOOK_SHELF_LAYOUT_NOTEPAD :
           style == 5 ? BOOK_SHELF_LAYOUT_LIST : BOOK_SHELF_LAYOUT_GRID;
}
static int shelf_rows(void) {
    if (s_view != SHELF) return BOOK_GRID_ROWS;
    if (app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD) return UI_NOTEPAD_ROWS;
    return app_settings_shelf_style() == 5 ? 4 : BOOK_GRID_ROWS;
}
#define SHELF_BOOK_LIFT_PX 16
#define SHELF_FURNITURE_BOTTOM 258
#define SHELF_GRID_TOP 152
#define SHELF_ROW_PITCH 294
#define SHELF_ROW_HEIGHT 282
#define SHELF_COVER_HEIGHT 246
#define SHELF_PAGER_Y 1040
#define SHELF_LIST_ROW_HEIGHT 205
#define SHELF_LIST_TOP 152
#define SHELF_LIST_BOUNCE_PX 8
#define SHELF_FAST_COVER_WIDTH 164
#define SHELF_FAST_COVER_HEIGHT SHELF_COVER_HEIGHT
#define SHELF_FAST_COVER_STRIDE ((SHELF_FAST_COVER_WIDTH + 7) / 8)
#define SHELF_FAST_COVER_BYTES (SHELF_FAST_COVER_STRIDE * SHELF_FAST_COVER_HEIGHT)
#define SHELF_FAST_CACHE_RESERVE (512u * 1024u)
#define SHELF_GUARD_CACHE_BYTES (644u * 90u / 2u)
typedef struct { EpdRect rect; int rotation, contrast; bool binary, valid; } shelf_guard_key_t;
static uint8_t *s_guard_cache;
static shelf_guard_key_t s_guard_keys[3];
static bool s_guard_cache_attempted;
static void release_guard_cache(void) {
    free(s_guard_cache); s_guard_cache=NULL; s_guard_cache_attempted=false;
    memset(s_guard_keys,0,sizeof(s_guard_keys));
}
// 缓存精确的输入和成品；逐行比对底图，任何封面、位置或模式变化均重绘。
// Cache exact inputs and finished pixels; compare every input row so art, position and mode changes redraw.
static void draw_shelf_guard(uint8_t *fb,EpdRect rect,int slot) {
    const bool binary=s_view==SHELF&&app_settings_main_fast_refresh();
    EpdRect p=ui_rotate_rect_to_fb(rect);
    const bool fits=slot>=0&&slot<3&&!(p.x&1)&&!(p.width&1)&&p.x>=0&&p.y>=0&&
        p.x+p.width<=epd_width()&&p.y+p.height<=epd_height()&&
        (size_t)p.width*p.height/2<=SHELF_GUARD_CACHE_BYTES;
    if(fits&&!s_guard_cache&&!s_guard_cache_attempted) {
        s_guard_cache_attempted=true;
        size_t bytes=6u*SHELF_GUARD_CACHE_BYTES;
        if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)>=bytes+2u*1024u*1024u)
            s_guard_cache=heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    }
    if(!fits||!s_guard_cache){ui_draw_acrylic_guard(fb,rect);if(binary)ui_acrylic_bw_rect(fb,rect);return;}
    shelf_guard_key_t *key=&s_guard_keys[slot];
    size_t stride=(size_t)epd_width()/2,span=(size_t)p.width/2;
    uint8_t *input=s_guard_cache+2u*slot*SHELF_GUARD_CACHE_BYTES,*output=input+SHELF_GUARD_CACHE_BYTES;
    bool same=key->valid&&key->rotation==epd_get_rotation()&&key->contrast==app_settings_system_contrast()&&
        key->binary==binary&&!memcmp(&key->rect,&rect,sizeof(rect));
    for(int y=0;same&&y<p.height;++y)
        same=!memcmp(fb+(size_t)(p.y+y)*stride+p.x/2,input+(size_t)y*span,span);
    if(!same) {
        key->valid=false;
        for(int y=0;y<p.height;++y)memcpy(input+(size_t)y*span,fb+(size_t)(p.y+y)*stride+p.x/2,span);
        ui_draw_acrylic_guard(fb,rect);if(binary)ui_acrylic_bw_rect(fb,rect);
        for(int y=0;y<p.height;++y)memcpy(output+(size_t)y*span,fb+(size_t)(p.y+y)*stride+p.x/2,span);
        *key=(shelf_guard_key_t){.rect=rect,.rotation=epd_get_rotation(),.contrast=app_settings_system_contrast(),.binary=binary,.valid=true};
    } else for(int y=0;y<p.height;++y)memcpy(fb+(size_t)(p.y+y)*stride+p.x/2,output+(size_t)y*span,span);
}
static bool bulk_has_substrip(void) {
    return s_initials[0] != 0 || s_query[0] != 0 || s_batch_message[0] != 0;
}
static int bulk_list_top(void) {
    return bulk_has_substrip() ? 276 : 224;
}
static int bulk_row_height(void) {
    return (1004 - bulk_list_top()) / BOOK_BULK_ROWS;
}
static EpdRect row_rect(int row) {
    if (s_view == SHELF && app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD)
        return ui_notepad_row(row, s_shelf_selecting);
    if (s_view == SHELF && app_settings_shelf_style() == 5)
        return s_shelf_selecting?(EpdRect){36,280+row*180,612,180}:(EpdRect){36,SHELF_LIST_TOP+row*SHELF_LIST_ROW_HEIGHT,612,SHELF_LIST_ROW_HEIGHT};
    if (s_view != BULK) {
        int col = row % 3, line = row / 3;
        int cell = ui_content_width() - 2 * UI_GAP;
        cell /= 3;
        if(s_view==SHELF && s_shelf_selecting)
            return (EpdRect){UI_MARGIN+col*(cell+UI_GAP),280+line*244,cell,240};
        return (EpdRect){UI_MARGIN + col * (cell + UI_GAP),
                         (s_view == SHELF ? SHELF_GRID_TOP : 224) + line * (s_view == SHELF ? SHELF_ROW_PITCH : 282),
                         cell, s_view == SHELF ? SHELF_ROW_HEIGHT : 260};
    }
    const int h = bulk_row_height();
    return (EpdRect){36, bulk_list_top() + row * h, 612, h};
}
static EpdRect shelf_cover_image(int row) {
    EpdRect card = row_rect(row);
    if (s_view != SHELF || app_settings_shelf_style() != 5)
        return (EpdRect){card.x + (card.width - SHELF_FAST_COVER_WIDTH) / 2, card.y, SHELF_FAST_COVER_WIDTH, SHELF_COVER_HEIGHT};
    // 列表所有封面统一尺寸；原图按比例铺满并居中裁切。/ Uniform list boxes use aspect fill and center crop.
    return (EpdRect){71, card.y + (SHELF_LIST_ROW_HEIGHT-164)/2, 120, 164};
}
static void invalidate_covers(void) {
    book_shelf_covers_cancel(&s_shelf_covers);
    release_guard_cache();
    book_shelf_covers_release(&s_shelf_covers);
}
static void release_fast_covers(void) {
    for (int row = 0; row < BOOK_ROWS; ++row) book_shelf_covers_drop_fast(&s_shelf_covers, row);
}
static bool fast_cover_matches(int row, EpdRect image) {
    return book_shelf_covers_fast_matches(&s_shelf_covers, row, app_settings_system_contrast(),
                                          (image.x & 3) | ((image.y & 3) << 2));
}
static bool cover_favorite_needs_white_edge(const uint8_t *gray, EpdRect image, unsigned sw, unsigned sh);
static void prepare_fast_covers(void) {
    // 转换成功即释放灰阶；不释放仍有效的黑白缓存，避免重复切页重新解码。
    // Release gray immediately after conversion, retaining valid packed artwork across tab changes.
    if (s_view != SHELF || !app_settings_main_fast_refresh()) { release_fast_covers(); return; }
    for (int row = 0; row < BOOK_ROWS; ++row) {
        const book_shelf_cover_t *cover = book_shelf_covers_slot(&s_shelf_covers, row);
        if (!cover->gray) continue;
        EpdRect image = shelf_cover_image(row);
        if (row < shelf_rows() && row < BOOK_GRID_ROWS && !fast_cover_matches(row, image)) {
            book_shelf_covers_drop_fast(&s_shelf_covers, row);
            // 转换后回收的灰阶空间也计入保留量；内存不足时显示标题，不长期保留灰阶副本。
            // Count reclaimed gray toward the reserve; on OOM show a title rather than retain a gray duplicate.
            size_t free_after = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) + BOOK_COVER_W * BOOK_COVER_H;
            uint8_t *bits = free_after >= SHELF_FAST_CACHE_RESERVE + SHELF_FAST_COVER_BYTES
                ? heap_caps_calloc(1, SHELF_FAST_COVER_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL;
            if (bits) {
                unsigned sw = app_settings_shelf_style() == 5 ? cover->width : BOOK_COVER_W;
                unsigned sh = app_settings_shelf_style() == 5 ? cover->height : BOOK_COVER_H;
                book_crop_t crop = book_cover_crop(sw, sh, image.width, image.height);
                const image_gray_axis_t xs = image_gray_axis(crop.width, image.width);
                const image_gray_axis_t ys = image_gray_axis(crop.height, image.height);
                const uint8_t *window = cover->gray + (size_t)crop.y * sw + crop.x;
                uint8_t tones[256];
                const uint8_t contrast = app_settings_system_contrast();
                for (unsigned v = 0; v < 256; ++v) tones[v] = ui_image_cover_tone((uint8_t)v, contrast);
                for (int y = 0; y < image.height; ++y) {
                    const image_gray_row_t row = image_gray_row(window, sw, ys, y);
                    for (int x = 0; x < image.width; ++x) {
                        const uint8_t tone = tones[image_gray_sample(row, xs, x)];
                        if (ui_image_dither_bw(tone, image.x + x, image.y + y))
                            bits[y * SHELF_FAST_COVER_STRIDE + x / 8] |= (uint8_t)(1u << (x & 7));
                    }
                }
                book_shelf_covers_set_fast(&s_shelf_covers, row, bits,
                    cover_favorite_needs_white_edge(cover->gray, image, sw, sh),
                    app_settings_system_contrast(), (image.x & 3) | ((image.y & 3) << 2));
            }
        }
        book_shelf_covers_drop_gray(&s_shelf_covers, row);
    }
}
void app_book_cover_mode_changed(void) { invalidate_covers(); }
static uint8_t* load_cover_gray(const char* source, const char* title, const char* author,
                                bool decode, bool* pending) {
    *pending = false;
    if (!pico_boot_asset_allowed(source)) return NULL;
    uint8_t* gray = heap_caps_malloc(BOOK_COVER_W * BOOK_COVER_H, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!gray) return NULL;
    if (!book_cover_load_gray(source, title, author, gray, decode, pending)) {
        free(gray); return NULL;
    }
    return gray;
}
// 直接读最终点阵：不分配灰阶工作区，也不在每次书架切页重新转换。
// Read the finished raster: no gray workspace or repeated conversion on shelf paging.
static bool load_shelf_cover_fast(int row, int index) {
    if (s_view != SHELF || !app_settings_main_fast_refresh() || row >= BOOK_GRID_ROWS ||
        !pico_boot_asset_allowed(s_shelf[index].path)) return false;
    EpdRect image = shelf_cover_image(row);
    size_t bytes = (size_t)SHELF_FAST_COVER_STRIDE * image.height;
    if (bytes > SHELF_FAST_COVER_BYTES || heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        < SHELF_FAST_CACHE_RESERVE + SHELF_FAST_COVER_BYTES) return false;
    uint8_t *bits = heap_caps_calloc(1, SHELF_FAST_COVER_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!bits) return false;
    book_fast_cover_key_t key = {(unsigned)image.width, (unsigned)image.height, SHELF_FAST_COVER_STRIDE,
        app_settings_system_contrast(), (image.x&3)|((image.y&3)<<2)};
    bool edge;
    if (!book_cover_fast_cache_read(s_shelf[index].path, s_shelf[index].name, s_shelf[index].author,
                                   key, bits, &edge)) { free(bits); return false; }
    book_shelf_covers_set_fast(&s_shelf_covers, row, bits, edge, key.contrast, key.phase);
    return true;
}
static void save_shelf_cover_fast(int row, int index) {
    const book_shelf_cover_t *cover = book_shelf_covers_slot(&s_shelf_covers, row);
    if (!cover->fast_bits) return;
    EpdRect image = shelf_cover_image(row);
    book_fast_cover_key_t key = {(unsigned)image.width, (unsigned)image.height, SHELF_FAST_COVER_STRIDE,
        cover->fast_contrast, cover->fast_phase};
    book_cover_fast_cache_write(s_shelf[index].path, s_shelf[index].name, s_shelf[index].author,
                                key, cover->fast_bits, cover->fast_white_edge);
}

static unsigned prepare_cover_batch(app_ctx_t *ctx,bool cache_only) {
    if((s_view!=SHELF&&s_view!=MANAGE)||(!cache_only&&ctx->touch&&ctx->touch->touched))return 0;
    unsigned changed=0;
    for(int row=0;row<shelf_rows();++row){
        unsigned bit=1u<<row;if(!(book_shelf_covers_pending(&s_shelf_covers)&bit))continue;
        if(s_view==SHELF&&app_poll_main_navigation(ctx))return changed;
        int index=ctx->leaf*shelf_rows()+row;
        if(index<0||index>=s_visible_count||book_shelf_covers_slot(&s_shelf_covers, row)->index!=index||s_shelf[index].removed){book_shelf_covers_skip(&s_shelf_covers, row);continue;}
        EpdRect image=shelf_cover_image(row);
        book_cover_job_t request={.list=s_view==SHELF&&app_settings_shelf_style()==5,
            .fast=s_view==SHELF&&app_settings_main_fast_refresh(),.width=image.width,.height=image.height,
            .stride=SHELF_FAST_COVER_STRIDE,.contrast=app_settings_system_contrast(),
            .phase=(image.x&3)|((image.y&3)<<2),.x=image.x,.y=image.y};
        copy_text(request.path,sizeof(request.path),s_shelf[index].path);
        copy_text(request.title,sizeof(request.title),s_shelf[index].name);
        copy_text(request.author,sizeof(request.author),s_shelf[index].author);
        if (book_shelf_covers_collect(&s_shelf_covers, row, &request)) changed |= bit;
    }
    return changed;
}

// 分批只用于准备，不能让几张已解码封面先出现在屏幕或点击反馈中。
// Chunk preparation only: neither page painting nor press feedback reveals an incomplete cover group.
static bool shelf_cover_frame_ready(void) {
    return s_view != SHELF || book_shelf_covers_pending(&s_shelf_covers) == 0;
}
static unsigned shelf_cover_reveal_mask(void) {
    return book_shelf_covers_reveal(&s_shelf_covers, s_view == SHELF);
}

static void prepare_covers(app_ctx_t* ctx) {
    if (s_view != SHELF && s_view != MANAGE) return;
    // 详情返回便签时取消详情遗留的封面任务。/ Cancel detail artwork jobs when returning to the notepad.
    if (s_view == SHELF && app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD) {
        if (book_shelf_covers_slot(&s_shelf_covers, 0)->index >= 0) invalidate_covers();
        return;
    }
    int rows = shelf_rows();
    book_shelf_covers_page(&s_shelf_covers, ctx->leaf * rows);
    for (int row = 0; row < rows; ++row) {
        int index = ctx->leaf * rows + row;
        EpdRect image = shelf_cover_image(row);
        book_shelf_covers_prepare(&s_shelf_covers, row, index,
            index >= 0 && index < s_visible_count && !s_shelf[index].removed,
            s_view == SHELF && app_settings_main_fast_refresh(), app_settings_system_contrast(),
            (image.x & 3) | ((image.y & 3) << 2), ctx->now_ms);
    }
    prepare_fast_covers();
    (void)prepare_cover_batch(ctx, true);
}

// 首帧短暂汇合TF缓存命中，让题头、书架和封面一起显示；冷解码不无限阻塞。
// Briefly gather warm TF hits for a complete first frame; never wait indefinitely for cold decoding.
static void gather_cover_entry(app_ctx_t *ctx) {
    if(s_view!=SHELF||!book_shelf_covers_pending(&s_shelf_covers)||ctx->request_app||
       (s_presented_view==(int)SHELF&&!s_shelf_page_pending))return;
    const int64_t deadline=esp_timer_get_time()+60000;
    while(book_shelf_covers_pending(&s_shelf_covers)&&esp_timer_get_time()<deadline){
        if(app_poll_main_navigation(ctx))return;
        vTaskDelay(1);
        (void)prepare_cover_batch(ctx,true);
        if(ctx->request_app)return;
    }
}

// 画面和操作优先，预生成只在封面加载完、无触摸的空闲书架运行一次一本。
// Present and input take priority; warm one cover only on an idle shelf after visible loading completes.
static void warm_shelf_lock_cover(app_ctx_t *ctx) {
    if (s_view != SHELF || app_settings_lock_style() != 2 || s_clear_confirm || s_batch_confirm ||
        !book_shelf_covers_warm_due(&s_shelf_covers, ctx->now_ms) ||
        (ctx->touch && ctx->touch->touched) || ctx->request_app || ctx->request_return || ctx->request_menu) return;
    if (app_poll_main_navigation(ctx)) return;
    int row = book_shelf_covers_warm_take(&s_shelf_covers, shelf_rows(), ctx->now_ms);
    if (row < 0) return;
    int index = ctx->leaf * shelf_rows() + row;
    if (index >= 0 && index < s_visible_count && book_shelf_covers_slot(&s_shelf_covers, row)->index == index && !s_shelf[index].removed)
        (void)book_lock_collage_warm_cover(s_shelf[index].path);
    (void)app_poll_main_navigation(ctx);
}

static void draw_favorite_icon(uint8_t *fb, int x, int y, int w, int h, bool filled, uint8_t ink) {
    // 只绘制标记本身，封面上不加矩形衬底。/ Draw only the glyph, without a rectangular cover underlay.
    const int notch_y = y + h - 9;
    if (filled) {
        // 把 V 形尾部也填满，避免选中后只剩矩形黑块、尾部仍是空心。
        // Fill the V-shaped tail as well so the selected glyph is solid throughout.
        for (int py = y; py <= y + h; ++py) {
            int arm = py <= notch_y ? w / 2 : (w / 2) * (y + h - py) / 9;
            ui_fill_rect_fast((EpdRect){x, py, arm + 1, 1}, ink, fb);
            ui_fill_rect_fast((EpdRect){x + w - arm, py, arm + 1, 1}, ink, fb);
        }
        return;
    }
    // 空心态使用与阅读工具栏相近的两像素线宽。
    // Keep the outline close to the other reader toolbar icons in visual weight.
    ui_fill_rect_fast((EpdRect){x, y, w + 1, 2}, ink, fb);
    ui_fill_rect_fast((EpdRect){x, y, 2, h - 1}, ink, fb);
    ui_fill_rect_fast((EpdRect){x + w - 1, y, 2, h - 1}, ink, fb);
    epd_draw_line(x, y + h, x + w / 2, notch_y, ink, fb);
    epd_draw_line(x + 1, y + h - 1, x + w / 2, notch_y + 1, ink, fb);
    epd_draw_line(x + w / 2, notch_y, x + w, y + h, ink, fb);
    epd_draw_line(x + w / 2, notch_y + 1, x + w - 1, y + h - 1, ink, fb);
}
static void draw_shelf_favorite_icon(uint8_t *fb, int x, int y, int w, int h, bool white_edge) {
    if (white_edge) {
        // 仅沿书签轮廓扩两像素白边，深封面上也不出现白色矩形底块。
        // Dilate only the bookmark silhouette by two pixels, never a white backing box.
        const int notch_y = y + h - 9;
        for (int py = y; py <= y + h; ++py) {
            int arm = py <= notch_y ? w / 2 : (w / 2) * (y + h - py) / 9;
            ui_fill_rect_fast((EpdRect){x - 2, py - 2, arm + 5, 5}, UI_GRAY_WHITE, fb);
            ui_fill_rect_fast((EpdRect){x + w - arm - 2, py - 2, arm + 5, 5}, UI_GRAY_WHITE, fb);
        }
    }
    draw_favorite_icon(fb, x, y, w, h, true, UI_GRAY_BLACK);
}
static bool cover_favorite_needs_white_edge(const uint8_t *gray, EpdRect image, unsigned sw, unsigned sh) {
    if (!gray || !sw || !sh || image.width <= 0 || image.height <= 0) return false;
    unsigned sum = 0, count = 0;
    const book_crop_t crop = book_cover_crop(sw, sh, image.width, image.height);
    // 只在标记周围采样；图标始终为黑色，深封面才加白边。
    // Sample the badge area; keep the glyph black and outline it only on dark covers.
    for (int y = 9; y < 39; y += 5) {
        for (int x = 11; x < 35; x += 4) {
            unsigned sx = crop.x + (uint64_t)(unsigned)x * crop.width / (unsigned)image.width;
            unsigned sy = crop.y + (uint64_t)(unsigned)y * crop.height / (unsigned)image.height;
            if (sx >= sw) sx = sw - 1;
            if (sy >= sh) sy = sh - 1;
            sum += ui_contrast_gray(gray[sy * sw + sx]);
            ++count;
        }
    }
    return sum < count * 145;
}
static void draw_shelf_cover(uint8_t* fb, EpdRect card, int row, const char* name, bool favorite) {
    const book_shelf_cover_t *cover = book_shelf_covers_slot(&s_shelf_covers, row);
    EpdRect image = shelf_cover_image(row);
    image.y += card.y - row_rect(row).y;
    const bool artwork = shelf_cover_frame_ready();
    ui_fill_rect_fast(image, UI_GRAY_LIGHT, fb);
    if (artwork && app_settings_main_fast_refresh() && s_view==SHELF && fast_cover_matches(row,image)) {
        ui_blit_mono_bitmap(fb,image,cover->fast_bits,SHELF_FAST_COVER_STRIDE);
    } else if (artwork && cover->gray) {

        const uint8_t *gray = cover->gray;
        // 封面缓冲是 176×240、这一格是 164×214；按长边铺满 + 居中裁剪，避免被压扁。
        // The cover buffer is 176x240 and this frame is 164x214; fill by the longer side and
        // centre-crop so the artwork is not squashed.
        const unsigned frame_width = (unsigned)image.width, frame_height = (unsigned)image.height;
        unsigned sw = s_view == SHELF && app_settings_shelf_style() == 5 ? cover->width : BOOK_COVER_W;
        unsigned sh = s_view == SHELF && app_settings_shelf_style() == 5 ? cover->height : BOOK_COVER_H;
        const book_crop_t crop = book_cover_crop(sw, sh, frame_width, frame_height);
        const image_gray_axis_t xs = image_gray_axis(crop.width, frame_width);
        const image_gray_axis_t ys = image_gray_axis(crop.height, frame_height);
        const uint8_t *window = gray + (size_t)crop.y * sw + crop.x;
        uint8_t tones[256];
        const uint8_t contrast = app_settings_system_contrast();
        const bool binary = app_settings_main_fast_refresh() && s_view == SHELF;
        for (unsigned v = 0; v < 256; ++v) tones[v] = ui_image_cover_tone((uint8_t)v, contrast);
        for (int y = 0; y < image.height; ++y) {
            const image_gray_row_t row = image_gray_row(window, sw, ys, y);
            for (int x = 0; x < image.width; ++x) {
                const uint8_t tone = tones[image_gray_sample(row, xs, x)];
                epd_draw_pixel(image.x + x, image.y + y,
                               binary
                                   ? ui_image_dither_bw(tone, image.x + x, image.y + y)
                                   : ui_image_dither_gray(tone, image.x + x, image.y + y), fb);
            }
        }
    } else if (s_view == SHELF && app_settings_shelf_style() != 5) {
        ui_draw_icon(fb, image.x + image.width / 2, image.y + image.height / 2, 42,
                     UI_ICON_BOOK_OPEN, UI_GRAY_BLACK);
    } else {
        char title[80]; copy_text(title, sizeof(title), name);
        char *dot = strrchr(title, '.'); if (dot) *dot = 0;
        fit_text(title, 26, image.width - 22);
        ui_text_vc(fb, image.x + image.width / 2, image.y + image.height / 2, 26,
                   title, EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_draw_round_rect(fb, image, 0, UI_GRAY_BLACK);
    if (favorite && image.width >= 28 && image.height >= 42) {
        draw_shelf_favorite_icon(fb, image.x + 10, image.y + 8, 24, 31,
                                 artwork && ((app_settings_main_fast_refresh() && s_view == SHELF && fast_cover_matches(row, image))
                                     ? cover->fast_white_edge : cover_favorite_needs_white_edge(cover->gray, image,
                                         app_settings_shelf_style() == 5 ? cover->width : BOOK_COVER_W,
                                         app_settings_shelf_style() == 5 ? cover->height : BOOK_COVER_H)));
    }
}
// 深色书轨与亚克力书架封面右上角贴角圆弧签：紧贴封面右上直角、左下柔和圆弧；未开始不画，读中白底细黑边，已读黑底白字加细白护边。
// Flush top-right corner tab with bottom-left quarter arc for rail and acrylic covers: hidden when unread, white with 1px black edge while reading, solid black with 1px white rim once finished.
static bool shelf_corner_tab_inside(int x, int y, int x0, int y1, int cx, int cy, int r) {
    if (x < x0 || y > y1) return false;
    if (x < cx && y > cy) {
        const int dx = cx - x, dy = y - cy;
        return dx * dx + dy * dy <= r * r + r / 2;
    }
    return true;
}
static void draw_shelf_progress_badge(uint8_t *fb, EpdRect card, int row, const shelf_entry_t *item) {
    if (!item || !item->has_progress) return;
    EpdRect image = shelf_cover_image(row);
    image.y += card.y - row_rect(row).y;
    if (image.width < 96 || image.height < 48) return;
    const unsigned pct = item->pct > 100 ? 100 : item->pct;
    const bool finished = pct >= 100;
    char pct_text[8];
    if (!finished) snprintf(pct_text, sizeof(pct_text), "%u%%", pct);
    const char *label = finished ? "已读" : pct_text;
    const int pad_x = 9, tab_h = 32, r = 10;
    const int max_w = image.width - 52;
    int px = 20;
    int text_w = ui_text_fixed_width_px(px, label);
    while (px > 14 && text_w + 2 * pad_x > max_w) {
        --px;
        text_w = ui_text_fixed_width_px(px, label);
    }
    int tab_w = text_w + 2 * pad_x;
    if (tab_w < 54) tab_w = 54;
    if (tab_w > max_w) tab_w = max_w;
    // 保留封面既有的顶边与右边 1px 黑框，角标主体和护边严格绘制于封面内部。
    // Preserve the cover's existing top/right 1px black frame; keep both tab and halo strictly inside the cover.
    const int x1 = image.x + image.width - 1;
    const int x0 = x1 - tab_w + 1;
    const int y0 = image.y;
    const int y1 = y0 + tab_h - 1;
    const int cx = x0 + r, cy = y1 - r;
    const int start_x = finished ? x0 - 1 : x0;
    const int end_y = finished ? y1 + 1 : y1;
    for (int y = y0 + 1; y <= end_y; ++y) {
        for (int x = start_x; x < x1; ++x) {
            if (finished) {
                if (shelf_corner_tab_inside(x, y, x0, y1, cx, cy, r))
                    epd_draw_pixel(x, y, UI_GRAY_BLACK, fb);
                else if (shelf_corner_tab_inside(x, y, x0 - 1, y1 + 1, cx, cy, r + 1))
                    epd_draw_pixel(x, y, UI_GRAY_WHITE, fb);
            } else if (shelf_corner_tab_inside(x, y, x0, y1, cx, cy, r)) {
                const bool inner = shelf_corner_tab_inside(x, y, x0 + 1, y1 - 1, cx, cy, r - 1);
                epd_draw_pixel(x, y, inner ? UI_GRAY_WHITE : UI_GRAY_BLACK, fb);
            }
        }
    }
    // 使用单次覆盖率加粗提升自定义细字体在小角标里的可读性，画完立即恢复原笔画设置。
    // Apply bounded coverage dilation so thin custom system fonts stay crisp and bold in the corner tab.
    const int prior_stroke = ttf_get_stroke_adjust_fine();
    const int bold_stroke = prior_stroke + 10 > 32 ? 32 : prior_stroke + 10;
    ttf_set_stroke_adjust_fine_scoped(bold_stroke);
    ui_text_fixed_vc(fb, (x0 + x1) / 2, (y0 + y1) / 2, px, label, EPD_DRAW_ALIGN_CENTER, finished);
    ttf_set_stroke_adjust_fine_scoped(prior_stroke);
}
static EpdRect paint_list_cover_feedback(app_ctx_t *ctx, int row) {
    EpdRect image = shelf_cover_image(row);
    EpdRect area = image;
    area.y -= SHELF_LIST_BOUNCE_PX;
    area.height += SHELF_LIST_BOUNCE_PX;
    // 两位置均位于白色列表卡片内；不清整行，也不绘制额外反馈框。
    // Both positions stay within the white list card; never clear a whole row or add a feedback frame.
    ui_fill_rect_fast(area, UI_GRAY_WHITE, ctx->fb);
    EpdRect card = row_rect(row);
    if (s_pressed_control == row) card.y -= SHELF_LIST_BOUNCE_PX;
    int index = ctx->leaf * shelf_rows() + row;
    if (index >= 0 && index < s_visible_count)
        draw_shelf_cover(ctx->fb, card, row, s_shelf[index].name, s_shelf[index].favorite);
    return area;
}
static void draw_list_title(uint8_t *fb, const char *name, int top) {
    char lines[2][128] = {{0}};
    int px = ttf_em_height_px(27);
    const unsigned char *at = (const unsigned char *)name;
    for (int line = 0; line < 2 && *at; ++line) {
        size_t used = 0;
        while (*at && used < sizeof(lines[line])-5) {
            unsigned n = *at < 128 ? 1 : (*at & 0xe0)==0xc0 ? 2 : (*at & 0xf0)==0xe0 ? 3 : 4;
            if (strlen((const char *)at) < n) break;
            memcpy(lines[line]+used, at, n); lines[line][used+n] = 0;
            if (ui_text_fixed_width_px(px, lines[line]) > 378) { lines[line][used] = 0; break; }
            used += n; at += n;
        }
        if (line == 1 && *at) fit_text(lines[line], px, 352);
        ui_text_fixed_vc(fb, 244, top + line*35, px, lines[line], EPD_DRAW_ALIGN_LEFT, false);
    }
}
static void draw_notepad_row(uint8_t *fb, int row, const shelf_entry_t *item, bool fast) {
    const char *author = item->author_checked && !item->author_pending ? (item->author[0] ? item->author : ui_tr("未知")) : "…";
    ui_notepad_line(fb, row, s_shelf_selecting, item->selected, s_shelf_selecting && s_pressed_control == row,
                    fast, item->name, author, item->has_progress ? item->pct : 0);
}
static EpdRect draw_list_author(uint8_t *fb, int row, const shelf_entry_t *item) {
    const EpdRect card = row_rect(row);
    char author[128]; copy_text(author, sizeof(author), item->author[0] ? item->author : "未知");
    const int author_px = ttf_em_height_px(21);
    fit_text(author, author_px, 378);
    const int y = card.y + (ui_text_fixed_width_px(ttf_em_height_px(27), item->name) > 378 ? 106 : 83);
    ui_text_fixed_ink_vc(fb, 244, y, author_px, author, EPD_DRAW_ALIGN_LEFT, 0x60);
    // 待核对时作者格为空；只增加字迹，不擦相邻书名或进度。/ An unresolved cell is blank; add ink without erasing titles or progress.
    return (EpdRect){240, y - author_px, 388, 2 * author_px + 1};
}
static void draw_list_row(uint8_t *fb, int row, const shelf_entry_t *item) {
    EpdRect card = row_rect(row);
    draw_list_title(fb, item->name, card.y + 42);
    if (item->author_checked && !item->author_pending) (void)draw_list_author(fb, row, item);
    const int progress_px = ttf_em_height_px(19);
    unsigned progress = item->has_progress ? item->pct : 0;
    if (progress > 100) progress = 100;
    char label[48]; snprintf(label, sizeof(label), progress == 100 ? ui_tr("已读完 · %u%%") :
                              progress ? ui_tr("已读 %u%%") : ui_tr("未开始 · %u%%"), progress);
    ui_text_fixed_vc(fb, 244, card.y + 143, progress_px, label, EPD_DRAW_ALIGN_LEFT, false);
    EpdRect bar = {244, card.y + 163, 378, 11};
    ui_fill_round_rect(fb, bar, 5, 0xd0);
    if (progress) {
        EpdRect fill = bar; fill.width = bar.width * progress / 100;
        if (fill.width < 1) fill.width = 1;
        ui_fill_round_rect(fb, fill, 5, 0x40);
    }
    ui_draw_control_frame(fb, bar, 5, 0x50);
    if (row < 3) ui_draw_separator(fb, card.y + card.height-1, 50, 584, 0x60);
}
static void draw_shelf_furniture(uint8_t* fb) {
    uint8_t style = app_settings_shelf_style();
    if (!style || style == 5 || style == APP_SHELF_STYLE_CLEAN) return;
    for (int row = 0; row < 3; ++row) {
        int top = row_rect(row*3).y;
        if (style == 1) {
            ui_fill_rect_fast((EpdRect){36, top + SHELF_COVER_HEIGHT, 612, SHELF_FURNITURE_BOTTOM - SHELF_COVER_HEIGHT}, UI_GRAY_BLACK, fb);
            ui_hairline(fb, top + SHELF_COVER_HEIGHT, 36, 612, 0x58);
            ui_hairline(fb, top + SHELF_FURNITURE_BOTTOM - 1, 36, 612, 0x10);
        } else if (style == 2) {
            EpdRect acrylic = {20, top + SHELF_COVER_HEIGHT - 33, 644, SHELF_FURNITURE_BOTTOM - (SHELF_COVER_HEIGHT - 33)};
            draw_shelf_guard(fb, acrylic, row);

        }
    }
}
static void draw_shelf_titles(uint8_t *fb, int first, int rows) {
    for (int row = 0; row < rows && first + row < s_visible_count; ++row) {
        const EpdRect card = row_rect(row);
        const int height = s_shelf_selecting ? 18 : 24;
        int px = ui_text_effective_px(s_shelf_selecting ? 16 : 20);
        if (px > height - 2) px = height - 2;
        char title[sizeof(s_shelf[0].name)];
        copy_text(title, sizeof(title), s_shelf[first + row].name);
        fit_fixed_text(title, px, card.width - 12);
        ui_text_fixed_vc(fb, card.x + card.width / 2, card.y + SHELF_FURNITURE_BOTTOM + height / 2,
                         px, title, EPD_DRAW_ALIGN_CENTER, false);
    }
}
static EpdRect tool_rect(int i) {
    if (i < 0 || i >= BOOK_TOOL_COUNT) return (EpdRect){0, 0, 0, 0};
    int x0 = 16 + i * (READER_WIDTH - 32) / BOOK_TOOL_COUNT;
    int x1 = 16 + (i + 1) * (READER_WIDTH - 32) / BOOK_TOOL_COUNT;
    return (EpdRect){x0, READER_BAR_TOP, x1 - x0, 120};
}
// 悬浮章节跳转栏位于工具栏上方；竖屏左右留 36px，横屏居中并限制最大宽度。
// Floating chapter-jump bar above the toolbar: 36 px margins in portrait, centered and capped in landscape.
static EpdRect reader_chapter_bar_rect(void) {
    int bar_w = READER_WIDTH - 72;
    if (bar_w > 720) bar_w = 720;
    return (EpdRect){(READER_WIDTH - bar_w) / 2, READER_CHAPTER_BAR_TOP, bar_w, READER_CHAPTER_BAR_HEIGHT};
}
static EpdRect reader_chapter_jump_rect(int direction) {
    if (direction != 0 && direction != 1) return (EpdRect){0, 0, 0, 0};
    EpdRect bar = reader_chapter_bar_rect();
    const int button_w = 176;
    return (EpdRect){direction ? bar.x + bar.width - button_w : bar.x, bar.y, button_w, bar.height};
}
static EpdRect reader_chapter_scrubber_rect(void) {
    EpdRect bar = reader_chapter_bar_rect();
    return (EpdRect){bar.x, READER_CHAPTER_SCRUBBER_TOP, bar.width, READER_CHAPTER_SCRUBBER_HEIGHT};
}
static EpdRect reader_chapter_float_rect(void) {
    return s_chapter_scrubber_open ? reader_chapter_scrubber_rect() : reader_chapter_bar_rect();
}
static void reader_chapter_scrubber_reset(void) {
    s_chapter_scrubber_open = false;
    s_chapter_scrubber_dragging = false;
    s_chapter_scrubber_preview_painted = false;
    s_chapter_scrubber_feedback_pending = false;
    s_chapter_scrubber_feedback_settle = false;
    s_chapter_scrubber_next_preview_ms = 0;
}
static bool reader_night_active(void) {
#if MOGO_READER_NIGHT_27
    return s_night_enabled && !book_is_epub_comic();
#else
    return false;
#endif
}

// 夜间只覆盖阅读当前生效值，不写回日间偏好。/ Night overrides effective reader options without writing daytime preferences.
static bool reader_images_hidden(void) {
    return app_settings_reader_hide_images() || reader_night_active();
}

static const char *reader_background_path(void) {
    return reader_night_active() ? "" : app_settings_book_background_path();
}

#if MOGO_READER_NIGHT_27
static bool reader_night_portrait(display_orientation_t orientation) {
    return orientation == DISPLAY_ORIENTATION_PORTRAIT || orientation == DISPLAY_ORIENTATION_INVERTED;
}

static bool reader_night_switch_visible(void) {
    // 开启仍看正文方向，而非临时竖屏面板；开启后任意方向都能关闭。
    // To enable, check the body orientation rather than the temporary portrait sheet; allow disabling in every orientation.
    return s_text && !book_is_epub_comic() &&
           (s_night_enabled || reader_night_portrait(s_orientation.locked));
}
#endif

static int reader_more_rows(void) {
#if MOGO_READER_NIGHT_27
    if (reader_night_switch_visible()) return 3;
#endif
    return 2;
}

static int reader_more_top(void) {
    return 804 - (reader_more_rows() - 3) * 96;
}

static EpdRect reader_more_rect(int index) {
    if (index < 0 || index >= reader_more_rows()) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){36, reader_more_top() + 112 + index * 96, 612, 88};
}
static int leaves(void) {
    if (s_view == TOC) return book_toc_pages(book_toc_visible_count(book_navigation_count()));
    int count = s_visible_count;
    int rows = s_view == BULK ? BOOK_BULK_ROWS : shelf_rows();
    return count ? 1 + (count - 1) / rows : 1;
}
static EpdRect shelf_header_action_rect(int action) { return (EpdRect){384 + action * 92, 56, 80, 80}; }
static EpdRect shelf_category_title_rect(void) { return (EpdRect){36, 56, 336, 80}; }
static EpdRect shelf_manage_rect(void) { return s_shelf_selecting?book_selection_rect(BOOK_SELECTION_SEARCH):shelf_header_action_rect(0); }
static EpdRect shelf_import_rect(void) { return s_shelf_selecting?book_selection_rect(BOOK_SELECTION_CANCEL):shelf_header_action_rect(1); }
static void draw_shelf_header_button(uint8_t *fb, EpdRect r, int action) {
    bool pressed = s_pressed_control == (action < 2 ? 114 + action : 118 + action);
    ui_fill_rect_fast(r,UI_GRAY_WHITE,fb);
    if(s_shelf_selecting)ui_draw_control_frame(fb,r,8,0x50);
    if(!action){
        ui_draw_icon(fb,r.x+r.width/2,r.y+r.height/2+(pressed?2:0),34,UI_ICON_SEARCH,0);
        if(s_initials[0]||s_query[0])epd_fill_circle(r.x+r.width-18,r.y+18,4,UI_GRAY_BLACK,fb);
    }
    else {
        const char *labels[] = {s_shelf_selecting ? "取消" : "选择", "管理"};
        int px = ui_text_effective_px(24);
        for (int i = 0; i < (s_shelf_selecting ? 1 : 2); ++i)
            px = ui_text_fit_px(px, r.width - 4, r.height - 8, labels[i]);
        ui_text_fixed_vc(fb, r.x + r.width/2, r.y + r.height/2 + (pressed ? 2 : 0),
                         px, labels[action-1], EPD_DRAW_ALIGN_CENTER, false);
    }
}
static EpdRect shelf_page_arrow_rect(int direction) {
    return direction < 0 ? (EpdRect){36, SHELF_PAGER_Y, 120, 50} : (EpdRect){528, SHELF_PAGER_Y, 120, 50};
}
static int shelf_pager_hit(int x, int y) {
    if (ui_rect_hit(shelf_page_arrow_rect(-1), x, y)) return UI_PAGER_PREVIOUS;
    if (ui_rect_hit(shelf_page_arrow_rect(1), x, y)) return UI_PAGER_NEXT;
    return UI_PAGER_NONE;
}
static void draw_shelf_pager(uint8_t *fb, int count, int page, int pages) {
    char label[64];
    snprintf(label, sizeof(label), ui_tr("%d本书 · %02d/%02d"), count, page + 1, pages);
    if(s_shelf_selecting){book_selection_pager_draw(fb,label,page,pages);return;}
    int pressed=s_shelf_key_mode&&s_shelf_key_pressed?
        (s_shelf_key_pressed<0?UI_PAGER_PREVIOUS:UI_PAGER_NEXT):UI_PAGER_NONE;
    if(s_pressed_control>=116&&s_pressed_control<=119)pressed=s_pressed_control-116;
    // 单一宽箭头只翻一页：左右各一枚，去掉首尾直达按钮。
    // One wide arrow per side flips a single page; first/last jumps are retired.
    if(!shelf_filter_active())
        ui_text_box(fb,(EpdRect){168,SHELF_PAGER_Y,348,50},21,label,EPD_DRAW_ALIGN_CENTER,false);
    for(int dir=-1;dir<=1;dir+=2){
        EpdRect r=shelf_page_arrow_rect(dir);
        const int action=dir<0?UI_PAGER_PREVIOUS:UI_PAGER_NEXT;
        const bool down=pressed==action;
        const bool enabled=dir<0?page>0:page+1<pages;
        const int cx=r.x+r.width/2+(down?dir*4:0),cy=r.y+r.height/2;
        const int size=down?44:38;
        ui_draw_icon(fb,cx,cy,size,dir<0?UI_ICON_CHEVRON_LEFT:UI_ICON_CHEVRON_RIGHT,
                     enabled?(down?0x40:UI_GRAY_BLACK):0xC0);
    }
}
// 只推分页小区；按压不重绘封面，翻页在下一轮输入后执行，可被切页打断。
// Update only the pager; presses do not redraw covers. Page work follows on the next input tick and is cancellable by navigation.
static app_redraw_t shelf_key_paint(app_ctx_t *ctx) {
    s_area=shelf_filter_active()?(EpdRect){0,SHELF_PAGER_Y,UI_LOCK_WIDTH,50}:(EpdRect){36,SHELF_PAGER_Y,612,50};
    ui_fill_rect_fast(s_area,UI_GRAY_WHITE,ctx->fb);
    draw_shelf_pager(ctx->fb,s_visible_count,ctx->leaf,leaves());
    draw_shelf_filter_pill(ctx->fb);
    s_shelf_key_paint_pending=true;
    return APP_REDRAW_AREA;
}
static bool shelf_main_key(app_ctx_t *ctx,int key,app_redraw_t *redraw) {
    if(s_view!=SHELF || s_clear_confirm || s_batch_confirm || s_initials_open)return false;
    if(key==UI_KEY_2){
        s_shelf_key_mode=!s_shelf_key_mode;s_shelf_key_delta=s_shelf_key_pressed=0;
        book_shelf_categories_menu_close(&s_shelf_categories);*redraw=shelf_key_paint(ctx);return true;
    }
    if(!s_shelf_key_mode || (key!=UI_KEY_1 && key!=UI_KEY_3))return false;
    int dir=key==UI_KEY_1?-1:1;
    s_shelf_key_pressed=dir;s_shelf_key_delta+=dir;
    if(s_shelf_key_delta>8)s_shelf_key_delta=8;
    if(s_shelf_key_delta< -8)s_shelf_key_delta= -8;
    s_shelf_key_until=ctx->now_ms+35;
    *redraw=shelf_key_paint(ctx);return true;
}
static app_redraw_t shelf_turn_page(app_ctx_t *ctx, int direction);
static void clean_filename(char *dst, size_t cap, const char *filename) {
    copy_text(dst, cap, filename);
    char *ext = strrchr(dst, '.');
    if (ext) *ext = 0;
    char *start = dst;
    while (*start == ' ' || *start == '\t') ++start;
    if (start != dst) memmove(dst, start, strlen(start) + 1);
    size_t len = strlen(dst);
    while (len && (dst[len - 1] == ' ' || dst[len - 1] == '\t')) dst[--len] = 0;
}

// 截断必须停在UTF8字符边界。/ Truncation must stop at a UTF8 character boundary.
static void copy_text(char* dst, size_t cap, const char* src) {
    src = ui_tr(src);
    if (!cap) return;
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n;
    }
    memcpy(dst, src, n);
    dst[n] = 0;
}
static void fit_text(char* text, int px, int width) {
    while (*text && ui_text_fixed_width_px(ui_text_effective_px(px), text) > width) {
        size_t n = strlen(text) - 1;
        while (n && ((unsigned char)text[n] & 0xc0) == 0x80) --n;
        text[n] = 0;
    }
}

static void fit_fixed_text(char* text, int px, int width) {
    while (*text && ui_text_fixed_width_px(px, text) > width) {
        size_t n = strlen(text) - 1;
        while (n && ((unsigned char)text[n] & 0xc0) == 0x80) --n;
        text[n] = 0;
    }
}

// 有标题时去掉章号，仅有章号时沿用原书编号。/ Strip numbering only when the book supplies a title.
static void reader_footer_strip_number(char *dst, size_t cap, const char *source) {
    char title[128];
    copy_text(title, sizeof(title), source ? source : "");
    const char *name = title;
    while (*name == ' ' || *name == '\t') ++name;
    const char *number = name;
    char *number_end = NULL;
    char *chapter_mark = !strncmp(name, "第", strlen("第")) ? strstr(name, "章") : NULL;
    if (chapter_mark && chapter_mark - name < 24) {
        number_end = chapter_mark + strlen("章");
        const char *after = number_end;
        for (;;) {
            after += strspn(after, " \t:-");
            if (!strncmp(after, "：", strlen("：")) || !strncmp(after, "、", strlen("、"))) after += strlen("：");
            else if (!strncmp(after, "·", strlen("·"))) after += strlen("·");
            else break;
        }
        name = after;
    }
    if (!*name || !strcmp(name, "本章") || !strcmp(name, "章节")) {
        if (number_end) {
            *number_end = 0;
            name = number;
        } else name = "未命名章节";
    }
    copy_text(dst, cap, name);
}
static void reader_footer_chapter_name(char *dst, size_t cap) {
    char source[128] = {0};
    const size_t chapter = s_reader_session.position.chapter;
    size_t toc = SIZE_MAX;
    const bool txt = book_navigation_txt_position(chapter, reader_page_offset(s_reader_session.position.page), &toc);
    if (!txt) toc = s_selected_toc;
    // 在核对目录映射前先确认标题已在内存，否则查询会触发整书扫描。
    // Check for a cached title before resolving its mapping, which could otherwise scan the book.
    const bool selected = toc != SIZE_MAX &&
        book_navigation_title_cached(toc, source, sizeof(source)) == ESP_OK && source[0] &&
        (txt || book_navigation_chapter(toc) == chapter);
    if (!selected) {
        if (s_chapter_heading_title[0]) copy_text(source, sizeof(source), s_chapter_heading_title);
        else if (book_chapter_title_cached(chapter, source, sizeof(source)) != ESP_OK) source[0] = 0;
    }
    reader_footer_strip_number(dst, cap, source);
}
static uint32_t chapter_end(void) {
    return s_reader_session.position.chapter + 1 < book_chapter_count()
        ? book_chapter_byte_offset(s_reader_session.position.chapter + 1) : book_total_bytes();
}
static size_t reader_page_offset(size_t page) {
    size_t off = book_layout_page_start_offset(page);
    if (s_jump_offset != SIZE_MAX && page == s_jump_page && s_jump_offset > off)
        off = s_jump_offset;
    return off;
}
static uint32_t reader_excerpt_slice(void) {
#ifdef ESP_PLATFORM
    if (s_reader_session.sliced) return s_reader_session.slice;
#endif
    return UINT32_MAX;
}
static void reader_excerpt_reposition(void) {
    const size_t page=s_reader_session.position.page;
    bool has_shadow=false;
#ifdef ESP_PLATFORM
    has_shadow=book_layout_slice_has_legacy_coordinates();
#endif
    reader_controller_excerpt_reposition(s_reader_session.position.chapter,reader_excerpt_slice(),page,reader_page_offset(page),has_shadow);
    s_excerpt_forward=false;
}
static void reader_excerpt_presented(bool body_ok, bool body_updated) {
    if (body_ok && body_updated) {
        const size_t page=s_reader_session.position.page;
        reader_controller_excerpt_observe(&s_reader_session,reader_excerpt_slice(),page,reader_page_offset(page),s_excerpt_forward);
    }
    s_excerpt_forward=false;
}
static unsigned percent(size_t page) {
    uint32_t total = book_total_bytes();
    if (!total) return 0;
#ifdef ESP_PLATFORM
    uint32_t slice,slices,begin,end;
    if (book_layout_slice_info(&slice,&slices,NULL) && book_layout_slice_bytes(&begin,&end))
        return reader_controller_slice_percent(total,book_chapter_byte_offset(s_reader_session.position.chapter),
            chapter_end(),begin,end,page,book_layout_page_count(),slice+1==slices);
#endif
    if (s_reader_session.position.chapter + 1 == book_chapter_count() && page + 1 == book_layout_page_count()) return 100;
    uint32_t off = book_position_bytes(book_chapter_byte_offset(s_reader_session.position.chapter), chapter_end(),
                                       reader_page_offset(page), s_text_len);
    return (unsigned)((uint64_t)off * 100 / total);
}
static int layout_name(uint8_t* fb, const char* name, int y, bool draw);
static EpdRect manage_panel(void) {
    int height = layout_name(NULL, s_managed.name, 0, false) + 563;
    return (EpdRect){UI_MARGIN - 16, 190 + (876 - height) / 2, ui_content_width() + 32, height};
}
static EpdRect manage_rect(int index, int count) {
    EpdRect panel = manage_panel();
    return ui_row_rect(index, count, panel.y + panel.height - 94, 76);
}
static size_t selected_count(void) {
    return book_shelf_selected_count(s_shelf, s_count);
}
static void clear_selection(void) {
    book_shelf_clear_selection(s_shelf, s_count);
}
static void toggle_selection(int index) {
    book_shelf_toggle_selection(s_shelf, s_visible_count, index);
}
static void select_page(int page) {
    book_shelf_select_page(s_shelf, s_visible_count, page, BOOK_BULK_ROWS);
}
static book_shelf_sort_t shelf_next_sort_mode(book_shelf_sort_t mode) {
    if (mode == BOOK_SHELF_SORT_RECENT) return BOOK_SHELF_SORT_ADDED;
    if (mode == BOOK_SHELF_SORT_ADDED) return BOOK_SHELF_SORT_NAME;
    return BOOK_SHELF_SORT_RECENT;
}
static const char *shelf_sort_label(book_shelf_sort_t mode) {
    if (mode == BOOK_SHELF_SORT_RECENT) return "按最近阅读";
    if (mode == BOOK_SHELF_SORT_ADDED) return "按最近添加";
    return "按名称";
}
static EpdRect manage_back_rect(void) { return (EpdRect){36, 92, 44, 44}; }
static EpdRect bulk_back_rect(void) { return (EpdRect){26, 82, 64, 64}; }
static EpdRect bulk_top_rect(int id) { return (EpdRect){512 + id * 68, 78, 68, 68}; }
static EpdRect bulk_filter_rect(int id) { return id == 0 ? (EpdRect){36, 154, 174, 58} : (EpdRect){224, 154, 212, 58}; }
static bool bulk_page_all_selected(int leaf) {
    int start = leaf * BOOK_BULK_ROWS;
    if (start >= s_visible_count) return false;
    int end = start + BOOK_BULK_ROWS;
    if (end > s_visible_count) end = s_visible_count;
    for (int i = start; i < end; ++i) if (!s_shelf[i].selected) return false;
    return true;
}
static bool bulk_toggle_is_clear(int leaf) {
    return selected_count() > 0 && (!s_visible_count || bulk_page_all_selected(leaf));
}
static EpdRect bulk_clear_sel_rect(void) { return (EpdRect){444, 154, 78, 58}; }
static EpdRect bulk_select_page_rect(int leaf) {
    return selected_count() > 0 && !bulk_toggle_is_clear(leaf)
        ? (EpdRect){526, 154, 122, 58} : (EpdRect){516, 154, 132, 58};
}
static bool shelf_filter_active(void) {
    return s_initials[0] != 0 || s_query[0] != 0;
}
static void shelf_filter_label(char *out, size_t cap) {
    if (s_initials[0]) snprintf(out, cap, ui_tr("首字母：%s"), s_initials);
    else if (s_query[0]) snprintf(out, cap, ui_tr("搜索：“%s”"), s_query);
    else if (cap) out[0] = 0;
}
static EpdRect shelf_filter_pill_rect(void) {
    if (!shelf_filter_active()) return (EpdRect){0};
    char label[128];
    shelf_filter_label(label, sizeof(label));
    const int max_w = 360;
    int px = ui_text_fit_px(ui_text_effective_px(20), max_w - 72, 34, label);
    int w = ui_text_fixed_width_px(px, label) + 72;
    if (w < 160) w = 160;
    if (w > max_w) w = max_w;
    return (EpdRect){(UI_LOCK_WIDTH - w) / 2, SHELF_PAGER_Y, w, 50};
}
static EpdRect shelf_filter_clear_rect(void) {
    EpdRect pill = shelf_filter_pill_rect();
    if (!pill.width) return (EpdRect){0};
    return (EpdRect){pill.x + pill.width - 50, pill.y, 50, 50};
}
static void draw_shelf_filter_pill(uint8_t *fb) {
    if (!shelf_filter_active()) return;
    EpdRect pill = shelf_filter_pill_rect();
    if (!pill.width) return;
    ui_fill_round_rect(fb, pill, 25, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, pill, 25, UI_GRAY_BLACK);
    char label[128];
    shelf_filter_label(label, sizeof(label));
    int px = ui_text_fit_px(ui_text_effective_px(19), pill.width - 72, 34, label);
    fit_fixed_text(label, px, pill.width - 72);
    ui_text_fixed_vc(fb, pill.x + 20, pill.y + pill.height / 2, px, label, EPD_DRAW_ALIGN_LEFT, false);
    ui_text_fixed_vc(fb, pill.x + pill.width - 25, pill.y + pill.height / 2, 24, "×", EPD_DRAW_ALIGN_CENTER, false);
}
static EpdRect bulk_search_pill_rect(void) {
    if (!shelf_filter_active()) return (EpdRect){0};
    char label[128];
    shelf_filter_label(label, sizeof(label));
    int max_w = s_batch_message[0] ? 336 : 612;
    int px = ui_text_fit_px(ui_text_effective_px(19), max_w - 64, 34, label);
    int w = ui_text_fixed_width_px(px, label) + 64;
    if (w < 160) w = 160;
    if (w > max_w) w = max_w;
    return (EpdRect){36, 228, w, 40};
}
static EpdRect bulk_search_clear_rect(void) {
    EpdRect pill = bulk_search_pill_rect();
    if (!pill.width) return (EpdRect){0};
    return (EpdRect){pill.x + pill.width - 52, 220, 56, 54};
}
static EpdRect bulk_action_rect(int id) { return (EpdRect){36 + id * 153, 1094, 153, 104}; }
static EpdRect bulk_confirm_sheet_rect(void) { return (EpdRect){24, 836, 636, 356}; }
static EpdRect bulk_confirm_btn_rect(int id) { return (EpdRect){56 + id * 298, 1076, 274, 78}; }
static EpdRect search_rect(int id) {
    if (id < 40) {
        int width = (ui_content_width() - 54) / 10;
        return (EpdRect){UI_MARGIN + id % 10 * (width + 6), 388 + id / 10 * 100, width, 88};
    }
    if (id < 43) return ui_row_rect(id - 40, 3, 808, 80);
    return ui_bar_rect(id - 43, 2);
}

static void shelf_initials_close(void) {
    s_initials_open = false;
    s_initials_pressed = UI_SHELF_INITIALS_NONE;
}
static ui_shelf_initials_view_t shelf_initials_view(void) {
    return (ui_shelf_initials_view_t){
        .prefix = s_initials,
        .query = s_query,
        .match_count = s_visible_count,
        .avail_mask = s_initials_avail,
        .pressed = s_initials_pressed,
    };
}
static void search_begin(void) {
    shelf_initials_close();
    s_search_parent = s_view;
    if (s_view == CATEGORIES) {
        memcpy(s_search_draft, s_category_ui.query, sizeof(s_search_draft));
    } else if (s_initials[0]) {
        memset(s_search_draft, 0, sizeof(s_search_draft));
        snprintf(s_search_draft, sizeof(s_search_draft), "%s", s_initials);
    } else {
        memcpy(s_search_draft, s_query, sizeof(s_search_draft));
    }
    ui_text_edit_init(&s_search_input, s_search_draft, sizeof(s_search_draft));
    ui_keyboard_begin(&s_search_input, false);
    s_view = SEARCH;
}
static void refresh_search_matches(void) {
    const book_shelf_query_t query = shelf_query();
    uint32_t avail = 0;
    for (int i = 0; i < s_count; ++i) {
        const bool in_scope = book_shelf_scope_matches(&query, &s_shelf[i]);
        if (s_initials[0]) {
            uint32_t next_mask = 0;
            s_shelf[i].search_match = book_search_initials_prefix(s_shelf[i].name, s_initials, &next_mask);
            if (in_scope && s_shelf[i].search_match) avail |= next_mask;
        } else {
            s_shelf[i].search_match = book_search_match(s_shelf[i].name, s_query);
            if (in_scope) {
                uint32_t first_mask = 0;
                if (book_search_initials_prefix(s_shelf[i].name, "", &first_mask)) avail |= first_mask;
            }
        }
    }
    s_initials_avail = avail;
}
static void shelf_initials_open(app_ctx_t *ctx) {
    (void)ctx;
    book_shelf_categories_menu_close(&s_shelf_categories);
    s_shelf_key_mode = false;
    s_shelf_key_delta = s_shelf_key_pressed = 0;
    s_initials_open = true;
    s_initials_pressed = UI_SHELF_INITIALS_NONE;
    refresh_search_matches();
}
static void shelf_initials_clear(app_ctx_t *ctx) {
    s_initials[0] = 0;
    s_query[0] = 0;
    refresh_search_matches();
    if (!s_shelf_selecting) clear_selection();
    s_batch_message[0] = 0;
    sort_shelf(ctx);
}
static app_redraw_t shelf_initials_apply_control(app_ctx_t *ctx, int control) {
    if (control == UI_SHELF_INITIALS_CLOSE) {
        shelf_initials_close();
        return APP_REDRAW_PAGE;
    }
    if (control == UI_SHELF_INITIALS_KEYBOARD) {
        search_begin();
        return APP_REDRAW_PAGE;
    }
    if (control == UI_SHELF_INITIALS_CLEAR) {
        if (!shelf_filter_active()) return APP_REDRAW_NONE;
        shelf_initials_clear(ctx);
        return APP_REDRAW_PAGE;
    }
    if (control == UI_SHELF_INITIALS_BACKSPACE) {
        if (s_initials[0]) {
            size_t len = strlen(s_initials);
            if (len) s_initials[len - 1] = 0;
            refresh_search_matches();
            if (!s_shelf_selecting) clear_selection();
            s_batch_message[0] = 0;
            sort_shelf(ctx);
            return APP_REDRAW_PAGE;
        }
        if (s_query[0]) {
            shelf_initials_clear(ctx);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (control >= 0 && control <= UI_SHELF_INITIALS_OTHER) {
        if (!(s_initials_avail & (UINT32_C(1) << (unsigned)control))) return APP_REDRAW_NONE;
        size_t len = strlen(s_initials);
        if (len + 1 >= sizeof(s_initials)) return APP_REDRAW_NONE;
        s_initials[len] = control < 26 ? (char)('A' + control) : '#';
        s_initials[len + 1] = 0;
        s_query[0] = 0;
        refresh_search_matches();
        if (!s_shelf_selecting) clear_selection();
        s_batch_message[0] = 0;
        sort_shelf(ctx);
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static void search_finish(app_ctx_t* ctx, bool apply) {
    ui_keyboard_end();
    s_view = s_search_parent;
    if (apply) {
        if(s_view==CATEGORIES){memcpy(s_category_ui.query,s_search_draft,sizeof(s_query));s_category_ui.review=false;s_category_ui.page=0;}
        else {
            s_initials[0] = 0;
            memcpy(s_query, s_search_draft, sizeof(s_query));
            refresh_search_matches();
            if(!s_shelf_selecting)clear_selection();
            sort_shelf(ctx);
        }
        s_batch_message[0] = 0;
    }
    memset(s_search_draft, 0, sizeof(s_search_draft));
    ui_text_edit_init(&s_search_input, s_search_draft, sizeof(s_search_draft));
}

static const delete_retry_t *delete_retry_find(const char *path) {
    return book_shelf_retry_find(s_delete_retries, path);
}
static void pending_discard(const char *path) {
    reader_progress_discard(path);
    s_checkpoint.failed = reader_progress_dirty();
}
static void pending_drop_invalidated(void) {
    if (reader_progress_drop_invalidated()) s_checkpoint.failed = reader_progress_dirty();
}
static void retry_progress(void) {
    reader_controller_retry_progress(&s_checkpoint,s_reader_session.book.path,s_text!=NULL,save_progress);
}

bool app_book_flush_for_sync(void) {
    pending_drop_invalidated(); retry_progress(); return !s_checkpoint.failed;
}

/* ---- 管理详情 / Management details ---- */
static int layout_name(uint8_t* fb, const char* name, int y, bool draw) {
    const char* at = name;
    while (*at) {
        char line[256];
        size_t used = 0;
        while (at[used]) {
            unsigned char first = (unsigned char)at[used];
            size_t n = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
            size_t remain = strlen(at + used);
            if (n > remain) n = 1;
            if (used + n >= sizeof(line)) break;
            memcpy(line + used, at + used, n);
            line[used + n] = 0;
            if (ttf_text_width_px(UI_PX_CAPTION, line) > ui_content_width() && used) break;
            used += n;
        }
        if (!used) break;
        line[used] = 0;
        if (draw) ui_text(fb, UI_MARGIN, y, UI_PX_CAPTION, line, EPD_DRAW_ALIGN_LEFT, false);
        y += 36;
        at += used;
    }
    return y;
}
static int draw_wrapped_name(uint8_t* fb, const char* name, int y) {
    return layout_name(fb, name, y, true);
}
static void draw_manage(uint8_t* fb) {
    EpdRect panel = manage_panel();
    ui_fill_round_rect(fb, panel, UI_BTN_RADIUS, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, panel, UI_BTN_RADIUS, UI_GRAY_BLACK);
    ui_text(fb, UI_MARGIN, panel.y + 18, UI_PX_BODY,
            s_clear_confirm ? (s_delete_confirm ? "确认删除文件？" : "确认清除进度？") : "图书详情", EPD_DRAW_ALIGN_LEFT, false);
    int y = draw_wrapped_name(fb, s_managed.name, panel.y + 74) + 12;
    char info[96];
    snprintf(info, sizeof(info), "%s · %s · %.2f MB", s_managed.is_flash ? ui_tr("内置存储") : ui_tr("TF 卡"),
             strrchr(s_managed.name, '.') ? strrchr(s_managed.name, '.') + 1 : "", s_managed.size / 1048576.0);
    ui_text(fb, UI_MARGIN, y, UI_PX_CAPTION, info, EPD_DRAW_ALIGN_LEFT, false);
    snprintf(info, sizeof(info), s_managed.has_progress ? ui_tr("阅读进度 %u%%") : ui_tr("尚无阅读进度"), s_managed.pct);
    ui_text(fb, UI_MARGIN, y + 44, UI_PX_CAPTION, info, EPD_DRAW_ALIGN_LEFT, false);
    ui_text(fb, UI_MARGIN, y + 88, UI_PX_CAPTION,
            s_managed.is_flash ? "/flash/books" : !strncmp(s_managed.path, "/sdcard/book/", 13) ? "/sdcard/book" : app_settings_books_dir(),
            EPD_DRAW_ALIGN_LEFT, false);
    if (s_manage_message[0]) ui_text(fb, UI_MARGIN, panel.y + panel.height - 334, UI_PX_CAPTION, s_manage_message, EPD_DRAW_ALIGN_LEFT, false);
    if (s_clear_confirm) {
        ui_text(fb, UI_MARGIN, panel.y + panel.height - 142, UI_PX_CAPTION, s_delete_confirm ? "删除后文件无法恢复" : "仅清阅读进度，保留图书文件", EPD_DRAW_ALIGN_LEFT, false);
        draw_control(fb, manage_rect(0, 2), "取消", 300);
        draw_control(fb, manage_rect(1, 2), s_delete_confirm ? "确认删除" : "确认清除", 301);
    } else if (s_file_removed) {
        draw_control(fb, manage_rect(0, 2), "关闭", 400);
        draw_control(fb, manage_rect(1, 2), "重试清理", 403);
    } else {
        char category_label[128];
        snprintf(category_label,sizeof(category_label),ui_tr("分类：%s"),s_managed.category_id==BOOK_FOLDER_EXTERNAL?ui_tr("不在 TF books 内"):shelf_category_name(book_shelf_categories_index(&s_shelf_categories,s_managed.category_id)));
        fit_text(category_label,20,ui_content_width()-24);
        draw_control(fb, (EpdRect){UI_MARGIN, panel.y + panel.height - 258, ui_content_width(), 58}, category_label, 407);
        draw_control(fb, (EpdRect){UI_MARGIN, panel.y + panel.height - 190, ui_content_width(), 68}, "前往文件管理重命名", 404);
        draw_control(fb, manage_rect(0, 4), "关闭", 400);
        draw_control(fb, manage_rect(1, 4), s_managed.favorite ? "取消收藏" : "收藏", 406);
        draw_control(fb, manage_rect(2, 4), "清进度", 401);
        draw_control(fb, manage_rect(3, 4), "删除文件", 402);
    }
}

static void editor_start(void) {
    free(s_editor_cover);
    bool pending = false;
    s_editor_cover = load_cover_gray(s_managed.path, s_managed.name, "", false, &pending);
    copy_text(s_editor_title, sizeof(s_editor_title), s_managed.name);
    ui_text_edit_init(&s_editor_input, s_editor_title, sizeof(s_editor_title));
    s_editor_notice[0] = 0;
    ui_keyboard_begin(&s_editor_input, false);
    s_view = EDIT;
}



static void draw_editor(uint8_t* fb) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, UI_LOCK_WIDTH / 2, 107, 31, "编辑书籍", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_vc(fb, 646, 107, 26, "完成", EPD_DRAW_ALIGN_RIGHT, false);
    ui_hairline(fb, 133, 36, 612, UI_GRAY_LIGHT);
    EpdRect cover = {36, 175, 112, 152};
    ui_fill_rect_fast(cover, UI_GRAY_LIGHT, fb);
    if (s_editor_cover) {
        const uint8_t contrast = app_settings_system_contrast();
        const image_gray_axis_t xs = image_gray_axis(BOOK_COVER_W, cover.width);
        const image_gray_axis_t ys = image_gray_axis(BOOK_COVER_H, cover.height);
        for (int y = 0; y < cover.height; ++y) {
            const image_gray_row_t row = image_gray_row(s_editor_cover, BOOK_COVER_W, ys, y);
            for (int x = 0; x < cover.width; ++x) {
                const uint8_t tone = ui_image_cover_tone(image_gray_sample(row, xs, x), contrast);
                epd_draw_pixel(cover.x + x, cover.y + y,
                    ui_image_dither_gray(tone, cover.x + x, cover.y + y), fb);
            }
        }
    } else {
        char title[80]; copy_text(title, sizeof(title), s_managed.name);
        fit_text(title, 22, cover.width - 16);
        ui_text_vc(fb, cover.x + cover.width / 2, cover.y + cover.height / 2, 22, title, EPD_DRAW_ALIGN_CENTER, false);
    }
    ui_draw_round_rect(fb, cover, 0, UI_GRAY_BLACK);
    char title[128]; copy_text(title, sizeof(title), s_managed.name);
    fit_text(title, 30, 460);
    ui_text(fb, 174, 192, 30, title, EPD_DRAW_ALIGN_LEFT, false);
    ui_text(fb, 174, 244, 22, "只修改书架显示名称", EPD_DRAW_ALIGN_LEFT, false);
    ui_hairline(fb, 356, 36, 612, UI_GRAY_LIGHT);
    ui_text(fb, 36, 378, 24, "书名", EPD_DRAW_ALIGN_LEFT, false);
    EpdRect field = {36, 424, 612, 83};
    ui_text_input_draw(fb, &s_editor_input, field, 31, false, NULL);
    if (s_editor_notice[0]) ui_text_fixed_vc(fb, 36, 530, 22, s_editor_notice, EPD_DRAW_ALIGN_LEFT, false);
    ui_keyboard_draw(fb, 560);
}
static void draw_search(uint8_t* fb) {
    ui_clear_page(fb); ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 34, "搜索图书", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_vc(fb, 646, 107, 25, "应用", EPD_DRAW_ALIGN_RIGHT, false);
    ui_text_input_draw(fb, &s_search_input, (EpdRect){UI_MARGIN, 200, ui_content_width(), 88}, UI_PX_BODY, false, NULL);
    ui_text_fixed_vc(fb, 36, 337, 23, "可输入中文、完整拼音、首字母或英文", EPD_DRAW_ALIGN_LEFT, false);
    ui_draw_button(fb, (EpdRect){36, 392, 180, 66}, "清空", false);
    ui_keyboard_draw(fb, 560);
}
static void bulk_tint_text(uint8_t *fb, EpdRect r, uint8_t gray) {
    int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.x + r.width > UI_LOCK_WIDTH ? UI_LOCK_WIDTH : r.x + r.width;
    int y1 = r.y + r.height > UI_LOCK_HEIGHT ? UI_LOCK_HEIGHT : r.y + r.height;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (ui_read_pixel(fb, x, y) < 9) epd_draw_pixel(x, y, gray, fb);
}
static void bulk_format_ext(const char *path, char *out, size_t cap) {
    const char *dot = path ? strrchr(path, '.') : NULL;
    if (!dot || !dot[1] || strchr(dot, '/')) { copy_text(out, cap, ""); return; }
    size_t i = 0;
    for (const char *p = dot + 1; *p && i + 1 < cap; ++p) {
        char c = *p;
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        out[i++] = c;
    }
    out[i] = 0;
}
static void bulk_format_size(uint32_t bytes, char *out, size_t cap) {
    if (bytes >= 1048576u) snprintf(out, cap, "%.1f MB", bytes / 1048576.0);
    else if (bytes >= 1024u) snprintf(out, cap, "%u KB", (unsigned)((bytes + 512u) / 1024u));
    else snprintf(out, cap, "<1 KB");
}
static void draw_batch_confirmation(uint8_t* fb) {
    if (!s_batch_confirm) return;
    EpdRect sheet = bulk_confirm_sheet_rect();
    ui_fill_round_rect(fb, sheet, 26, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, sheet, 26, UI_GRAY_BLACK);
    ui_fill_round_rect(fb, (EpdRect){sheet.x + (sheet.width - 56) / 2, sheet.y + 22, 56, 5}, 2, 0x90);
    char title[96];
    const char *fmt = s_batch_kind == BATCH_DELETE ? "删除所选 %u 本图书？" :
                      s_batch_kind == BATCH_CLEAR ? "清除 %u 本阅读进度？" : "移出书架 %u 本图书？";
    const char *note = s_batch_kind == BATCH_DELETE ? "删除后文件无法恢复，失败项可重试" :
                       s_batch_kind == BATCH_CLEAR ? "仅清阅读进度，所有文件保留" :
                       "只移出书架，文件与阅读进度都保留";
    const char *cta = s_batch_kind == BATCH_DELETE ? "确认删除" :
                      s_batch_kind == BATCH_CLEAR ? "确认清除" : "确认移出";
    snprintf(title, sizeof(title), ui_tr(fmt), (unsigned)selected_count());
    int title_px = ui_text_fit_px(ui_text_effective_px(28), sheet.width - 64, 44, title);
    ui_text_fixed_vc(fb, sheet.x + sheet.width / 2, sheet.y + 84, title_px, title, EPD_DRAW_ALIGN_CENTER, false);
    int note_px = ui_text_fit_px(ui_text_effective_px(20), sheet.width - 64, 38, note);
    EpdRect note_box = {sheet.x + 32, sheet.y + 124, sheet.width - 64, 40};
    ui_text_fixed_vc(fb, sheet.x + sheet.width / 2, note_box.y + note_box.height / 2, note_px, note, EPD_DRAW_ALIGN_CENTER, false);
    bulk_tint_text(fb, note_box, 0x60);
    EpdRect cancel = bulk_confirm_btn_rect(0);
    EpdRect confirm = bulk_confirm_btn_rect(1);
    int btn_px = ui_text_fit_px(ui_text_effective_px(25), cancel.width - 24, cancel.height - 16, "取消");
    btn_px = ui_text_fit_px(btn_px, confirm.width - 24, confirm.height - 16, cta);
    ui_fill_round_rect(fb, cancel, 16, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, cancel, 16, UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, cancel.x + cancel.width / 2, cancel.y + cancel.height / 2 + (s_pressed_control == 600 ? 2 : 0),
                     btn_px, "取消", EPD_DRAW_ALIGN_CENTER, false);
    ui_fill_round_rect(fb, confirm, 16, UI_GRAY_BLACK);
    ui_text_fixed_vc(fb, confirm.x + confirm.width / 2, confirm.y + confirm.height / 2 + (s_pressed_control == 601 ? 2 : 0),
                     btn_px, cta, EPD_DRAW_ALIGN_CENTER, true);
}

static void draw_bulk(uint8_t* fb, int leaf) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    const size_t sel = selected_count();
    char heading[64];
    if (sel > 0) snprintf(heading, sizeof(heading), ui_tr("已选 %u 本"), (unsigned)sel);
    else copy_text(heading, sizeof(heading), "管理书架");
    int head_px = ui_text_fit_px(ui_text_effective_px(32), 392, 56, heading);
    ui_text_fixed_vc(fb, 108, 114, head_px, heading, EPD_DRAW_ALIGN_LEFT, false);
    EpdRect search_btn = bulk_top_rect(0), rescan_btn = bulk_top_rect(1);
    ui_draw_icon(fb, search_btn.x + search_btn.width / 2,
                 search_btn.y + search_btn.height / 2 + (s_pressed_control == 718 ? 2 : 0),
                 32, UI_ICON_SEARCH, UI_GRAY_BLACK);
    if (shelf_filter_active()) epd_fill_circle(search_btn.x + search_btn.width - 15, search_btn.y + 15, 4, UI_GRAY_BLACK, fb);
    ui_draw_icon(fb, rescan_btn.x + rescan_btn.width / 2,
                 rescan_btn.y + rescan_btn.height / 2 + (s_pressed_control == 719 ? 2 : 0),
                 30, UI_ICON_REFRESH_CW, UI_GRAY_BLACK);

    // 轻量筛选与快选条（无重框，底边 2px 分隔线）。/ Lightweight filter and quick-select strip with a 2px bottom rule.
    const book_shelf_query_t query = shelf_query();
    const book_shelf_sort_t sort_mode = book_shelf_query_sort_mode(&query);
    const char *src_label = s_filter == 0 ? "全部来源" : s_filter == 1 ? "TF 卡" : "内置";
    const char *sort_label = shelf_sort_label(sort_mode);
    EpdRect f0 = bulk_filter_rect(0), f1 = bulk_filter_rect(1);
    int strip_px = ui_text_effective_px(21);
    strip_px = ui_text_fit_px(strip_px, f0.width - 28, 40, src_label);
    strip_px = ui_text_fit_px(strip_px, f1.width - 28, 40, sort_label);
    const int strip_cy = f0.y + f0.height / 2;
    ui_text_fixed_vc(fb, f0.x, strip_cy + (s_pressed_control == 110 ? 2 : 0), strip_px, src_label, EPD_DRAW_ALIGN_LEFT, false);
    int w0 = ui_text_fixed_width_px(strip_px, src_label);
    if (w0 > f0.width - 28) w0 = f0.width - 28;
    ui_draw_icon(fb, f0.x + w0 + 14, strip_cy + (s_pressed_control == 110 ? 2 : 0), 20, UI_ICON_CHEVRON_DOWN, 0x40);
    ui_fill_rect_fast((EpdRect){216, strip_cy - 10, 1, 20}, 0xb0, fb);
    ui_text_fixed_vc(fb, f1.x, strip_cy + (s_pressed_control == 111 ? 2 : 0), strip_px, sort_label, EPD_DRAW_ALIGN_LEFT, false);
    int w1 = ui_text_fixed_width_px(strip_px, sort_label);
    if (w1 > f1.width - 28) w1 = f1.width - 28;
    ui_draw_icon(fb, f1.x + w1 + 14, strip_cy + (s_pressed_control == 111 ? 2 : 0), 20, UI_ICON_CHEVRON_DOWN, 0x40);

    const bool toggle_clear = bulk_toggle_is_clear(leaf);
    if (sel > 0 && !toggle_clear) {
        EpdRect clr = bulk_clear_sel_rect();
        int clr_px = ui_text_fit_px(strip_px, clr.width - 4, 40, "清空");
        ui_text_fixed_vc(fb, clr.x + clr.width, strip_cy + (s_pressed_control == 112 ? 2 : 0), clr_px, "清空", EPD_DRAW_ALIGN_RIGHT, false);
        bulk_tint_text(fb, clr, 0x60);
    }
    EpdRect sel_btn = bulk_select_page_rect(leaf);
    const char *sel_label = toggle_clear ? "清空已选" : "本页全选";
    int sel_px = ui_text_fit_px(strip_px, sel_btn.width - 4, 40, sel_label);
    ui_text_fixed_vc(fb, sel_btn.x + sel_btn.width, strip_cy + (s_pressed_control == 113 ? 2 : 0),
                     sel_px, sel_label, EPD_DRAW_ALIGN_RIGHT, false);
    if (!toggle_clear && !s_visible_count) bulk_tint_text(fb, sel_btn, 0x90);
    ui_fill_rect_fast((EpdRect){36, 216, 612, 2}, UI_GRAY_BLACK, fb);

    // 可选轻条带：搜索词胶囊（可点 × 一键清除）与结果提示。/ Optional strip for active search pill and feedback notice.
    if (bulk_has_substrip()) {
        int notice_x = 36, notice_w = 612;
        if (shelf_filter_active()) {
            EpdRect pill = bulk_search_pill_rect();
            ui_fill_round_rect(fb, pill, 20, UI_GRAY_WHITE);
            ui_draw_control_frame(fb, pill, 20, UI_GRAY_BLACK);
            char qlabel[128];
            shelf_filter_label(qlabel, sizeof(qlabel));
            int qpx = ui_text_fit_px(ui_text_effective_px(19), pill.width - 64, 34, qlabel);
            fit_fixed_text(qlabel, qpx, pill.width - 64);
            ui_text_fixed_vc(fb, pill.x + 16, pill.y + pill.height / 2, qpx, qlabel, EPD_DRAW_ALIGN_LEFT, false);
            ui_text_fixed_vc(fb, pill.x + pill.width - 22, pill.y + pill.height / 2, 22, "×", EPD_DRAW_ALIGN_CENTER, false);
            notice_x = pill.x + pill.width + 14;
            notice_w = 648 - notice_x;
        }
        if (s_batch_message[0] && notice_w >= 80) {
            char msg[sizeof(s_batch_message)];
            copy_text(msg, sizeof(msg), s_batch_message);
            int mpx = ui_text_fit_px(ui_text_effective_px(19), notice_w, 36, msg);
            fit_fixed_text(msg, mpx, notice_w);
            ui_text_fixed_vc(fb, notice_x, 248, mpx, msg, EPD_DRAW_ALIGN_LEFT, false);
        }
    }

    // 7 行极简无框细分隔线清单；选中用左黑竖条 + 实心黑勾选框，不铺整行灰底。
    // Frameless 7-row editorial list; selection uses a left black accent bar + solid check without gray fills.
    const int page_start = leaf * BOOK_BULK_ROWS;
    int page_items = s_visible_count > page_start ? s_visible_count - page_start : 0;
    if (page_items > BOOK_BULK_ROWS) page_items = BOOK_BULK_ROWS;
    for (int row = 0; row < page_items; ++row) {
        const int index = page_start + row;
        const shelf_entry_t *item = &s_shelf[index];
        const EpdRect r = row_rect(row);
        const bool selected = item->selected;
        if (selected) ui_fill_round_rect(fb, (EpdRect){r.x, r.y + 16, 5, r.height - 32}, 2, UI_GRAY_BLACK);
        const EpdRect check = {r.x + 18, r.y + (r.height - 36) / 2, 36, 36};
        if (selected) {
            ui_fill_round_rect(fb, check, 8, UI_GRAY_BLACK);
            ui_draw_icon(fb, check.x + 18, check.y + 18, 22, UI_ICON_CHECK, UI_GRAY_WHITE);
        } else {
            ui_fill_round_rect(fb, check, 8, UI_GRAY_WHITE);
            ui_draw_control_frame(fb, check, 8, 0x80);
        }

        // 右侧进度标注。/ Right-aligned reading progress label.
        char prog[24];
        if (item->removed) copy_text(prog, sizeof(prog), "待清理");
        else if (item->has_progress) snprintf(prog, sizeof(prog), "%u%%", (unsigned)item->pct);
        else copy_text(prog, sizeof(prog), "未读");
        int prog_px = ui_text_fit_px(ui_text_effective_px(21), 84, 34, prog);
        EpdRect prog_box = {r.x + r.width - 90, r.y + (r.height - 36) / 2, 88, 36};
        ui_text_fixed_vc(fb, r.x + r.width - 4, r.y + r.height / 2, prog_px, prog, EPD_DRAW_ALIGN_RIGHT, false);
        if (!item->removed && !item->has_progress) bulk_tint_text(fb, prog_box, 0x80);

        // 主行书名 + 收藏标记。/ Main title line with optional favorite bookmark icon.
        const int text_x = r.x + 72;
        const int text_w = r.width - 172;
        const int title_w = item->favorite ? text_w - 26 : text_w;
        char title[128];
        copy_text(title, sizeof(title), item->name);
        int title_px = ui_text_effective_px(25);
        if (title_px > r.height * 38 / 100) title_px = r.height * 38 / 100;
        fit_fixed_text(title, title_px, title_w);
        const int title_cy = r.y + r.height * 35 / 100;
        ui_text_fixed_vc(fb, text_x, title_cy, title_px, title, EPD_DRAW_ALIGN_LEFT, false);
        if (item->favorite) {
            int tw = ui_text_fixed_width_px(title_px, title);
            if (tw > title_w) tw = title_w;
            ui_draw_icon(fb, text_x + tw + 14, title_cy, 18, UI_ICON_BOOKMARK_CHECK, UI_GRAY_BLACK);
        }

        // 副行元数据：格式 · 大小 · 来源 [· 分类]。/ Secondary metadata: format, size, source and optional folder.
        char detail[128];
        if (item->removed) {
            copy_text(detail, sizeof(detail), "文件已删 · 待清进度");
        } else {
            char ext[12], size_s[20];
            bulk_format_ext(item->path, ext, sizeof(ext));
            bulk_format_size(item->size, size_s, sizeof(size_s));
            const char *src = item->is_flash ? ui_tr("内置") : ui_tr("TF 卡");
            const char *cat = NULL;
            if (!item->is_flash && item->category_id != 0 && item->category_id != BOOK_FOLDER_EXTERNAL) {
                int cidx = book_shelf_categories_index(&s_shelf_categories, item->category_id);
                if (cidx >= 2) cat = shelf_category_name(cidx);
            }
            if (ext[0] && cat && cat[0]) snprintf(detail, sizeof(detail), "%s · %s · %s · %s", ext, size_s, src, cat);
            else if (ext[0]) snprintf(detail, sizeof(detail), "%s · %s · %s", ext, size_s, src);
            else if (cat && cat[0]) snprintf(detail, sizeof(detail), "%s · %s · %s", size_s, src, cat);
            else snprintf(detail, sizeof(detail), "%s · %s", size_s, src);
        }
        int meta_px = ui_text_effective_px(18);
        if (meta_px > r.height * 26 / 100) meta_px = r.height * 26 / 100;
        fit_fixed_text(detail, meta_px, text_w);
        const int meta_cy = r.y + r.height * 71 / 100;
        ui_text_fixed_vc(fb, text_x, meta_cy, meta_px, detail, EPD_DRAW_ALIGN_LEFT, false);
        if (!item->removed) bulk_tint_text(fb, (EpdRect){text_x, meta_cy - meta_px / 2 - 4, text_w, meta_px + 8}, 0x60);

        if (row + 1 < page_items) ui_hairline(fb, r.y + r.height - 1, 36, 612, 0xd0);
    }
    if (!s_visible_count) {
        const char *empty = s_message[0] ? s_message : "当前筛选没有图书";
        int epx = ui_text_fit_px(ui_text_effective_px(25), 580, 48, empty);
        ui_text_fixed_vc(fb, 342, 570, epx, empty, EPD_DRAW_ALIGN_CENTER, false);
    }

    // 统一四向分页栏。/ Shared 4-way pagination strip.
    char page_label[64];
    snprintf(page_label, sizeof(page_label), ui_tr("%d本书 · %02d/%02d"), s_visible_count, leaf + 1, leaves());
    book_selection_pager_draw(fb, page_label, leaf, leaves());

    // 底部无框四项操作栏（归类 / 清进度 / 移出 / 删除），未选书时浅灰禁用。
    // Borderless 4-action bottom dock (Classify / Clear / Hide / Delete), dimmed when nothing is selected.
    ui_fill_rect_fast((EpdRect){36, 1092, 612, 2}, UI_GRAY_BLACK, fb);
    static const char *const act_labels[4] = {"归类", "清进度", "移出", "删除"};
    static const ui_icon_t act_icons[4] = {
        UI_ICON_FOLDER_INPUT, UI_ICON_UNDO_2, UI_ICON_EYE_CLOSED, UI_ICON_MOGO_TRASH
    };
    const bool enabled = sel > 0;
    const uint8_t icon_gray = enabled ? UI_GRAY_BLACK : 0x90;
    int act_px = ui_text_effective_px(20);
    for (int i = 0; i < 4; ++i) act_px = ui_text_fit_px(act_px, 140, 32, act_labels[i]);
    for (int i = 0; i < 4; ++i) {
        EpdRect r = bulk_action_rect(i);
        int dy = (enabled && s_pressed_control == 610 + i) ? 2 : 0;
        ui_draw_icon(fb, r.x + r.width / 2, r.y + 36 + dy, 30, act_icons[i], icon_gray);
        ui_text_fixed_vc(fb, r.x + r.width / 2, r.y + 78 + dy, act_px, act_labels[i], EPD_DRAW_ALIGN_CENTER, false);
        if (!enabled) bulk_tint_text(fb, (EpdRect){r.x + 4, r.y + 56, r.width - 8, 44}, 0x90);
    }
    if (s_initials_open && !s_batch_confirm) {
        const ui_shelf_initials_view_t view = shelf_initials_view();
        ui_shelf_initials_draw(fb, &view);
    }
    draw_batch_confirmation(fb);
}
static reader_checkpoint_measure_t measure_progress(size_t page) {
    return (reader_checkpoint_measure_t){.byte_off=(uint32_t)reader_page_offset(page),.pct=(uint8_t)percent(page)};
}
static void save_progress(void) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
    READER_PERF_SCOPE(READER_PERF_CLOSE_SAVE);
#endif
    // 排版一改动就落盘快照，不再只依赖关书：崩溃/重启前改过的排版也不会丢。
    // Persist a changed layout snapshot immediately instead of only on book close, so a
    // crash or reboot cannot lose typography edits.
    reader_persist_book_layout();
    if (reader_controller_save_progress(&s_checkpoint,&s_reader_session,s_view!=OPENING && s_text,
        (uint8_t)s_px,measure_progress,false)) invalidate_prep();
}
static bool reader_save_after_entry(void) {
    const book_kind_t kind = book_kind();
    return kind == BOOK_KIND_TXT || kind == BOOK_KIND_EPUB;
}
static void reader_stage_jump_position(void) {
    if (reader_controller_save_progress(&s_checkpoint,&s_reader_session,true,
        (uint8_t)s_px,measure_progress,true)) invalidate_prep();
}
static void reader_flush_jump_origin(void) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
    READER_PERF_SCOPE(READER_PERF_CLOSE_SAVE);
#endif
    // free_book 已在丢失布局时刷新书摘；此时只能用预先捕获的书位，不可重新测量。
    // free_book already flushed excerpts on layout loss. Never measure a transient page here.
    if (s_text) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_SAVE_EXCERPT);
#endif
        (void)book_excerpt_flush(s_reader_session.book.path);
    }
    if (!reader_progress_flush_origin(!s_text)) s_checkpoint.failed=true;
    else if (!s_checkpoint.failed) s_checkpoint.unsaved=0;
}
static void reader_progress_note_turn(bool chapter_changed) {
    reader_controller_progress_turn(&s_checkpoint,chapter_changed);
}
static void reader_queue_jump_landing(void) {
    reader_stage_jump_position();
    reader_progress_note_turn(true);
    s_checkpoint.manual_jump=true;
}
static bool reader_checkpoint_visible(void) {
    const bool tools=s_checkpoint.manual_jump && s_view==READING && s_text && s_reader_panel==READER_PANEL_TOOLS &&
        !s_clear_confirm && !s_dictionary_selection.active && !s_landscape_notice_open;
    return (app_book_reader_body_visible() || tools) && !s_dictionary_view.open;
}
static void reader_progress_note_frame(bool ready) {
    reader_controller_progress_frame(&s_checkpoint,ready?esp_timer_get_time()/1000:0);
}
static app_redraw_t reader_progress_tick(const app_ctx_t *ctx) {
    const bool failed=s_checkpoint.failed;
    const bool reading=s_view==READING;
    const bool blocked=ctx->consumed || ctx->user_activity || ctx->pressed || ctx->released ||
        ctx->request_app || ctx->request_menu || ctx->request_return ||
        (ctx->touch && ctx->touch->touched) || usb_storage_active();
    const bool visible=reading && reader_checkpoint_visible() &&
        !s_dictionary_notice_until && !s_reader_notice[0];
    // 页面只报告输入和遮挡；控制器判断是否已过推屏后的空闲间隔。
    // The page only reports input and overlays; the controller gates writes on an idle presented frame.
    const reader_checkpoint_action_t action=reader_controller_progress_due(&s_checkpoint,ctx->now_ms,
        ctx->last_input_ms,reading,blocked,visible);
    if (action==READER_CHECKPOINT_WAIT) return APP_REDRAW_NONE;
    if (action==READER_CHECKPOINT_RETRY) retry_progress();
    else TD_TIME("save_progress", save_progress());
    if (s_checkpoint.failed==failed) return APP_REDRAW_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static void invalidate_prep(void) { reader_prefetch_invalidate(); }

#ifdef ESP_PLATFORM
static bool reader_prepare_page(size_t page) {
    if (book_layout_page_ready(page)) return book_layout_prepare_page(page);
    lock_draw();
    invalidate_prep();
    const bool ready=book_layout_prepare_page(page);
    unlock_draw();
    return ready;
}
#endif


// 目录使用系统字体；切换前等待预渲染结束，回正文时恢复阅读字体与字形缓存。
// The directory uses the system face; join painting before switching and restore the reader face on return.
static void set_reader_view_ex(book_view_t view, bool keep_dictionary) {
    // 弹窗内改词要保留选区与释义卡状态，返回阅读页后再用新词重新查询。
    // In-sheet query editing keeps selection and dictionary state until the new lookup is submitted.
    if (!keep_dictionary) dictionary_cancel();
    // 离开阅读页即退出划线模式并丢弃待确认弹窗。
    // Leaving the reading page exits sweep mode and drops any pending dialog.
    reader_sweep_reset(&s_sweep);
    reader_selection_cancel(&s_sweep_selection);
    s_sweep_confirm = false;
    s_sweep_sel_start = s_sweep_sel_end = 0;
    reader_indent_hold_cancel();
    if (view != READING) {
        const bool had_text = s_text != NULL;
        (void)reader_orientation_portrait();
        if (had_text && !s_text) view = SHELF;
    }
    lock_draw();
    invalidate_prep();
    // 目录构建可读写 TF，不在目录页的绘制回调中首次执行。
    // Prepare the TOC here, not on first paint where card reads and writes do not belong.
    if (view == TOC) (void)book_navigation_count();
    if (view == READING) app_font_activate_reading();
    else app_font_activate_system();
    s_view = view;
    unlock_draw();
    if (view == READING) {
        (void)reader_orientation_sync();
        (void)reader_sync_font_layout(false);
    }
}
static void set_reader_view(book_view_t view) { set_reader_view_ex(view, false); }

/* ---- 阅读工具层 / Reader overlays ---- */
// 收藏按完整路径持久化，与章节书签分别存放。/ Persist whole-book favorites separately from page bookmarks.
static void favorite_key(const char *path, char key[11]) {
    uint32_t hash = UINT32_C(2166136261);
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
        hash = (hash ^ *p) * UINT32_C(16777619);
    snprintf(key, 11, "f_%08lx", (unsigned long)hash);
}
static bool favorite_read_handle(nvs_handle_t h, const char *path) {
    uint8_t value = 0;
    char key[11]; favorite_key(path, key);
    return nvs_get_u8(h, key, &value) == ESP_OK && value == 1;
}
static bool favorite_save(const char *path, bool value) {
    nvs_handle_t h;
    if (nvs_open("rp_favs", NVS_READWRITE, &h) != ESP_OK) return false;
    char key[11]; favorite_key(path, key);
    esp_err_t err = value ? nvs_set_u8(h, key, 1) : nvs_erase_key(h, key);
    if (err == ESP_ERR_NVS_NOT_FOUND && !value) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

// 从书架移除只隐藏条目，不动文件也不清进度；再次打开这本书会重新上书架。
// Removing from the shelf hides the entry only: no file or progress is touched, and opening the
// book again puts it back. 值为完整路径，命中的同键记录属于别的书时拒绝覆盖。
// The value is the full path, so a colliding key owned by a different book is never overwritten.
#define SHELF_HIDDEN_NS "rp_shelf"
static void shelf_hidden_key(const char *path, char key[11]) {
    uint32_t hash = UINT32_C(2166136261);
    for (const unsigned char *p = (const unsigned char *)path; *p; ++p)
        hash = (hash ^ *p) * UINT32_C(16777619);
    snprintf(key, 11, "h_%08lx", (unsigned long)hash);
}
static bool shelf_hidden_read_handle(nvs_handle_t h, const char *path) {
    return book_shelf_hidden_read(h, path);
}
static bool shelf_hidden_load(const char *path) {
    nvs_handle_t h;
    if (nvs_open(SHELF_HIDDEN_NS, NVS_READONLY, &h) != ESP_OK) return false;
    bool hidden = shelf_hidden_read_handle(h, path);
    nvs_close(h);
    return hidden;
}
static esp_err_t shelf_hidden_save(const char *path, bool hidden) {
    // NVS 打开读写命名空间也可能写 Flash。/ Opening a writable NVS namespace can itself write flash.
    if (!epd_flash_begin()) return ESP_ERR_NOT_FINISHED;
    nvs_handle_t h;
    esp_err_t err = nvs_open(SHELF_HIDDEN_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        epd_flash_end();
        return err;
    }
    char key[11];
    shelf_hidden_key(path, key);
    char stored[BOOK_STORE_PATH_MAX];
    size_t len = sizeof(stored);
    esp_err_t existing = nvs_get_str(h, key, stored, &len);
    err = existing == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : existing;
    if (existing == ESP_OK && strcmp(stored, path) != 0) err = ESP_ERR_INVALID_STATE;
    // 恢复上架也校验路径，避免擦掉碰撞键属于另一书的隐藏记录。
    // Check ownership when unhiding too, so a collision cannot erase a different book removal.
    if (err == ESP_OK && hidden) err = nvs_set_str(h, key, path);
    else if (err == ESP_OK) {
        err = nvs_erase_key(h, key);
        if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    }
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    epd_flash_end();
    if (err == ESP_OK) { book_lock_collage_invalidate(); book_store_notify_changed(); }
    return err;
}
static void bookmark_snapshot_load(void) {
    reader_bookmarks_load(&s_reader_session);
}
static bool bookmark_page_marked(size_t page) {
    return reader_bookmarks_marked(&s_reader_session,page);
}
static bool bookmark_is_current(void) {
    return bookmark_page_marked(s_reader_session.position.page);
}
static bool bookmark_toggle_current(void) {
    const reader_bookmarks_toggle_t result=reader_bookmarks_toggle(&s_reader_session);
    if (result==READER_BOOKMARKS_SAVE_ERROR) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "书签保存失败");
        s_reader_notice_until = esp_timer_get_time() / 1000 + 2200;
    }
    return result==READER_BOOKMARKS_SAVED;
}

static void draw_sheet(uint8_t* fb, int top, const char* title) {
    EpdRect sheet = {0, top, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - top + 28};
    ui_fill_round_rect(fb, sheet, 28, UI_GRAY_WHITE);
    ui_fill_rect_fast((EpdRect){0, top + 28, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - top - 28}, UI_GRAY_WHITE, fb);
    ui_draw_control_frame(fb, sheet, 28, 0x58);
    ui_fill_round_rect(fb, (EpdRect){292, top + 14, 100, 7}, 3, 0x48);
    ui_text_box(fb,(EpdRect){110,top+26,464,66},30,title,EPD_DRAW_ALIGN_CENTER,false);
}

// 二级面板共用 AnimateIcons circle-chevron-left，含圆环与箭头，避免叠加手画框线。
// Secondary panels share the complete AnimateIcons circle-chevron-left without an extra hand-drawn ring.
static EpdRect reader_sheet_back_rect(int top) { return (EpdRect){32, top+25, 64, 64}; }
static void draw_sheet_back(uint8_t* fb, int top) {
    ui_click_feedback_register(fb,reader_sheet_back_rect(top),UI_CLICK_BACK,UI_ICON_ANIMATE_CIRCLE_CHEVRON_LEFT);
    ui_draw_icon(fb,64,top+57,READER_SHEET_BACK_PX,UI_ICON_ANIMATE_CIRCLE_CHEVRON_LEFT,0x30);
}

static EpdRect reader_slider_refresh_rect(int slider) {
    EpdRect r = reader_slider_rect(slider);
    // 留边覆盖笔画及差分边缘，移走旋钮后恢复白底与轨道。/ Pad for strokes and dirty edges; restore the old knob footprint and track.
    r.x -= 8; r.y -= 8; r.width += 16; r.height += 16;
    return r;
}

static int reader_slider_value(int slider, bool preview) {
    if (slider == 0) return preview ? s_reader_preview_px : s_px;
    if (slider <= 4) return preview ? s_reader_preview_margin[slider - 1] : s_margin[slider - 1];
    if (slider == 5) return preview ? s_reader_preview_line : app_settings_book_line_spacing();
    if (slider == 6) return preview ? s_reader_preview_para : app_settings_book_paragraph_spacing();
    return preview ? s_reader_preview_tracking : app_settings_book_tracking();
}

// 默认 30% 保持居中，两半分别映射 3 和 7 档；旧设置仍按原值显示。
// Keep 30% centered with 3/7 steps. Display legacy values without rounding them to a stop.
static int reader_line_position(int value, int span) {
    const int mid = span / 2;
    const int tight = BOOK_READER_LINE_DEFAULT - BOOK_READER_LINE_MIN;
    const int loose = BOOK_READER_LINE_MAX - BOOK_READER_LINE_DEFAULT;
    if (value <= BOOK_READER_LINE_DEFAULT)
        return ((value - BOOK_READER_LINE_MIN) * mid + tight / 2) / tight;
    return mid + ((value - BOOK_READER_LINE_DEFAULT) * (span - mid) + loose / 2) / loose;
}

static void draw_reader_slider(uint8_t *fb, int slider, bool preview) {
    const int value = reader_slider_value(slider, preview);
    const EpdRect rect = reader_slider_rect(slider);
    char label[24];
    if (slider == 0) {
        draw_reader_size_slider(fb, value);
    } else if (slider <= 4) {
        static const char *const names[MARGIN_COUNT] = {"左边距", "右边距", "上边距", "下边距"};
        const int side = slider - 1;
        snprintf(label, sizeof(label), "%d", value);
        draw_pill_slider(fb, rect, names[side], label,
                         reader_margin_level_for(side, value), reader_margin_choices(side), 24, 18);
    } else if (slider == 5) {
        snprintf(label, sizeof(label), "%u%%", (unsigned)(value - BOOK_READER_LINE_MIN));
        draw_pill_slider(fb, rect, "行距", label, reader_line_position(value, reader_slider_span(rect)),
                         reader_slider_span(rect) + 1, 24, 18);
    } else if (slider == 6) {
        snprintf(label, sizeof(label), "%d%%", value);
        draw_pill_slider(fb, rect, "段距", label, app_settings_book_paragraph_level((uint8_t)value),
                         APP_BOOK_PARAGRAPH_COUNT, 24, 18);
    } else {
        snprintf(label, sizeof(label), "%+d", value + APP_BOOK_TRACK_MIN);
        draw_pill_slider(fb, rect, "字距", label, value, APP_BOOK_TRACK_COUNT, 24, 18);
    }
}

// 阅读背景选择面板已随 2026-10-25 入口迁移删除；本文件只保留背景的解码与绘制调用。
// The reading-background picker panel was removed when its entry moved to Settings on
// 2026-10-25; this file keeps only the background decode and paint calls.

static void draw_font_settings(uint8_t* fb) {
    bool prior_aa=ttf_get_antialias();ttf_set_antialias(true);
    draw_sheet(fb, reader_font_top(), "字体与排版");
    draw_sheet_back(fb, reader_font_top());
    ui_reader_presets_draw_entry(fb, reader_font_top(), reader_presets_has_saved());
    const reader_typography_t values = {
        .px=s_px, .weight=app_settings_book_weight_fine(), .rule=app_settings_book_reading_line(),
        .face=ttf_font_display_name(), .heading=reader_title_style_name(app_settings_book_title_style()),
        .night_locked=reader_night_active(),
        .antialias=app_settings_book_antialias(),
    };
    reader_typography_paint(fb,&values);
    ttf_set_antialias(prior_aa);
}

static void draw_reader_more(uint8_t *fb) {
    char bg_summary[64];
    const bool night_locked = reader_night_active();
    draw_sheet(fb, reader_more_top(), "更多");
    draw_sheet_back(fb, reader_more_top());
    draw_font_pair(fb, reader_more_rect(0), "阅读统计", "时长与翻页", UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, reader_more_rect(1), "阅读背景", night_locked ? "夜间暂停" :
                   ui_reader_bg_settings_summary(bg_summary, sizeof(bg_summary)), night_locked ? UI_ICON_LOCK : UI_ICON_CHEVRON_RIGHT);
#if MOGO_READER_NIGHT_27
    if (reader_night_switch_visible())
        draw_font_pair(fb, reader_more_rect(2), "夜间模式", night_locked ? "开启" : "关闭", UI_ICON_CHEVRON_RIGHT);
#endif
}

static void draw_reader_background_sheet(uint8_t *fb) {
    draw_sheet(fb, UI_READER_BG_SHEET_TOP, "阅读背景");
    draw_sheet_back(fb, UI_READER_BG_SHEET_TOP);
    ui_reader_bg_sheet_render(fb);
}

/* ---- 阅读排版样式抽屉绘制与状态辅助 / Reader typography presets drawer ---- */

static void draw_reader_presets_sheet(uint8_t *fb) {
    bool prior_aa = ttf_get_antialias();
    ttf_set_antialias(true);
    draw_sheet(fb, UI_READER_PRESETS_SHEET_TOP, "排版预设");
    draw_sheet_back(fb, UI_READER_PRESETS_SHEET_TOP);
    const ui_reader_presets_view_t view = reader_presets_build_view();
    ui_reader_presets_draw(fb, &view);
    ttf_set_antialias(prior_aa);
}

static void draw_weight_settings(uint8_t *fb) {
    draw_sheet(fb, 580, "字重");
    draw_sheet_back(fb, 580);
    reader_typography_weight_paint(fb,app_settings_book_weight_fine());
}

static void draw_rule_settings(uint8_t *fb) {
    const int style = app_settings_book_reading_line();
    const int top = reader_rule_top(style);
    draw_sheet(fb, top, "阅读线");
    draw_sheet_back(fb, top);
    reader_typography_rule_paint(fb, style, app_settings_book_reading_line_follow_text(),
        app_settings_book_reading_line_offset(), app_settings_guide_levels(), reader_night_active());
}

// 底部返回按钮移除后拉开滑杆和缩进控件间距；标题样式已提升至排版主面板。
// Spread sliders and indent controls into the reclaimed footer; heading style opens from Typography.
#define READER_LAYOUT_SHEET_TOP 420

static void reader_indent_hold_cancel(void) {
    memset(&s_indent_hold,0,sizeof(s_indent_hold));
    s_indent_feedback_pending=false;
}
static void draw_indent_adjustments(uint8_t *fb) {
    bool preview=s_indent_hold.active&&!s_indent_hold.cancelled;
    int value=preview?s_indent_hold.value:app_settings_book_indent_adjust();
    reader_typography_indent_nudge_paint(fb,value,preview?s_indent_hold.control:-1);
}
static app_redraw_t reader_indent_feedback(app_ctx_t *ctx) {
    lock_draw();
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    draw_indent_adjustments(ctx->fb);
    app_font_end_reader_panel(saved_font);
    unlock_draw();
    EpdRect first=indent_adjust_rect(0),last=indent_adjust_rect(2);
    s_area=(EpdRect){first.x,first.y,last.x+last.width-first.x,first.height};s_mode=MODE_DU;s_indent_feedback_pending=true;
    return APP_REDRAW_AREA;
}
static bool reader_indent_present(app_ctx_t *ctx,app_redraw_t redraw) {
    bool pending=s_indent_feedback_pending;s_indent_feedback_pending=false;
    if(!pending||redraw!=APP_REDRAW_AREA||s_view!=READING||s_reader_panel!=READER_PANEL_LAYOUT_SETTINGS||ctx->request_app)return false;
    guard_draw_result(ctx->hl,display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_area, DISPLAY_REFRESH_DEFAULT));
    return true;
}
static bool reader_slider_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const bool pending = s_reader_slider_feedback_pending;
    s_reader_slider_feedback_pending = false;
    if (!pending || redraw != APP_REDRAW_AREA) return false;
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_CAPSULE, s_area, DISPLAY_REFRESH_DEFAULT));
    return true;
}
static void draw_layout_settings(uint8_t *fb) {
    const int top = READER_LAYOUT_SHEET_TOP;
    draw_sheet(fb, top, "排版设置");
    draw_sheet_back(fb, top);
    for (int i = 1; i < 8; ++i) draw_reader_slider(fb, i, false);
    reader_typography_indent_paint(fb,app_settings_book_indent());
    draw_indent_adjustments(fb);
}

// 分组内才参与命中，页签与整行控件都使用绘制模块的几何。/ Only visible groups receive hits; tabs and rows share view geometry.
static EpdRect reading_setting_rect(int index) {
    if (ui_reader_settings_group(index) != s_reader_settings_group) return (EpdRect){0, 0, 0, 0};
    return ui_reader_settings_rect(app_settings_system_font_size(), index);
}
static int reading_settings_top(void) {
    return ui_reader_settings_top(app_settings_system_font_size());
}

static void draw_book_display(uint8_t *fb) {
    const unsigned scale = app_settings_system_font_size();
    const int top = ui_book_display_top(scale);
    draw_sheet(fb, top, "精排设置");
    draw_sheet_back(fb, top);
    const bool values[UI_BOOK_DISPLAY_COUNT] = {
        [UI_BOOK_STYLES] = app_settings_book_styles(), [UI_BOOK_FONTS] = app_settings_book_fonts(),
        [UI_BOOK_TEXT_INK] = app_settings_book_text_ink(), [UI_BOOK_HIDE_IMAGES] = reader_images_hidden(),
        [UI_BOOK_ANNOTATION_UNDERLINE] = app_settings_annotation_style() == APP_ANNOTATION_STYLE_UNDERLINE,
    };
    ui_book_display_draw(fb, scale, values, reader_night_active());
}

static void draw_reading_settings(uint8_t* fb) {
    draw_sheet(fb, reading_settings_top(), "阅读设置");
    draw_sheet_back(fb, reading_settings_top());
    const bool night_locked = reader_night_active();
    const app_reader_tap_mode_t tap_mode = app_settings_reader_tap_mode();
    const ui_reader_settings_values_t values = {
        .system_font_size = app_settings_system_font_size(),
        .full_pages = app_settings_reader_full_pages(),
        .turn_effect = !night_locked && app_settings_reader_turn_effect(),
        .night_locked = night_locked,
        .vertical_turn = tap_mode == APP_READER_TAP_VERTICAL,
        .grid_tap = tap_mode == APP_READER_TAP_GRID,
        .swipe_turn = tap_mode == APP_READER_TAP_SWIPE,
        .shake_turn = app_settings_reader_shake_turn(),
        .statusbar = app_settings_reader_statusbar(),
        .vertical_text = app_settings_book_vertical(),
        .touch_disabled = app_settings_reader_touch_disabled(),
        .auto_turn_on = reader_auto_turn_active(),
        .auto_turn_sec = app_settings_reader_auto_turn_sec(),
        .group = s_reader_settings_group,
    };
    ui_reader_settings_draw(fb, &values);
}

static void draw_turn_settings(uint8_t *fb) {
    draw_sheet(fb, UI_READER_TURN_SHEET_TOP, "翻页模式");
    draw_sheet_back(fb, UI_READER_TURN_SHEET_TOP);
    ui_reader_turn_settings_draw(fb, app_settings_reader_tap_mode());
}

static void draw_auto_turn_settings(uint8_t *fb) {
    draw_sheet(fb, UI_READER_AUTO_TURN_SHEET_TOP, "自动翻页");
    draw_sheet_back(fb, UI_READER_AUTO_TURN_SHEET_TOP);
    ui_reader_auto_turn_settings_draw(fb, reader_auto_turn_active(), app_settings_reader_auto_turn_sec());
}

static void draw_tap_grid(uint8_t *fb) {
    reader_controls_grid_paint(fb,body_rect());
}
static void draw_key_settings(uint8_t *fb) {
    draw_sheet(fb,READER_KEY_SETTINGS_TOP,"按键控制");
    draw_sheet_back(fb,READER_KEY_SETTINGS_TOP);
    reader_controls_key_sheet_paint(fb,false);
}
static void draw_key_picker(uint8_t *fb) {
    char title[96];
    reader_controls_key_sheet_title(title,sizeof(title));
    const int top=reader_controls_key_sheet_top(true);
    draw_sheet(fb,top,title);
    draw_sheet_back(fb,top);
    reader_controls_key_sheet_paint(fb,true);
}

/* ---- 页眉页脚设置面板 / Header and footer editor ---- */
static void reader_chrome_data(reader_chrome_data_t *data);
static void draw_chrome_settings(uint8_t *fb) {
    reader_chrome_data_t data;
    reader_chrome_data(&data);
    ui_clear_page(fb);
    draw_sheet_back(fb,0);
    reader_style_chrome_paint(fb,&s_reader_chrome,&data);
}

/* ---- 标题样式选择面板 / Heading style picker ---- */
#ifdef ESP_PLATFORM
static app_redraw_t apply_heading_style(app_ctx_t *ctx,uint8_t style,uint8_t size);
#endif

static void draw_title_style_picker(uint8_t *fb) {
    draw_sheet(fb,TITLE_STYLE_SHEET_TOP,"标题样式");
    draw_sheet_back(fb,TITLE_STYLE_SHEET_TOP);
    const reader_controls_heading_t panel={
        .selected=app_settings_book_title_style(),.size=app_settings_book_title_size(),
        .book_has_headings=book_has_chapter_headings(),.vertical=app_settings_book_vertical(),
        .title=s_chapter_heading_title,.label=s_chapter_heading_label,
    };
    reader_style_heading_paint(fb,&panel);
}

// 预览缓存与绘制共用同一套名称与尺寸口径；系统字号缩放必须在调用方保持一致。
// Preview preparation and drawing share the exact same label and box spec under system text scaling.
static const reader_font_picker_text_t k_font_picker_text = {copy_text, fit_fixed_text};

static void prepare_font_picker_previews(void) {
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    reader_font_picker_prepare(&k_font_picker_text);
    app_font_end_reader_panel(saved_font);
}

static void draw_font_picker(uint8_t *fb) {
    const int top = reader_font_picker_top();
    draw_sheet(fb, top, "字体");
    draw_sheet_back(fb, top);
    reader_font_picker_paint(fb, top, &k_font_picker_text);
}

static void draw_reader_stats(uint8_t *fb) {
    const int top = READER_STATS_SHEET_TOP;
    draw_sheet(fb, top, "阅读统计");
    draw_sheet_back(fb, top);
    reader_view_stats(fb, &(reader_view_stats_t){
        .percent=percent(s_reader_session.position.page), .elapsed_ms=s_session_read_ms,
        .turns=s_session_turns, .bookmarks=(unsigned)reader_bookmarks_count(),
        .page=(unsigned)s_reader_session.position.page,
        .pages=book_chapter_count()==1?(unsigned)book_layout_page_count():0,
    });
}

static bool highlight_card_book(void) { return reader_annotations_available(&s_reader_session); }
static void highlights_reset_selection(void) {
    s_highlight_menu=(ui_reader_highlight_menu_t){0};
    s_highlight_active_id=0;
    s_highlight_rehighlight_mode=false;
}
static void highlights_snapshot_clear(void) {
    reader_annotations_clear();
    highlights_reset_selection();
}
static void highlights_snapshot_load(void) {
    highlights_reset_selection();
    reader_annotations_load(&s_reader_session);
}
#ifdef ESP_PLATFORM
static void highlight_active_bytes(const book_highlight_entry_t *entry,uint32_t *start,uint32_t *end) {
    reader_annotations_project(&s_reader_session,entry,start,end);
}
#endif

static void toc_build_bookmarks_view(book_toc_bookmarks_view_t *out,
                                     book_toc_bookmark_item_t items[BOOK_TOC_BOOKMARK_ROWS]) {
    const reader_view_bookmarks_t *src = reader_bookmarks_view();
    int n = src->row_count;
    if (n > BOOK_TOC_BOOKMARK_ROWS) n = BOOK_TOC_BOOKMARK_ROWS;
    for (int i = 0; i < n; ++i) {
        items[i] = (book_toc_bookmark_item_t){
            .title = src->row[i].title,
            .page = src->row[i].page,
            .chapter = src->row[i].chapter,
            .current = src->row[i].current,
            .selected = src->row[i].selected,
        };
    }
    *out = (book_toc_bookmarks_view_t){
        .items = items,
        .count = n,
        .page = src->page,
        .pages = src->pages,
        .total_count = src->total_count,
        .selected_count = src->selected_count,
        .edit = src->edit,
        .read_error = src->read_error,
        .confirm = src->confirm,
        .delete_error = src->delete_error,
    };
}

static void toc_build_highlights_view(book_toc_highlights_view_t *out,
                                      book_toc_highlight_item_t items[BOOK_TOC_HIGHLIGHT_ROWS]) {
    const reader_annotations_list_view_t *src = reader_annotations_list_view();
    int n = src->row_count;
    if (n > BOOK_TOC_HIGHLIGHT_ROWS) n = BOOK_TOC_HIGHLIGHT_ROWS;
    for (int i = 0; i < n; ++i) {
        const book_highlight_entry_t *e = src->row[i].entry;
        items[i] = (book_toc_highlight_item_t){
            .quote = e && e->quote ? e->quote : "",
            .note = e ? e->note : NULL,
            .chapter_title = e ? e->chapter_title : NULL,
            .chapter = e ? e->chapter : 0u,
            .selected = src->row[i].selected,
        };
    }
    *out = (book_toc_highlights_view_t){
        .items = items,
        .count = n,
        .page = src->page,
        .pages = src->pages,
        .total_count = src->total_count,
        .selected_count = src->selected_count,
        .available = src->available,
        .edit = src->edit,
        .confirm = src->confirm,
        .delete_error = src->delete_error,
    };
}

static bool toc_tabs_locked(void) {
    return s_toc_jump_open ||
           (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS && (reader_bookmarks_editing() || reader_bookmarks_confirming())) ||
           (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS && (reader_annotations_editing() || reader_annotations_confirming()));
}

static app_redraw_t toc_request_partial(EpdRect area) {
    s_area = area;
    s_toc_partial_pending = true;
    return APP_REDRAW_AREA;
}

static void draw_reader_stats_recent(uint8_t *fb) {
    draw_sheet(fb, READER_STATS_RECENT_TOP, "最近 30 天");
    reader_view_stats_recent(fb, s_recent_days_valid?s_recent_days:NULL);
}

/* ---- 脚注 / Footnotes ---- */

#ifdef ESP_PLATFORM
static const reader_footnote_art_t s_rich_note_io={
    .dimensions=book_chapter_image_dimensions,.decode=reader_art_decode_at,.hyphen=book_hyphen_en_breaks,
    .hybrid_target=book_layout_hybrid_link_target,.hybrid_remote=book_layout_hybrid_remote_target,
};
static bool note_open_link(int link) {
    lock_draw();
    re_note_marker_t marker;
    if (!reader_session_note_marker(&s_reader_session,link,&marker)) {
        unlock_draw();
        return false;
    }
    reader_native_fonts_t fonts={.antialias=ttf_get_antialias(),.stroke=(int8_t)ttf_get_stroke_adjust_fine()};
    for (unsigned i=1;i<TTF_FONT_SLOTS;++i) fonts.family[i]=book_layout_native_family(i);
    bool ready=reader_footnote_ui_open_marker(&s_rich_note,reader_session_document(&s_reader_session),&marker,
        (uint16_t)s_reader_session.position.chapter,book_layout_generation(),READER_WIDTH,READER_HEIGHT,s_px,
        book_layout_book_styles(),!reader_images_hidden(),&fonts,&s_rich_note_io);
    unlock_draw();
    if (!ready) return false;
    s_reader_panel=READER_PANEL_NOTE;
    invalidate_prep();
    return true;
}

static void reader_close_rich_note(void) {
    bool rich=s_rich_note.count!=0;
    reader_footnote_ui_close(&s_rich_note);
    if (rich && s_reader_panel==READER_PANEL_NOTE) s_reader_panel=READER_PANEL_NONE;
}
static bool reader_record_link_origin(re_xpointer_t *out) {
    return book_layout_native_position(reader_page_offset(s_reader_session.position.page),
        (uint16_t)s_reader_session.position.chapter,out);
}
static bool reader_follow_native_link(app_ctx_t *ctx,int x,int y) {
    const re_dom_t *dom=NULL;
    const re_doc_t *doc=NULL;
    uint16_t physical=0;
    uint32_t hit=book_layout_native_hit(s_reader_session.position.page,x,y,&dom,&doc,&physical);
    if (!hit) return false;
    reader_native_fonts_t fonts={0};
    re_xpointer_t position={0};
    lock_draw();
    fonts.antialias=ttf_get_antialias(); fonts.stroke=(int8_t)ttf_get_stroke_adjust_fine();
    for (unsigned i=1;i<TTF_FONT_SLOTS;++i) fonts.family[i]=book_layout_native_family(i);
    re_link_kind_t kind=reader_footnote_ui_open(&s_rich_note,doc,dom,physical,(uint16_t)s_reader_session.position.chapter,hit,
        book_layout_generation(),READER_WIDTH,READER_HEIGHT,s_px,book_layout_book_styles(),!reader_images_hidden(),
        &fonts,&s_rich_note_io,&position);
    unlock_draw();
    if (kind==RE_LINK_NOTE) {
        s_reader_panel=READER_PANEL_NOTE;
        invalidate_prep();
        return true;
    }
    if (kind==RE_LINK_JUMP) {
        (void)reader_structural_land(ctx,READER_JUMP_FOLLOW,&position);
        return true;
    }
    return false;
}
static EpdRect reader_return_link_rect(void) {
    const EpdRect area=reader_area();
    return (EpdRect){area.x+area.width-180,area.y+area.height-48,160,44};
}
static void draw_reader_return_link(uint8_t *fb) {
    if (!s_reader_controller.links.count || s_reader_panel!=READER_PANEL_NONE || s_toolbar ||
        s_dictionary_selection.active || s_landscape_notice_open) return;
    const EpdRect r=reader_return_link_rect();
    ui_fill_round_rect(fb,r,12,UI_GRAY_WHITE);
    ui_draw_control_frame(fb,r,12,0x48);
    ui_text_box(fb,r,20,ui_tr("返回原处"),EPD_DRAW_ALIGN_CENTER,false);
}

#endif

static void draw_note_sheet(uint8_t *fb) {
#ifdef ESP_PLATFORM
    if (reader_footnote_ui_active(&s_rich_note,book_layout_generation())) reader_footnote_ui_sheet_paint(&s_rich_note,fb);
#else
    (void)fb;
#endif
}

static bool reader_chapter_jump_available(int index);
static void reader_chapter_bar_title(char *dst, size_t cap);
static bool reader_chapter_progress_snapshot(reader_controls_chapter_progress_t *out);
static void reader_chapter_scrubber_snapshot(reader_controls_chapter_scrubber_t *out);

static void draw_reader_chapter_scrubber(uint8_t *fb) {
    reader_controls_chapter_scrubber_t scrubber = {0};
    reader_chapter_scrubber_snapshot(&scrubber);
    reader_controls_chapter_scrubber_paint(fb, reader_chapter_scrubber_rect(), &scrubber);
}

static void draw_reader_chapter_bar(uint8_t *fb) {
    if (s_chapter_scrubber_open) {
        draw_reader_chapter_scrubber(fb);
        return;
    }
    char title[128];
    reader_chapter_bar_title(title,sizeof(title));
    reader_controls_chapter_progress_t progress = {0};
    if (reader_chapter_progress_snapshot(&progress)) {
        reader_controls_chapter_bar_progress_paint(fb, reader_chapter_bar_rect(), reader_chapter_jump_rect(0),
            reader_chapter_jump_rect(1), title, reader_chapter_jump_available(0),
            reader_chapter_jump_available(1), &progress);
        return;
    }
    reader_controls_chapter_bar_paint(fb,reader_chapter_bar_rect(),reader_chapter_jump_rect(0),reader_chapter_jump_rect(1),
        title,reader_chapter_jump_available(0),reader_chapter_jump_available(1));
}
static void draw_reader_toolbar(uint8_t *fb) {
    draw_reader_chapter_bar(fb);
    EpdRect tools[BOOK_TOOL_COUNT];
    for (int i=0;i<BOOK_TOOL_COUNT;++i) tools[i]=tool_rect(i);
    reader_controls_toolbar_paint(fb,(EpdRect){0,READER_BAR_TOP,READER_WIDTH,READER_HEIGHT-READER_BAR_TOP},
        tools,bookmark_is_current());
}

static void draw_reader_panel(uint8_t* fb) {
    if (s_reader_panel==READER_PANEL_NONE) return;
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    if (s_reader_panel == READER_PANEL_TOOLS) {
        draw_reader_toolbar(fb);
    } else if (s_reader_panel == READER_PANEL_MORE) draw_reader_more(fb);
    else if (s_reader_panel == READER_PANEL_FONT_SETTINGS) draw_font_settings(fb);
    else if (s_reader_panel == READER_PANEL_WEIGHT_SETTINGS) draw_weight_settings(fb);
    else if (s_reader_panel == READER_PANEL_LAYOUT_SETTINGS) draw_layout_settings(fb);
    else if (s_reader_panel == READER_PANEL_RULE_SETTINGS) draw_rule_settings(fb);
    else if (s_reader_panel == READER_PANEL_FONT_PICKER) draw_font_picker(fb);
    else if (s_reader_panel == READER_PANEL_STATS) draw_reader_stats(fb);
    else if (s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) draw_reader_presets_sheet(fb);
    else if (s_reader_panel == READER_PANEL_STATS_RECENT) draw_reader_stats_recent(fb);
    else if (s_reader_panel == READER_PANEL_REFRESH_SETTINGS) draw_reading_settings(fb);
    else if (s_reader_panel == READER_PANEL_BOOK_DISPLAY) draw_book_display(fb);
    else if (s_reader_panel == READER_PANEL_TURN_SETTINGS) draw_turn_settings(fb);
    else if (s_reader_panel == READER_PANEL_AUTO_TURN_SETTINGS) draw_auto_turn_settings(fb);
    else if (s_reader_panel == READER_PANEL_TAP_GRID) draw_tap_grid(fb);
    else if (s_reader_panel == READER_PANEL_KEY_SETTINGS) draw_key_settings(fb);
    else if (s_reader_panel == READER_PANEL_KEY_PICKER) draw_key_picker(fb);
    else if (s_reader_panel == READER_PANEL_CHROME_SETTINGS) draw_chrome_settings(fb);
    else if (s_reader_panel == READER_PANEL_TITLE_STYLE) draw_title_style_picker(fb);
    else if (s_reader_panel == READER_PANEL_NOTE) draw_note_sheet(fb);
    else if (s_reader_panel == READER_PANEL_BACKGROUND) draw_reader_background_sheet(fb);
    app_font_end_reader_panel(saved_font);
}

/* ---- 绘制与预渲染 / Drawing and preparation ---- */
/* ---- 页眉页脚槽位数据 / Chrome slot data ---- */
// 槽位数据缓冲：章节名带「未保存 ·」前缀，时钟与日期来自状态栏同一来源，电量取自 PMU。
// Slot data buffers: the chapter name carries the unsaved prefix, clock and date share the
// status-bar source, and power comes from the PMU.
static char s_reader_chrome_chapter[96];
static char s_reader_chrome_clock[12];
static char s_reader_chrome_date[24];
static void reader_chrome_data(reader_chrome_data_t *data) {
    char chapter_name[72];
    reader_footer_chapter_name(chapter_name, sizeof(chapter_name));
    snprintf(s_reader_chrome_chapter, sizeof(s_reader_chrome_chapter), "%s%s",
             s_checkpoint.failed ? ui_tr("未保存 · ") : "", chapter_name);
    ui_nav_clock_text(s_reader_chrome_clock, sizeof(s_reader_chrome_clock));
    ui_nav_date_text(s_reader_chrome_date, sizeof(s_reader_chrome_date));
    const pmu_snapshot_t *pmu = device_power_get();
    *data = (reader_chrome_data_t){
        .title = s_reader_session.book.title[0] ? s_reader_session.book.title
                                                : s_reader_session.book.chapter_title,
        .chapter = s_reader_chrome_chapter,
        .page = (unsigned)s_reader_session.position.page,
        .page_count = (unsigned)book_layout_page_count(),
        .percent = percent(s_reader_session.position.page),
        .clock = s_reader_chrome_clock,
        .battery = pmu_battery_percent(pmu),
        .charging = pmu_battery_charging(pmu),
        .date = s_reader_chrome_date,
    };
}
// 仅借用页眉右侧空位的书签参与顶部局刷，正文边距内的书签仍随正文刷新。
// Only a bookmark in the header needs a top-band refresh. Gutter bookmarks refresh with the body.
static bool reader_header_marked(void) {
    return s_chrome_visible[0] && reader_view_bookmark_in_header(body_rect(), reader_area().y, READER_WIDTH) &&
           bookmark_is_current();
}
static uint32_t reader_chrome_fingerprint(void) {
    if (!s_chrome_visible[0]) return 0;
    reader_chrome_data_t data;
    reader_chrome_data(&data);
    const uint32_t fp = reader_chrome_header_fingerprint(&data);
    return reader_header_marked() ? ~fp : fp;
}

static void draw_reader_header(uint8_t *fb) {
    if (!s_chrome_visible[0]) return;
    reader_chrome_data_t data;
    reader_chrome_data(&data);
    reader_view_header(fb,&data,s_chrome_height[0],app_settings_reader_statusbar());
}
static void draw_reader_frame(uint8_t *fb,size_t page,const uint8_t *prepared) {
    const EpdRect area=reader_area();
    reader_chrome_data_t chrome;
    if (s_chrome_visible[0] || s_chrome_visible[1]) reader_chrome_data(&chrome);
    reader_view_render(fb,&(reader_view_page_t){
        .bounds={0,0,READER_WIDTH,READER_HEIGHT},.body=body_rect(),.progress_track=progress_rect(),.page=page,
        .chapter=s_reader_session.position.chapter,.bookmark_top=area.y,
        .statusbar=app_settings_reader_statusbar(),.marked=bookmark_page_marked(page),
        .progress_bar=s_reader_progress_bar,.progress=s_reader_progress_bar?percent(page):0,
        .header=s_chrome_visible[0]?&chrome:NULL,.footer=s_chrome_visible[1]?&chrome:NULL,
        .header_height=s_chrome_height[0],
        .current_page=s_reader_session.position.page,.leading_top=area.y+s_margin[MARGIN_TOP],
        .art_hidden=reader_images_hidden(),.art_background=app_settings_book_background_path()[0]!=0,
        .highlights=reader_annotations_view(),
        .selected_highlight=s_dictionary_selection.active?s_highlight_active_id:0,
        .reading_line=app_settings_book_reading_line()!=0,
        .annotation_underline=app_settings_annotation_style()==APP_ANNOTATION_STYLE_UNDERLINE,.dictionary_notice=s_dictionary_notice_until!=0,
        .selection=s_sweep.active?&s_sweep_selection:&s_dictionary_selection,.highlight_menu=&s_highlight_menu,
        .dictionary=&s_dictionary_view,.dictionary_result=&s_dictionary_result,
        .notice=s_reader_notice,.notice_font=app_settings_system_font_size(),
        .landscape_notice=s_landscape_notice_open?s_landscape_turn_notice:NULL,.landscape_muted=s_landscape_notice_mute,
        .panel=draw_reader_panel,
#if MOGO_READER_NIGHT_27
        .night=reader_night_active(),
#endif
#ifdef ESP_PLATFORM
        .return_link=draw_reader_return_link,.project_highlight=highlight_active_bytes,
#endif
    },s_px,prepared,prepared?fb_bytes():0);
}
#ifdef ESP_PLATFORM
// 翻页标志在推屏后清零；仅保留本帧的反向章界选择供空闲回调使用。
// Turn flags expire after presentation; retain only the reverse-edge choice for idle work.
static bool s_prefetch_reverse_edge;
#endif
// 页面决定是否允许预绘；任务只借用本次推屏的稳定几何和布局。
// The page authorizes prefetch; the worker borrows stable geometry and layout for this presentation.
static bool reader_prefetch_target(size_t *target) {
    if (s_view != READING || !s_text || s_toolbar || s_clear_confirm || s_landscape_notice_open ||
        s_reader_panel != READER_PANEL_NONE || s_dictionary_selection.active || s_sweep.active) return false;
    const size_t page = s_reader_session.position.page, pages = book_layout_page_count();
    if (page >= pages) return false;
#ifdef ESP_PLATFORM
    if (s_prefetch_reverse_edge) {
        *target = 0;
        return page == 1 && book_layout_can_prefetch_page(0) && reader_art_cached_ready(s_reader_session.position.chapter, 0);
    }
#endif
#if MOGO_READER_NIGHT_27
    if (reader_night_active()) {
        // 夜间预绘按最近一翻的方向预绘同章文字。/ Prefetch text within the current chapter in the last turn direction.
        if (s_night_prep_dir < 0) {
            if (!page) return false;
            *target = page - 1;
        } else {
            if (page + 1 >= pages) return false;
            *target = page + 1;
        }
#ifdef ESP_PLATFORM
        return book_layout_can_prefetch_page(*target);
#else
        return true;
#endif
    }
#endif
    if (page+1>=pages) return false;
#ifdef ESP_PLATFORM
    if (!book_layout_can_prefetch_page(page+1) || !reader_art_cached_ready(s_reader_session.position.chapter,page+1)) return false;
#else
    if (book_layout_page_image_count(page) || book_layout_page_image_count(page+1)) return false;
#endif
    *target = page + 1;
    return true;
}
#ifdef ESP_PLATFORM
static bool reader_chapter_jump_target(int dir,size_t *out_nav,size_t *out_chapter);

static bool reader_neighbor_allowed(void) {
    return s_view == READING && s_text && !s_clear_confirm && !s_landscape_notice_open &&
        !s_dictionary_selection.active && !s_dictionary_view.open && !s_reader_notice[0] &&
        s_highlight_menu.mode == UI_HL_MENU_NONE;
}

static bool reader_reverse_edge(void) {
    if (!s_reader_turn_pending || !s_reader_turn_backward || s_reader_panel != READER_PANEL_NONE ||
        !reader_neighbor_allowed() || s_reader_session.position.page > 1 || !s_reader_session.position.chapter) return false;
    const re_doc_t *doc = reader_session_document(&s_reader_session);
    if (!doc || doc->format != RE_DOC_EPUB || book_is_epub_comic()) return false;
    uint32_t index, count;
    return !book_layout_slice_info(&index, &count, NULL) || index == 0;
}
#endif
static bool kick_prep(void) {
#ifdef ESP_PLATFORM
    // 扫描期间只画同章帧；不可在末页画完后接着解压或试排邻章。
    // Only draw a same-chapter frame during scanning. Never chain neighbor parsing onto it.
    s_prefetch_reverse_edge = reader_reverse_edge();
#endif
    size_t target;
    return reader_prefetch_target(&target) && reader_prefetch_start(target, body_rect(), s_px, fb_bytes());
}
#ifdef ESP_PLATFORM
static struct {
    const re_doc_t *doc;
    uint16_t fragment;
    uint32_t generation;
    bool layout_done;
    bool art_done;
} s_idle_neighbor;

static bool idle_input_pending(void *ctx) {
    const app_ctx_t *app = ctx;
    return app && app->input_pending && app->input_pending();
}

// 只记空闲期限，不跨帧借用书源或目录位置。/ Keep only an idle deadline, never a borrowed document or TOC position.
static int64_t s_tools_neighbor_due_ms;

static void reader_prefetch_tools_presented(bool success) {
    s_tools_neighbor_due_ms = success && s_view == READING && s_reader_panel == READER_PANEL_TOOLS &&
        !s_chapter_scrubber_open ? esp_timer_get_time() / 1000 + 200 : 0;
}

static void reader_prefetch_tools_idle(app_ctx_t *ctx) {
    if (!s_tools_neighbor_due_ms || ctx->now_ms < s_tools_neighbor_due_ms || s_chapter_scrubber_open ||
        !reader_neighbor_allowed() || idle_input_pending(ctx)) return;
    // 每次显示最多试排一次目录目标；不占预绘帧，不预解码插图。/ Try the TOC target once per presentation without a scratch frame or art decoding.
    s_tools_neighbor_due_ms = 0;
    const re_doc_t *doc = reader_session_document(&s_reader_session);
    if (!doc || doc->format != RE_DOC_EPUB || book_is_epub_comic() ||
        heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) < 4u * 1024u * 1024u) return;
    size_t target;
    if (!reader_chapter_jump_target(1, NULL, &target) || target == s_reader_session.position.chapter ||
        target >= book_chapter_count() || target > UINT16_MAX) return;
    (void)book_layout_warm_neighbor(doc, (uint16_t)target, false, body_rect(), s_px, NULL, idle_input_pending, ctx);
}

static void reader_prefetch_neighbor_idle(app_ctx_t *ctx) {
    if (s_reader_panel != READER_PANEL_NONE || !reader_neighbor_allowed()) return;
    if (ctx->now_ms - s_last_turn_ms < 200 || idle_input_pending(ctx)) return;
    const size_t pages = book_layout_page_count(), page = s_reader_session.position.page;
    const size_t chapter = s_reader_session.position.chapter;
    if (!pages || page >= pages) return;
    // 提前一页时，先让同章边界帧完成；翻到边界则直接尝试邻章。
    // One page before a boundary, finish the edge frame first. At the edge, try the neighbor directly.
    const bool last = s_prefetch_reverse_edge;
    if (last) {
        if (!chapter || page > 1 || (page == 1 && !reader_prefetch_frame(0))) return;
    } else if (page + 1 != pages && !(page + 2 == pages && reader_prefetch_frame(page + 1))) return;
    uint32_t slice_idx, slice_cnt;
    if (book_layout_slice_info(&slice_idx, &slice_cnt, NULL) && (last ? slice_idx > 0 : slice_idx + 1 < slice_cnt)) return;
    const size_t target = last ? chapter - 1 : chapter + 1;
    const re_doc_t *doc = reader_session_document(&s_reader_session);
    if (!doc || doc->format != RE_DOC_EPUB || book_is_epub_comic() ||
        target >= book_chapter_count() || target > UINT16_MAX) return;
    const uint32_t gen = book_layout_generation();
    if (s_idle_neighbor.doc != doc || s_idle_neighbor.fragment != (uint16_t)target ||
        s_idle_neighbor.generation != gen) {
        s_idle_neighbor.doc = doc;
        s_idle_neighbor.fragment = (uint16_t)target;
        s_idle_neighbor.generation = gen;
        s_idle_neighbor.layout_done = false;
        s_idle_neighbor.art_done = false;
    }
    const EpdRect body = body_rect();
    if (!book_layout_neighbor_ready(doc, (uint16_t)target, body, s_px)) {
        if (s_idle_neighbor.layout_done) return;
        if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) < 4u * 1024u * 1024u) return;
        const bool ok = book_layout_warm_neighbor(doc, (uint16_t)target, last, body, s_px, NULL, idle_input_pending, ctx);
        if (ok || !idle_input_pending(ctx)) s_idle_neighbor.layout_done = true;
        return;
    }
    s_idle_neighbor.layout_done = true;
    if (last || s_idle_neighbor.art_done || reader_images_hidden()) return;
    book_layout_neighbor_art_t arts[4];
    const size_t art_count = book_layout_neighbor_page_images(doc, (uint16_t)target, false, arts, 4);
    for (size_t i = 0; i < art_count; ++i) {
        const esp_err_t err = reader_art_predecode_cached(target, arts[i].src, arts[i].width, arts[i].height,
                                                          idle_input_pending, ctx);
        if (err == ESP_ERR_NOT_FINISHED) return;
    }
    s_idle_neighbor.art_done = true;
}
#endif

static void reader_prefetch_idle(app_ctx_t *ctx) {
    size_t target;
    if (ctx->consumed || ctx->request_app || ctx->request_menu || ctx->request_return ||
        (ctx->touch && ctx->touch->touched)) return;
    if (reader_prefetch_target(&target) && !reader_prefetch_frame(target)) {
        reader_prefetch_work_idle(target);
        return;
    }
#ifdef ESP_PLATFORM
    if (s_reader_panel == READER_PANEL_TOOLS) reader_prefetch_tools_idle(ctx);
    else reader_prefetch_neighbor_idle(ctx);
#endif
}
static bool toc_current_anchor_offset(const char *anchor, size_t *offset) {
    return html_text_find_anchor(reader_session_content(&s_reader_session), anchor, strlen(anchor), offset);
}

static size_t current_toc_position(void) {
    size_t chapter_now = s_reader_session.position.chapter;
    size_t text_offset = reader_page_offset(s_reader_session.position.page), txt;
    if (book_navigation_txt_position(chapter_now, text_offset, &txt)) return txt;
    size_t count = book_navigation_count();
    size_t previous = SIZE_MAX, previous_chapter = 0, first = SIZE_MAX;
    size_t current = SIZE_MAX, best_offset = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t chapter = book_navigation_chapter(i);
        // 作者导航可不按 spine 排序；纯分组也没有章坐标。/ Authored order need not follow the spine, and groups have no chapter coordinate.
        if (chapter == SIZE_MAX || chapter > chapter_now) continue;
        if (chapter < chapter_now) {
            if (previous == SIZE_MAX || chapter > previous_chapter) { previous = i; previous_chapter = chapter; }
            continue;
        }
        if (first == SIZE_MAX) first = i;
        size_t offset = 0;
        const char *anchor = book_navigation_anchor(i);
        if (anchor && (!toc_current_anchor_offset(anchor, &offset) || offset > text_offset)) continue;
        if (current == SIZE_MAX || offset > best_offset || (i == s_selected_toc && offset == best_offset)) {
            current = i;
            best_offset = offset;
        }
    }
    return current != SIZE_MAX ? current : previous != SIZE_MAX ? previous : first;
}
static EpdRect open_error_button(void) {
    return (EpdRect){(UI_LOCK_WIDTH - 256) / 2, UI_LOCK_HEIGHT / 2 + 45, 256, 78};
}
static app_redraw_t dismiss_open_error(void) {
    s_open_error[0] = 0;
    return APP_REDRAW_PAGE;
}
static app_redraw_t open_error_gesture(const ui_gesture_event_t *ev) {
    return ev->type == UI_GESTURE_TAP && ui_rect_hit(open_error_button(), ev->x0, ev->y0)
        ? dismiss_open_error() : APP_REDRAW_NONE;
}
static bool open_error_input_owned(app_ctx_t *ctx) {
    (void)ctx;
    return s_view == OPENING || s_open_error[0] != 0;
}
static void draw_open_error(uint8_t *fb) {
    const EpdRect panel = {40, (UI_LOCK_HEIGHT - 300) / 2, UI_LOCK_WIDTH - 80, 300};
    ui_fill_round_rect(fb, panel, 18, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, panel, 18, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){panel.x + 32, panel.y + 25, panel.width - 64, 64},
                40, "无法打开图书", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){panel.x + 28, panel.y + 93, panel.width - 56, 80},
                32, s_open_error, EPD_DRAW_ALIGN_CENTER, false);
    EpdRect button = open_error_button();
    ui_fill_round_rect(fb, button, 14, UI_GRAY_BLACK);
    ui_text_box(fb, button, 32, "确定", EPD_DRAW_ALIGN_CENTER, true);
}
// “确认划线”弹窗：点按“保存”或“取消”，任一选择后都自动退出划线模式；几何在绘制与命中共用。
// Confirm-highlight dialog: tap Save or Cancel; either choice leaves sweep mode; shared geometry for paint and hit.
static EpdRect sweep_confirm_panel(void) {
    int width = READER_WIDTH - 88;
    if (width > 520) width = 520;
    if (width < 240) width = READER_WIDTH - 24;
    return (EpdRect){(READER_WIDTH - width) / 2, (READER_HEIGHT - 236) / 2, width, 236};
}
static EpdRect sweep_confirm_button(bool save) {
    const EpdRect panel = sweep_confirm_panel();
    const int gap = 16;
    int width = (panel.width - 112 - gap) / 2;
    if (width < 56) width = 56;
    const int x = save ? panel.x + 56 : panel.x + 56 + width + gap;
    return (EpdRect){x, panel.y + panel.height - 92, width, 64};
}
static void draw_sweep_confirm(uint8_t *fb) {
    if (!s_sweep_confirm) return;
    const EpdRect panel = sweep_confirm_panel();
    const EpdRect save = sweep_confirm_button(true);
    const EpdRect cancel = sweep_confirm_button(false);
    ui_fill_round_rect(fb, panel, 18, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, panel, 18, UI_GRAY_BLACK);
    ui_text_box(fb, (EpdRect){panel.x + 24, panel.y + 24, panel.width - 48, 54},
                32, "确认划线", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_box(fb, (EpdRect){panel.x + 24, panel.y + 84, panel.width - 48, 40},
                22, "选择后自动退出划线模式", EPD_DRAW_ALIGN_CENTER, false);
    ui_fill_round_rect(fb, save, 14, UI_GRAY_BLACK);
    ui_text_box(fb, save, 30, "保存", EPD_DRAW_ALIGN_CENTER, true);
    ui_fill_round_rect(fb, cancel, 14, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, cancel, 14, UI_GRAY_BLACK);
    ui_text_box(fb, cancel, 30, "取消", EPD_DRAW_ALIGN_CENTER, false);
}
static void render(app_ctx_t* ctx, uint8_t* fb) {
#if CONFIG_READER_PERF
    READER_PERF_SCOPE(READER_PERF_PAINT);
#endif
    lock_draw();
    ui_text_set_system_scale(s_view != READING);
    if (s_view == OPENING) {
        ui_clear_page(fb);
        ui_text_box(fb, (EpdRect){40, UI_LOCK_HEIGHT / 2 - 80, UI_LOCK_WIDTH - 80, 88},
                    38, s_reader_session.book.title, EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, open_error_button(), "取消", false);
        unlock_draw();
        return;
    }
    if (s_view == CATEGORIES) { category_draw(fb); unlock_draw(); return; }
    if (s_view == EDIT) { draw_editor(fb); unlock_draw(); return; }
    if (s_view == HIGHLIGHT_NOTE) { reader_annotations_note_paint(fb); unlock_draw(); return; }
    if (s_view == PRESET_RENAME) {
        reader_presets_draw_rename(fb);
        unlock_draw();
        return;
    }
    if (s_view == DICT_EDIT) { draw_dict_edit(fb); unlock_draw(); return; }
    if (s_view == SEARCH) { draw_search(fb); unlock_draw(); return; }
    if (s_view == BULK) { draw_bulk(fb, ctx->leaf); unlock_draw(); return; }
    if (s_view == MANAGE) {
        ui_clear_page(fb);
        ui_nav_status(fb);
        ui_nav_back(fb, 36, 79);
        ui_text_vc(fb, 342, 107, 34, "图书详情", EPD_DRAW_ALIGN_CENTER, false);
        ui_hairline(fb, 176, 36, 612, 0x70);
        draw_manage(fb);
        unlock_draw();
        return;
    }
    if (s_view == TOC) {
        book_toc_bookmark_item_t bm_items[BOOK_TOC_BOOKMARK_ROWS];
        book_toc_bookmarks_view_t bm_view;
        book_toc_highlight_item_t hl_items[BOOK_TOC_HIGHLIGHT_ROWS];
        book_toc_highlights_view_t hl_view;
        toc_build_bookmarks_view(&bm_view, bm_items);
        toc_build_highlights_view(&hl_view, hl_items);
        book_toc_render_view(fb, s_reader_session.book.title[0] ? s_reader_session.book.title : s_reader_session.book.chapter_title,
                             s_toc_tab, (int)app_settings_system_font_size(),
                             book_navigation_count(), s_toc_current, ctx->leaf,
                             s_text ? percent(s_reader_session.position.page) : 0u, s_message,
                             &bm_view, &hl_view);
        if (s_toc_jump_open)
            book_toc_render_jump(fb, s_toc_jump_mode, book_navigation_count(), s_toc_jump_percent,
                                 s_toc_jump_label, s_toc_jump_title);
        unlock_draw();
        return;
    }
    if (s_view == READING && s_text) {
        // 全屏编辑不重画被遮住的正文；有提示时仍走原合成顺序。
        // Skip the covered body in the full-screen editor; keep regular compositing for notices.
        if (s_reader_panel==READER_PANEL_CHROME_SETTINGS && !s_reader_notice[0] && !s_landscape_notice_open)
            draw_reader_panel(fb);
        else draw_reader_frame(fb,s_reader_session.position.page,NULL);
        if (s_sweep_confirm) draw_sweep_confirm(fb);
        unlock_draw();
        return;
    }
    ui_clear_page(fb);
    // 留白保持纯白，灰阶只由封面和书架材质生成，避免整块背景被当成灰色驱动。
    // Keep whitespace white; only covers and shelf materials create grays, avoiding gray drive over the whole background.
    ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,UI_NAV_TOP},UI_GRAY_WHITE,fb);
    // 题头和分页使用白底，避免整块灰底在进入书架时产生不必要的深色过渡。
    // Keep title and pagination white so entering the shelf does not drive an unnecessary gray-background transition.
    ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,SHELF_GRID_TOP},UI_GRAY_WHITE,fb);
    ui_fill_rect_fast((EpdRect){0,SHELF_PAGER_Y-16,UI_LOCK_WIDTH,UI_NAV_TOP-(SHELF_PAGER_Y-16)},UI_GRAY_WHITE,fb);
    ui_nav_status(fb);
    char category_title[BOOK_STORE_PATH_MAX];
    const int category_selected = book_shelf_categories_selected(&s_shelf_categories);
    if(s_shelf_selecting)snprintf(category_title,sizeof(category_title),ui_tr("已选 %u 本"),(unsigned)selected_count());
    else copy_text(category_title,sizeof(category_title),shelf_current_name());
    EpdRect title=s_shelf_selecting?(EpdRect){36,56,256,80}:shelf_category_title_rect();
    if(!s_shelf_selecting)title.width-=54;
    int title_px=34;
    if(!s_shelf_selecting && category_selected<2)
        while(title_px>12 && ui_text_fixed_width_px(ui_text_effective_px(title_px),category_title)>title.width)--title_px;
    fit_text(category_title,title_px,title.width);
    shelf_label(fb,title,title_px,category_title,false);
    int title_width=ui_text_fixed_width_px(ui_text_effective_px(title_px),category_title);
    if(!s_shelf_selecting)ui_draw_icon(fb,36+title_width+27,96,26,
        book_shelf_categories_menu_is_open(&s_shelf_categories) ? UI_ICON_CHEVRON_UP : UI_ICON_CHEVRON_DOWN,UI_GRAY_BLACK);
    draw_shelf_header_button(fb, shelf_manage_rect(), 0);
    draw_shelf_header_button(fb, shelf_import_rect(), 1);
    if(!s_shelf_selecting) draw_shelf_header_button(fb, shelf_header_action_rect(2), 2);
    if(!s_shelf_selecting && ui_header_bg_active())
        ui_header_bg_apply_fade(fb,(EpdRect){0,0,UI_LOCK_WIDTH,SHELF_GRID_TOP},NULL,SHELF_GRID_TOP,UI_HEADER_BG_FADE_OTHER_PX);
    if(s_shelf_selecting && category_selected>=2){
        EpdRect more=book_selection_rect(BOOK_SELECTION_MORE);
        ui_draw_control_frame(fb,more,8,selected_count()?0x50:0x90);
        ui_draw_icon(fb,more.x+more.width/2,more.y+more.height/2,34,UI_ICON_ELLIPSIS,selected_count()?0:0x90);
    }
    if(s_shelf_selecting){
        EpdRect filter=book_selection_rect(BOOK_SELECTION_FILTER);
        ui_draw_control_frame(fb,filter,8,0x50);
        shelf_label(fb,(EpdRect){52,184,280,76},24,shelf_current_name(),false);
        ui_draw_icon(fb,360,222,26,UI_ICON_CHEVRON_DOWN,0);
        book_selection_button(fb,book_selection_rect(BOOK_SELECTION_PAGE_ALL),22,"全选本页",s_visible_count>0,false);
    }
    const uint8_t style = app_settings_shelf_style();
    const bool notepad = style == APP_SHELF_STYLE_NOTEPAD;
    const bool show_titles = app_settings_shelf_show_titles(style);
    const bool show_cover_progress = app_settings_shelf_show_cover_progress(style);
    const int rows = shelf_rows(), first = ctx->leaf * rows;
    const bool notepad_fast = notepad && app_settings_main_fast_refresh();
    if (notepad) ui_notepad_paper(fb, s_shelf_selecting, notepad_fast);
    if (style == 5) {
        EpdRect list=s_shelf_selecting?(EpdRect){36,280,612,720}:(EpdRect){36,SHELF_LIST_TOP,612,4*SHELF_LIST_ROW_HEIGHT};
        ui_fill_round_rect(fb,list,20,UI_GRAY_WHITE);
        ui_draw_control_frame(fb,list,20,0x50);
    }
    for (int row = 0; row < rows; ++row) {
        int i = first + row;
        if (i >= s_visible_count) break;
        if (notepad) {
            const shelf_entry_t *item = &s_shelf[i];
            draw_notepad_row(fb, row, item, notepad_fast);
            continue;
        }
        EpdRect r = row_rect(row);
        // 紧凑多选布局不抬起封面，以免盖住上一行书名。
        // Skip lifting in the compact selection grid so covers cannot obscure captions above.
        if (s_pressed_control == row && !(s_shelf_selecting && show_titles))
            r.y -= style == 5 ? SHELF_LIST_BOUNCE_PX : SHELF_BOOK_LIFT_PX;
        draw_shelf_cover(fb, r, row, s_shelf[i].name, s_shelf[i].favorite);
        if (show_cover_progress)
            draw_shelf_progress_badge(fb, r, row, &s_shelf[i]);
        if (style == 5) draw_list_row(fb, row, &s_shelf[i]);
    }
    if (!notepad) draw_shelf_furniture(fb);
    if (show_titles) draw_shelf_titles(fb, first, rows);
    if (!s_visible_count && shelf_filter_active()) {
        const char *empty = "当前筛选没有图书";
        int epx = ui_text_fit_px(ui_text_effective_px(25), 580, 48, empty);
        ui_text_fixed_vc(fb, 342, s_initials_open ? 470 : 540, epx, empty, EPD_DRAW_ALIGN_CENTER, false);
    }
    if ((s_message[0] || s_shelf_warning[0]) && !(notepad && !s_shelf_selecting && !s_initials_open && shelf_filter_active())) {
        const int notice_y = notepad ? (s_shelf_selecting ? 995 : 1063) :
                             show_titles ? (s_shelf_selecting ? 260 : SHELF_PAGER_Y - 20) :
                                           (s_shelf_selecting ? 998 : 984);
        shelf_label(fb,(EpdRect){UI_MARGIN,notice_y,612,show_titles ? 20 : 22},17,
                    s_message[0]?s_message:s_shelf_warning,false);
    }
    if(!notepad && app_settings_main_refresh_mode()==APP_MAIN_REFRESH_NORMAL){
        // 32列对齐后的封面/书架区；顶部状态栏、题头、底部抽屉和下方分页不做黑色强整理。
        // Aligned cover/furniture area; status, title, bottom drawer and pagination never enter the dark settling pass.
        EpdRect artwork=s_shelf_selecting?(EpdRect){0,272,UI_LOCK_WIDTH,736}:(EpdRect){0,SHELF_GRID_TOP,UI_LOCK_WIDTH,SHELF_PAGER_Y-SHELF_GRID_TOP};
        const int drawer_band_end = UI_SHELF_INITIALS_TOP & ~31;
        if (s_initials_open && artwork.y + artwork.height > drawer_band_end)
            artwork.height = drawer_band_end - artwork.y;
        display_main_transition_gray_bands(&artwork,1);
    }
    if (s_shelf_selecting) {
        for(int row=0;!notepad && row<shelf_rows() && ctx->leaf*shelf_rows()+row<s_visible_count;++row){
            EpdRect card=row_rect(row);
            if (s_initials_open && card.y >= UI_SHELF_INITIALS_TOP) continue;
            EpdRect check={card.x+12,card.y+10,38,38};
            ui_fill_round_rect(fb,check,5,UI_GRAY_WHITE);ui_draw_control_frame(fb,check,5,0);
            if(s_shelf[ctx->leaf*shelf_rows()+row].selected)ui_draw_icon(fb,check.x+19,check.y+19,32,UI_ICON_CHECK,0);
        }
    }
    if (s_initials_open) {
        const ui_shelf_initials_view_t view = shelf_initials_view();
        ui_shelf_initials_draw(fb, &view);
    } else {
        draw_shelf_pager(fb, s_visible_count, ctx->leaf, leaves());
        if(s_shelf_selecting) {
            char selected[64];snprintf(selected,sizeof(selected),ui_tr("查看已选 (%u)"),selected_count());
            book_selection_button(fb,book_selection_rect(BOOK_SELECTION_REVIEW),26,selected,true,false);
            snprintf(selected,sizeof(selected),ui_tr("归类 %u 本"),selected_count());
            book_selection_button(fb,book_selection_rect(BOOK_SELECTION_SUBMIT),28,selected,selected_count()>0,true);
        } else {
            draw_shelf_filter_pill(fb);
            ui_nav_draw(fb,1);
        }
    }
    if (book_shelf_categories_menu_is_open(&s_shelf_categories)) draw_category_menu(fb);
    if (s_open_error[0]) draw_open_error(fb);
    unlock_draw();
}
static EpdRect reader_status_area(void) {
    return (EpdRect){0, 0, READER_WIDTH, reader_area().y};
}
static bool reader_status_visible(void) {
    // 只更新当前可见的状态栏或页眉。
    // Update only a visible status bar or header.
    return s_view==READING && s_text &&
        (app_settings_reader_statusbar() || s_chrome_visible[0]);
}
static void reader_status_paint(uint8_t *fb) {
    EpdRect area=reader_status_area();
    ui_fill_rect_fast(area,UI_GRAY_WHITE,fb);
    if (app_settings_reader_statusbar()) ui_nav_status(fb);
    draw_reader_header(fb);
    if (reader_header_marked()) reader_view_bookmark(fb, body_rect(), area.height, READER_WIDTH);
#if MOGO_READER_NIGHT_27
    if (reader_night_active()) reader_night_invert(fb, area);
    else
#endif
    if (reader_background_path()[0]) ui_reader_background_paint(fb, area, true);
}
// 阅读页单独记录已推屏电量，快捷栏的绘制不能代替页眉更新。
// Track presented reader power independently so quick-layer painting cannot acknowledge the header.
static int reader_status_power(void) {
    const pmu_snapshot_t *pmu = device_power_get();
    return (pmu_battery_percent(pmu) + 1) * 2 + (pmu_battery_charging(pmu) ? 1 : 0);
}
// 只在已有翻页请求中准备顶部，空闲分钟或电量变化不产生显示请求；页眉含页码/进度等
// 翻页相关槽位时，合成文本指纹随翻页变化，顶部带照样推屏。
// Prepare status only for an existing turn; idle minute/power changes never request output. When
// the header carries turn-dependent slots such as page or progress, the composed-text fingerprint
// changes with the turn and the top band still presents.
static bool reader_status_prepare(app_ctx_t *ctx, app_redraw_t redraw, int64_t minute, int power,
                                  uint32_t chrome) {
    if (redraw!=APP_REDRAW_AREA || !reader_status_visible() || s_reader_cleanup ||
        s_reader_panel!=READER_PANEL_NONE || s_toolbar || s_clear_confirm ||
        (minute==s_reader_clock_minute && power==s_reader_power &&
         s_reader_chrome_fp_valid && chrome==s_reader_chrome_fp)) return false;
    const EpdRect body=reader_area();
    if (s_area.x!=body.x || s_area.y!=body.y || s_area.width!=body.width || s_area.height!=body.height) return false;
    lock_draw(); reader_status_paint(ctx->fb); unlock_draw();
    return true;
}
// 正文是否是纯文字画面：插图页保留原来的整页差分，不让归一表的字芯推黑改动图片灰阶。
// 阅读背景正文不再排除，关闭面板/快捷栏时与其他文字页一样走完整归一，统一字芯与抗锯齿边缘。
// Whether the body is a plain text frame: image pages keep the ordinary page differential
// so the normalize pass's black pushes cannot shift their picture grays. Reading-background
// text pages run full normalization on close so glyph cores and antialiased edges stay uniform.
static bool reader_text_body(void) {
    return book_layout_page_image_count(s_reader_session.position.page) == 0;
}
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
static void reader_memory_snapshot(const char *event) {
    if (!reader_perf_memory_ready()) return;
    reader_memory_stats_t stats = {0};
    ttf_font_memory_stats(&stats);
    book_layout_memory_stats(&stats);
    reader_prefetch_memory_stats(&stats);
    ui_reader_background_memory_stats(&stats);
    const html_text_t *chapter = reader_session_content(&s_reader_session);
    stats.chapter = reader_memory_owned(chapter->utf8) + reader_memory_owned(chapter->changes) +
        reader_memory_owned(chapter->slice_blocks) +
        reader_memory_owned(chapter->images) + reader_memory_owned(chapter->runs) +
        reader_memory_owned(chapter->links) + reader_memory_owned(chapter->anchors) +
        reader_memory_owned(chapter->strings);
    for (size_t i = 0; i < chapter->image_count; ++i)
        stats.chapter += reader_memory_owned(chapter->images[i]);
    stats.page_images = reader_art_memory_bytes(reader_memory_owned);
#ifdef ESP_PLATFORM
    stats.page_images += s_rich_note.images.committed;
    stats.layout += s_rich_note.layout.committed+s_rich_note.target.committed;
#endif
    stats.shelf_ui = reader_memory_owned(s_shelf) + reader_memory_owned(s_guard_cache) +
        reader_memory_owned(s_editor_cover);
    for (unsigned i = 0; i < BOOK_SHELF_COVER_SLOTS; ++i) {
        const book_shelf_cover_t *cover = book_shelf_covers_slot(&s_shelf_covers, i);
        stats.shelf_ui += reader_memory_owned(cover->gray) + reader_memory_owned(cover->fast_bits);
    }
    reader_perf_memory(event, &stats);
    reader_source_memory_stats_t source = {0};
    book_source_memory_stats(&source);
    reader_perf_source_memory(event, &source);
}
#endif

static bool shelf_author_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const unsigned rows = s_shelf_author_rows;
    s_shelf_author_rows = 0;
    if (!rows || redraw != APP_REDRAW_AREA || ctx->request_app || s_view != SHELF) return false;
    const enum EpdDrawError err = display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, s_area, DISPLAY_REFRESH_DEFAULT);
    guard_draw_result(ctx->hl, err);
    if (err == EPD_DRAW_SUCCESS) {
        const int count = shelf_rows(), first = ctx->leaf * count;
        for (int r = 0; r < count && first + r < s_visible_count; ++r)
            if (rows & (1u << r)) s_shelf[first + r].author_pending = false;
    } else s_shelf_author_retry_ms = ctx->now_ms + 1000;
    return true;
}

static bool reader_font_picker_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const bool pending = reader_font_picker_take_refresh();
    if (!pending || redraw != APP_REDRAW_AREA || s_view != READING ||
        s_reader_panel != READER_PANEL_FONT_PICKER || ctx->request_app) return false;
    // 翻页只准备当前页预览并局部刷新底部字体面板，避免重绘整页正文。
    // Page flips prepare only the visible page's previews and refresh only the bottom sheet without repainting the book body.
    lock_draw();
    app_font_prepare_reader_panel();
    prepare_font_picker_previews();
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    draw_font_picker(ctx->fb);
    app_font_end_reader_panel(saved_font);
    unlock_draw();
    const int top = reader_font_picker_top();
    const EpdRect area = {0, top, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - top};
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, area, DISPLAY_REFRESH_DEFAULT));
    return true;
}

static bool reader_presets_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const reader_presets_event_t refresh = reader_presets_take_refresh();
    if (refresh == READER_PRESET_PANEL_IDLE || redraw != APP_REDRAW_AREA || s_view != READING ||
        s_reader_panel != READER_PANEL_TYPOGRAPHY_PRESETS || ctx->request_app) {
        return false;
    }
    if (refresh == READER_PRESET_PANEL_FEEDBACK) {
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    // 弹层切换、保存与删除只重绘并局刷底部预设抽屉，不重绘整页正文。
    // Modal toggles, saves and deletes repaint and locally refresh only the bottom presets sheet.
    lock_draw();
    app_font_prepare_reader_panel();
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    draw_reader_presets_sheet(ctx->fb);
    app_font_end_reader_panel(saved_font);
    unlock_draw();
    const EpdRect area = {0, UI_READER_PRESETS_SHEET_TOP, UI_LOCK_WIDTH,
                          UI_LOCK_HEIGHT - UI_READER_PRESETS_SHEET_TOP};
    // 沿用阅读无黑闪 GL16 差分波形局刷底部抽屉，避免 DISPLAY_REFRESH_DETAIL 触发默认波形黑闪。
    // Use the non-flashing reader GL16 differential intent for the bottom sheet instead of DISPLAY_REFRESH_DETAIL.
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_READER_BODY, area, DISPLAY_REFRESH_DEFAULT));
    return true;
}

static bool reader_chapter_scrubber_present(app_ctx_t *ctx, app_redraw_t redraw);
static bool toc_jump_present(app_ctx_t *ctx, app_redraw_t redraw);

static bool present(app_ctx_t* ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_NONE && redraw != APP_REDRAW_DONE && reader_orientation_sync())
        redraw = APP_REDRAW_FULL;
    // 开关标记只对本次推屏有效：提前返回也不留给下一帧。
    // The toggle flag applies to this present only; consume it even on an early return.
    const bool tools_toggle = s_reader_tools_toggle;
    const int cached = s_turn_cached;
    const char *turn_op = s_turn_op;
    s_turn_op = NULL;
    s_turn_cached = -1;
    s_reader_tools_toggle = false;
    if (reader_slider_present(ctx, redraw)) return true;
    if (reader_chapter_scrubber_present(ctx, redraw)) return true;
    if (toc_jump_present(ctx, redraw)) return true;
    if (shelf_author_present(ctx, redraw)) return true;
    bool tools_band = false;
    if (s_dictionary_feedback_pending && redraw == APP_REDRAW_AREA) {
        s_dictionary_feedback_pending = false;
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    if(reader_indent_present(ctx,redraw))return true;
    if (reader_font_picker_present(ctx, redraw)) return true;
    if (reader_presets_present(ctx, redraw)) return true;
    if (s_toc_partial_pending) {
        s_toc_partial_pending = false;
        if (redraw == APP_REDRAW_AREA && s_view == TOC && s_presented_view == TOC && !ctx->request_app) {
            render(ctx, ctx->fb);
            guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_MAIN_SCROLL, s_area, DISPLAY_REFRESH_DEFAULT));
            return true;
        }
    }
    if(s_shelf_key_paint_pending && redraw==APP_REDRAW_AREA && s_view==SHELF && !ctx->request_app){
        s_shelf_key_paint_pending=false;
        guard_draw_result(ctx->hl,display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    // 输入不准备封面或正文；候选停顿只整理词栏，不累计整页清屏次数。
    // Input skips cover/body preparation; idle candidate settling affects only its strip and not whole-page cleanup counting.
    if (redraw == APP_REDRAW_AREA && (s_view == EDIT || s_view == SEARCH || s_view == CATEGORIES || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME || s_view == DICT_EDIT)) {
        if (s_input_settle) {
            guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_SETTLE, s_area, DISPLAY_REFRESH_DEFAULT));
            s_input_settle = false;
            s_du_count = 0;
            return true;
        }
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, s_mode == MODE_DU ? DISPLAY_REFRESH_FEEDBACK : DISPLAY_REFRESH_DETAIL, s_area, DISPLAY_REFRESH_DEFAULT));
        s_du_count = 0;
        return true;
    }
    if (redraw == APP_REDRAW_NONE || redraw == APP_REDRAW_DONE || ctx->request_app) return true;
    if (s_presented_view != (int)s_view && redraw == APP_REDRAW_AREA) redraw = APP_REDRAW_PAGE;
    // 开书首帧走整屏 GC16：差分只驱动变化像素，首页深灰边线与文字会留下浅灰残影，
    // 全像素黑白循环才能把旧画面彻底擦掉。
    // Present the first frame after opening a book as a whole-screen GC16: a differential
    // drives changed pixels only and leaves the previous page's dark lines as gray ghosts;
    // a full-pixel black/white cycle erases the old frame.
#if MOGO_READER_NIGHT_27
    // 关闭亮色遮罩时重建夜间基准，不走白底文字局刷。/ Rebuild the dark baseline when closing light overlays; skip the day-text partial pass.
    if (s_view == READING && s_text && reader_night_active() &&
        s_reader_panel == READER_PANEL_NONE && !s_dictionary_view.open &&
        s_highlight_menu.mode == UI_HL_MENU_NONE && !s_toolbar && !s_clear_confirm &&
        (s_presented_panel != READER_PANEL_NONE || s_dictionary_presented ||
         (s_reader_notice_presented && !s_reader_notice[0] && !s_landscape_notice_open))) {
        display_request_full_refresh();
        redraw = APP_REDRAW_FULL;
    }
#endif
    const bool save_entry = s_reader_entry_full && s_view == READING && reader_save_after_entry();
    if (s_reader_entry_full) {
        s_reader_entry_full = false;
        if (s_view == READING) redraw = APP_REDRAW_FULL;
    }
    if ((s_view == SHELF || s_view == MANAGE) &&
        !(redraw == APP_REDRAW_AREA && (s_shelf_feedback_pending || s_cover_batch_present_pending))) {
        prepare_covers(ctx);
        gather_cover_entry(ctx);
    }
    if (ctx->request_app) return true;
    const bool any_notice = s_reader_notice[0] != 0 || s_landscape_notice_open;
    if (s_view == READING && s_text) {
        (void)ui_reader_background_prepare(reader_background_path());
        prepare_inline_image();
        const bool panel_text = s_reader_panel != READER_PANEL_NONE || any_notice;
        if (panel_text || s_presented_panel != READER_PANEL_NONE || s_reader_notice_presented) {
            lock_draw();
            if (panel_text) app_font_prepare_reader_panel();
            else app_font_release_reader_panel();
            if (s_reader_panel == READER_PANEL_FONT_PICKER) prepare_font_picker_previews();
            unlock_draw();
        }
    }
    int64_t start = esp_timer_get_time();
    const int64_t frame_minute=ui_nav_clock_minute();
    const int frame_power=reader_status_power();
    const uint32_t frame_chrome=s_view == READING && s_text ? reader_chrome_fingerprint() : 0;
    if (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) render(ctx, ctx->fb);
    const bool status_pending=reader_status_prepare(ctx,redraw,frame_minute,frame_power,frame_chrome);
    // 本地细点阵挡板已是黑白目标，不注册灰区，省去暂存和第二轮GL16。
    // Local fine-dot guards are already BW targets; omit gray bands to skip staging and the second GL16 pass.
    if (s_view == SHELF && s_shelf_page_pending) display_main_transition_shelf_page();
    s_shelf_page_pending = false;
    enum EpdDrawError err;
    bool image_gray_refresh = s_reader_image_refresh_pending && s_view == READING &&
        s_reader_panel == READER_PANEL_NONE && !s_toolbar && !s_clear_confirm;
    // 每张图至少占正文带 15%，单页最多六张；仅保存上次成功出图的坐标，不借用位图或预绘资源。
    // Each large image occupies at least 15% of the band. Keep up to six rectangles per page, never bitmap borrows.
    enum { ART_LIMIT = DISPLAY_ART_REGIONS_PER_PAGE };
    static struct {
        EpdRect rects[ART_LIMIT];
        unsigned count;
        int rotation;
        uint32_t generation;
        size_t chapter,page;
    } previous_art;
    EpdRect regions[2*ART_LIMIT];
    const size_t chapter=s_reader_session.position.chapter, page=s_reader_session.position.page;
    const bool art_body=s_view==READING && s_text && !reader_images_hidden() && !reader_art_first_comic();
    const EpdRect body=reader_area();
    const bool paints_body=redraw==APP_REDRAW_PAGE || redraw==APP_REDRAW_FULL ||
        (s_area.x<=body.x && s_area.y<=body.y && s_area.x+s_area.width>=body.x+body.width &&
         s_area.y+s_area.height>=body.y+body.height);
    const unsigned current_count=art_body && paints_body && reader_image_slots(page)>0
        ? reader_view_art_regions(page,body,body.y+s_margin[MARGIN_TOP],app_settings_book_background_path()[0]!=0,
                                  (body.width*body.height*15+99)/100,regions,ART_LIMIT) : 0;
    const int rotation=epd_get_rotation();
    const uint32_t generation=book_layout_generation();
    unsigned region_count=0;
    if ((current_count || previous_art.count) && art_body && paints_body && s_presented_view==(int)READING &&
        s_reader_panel==READER_PANEL_NONE &&
        !s_toolbar && !s_clear_confirm && !tools_toggle && !any_notice && !s_dictionary_view.open &&
        !s_dictionary_selection.active && s_highlight_menu.mode==UI_HL_MENU_NONE &&
        (image_gray_refresh || previous_art.page!=page || previous_art.chapter!=chapter ||
         previous_art.generation!=generation)) {
        region_count=current_count;
        if (previous_art.count && previous_art.rotation==rotation) {
            memcpy(regions+region_count,previous_art.rects,previous_art.count*sizeof(*regions));
            region_count+=previous_art.count;
        }
    }
    const reader_present_request_t output_request = {
#if MOGO_READER_NIGHT_27
        .night_turn = s_night_turn_pending && reader_night_active() &&
            s_reader_panel == READER_PANEL_NONE && !s_dictionary_view.open &&
            s_highlight_menu.mode == UI_HL_MENU_NONE && !s_toolbar && !s_clear_confirm && !any_notice,
        .night_manual_clean = s_night_manual_clean_pending && reader_night_active(),
#endif
        .refresh = redraw == APP_REDRAW_AREA ? READER_PRESENT_AREA :
                   redraw == APP_REDRAW_FULL ? READER_PRESENT_FULL : READER_PRESENT_PAGE,
        .mode = s_mode, .page_mode = APP_PAGE_REFRESH_MODE,
        .art_regions = regions, .art_count = region_count,
        .area = s_area, .body_area = body, .status_area = reader_status_area(), .footer_area = progress_rect(),
        .tools_area = reader_tools_area(),
        .screen_area = {0, 0, READER_WIDTH, READER_HEIGHT},
        .water_dir = s_water_turn_dir,
        .reading = s_view == READING, .reader_body = s_view == READING && s_text,
        .prior_reader = s_presented_view == (int)READING,
        .image_page = reader_image_slots(s_reader_session.position.page) > 0,
        .image_gray_refresh = image_gray_refresh,
        .comic_page = image_gray_refresh && reader_art_first_comic(),
        .water_effect = !reader_night_active() && app_settings_reader_turn_effect() == 1,
        .cleanup = s_reader_cleanup, .tools_toggle = tools_toggle,
        .closing_tools_to_text = s_presented_panel == READER_PANEL_TOOLS &&
            s_reader_panel == READER_PANEL_NONE && reader_text_body(),
        .closing_panel_to_text = (s_presented_panel != READER_PANEL_NONE || s_dictionary_presented) &&
            s_reader_panel == READER_PANEL_NONE && !s_dictionary_view.open && reader_text_body(),
        .closing_notice = s_reader_notice_presented && !any_notice,
        .feedback = s_view == SHELF && s_shelf_feedback_pending,
        .turn_pending = s_reader_turn_pending,
        .water_turn_pending = s_water_turn_pending,
        .status_pending = status_pending, .footer_pending = s_reader_footer_pending,
        .footer_strong = s_reader_footer_strong,
        .hold_gray = normalize_hold_gray(ctx),
    };
    // 先收齐界面查询，再把书源和字库独占借给本次推屏的预绘任务。
    // Finish UI queries before lending the source and fonts exclusively to this presentation's worker.
    const uint32_t full_before = display_full_refresh_count();
    const unsigned pages = output_request.reader_body ? (unsigned)book_layout_page_count() : 0;
    const bool opening_tools = s_reader_panel == READER_PANEL_TOOLS && s_presented_panel != READER_PANEL_TOOLS;
    const char *op = opening_tools ? "tools_open" :
                     output_request.closing_tools_to_text ? "tools_close" :
                     s_reader_panel != READER_PANEL_NONE ? "panel" :
                     turn_op ? turn_op : "body";
    bool prep = kick_prep();
    if (output_request.reader_body)
        system_log_reader_begin(op, (unsigned)chapter, (unsigned)page + 1, pages, cached, prep);
    int64_t drawn = esp_timer_get_time();
#if CONFIG_READER_PERF
    reader_perf_scope_t display_scope = reader_perf_scope_begin(READER_PERF_DISPLAY);
#endif
    reader_present_result_t output = reader_present_output(ctx->hl, &output_request);
    err = output.error;
    tools_band = output.tools_band;
    int64_t displayed = esp_timer_get_time();
#if CONFIG_READER_PERF
    reader_perf_scope_end(&display_scope);
    reader_perf_scope_t join_scope = reader_perf_scope_begin(READER_PERF_JOIN);
#endif
    reader_prefetch_end(prep);
#if CONFIG_READER_PERF
    reader_perf_scope_end(&join_scope);
#endif
    if (redraw == APP_REDRAW_AREA && s_mode == MODE_DU &&
        !s_reader_cleanup && !image_gray_refresh && !s_shelf_feedback_pending) {
        s_du_area = s_du_count ? ui_rect_union(s_du_area, s_area) : s_area;
        ++s_du_count;
        s_du_ms = esp_timer_get_time() / 1000;
    } else s_du_count = 0;
    if (output_request.reader_body) {
        ESP_LOGI(TAG, "op=%s chapter=%u page=%u/%u cached=%d prep=%d paint=%u draw=%lld display=%lld join=%lld ms",
                 op, (unsigned)chapter, (unsigned)page + 1, pages, cached, (int)prep,
                 cached < 0 ? 0u : s_turn_paint_ms, (drawn - start) / 1000,
                 (displayed - drawn) / 1000, (esp_timer_get_time() - displayed) / 1000);
    }
    // 不在借用字库时写 Flash；即使显示报错也要提交已成功打开的书位，不能等到下一次输入。
    // Never write flash while fonts are lent. Commit an opened position even on display failure, before the next input.
    if (save_entry) {
        save_progress();
    }
    if (!output.defer_error_recovery) guard_draw_result(ctx->hl, err);
    if (output_request.reader_body) system_log_reader_end();
    // 本次推屏（含欠载恢复或唤醒全刷）实际完成整屏全刷后，同步归零周期全刷计数，避免下一翻连发全刷。
    // Reset the periodic cleanup counter whenever this presentation completed a whole-screen full refresh (including recovery/wake).
    if (s_view == READING && display_full_refresh_count() != full_before) s_turns = 0;
#if CONFIG_READER_PERF
    reader_perf_frame_end(err == EPD_DRAW_SUCCESS);
#endif
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    reader_memory_snapshot("present");
#endif
    book_shelf_covers_ack(&s_shelf_covers,
        (s_view == SHELF || s_view == MANAGE) && err == EPD_DRAW_SUCCESS,
        (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) && shelf_cover_frame_ready(),
        s_cover_batch_present_pending);
    book_shelf_covers_ack(&s_category_covers,
        s_view == CATEGORIES && s_category_ui.screen == CATEGORY_BOOKS && err == EPD_DRAW_SUCCESS,
        (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) && !book_shelf_covers_pending(&s_category_covers), false);
    if (err==EPD_DRAW_SUCCESS && reader_status_visible() && !tools_band &&
        (redraw==APP_REDRAW_PAGE || redraw==APP_REDRAW_FULL || s_reader_cleanup || output.status_updated)) {
        s_reader_clock_minute=frame_minute;
        s_reader_power=frame_power;
        s_reader_chrome_fp=frame_chrome;
        s_reader_chrome_fp_valid=true;
    }
    const bool reader_frame_ok = err == EPD_DRAW_SUCCESS && s_view == READING && s_text &&
        s_reader_panel == READER_PANEL_NONE && !s_toolbar && !s_clear_confirm && !s_landscape_notice_open &&
        !s_dictionary_selection.active && !s_dictionary_view.open &&
        book_layout_page_image_count(s_reader_session.position.page) == 0;
    const bool body_updated = !tools_band && paints_body;
    if (err!=EPD_DRAW_SUCCESS || !art_body) previous_art.count=0;
    else if (body_updated) {
        previous_art.count=current_count;
        previous_art.rotation=rotation;
        previous_art.generation=generation;
        previous_art.chapter=chapter;
        previous_art.page=page;
        if (current_count) memcpy(previous_art.rects,regions,current_count*sizeof(*regions));
    }
    reader_excerpt_presented(reader_frame_ok && reader_image_slots(s_reader_session.position.page) == 0 &&
        !s_reader_notice[0] && !s_dictionary_notice_until, body_updated);
    s_reader_text_frame = reader_frame_ok && !reader_background_path()[0];
    s_reader_stable_frame = reader_frame_ok;
    s_reader_cleanup = false;
    s_reader_image_refresh_pending = false;
    s_presented_view = (int)s_view;
    s_presented_panel = (int)s_reader_panel;
#ifdef ESP_PLATFORM
    reader_prefetch_tools_presented(err == EPD_DRAW_SUCCESS);
#endif
    s_chapter_scrubber_presented = s_view == READING && s_reader_panel == READER_PANEL_TOOLS && s_chapter_scrubber_open;
    if (err == EPD_DRAW_SUCCESS && (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL))
        s_dictionary_presented = s_view == READING && (s_dictionary_view.open || s_highlight_menu.mode != UI_HL_MENU_NONE);
    if (err == EPD_DRAW_SUCCESS && (!tools_band || s_view != READING) &&
        (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL || output_request.closing_notice))
        s_reader_notice_presented = s_view == READING && any_notice;
    s_reader_footer_pending = false;
    s_reader_footer_strong = false;
    s_water_turn_pending = false;
    s_shelf_feedback_pending = false;
    s_cover_batch_present_pending = false;
    s_reader_turn_pending = false;
#if MOGO_READER_NIGHT_27
    s_night_turn_pending = s_night_manual_clean_pending = false;
#endif
    s_mode = MODE_GL16;
    if (body_updated)
        reader_progress_note_frame(err == EPD_DRAW_SUCCESS && reader_checkpoint_visible());
    return true;
}
static app_redraw_t paint_reading(app_ctx_t* ctx, enum EpdDrawMode mode) {
#if CONFIG_READER_PERF
    READER_PERF_SCOPE(READER_PERF_PAINT);
#endif
    s_water_turn_pending = false;
    s_reader_turn_pending = false;
#if MOGO_READER_NIGHT_27
    s_night_turn_pending = s_night_manual_clean_pending = false;
#endif
    int64_t started = esp_timer_get_time();
    (void)ui_reader_background_prepare(reader_background_path());
    prepare_inline_image();
    s_reader_image_refresh_pending = !reader_images_hidden() &&
        reader_image_slots(s_reader_session.position.page) > 0 && reader_art_has_buffers();
    lock_draw();
    const uint8_t *prepared = NULL;
    if (!s_toolbar && !s_clear_confirm) {
        prepared = reader_prefetch_frame(s_reader_session.position.page);
        if (!prepared && reader_prefetch_resume(s_reader_session.position.page)) prepared = reader_prefetch_frame(s_reader_session.position.page);
    }
    bool cached = prepared != NULL;
    draw_reader_frame(ctx->fb,s_reader_session.position.page,prepared);
    // 下一页可能预渲染于数分钟前，复制后以当前时间重绘状态栏。
    // A prefetched page can be minutes old; replace its status with the current time.
    if (cached && reader_status_visible()) reader_status_paint(ctx->fb);
    unlock_draw();
    s_turn_op = NULL;
    s_turn_cached = cached;
    s_turn_paint_ms = (unsigned)((esp_timer_get_time() - started) / 1000);
    s_area = reader_area();
    s_reader_footer_pending = s_chrome_visible[1] || s_reader_progress_bar;
    s_mode = mode;
    return APP_REDRAW_AREA;
}

/* ---- 文件与进度 / Files and progress ---- */
typedef struct {
    size_t chapter;
    char** images;
    size_t count;
} reader_dims_ctx_t;
static reader_dims_ctx_t s_reader_dims_ctx;

// 排版统一先探测图片文件头；书源负责晚帧头与 SVG 包装的回退。/ Probe image headers first during layout; the source handles late frames and SVG wrappers.
static bool reader_image_dims(void* ctx, int image, int* width, int* height) {
    const reader_dims_ctx_t* c = (const reader_dims_ctx_t*)ctx;
    if (!c || image < 0 || (size_t)image >= c->count) return false;
    unsigned w = 0, h = 0;
    if (book_chapter_image_dimensions(c->chapter, c->images[image], &w, &h) != ESP_OK || !w || !h) return false;
    if (width) *width = (int)w;
    if (height) *height = (int)h;
    return true;
}
#ifdef ESP_PLATFORM
static bool reader_image_source_dims(void *ctx,const char *path,int *width,int *height) {
    const reader_dims_ctx_t *c=ctx;
    unsigned w=0,h=0;
    if (!c || book_chapter_image_dimensions(c->chapter,path,&w,&h)!=ESP_OK ||
        !w || !h || w>UINT16_MAX || h>UINT16_MAX) return false;
    *width=(int)w; *height=(int)h;
    return true;
}
#endif
static void flush_ticket_stats(void) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
    READER_PERF_SCOPE(READER_PERF_CLOSE_TICKET);
#endif
    uint32_t seconds = s_stats_pending_ms / 1000;
    if (!seconds && !s_stats_pending_turns) return;
    if (book_ticket_record(seconds, s_stats_pending_turns) == ESP_OK) {
        s_stats_pending_ms -= seconds * 1000;
        s_stats_pending_turns = 0;
    }
}
static void track_ticket_stats_at(app_ctx_t* ctx, bool allow_flush, unsigned chapter, int pct) {
    if (s_view != READING || !s_text) { s_stats_last_ms = ctx->now_ms; return; }
    if (s_stats_last_ms > 0 && ctx->now_ms >= s_stats_last_ms &&
        ctx->now_ms - s_stats_last_ms <= 5000 &&
        ctx->now_ms - s_stats_activity_ms <= 300000 && !s_toolbar) {
        uint32_t elapsed = (uint32_t)(ctx->now_ms - s_stats_last_ms);
        s_stats_pending_ms += elapsed;
        s_session_read_ms += elapsed;
        app_reading_journal_record(s_reader_session.book.path,s_reader_session.book.title,
            s_reader_session.book.file_size,chapter,elapsed,0,pct);
    } else if (allow_flush) (void)app_reading_journal_poll();
    s_stats_last_ms = ctx->now_ms;
    if (allow_flush && s_stats_pending_ms >= 30000) flush_ticket_stats();
}
static void track_ticket_stats_impl(app_ctx_t* ctx, bool allow_flush) {
    track_ticket_stats_at(ctx, allow_flush, (unsigned)s_reader_session.position.chapter,
                          s_view == READING && s_text ? (int)percent(s_reader_session.position.page) : -1);
}
static void track_ticket_stats(app_ctx_t* ctx) {
    track_ticket_stats_impl(ctx, true);
}
static void reader_bind_chapter(void) {
    const html_text_t *content = reader_session_content(&s_reader_session);
    s_text = content->utf8;
    s_text_len = content->len;
    s_images = content->images;
    s_image_count = content->image_count;
}
/* 打开书时的排版基准，用于判断本书排版是否被改动过。/ Baseline layout at open, to detect per-book edits. */
static reader_preset_t s_book_layout_baseline;
static bool s_book_layout_baseline_valid;
/* 本书排版与已保存基线不同就立刻写快照，并把基线推进到刚保存的内容。 */
/* Save a snapshot whenever this book's layout differs from the saved baseline, then advance the baseline. */
static void reader_persist_book_layout(void) {
    if (!s_reader_session.book.path[0] || !s_book_layout_baseline_valid ||
        reader_preset_matches_current(&s_book_layout_baseline)) return;
    reader_preset_t snapshot;
    reader_preset_capture_current(&snapshot, NULL);
    if (book_layout_profile_save(s_reader_session.book.path, &snapshot) == ESP_OK)
        s_book_layout_baseline = snapshot;
}
static void free_book(void) {
    // 仅当本书排版被用户改动过时才写入快照；未改动的书下次打开回到出厂默认排版。
    // Only persist when this book's layout was actually edited; untouched books reopen with the factory default layout.
    if (s_reader_session.book.path[0] && s_book_layout_baseline_valid &&
        !reader_preset_matches_current(&s_book_layout_baseline)) {
        reader_preset_t snapshot;
        reader_preset_capture_current(&snapshot, NULL);
        (void)book_layout_profile_save(s_reader_session.book.path, &snapshot);
    }
    s_book_layout_baseline_valid = false;
#ifdef ESP_PLATFORM
    reader_close_rich_note();
    re_nav_clear(&s_reader_controller.links);
    s_reader_controller.hidden.direction=0;
#endif
    ui_reader_bg_sheet_close();
    reader_chapter_scrubber_reset();
    reader_bookmarks_close();
    highlights_snapshot_clear();
    book_ticket_set_live(NULL);
    dictionary_cancel();
    reader_sweep_reset(&s_sweep);
    reader_selection_cancel(&s_sweep_selection);
    s_sweep_confirm = false;
    s_sweep_sel_start = s_sweep_sel_end = 0;
    (void)book_excerpt_flush(s_reader_session.book.path);
    book_excerpt_reset(); s_excerpt_forward = false;
    flush_ticket_stats();
    {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_CLOSE_JOURNAL);
#endif
        (void)app_reading_journal_flush();
    }
    e0470_page_turn_release();
    s_water_turn_pending = false;
    reader_auto_turn_stop();
    s_reader_notice[0] = 0;
    s_landscape_notice_open = s_landscape_notice_mute = false;
    s_reader_turn_pending = s_reader_text_frame = s_reader_stable_frame = false;
    {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_CLOSE_RELEASE);
#endif
        reader_controller_close_document(&s_reader_session,&s_checkpoint);
    }
    reader_bind_chapter();
    s_reader_dims_ctx = (reader_dims_ctx_t){0};
    s_chapter_heading_title[0] = s_chapter_heading_label[0] = 0;
    s_turn_op = NULL;
    s_turn_cached = -1;
    s_reader_image_refresh_pending = false;
#ifdef ESP_PLATFORM
    s_tools_neighbor_due_ms = 0;
    s_prefetch_reverse_edge = false;
    memset(&s_idle_neighbor, 0, sizeof(s_idle_neighbor));
#endif
    s_selected_toc = s_toc_current = SIZE_MAX;
    s_toc_tab = BOOK_TOC_TAB_CHAPTERS;
    s_toc_partial_pending = false;
    book_toc_clear();
    s_jump_offset = SIZE_MAX;
    display_orientation_set(DISPLAY_ORIENTATION_PORTRAIT);
    s_orientation = (reader_orientation_t){.locked = s_reader_locked_orientation};
    s_orientation_retry_ms = 0;
    book_layout_set_image_bleed_width(app_settings_book_background_path()[0] ? 0 : UI_LOCK_WIDTH);
    {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_CLOSE_FONT);
#endif
        app_font_activate_system();
    }
#if MOGO_READER_NIGHT_27
    app_font_suppress_reading_antialias(false);
#endif
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    reader_memory_snapshot("book_closed");
#endif
}
static void release_page_images(void) {
    reader_art_release();
}

static void prepare_inline_image(void) {
    reader_art_prepare(s_reader_session.position.chapter,s_reader_session.position.page,
                       s_images,s_image_count,reader_images_hidden(),invalidate_prep);
}

#ifdef ESP_PLATFORM
static const uint8_t *reader_native_image_pixels(size_t page,unsigned slot,uint16_t *w,uint16_t *h) {
    return reader_art_native_pixels(s_reader_session.position.chapter,page,slot,w,h);
}
#endif

typedef struct {
    reader_dims_ctx_t dims;
} chapter_layout_undo_t;

static __attribute__((noinline)) void chapter_begin_layout(size_t chapter,char **images,size_t count) {
    lock_draw();
    invalidate_prep();
    s_reader_dims_ctx=(reader_dims_ctx_t){chapter,images,count};
    book_layout_set_image_dims(reader_image_dims,&s_reader_dims_ctx);
#ifdef ESP_PLATFORM
    book_layout_set_native_image_pixels(reader_native_image_pixels);
    book_layout_set_native_image_source_dims(reader_image_source_dims);
#endif
}

static void chapter_restore_images(void *ctx) {
    const chapter_layout_undo_t *undo = ctx;
    // 候选章释放前恢复图片借用。/ Restore image borrows before freeing the candidate.
    s_reader_dims_ctx = undo->dims;
    book_layout_set_image_dims(reader_image_dims, &s_reader_dims_ctx);
}


#ifdef ESP_PLATFORM
static esp_err_t reader_slice_apply(void *ctx,size_t chapter,uint32_t slice,const re_xpointer_t *target,
    size_t old_target,html_text_t *shadow,bool last) {
    (void)ctx;
    reader_dims_ctx_t previous=s_reader_dims_ctx;
    const size_t prior_chapter=s_reader_session.position.chapter;
    const bool was_sliced=s_reader_session.sliced;
    chapter_begin_layout(chapter,NULL,0);
    esp_err_t err=reader_controller_load_slice(&s_reader_session,chapter,slice,target,old_target,shadow,body_rect(),s_px,last);
    if (err!=ESP_OK) {
        s_reader_dims_ctx=previous;
        unlock_draw();
        return err;
    }
    reader_close_rich_note();
    reader_bind_chapter();
    s_jump_page=s_reader_session.position.page; s_jump_offset=SIZE_MAX;
    if (target) (void)book_layout_native_landing(target,(uint16_t)chapter,&s_jump_offset);
    else if (old_target!=SIZE_MAX) {
        uint32_t local;
        if (book_layout_slice_local_offset((uint32_t)old_target,&local)) {
            const html_text_t *content=reader_session_content(&s_reader_session);
            while (local && local<content->len && ((uint8_t)content->utf8[local]&0xc0u)==0x80u) --local;
            s_jump_offset=local;
        }
    }
    if (prior_chapter!=chapter || !was_sliced || !s_reader_session.book.chapter_title[0]) {
        s_selected_toc=SIZE_MAX;
        if (book_chapter_title_cached(chapter,s_reader_session.book.chapter_title,sizeof(s_reader_session.book.chapter_title))!=ESP_OK)
            snprintf(s_reader_session.book.chapter_title,sizeof(s_reader_session.book.chapter_title),ui_tr("第 %u 节"),(unsigned)chapter+1);
    }
    s_chapter_heading_title[0]=s_chapter_heading_label[0]=0;
    reader_font_layout_capture(&s_font_layout);
    s_message[0]=0;
    unlock_draw();
    release_page_images(); prepare_inline_image();
    return ESP_OK;
}
static esp_err_t reader_slice_load(app_ctx_t *ctx,size_t chapter,uint32_t slice,const re_xpointer_t *target,bool last) {
    return reader_slice_apply(ctx,chapter,slice,target,SIZE_MAX,NULL,last);
}
#endif

static void chapter_begin_flat(void *context, reader_chapter_t *candidate) {
    chapter_layout_undo_t *undo = context;
    undo->dims = s_reader_dims_ctx;
    chapter_begin_layout(candidate->fragment,candidate->content.images,candidate->content.image_count);
}

static void chapter_end_flat(void *context, reader_chapter_result_t result,
                             const reader_chapter_t *candidate, size_t jump_offset, bool clear_toc) {
    (void)context;
    // 恢复切片也可能换掉正文缓冲；即使最终排版失败，页面也不得继续借用旧指针。
    // Restoring a slice can replace its body even if page preparation then fails; drop stale UI borrows.
    reader_bind_chapter();
    if (result != READER_CHAPTER_APPLIED) {
        unlock_draw();
        return;
    }
    const size_t chapter = candidate->fragment;
    release_page_images();
    if (clear_toc) s_selected_toc = SIZE_MAX;
    copy_text(s_chapter_heading_title,sizeof(s_chapter_heading_title),candidate->display_title);
    copy_text(s_chapter_heading_label,sizeof(s_chapter_heading_label),candidate->display_label);
    s_jump_offset = jump_offset;
    s_jump_page = s_reader_session.position.page;
    if(candidate->toc_title[0]) copy_text(s_reader_session.book.chapter_title,sizeof(s_reader_session.book.chapter_title),candidate->toc_title);
    else if (book_chapter_title(chapter, s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title)) != ESP_OK)
        snprintf(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), ui_tr("第 %u 节"), (unsigned)chapter + 1);
    reader_font_layout_capture(&s_font_layout);
    s_message[0] = 0;
    unlock_draw();
    prepare_inline_image();
    // 开书这条链上有解析、解压和字体装载，栈曾经在这里溢出过；留一个可观测的水位。
    // 顺带量一下章节排完后的 PSRAM 余量：书内字体的装载预算要靠这个数来定，不能靠估。
    // Parsing, inflate and face loading all ride this chain, and it overflowed once before;
    // keep the headroom observable. The PSRAM left after a chapter is laid out is also the
    // number the face budget should be derived from rather than guessed.
    ESP_LOGI(TAG, "chapter %u stack free %u psram free %u largest %u", (unsigned)chapter,
             (unsigned)uxTaskGetStackHighWaterMark(NULL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}

static bool reader_load_chapter(app_ctx_t *ctx, size_t chapter, size_t offset,
                                bool last_page, const char *anchor, size_t source_offset,
                                bool keep_session_on_layout_loss, const reader_proportional_seek_t *seek,
                                const re_xpointer_t *saved) {
    dictionary_cancel();
#ifdef ESP_PLATFORM
    reader_close_rich_note();
#endif
    chapter_layout_undo_t undo;
    const reader_chapter_load_ops_t ops = {
        .context = &undo, .rect = body_rect(), .px = s_px,
        .begin_flat = chapter_begin_flat, .end_flat = chapter_end_flat,
        .rollback = {.ctx = &undo, .restore_images = chapter_restore_images},
#ifdef ESP_PLATFORM
        .load_slice = reader_slice_apply, .proportional_images = !reader_images_hidden(),
#endif
    };
    const reader_chapter_request_t request = {
        .chapter = chapter, .offset = offset, .anchor = anchor, .source_offset = source_offset,
        .seek = seek, .saved = saved, .last = last_page,
    };
    const reader_load_result_t r = reader_controller_load_chapter(&s_reader_session, &request, &ops);
    if (r.state == READER_LOAD_READY_CLEAR_TOC) s_selected_toc = SIZE_MAX;
    if (r.state == READER_LOAD_READY || r.state == READER_LOAD_READY_CLEAR_TOC) return true;
    if (r.state == READER_LOAD_READ_FAILED) ESP_LOGW(TAG, "chapter load failed: %s", esp_err_to_name(r.error));
    if (r.state == READER_LOAD_READ_FAILED || r.state == READER_LOAD_TARGET_FAILED) {
        copy_text(s_message, sizeof(s_message), "加载失败，请检查存储卡后重试");
        return false;
    }
    // 预设试排的调用方会用旧设置恢复；普通跳转仍在失去页表时关书。
    // Preset trials restore under the old settings; ordinary navigation still closes on layout loss.
    if (r.state == READER_LOAD_LOST && !keep_session_on_layout_loss) {
        free_book();
        s_view = SHELF;
        ctx->leaf = 0;
    }
    copy_text(s_message, sizeof(s_message), "排版失败：内存不足或章节过长");
    return false;
}
static bool load_chapter_at_impl(app_ctx_t *ctx, size_t chapter, size_t offset,
                                bool last_page, const char *anchor, size_t source_offset,
                                bool keep_session_on_layout_loss) {
    return reader_load_chapter(ctx,chapter,offset,last_page,anchor,source_offset,keep_session_on_layout_loss,NULL,NULL);
}
static bool load_chapter_at(app_ctx_t *ctx, size_t chapter, size_t offset,
                            bool last_page, const char *anchor, size_t source_offset) {
    return load_chapter_at_impl(ctx, chapter, offset, last_page, anchor, source_offset, false);
}

static bool load_chapter(app_ctx_t* ctx, size_t chapter, size_t offset, bool last_page) {
    return load_chapter_at(ctx, chapter, offset, last_page, NULL, SIZE_MAX);
}
// 按书源字节比例导航；与目录跳转共用加载、排版及失败恢复。
// Navigate by source-byte proportion through the same layout and rollback as TOC navigation.
static bool load_chapter_byte_target(app_ctx_t *ctx,size_t chapter,uint32_t ch_start,uint32_t ch_end,
                                     uint32_t target_byte,bool last_page) {
    const reader_proportional_seek_t seek={.start=ch_start,.end=ch_end,.target=target_byte};
    return reader_load_chapter(ctx,chapter,0,last_page,NULL,SIZE_MAX,false,&seek,NULL);
}
static bool reader_turn_load(void *context, size_t chapter, bool last) {
    return load_chapter(context, chapter, 0, last);
}
static reader_hidden_status_t reader_scan_hidden_to(void *ctx, int direction, size_t chapters) {
    const reader_turn_ops_t ops = {.context = ctx, .load = reader_turn_load};
    const reader_hidden_status_t status=reader_turn_skip_hidden(&s_reader_session.position,direction,chapters,
        book_layout_page_count,book_layout_page_is_hidden_image,&ops).status;
#ifdef ESP_PLATFORM
    if (status==READER_HIDDEN_VISIBLE && !reader_prepare_page(s_reader_session.position.page)) return READER_HIDDEN_FAILED;
#endif
    return status;
}
static reader_hidden_status_t skip_hidden_image_pages(app_ctx_t *ctx, int direction) {
    return reader_scan_hidden_to(ctx, direction, book_chapter_count());
}

typedef struct {
    reader_turn_origin_t layout;
    size_t toc, jump_offset, jump_page;
    char title[sizeof(s_reader_session.book.chapter_title)];
} reader_jump_origin_t;

static bool reader_jump_has_text(void) { return s_text!=NULL; }
static void reader_capture_layout_origin(reader_turn_origin_t *origin) {
    *origin=(reader_turn_origin_t){.position=s_reader_session.position,
        .offset=reader_page_offset(s_reader_session.position.page),.slice=UINT32_MAX};
#ifdef ESP_PLATFORM
    origin->slice=reader_excerpt_slice();
    origin->identity=book_layout_slice_is_identity();
    origin->compatible=origin->slice!=UINT32_MAX && reader_session_has_legacy_slice(&s_reader_session);
    origin->has_legacy=origin->compatible &&
        book_layout_slice_legacy_offset((uint32_t)origin->offset,&origin->legacy) &&
        book_layout_native_position(origin->offset,(uint16_t)origin->position.chapter,&origin->structured);
#endif
}
static void reader_capture_jump_origin(reader_jump_origin_t *origin) {
    reader_capture_layout_origin(&origin->layout);
    origin->toc=s_selected_toc;
    origin->jump_offset=s_jump_offset;
    origin->jump_page=s_jump_page;
    memcpy(origin->title,s_reader_session.book.chapter_title,sizeof(origin->title));
}
static reader_jump_origin_t reader_jump_origin(void) {
    reader_jump_origin_t origin;
    reader_capture_jump_origin(&origin);
    return origin;
}

static bool reader_reload_layout_origin(void *ctx,size_t chapter,size_t offset) {
    return load_chapter(ctx,chapter,offset,false);
}
#ifdef ESP_PLATFORM
static bool reader_origin_is_compatible(void) { return reader_session_has_legacy_slice(&s_reader_session); }
static bool reader_reload_slice_origin(void *ctx,const reader_turn_origin_t *origin) {
    return reader_controller_restore_slice(&s_reader_session,origin,reader_slice_apply,ctx)==ESP_OK;
}
#endif
static reader_turn_restore_ops_t reader_origin_ops(app_ctx_t *ctx) {
    return (reader_turn_restore_ops_t){.context=ctx,.active=reader_jump_has_text,.load=reader_reload_layout_origin,
        .pages=book_layout_page_count,.hidden=book_layout_page_is_hidden_image,
#ifdef ESP_PLATFORM
        .slice=reader_excerpt_slice,.compatible=reader_origin_is_compatible,
        .identity=book_layout_slice_is_identity,.load_slice=reader_reload_slice_origin,.prepare=reader_prepare_page,
#endif
    };
}
// 布局交还由翻页事务负责；页面只恢复目录题签、显式跳转提示和图片缓存。
// The turn transaction restores the layout; the page restores only TOC labels, explicit jump hints and image caches.
static bool reader_restore_origin_layout(app_ctx_t *ctx,const reader_jump_origin_t *origin,bool visible) {
    const reader_turn_restore_ops_t ops=reader_origin_ops(ctx);
    if (!reader_turn_restore_origin(&s_reader_session.position,&origin->layout,visible,&ops)) return false;
    s_selected_toc=origin->toc;
    s_jump_offset=origin->jump_offset;
    s_jump_page=origin->jump_page;
    memcpy(s_reader_session.book.chapter_title,origin->title,sizeof(origin->title));
    invalidate_prep();
    prepare_inline_image();
    return true;
}
// 只有可见落点能成功；失败时恢复原页，无法恢复时退回书架而不保存临时位置。
// Only visible landings succeed; restore the origin on failure, or close without saving the transient position.
static bool reader_restore_jump_origin(app_ctx_t *ctx,const reader_jump_origin_t *origin) {
    if (reader_restore_origin_layout(ctx,origin,true)) return true;
    if (s_text) free_book();
    s_view = SHELF;
    ctx->leaf = 0;
    return false;
}
#ifdef ESP_PLATFORM
typedef struct {
    app_ctx_t *app;
    reader_jump_origin_t origin;
} reader_jump_context_t;
static bool reader_jump_probe(const re_xpointer_t *target,reader_landing_t *out) {
    size_t offset=0;
    if (!book_layout_native_landing(target,target->fragment,&offset)) return false;
    size_t page=book_layout_page_for_offset(offset);
    if (page>=book_layout_page_count() || book_layout_page_is_hidden_image(page) || !reader_prepare_page(page)) return false;
    *out=(reader_landing_t){.page=page,.offset=offset};
    return true;
}
static bool reader_jump_load(void *context,const re_xpointer_t *target,bool sliced) {
    reader_jump_context_t *jump=context;
    return sliced?reader_slice_load(jump->app,target->fragment,0,target,false)==ESP_OK:
        reader_load_chapter(jump->app,target->fragment,0,false,NULL,SIZE_MAX,false,NULL,target);
}
static void reader_jump_restore(void *context) {
    reader_jump_context_t *jump=context;
    (void)reader_restore_jump_origin(jump->app,&jump->origin);
}
static bool reader_jump_uses_slice(size_t fragment) {
    return (s_reader_session.sliced && fragment==s_reader_session.position.chapter) || reader_controller_requires_slices(fragment);
}
static bool reader_structural_land(app_ctx_t *ctx,reader_jump_mode_t mode,const re_xpointer_t *target) {
    if (!s_text) return false;
    reader_jump_context_t jump={.app=ctx,.origin=reader_jump_origin()};
    const reader_jump_ops_t ops={.context=&jump,.sliced=reader_jump_uses_slice,
        .probe=reader_jump_probe,.load=reader_jump_load,.restore=reader_jump_restore};
    re_xpointer_t origin;
    bool have_origin=mode==READER_JUMP_FOLLOW && reader_record_link_origin(&origin);
    reader_landing_t landing;
    if (!reader_controller_jump(&s_reader_controller,mode,jump.origin.layout.position.chapter,book_chapter_count(),
                                target,have_origin?&origin:NULL,&ops,&landing)) return false;
    const size_t page=landing.page;
    s_reader_session.position.page=page;
    s_jump_offset=landing.offset; s_jump_page=page;
    s_selected_toc=SIZE_MAX;
    invalidate_prep();
    prepare_inline_image();
    reader_excerpt_reposition();
    s_reader_footer_pending=s_reader_footer_strong=s_water_turn_pending=s_reader_turn_pending=false;
    s_reader_text_frame=s_reader_stable_frame=false;
    s_reader_image_refresh_pending=!reader_images_hidden() && reader_image_slots(page)>0 && reader_art_has_buffers();
    save_progress();
    return true;
}
#endif
// 纯内存刷新目标进度预览，拖动滑杆期间绝不读取 TF 卡或解压 EPUB。
// Refresh target-progress preview from RAM only; dragging never performs card I/O or EPUB inflation.
static void toc_jump_update_preview(void) {
    s_toc_jump_label[0] = 0;
    s_toc_jump_title[0] = 0;
    if (s_toc_jump_mode != BOOK_TOC_JUMP_MODE_PROGRESS) return;
    const size_t chapters=book_chapter_count(), nav_count=book_navigation_count();
    reader_progress_target_t target;
    if (!reader_turn_progress_target(chapters,book_total_bytes(),s_toc_jump_percent,book_chapter_byte_offset,&target)) return;
    const size_t target_ch=target.chapter;
    size_t nav=SIZE_MAX;
    if (book_kind() == BOOK_KIND_TXT && target_ch == s_reader_session.position.chapter && s_text && s_text_len) {
        const size_t at=target.last?s_text_len:book_offset_from_bytes(target.begin,target.end,target.byte,s_text_len);
        (void)book_navigation_txt_position(target_ch,at,&nav);
    }
    if (nav==SIZE_MAX) nav=reader_turn_progress_navigation(&target,nav_count,book_navigation_chapter,book_navigation_source_offset);
    if (target.first)
        copy_text(s_toc_jump_label, sizeof(s_toc_jump_label), ui_tr("目标位置 · 全书开头"));
    else if (target.last)
        copy_text(s_toc_jump_label, sizeof(s_toc_jump_label), ui_tr("目标位置 · 全书末尾"));
    else
        snprintf(s_toc_jump_label,sizeof(s_toc_jump_label),ui_tr("目标位置 · 第 %u / %u 节"),
                 (unsigned)(nav==SIZE_MAX?target_ch:nav)+1,(unsigned)(nav==SIZE_MAX?chapters:nav_count));
    if (nav == SIZE_MAX || book_navigation_title_cached(nav, s_toc_jump_title, sizeof(s_toc_jump_title)) != ESP_OK ||
        !s_toc_jump_title[0]) {
        if (book_chapter_title_cached(target_ch, s_toc_jump_title, sizeof(s_toc_jump_title)) != ESP_OK ||
            !s_toc_jump_title[0]) {
            size_t shown = nav != SIZE_MAX ? nav + 1 : target_ch + 1;
            snprintf(s_toc_jump_title, sizeof(s_toc_jump_title), ui_tr("第 %u 节"), (unsigned)shown);
        }
    }
}
static bool toc_progress_select_local(size_t page) {
    lock_draw();
    invalidate_prep();
    const bool ready=book_layout_prepare_page(page);
    if (ready) {
        s_reader_session.position.page=page;
        s_jump_offset=SIZE_MAX;
        s_jump_page=page;
        s_selected_toc=SIZE_MAX;
        s_message[0]=0;
    }
    unlock_draw();
    return ready;
}
static bool toc_progress_load(void *ctx,const reader_progress_target_t *target) {
    const bool loaded=load_chapter_byte_target(ctx,target->chapter,target->begin,target->end,target->byte,target->last);
#ifdef ESP_PLATFORM
    // 比例跳转以整页为落点；精确目录和续读偏移不经过这里。/ The scrubber lands on a page; exact TOC and resume offsets do not use this callback.
    if (loaded && s_reader_session.identity) s_jump_offset=SIZE_MAX;
#endif
    return loaded;
}
static reader_hidden_status_t toc_progress_scan(void *ctx,int direction) {
    return skip_hidden_image_pages(ctx,direction);
}
static bool toc_jump_to_progress(app_ctx_t *ctx, int pct) {
    reader_progress_target_t target;
    if (!reader_turn_progress_target(book_chapter_count(),book_total_bytes(),pct,book_chapter_byte_offset,&target)) return false;
    save_progress();
    set_reader_view(READING);
    if (s_view!=READING) return false;
    const reader_jump_origin_t origin=reader_jump_origin();
    const reader_turn_restore_ops_t restore=reader_origin_ops(ctx);
    const reader_progress_landing_ops_t ops={.context=ctx,.select=toc_progress_select_local,.load=toc_progress_load,
        .capture=reader_capture_layout_origin,.restore=&restore,.scan=toc_progress_scan,.has_text=reader_jump_has_text,
        .page_for_offset=book_layout_page_for_offset};
    size_t local_pages=book_layout_page_count();
#ifdef ESP_PLATFORM
    if (s_reader_session.sliced) local_pages=0;
#endif
    const reader_turn_result_t land=reader_turn_land_progress(&s_reader_session.position,&target,s_text,s_text_len,local_pages,&ops);
    if (land!=READER_TURN_MOVED) {
        const bool keep=land==READER_TURN_EDGE?reader_restore_jump_origin(ctx,&origin):s_text!=NULL;
        set_reader_view(keep?TOC:SHELF);
        s_reader_panel=READER_PANEL_NONE;
        return false;
    }
    prepare_inline_image();
    reader_excerpt_reposition();
    size_t toc = current_toc_position();
    s_selected_toc = toc;
    if (toc != SIZE_MAX) {
        char entry_title[sizeof(s_reader_session.book.chapter_title)];
        if (book_navigation_title(toc, entry_title, sizeof(entry_title)) == ESP_OK && entry_title[0])
            copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), entry_title);
    }
    s_reader_chrome_fp_valid = false;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = false;
    s_reader_text_frame = s_reader_stable_frame = false;
    s_reader_tools_toggle = false;
    s_view = READING;
    s_reader_panel = READER_PANEL_NONE;
    reader_chapter_scrubber_reset();
    save_progress();
    invalidate_prep();
    return true;
}

static EXT_RAM_BSS_ATTR reader_jump_origin_t s_chapter_scrubber_origin_jump;
static EXT_RAM_BSS_ATTR reader_jump_origin_t s_chapter_scrubber_rollback;

static unsigned reader_chapter_sliced_percent(size_t page) {
#ifdef ESP_PLATFORM
    uint32_t slice = 0, slices = 0, begin = 0, end = 0;
    const uint32_t ch_start = book_chapter_byte_offset(s_reader_session.position.chapter);
    const uint32_t ch_end = chapter_end();
    if (ch_end > ch_start && book_layout_slice_info(&slice, &slices, NULL) && book_layout_slice_bytes(&begin, &end)) {
        const uint32_t ch_len = ch_end - ch_start;
        return reader_controller_slice_percent(ch_len, 0, ch_len, begin, end, page, book_layout_page_count(),
                                               slice + 1 == slices);
    }
#else
    (void)page;
#endif
    return 0;
}

static bool reader_chapter_progress_snapshot(reader_controls_chapter_progress_t *out) {
    if (!out) return false;
    *out = (reader_controls_chapter_progress_t){0};
    if (s_view != READING || !s_text) return false;
#ifdef ESP_PLATFORM
    if (s_reader_session.sliced) {
        const uint32_t ch_start = book_chapter_byte_offset(s_reader_session.position.chapter);
        const uint32_t ch_end = chapter_end();
        if (ch_end <= ch_start) return false;
        out->active = true;
        out->sliced = true;
        out->current = reader_chapter_sliced_percent(s_reader_session.position.page);
        out->total = 100u;
        return true;
    }
#endif
    const size_t pages = book_layout_page_count();
    if (pages <= 1) return false;
    size_t page = s_reader_session.position.page;
    if (page >= pages) page = pages - 1;
    out->active = true;
    out->sliced = false;
    out->current = (unsigned)(page + 1);
    out->total = (unsigned)pages;
    return true;
}

static bool reader_chapter_scrubber_available(void) {
    reader_controls_chapter_progress_t progress = {0};
    return reader_chapter_progress_snapshot(&progress);
}

static unsigned reader_chapter_scrubber_total(void) {
    if (s_chapter_scrubber_sliced) return 100u;
    const size_t pages = book_layout_page_count();
    return pages > 1 ? (unsigned)pages : 1u;
}

static unsigned reader_chapter_scrubber_current_value(void) {
    if (s_chapter_scrubber_sliced) return reader_chapter_sliced_percent(s_reader_session.position.page);
    const size_t pages = book_layout_page_count();
    if (!pages) return 1u;
    size_t page = s_reader_session.position.page;
    if (page >= pages) page = pages - 1;
    return (unsigned)(page + 1);
}

static bool reader_chapter_scrubber_can_undo(void) {
    if (!s_chapter_scrubber_open || s_reader_session.position.chapter != s_chapter_scrubber_origin_chapter)
        return false;
    if (s_chapter_scrubber_sliced) {
        return s_reader_session.position.page != s_chapter_scrubber_origin_page ||
               reader_excerpt_slice() != s_chapter_scrubber_origin_jump.layout.slice ||
               reader_chapter_scrubber_current_value() != s_chapter_scrubber_origin;
    }
    return s_reader_session.position.page != s_chapter_scrubber_origin_page;
}

static void reader_chapter_scrubber_snapshot(reader_controls_chapter_scrubber_t *out) {
    if (!out) return;
    const unsigned total = reader_chapter_scrubber_total();
    const unsigned current = reader_chapter_scrubber_current_value();
    *out = (reader_controls_chapter_scrubber_t){
        .sliced = s_chapter_scrubber_sliced,
        .dragging = s_chapter_scrubber_dragging,
        .can_undo = reader_chapter_scrubber_can_undo(),
        .value = s_chapter_scrubber_dragging ? s_chapter_scrubber_preview : current,
        .total = total,
        .origin = s_chapter_scrubber_origin,
    };
}

static app_redraw_t reader_chapter_scrubber_open_now(void) {
    reader_controls_chapter_progress_t progress = {0};
    if (!reader_chapter_progress_snapshot(&progress)) return APP_REDRAW_NONE;
    s_chapter_scrubber_open = true;
    s_chapter_scrubber_dragging = false;
    s_chapter_scrubber_feedback_pending = false;
    s_chapter_scrubber_sliced = progress.sliced;
    s_chapter_scrubber_origin = progress.current;
    s_chapter_scrubber_preview = progress.current;
    s_chapter_scrubber_shown = progress.current;
    s_chapter_scrubber_origin_chapter = s_reader_session.position.chapter;
    s_chapter_scrubber_origin_page = s_reader_session.position.page;
    s_chapter_scrubber_origin_jump = reader_jump_origin();
    s_chapter_scrubber_next_preview_ms = 0;
    s_reader_tools_toggle = true;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_chapter_scrubber_close_to_bar(void) {
    if (!s_chapter_scrubber_open) return APP_REDRAW_NONE;
    reader_chapter_scrubber_reset();
    s_reader_tools_toggle = true;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static size_t reader_chapter_scrubber_find_visible_page(size_t target, size_t pages) {
    if (!pages || target >= pages) return SIZE_MAX;
    if (!book_layout_page_is_hidden_image(target)) return target;
    for (size_t d = 1; d < pages; ++d) {
        if (target + d < pages && !book_layout_page_is_hidden_image(target + d)) return target + d;
        if (target >= d && !book_layout_page_is_hidden_image(target - d)) return target - d;
    }
    return SIZE_MAX;
}

static app_redraw_t reader_chapter_scrubber_commit_finish(app_ctx_t *ctx) {
    ctx->user_activity = true;
    s_stats_activity_ms = ctx->now_ms;
    prepare_inline_image();
    reader_excerpt_reposition();
    size_t toc = current_toc_position();
    if (toc != SIZE_MAX) {
        s_selected_toc = toc;
        char entry_title[sizeof(s_reader_session.book.chapter_title)];
        if (book_navigation_title(toc, entry_title, sizeof(entry_title)) == ESP_OK && entry_title[0])
            copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), entry_title);
    }
    s_reader_chrome_fp_valid = false;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = false;
    s_reader_text_frame = s_reader_stable_frame = false;
    s_reader_tools_toggle = false;
    s_chapter_scrubber_shown = reader_chapter_scrubber_current_value();
    reader_queue_jump_landing();
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_chapter_scrubber_commit_value(app_ctx_t *ctx, unsigned value) {
    if (s_view != READING || !s_text || s_reader_panel != READER_PANEL_TOOLS || !s_chapter_scrubber_open)
        return APP_REDRAW_NONE;
    if (!s_chapter_scrubber_sliced) {
        const size_t pages = book_layout_page_count();
        if (pages <= 1) return APP_REDRAW_NONE;
        if (value < 1u) value = 1u;
        if (value > (unsigned)pages) value = (unsigned)pages;
        const size_t target = reader_chapter_scrubber_find_visible_page((size_t)(value - 1u), pages);
        if (target == SIZE_MAX || target == s_reader_session.position.page) return APP_REDRAW_NONE;
        if (!toc_progress_select_local(target)) return APP_REDRAW_NONE;
        return reader_chapter_scrubber_commit_finish(ctx);
    }
    if (value > 100u) value = 100u;
    const size_t ch = s_reader_session.position.chapter;
    const uint32_t ch_start = book_chapter_byte_offset(ch);
    const uint32_t ch_end = chapter_end();
    if (ch_end <= ch_start) return APP_REDRAW_NONE;
    const uint32_t ch_len = ch_end - ch_start;
    const uint32_t target_byte = ch_start + (uint32_t)((uint64_t)ch_len * value / 100u);
    const bool last = value >= 100u;
    s_chapter_scrubber_rollback = reader_jump_origin();
    if (!load_chapter_byte_target(ctx, ch, ch_start, ch_end, target_byte, last)) {
        (void)reader_restore_jump_origin(ctx, &s_chapter_scrubber_rollback);
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
#ifdef ESP_PLATFORM
    if (s_reader_session.identity) s_jump_offset = SIZE_MAX;
#endif
    if (book_layout_page_is_hidden_image(s_reader_session.position.page)) {
        reader_hidden_status_t st = skip_hidden_image_pages(ctx, last ? -1 : 1);
        if (st != READER_HIDDEN_VISIBLE || s_reader_session.position.chapter != ch) {
            (void)reader_restore_jump_origin(ctx, &s_chapter_scrubber_rollback);
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
    }
    return reader_chapter_scrubber_commit_finish(ctx);
}

static app_redraw_t reader_chapter_scrubber_undo(app_ctx_t *ctx) {
    if (!reader_chapter_scrubber_can_undo()) return APP_REDRAW_NONE;
    if (!s_chapter_scrubber_sliced)
        return reader_chapter_scrubber_commit_value(ctx, (unsigned)(s_chapter_scrubber_origin_page + 1));
    if (!reader_restore_jump_origin(ctx, &s_chapter_scrubber_origin_jump)) return APP_REDRAW_NONE;
    return reader_chapter_scrubber_commit_finish(ctx);
}

static app_redraw_t reader_chapter_scrubber_step(app_ctx_t *ctx, int delta) {
    if (!s_chapter_scrubber_open || !delta) return APP_REDRAW_NONE;
    const unsigned cur = reader_chapter_scrubber_current_value();
    const unsigned min_v = s_chapter_scrubber_sliced ? 0u : 1u;
    const unsigned max_v = reader_chapter_scrubber_total();
    unsigned next = cur;
    if (delta < 0) next = cur > min_v ? cur - 1u : min_v;
    else next = cur < max_v ? cur + 1u : max_v;
    if (next == cur) return APP_REDRAW_NONE;
    return reader_chapter_scrubber_commit_value(ctx, next);
}
/* 把当前阅读 settings 同步到排版引擎与页面本地参数。
   Sync current reader settings into the layout engine and local page parameters.
   开书应用快照后必须调用：否则只有字号被 reader_open_run 刷新，边距、行距、字重、缩进、
   阅读线、页眉页脚等仍停留在上一本书/全局遗留的引擎参数，表现为"另一种预设"。
   Required after applying a per-book snapshot on open: otherwise only the font size is
   refreshed by reader_open_run, while margins, leading, weight, indent, reading line and
   chrome stay at the previous book's engine values. */
static void reader_sync_layout_engine(void) {
    const bool night = reader_night_active();
    s_px = app_settings_book_px();
    s_margin[MARGIN_LEFT] = app_settings_book_margin_left();
    s_margin[MARGIN_RIGHT] = app_settings_book_margin_right();
    s_margin[MARGIN_TOP] = app_settings_book_margin_top();
    s_margin[MARGIN_BOTTOM] = app_settings_book_margin_bottom();
    s_line_spacing = app_settings_book_line_spacing();
    s_chrome_visible[0] = app_settings_reader_chrome_visible(0);
    s_chrome_visible[1] = app_settings_reader_chrome_visible(1);
    s_chrome_height[0] = app_settings_reader_chrome_height(0);
    s_chrome_height[1] = app_settings_reader_chrome_height(1);
    s_reader_progress_bar = app_settings_reader_progress_bar();
    ttf_set_stroke_adjust_fine(app_settings_book_weight_fine());
    app_font_suppress_reading_antialias(night);
    book_layout_set_weak_antialias(!night && app_settings_book_antialias() == APP_BOOK_AA_WEAK);
    book_layout_set_spacing(s_line_spacing, app_settings_book_paragraph_spacing());
    book_layout_set_right_slack(s_margin[MARGIN_RIGHT]);
    book_layout_set_typography(app_settings_book_tracking() + APP_BOOK_TRACK_MIN);
    book_layout_set_first_line_indent(app_settings_book_indent());
    book_layout_set_first_line_indent_adjust(app_settings_book_indent_adjust());
    book_layout_set_vertical(app_settings_book_vertical());
    book_layout_set_book_styles(app_settings_book_styles());
    book_layout_set_text_ink(app_settings_book_text_ink());
    book_layout_set_guide_levels(app_settings_guide_levels());
    book_layout_set_reading_line(app_settings_book_reading_line());
    book_layout_set_reading_line_follow_text(app_settings_book_reading_line_follow_text());
    book_layout_set_reading_line_offset(app_settings_book_reading_line_offset());
    book_layout_set_reading_line_monochrome(night);
    book_layout_set_images_visible(!reader_images_hidden());
}

static void reader_open_replace(void) {
    save_progress();
    free_book();
    /* 不在这里按旧的全局设置预载阅读字体：本书快照可能换字体，预载会多一次整表映射读卡。
       阅读字体统一由 describe 阶段的 reader_apply_book_layout 在确定本书快照后激活一次。
       Do not preload the reading face from the stale global setting here: the book's snapshot may
       pick another face and the preload would add a whole-table card read. Activation happens once
       in reader_apply_book_layout after the snapshot is known. */
}
/* 开书的唯一排版优先级：本书快照 → 否则中性出厂默认排版。
   不再读取 /__default__，也不再把“当前 NVS 设置”固化成默认：旧固件或预设应用可能把某套
   预设（例如预设 2）写进 /__default__ 或残留在 NVS 里，从而污染所有没有快照的书。
   Strict open priority: this book's own snapshot, otherwise the neutral factory default.
   /__default__ and the ambient NVS settings are never used as a fallback, so stale preset
   data left on the TF card or NVS by older firmware cannot leak into untouched books. */
static void reader_apply_book_layout(const char *path) {
    reader_preset_t snapshot;
    const bool has_own = book_layout_profile_load(path, &snapshot) == ESP_OK && snapshot.used;
    if (!has_own) reader_preset_factory_default(&snapshot);
    reader_preset_sanitize(&snapshot);
    // 不要用 ttf_font_open 探测字体有效性：它会卸载当前字体槽，失败时回退内置并返回非 ESP_OK，
    // 把瞬时读错误当成"字体文件无效"，进而清空快照字体、把空值写进 NVS，导致本书字体永久变回内置。
    // 换书时当前字体是上一本的脸，这个探测尤其容易触发。字体有效性交给 app_font_activate_reading()
    // 的容错处理（stat 判存在、瞬时错误保留当前脸、失败路径拉黑可过期），快照字体路径原样保留。
    // Do not probe with ttf_font_open: it unloads the active slot and returns non-OK on fallback,
    // turning a transient read error into an erased snapshot font committed to NVS. Keep the path;
    // app_font_activate_reading() already handles missing/transient fonts robustly.
    reader_preset_preview_settings(&snapshot);
    (void)reader_preset_commit_settings(&snapshot, reader_night_active());
    // 快照（或出厂默认）已写入 settings；紧接着把全部排版参数同步到引擎，
    // 并按最终字体激活一次，既覆盖上一本书遗留的引擎参数，也避免 replace() 阶段重复加载字体。
    // Settings updated; sync the full layout into the engine and activate the reading face once.
    reader_sync_layout_engine();
    app_font_activate_reading();
}
static void reader_open_describe(const char *path) {
    // 先应用该书独立排版，再读取字号等全局设置，确保布局按该书参数建立。
    // Apply the book's own layout before global settings are read for layout.
    reader_apply_book_layout(path);
    // 书源打开后再把书内字体开关接上：EPUB 才有效，TXT 是空操作。
    // Wire the embedded-face switch only after the source is open: it only applies to EPUB,
    // and is a no-op for TXT.
    s_book_fonts_applied = app_settings_book_fonts();
    book_set_embedded_fonts(s_book_fonts_applied);
    book_layout_set_weak_antialias(app_settings_book_antialias() == APP_BOOK_AA_WEAK);
    copy_text(s_reader_session.book.path, sizeof(s_reader_session.book.path), path);
#if MOGO_READER_NIGHT_27
    // 识别书源后再应用夜间用墨，漫画仍用日间绘制。/ Apply night ink after identifying the source; comics retain daytime rendering.
    const bool night = reader_night_active();
    app_font_suppress_reading_antialias(night);
    book_layout_set_reading_line_monochrome(night);
#endif
    book_layout_set_images_visible(!reader_images_hidden());
    const char *filename = strrchr(path, '/');
    filename = filename ? filename + 1 : path;
    if (!book_title_from_path(path, s_reader_session.book.title, sizeof(s_reader_session.book.title)))
        clean_filename(s_reader_session.book.title, sizeof(s_reader_session.book.title), filename);
    // 记录基准：此后本书排版若被改动，关书时才会写快照。
    // Record the baseline: only write a snapshot on close if this book's layout changed.
    reader_preset_capture_current(&s_book_layout_baseline, NULL);
    s_book_layout_baseline_valid = true;
}
#ifdef ESP_PLATFORM
static void reader_apply_saved_structure(const re_xpointer_t *position) {
    // 兼容切片已经在事务内核过结构坐标及旧回退，不能再用未核可见性的解析覆盖结果。
    // Compatible slices already validated structure and legacy fallback during loading; do not overwrite that result with an unchecked resolve.
    if (book_layout_slice_has_legacy_coordinates()) return;
    size_t offset;
    if (!book_layout_native_resolve(position,(uint16_t)s_reader_session.position.chapter,&offset)) return;
    size_t page=book_layout_page_for_offset(offset);
    if (book_layout_page_is_hidden_image(page) || !reader_prepare_page(page)) return;
    const bool moved=page!=s_reader_session.position.page;
    s_jump_offset=offset;
    s_jump_page=s_reader_session.position.page=page;
    if (moved) { invalidate_prep(); prepare_inline_image(); }
}
#endif
static bool reader_open_load(void *ctx, size_t chapter, size_t offset, const re_xpointer_t *position) {
#ifdef ESP_PLATFORM
    if (!reader_load_chapter(ctx,chapter,offset,false,NULL,SIZE_MAX,false,NULL,position)) return false;
    if (position) reader_apply_saved_structure(position);
#else
    (void)position;
    if (!load_chapter(ctx,chapter,offset,false)) return false;
#endif
    return true;
}
#ifdef ESP_PLATFORM
// 大章没有可信的旧字节影子：失败保留原页与列表，不将章首误当选择结果。
// Oversized chapters have no legacy byte shadow: a failed landing keeps the origin and list, not the chapter start.
static bool reader_land_saved_mark(app_ctx_t *ctx,size_t chapter,size_t shadow,const re_xpointer_t *position) {
    if (chapter>=book_chapter_count()) return false;
    if (reader_controller_requires_slices(chapter))
        return position && position->fragment==chapter && reader_structural_land(ctx,READER_JUMP_DIRECT,position);
    if (!reader_load_chapter(ctx,chapter,shadow,false,NULL,SIZE_MAX,false,NULL,position)) return false;
    if (position) reader_apply_saved_structure(position);
    return true;
}
#endif
static bool open_book_preflight(const char *path, uint32_t *size) {
    if (!book_file_path_supported(path)) {
        copy_text(s_message, sizeof(s_message), "此版本仅支持 TXT、EPUB、MOBI 和 AZW3 书籍");
        return false;
    }
    if (!strncmp(path, "/sdcard/", 8)) {
        board_sd_info_t sd = {0};
        board_sd_get_info(&sd);
        if (!sd.present || !sd.mounted) {
            copy_text(s_message, sizeof(s_message), "TF 卡不可用，请重新挂载后打开");
            return false;
        }
    }
    // 自动续读也不能绕过同路径旧文件的清理重试。
    // Automatic resume must also finish cleanup of the old file at this path.
    if (delete_retry_find(path)) {
        copy_text(s_message, sizeof(s_message), "文件已删除，进度清理失败，请重试");
        return false;
    }
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 || (uint64_t)st.st_size > UINT32_MAX) {
        copy_text(s_message, sizeof(s_message), "文件不可读，请检查 TF 卡和书籍文件");
        return false;
    }
    if (strncmp(path, "/flash/", 7) == 0 && st.st_size > BOOK_STORE_FLASH_FILE_MAX) {
        copy_text(s_message, sizeof(s_message), "内置存储单本限 1 MB");
        return false;
    }
    *size = (uint32_t)st.st_size;
    return true;
}

static void reader_open_commit(app_ctx_t *ctx, bool return_home) {
    prepare_inline_image();
#if CONFIG_READER_PERF
    reader_perf_commit("open");
#endif
    s_reader_return_home = return_home;
    bookmark_snapshot_load();
    highlights_snapshot_load();
    book_excerpt_begin(s_reader_session.book.path);
    s_view = READING;
    s_reader_entry_full = true;
    s_reader_image_refresh_pending = !reader_images_hidden() &&
        reader_image_slots(s_reader_session.position.page) > 0 && reader_art_has_buffers();
    s_stats_last_ms = s_stats_activity_ms = ctx->now_ms;
    app_reading_journal_record(s_reader_session.book.path,s_reader_session.book.title,
        s_reader_session.book.file_size,(unsigned)s_reader_session.position.chapter,0,0,
        (int)percent(s_reader_session.position.page));
    s_reader_panel = READER_PANEL_NONE;
    s_clear_confirm = s_batch_confirm = false;
    s_session_read_ms = s_session_turns = 0;
    s_reader_notice[0] = 0;
    s_turns = 0;
    s_checkpoint.unsaved = 0;
    reader_progress_mark_latest(s_reader_session.book.path);
    // 沿用换章的内存书位预留；首帧后立即同步提交，不等空闲计时器。
    // Reuse jump staging and flush synchronously after the entry frame, not on the idle timer.
    if (reader_save_after_entry()) reader_stage_jump_position();
    else save_progress();
    // 打开即重新上书架：移出书架只隐藏条目，重新读这本书就是它该在架上的信号。
    // Opening puts the book back on the shelf: removal only hides the entry, and reading it
    // again is the signal that it belongs there.
    if (shelf_hidden_load(s_reader_session.book.path)) (void)shelf_hidden_save(s_reader_session.book.path, false);
    ESP_LOGI(TAG, "opened kind=%d chapters=%u pages=%u px=%d", book_kind(), (unsigned)book_chapter_count(), (unsigned)book_layout_page_count(), s_px);
}
static book_open_status_t open_book_impl(app_ctx_t *ctx, const char *path, uint32_t size, bool return_home) {
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    reader_open_t open = {
        .session = &s_reader_session, .px = &s_px,
        .reserve = reader_progress_reserve, .replace = reader_open_replace,
        .describe = reader_open_describe, .pending_restore = reader_progress_restore,
        .load = reader_open_load, .close = free_book, .load_ctx = ctx,
    };
    esp_err_t err = ESP_OK;
    reader_open_result_t result = reader_open_run(&open, path, size, &err);
    if (result == READER_OPEN_RESERVE_OLD) {
        copy_text(s_message, sizeof(s_message), "内存不足，无法保留待保存进度");
        return BOOK_OPEN_FAILED;
    }
    if (result == READER_OPEN_RESERVE_NEW) {
        copy_text(s_message, sizeof(s_message), "内存不足，无法打开图书");
        app_font_activate_system();
        return BOOK_OPEN_FAILED;
    }
    if (result == READER_OPEN_SOURCE_FAILED) {
        if (reader_progress_discard_clean(path)) s_checkpoint.failed = reader_progress_dirty();
        copy_text(s_message, sizeof(s_message),
                  err == RE_ERR_DRM_PROTECTED ? "此书受 DRM 保护，无法打开" :
                  err == ESP_ERR_NOT_SUPPORTED ? "文件格式或压缩方式暂不支持" :
                  err == ESP_ERR_NO_MEM ? "内存不足，请稍后重试" :
                  err == ESP_ERR_INVALID_SIZE ? "文件结构异常，或资源超出上限" :
                  "请检查图书文件后重试");
        ESP_LOGW(TAG, "open failed: %s internal=%u/%u psram=%u/%u", esp_err_to_name(err),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        app_font_activate_system();
        return BOOK_OPEN_FAILED;
    }
    if (result == READER_OPEN_CONTENT_FAILED) return BOOK_OPEN_FAILED;
    if (!book_layout_page_is_hidden_image(s_reader_session.position.page)) {
        reader_open_commit(ctx, return_home);
        return BOOK_OPEN_READY;
    }
    s_open_pending = (reader_open_pending_t){
        .scan = reader_open_scan_begin(s_reader_session.position,reader_page_offset(s_reader_session.position.page)),
        .leaf = ctx->leaf, .return_home = return_home,
    };
#if CONFIG_READER_PERF
    reader_perf_defer_open();
#endif
    s_view = OPENING;
    return BOOK_OPEN_PENDING;
}
static void reader_open_keep_covers(void) {
    // 保留已取走的封面，回书架时用新代次补齐。/ Keep collected covers and resume pending slots in a new generation.
    book_shelf_covers_cancel(&s_shelf_covers);
}
static void reader_open_trim_glyphs(void) {
    (void)ttf_font_cache_clear_all();
    (void)ttf_font_preview_cache_clear();
}
static esp_err_t reader_open_boot_begin(const char *path) {
    esp_err_t checkpoint_error=pico_boot_book_begin(path);
    if (checkpoint_error == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        // NVS 空间不足时先迁移当前 TF 卡的旧书签，仍不足再清可重建的天气预报缓存。
        // Under NVS pressure, migrate legacy TF-card bookmarks first, then evict rebuildable weather cache.
        board_sd_info_t sd = {0};
        board_sd_get_info(&sd);
        if (sd.present && sd.mounted && !usb_storage_active() && book_bookmark_migrate_card_nvs() > 0)
            checkpoint_error = pico_boot_book_begin(path);
        if (checkpoint_error == ESP_ERR_NVS_NOT_ENOUGH_SPACE && app_weather_evict_cache())
            checkpoint_error = pico_boot_book_begin(path);
    }
    if (checkpoint_error!=ESP_OK) ESP_LOGW("book", "open checkpoint failed: %s", esp_err_to_name(checkpoint_error));
    return checkpoint_error;
}
static book_open_status_t open_book_attempt(app_ctx_t *ctx, const char *path, bool return_home, bool *retry) {
    *retry = false;
    if (s_open_pending.peak) {
        *retry = true;
        return BOOK_OPEN_FAILED;
    }
#if CONFIG_READER_PERF
    reader_perf_request("open");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    const char *root = app_settings_books_dir();
    size_t root_len = strlen(root);
    if (path && !strncmp(path, root, root_len) && path[root_len] == '/' && book_category_pending(root)) {
        copy_text(s_message,sizeof(s_message),"分类整理未完成，请在管理分类中重试恢复"); return BOOK_OPEN_FAILED;
    }
    uint32_t size;
    if (!open_book_preflight(path, &size)) return BOOK_OPEN_FAILED;
    const reader_open_admission_ops_t ops={.drop_covers=invalidate_covers,.keep_covers=reader_open_keep_covers,
        .drop_glyphs=reader_open_trim_glyphs,.boot_begin=reader_open_boot_begin};
    const reader_open_admission_t admission=reader_open_admit(path,s_reader_session.book.path[0]!=0,&ops);
    if (admission.state!=READER_OPEN_ADMITTED) {
        if (admission.state==READER_OPEN_COVERS_BUSY)
            copy_text(s_message,sizeof(s_message),"封面任务正在收尾，请稍后再试");
        else if (admission.state==READER_OPEN_BOOT_FAILED)
            copy_text(s_message,sizeof(s_message),"启动记录保存失败，请重试");
        else {
            *retry=admission.state==READER_OPEN_PEAK_DENIED && memory_peak_is_busy(admission.error);
            copy_text(s_message,sizeof(s_message),memory_peak_hint(admission.error));
        }
        return BOOK_OPEN_FAILED;
    }
    book_open_status_t result=open_book_impl(ctx,path,size,return_home);
    if (result==BOOK_OPEN_PENDING) s_open_pending.peak=admission.token;
    else reader_open_release(admission.token,result==BOOK_OPEN_READY,pico_boot_book_end);
    return result;
}

static void show_open_error(void) {
    copy_text(s_open_error, sizeof(s_open_error), s_message[0] ? s_message : "请检查图书文件后重试");
    s_message[0] = 0;
}

// 临时载章只属于开书状态；取消、换页或失卡都不能提交到书签。
// Temporary chapters belong to the open operation; cancel, navigation and media loss never checkpoint them.
static void reader_open_finish_pending(app_ctx_t *ctx, bool ready) {
    if (!s_open_pending.peak) return;
    reader_open_pending_t open = s_open_pending;
    s_open_pending = (reader_open_pending_t){0};
    if (ready) {
        reader_open_commit(ctx, open.return_home);
        s_scan_pending = false;
    } else {
        if (s_reader_session.book.path[0]) free_book();
        s_view = SHELF;
        s_reader_return_home = false;
        ctx->leaf = open.leaf;
    }
    reader_open_release(open.peak,ready,pico_boot_book_end);
#if CONFIG_READER_PERF
    if (!ready) reader_perf_finish(false);
#endif
}

static app_redraw_t reader_open_cancel(app_ctx_t *ctx) {
    reader_open_finish_pending(ctx, false);
    s_message[0] = 0;
    return APP_REDRAW_PAGE;
}

static bool reader_open_reload_anchor(void *context,size_t chapter,size_t offset) {
    return load_chapter(context,chapter,offset,false);
}

static app_redraw_t reader_open_tick(app_ctx_t *ctx) {
    const reader_open_scan_ops_t ops={.turn={.context=ctx,.load=reader_turn_load,
#ifdef ESP_PLATFORM
        .prepare=reader_prepare_page,
#else
        .prepare=book_layout_prepare_page,
#endif
        },.reload=reader_open_reload_anchor,.active=reader_jump_has_text,.clock_us=esp_timer_get_time};
    const reader_hidden_status_t status=reader_open_scan_step(&s_open_pending.scan,&s_reader_session.position,&ops);
    if (status==READER_HIDDEN_MORE) return APP_REDRAW_NONE;
    const bool ready=status==READER_HIDDEN_VISIBLE;
    reader_open_finish_pending(ctx,ready);
    if (!ready) show_open_error();
    return APP_REDRAW_PAGE;
}

static bool open_book(app_ctx_t *ctx, const char *path) {
    bool retry;
    bool opened = open_book_attempt(ctx, path, false, &retry) != BOOK_OPEN_FAILED;
    if (!opened) show_open_error();
    return opened;
}

static bool open_requested_book(app_ctx_t* ctx) {
    if (!s_requested_open[0]) return false;
    if (s_requested_resume) {
        // 后台高峰只推迟一次续读请求，既不忙转也不无限等待。
        // A background peak postpones one resume request, without spinning or waiting indefinitely.
        if (!s_resume_deadline_ms) s_resume_deadline_ms = ctx->now_ms + 90000;
        if (ctx->now_ms >= s_resume_deadline_ms) {
            cancel_auto_resume();
            return false;
        }
        if (ctx->now_ms < s_resume_next_ms) return false;
    }
    bool retry;
    const bool opened = open_book_attempt(ctx, s_requested_open, s_requested_open_home, &retry) != BOOK_OPEN_FAILED;
    if (s_requested_resume && retry) {
        s_message[0] = 0;
        s_resume_next_ms = ctx->now_ms + 500;
        return false;
    }
    if (!opened) show_open_error();
    s_requested_open[0] = 0;
    s_requested_open_home = s_requested_resume = false;
    return opened;
}
/* ---- 书架数据 / Shelf data ---- */
static int shelf_category_add(const char *path) {
    return book_shelf_categories_add(&s_scan_categories,path);
}
static void shelf_category_init(void) {
    if (book_shelf_categories_init(&s_shelf_categories, app_settings_books_dir())) s_shelf_cache_valid = false;
    book_shelf_categories_init(&s_scan_categories,app_settings_books_dir());
}
static const char *shelf_category_name(int index) {
    return book_shelf_categories_name(&s_shelf_categories, index);
}
/// 默认阅读状态分类名；已读 / 未读（含未读完）。
static const char *shelf_read_name(uint8_t state) {
    return state == BOOK_SHELF_READ_FINISHED ? "已读" : "未读";
}
static const char *shelf_current_name(void) {
    return s_shelf_read_state ? shelf_read_name(s_shelf_read_state) :
           shelf_category_name(book_shelf_categories_selected(&s_shelf_categories));
}
/// 当前书目中符合默认阅读状态分类的书籍数，跳过已删待清理条目。
static int shelf_read_count(uint8_t state) {
    int count = 0;
    for (int i = 0; i < s_count; ++i) {
        if (s_shelf[i].removed) continue;
        const bool finished = book_shelf_entry_finished(&s_shelf[i]);
        if (state == BOOK_SHELF_READ_FINISHED ? finished : !finished) ++count;
    }
    return count;
}
static book_shelf_query_t shelf_query(void) {
    book_shelf_query_t query = book_shelf_categories_query_mode(&s_shelf_categories, s_filter, s_sort_mode);
    query.read_state = s_shelf_read_state;
    return query;
}
static void shelf_category_remember(app_ctx_t *ctx) {
    if (s_view == SHELF && !s_scan_pending)
        book_shelf_categories_remember(&s_shelf_categories, shelf_layout(), ctx->leaf);
}
static void shelf_category_restore(app_ctx_t *ctx) {
    ctx->leaf = book_shelf_categories_restore(&s_shelf_categories, shelf_layout(),
                                             s_visible_count, shelf_rows());
}
static void shelf_category_selection_save(void) {
    if (!s_folder_ready) return;
    uint32_t id = book_shelf_categories_id(&s_shelf_categories, book_shelf_categories_selected(&s_shelf_categories));
    if (s_shelf_read_state == BOOK_SHELF_READ_FINISHED) id = BOOK_SHELF_READ_ID_FINISHED;
    else if (s_shelf_read_state == BOOK_SHELF_READ_UNFINISHED) id = BOOK_SHELF_READ_ID_UNFINISHED;
    if (!app_settings_set_shelf_category(s_collection_library, id))
        copy_text(s_shelf_warning, sizeof(s_shelf_warning), "分类选择未保存，重启后可能回到原分类");
}
static void shelf_categories_recount(void) {
    for(int i=0;i<s_count;++i) s_shelf[i].category_id=book_shelf_folder_id(&s_shelf_categories,s_shelf[i].path);
    book_shelf_categories_recount(&s_shelf_categories, s_shelf, s_count);
}
static int shelf_category_at(int ordinal) {
    return book_shelf_categories_at(&s_shelf_categories, ordinal);
}
static int shelf_category_available(void) {
    return book_shelf_categories_available(&s_shelf_categories);
}
static EpdRect shelf_category_box(void) {
    const int menu_page=book_shelf_categories_menu_page(&s_shelf_categories);
    int count=shelf_category_available()-menu_page*SHELF_CATEGORY_ROWS;
    if (count>SHELF_CATEGORY_ROWS) count=SHELF_CATEGORY_ROWS;
    if (count<1) count=1;
    return (EpdRect){36,s_shelf_selecting?272:158,400,16+(count+SHELF_READ_ROWS)*83+128+
                     (shelf_category_available()>SHELF_CATEGORY_ROWS ? 56 : 0)};
}
static void draw_category_menu(uint8_t *fb) {
    const int menu_page=book_shelf_categories_menu_page(&s_shelf_categories);
    EpdRect box=shelf_category_box();
    ui_fill_round_rect(fb,box,23,UI_GRAY_WHITE);
    ui_draw_control_frame(fb,box,23,0x50);
    // 顶部固定两行默认分类：已读、未读（含未读完）。
    for (int row=0;row<SHELF_READ_ROWS;++row) {
        const uint8_t state=row==0 ? BOOK_SHELF_READ_FINISHED : BOOK_SHELF_READ_UNFINISHED;
        int y=box.y+8+row*83;
        bool selected=s_shelf_read_state==state;
        if (selected) ui_draw_control_frame(fb,(EpdRect){box.x+8,y,box.width-16,79},16,UI_GRAY_BLACK);
        ui_draw_icon(fb,box.x+35,y+40,27,UI_ICON_LIBRARY_BIG,UI_GRAY_BLACK);
        char count[24]; snprintf(count,sizeof(count),"%d",shelf_read_count(state));
        ui_text_vc(fb,box.x+62,y+40,28,shelf_read_name(state),EPD_DRAW_ALIGN_LEFT,false);
        ui_text_vc(fb,box.x+box.width-38,y+40,22,count,EPD_DRAW_ALIGN_RIGHT,false);
        if (selected) epd_fill_circle(box.x+box.width-20,y+40,4,UI_GRAY_BLACK,fb);
    }
    for (int row=0;row<SHELF_CATEGORY_ROWS;++row) {
        int index=shelf_category_at(menu_page*SHELF_CATEGORY_ROWS+row);
        if (index<0) break;
        int y=box.y+8+(row+SHELF_READ_ROWS)*83;
        bool selected=s_shelf_read_state==BOOK_SHELF_READ_ALL &&
                      index==book_shelf_categories_selected(&s_shelf_categories);
        if (selected) ui_draw_control_frame(fb,(EpdRect){box.x+8,y,box.width-16,79},16,UI_GRAY_BLACK);
        ui_draw_icon(fb,box.x+35,y+40,27,index<2 ? UI_ICON_LIBRARY_BIG : UI_ICON_FOLDER_OPEN,UI_GRAY_BLACK);
        char name[BOOK_STORE_PATH_MAX],count[24];
        snprintf(count,sizeof(count),"%d",book_shelf_categories_count(&s_shelf_categories,index));
        int name_width=290-ui_text_fixed_width_px(ui_text_effective_px(22),count);
        if (name_width>228) name_width=228;
        if (name_width<60) name_width=60;
        copy_text(name,sizeof(name),shelf_category_name(index)); fit_text(name,28,name_width);
        ui_text_vc(fb,box.x+62,y+40,28,name,EPD_DRAW_ALIGN_LEFT,false);
        ui_text_vc(fb,box.x+box.width-38,y+40,22,count,EPD_DRAW_ALIGN_RIGHT,false);
        if (selected) epd_fill_circle(box.x+box.width-20,y+40,4,UI_GRAY_BLACK,fb);
    }
    if (shelf_category_available()>SHELF_CATEGORY_ROWS) {
        int y=box.y+box.height-128-28;
        ui_draw_icon(fb,box.x+48,y,28,UI_ICON_CHEVRON_LEFT,menu_page ? 0 : 0x90);
        char pages[24]; snprintf(pages,sizeof(pages),"%d / %d",menu_page+1,
            (shelf_category_available()+SHELF_CATEGORY_ROWS-1)/SHELF_CATEGORY_ROWS);
        ui_text_vc(fb,box.x+box.width/2,y,22,pages,EPD_DRAW_ALIGN_CENTER,false);
        ui_draw_icon(fb,box.x+box.width-48,y,28,UI_ICON_CHEVRON_RIGHT,0);
    }
    ui_hairline(fb,box.y+box.height-128,box.x+16,box.width-32,0xb0);
    shelf_label(fb,(EpdRect){box.x+16,box.y+box.height-128,box.width-32,64},26,"新建分类",true);
    shelf_label(fb,(EpdRect){box.x+16,box.y+box.height-64,box.width-32,64},26,"管理分类",true);
}
static void sort_shelf(app_ctx_t* ctx) {
    invalidate_covers();
    book_shelf_query_t query = shelf_query();
    book_shelf_categories_set_sort_mode(&s_shelf_categories, book_shelf_query_sort_mode(&query));
    s_visible_count = book_shelf_sort(s_shelf, s_count, &query);
    ctx->leaf = 0;
}
static app_redraw_t shelf_category_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type!=UI_GESTURE_TAP && ev->type!=UI_GESTURE_SWIPE_U && ev->type!=UI_GESTURE_SWIPE_D)
        return APP_REDRAW_NONE;
    EpdRect previous=shelf_category_box();
    if (!s_shelf_selecting && ev->type==UI_GESTURE_TAP && ui_nav_hit(ev->x0,ev->y0)>=0) {
        book_shelf_categories_menu_close(&s_shelf_categories); ui_nav_request(ctx,ui_nav_hit(ev->x0,ev->y0)); return APP_REDRAW_NONE;
    }
    if (!book_shelf_categories_menu_is_open(&s_shelf_categories)) {
        if (ev->type!=UI_GESTURE_TAP || !book_shelf_categories_menu_open(&s_shelf_categories)) return APP_REDRAW_NONE;
    } else {
        const int menu_page=book_shelf_categories_menu_page(&s_shelf_categories);
        int pages=(shelf_category_available()+SHELF_CATEGORY_ROWS-1)/SHELF_CATEGORY_ROWS;
        int direction=ev->type==UI_GESTURE_SWIPE_U ? 1 : ev->type==UI_GESTURE_SWIPE_D ? -1 : 0;
        if (!direction && ui_rect_hit(previous,ev->x0,ev->y0)) {
            int row=((int)ev->y0-previous.y-8)/83;
            if (ev->y0>=previous.y+previous.height-128) {
                bool create=ev->y0<previous.y+previous.height-64;
                book_shelf_categories_menu_close(&s_shelf_categories);
                category_begin(ctx,false,false);
                if(create&&!s_category_ui.blocked)book_category_ui_edit(&s_category_ui,&s_shelf_categories,false);
                return APP_REDRAW_PAGE;
            }
            bool footer=pages>1 && ev->y0>=previous.y+previous.height-128-56;
            if (footer) direction=ev->x0<previous.x+previous.width/2 ? -1 : 1;
            else if (row>=0 && row<SHELF_READ_ROWS) {
                // 默认阅读状态分类：只改筛选，不占用目录索引与页码。
                // Built-in read-state categories only change the filter, without touching folder pages.
                const uint8_t state=row==0 ? BOOK_SHELF_READ_FINISHED : BOOK_SHELF_READ_UNFINISHED;
                book_shelf_categories_menu_close(&s_shelf_categories);
                shelf_category_remember(ctx);
                s_shelf_read_state=state;
                shelf_category_selection_save();
                if(!s_shelf_selecting)clear_selection();
                if (s_initials[0]) s_initials[0] = 0;
                refresh_search_matches();
                sort_shelf(ctx); ctx->leaf=0;
                return APP_REDRAW_PAGE;
            }
            else {
                int entity_row=row-SHELF_READ_ROWS;
                int index=ev->y0>=previous.y+8 && entity_row>=0 && entity_row<SHELF_CATEGORY_ROWS
                    ? shelf_category_at(menu_page*SHELF_CATEGORY_ROWS+entity_row) : -1;
                if (index>=0) {
                    shelf_category_remember(ctx); (void)book_shelf_categories_select(&s_shelf_categories,index);
                    s_shelf_read_state=BOOK_SHELF_READ_ALL;
                    shelf_category_selection_save();
                    if(!s_shelf_selecting)clear_selection();
                    if (s_initials[0]) s_initials[0] = 0;
                    refresh_search_matches();
                    sort_shelf(ctx); shelf_category_restore(ctx);
                    return APP_REDRAW_PAGE;
                }
            }
        } else if (!direction) book_shelf_categories_menu_close(&s_shelf_categories);
        if (direction) {
            if (!book_shelf_categories_menu_move(&s_shelf_categories,direction)) return APP_REDRAW_NONE;
        }
    }
    EpdRect next=shelf_category_box();
    int bottom=previous.y+previous.height>next.y+next.height ? previous.y+previous.height : next.y+next.height;
    s_area=(EpdRect){24,79,424,bottom-79+4}; s_mode=MODE_GL16;
    render(ctx,ctx->fb);
    return APP_REDRAW_AREA;
}
static bool shelf_scan_cancel(void *ctx) {
    return s_view == SHELF && app_poll_main_navigation(ctx);
}
static book_shelf_scan_t shelf_scan_context(app_ctx_t *ctx) {
    return (book_shelf_scan_t){
        .catalog = {&s_shelf, &s_count, &s_shelf_capacity}, .query = s_query,
        .cancel = shelf_scan_cancel, .cancel_ctx = ctx, .category_add = shelf_category_add,
        .favorite_read = favorite_read_handle, .hidden_read = shelf_hidden_read_handle,
    };
}
// 缓存返回也补入书根以外读过的书，保留原调用时机。
// Backfill outside-root reads on cached returns too, retaining the original call timing.
static bool shelf_backfill_read_books(bool *truncated) {
    book_shelf_scan_t scan = shelf_scan_context(NULL);
    return book_shelf_scan_backfill(&scan, truncated);
}

static bool legacy_category_recover(void) {
    if (book_category_pending(app_settings_books_dir())) {
        board_sd_info_t recovery_sd={0};board_sd_get_info(&recovery_sd);
        if (!recovery_sd.mounted || usb_storage_active() || !network_service_stop_local_wifi() ||
            !book_cover_jobs_quiesce(2000) || book_category_recover(app_settings_books_dir(),category_extra_state)!=ESP_OK) return false;
        pending_drop_invalidated(); book_store_notify_changed(); book_lock_collage_invalidate();
    }
    return true;
}
static void scan_shelf(app_ctx_t* ctx) {
    bool recovered_legacy = legacy_category_recover();
    const uint32_t progress_revision=book_progress_revision();
    s_count = 0;
    s_visible_count = 0;
    s_message[0] = 0;
    s_shelf_warning[0] = 0;
    // 内置分区每次启动都必须重新挂载；已有文件不会因此格式化。
    // Flash mounts on each boot; existing files are not formatted by that mount.
    book_store_root_t roots[BOOK_STORE_ROOT_MAX];
    int n = 0;
    esp_err_t root_err = book_store_roots(roots, &n);
    (void)shelf_collection_load(false);
    book_shelf_categories_dispose(&s_scan_categories);
    shelf_category_init();
    bool truncated = false, unreadable = root_err != ESP_OK || book_store_roots_degraded(), skipped = false;
    nvs_handle_t favorites = 0;
    nvs_handle_t hidden = 0;
    (void)nvs_open("rp_favs", NVS_READONLY, &favorites);
    (void)nvs_open(SHELF_HIDDEN_NS, NVS_READONLY, &hidden);
    s_storage[0] = 0;
    book_shelf_scan_t scan = shelf_scan_context(ctx);
    board_sd_info_t cache_sd = {0};
    board_sd_get_info(&cache_sd);
    book_shelf_cache_t *shelf_cache = book_shelf_cache_open(cache_sd.mounted ? cache_sd.identity : "builtin");
    scan.cache = shelf_cache;
    scan.bulk_progress = true;
    for (int i = 0; i < n; ++i) {
        if (i == 0 || roots[i].is_flash || roots[i - 1].is_flash) {
            char capacity[64];
            snprintf(capacity, sizeof(capacity), "%s%s %.1f MB", s_storage[0] ? " · " : "",
                     roots[i].is_flash ? ui_tr("内置余") : ui_tr("TF余"), book_store_free_bytes(&roots[i]) / 1048576.0);
            strncat(s_storage, capacity, sizeof(s_storage) - strlen(s_storage) - 1);
        }
        if (s_view == SHELF && app_poll_main_navigation(ctx)) break;
        book_shelf_scan_dir(&scan, roots[i].path, roots[i].is_flash, favorites, hidden,
                            &truncated, &unreadable, &skipped);
    }
    if (favorites) nvs_close(favorites);
    if (hidden) nvs_close(hidden);
    if (!ctx->request_app) {
        // 目录阶段只建书目；同一次进度枚举既合并已有书，也补齐书根外读过的书。
        // Build names in the directory pass; one history walk joins known books and backfills outside-root reads.
        (void)book_shelf_scan_backfill(&scan, &truncated);
    }
    book_shelf_cache_close(shelf_cache);
    scan.cache = NULL;
    if (ctx->request_app) {
        s_shelf_cache_valid = false; s_scan_pending = true;
        return;
    }
    // 同路径重新出现也先完成旧清理，避免新阅读进度被后续重试擦掉。
    // Finish old cleanup even if the path reappears, before new reading can create progress.
    book_shelf_scan_retries(&scan, s_delete_retries, &truncated);
    (void)shelf_collection_sync(recovered_legacy && !unreadable && !truncated && !skipped);
    shelf_categories_recount();
    refresh_search_matches();
    sort_shelf(ctx);
    if (s_view==SHELF) shelf_category_restore(ctx);
    reader_progress_set_latest("");
    char last_path[BOOK_STORE_PATH_MAX];
    if (book_progress_last_path(last_path, sizeof(last_path))) {
        for (int i = 0; i < s_count; ++i) {
            if (!strcmp(s_shelf[i].path, last_path) && !s_shelf[i].removed) {
                reader_progress_set_latest(last_path);
                break;
            }
        }
    }
    if (!n) copy_text(s_storage, sizeof(s_storage), "存储不可用，请检查 TF 卡");
    if (truncated) snprintf(s_shelf_warning, sizeof(s_shelf_warning), ui_tr("内存不足，仅列 %d 本；释放后重扫"), s_count);
    else if (unreadable) copy_text(s_shelf_warning, sizeof(s_shelf_warning), "部分目录或文件不可读，请检查后重扫");
    else if (skipped) copy_text(s_shelf_warning, sizeof(s_shelf_warning), "部分文件过大或名称过长，未列入");
    else if (reader_progress_had_invalidation()) copy_text(s_shelf_warning, sizeof(s_shelf_warning), "图书已更新，旧待保存进度已作废");
    if (!recovered_legacy) copy_text(s_shelf_warning,sizeof(s_shelf_warning),"分类整理未完成，请在管理分类中重试恢复");
    if (!s_count && !unreadable && !truncated) copy_text(s_message, sizeof(s_message), "暂无图书，请传入 TXT、EPUB、MOBI 或 AZW3");
    copy_text(s_cache_library,sizeof(s_cache_library),cache_sd.mounted?cache_sd.identity:"builtin");
    s_cache_sd_present = cache_sd.present;
    s_cache_sd_mounted = cache_sd.mounted;
    s_cache_shelf_style = app_settings_shelf_style();
    s_store_revision = book_store_revision();
    s_progress_revision = progress_revision;
    s_shelf_cache_valid = !unreadable && !truncated;
    ESP_LOGI(TAG, "shelf books=%d roots=%d", s_count, n);
}
static void rescan_shelf(app_ctx_t *ctx) {
    shelf_category_remember(ctx);
    (void)shelf_collection_load(true);
    scan_shelf(ctx);
}

/* ---- 分类管理 / Category management ---- */
static void shelf_label(uint8_t *fb,EpdRect rect,int px,const char *value,bool center) {
    char line[288];copy_text(line,sizeof(line),value);
    px=ui_text_effective_px(px);if(px>rect.height-8)px=rect.height-8;
    if (center) {
        while (px > 12 && ui_text_fixed_width_px(px,line)>rect.width) --px;
    } else {
        while(*line && ui_text_fixed_width_px(px,line)>rect.width){size_t n=strlen(line)-1;while(n&&((unsigned char)line[n]&0xc0)==0x80)--n;line[n]=0;}
    }
    ui_text_fixed_vc(fb,center?rect.x+rect.width/2:rect.x,rect.y+rect.height/2,px,line,center?EPD_DRAW_ALIGN_CENTER:EPD_DRAW_ALIGN_LEFT,false);
}
static esp_err_t category_extra_state(const char *old_path, const char *new_path, uint32_t size) {
    if (!app_reading_journal_relocate(old_path,new_path,size)) return ESP_FAIL;
    if (!strncmp(old_path, "/sdcard/", 8) && !strncmp(new_path, "/sdcard/", 8)) {
        esp_err_t err = book_bookmark_store_relocate(old_path, new_path, size);
        if (err != ESP_OK) return err;
        return book_highlight_store_relocate(old_path, new_path, size, NULL);
    }
    return ESP_OK;
}
static bool shelf_collection_load(bool retry) {
    board_sd_info_t sd={0};board_sd_get_info(&sd);
    const char *id=sd.mounted?sd.identity:"builtin";
    uint32_t revision=book_collection_backup_revision();
    bool switched=strcmp(id,s_collection_library)!=0;
    if(!retry && !switched && revision==s_collection_backup_revision)return s_collection.ready;
    if(switched){book_shelf_categories_dispose(&s_shelf_categories);s_folder_ready=false;}
    s_restore_folder=s_restore_folder || switched || revision!=s_collection_backup_revision;
    s_collection_backup_revision=revision;
    copy_text(s_collection_library,sizeof(s_collection_library),id);
    book_collection_close(&s_collection);book_collection_close(&s_legacy_collection);
    if(!sd.mounted || !id[0] || book_store_prepare_data()!=ESP_OK)return false;
    char prefix[BOOK_STORE_PATH_MAX];snprintf(prefix,sizeof(prefix),"/flash/.mogo-shelf-%s",id);
    if (book_collection_open(&s_legacy_collection,prefix)==ESP_OK && !book_collection_count(&s_legacy_collection))
        book_collection_close(&s_legacy_collection);
    snprintf(prefix,sizeof(prefix),"/flash/.mogo-folders-%s",id);
    return book_collection_open(&s_collection,prefix)==ESP_OK;
}
static bool shelf_collection_sync(bool complete) {
    const char *names[BOOK_COLLECTION_CATEGORIES];size_t count=0;
    for(int i=2,index;(index=book_shelf_categories_at(&s_scan_categories,i))>=0;++i)names[count++]=book_shelf_categories_name(&s_scan_categories,index);
    esp_err_t err=complete ? book_collection_folders(&s_collection,names,count,s_folder_old,s_folder_next) : ESP_ERR_INVALID_STATE;
    bool published=book_shelf_categories_publish(&s_shelf_categories,&s_scan_categories,&s_collection);
    s_folder_ready=published && err==ESP_OK;
    if(!s_folder_ready && strcmp(s_collection_library,"builtin"))
        copy_text(s_shelf_warning,sizeof(s_shelf_warning),"目录未完整读取或偏好不可写，请重扫后整理");
    if(!published) (void)book_shelf_categories_select(&s_shelf_categories,0);
    if(s_folder_ready && s_restore_folder){
        uint32_t saved=app_settings_shelf_category(s_collection_library);
        // 保留 ID 恢复默认阅读状态分类，其余仍按稳定目录 ID 恢复。
        // Reserved IDs restore built-in read-state categories; others restore stable folder IDs.
        s_shelf_read_state = saved==BOOK_SHELF_READ_ID_FINISHED ? BOOK_SHELF_READ_FINISHED :
                             saved==BOOK_SHELF_READ_ID_UNFINISHED ? BOOK_SHELF_READ_UNFINISHED : BOOK_SHELF_READ_ALL;
        int index=book_shelf_categories_index(&s_shelf_categories,saved);
        (void)book_shelf_categories_select(&s_shelf_categories,index>=0?index:0);s_restore_folder=false;
    }
    return s_folder_ready;
}
static void category_reset(void) {
    book_folder_clear(&s_folder_preview);
    book_category_ui_end(&s_category_ui);
    book_shelf_covers_cancel(&s_category_covers); book_shelf_covers_release(&s_category_covers);
    s_category_cover_key=0;
}
static void category_begin(app_ctx_t *ctx, bool picker, bool bulk) {
    shelf_category_remember(ctx); book_shelf_categories_menu_close(&s_shelf_categories);
    s_category_parent=s_view; s_category_bulk=bulk;
    category_reset(); book_category_ui_begin(&s_category_ui,picker);
    s_category_ui.books=s_shelf; s_category_ui.count=s_count; s_category_ui.cover=category_cover_draw;
    s_category_ui.blocked=!s_folder_ready || book_category_pending(app_settings_books_dir());
    s_category_ui.migration_available=book_collection_count(&s_legacy_collection)>0;
    if(s_category_ui.blocked)copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"需挂载 TF 并完整读取 books 后才能整理");
    else if(s_legacy_collection.blocked)copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"旧分类资料不可读，仍可整理现有目录");
    if(picker && !bulk) {
        clear_selection();
        for(int i=0;i<s_count;++i)if(!strcmp(s_shelf[i].path,s_managed.path))s_shelf[i].selected=true;
    }
    s_view=CATEGORIES; s_pressed_control=-1;
    book_shelf_covers_cancel(&s_shelf_covers);
}
static void category_start_books(app_ctx_t *ctx,uint32_t target,bool review) {
    if(s_view!=CATEGORIES)category_begin(ctx,false,review);
    if(s_category_ui.blocked)return;
    if(!review)clear_selection();
    s_category_bulk=true;
    book_category_ui_books(&s_category_ui,target,review);
}
static void category_cover_draw(uint8_t *fb,int row,int index,EpdRect rect) {
    const book_shelf_cover_t *cover=book_shelf_covers_slot(&s_category_covers,(unsigned)row);
    if(cover->index==index && cover->gray && !book_shelf_covers_pending(&s_category_covers)) {
        unsigned width=cover->width?cover->width:BOOK_COVER_W,height=cover->height?cover->height:BOOK_COVER_H;
        const uint8_t contrast = app_settings_system_contrast();
        const image_gray_axis_t xs = image_gray_axis(width, rect.width), ys = image_gray_axis(height, rect.height);
        for (int y=0;y<rect.height;++y) {
            const image_gray_row_t sample = image_gray_row(cover->gray, width, ys, y);
            for (int x=0;x<rect.width;++x) {
                const uint8_t tone = ui_image_cover_tone(image_gray_sample(sample, xs, x), contrast);
                epd_draw_pixel(rect.x+x,rect.y+y,ui_image_dither_gray(tone,rect.x+x,rect.y+y),fb);
            }
        }
    } else ui_draw_control_frame(fb,rect,0,0x90);
}
static bool category_prepare_covers(app_ctx_t *ctx) {
    if(s_category_ui.screen!=CATEGORY_BOOKS || (ctx->touch && ctx->touch->touched))return false;
    int rows=book_category_ui_rows(true); uint32_t key=2166136261u;
    s_category_ui.page=book_shelf_saved_page(s_category_ui.page,book_category_ui_book_count(&s_category_ui),rows);
    for(int row=0;row<rows;++row)key=(key^(uint32_t)(book_category_ui_book_at(&s_category_ui,s_category_ui.page*rows+row)+1))*16777619u;
    if(key!=s_category_cover_key) {
        book_shelf_covers_cancel(&s_category_covers); book_shelf_covers_release(&s_category_covers);
        s_category_cover_key=key;
    }
    for(int row=0;row<rows;++row) {
        int index=book_category_ui_book_at(&s_category_ui,s_category_ui.page*rows+row);
        book_shelf_covers_prepare(&s_category_covers,row,index,index>=0,false,0,0,ctx->now_ms);
        if(index<0 || !(book_shelf_covers_pending(&s_category_covers)&(1u<<row)))continue;
        book_cover_job_t request={.width=64,.height=88};
        copy_text(request.path,sizeof(request.path),s_shelf[index].path);
        copy_text(request.title,sizeof(request.title),s_shelf[index].name);
        copy_text(request.author,sizeof(request.author),s_shelf[index].author);
        (void)book_shelf_covers_collect(&s_category_covers,row,&request);
    }
    return book_shelf_covers_reveal(&s_category_covers,true)!=0;
}
static void category_draw(uint8_t *fb) { book_category_ui_draw(&s_category_ui,&s_shelf_categories,fb); }
static void category_select(app_ctx_t *ctx,uint32_t id) {
    int index=book_shelf_categories_index(&s_shelf_categories,id);
    (void)book_shelf_categories_select(&s_shelf_categories,index>=0?index:1);
    shelf_category_selection_save();
    sort_shelf(ctx); shelf_category_restore(ctx);
}
static void category_close(app_ctx_t *ctx) {
    bool adding=s_category_ui.screen==CATEGORY_BOOKS && !s_category_ui.selecting_only;
    uint32_t target=s_category_ui.destination;
    book_view_t parent=s_category_parent;
    bool keep=s_category_bulk && !adding;
    category_reset(); s_view=adding?SHELF:parent;
    if(!keep)clear_selection();
    if(adding){s_shelf_selecting=false;category_select(ctx,target);}
    else if(s_view==SHELF)shelf_category_restore(ctx);
}
static app_redraw_t category_back(app_ctx_t *ctx) {
    if(!book_category_ui_back(&s_category_ui))return APP_REDRAW_PAGE;
    category_close(ctx); return APP_REDRAW_PAGE;
}
static app_redraw_t category_input_paint(app_ctx_t *ctx) {
    ui_keyboard_update_t update=book_category_ui_input_paint(&s_category_ui,ctx->fb);
    s_area=update.area; s_mode=update.layout?MODE_GL16:MODE_DU; s_input_settle=update.settle;
    return update.area.width?APP_REDRAW_AREA:APP_REDRAW_NONE;
}
static app_redraw_t category_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev) {
    book_category_screen_t before=s_category_ui.screen;
    char notice[128]; copy_text(notice,sizeof(notice),s_category_ui.notice);
    int result=book_category_ui_gesture(&s_category_ui,&s_shelf_categories,ev,ctx->now_ms);
    if(result==2){category_close(ctx);return APP_REDRAW_PAGE;}
    if(result && before==CATEGORY_EDIT && s_category_ui.screen==CATEGORY_EDIT &&
        s_category_ui.command==CATEGORY_IDLE && !strcmp(notice,s_category_ui.notice))return category_input_paint(ctx);
    return result?APP_REDRAW_PAGE:APP_REDRAW_NONE;
}
static bool category_storage_ready(void) {
    board_sd_info_t sd={0}; board_sd_get_info(&sd);
    if(!sd.mounted || !sd.identity[0] || usb_storage_active() || strcmp(sd.identity,s_cache_library) ||
       s_store_revision!=book_store_revision() || s_collection_backup_revision!=book_collection_backup_revision() || !s_folder_ready ||
       book_category_pending(app_settings_books_dir())) {
        copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"书库已变化或不可写，请重新读取");return false;
    }
    return true;
}
static const char *category_error(esp_err_t err) {
    if(err==ESP_ERR_INVALID_ARG)return "文件夹名称无效，请使用 1 至 24 字";
    if(err==ESP_ERR_INVALID_STATE)return "路径或阅读记录冲突，未覆盖";
    if(err==ESP_ERR_NOT_FOUND)return "原书或目标目录不存在，请重扫";
    if(err==ESP_ERR_NOT_SUPPORTED)return "含其他文件、子目录或不属于 TF books";
    if(err==ESP_ERR_INVALID_SIZE)return "路径或项目数超过上限";
    if(err==ESP_ERR_NO_MEM)return "内存不足，请减少本次选择";
    return "读写失败，请检查 TF 卡";
}
static esp_err_t category_check_extra(const char *from,const char *to,uint32_t size) {
    if(delete_retry_find(to) || delete_retry_find(from))return ESP_ERR_INVALID_STATE;
    uint64_t dest=reading_journal_book_id(to,size);
    if(app_reading_journal_has_book(dest))return ESP_ERR_INVALID_STATE;
    return book_bookmark_store_check_move(from,to,size);
}
static void category_plan(book_folder_plan_t *plan,book_category_command_t cmd,const char *source,const char *dest) {
    const char *root=app_settings_books_dir();book_folder_begin(plan,root,category_check_extra);
    if(cmd==CATEGORY_REMOVE || cmd==CATEGORY_PREVIEW_DELETE){book_folder_delete(plan,source);return;}
    if(cmd==CATEGORY_MIGRATE || cmd==CATEGORY_PREVIEW_MIGRATE){book_folder_migrate(plan,&s_legacy_collection);return;}
    if(cmd==CATEGORY_CREATE){book_folder_directory(plan,s_category_ui.draft,false);if(!s_category_ui.picker || plan->error)return;}
    for(int i=0;i<s_count;++i)if(s_shelf[i].selected && !s_shelf[i].removed &&
        (cmd!=CATEGORY_UNCLASSIFY || s_shelf[i].category_id==s_category_ui.source))
        book_folder_add_move(plan,s_shelf[i].path,dest,false);
}
static void category_refresh_catalog(app_ctx_t *ctx) {
    pending_drop_invalidated();book_store_notify_changed();book_lock_collage_invalidate();
    invalidate_covers();s_category_cover_key=0;book_shelf_covers_cancel(&s_category_covers);book_shelf_covers_release(&s_category_covers);
    scan_shelf(ctx);s_category_ui.books=s_shelf;s_category_ui.count=s_count;
}
static app_redraw_t category_tick(app_ctx_t *ctx) {
    if(s_category_ui.screen!=CATEGORY_PREVIEW && s_folder_preview.items){
        book_folder_clear(&s_folder_preview);s_category_ui.preview=NULL;
    }
    if(s_category_ui.command==CATEGORY_IDLE) {
        if(ctx->consumed)return APP_REDRAW_NONE;
        if(s_category_ui.screen!=CATEGORY_EDIT)return category_prepare_covers(ctx)?APP_REDRAW_PAGE:APP_REDRAW_NONE;
        bool held=!ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count==1;
        if(ui_keyboard_hold_tick(held,ctx->touch?ctx->touch->x:0,ctx->touch?ctx->touch->y:0,ctx->now_ms)==UI_KEYBOARD_CHANGED ||
            ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched,ctx->now_ms)==UI_KEYBOARD_CHANGED)return category_input_paint(ctx);
        return APP_REDRAW_NONE;
    }
    if(ctx->touch && ctx->touch->touched)return APP_REDRAW_NONE;
    book_category_command_t command=s_category_ui.command; s_category_ui.command=CATEGORY_IDLE;
    if(command==CATEGORY_SEARCH){search_begin();return APP_REDRAW_PAGE;}
    if(command==CATEGORY_OPEN) {
        uint32_t id=s_category_ui.destination; category_reset(); s_view=SHELF; s_shelf_selecting=false; clear_selection(); category_select(ctx,id);return APP_REDRAW_PAGE;
    }
    if(command==CATEGORY_RECOVER) {
        if (legacy_category_recover()) {
            (void)shelf_collection_load(true);
            scan_shelf(ctx);
            s_category_ui.books=s_shelf; s_category_ui.count=s_count;
        }
        s_category_ui.blocked=!s_folder_ready || book_category_pending(app_settings_books_dir());
        s_category_ui.migration_available=book_collection_count(&s_legacy_collection)>0;
        copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),s_category_ui.blocked?"分类资料仍不可用，未覆盖原资料":"分类资料已重新读取");
        return APP_REDRAW_PAGE;
    }
    if(!category_storage_ready())return APP_REDRAW_PAGE;
    if(command==CATEGORY_ADD){category_start_books(ctx,s_category_ui.destination,false);return APP_REDRAW_PAGE;}
    esp_err_t err=ESP_OK; unsigned changed=0; uint32_t created=0,target=s_category_ui.destination;
    bool create_assign=command==CATEGORY_CREATE && s_category_ui.picker;
    bool adding=s_category_ui.screen==CATEGORY_BOOKS && !s_category_ui.selecting_only;
    const char *root=app_settings_books_dir();int index=book_shelf_categories_index(&s_shelf_categories,s_category_ui.source);
    const char *source=book_shelf_categories_path(&s_shelf_categories,index);
    int dest_index=book_shelf_categories_index(&s_shelf_categories,target);
    if((command==CATEGORY_MOVE && (dest_index<1 || target==BOOK_COLLECTION_ALL)) ||
       ((command==CATEGORY_REMOVE || command==CATEGORY_PREVIEW_DELETE || command==CATEGORY_RENAME || command==CATEGORY_UNCLASSIFY) && index<2))return APP_REDRAW_PAGE;
    const char *dest=command==CATEGORY_UNCLASSIFY?root:book_shelf_categories_path(&s_shelf_categories,dest_index);
    char new_path[BOOK_STORE_PATH_MAX];
    if(command==CATEGORY_CREATE){if(snprintf(new_path,sizeof(new_path),"%s/%s",root,s_category_ui.draft)>=(int)sizeof(new_path))return APP_REDRAW_PAGE;dest=new_path;}
    bool reorder=command==CATEGORY_UP || command==CATEGORY_DOWN;
    if(reorder){err=book_collection_order(&s_collection,s_category_ui.source,command==CATEGORY_UP?-1:1);}
    else {
        if(!network_service_stop_local_wifi() || !book_cover_jobs_quiesce(2000) || s_reader_session.book.path[0]){
            copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"书籍或传输任务占用中，请稍后重试");return APP_REDRAW_PAGE;
        }
        bool preview=command==CATEGORY_PREVIEW_MIGRATE || command==CATEGORY_PREVIEW_DELETE;
        bool confirm=command==CATEGORY_MIGRATE || command==CATEGORY_REMOVE;
        if(!preview){retry_progress();(void)app_reading_journal_poll();
            if(s_checkpoint.failed || !app_reading_journal_flush()){copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"阅读记录尚未保存，未开始整理");return APP_REDRAW_PAGE;}}
        if(command==CATEGORY_RENAME){
            char old_name[BOOK_STORE_PATH_MAX];copy_text(old_name,sizeof(old_name),book_shelf_categories_name(&s_shelf_categories,index));
            err=book_category_check_rename(root,source,s_category_ui.draft,category_check_extra);
            if(err==ESP_OK)err=book_category_rename(root,source,s_category_ui.draft,category_extra_state);
            if(err==ESP_OK){s_folder_old=old_name;s_folder_next=s_category_ui.draft;category_refresh_catalog(ctx);s_folder_old=s_folder_next=NULL;}
        } else {
            book_folder_plan_t plan={0};category_plan(&plan,command,source,dest);
            size_t new_dirs=0;for(size_t i=0;i<plan.count;++i)if(plan.items[i].action==FOLDER_CREATE)++new_dirs;
            if(new_dirs+(size_t)book_shelf_categories_available(&s_shelf_categories)>BOOK_SHELF_CATEGORY_LIMIT)plan.error=ESP_ERR_INVALID_SIZE;
            if(preview || (plan.error && plan.count) || (confirm && (!s_category_ui.preview || !book_folder_same_plan(&s_folder_preview,&plan)))){
                if(s_category_ui.screen!=CATEGORY_PREVIEW){
                    s_category_ui.preview_parent=s_category_ui.screen;
                    s_category_ui.preview_parent_page=s_category_ui.page;
                    if(s_category_ui.screen==CATEGORY_EDIT)ui_keyboard_end();
                }
                s_category_ui.conflict_preview=!preview && !confirm;
                book_folder_clear(&s_folder_preview);s_folder_preview=plan;s_category_ui.preview=&s_folder_preview;
                s_category_ui.migrating=command==CATEGORY_MIGRATE || command==CATEGORY_PREVIEW_MIGRATE;
                s_category_ui.screen=CATEGORY_PREVIEW;s_category_ui.page=0;
                for(size_t i=0;plan.error && i<plan.count;++i)if(plan.items[i].error){s_category_ui.page=(int)i;break;}
                copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),plan.error?category_error(plan.error):preview?"可翻页核对每项路径":"内容已变化，请重新核对");return APP_REDRAW_PAGE;
            }
            if(plan.error){
                copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),category_error(plan.error));
                book_folder_clear(&plan);return APP_REDRAW_PAGE;
            }
            err=book_folder_execute(&plan,category_extra_state);changed=plan.completed;
            if(err==ESP_OK && command==CATEGORY_MIGRATE)err=book_collection_finish_migration(&s_legacy_collection);
            bool pending=book_category_pending(root);
            if(plan.changed || pending || err==ESP_OK) {
                if(!pending)category_refresh_catalog(ctx);
                else { s_shelf_cache_valid=false;book_store_notify_changed();s_category_ui.blocked=true; }
            }
            if(err!=ESP_OK){
                if(s_category_ui.screen==CATEGORY_EDIT)ui_keyboard_end();
                s_category_ui.screen=CATEGORY_LIST;
                snprintf(s_category_ui.notice,sizeof(s_category_ui.notice),ui_tr("已移动 %u/%u 本，%s"),changed,(unsigned)plan.moves,pending?ui_tr("待恢复当前项"):ui_tr("已停止，请重试"));
                book_folder_clear(&plan);return APP_REDRAW_PAGE;
            }
            book_folder_clear(&plan);book_folder_clear(&s_folder_preview);s_category_ui.preview=NULL;
            s_category_ui.migration_available=book_collection_count(&s_legacy_collection)>0;
            if(command==CATEGORY_CREATE)created=book_collection_legacy_id(&s_collection,s_category_ui.draft);
        }
    }
    if(err!=ESP_OK){copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),category_error(err));
        if(book_category_pending(root)){if(s_category_ui.screen==CATEGORY_EDIT)ui_keyboard_end();s_category_ui.screen=CATEGORY_LIST;s_category_ui.blocked=true;s_shelf_cache_valid=false;book_store_notify_changed();}return APP_REDRAW_PAGE;}
    if(s_category_ui.screen==CATEGORY_EDIT)ui_keyboard_end();
    if(reorder){(void)shelf_collection_sync(true);shelf_categories_recount();}
    if(command==CATEGORY_REMOVE)shelf_category_selection_save();
    if(!s_folder_ready){s_category_ui.blocked=true;s_category_ui.screen=CATEGORY_LIST;copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"文件已整理，目录需重新读取");return APP_REDRAW_PAGE;}
    if(command==CATEGORY_CREATE && !create_assign) {
        category_start_books(ctx,created,false); return APP_REDRAW_PAGE;
    }
    if(command==CATEGORY_MOVE || command==CATEGORY_UNCLASSIFY || create_assign) {
        for (int i=0;i<s_count;++i) if (s_shelf[i].selected) s_shelf[i].new_book=false;
        book_view_t parent=s_category_parent;
        category_reset(); s_view=parent==BULK?BULK:SHELF; s_shelf_selecting=false; clear_selection();
        if(adding || create_assign)category_select(ctx,create_assign?created:target);
        else {sort_shelf(ctx);if(s_view==SHELF)shelf_category_restore(ctx);}
        if(s_view==BULK) {
            if(changed)snprintf(s_batch_message,sizeof(s_batch_message),ui_tr("%s %u 本"),command==CATEGORY_UNCLASSIFY?ui_tr("已移出本类"):ui_tr("已归类"),changed);
            else copy_text(s_batch_message,sizeof(s_batch_message),"无需变更，原归属不变");
        }
    } else {
        s_category_ui.screen=(command==CATEGORY_UP || command==CATEGORY_DOWN)?CATEGORY_ORDER:CATEGORY_LIST;
        copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),command==CATEGORY_RENAME?"分类名称已保存":
            command==CATEGORY_REMOVE?"书籍已移回 books，空目录已删除":command==CATEGORY_MIGRATE?"旧分类迁移完成":"分类顺序已保存");
        book_category_ui_refresh(&s_category_ui,&s_shelf_categories,s_category_ui.source);
        sort_shelf(ctx);
    }
    return APP_REDRAW_PAGE;
}

static void refresh_cached_progress(app_ctx_t* ctx) {
    const uint32_t revision=book_progress_revision();
    if(s_progress_revision==revision){if(s_view==SHELF)shelf_category_restore(ctx);return;}
    s_progress_revision=revision;
    // 目录没变也要补一次：阅读只写进度，不改存储版本，否则刚读完的书不会出现。
    // Backfill even when the listing is unchanged: reading writes progress and never bumps the
    // store revision, so a freshly read book would otherwise stay invisible until a manual rescan.
    const bool added = shelf_backfill_read_books(NULL);
    bool recent_changed = false;
    char latest[BOOK_STORE_PATH_MAX];
    if (book_progress_last_path(latest, sizeof(latest))) {
        for (int i = 0; i < s_count; ++i) {
            shelf_entry_t *item = &s_shelf[i];
            if (strcmp(item->path, latest) || item->removed) continue;
            book_progress_t progress;
            item->has_progress = book_progress_load(item->path, item->size, &progress);
            uint32_t next_recent=item->has_progress?progress.last_open_s:0;
            recent_changed=item->recent!=next_recent;
            item->pct = item->has_progress ? progress.pct : 0;
            item->chapter = item->has_progress ? progress.chapter : 0;
            item->recent = next_recent;
            reader_progress_set_latest(latest);
            break;
        }
    }
    // 新增条目必须重排才能重算可见列表；只刷新进度时沿用原有顺序。
    // Added entries need a re-sort to recompute the visible list; a progress refresh alone
    // keeps the current order.
    if (added || (shelf_query().recent_sort && recent_changed)) { shelf_categories_recount(); sort_shelf(ctx); }
    if (s_view==SHELF) shelf_category_restore(ctx);
}
static void return_to_cached_shelf(app_ctx_t* ctx) {
    if (s_shelf_cache_valid && s_store_revision == book_store_revision()) refresh_cached_progress(ctx);
    else scan_shelf(ctx);
}

static void refresh_capacity(void) {
    book_store_root_t roots[BOOK_STORE_ROOT_MAX];
    int count = 0;
    s_storage[0] = 0;
    book_store_roots(roots, &count);
    for (int i = 0; i < count; ++i) {
        if (i && !roots[i].is_flash && !roots[i - 1].is_flash) continue;
        char line[64];
        snprintf(line, sizeof(line), "%s%s %.1f MB", s_storage[0] ? " · " : "", roots[i].is_flash ? ui_tr("内置余") : ui_tr("TF余"), book_store_free_bytes(&roots[i]) / 1048576.0);
        strncat(s_storage, line, sizeof(s_storage) - strlen(s_storage) - 1);
    }
}
static book_shelf_management_t shelf_management_context(void) {
    return (book_shelf_management_t){
        .retries = &s_delete_retries, .current_path = s_reader_session.book.path,
        .store_revision = &s_store_revision, .close = free_book, .discard_progress = pending_discard,
    };
}
static void shelf_managed_removed(void *ctx, const char *path) {
    (void)ctx;
    for (int i = 0; i < s_count; ++i)
        if (!strcmp(s_shelf[i].path, path)) s_shelf[i].removed = true;
    refresh_capacity();
}
static void manage_apply(app_ctx_t* ctx) {
    book_shelf_management_t management = shelf_management_context();
    book_shelf_manage_result_t result = book_shelf_manage_one(&management, &s_managed,
        s_delete_confirm, &s_file_removed, shelf_managed_removed, NULL);
    if (result.reserve_failed) {
        copy_text(s_manage_message, sizeof(s_manage_message), "内存不足，无法保留删除重试记录");
        s_clear_confirm = false;
        return;
    }
    esp_err_t err = result.error;
    s_clear_confirm = false;
    if (err != ESP_OK) {
        copy_text(s_manage_message, sizeof(s_manage_message), s_file_removed ?
                  "文件已删除，进度清理失败，请重试" : s_delete_confirm ?
                  "文件删除失败，请检查存储后重试" : "进度清理失败，请重新尝试");
        return;
    }
    s_view = SHELF;
    int write = 0, leaf = ctx->leaf;
    for (int i = 0; i < s_count; ++i) {
        if (!strcmp(s_shelf[i].path, s_managed.path)) {
            if (s_file_removed) continue;
            s_shelf[i].has_progress = false; s_shelf[i].pct = 0; s_shelf[i].chapter = 0; s_shelf[i].recent = 0;
        }
        s_shelf[write++] = s_shelf[i];
    }
    s_count = write;
    sort_shelf(ctx);
    ctx->leaf = leaf < leaves() ? leaf : leaves() - 1;
}

/* ---- 输入与生命周期 / Input and lifecycle ---- */

static bool reader_turn_chrome(app_ctx_t *ctx) {
    // 翻页只收起面板与滑块，保留状态栏、页眉与页脚的显隐设置。
    // Turns collapse panels and sliders while preserving status, header and footer visibility.
    (void)ctx;
    bool changed = s_reader_panel != READER_PANEL_NONE || s_reader_slider >= 0;
    if (s_reader_panel == READER_PANEL_BACKGROUND) ui_reader_bg_sheet_close();
    if (s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) reader_presets_reset_state(false);
    s_reader_panel = READER_PANEL_NONE;
    s_reader_slider = -1;
    reader_chapter_scrubber_reset();
    if (changed) { invalidate_prep(); s_reader_text_frame = false; }
    return changed;
}

static void reader_background_changed(void) {
    // 切换背景后清掉旧背景的翻页预绘，并同步插图满宽规则；切回纯白时释放底图缓存。
    // Invalidate prefetched pages after switching background, sync image bleed width, and free RAM on white.
    const bool has_bg = app_settings_book_background_path()[0] != '\0';
    lock_draw();
    invalidate_prep();
    book_layout_set_image_bleed_width(has_bg ? 0 : READER_WIDTH);
    if (!has_bg) ui_reader_background_release();
    unlock_draw();
    s_reader_text_frame = false;
}
static bool reader_turn_restore(void *context,const void *origin) {
    return reader_restore_origin_layout(context,origin,false);
}
#ifdef ESP_PLATFORM
static esp_err_t reader_turn_slice(void *context,size_t chapter,uint32_t range,bool last) {
    return reader_slice_load(context,chapter,range,NULL,last);
}
#endif
// 翻页事务由主任务同步执行；复用 PSRAM 快照，避免触摸深栈再叠加一份章节坐标。
// Turns run synchronously on the main task; reuse a PSRAM snapshot instead of adding chapter coordinates to the deep touch stack.
static EXT_RAM_BSS_ATTR reader_jump_origin_t s_turn_origin;
static app_redraw_t turn_page(app_ctx_t* ctx, int dir) {
    s_excerpt_forward = false;
    reader_auto_turn_reset();
    if (s_sweep_confirm) return APP_REDRAW_NONE;
    if (s_dictionary_selection.active) return dictionary_dismiss();
    // 划线模式的预览选区不拦截翻页（边缘自动跨页要用），但翻页前先清掉旧页预览。
    // The sweep preview selection never blocks a turn (used for edge cross-page sweeping); clear the old-page preview first.
    if (s_sweep.active && s_sweep_selection.active) reader_selection_cancel(&s_sweep_selection);
#if CONFIG_READER_PERF
    reader_perf_request("turn");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    // 翻页就是用户操作：音量键、上键和蓝牙翻页器都不经过触摸帧，只有在这里登记才能重置自动休眠计时。
    // A turn is user activity: the side keys, the up key and the page turner never pass a touch frame,
    // so only noting it here restarts the idle-lock clock.
    ctx->user_activity = true;
    TD_LOGI("TURN dir=%d ch=%u pg=%u", dir, (unsigned)s_reader_session.position.chapter, (unsigned)s_reader_session.position.page);
    s_reader_footer_strong = false;
    if (!s_text || s_clear_confirm || s_landscape_notice_open) return APP_REDRAW_NONE;
    reader_capture_jump_origin(&s_turn_origin);
    const size_t prior_chapter=s_turn_origin.layout.position.chapter;
    const int prior_pct = (int)percent(s_turn_origin.layout.position.page);
    // 页面图片表可能随跨章加载替换，旧页资格以实际成功显示的画面为准。
    // Chapter loads may replace the image table; the old-page eligibility comes from the displayed frame.
    bool from_text_frame = s_reader_text_frame;
    bool from_stable_frame = s_reader_stable_frame;
    const reader_step_ops_t turn_ops={.turn={.context=ctx,.load=reader_turn_load,
#ifdef ESP_PLATFORM
        .prepare=reader_prepare_page,
#endif
        },.active=reader_jump_has_text,.restore=reader_turn_restore,.origin=&s_turn_origin,
#ifdef ESP_PLATFORM
        .slice=reader_turn_slice,
#endif
    };
    const reader_step_result_t step=reader_controller_turn(&s_reader_controller,&s_reader_session.position,dir,&turn_ops);
    if (step==READER_STEP_REFUSED) return APP_REDRAW_NONE;
    if (step==READER_STEP_STAY) return reader_turn_chrome(ctx)?APP_REDRAW_PAGE:APP_REDRAW_NONE;
    if (step==READER_STEP_NO_BODY) { s_view=SHELF; return APP_REDRAW_PAGE; }
    if (step!=READER_STEP_MOVED) {
        if (step==READER_STEP_CHAPTER_FAILED && s_text) save_progress();
        set_reader_view(s_text?TOC:SHELF);
        size_t chapter=step==READER_STEP_ORIGIN_LOST?prior_chapter:s_reader_session.position.chapter;
        ctx->leaf=s_text?chapter/BOOK_TOC_ROWS:0;
        return APP_REDRAW_PAGE;
    }
    // 跨午夜以翻页前的章节和进度结算旧日时长。
    // Settle a midnight turn using the old day’s chapter and progress.
    track_ticket_stats_at(ctx, false, (unsigned)prior_chapter, prior_pct);
    // 先选择旧布局的目标页，随后重排保留目标位置，不跨过未读段落。
    // Choose the destination in the old layout first, then reflow to retain its reading position.
    bool chrome_changed = reader_turn_chrome(ctx);
    if (!s_text) return APP_REDRAW_PAGE;
    s_jump_offset = SIZE_MAX;
    if (dir < 0) reader_excerpt_reposition();
    s_last_turn_ms = s_stats_activity_ms = ctx->now_ms;
    ++s_stats_pending_turns;
    ++s_session_turns;
    app_reading_journal_record(s_reader_session.book.path,s_reader_session.book.title,
        s_reader_session.book.file_size,(unsigned)s_reader_session.position.chapter,0,1,
        (int)percent(s_reader_session.position.page));
    uint8_t full_pages = app_settings_reader_full_pages();
    if (full_pages) ++s_turns;
    else s_turns = 0;
    s_reader_cleanup = full_pages > 0 && s_turns >= full_pages;
    if (s_reader_cleanup) s_turns = 0;
    const bool chapter_changed = s_reader_session.position.chapter != prior_chapter;
#if CONFIG_READER_PERF
    reader_perf_commit(chapter_changed ? "chapter_turn" : "turn");
#endif
    reader_progress_note_turn(chapter_changed);
    // 预渲染未命中时也使用 GL16；到达设定页数后在本次翻页整屏全刷。
    // A cache miss still uses GL16; the selected turn count triggers a full-screen refresh on this turn.
    app_redraw_t redraw = paint_reading(ctx, MODE_GL16);
    const reader_turn_frame_t frame = {
        .chrome_changed = chrome_changed, .area_redraw = redraw == APP_REDRAW_AREA,
        .from_text = from_text_frame, .from_stable = from_stable_frame,
        .images = book_layout_page_image_count(s_reader_session.position.page) != 0,
        .background = reader_background_path()[0] != 0,
        .cleanup = s_reader_cleanup,
        .water_effect = !reader_night_active() && READER_WIDTH <= READER_HEIGHT && app_settings_reader_turn_effect() == 1,
        .chapter_changed = chapter_changed,
    };
    reader_turn_effects_t effects = reader_turn_effects(&frame);
    const bool comic_turn = !chrome_changed && s_reader_image_refresh_pending &&
        reader_art_first_comic();
    s_reader_turn_pending = effects.text || comic_turn;
    s_reader_turn_backward = dir < 0;
    s_turn_op = chapter_changed ? (dir < 0 ? "prev_ch" : "next_ch") : (dir < 0 ? "prev" : "next");
    // 水波纹走原厂 GL16 表，灰阶转换逐对校准，阅读背景页同样适用；插图页仍排除。
    // The ripple rides the vendor GL16 table with per-pair calibrated transitions, so
    // reading backgrounds qualify; image pages stay excluded.
    s_water_turn_pending = effects.water;
    s_water_turn_dir = dir > 0 ? E0470_TURN_RTL : E0470_TURN_LTR;
    // 换章页脚恢复默认 GL16 清理；普通页脚仍走短 DU，整屏清理不重复输出页脚。
    // Restore default GL16 cleanup for chapter footers; ordinary footers use short DU and full cleanup never replays them.
    s_reader_footer_strong = effects.footer_strong;
#if MOGO_READER_NIGHT_27
    s_night_turn_pending = reader_night_active();
    if (s_night_turn_pending) s_night_prep_dir = dir;
#endif
    s_excerpt_forward = dir > 0;
    return chrome_changed ? APP_REDRAW_PAGE : redraw;
}
static void reader_reflow_begin(void) {
#ifdef ESP_PLATFORM
    reader_close_rich_note();
#endif
    lock_draw();
    invalidate_prep();
}

static bool reader_reflow_build(size_t offset, size_t *page) {
    const bool ready = reader_controller_reflow_at(&s_reader_session, body_rect(), s_px, offset, page);
#ifdef ESP_PLATFORM
    // 成功的切片事务已原子替换正文；失败仍借用旧片。/ Successful slice reflow replaces text atomically; failures keep the current borrow.
    if (ready && s_reader_session.sliced) reader_bind_chapter();
#endif
    return ready;
}

static void reader_apply_book_fonts(app_ctx_t *ctx) {
    s_fonts_reload_pending=false;
    const bool before=s_book_fonts_applied, next=app_settings_book_fonts();
    if (next==before) return;
    book_set_embedded_fonts(next);
    if (s_text && book_kind()==BOOK_KIND_EPUB) {
        const size_t anchor=reader_page_offset(s_reader_session.position.page);
        bool ready;
#ifdef ESP_PLATFORM
        if (s_reader_session.sliced) {
            dictionary_cancel();
            reader_reflow_begin();
            size_t page;
            ready=reader_reflow_build(anchor,&page);
            if (ready) {
                s_jump_page=s_reader_session.position.page=page;
                s_jump_offset=anchor;
            }
            unlock_draw();
            if (ready) {
                prepare_inline_image();
                reader_excerpt_reposition();
            } else copy_text(s_message,sizeof(s_message),"排版失败：内存不足或章节过长");
        } else
#endif
        ready=load_chapter(ctx,s_reader_session.position.chapter,anchor,false);
        if (!ready) {
            book_set_embedded_fonts(before);
            app_settings_set_book_fonts(before);
            return;
        }
    }
    s_book_fonts_applied=next;
}

static const reader_reflow_t *reader_reflow_context(void) {
    _Static_assert((int)MARGIN_LEFT == READER_REFLOW_LEFT && (int)MARGIN_RIGHT == READER_REFLOW_RIGHT &&
                   (int)MARGIN_TOP == READER_REFLOW_TOP && (int)MARGIN_BOTTOM == READER_REFLOW_BOTTOM &&
                   (int)MARGIN_COUNT == READER_REFLOW_MARGINS && BOOK_MARGIN_MIN == READER_REFLOW_MARGIN_MIN &&
                   BOOK_MARGIN_MAX == READER_REFLOW_MARGIN_MAX &&
                   BOOK_MARGIN_V_MAX == READER_REFLOW_MARGIN_V_MAX, "reader margin contract");
    static const reader_reflow_t reflow = {
        .position = &s_reader_session.position, .px = &s_px,
        .margins = s_margin, .line_spacing = &s_line_spacing,
        .begin = reader_reflow_begin, .end = unlock_draw,
        .build = reader_reflow_build, .save = save_progress,
    };
    return &reflow;
}

static void reader_set_orientation_locked(display_orientation_t next) {
    display_orientation_set(next);
    book_layout_set_image_bleed_width(app_settings_book_background_path()[0] ? 0 : READER_WIDTH);
}

// 页面交还绘制资源，控制器验证目标页并决定提交或回滚。/ The page returns draw resources; the controller verifies, commits, or restores the anchor page.
static bool reader_orientation_apply_opts(display_orientation_t next, bool save_after) {
    const display_orientation_t previous = display_orientation_get();
    if (previous != next) reader_chapter_scrubber_reset();
    if (previous == next) return false;
    const size_t offset = s_text ? reader_page_offset(s_reader_session.position.page) : 0;
    dictionary_cancel();
    lock_draw();
    invalidate_prep();
    const reader_rotation_ops_t ops = {
        .set = reader_set_orientation_locked, .build = reader_reflow_build,
    };
    const reader_rotation_result_t result = reader_controller_rotate_locked(s_text ? &s_reader_session.position : NULL,
                                                                             offset, previous, next, &ops);
    const bool ok = result == READER_ROTATED, restored = result != READER_ROTATION_LOST_LAYOUT;
    if (s_text && restored) {
        s_jump_offset = offset;
        s_jump_page = s_reader_session.position.page;
    }
    unlock_draw();
    if (!restored) { free_book(); s_view = SHELF; }
    else {
        release_page_images();
        if (ok && s_text) {
            prepare_inline_image();
            if (save_after) save_progress();
        }
    }
    s_reader_chrome_fp_valid = false;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = false;
    reader_motion_reset_gate();
    if (!ok) s_orientation_retry_ms = esp_timer_get_time() / 1000 + 2000;
    else if (READER_WIDTH <= READER_HEIGHT) {
        s_landscape_notice_open = s_landscape_notice_mute = false;
        if (!strcmp(s_reader_notice, s_landscape_turn_notice)) s_reader_notice[0] = 0;
    } else if (s_view == READING && s_text &&
               (s_orientation.locked == DISPLAY_ORIENTATION_PORTRAIT ||
                s_orientation.locked == DISPLAY_ORIENTATION_INVERTED)) {
        // 仅提示进入横屏；暂用系统竖屏后回到会话方向不重复提示，已选择不再提示时跳过。
        // Notify on entering landscape unless muted; restoring after temporary system portrait does not repeat.
        if (!app_settings_reader_landscape_notice_muted()) {
            s_reader_notice[0] = 0;
            s_landscape_notice_open = true;
            s_landscape_notice_mute = false;
        }
    }
    return ok || !restored;
}
static bool reader_orientation_apply(display_orientation_t next) {
    return reader_orientation_apply_opts(next, true);
}

static app_redraw_t reader_landscape_notice_dismiss(app_ctx_t *ctx, bool confirm) {
    bool mute = confirm && s_landscape_notice_mute;
    s_landscape_notice_open = false;
    s_landscape_notice_mute = false;
    if (mute && !app_settings_set_reader_landscape_notice_muted(true)) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "设置未保存，请重试");
        s_reader_notice_until = ctx->now_ms + 2000;
    }
    ctx->user_activity = true;
    s_stats_activity_ms = ctx->now_ms;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_landscape_notice_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
    const ui_reader_notice_confirm_layout_t layout =
        ui_reader_notice_confirm_layout(s_landscape_turn_notice, app_settings_system_font_size());
    if (ui_rect_hit(layout.checkbox, ev->x0, ev->y0) && ui_rect_hit(layout.checkbox, ev->x, ev->y)) {
        s_landscape_notice_mute = !s_landscape_notice_mute;
        ctx->user_activity = true;
        s_stats_activity_ms = ctx->now_ms;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(layout.confirm, ev->x0, ev->y0) && ui_rect_hit(layout.confirm, ev->x, ev->y))
        return reader_landscape_notice_dismiss(ctx, true);
    return APP_REDRAW_NONE;
}

// 按当前目录位置解析上一章/下一章目标；优先使用书内目录，无目录时退回物理章节。
// Resolve previous/next chapter targets from TOC navigation first, falling back to raw chapters.
static bool reader_chapter_jump_target(int dir, size_t *out_nav, size_t *out_chapter) {
    const size_t entries=book_navigation_count();
    return reader_turn_chapter_target(dir,book_chapter_count(),s_reader_session.position.chapter,entries,
        entries && dir ? current_toc_position() : SIZE_MAX,book_navigation_chapter,out_nav,out_chapter);
}

static bool reader_chapter_jump_available(int index) {
    return reader_chapter_jump_target(index ? 1 : -1, NULL, NULL);
}

static void reader_chapter_bar_title(char *dst, size_t cap) {
    if (!cap) return;
    dst[0] = 0;
    char raw[128] = {0};
    size_t toc = current_toc_position();
    if (toc != SIZE_MAX && book_navigation_title(toc, raw, sizeof(raw)) == ESP_OK && raw[0]) {
        // 使用目录章节标题。/ Use the current TOC entry title.
    } else if (s_reader_session.book.chapter_title[0]) {
        copy_text(raw, sizeof(raw), s_reader_session.book.chapter_title);
    } else if (s_chapter_heading_title[0]) {
        copy_text(raw, sizeof(raw), s_chapter_heading_title);
    } else if (book_chapter_title(s_reader_session.position.chapter, raw, sizeof(raw)) != ESP_OK) {
        raw[0] = 0;
    }
    size_t out = 0;
    bool gap = false;
    for (const unsigned char *p = (const unsigned char *)raw; *p && out + 1 < cap;) {
        unsigned char c = *p;
        if (c <= 0x20 || c == 0x7f) { gap = out != 0; ++p; continue; }
        if (gap && out + 2 < cap) dst[out++] = ' ';
        gap = false;
        int bytes = c < 0x80 ? 1 : c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : c >= 0xc0 ? 2 : 1;
        if (out + (size_t)bytes >= cap) break;
        for (int i = 0; i < bytes && *p; ++i) dst[out++] = (char)*p++;
    }
    while (out && dst[out - 1] == ' ') --out;
    dst[out] = 0;
}

static app_redraw_t reader_jump_chapter(app_ctx_t *ctx, int dir) {
    if (s_view != READING || !s_text || s_clear_confirm) return APP_REDRAW_NONE;
    size_t target_nav = SIZE_MAX, target_chapter = SIZE_MAX;
    if (!reader_chapter_jump_target(dir, &target_nav, &target_chapter)) return APP_REDRAW_NONE;
#if CONFIG_READER_PERF
    reader_perf_request("chapter_jump");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    ctx->user_activity = true;
    s_stats_activity_ms = ctx->now_ms;
    reader_chapter_scrubber_reset();
    reader_stage_jump_position();
    const reader_jump_origin_t origin = reader_jump_origin();
    const char *anchor = target_nav != SIZE_MAX ? book_navigation_anchor(target_nav) : NULL;
    size_t source_offset = target_nav != SIZE_MAX ? book_navigation_source_offset(target_nav) : SIZE_MAX;
    if (!load_chapter_at(ctx, target_chapter, 0, false, anchor, source_offset)) {
        reader_flush_jump_origin();
        if (!s_text) {
            s_view = SHELF;
            s_reader_panel = READER_PANEL_NONE;
        } else {
            copy_text(s_reader_notice, sizeof(s_reader_notice),
                      s_message[0] ? s_message : "章节加载失败，请重试");
            s_reader_notice_until = ctx->now_ms + 2000;
        }
        s_reader_tools_toggle = false;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    const reader_turn_ops_t ops={.context=ctx,.load=reader_turn_load};
    if (!reader_turn_chapter_visible(&s_reader_session.position,dir,target_chapter,book_chapter_count(),
        &ops,reader_scan_hidden_to,reader_jump_has_text)) {
        if (!reader_restore_jump_origin(ctx, &origin)) s_reader_panel = READER_PANEL_NONE;
        reader_flush_jump_origin();
        return APP_REDRAW_PAGE;
    }
    prepare_inline_image();
    reader_excerpt_reposition();
#if CONFIG_READER_PERF
    reader_perf_commit("chapter_jump");
#endif
    if (s_reader_session.position.chapter != target_chapter) target_nav = current_toc_position();
    if (target_nav != SIZE_MAX) {
        s_selected_toc = target_nav;
        char entry_title[sizeof(s_reader_session.book.chapter_title)];
        if (book_navigation_title(target_nav, entry_title, sizeof(entry_title)) == ESP_OK)
            copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), entry_title);
    }
    s_reader_chrome_fp_valid = false;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = false;
    s_reader_text_frame = s_reader_stable_frame = false;
    s_reader_tools_toggle = false;
    reader_queue_jump_landing();
    invalidate_prep();
#if MOGO_READER_NIGHT_27
    // 正文跳章重绘整页，但与普通翻页共用夜间差分；工具栏仍走原有路径。
    // A bare chapter jump repaints the page using the ordinary night differential; the toolbar keeps its existing path.
    s_night_turn_pending = s_reader_panel == READER_PANEL_NONE && reader_night_active();
#endif
    return APP_REDRAW_PAGE;
}

static bool reader_orientation_portrait_opts(bool save_after) {
    bool changed = reader_orientation_apply_opts(DISPLAY_ORIENTATION_PORTRAIT, save_after);
    // 系统几何必须是竖屏；若竖屏重排无法恢复，按既有关书路径清理。
    // System geometry must be portrait; close through the existing cleanup if portrait reflow cannot be restored.
    if (display_orientation_get() != DISPLAY_ORIENTATION_PORTRAIT) {
        save_progress(); free_book(); s_view = SHELF;
        return true;
    }
    return changed;
}
static bool reader_orientation_portrait(void) {
    return reader_orientation_portrait_opts(true);
}
static bool reader_orientation_sync(void) {
    if (s_view != READING || !s_text || (s_reader_panel != READER_PANEL_NONE && s_reader_panel != READER_PANEL_TOOLS))
        return reader_orientation_portrait();
    const display_orientation_t next = s_orientation.locked;
    bool changed = reader_orientation_apply(next);
    if (display_orientation_get() != next)
        s_orientation.locked = display_orientation_get();
    return changed;
}
static bool rotation_available(app_ctx_t *ctx) {
    return ctx->acc && s_view == READING && s_text && !s_clear_confirm && !s_landscape_notice_open &&
        (s_reader_panel == READER_PANEL_NONE || s_reader_panel == READER_PANEL_TOOLS);
}
static bool rotation_enabled(app_ctx_t *ctx) { (void)ctx; return s_orientation.automatic; }
static void on_rotation_toggle(app_ctx_t *ctx) {
    if (!rotation_available(ctx)) return;
    s_orientation.automatic = !s_orientation.automatic;
    s_orientation.locked = display_orientation_get();
    if (!s_orientation.automatic) s_reader_locked_orientation = s_orientation.locked;
    reader_orientation_cancel(&s_orientation);
    reader_motion_reset_gate();
}
static bool on_system_overlay_opts(app_ctx_t *ctx, bool save_after) {
    reader_orientation_cancel(&s_orientation);
    bool changed = reader_orientation_portrait_opts(save_after);
    if (changed) {
        if (s_text) (void)ui_reader_background_prepare(reader_background_path());
        render(ctx, ctx->fb);
    }
    return changed;
}
static bool on_system_overlay(app_ctx_t *ctx) {
    if (s_view == OPENING) return false;
    return on_system_overlay_opts(ctx, true);
}

static app_redraw_t apply_reader_layout(app_ctx_t* ctx, int next_px,
                                        const int next_margin[MARGIN_COUNT],
                                        uint8_t next_line, uint8_t next_para) {
#if CONFIG_READER_PERF
    reader_perf_begin("reflow");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    (void)ctx;
    return reader_reflow_layout(reader_reflow_context(), next_px, next_margin, next_line, next_para)
        ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}

static app_redraw_t apply_reader_typography(app_ctx_t* ctx, int tracking_index) {
    (void)ctx;
    if (!s_text) return APP_REDRAW_NONE;
    return reader_reflow_typography(reader_reflow_context(), tracking_index)
        ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}

static app_redraw_t apply_reader_indent(app_ctx_t* ctx, int em, int adjustment) {
    (void)ctx;
    if (!s_text) return APP_REDRAW_NONE;
    return reader_reflow_indent(reader_reflow_context(), em, adjustment)
        ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}

static app_redraw_t reader_indent_finish(app_ctx_t *ctx,bool commit) {
    int value=s_indent_hold.value;
    bool valid=commit&&!s_indent_hold.cancelled;
    reader_indent_hold_cancel();
    if(valid){
        app_redraw_t redraw=apply_reader_indent(ctx,app_settings_book_indent(),value);
        if(redraw!=APP_REDRAW_NONE)return redraw;
    }
    return reader_indent_feedback(ctx);
}
static app_redraw_t reader_indent_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev,bool *handled) {
    *handled=false;
    if(s_view!=READING||s_reader_panel!=READER_PANEL_LAYOUT_SETTINGS||s_clear_confirm){reader_indent_hold_cancel();return APP_REDRAW_NONE;}
    if(ev->type==UI_GESTURE_PRESS){
        reader_indent_hold_cancel();int control=indent_adjust_hit(ev->x0,ev->y0);
        if(control<0||ctx->consumed||ctx->now_ms<0)return APP_REDRAW_NONE;
        s_indent_hold.active=true;s_indent_hold.control=control;s_indent_hold.value=app_settings_book_indent_adjust();
        s_indent_hold.last_ms=ctx->now_ms;s_indent_hold.next_ms=ctx->now_ms+UI_LONG_PRESS_MS;
        s_pressed_control=-1;*handled=true;
        return reader_indent_feedback(ctx);
    }
    if(!s_indent_hold.active)return APP_REDRAW_NONE;
    *handled=true;
    bool inside=indent_adjust_hit(ev->x,ev->y)==s_indent_hold.control;
    if(ctx->consumed||!inside||ctx->now_ms<s_indent_hold.last_ms){
        s_indent_hold.cancelled=true;
        if(ev->type==UI_GESTURE_TAP||ev->type==UI_GESTURE_CANCEL||ctx->released)return reader_indent_finish(ctx,false);
        return reader_indent_feedback(ctx);
    }
    if(ev->type==UI_GESTURE_TAP){
        if(!s_indent_hold.repeated){
            int next=s_indent_hold.control==1?0:s_indent_hold.value+(s_indent_hold.control==0?-1:1);
            s_indent_hold.value=next<-100?-100:next>100?100:next;
        }
        return reader_indent_finish(ctx,true);
    }
    if(ev->type==UI_GESTURE_CANCEL){
        bool released=ctx->released&&ctx->touch&&!ctx->touch->touched;
        return reader_indent_finish(ctx,released);
    }
    if(ev->type==UI_GESTURE_SWIPE_L||ev->type==UI_GESTURE_SWIPE_R||ev->type==UI_GESTURE_SWIPE_U||ev->type==UI_GESTURE_SWIPE_D)return reader_indent_finish(ctx,false);
    return APP_REDRAW_NONE;
}
static app_redraw_t reader_indent_hold_tick(app_ctx_t *ctx) {
    if(!s_indent_hold.active)return APP_REDRAW_NONE;
    if(s_view!=READING||s_reader_panel!=READER_PANEL_LAYOUT_SETTINGS||s_clear_confirm||ctx->request_app||ctx->request_menu||ctx->request_return){reader_indent_hold_cancel();return APP_REDRAW_NONE;}
    if(s_indent_hold.cancelled)return APP_REDRAW_NONE;
    bool held=!ctx->released&&ctx->touch&&ctx->touch->touched&&ctx->touch->count==1;
    if(!held||ctx->now_ms<s_indent_hold.last_ms||indent_adjust_hit(ctx->touch->x,ctx->touch->y)!=s_indent_hold.control){
        s_indent_hold.cancelled=true;return reader_indent_feedback(ctx);
    }
    if(ctx->consumed)return APP_REDRAW_NONE;
    s_indent_hold.last_ms=ctx->now_ms;
    if(s_indent_hold.control==1||ctx->now_ms<s_indent_hold.next_ms)return APP_REDRAW_NONE;
    // 推屏慢时不补发跳变，每次仍只改1px；重排和NVS写入留到松手。
    // Never catch up after slow output: retain 1px steps and defer reflow/NVS writes until release.
    s_indent_hold.next_ms=ctx->now_ms+120;s_indent_hold.repeated=true;
    int next=s_indent_hold.value+(s_indent_hold.control==0?-1:1);
    if(next<-100||next>100)return APP_REDRAW_NONE;
    s_indent_hold.value=next;ctx->user_activity=true;
    return reader_indent_feedback(ctx);
}

static app_redraw_t reader_manual_refresh(app_ctx_t* ctx) {
    (void)ctx;
    if (!s_text) return APP_REDRAW_NONE;
#if MOGO_READER_NIGHT_27
    s_night_manual_clean_pending = s_view == READING && reader_night_active();
#endif
    s_reader_panel = READER_PANEL_NONE;
    s_reader_slider = -1;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = false;
    s_water_turn_pending = s_reader_cleanup = false;
    s_du_count = s_turns = 0;
    invalidate_prep();
    return APP_REDRAW_FULL;
}

#if MOGO_READER_NIGHT_27
static app_redraw_t reader_night_quick_full_refresh(app_ctx_t *ctx) {
    if (s_view != READING || !s_text || !reader_night_active() || s_clear_confirm ||
        s_dictionary_selection.active || s_landscape_notice_open) return APP_REDRAW_NONE;
    return reader_manual_refresh(ctx);
}

static bool reader_night_set(app_ctx_t *ctx, bool enabled) {
    const bool previous = s_night_enabled;
    if (previous == enabled) return true;
    if (enabled && !reader_night_switch_visible()) return false;
    const bool was_hidden = reader_images_hidden();
    const size_t offset = reader_page_offset(s_reader_session.position.page);
    s_night_enabled = enabled;
    const bool hidden = reader_images_hidden();
    const bool reflow = was_hidden != hidden && s_image_count > 0;

    lock_draw();
    invalidate_prep();
    book_layout_set_images_visible(!hidden);
    size_t page;
    bool ok = !reflow || reader_reflow_build(offset, &page);
    bool restored = true;
    if (!ok) {
        s_night_enabled = previous;
        book_layout_set_images_visible(!was_hidden);
        restored = reader_reflow_build(offset, &page);
    }
    if (reflow && restored) {
        s_reader_session.position.page = page;
        s_jump_page = s_reader_session.position.page;
        s_jump_offset = offset;
    }
    // 预绘失效后同步切换正文与阅读线用墨，失败回滚则应用恢复后的状态。
    // Switch text and guide ink together after prefetch invalidation, using the restored state after rollback.
    if (restored) {
        const bool night = reader_night_active();
        app_font_suppress_reading_antialias(night);
        book_layout_set_reading_line_monochrome(night);
    }
    unlock_draw();
    if (!restored) {
        free_book();
        s_view = SHELF;
        ctx->leaf = 0;
        return false;
    }
    if (reflow) {
        release_page_images();
        if (ok && hidden) skip_hidden_image_pages(ctx, 1);
        if (!s_text) return false;
#ifdef ESP_PLATFORM
        // 隐图扫描可能到达不可物化的页；不能把未准备的布局交给纯绘制。
        // A hidden-art scan can end at an unmaterialized page; never pass it to pure paint.
        if (!reader_prepare_page(s_reader_session.position.page)) {
            s_night_enabled=previous;
            free_book();
            s_view=SHELF;
            ctx->leaf=0;
            return false;
        }
#endif
        prepare_inline_image();
        reader_excerpt_reposition();
    }
    s_reader_chrome_fp_valid = false;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = false;
    s_night_turn_pending = s_night_manual_clean_pending = false;
    return ok;
}

static app_redraw_t reader_night_toggle(app_ctx_t *ctx) {
    if (!s_night_enabled && !display_refresh_night_text_available()) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "夜间模式暂不可用");
        s_reader_notice_until = ctx->now_ms + 2000;
        return APP_REDRAW_PAGE;
    }
    if (!reader_night_set(ctx, !s_night_enabled)) {
        if (s_text) {
            copy_text(s_reader_notice, sizeof(s_reader_notice), "排版失败，请重试");
            s_reader_notice_until = ctx->now_ms + 1800;
        }
        return APP_REDRAW_PAGE;
    }
    s_reader_panel = READER_PANEL_NONE;
    s_turns = 0;
    invalidate_prep();
    display_request_full_refresh();
    return APP_REDRAW_FULL;
}
#endif

static app_redraw_t apply_reader_option(app_ctx_t* ctx, int kind) {
    (void)ctx;
    if (!s_text || kind < 0 || kind > 3) return APP_REDRAW_NONE;
    bool previous = kind == 0 ? app_settings_reader_statusbar() :
                    kind == 1 ? app_settings_reader_hide_images() :
                    kind == 2 ? app_settings_book_vertical() : app_settings_book_styles();
    lock_draw();
    size_t off = book_layout_page_start_offset(s_reader_session.position.page);
    invalidate_prep();
    bool ok = reader_reflow_option_locked(reader_reflow_context(), kind, previous, off);
    if (!ok) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "排版失败，请重试");
        s_reader_notice_until = esp_timer_get_time() / 1000 + 1800;
    }
    unlock_draw();
    if (ok) {
        release_page_images();
        prepare_inline_image();
        s_jump_offset = SIZE_MAX;
        save_progress();
    }
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = false;
    s_water_turn_pending = false;
    return APP_REDRAW_PAGE;
}

// 返回主页以本次开书来源为准；分类页码已在书架开书前记忆，不被目录/工具栏覆盖。
// Return to this opening's origin; shelf category/page were saved before opening, independently of TOC/tools.
static app_redraw_t reader_return(app_ctx_t *ctx) {
    if (s_reader_return_home) {
        // 跨页由 book_on_exit 保存；返回本页书架不会触发离页回调。
        // Cross-page navigation saves in book_on_exit; the in-page shelf return has no exit callback.
        ui_nav_request(ctx, 0);
        return APP_REDRAW_NONE;
    }
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
    // 资源诊断保留独立的关书快照，不把遍历计入延迟。/ Leave close snapshots to resource runs, outside latency measurements.
    reader_perf_begin("close_shelf");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    save_progress();
    free_book();
    s_view = SHELF;
    s_reader_panel = READER_PANEL_NONE;
    return_to_cached_shelf(ctx);
    return APP_REDRAW_PAGE;
}


static void reader_font_layout_failed(void) {
    free_book();
    s_view = SHELF;
    copy_text(s_message, sizeof(s_message), "字体重排失败，请重新打开图书");
}

static app_redraw_t select_reading_font_item(app_ctx_t *ctx, const ttf_font_item_t *item) {
    (void)ctx;
    const size_t anchor = reader_page_offset(s_reader_session.position.page);
    const reader_reflow_trial_result_t result = reader_font_reflow_select(
        reader_reflow_context(), &s_font_layout, item ? item->path : NULL, anchor);
    if (result == READER_REFLOW_TRIAL_RESTORED) return APP_REDRAW_NONE;
    if (result == READER_REFLOW_TRIAL_LOST) reader_font_layout_failed();
    else {
        s_jump_page = s_reader_session.position.page;
        s_jump_offset = anchor;
        reader_excerpt_reposition();
        save_progress();
    }
    return APP_REDRAW_PAGE;
}

static app_redraw_t apply_reader_chrome(const reader_controls_chrome_action_t *intent) {
    const reader_style_chrome_trial_t trial={.geometry=&s_reader_chrome,.position=&s_reader_session.position,
        .offset=book_layout_page_start_offset(s_reader_session.position.page),.build=reader_reflow_build};
    bool reflow=false;
    lock_draw();
    invalidate_prep();
    const reader_reflow_trial_result_t result=reader_style_chrome_apply_locked(intent,&trial,&reflow);
    unlock_draw();
    if (result==READER_REFLOW_TRIAL_LOST) {
        free_book();
        s_view = SHELF;
        copy_text(s_message, sizeof(s_message), "排版失败，请重新扫描并打开图书");
    } else if (result==READER_REFLOW_TRIAL_APPLIED && reflow) {
        release_page_images();
        prepare_inline_image();
        s_jump_offset = SIZE_MAX;
        save_progress();
    }
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = false;
    return APP_REDRAW_PAGE;
}

// 统一滑条行的轨道起点与有效跨度（含 56 px 圆角矩形滑块中心行程）。
// Unified track start and knob-center span for one-row-per-parameter sliders.
static int reader_slider_span(EpdRect rect) {
    return reader_slider_track_rect(rect).width - 80;
}
static int reader_slider_track_start(EpdRect rect) {
    return reader_slider_track_rect(rect).x + 40;
}
static int slider_index(EpdRect rect, int x, int count) {
    int span = reader_slider_span(rect);
    int pos = x - reader_slider_track_start(rect);
    int index = span > 0 && count > 1 ? (pos * (count - 1) + span / 2) / span : 0;
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    return index;
}
static int reader_slider_step_hit(EpdRect rect, int x, int y) {
    if (ui_rect_hit(reader_slider_minus_rect(rect), x, y)) return -1;
    if (ui_rect_hit(reader_slider_plus_rect(rect), x, y)) return 1;
    return 0;
}
static int reader_line_input_for(EpdRect rect, int x, int current, bool dragging);
static int reader_slider_adjust(int slider, int current, int step) {
    int level;
    if (slider == 0) {
        level = current - BOOK_PX_MIN + step;
        if (level < 0) level = 0;
        if (level > BOOK_PX_MAX - BOOK_PX_MIN) level = BOOK_PX_MAX - BOOK_PX_MIN;
        return BOOK_PX_MIN + level;
    }
    if (slider >= 1 && slider <= 4) {
        level = reader_margin_level_for(slider - 1, current) + step;
        if (level < 0) level = 0;
        int max = reader_margin_choices(slider - 1) - 1;
        if (level > max) level = max;
        return reader_margin_value_for(slider - 1, level);
    }
    if (slider == 5) {
        /* 步进沿方向吸附到 10 个百分点档位，旧非整档值也不会跳档。 */
        /* Step snaps directionally to 10-point stops, including legacy off-stop values. */
        const EpdRect line = reader_slider_rect(5), track = reader_slider_track_rect(line);
        const int x = step < 0 ? track.x - 1 : track.x + track.width;
        return reader_line_input_for(line, x, current, false);
    }
    if (slider == 6) {
        level = app_settings_book_paragraph_level((uint8_t)current) + step;
        if (level < 0) level = 0;
        if (level >= APP_BOOK_PARAGRAPH_COUNT) level = APP_BOOK_PARAGRAPH_COUNT - 1;
        return app_settings_book_paragraph_value((uint8_t)level);
    }
    level = current + step;
    if (level < 0) level = 0;
    if (level >= APP_BOOK_TRACK_COUNT) level = APP_BOOK_TRACK_COUNT - 1;
    return level;
}

// 仅在调节时按 10 个百分点分档；旧值不在档位上时，点两端取该方向的相邻档。
// Snap only on input. From a legacy value between stops, step to the next 10-point mark in the tapped direction.
static int reader_line_input_for(EpdRect rect, int x, int current, bool dragging) {
    const int step = 10;
    const int span = reader_slider_span(rect);
    const int mid = span / 2;
    const int pos = x - reader_slider_track_start(rect);
    if (pos < 0) {
        if (dragging || current <= BOOK_READER_LINE_MIN) return BOOK_READER_LINE_MIN;
        return BOOK_READER_LINE_MIN + (current - BOOK_READER_LINE_MIN - 1) / step * step;
    }
    if (pos >= span) {
        if (dragging || current >= BOOK_READER_LINE_MAX) return BOOK_READER_LINE_MAX;
        return BOOK_READER_LINE_MIN + ((current - BOOK_READER_LINE_MIN) / step + 1) * step;
    }
    const int base = pos < mid ? BOOK_READER_LINE_MIN : BOOK_READER_LINE_DEFAULT;
    const int end = pos < mid ? BOOK_READER_LINE_DEFAULT : BOOK_READER_LINE_MAX;
    const int offset = pos < mid ? pos : pos - mid;
    const int width = pos < mid ? mid : span - mid;
    const int stops = (end - base) / step;
    return base + (offset * stops + width / 2) / width * step;
}

static int reader_margin_input_for(int side, EpdRect rect, int x, int current) {
    int level = reader_margin_level_for(side, current);
    int start = reader_slider_track_start(rect), span = reader_slider_span(rect);
    if (x < start) --level;
    else if (x >= start + span) ++level;
    else level = slider_index(rect, x, reader_margin_choices(side));
    if (level == reader_margin_level_for(side, current)) return current;
    return reader_margin_value_for(side, level);
}

static int reader_slider_at(int x, int y) {
    if (s_view != READING || !s_text || s_open_error[0] || s_clear_confirm || s_dictionary_selection.active ||
        (s_reader_panel != READER_PANEL_FONT_SETTINGS && s_reader_panel != READER_PANEL_LAYOUT_SETTINGS)) return -1;
    int first = s_reader_panel == READER_PANEL_FONT_SETTINGS ? 0 : 1;
    int end = s_reader_panel == READER_PANEL_FONT_SETTINGS ? 1 : 8;
    for (int i = first; i < end; ++i) if (ui_rect_hit(reader_slider_rect(i), x, y)) return i;
    return -1;
}

static bool reader_slider_capture(const app_ctx_t *ctx, int x, int y) {
    (void)ctx;
    return reader_slider_at(x, y) >= 0;
}

static bool dictionary_handle(const book_layout_glyph_t *g,size_t count,int x,int y,bool *first) {
    return reader_view_selection_handle(&s_dictionary_selection,g,count,x,y,first);
}

static bool book_gesture_capture_drag(const app_ctx_t *ctx, int x, int y) {
    // 划线模式：按住即捕获完整 PRESS→MOVE→RELEASE，用于滑动划线（弹窗走普通点按）。
    // Sweep mode captures the whole PRESS→MOVE→RELEASE for a sweep stroke; the dialog uses plain taps.
    if (s_view == READING && s_text && !s_open_error[0] && !s_clear_confirm && !s_landscape_notice_open &&
        s_sweep.active && !s_sweep_confirm) return true;
    if (s_view == READING && s_dictionary_selection.active && s_highlight_rehighlight_mode &&
        !s_dictionary_selection.dragging) {
        size_t gcount = 0;
        const book_layout_glyph_t *g = book_layout_glyphs(s_reader_session.position.page, &gcount);
        bool first = false;
        if (dictionary_handle(g, gcount, x, y, &first)) return true;
    }
    if (s_view == READING && s_text && !s_open_error[0] && !s_clear_confirm && !s_dictionary_selection.active &&
        s_reader_panel == READER_PANEL_TOOLS && s_chapter_scrubber_open &&
        reader_controls_chapter_scrubber_hit(reader_chapter_scrubber_rect(), x, y) == READER_SCRUBBER_HIT_TRACK)
        return true;
    return reader_slider_capture(ctx, x, y) ||
        (s_view == TOC && s_toc_jump_open &&
         book_toc_jump_hit((uint16_t)x, (uint16_t)y) == BOOK_TOC_JUMP_TRACK);
}

static void reader_slider_map(int slider, int x) {
    if (slider == 0) s_reader_preview_px = BOOK_PX_MIN + slider_index(reader_slider_rect(0), x, BOOK_PX_MAX - BOOK_PX_MIN + 1);
    else if (slider >= 1 && slider <= 4)
        s_reader_preview_margin[slider - 1] =
            reader_margin_value_for(slider - 1,
                slider_index(reader_slider_rect(slider), x, reader_margin_choices(slider - 1)));
    else if (slider == 5)
        s_reader_preview_line = reader_line_input_for(reader_slider_rect(5), x, s_reader_preview_line, true);
    else if (slider == 6) s_reader_preview_para = app_settings_book_paragraph_value((uint8_t)slider_index(reader_slider_rect(6), x, APP_BOOK_PARAGRAPH_COUNT));
    else if (slider == 7) s_reader_preview_tracking = slider_index(reader_slider_rect(7), x, APP_BOOK_TRACK_COUNT);
}

// 单击统一行：点“−/+”步进一档，点轨道按滑块位置选档；拖动只走轨道映射。
// Tap on a unified row: minus/plus steps one level, track selects by knob position; drag uses track mapping.
static int reader_slider_tap_value(int slider, int current, int x, int y) {
    const EpdRect rect = reader_slider_rect(slider);
    const int step = reader_slider_step_hit(rect, x, y);
    if (step) return reader_slider_adjust(slider, current, step);
    const EpdRect track = reader_slider_track_rect(rect);
    if (x < track.x || x >= track.x + track.width || y < track.y || y >= track.y + track.height) return current;
    if (slider >= 1 && slider <= 4) return reader_margin_input_for(slider - 1, rect, x, current);
    if (slider == 5) return reader_line_input_for(rect, x, current, false);
    if (slider == 6) return app_settings_book_paragraph_value((uint8_t)slider_index(rect, x, APP_BOOK_PARAGRAPH_COUNT));
    return slider_index(rect, x, slider == 0 ? BOOK_PX_MAX - BOOK_PX_MIN + 1 : APP_BOOK_TRACK_COUNT)
        + (slider == 0 ? BOOK_PX_MIN : 0);
}

static void reader_slider_begin(int slider, int x, int y) {
    s_reader_slider = slider;
    // 只更新当前滑块对应的预览值；字号与排版行在纵向上重叠，若同时映射会误改字号。
    // Update only the active slider: the font rail overlaps layout rows vertically, so mapping all
    // sliders at once would silently alter the font size when committing a layout row.
    s_reader_preview_px = s_px;
    memcpy(s_reader_preview_margin, s_margin, sizeof(s_reader_preview_margin));
    s_reader_preview_line = app_settings_book_line_spacing();
    s_reader_preview_para = app_settings_book_paragraph_spacing();
    s_reader_preview_tracking = app_settings_book_tracking();
    if (slider == 0) s_reader_preview_px = reader_slider_tap_value(0, s_px, x, y);
    else if (slider >= 1 && slider <= 4)
        s_reader_preview_margin[slider - 1] = reader_slider_tap_value(slider, s_margin[slider - 1], x, y);
    else if (slider == 5) s_reader_preview_line = reader_slider_tap_value(5, s_reader_preview_line, x, y);
    else if (slider == 6) s_reader_preview_para = reader_slider_tap_value(6, s_reader_preview_para, x, y);
    else if (slider == 7) s_reader_preview_tracking = reader_slider_tap_value(7, s_reader_preview_tracking, x, y);
}

static void reader_slider_move(int x) {
    int slider = s_reader_slider;
    if (slider < 0) return;
    reader_slider_map(slider, x);
}

static app_redraw_t reader_slider_commit(app_ctx_t* ctx) {
    if (s_reader_slider < 0) return APP_REDRAW_NONE;
    int slider = s_reader_slider;
    int px = s_reader_preview_px, line = s_reader_preview_line;
    int para = s_reader_preview_para;
    int tracking = s_reader_preview_tracking;
    s_reader_slider = -1;
    if (slider == 7) return apply_reader_typography(ctx, tracking);
    return apply_reader_layout(ctx, px, s_reader_preview_margin, line, (uint8_t)para);
}

enum { READER_SLIDER_SLOP_PX = 4, READER_SLIDER_PREVIEW_MS = 60 };

static bool reader_slider_visible(const app_ctx_t *ctx, int slider) {
    return !ctx->request_app && !ctx->request_menu && !ctx->request_return && s_view == READING && s_text &&
        !s_open_error[0] && !s_clear_confirm && !s_dictionary_selection.active &&
        display_orientation_get() == DISPLAY_ORIENTATION_PORTRAIT &&
        s_reader_panel == (slider == 0 ? READER_PANEL_FONT_SETTINGS : READER_PANEL_LAYOUT_SETTINGS);
}

static app_redraw_t reader_slider_feedback(app_ctx_t *ctx, int slider, bool preview) {
    if (!reader_slider_visible(ctx, slider)) return APP_REDRAW_NONE;
    const EpdRect area = reader_slider_refresh_rect(slider);
    // 提示卡盖住轨道时不覆盖它；正常整页绘制仍按原层叠顺序。/ Do not paint over a notice; full renders keep their existing layer order.
    if (s_reader_notice[0]) {
        const EpdRect notice = ui_reader_notice_area(s_reader_notice, app_settings_system_font_size());
        if (notice.x < area.x + area.width && area.x < notice.x + notice.width &&
            notice.y < area.y + area.height && area.y < notice.y + notice.height) return APP_REDRAW_NONE;
    }
    lock_draw();
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    ui_fill_rect_fast(area, UI_GRAY_WHITE, ctx->fb);
    draw_reader_slider(ctx->fb, slider, preview);
    app_font_end_reader_panel(saved_font);
    unlock_draw();
    s_area = area;
    s_reader_slider_feedback_pending = true;
    return APP_REDRAW_AREA;
}

static app_redraw_t reader_slider_tick(app_ctx_t *ctx) {
    const int slider = s_reader_slider;
    if (slider < 0 || !s_reader_slider_dragged || ctx->now_ms < s_reader_slider_next_preview_ms ||
        !ctx->touch || !ctx->touch->touched || ctx->touch->count != 1) return APP_REDRAW_NONE;
    const int value = reader_slider_value(slider, true);
    if (value == s_reader_slider_shown) return APP_REDRAW_NONE;
    const app_redraw_t redraw = reader_slider_feedback(ctx, slider, true);
    if (redraw == APP_REDRAW_AREA) {
        s_reader_slider_shown = value;
        s_reader_slider_next_preview_ms = ctx->now_ms + READER_SLIDER_PREVIEW_MS;
    }
    return redraw;
}

static app_redraw_t reader_slider_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev, bool *handled) {
    *handled = false;
    if (ev->type == UI_GESTURE_PRESS) {
        const int slider = reader_slider_at(ev->x0, ev->y0);
        if (slider < 0) return APP_REDRAW_NONE;
        reader_slider_begin(slider, ev->x0, ev->y0);
        s_reader_slider_origin_x = ev->x0;
        s_reader_slider_dragged = false;
        s_reader_slider_shown = reader_slider_value(slider, false);
        s_reader_slider_next_preview_ms = 0;
        *handled = true;
        return APP_REDRAW_NONE;
    }
    const int slider = s_reader_slider;
    if (slider < 0) return APP_REDRAW_NONE;
    *handled = true;
    if (!reader_slider_visible(ctx, slider)) {
        s_reader_slider = -1;
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_MOVE || ev->type == UI_GESTURE_RELEASE) {
        if (abs((int)ev->x - s_reader_slider_origin_x) >= READER_SLIDER_SLOP_PX) s_reader_slider_dragged = true;
        if (s_reader_slider_dragged) reader_slider_move(ev->x);
        if (ev->type == UI_GESTURE_MOVE) return APP_REDRAW_NONE;
        if (reader_slider_value(slider, true) != reader_slider_value(slider, false)) {
            const app_redraw_t redraw = reader_slider_commit(ctx);
            if (redraw != APP_REDRAW_NONE) return redraw;
        }
    } else if (ev->type != UI_GESTURE_CANCEL) {
        return APP_REDRAW_NONE;
    }
    s_reader_slider = -1;
    // 中断或重排失败只撤销已经上屏的预览。/ Undo only an already painted preview on cancellation or failed reflow.
    return s_reader_slider_shown == reader_slider_value(slider, false) ? APP_REDRAW_NONE
        : reader_slider_feedback(ctx, slider, false);
}

static EpdRect reader_chapter_scrubber_refresh_rect(void) {
    EpdRect r = reader_chapter_scrubber_rect();
    r.width += 2;
    r.height += 4;
    if (r.x < 0) { r.width += r.x; r.x = 0; }
    if (r.y < 0) { r.height += r.y; r.y = 0; }
    if (r.x + r.width > READER_WIDTH) r.width = READER_WIDTH - r.x;
    if (r.y + r.height > READER_HEIGHT) r.height = READER_HEIGHT - r.y;
    return r;
}

static app_redraw_t reader_chapter_scrubber_feedback(app_ctx_t *ctx, bool settle) {
    if (!ctx || !ctx->fb || s_view != READING || s_reader_panel != READER_PANEL_TOOLS || !s_chapter_scrubber_open)
        return APP_REDRAW_NONE;
    lock_draw();
    const app_panel_font_t saved_font = app_font_begin_reader_panel();
    draw_reader_chapter_scrubber(ctx->fb);
    app_font_end_reader_panel(saved_font);
    unlock_draw();
    s_area = reader_chapter_scrubber_refresh_rect();
    s_mode = settle ? MODE_GL16 : MODE_DU;
    s_chapter_scrubber_feedback_pending = true;
    s_chapter_scrubber_feedback_settle = settle;
    return APP_REDRAW_AREA;
}

static bool reader_chapter_scrubber_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const bool pending = s_chapter_scrubber_feedback_pending;
    const bool settle = s_chapter_scrubber_feedback_settle;
    s_chapter_scrubber_feedback_pending = false;
    s_chapter_scrubber_feedback_settle = false;
    if (!pending || redraw != APP_REDRAW_AREA) return false;
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl,
        settle ? DISPLAY_REFRESH_SETTLE : DISPLAY_REFRESH_CAPSULE, s_area, DISPLAY_REFRESH_DEFAULT));
    return true;
}

static app_redraw_t reader_chapter_scrubber_tick(app_ctx_t *ctx) {
    if (!s_chapter_scrubber_dragging || ctx->now_ms < s_chapter_scrubber_next_preview_ms ||
        !ctx->touch || !ctx->touch->touched || ctx->touch->count != 1)
        return APP_REDRAW_NONE;
    if (s_chapter_scrubber_preview == s_chapter_scrubber_shown) return APP_REDRAW_NONE;
    const app_redraw_t redraw = reader_chapter_scrubber_feedback(ctx, false);
    if (redraw == APP_REDRAW_AREA) {
        s_chapter_scrubber_shown = s_chapter_scrubber_preview;
        s_chapter_scrubber_preview_painted = true;
        s_chapter_scrubber_next_preview_ms = ctx->now_ms + READER_SLIDER_PREVIEW_MS;
    }
    return redraw;
}

enum { TOC_JUMP_REFRESH_CAPSULE = 0, TOC_JUMP_REFRESH_DIFF = 1, TOC_JUMP_REFRESH_SETTLE = 2 };

static app_redraw_t toc_jump_feedback(app_ctx_t *ctx, uint8_t mode) {
    if (!ctx || !ctx->fb || s_view != TOC || !s_toc_jump_open) return APP_REDRAW_NONE;
    lock_draw();
    book_toc_render_jump(ctx->fb, s_toc_jump_mode, book_navigation_count(), s_toc_jump_percent,
                         s_toc_jump_label, s_toc_jump_title);
    unlock_draw();
    // 只刷新弹窗内数值、滑杆与目标预览带；松手定稿走全像素 SETTLE，确保即便末帧像素与 DU 预览相同也能彻底清残影。
    // Refresh only the modal's dynamic value/slider/preview band; release uses full-coverage SETTLE so DU ghosts clear even when final pixels match the last preview frame.
    s_area = (EpdRect){64, 480, 556, 326};
    s_mode = mode == TOC_JUMP_REFRESH_CAPSULE ? MODE_DU : MODE_GL16;
    s_toc_jump_preview_pending = true;
    s_toc_jump_preview_mode = mode;
    return APP_REDRAW_AREA;
}

static bool toc_jump_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const bool pending = s_toc_jump_preview_pending;
    const uint8_t mode = s_toc_jump_preview_mode;
    s_toc_jump_preview_pending = false;
    if (!pending || redraw != APP_REDRAW_AREA || s_view != TOC || s_presented_view != TOC || ctx->request_app)
        return false;
    const display_refresh_intent_t intent =
        mode == TOC_JUMP_REFRESH_CAPSULE ? DISPLAY_REFRESH_CAPSULE :
        mode == TOC_JUMP_REFRESH_SETTLE ? DISPLAY_REFRESH_SETTLE : DISPLAY_REFRESH_MAIN_SCROLL;
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, intent, s_area, DISPLAY_REFRESH_DEFAULT));
    return true;
}

static app_redraw_t toc_jump_tick(app_ctx_t *ctx) {
    if (s_view != TOC || !s_toc_jump_open || !s_toc_jump_drag ||
        ctx->now_ms < s_toc_jump_next_preview_ms ||
        !ctx->touch || !ctx->touch->touched || ctx->touch->count != 1)
        return APP_REDRAW_NONE;
    if (s_toc_jump_percent == s_toc_jump_shown) return APP_REDRAW_NONE;
    toc_jump_update_preview();
    const app_redraw_t redraw = toc_jump_feedback(ctx, TOC_JUMP_REFRESH_CAPSULE);
    if (redraw == APP_REDRAW_AREA) {
        s_toc_jump_shown = s_toc_jump_percent;
        s_toc_jump_preview_painted = true;
        s_toc_jump_next_preview_ms = ctx->now_ms + READER_SLIDER_PREVIEW_MS;
    }
    return redraw;
}

static app_redraw_t reader_chapter_scrubber_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev, bool *handled) {
    *handled = false;
    const bool visible = s_view == READING && s_text && !s_open_error[0] && !s_clear_confirm &&
        !s_dictionary_selection.active && s_reader_panel == READER_PANEL_TOOLS && s_chapter_scrubber_open;
    if (ev->type == UI_GESTURE_PRESS) {
        if (!visible ||
            reader_controls_chapter_scrubber_hit(reader_chapter_scrubber_rect(), ev->x0, ev->y0) != READER_SCRUBBER_HIT_TRACK)
            return APP_REDRAW_NONE;
        const unsigned total = reader_chapter_scrubber_total();
        s_chapter_scrubber_dragging = true;
        s_chapter_scrubber_preview_painted = false;
        s_chapter_scrubber_shown = reader_chapter_scrubber_current_value();
        s_chapter_scrubber_preview = reader_controls_chapter_scrubber_value_at(
            reader_chapter_scrubber_rect(), ev->x0, s_chapter_scrubber_sliced, total);
        s_chapter_scrubber_next_preview_ms = 0;
        *handled = true;
        return APP_REDRAW_NONE;
    }
    if (!s_chapter_scrubber_dragging) return APP_REDRAW_NONE;
    *handled = true;
    if (!visible) {
        s_chapter_scrubber_dragging = false;
        s_chapter_scrubber_preview_painted = false;
        return APP_REDRAW_NONE;
    }
    const unsigned total = reader_chapter_scrubber_total();
    if (ev->type == UI_GESTURE_MOVE) {
        s_chapter_scrubber_preview = reader_controls_chapter_scrubber_value_at(
            reader_chapter_scrubber_rect(), ev->x, s_chapter_scrubber_sliced, total);
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_RELEASE) {
        const unsigned target = reader_controls_chapter_scrubber_value_at(
            reader_chapter_scrubber_rect(), ev->x, s_chapter_scrubber_sliced, total);
        const unsigned current = reader_chapter_scrubber_current_value();
        const bool painted_preview = s_chapter_scrubber_preview_painted || s_chapter_scrubber_shown != current;
        s_chapter_scrubber_dragging = false;
        s_chapter_scrubber_preview_painted = false;
        s_chapter_scrubber_preview = target;
        if (target != current) {
            const app_redraw_t redraw = reader_chapter_scrubber_commit_value(ctx, target);
            if (redraw != APP_REDRAW_NONE) return redraw;
        }
        s_chapter_scrubber_shown = current;
        return painted_preview ? reader_chapter_scrubber_feedback(ctx, true) : APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_CANCEL) {
        const unsigned current = reader_chapter_scrubber_current_value();
        const bool painted_preview = s_chapter_scrubber_preview_painted || s_chapter_scrubber_shown != current;
        s_chapter_scrubber_dragging = false;
        s_chapter_scrubber_preview_painted = false;
        s_chapter_scrubber_preview = current;
        s_chapter_scrubber_shown = current;
        return painted_preview ? reader_chapter_scrubber_feedback(ctx, true) : APP_REDRAW_NONE;
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t reader_notice_tick(app_ctx_t *ctx) {
    if (!s_reader_notice[0] || ctx->now_ms < s_reader_notice_until) return APP_REDRAW_NONE;
    s_reader_notice[0] = 0;
    return s_view == READING ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}

static app_redraw_t reader_toggle_touch(app_ctx_t *ctx) {
    bool on = !app_settings_reader_touch_disabled();
    if (on && !app_settings_reader_touch_toggle_bound()) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "先设置恢复按键\n进入阅读设置的「按键控制」\n为按键绑定「触摸开关」");
    } else if (!app_settings_set_reader_touch_disabled(on)) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "设置未保存\n请稍后重试\n当前触摸状态保持不变");
    } else {
        reader_indent_hold_cancel();
        dictionary_cancel();
        s_reader_panel = READER_PANEL_NONE;
        s_landscape_notice_open = s_landscape_notice_mute = false;
        s_reader_slider = -1;
        reader_chapter_scrubber_reset();
        s_pressed_control = -1;
        copy_text(s_reader_notice, sizeof(s_reader_notice), on ? "触摸已关闭\n底部三键与实体键仍可用\n按触摸开关快捷键恢复" : "触摸已开启\n可以触摸翻页和操作");
    }
    s_reader_notice_until = ctx->now_ms + 2000;
    ctx->user_activity = true;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t select_settings_group(int tab) {
    if (tab < 0 || tab >= UI_READER_SETTINGS_GROUP_COUNT || tab == (int)s_reader_settings_group) return APP_REDRAW_NONE;
    s_reader_settings_group = (ui_reader_settings_group_t)tab;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t book_display_action(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    const unsigned scale = app_settings_system_font_size();
    const int top = ui_book_display_top(scale);
    if (y < top) s_reader_panel = READER_PANEL_NONE;
    else if (ui_rect_hit(reader_sheet_back_rect(top), x, y)) s_reader_panel = READER_PANEL_FONT_SETTINGS;
    else if (ui_rect_hit(ui_book_display_rect(scale, UI_BOOK_STYLES), x, y)) return apply_reader_option(ctx, 3);
    else if (ui_rect_hit(ui_book_display_rect(scale, UI_BOOK_HIDE_IMAGES), x, y)) {
        if (reader_night_active()) return APP_REDRAW_NONE;
        return apply_reader_option(ctx, 1);
    } else if (ui_rect_hit(ui_book_display_rect(scale, UI_BOOK_FONTS), x, y)) {
        // 字体重排留给浅栈的 on_tick。/ Defer font reflow to the shallow on_tick stack.
        app_settings_set_book_fonts(!app_settings_book_fonts());
        s_fonts_reload_pending = true;
    } else if (ui_rect_hit(ui_book_display_rect(scale, UI_BOOK_TEXT_INK), x, y)) {
        lock_draw();
        invalidate_prep();
        const bool next = !app_settings_book_text_ink();
        const bool ok = app_settings_set_book_text_ink(next);
        if (ok) book_layout_set_text_ink(next);
        unlock_draw();
        if (!ok) {
            copy_text(s_reader_notice, sizeof(s_reader_notice), "保存失败，请重试");
            s_reader_notice_until = esp_timer_get_time() / 1000 + 1800;
        }
        return APP_REDRAW_PAGE;
    } else if (ui_rect_hit(ui_book_display_rect(scale, UI_BOOK_ANNOTATION_UNDERLINE), x, y)) {
        const app_annotation_style_t next = app_settings_annotation_style() == APP_ANNOTATION_STYLE_UNDERLINE
            ? APP_ANNOTATION_STYLE_HIGHLIGHT : APP_ANNOTATION_STYLE_UNDERLINE;
        if (!app_settings_set_annotation_style(next)) {
            copy_text(s_reader_notice, sizeof(s_reader_notice), "保存失败，请重试");
            s_reader_notice_until = esp_timer_get_time() / 1000 + 1800;
        } else {
            copy_text(s_reader_notice, sizeof(s_reader_notice),
                      next == APP_ANNOTATION_STYLE_UNDERLINE ? "已切换为划线" : "已切换为高亮");
            s_reader_notice_until = esp_timer_get_time() / 1000 + 1800;
            invalidate_prep();
        }
        return APP_REDRAW_PAGE;
    } else return APP_REDRAW_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reading_settings_action(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    for (int tab = 0; tab < UI_READER_SETTINGS_GROUP_COUNT; ++tab) {
        if (!ui_rect_hit(ui_reader_settings_tab_rect(app_settings_system_font_size(), tab), x, y)) continue;
        return select_settings_group(tab);
    }
    if (y < reading_settings_top()) {
        s_reader_panel = READER_PANEL_NONE;
    } else if (ui_rect_hit(reader_sheet_back_rect(reading_settings_top()), x, y)) {
        s_reader_panel = READER_PANEL_TOOLS;
    } else if (ui_rect_hit(reading_setting_rect(0), x, y)) {
        static const uint8_t options[] = {5, 10, 15, 30, 0};
        unsigned next = 0;
        for (unsigned i = 0; i < 5; ++i)
            if (app_settings_reader_full_pages() == options[i]) { next = (i + 1) % 5; break; }
        app_settings_set_reader_full_pages(options[next]);
        s_turns = 0;
    } else if (ui_rect_hit(reading_setting_rect(1), x, y)) {
        if (reader_night_active()) return APP_REDRAW_NONE;
        app_settings_set_reader_turn_effect(!app_settings_reader_turn_effect());
    } else if (ui_rect_hit(reading_setting_rect(2), x, y)) {
        s_reader_panel = READER_PANEL_TURN_SETTINGS;
    } else if (ui_rect_hit(reading_setting_rect(3), x, y)) {
        s_reader_panel = READER_PANEL_KEY_SETTINGS;
        reader_controls_key_begin();
    } else if (ui_rect_hit(reading_setting_rect(5), x, y)) {
        s_reader_panel = READER_PANEL_CHROME_SETTINGS;
        reader_style_chrome_begin();
    } else if (ui_rect_hit(reading_setting_rect(7), x, y)) {
        return reader_toggle_touch(ctx);
    } else if (ui_rect_hit(reading_setting_rect(8), x, y)) {
        s_reader_panel = READER_PANEL_AUTO_TURN_SETTINGS;
    } else if (ui_rect_hit(reading_setting_rect(9), x, y)) {
        app_settings_set_reader_shake_turn(!app_settings_reader_shake_turn());
    } else if (ui_rect_hit(reading_setting_rect(4), x, y)) {
        return apply_reader_option(ctx, 0);
    } else if (ui_rect_hit(reading_setting_rect(6), x, y)) {
        return apply_reader_option(ctx, 2);
    } else return APP_REDRAW_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_tap_grid_action(app_ctx_t *ctx,uint16_t x,uint16_t y) {
    (void)ctx;
    const reader_tap_control_t event=reader_controls_grid_tap(body_rect(),reader_area(),READER_WIDTH,x,y);
    if (event==READER_TAP_CONTROL_MISS) return APP_REDRAW_NONE;
    if (event==READER_TAP_CONTROL_PARENT) s_reader_panel=READER_PANEL_TURN_SETTINGS;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_turn_settings_action(app_ctx_t *ctx,uint16_t x,uint16_t y) {
    switch (reader_controls_turn_tap(reader_sheet_back_rect(UI_READER_TURN_SHEET_TOP),x,y)) {
    case READER_TAP_CONTROL_MISS: return APP_REDRAW_NONE;
    case READER_TAP_CONTROL_CLOSE: s_reader_panel=READER_PANEL_NONE; break;
    case READER_TAP_CONTROL_PARENT: s_reader_panel=READER_PANEL_REFRESH_SETTINGS; break;
    case READER_TAP_CONTROL_EDIT: s_reader_panel=READER_PANEL_TAP_GRID; break;
    case READER_TAP_CONTROL_SAVE_ERROR:
        copy_text(s_reader_notice,sizeof(s_reader_notice),"设置未保存，请重试");
        s_reader_notice_until=ctx->now_ms+2000;
        break;
    case READER_TAP_CONTROL_REDRAW: break;
    }
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_auto_turn_settings_action(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    if (y < UI_READER_AUTO_TURN_SHEET_TOP) {
        s_reader_panel = READER_PANEL_NONE;
    } else if (ui_rect_hit(reader_sheet_back_rect(UI_READER_AUTO_TURN_SHEET_TOP), x, y)) {
        s_reader_panel = READER_PANEL_REFRESH_SETTINGS;
    } else if (ui_rect_hit(ui_reader_auto_turn_toggle_rect(), x, y)) {
        s_auto_turn.active = !s_auto_turn.active;
        reader_auto_turn_reset();
    } else {
        bool matched = false;
        for (unsigned i = 0; i < UI_READER_AUTO_TURN_OPTION_COUNT; ++i) {
            if (!ui_rect_hit(ui_reader_auto_turn_option_rect(i), x, y)) continue;
            matched = true;
            if (!app_settings_set_reader_auto_turn_sec(ui_reader_auto_turn_option_sec(i))) {
                copy_text(s_reader_notice, sizeof(s_reader_notice), "设置未保存，请重试");
                s_reader_notice_until = ctx->now_ms + 2000;
            } else {
                reader_auto_turn_reset();
            }
            break;
        }
        if (!matched) return APP_REDRAW_NONE;
    }
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_open_toc_tab(app_ctx_t *ctx, book_toc_tab_t tab) {
    save_progress();
    set_reader_view(TOC);
    s_message[0] = 0;
    s_toc_jump_open = s_toc_jump_drag = false;
    s_toc_partial_pending = false;
    s_reader_panel = READER_PANEL_NONE;
    s_toc_tab = tab;
    s_toc_current = current_toc_position();
    size_t count = book_navigation_count();
    ctx->leaf = book_toc_prepare(count, s_toc_current);
    if (tab == BOOK_TOC_TAB_CHAPTERS) book_toc_warm_page(ctx->leaf, count);
    else if (tab == BOOK_TOC_TAB_BOOKMARKS) reader_bookmarks_open(&s_reader_session);
    else reader_annotations_list_open(&s_reader_session);
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_open_toc(app_ctx_t *ctx) {
    return reader_open_toc_tab(ctx, BOOK_TOC_TAB_CHAPTERS);
}

static app_redraw_t toc_switch_tab(app_ctx_t *ctx, int next) {
    if (toc_tabs_locked()) return APP_REDRAW_NONE;
    next = ((next % BOOK_TOC_TAB_COUNT) + BOOK_TOC_TAB_COUNT) % BOOK_TOC_TAB_COUNT;
    if ((book_toc_tab_t)next == s_toc_tab) return APP_REDRAW_NONE;
    s_toc_tab = (book_toc_tab_t)next;
    if (s_toc_tab == BOOK_TOC_TAB_CHAPTERS) book_toc_warm_page(ctx->leaf, book_navigation_count());
    else if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS) reader_bookmarks_open(&s_reader_session);
    else reader_annotations_list_open(&s_reader_session);
    return toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76});
}

static bool toc_page_step(app_ctx_t *ctx, int delta) {
    if (s_toc_jump_open || !delta) return false;
    if (s_toc_tab == BOOK_TOC_TAB_CHAPTERS) {
        int next = ctx->leaf + delta;
        if (next < 0) next = 0;
        if (next >= leaves()) next = leaves() - 1;
        if (next == ctx->leaf) return false;
        ctx->leaf = next;
        book_toc_warm_page(ctx->leaf, book_navigation_count());
        return true;
    }
    if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS) return reader_bookmarks_page_step(&s_reader_session, delta);
    return reader_annotations_page_step(&s_reader_session, delta);
}

static bool toc_unwind_local(void) {
    if (s_toc_jump_open) {
        s_toc_jump_open = s_toc_jump_drag = false;
        return true;
    }
    if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS) return reader_bookmarks_back(&s_reader_session);
    if (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS) return reader_annotations_list_back();
    return false;
}

#ifdef ESP_PLATFORM
static app_redraw_t apply_heading_style(app_ctx_t *ctx,uint8_t style,uint8_t size) {
    const uint8_t before=app_settings_book_title_style(),previous_size=app_settings_book_title_size();
    if (before==style && previous_size==size) return APP_REDRAW_NONE;
    if (!s_text) { app_settings_set_book_title_style(style); app_settings_set_book_title_size(size); return APP_REDRAW_PAGE; }
    const size_t saved=reader_page_offset(s_reader_session.position.page);
    re_xpointer_t pos;
    bool have_pos=reader_record_link_origin(&pos);
    reader_reflow_begin();
    app_settings_set_book_title_style(style);
    app_settings_set_book_title_size(size);
    size_t page;
    bool ok=reader_reflow_build(saved,&page);
    if (!ok) {
        app_settings_set_book_title_style(before);
        app_settings_set_book_title_size(previous_size);
        if (!reader_reflow_build(saved,&page)) {
            unlock_draw();
            free_book(); s_view=SHELF; ctx->leaf=0;
            return APP_REDRAW_PAGE;
        }
        copy_text(s_reader_notice,sizeof(s_reader_notice),"排版失败，请重试");
        s_reader_notice_until=ctx->now_ms+1800;
    }
    size_t offset=saved,mapped;
    if (have_pos && book_layout_native_resolve(&pos,(uint16_t)s_reader_session.position.chapter,&mapped) &&
        reader_controller_prepare_offset(mapped,&page)) offset=mapped;
    s_jump_page=s_reader_session.position.page=page;
    s_jump_offset=offset;
    unlock_draw();
    release_page_images(); prepare_inline_image();
    reader_excerpt_reposition();
    if (ok) save_progress();
    return APP_REDRAW_PAGE;
}
#endif

// 成功切换书位后重置摘句节奏，再保存进度。/ Reset excerpt cadence after a successful landing, then save progress.
static void reader_bookmark_land(app_ctx_t *ctx,const reader_bookmarks_target_t *target) {
    const bool from_toc = (s_view == TOC);
    if (from_toc) {
        set_reader_view(READING);
        if (s_view != READING) return;
    }
#ifdef ESP_PLATFORM
    bool landed=reader_land_saved_mark(ctx,target->mark.chapter,target->mark.byte_off,target->structural?&target->position:NULL);
    if (landed) bookmark_snapshot_load();
#else
    bool landed=target->mark.chapter<book_chapter_count() && load_chapter(ctx,target->mark.chapter,target->mark.byte_off,false);
#endif
    if (landed) {
        reader_excerpt_reposition();
        s_reader_panel=READER_PANEL_NONE;
        save_progress();
    } else {
        if (from_toc) set_reader_view(s_text ? TOC : SHELF);
        reader_bookmarks_landing_failed(&s_reader_session);
    }
}

static bool reader_highlight_land(app_ctx_t *ctx, const reader_annotations_target_t *target) {
    const bool from_toc = (s_view == TOC);
    if (from_toc) {
        set_reader_view(READING);
        if (s_view != READING) return false;
    }
#ifdef ESP_PLATFORM
    const bool landed = reader_land_saved_mark(ctx, target->chapter, target->byte,
                                               target->has_position ? &target->position : NULL);
    if (landed) reader_annotations_upgrade(&s_reader_session);
#else
    const bool landed = target->chapter < book_chapter_count() &&
                        load_chapter(ctx, target->chapter, target->byte, false);
#endif
    if (landed) {
        reader_excerpt_reposition();
        s_reader_panel = READER_PANEL_NONE;
        save_progress();
        return true;
    }
    if (from_toc) set_reader_view(s_text ? TOC : SHELF);
    return false;
}

static app_redraw_t reader_panel_action(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    // 原生脚注可翻页、跳转或点其他位置关闭。/ Native notes page, jump, or dismiss on taps outside their controls.
    if (s_reader_panel == READER_PANEL_NOTE) {
#ifdef ESP_PLATFORM
        if (reader_footnote_ui_active(&s_rich_note,book_layout_generation())) {
            reader_footnote_action_t action=reader_footnote_ui_hit(&s_rich_note,x,y);
            if (action==READER_NOTE_PREVIOUS || action==READER_NOTE_NEXT)
                return reader_footnote_ui_step(&s_rich_note,action==READER_NOTE_NEXT?1:-1,&s_rich_note_io)?APP_REDRAW_PAGE:APP_REDRAW_NONE;
            if (action==READER_NOTE_JUMP) {
                re_xpointer_t target=s_rich_note.landing;
                reader_close_rich_note();
                (void)reader_structural_land(ctx,READER_JUMP_FOLLOW,&target);
                return APP_REDRAW_PAGE;
            }
        }
        reader_close_rich_note();
#endif
        s_reader_panel = READER_PANEL_NONE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_TOOLS) {
        if (s_chapter_scrubber_open) {
            const reader_controls_scrubber_hit_t hit =
                reader_controls_chapter_scrubber_hit(reader_chapter_scrubber_rect(), x, y);
            if (hit == READER_SCRUBBER_HIT_BACK) return reader_chapter_scrubber_close_to_bar();
            if (hit == READER_SCRUBBER_HIT_UNDO) return reader_chapter_scrubber_undo(ctx);
            if (hit == READER_SCRUBBER_HIT_MINUS) return reader_chapter_scrubber_step(ctx, -1);
            if (hit == READER_SCRUBBER_HIT_PLUS) return reader_chapter_scrubber_step(ctx, 1);
            if (hit != READER_SCRUBBER_HIT_NONE) return APP_REDRAW_NONE;
        } else {
            for (int i = 0; i < 2; ++i) if (ui_rect_hit(reader_chapter_jump_rect(i), x, y))
                return reader_jump_chapter(ctx, i ? 1 : -1);
            if (ui_rect_hit(reader_chapter_bar_rect(), x, y))
                return reader_chapter_scrubber_available() ? reader_chapter_scrubber_open_now() : APP_REDRAW_NONE;
        }
        for (int i = 0; i < BOOK_TOOL_COUNT; ++i) if (ui_rect_hit(tool_rect(i), x, y)) {
            invalidate_prep();
            if (i != 1) reader_chapter_scrubber_reset();
            if (i == 0) {
                return reader_open_toc(ctx);
            } else if (i == 1) {
                (void)bookmark_toggle_current();
            } else if (i == 2) {
                s_line_spacing = app_settings_book_line_spacing();
                s_reader_slider = -1;
                reader_presets_refresh_from_card();
                s_reader_panel = READER_PANEL_FONT_SETTINGS;
            } else if (i == 3) {
                s_reader_settings_group = UI_READER_SETTINGS_INPUT;
                s_reader_panel = READER_PANEL_REFRESH_SETTINGS;
            } else s_reader_panel = READER_PANEL_MORE;
            return APP_REDRAW_PAGE;
        }
        // 工具之间和左右留白不关闭面板；只有正文点按收起。/ Tool gutters stay inert; body taps dismiss.
        if (y >= READER_BAR_TOP) return APP_REDRAW_NONE;
        reader_chapter_scrubber_reset();
        s_reader_panel = READER_PANEL_NONE;
        s_reader_tools_toggle = true;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_MORE) {
        if (y < reader_more_top()) s_reader_panel = READER_PANEL_NONE;
        else if (ui_rect_hit(reader_sheet_back_rect(reader_more_top()), x, y)) s_reader_panel = READER_PANEL_TOOLS;
        else if (ui_rect_hit(reader_more_rect(0), x, y)) s_reader_panel = READER_PANEL_STATS;
        else if (ui_rect_hit(reader_more_rect(1), x, y)) {
            if (reader_night_active()) return APP_REDRAW_NONE;
            ui_reader_bg_sheet_open();
            s_reader_panel = READER_PANEL_BACKGROUND;
        }
#if MOGO_READER_NIGHT_27
        else if (ui_rect_hit(reader_more_rect(2), x, y)) return reader_night_toggle(ctx);
#endif
        else return APP_REDRAW_NONE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_STATS) {
        const int top = READER_STATS_SHEET_TOP;
        EpdRect details = {36, top + 319, 294, 78}, recent = {354, top + 319, 294, 78};
        if (ui_rect_hit(details, x, y)) {
            invalidate_prep();
            return reader_open_toc_tab(ctx, BOOK_TOC_TAB_BOOKMARKS);
        }
        else if (ui_rect_hit(recent, x, y)) {
            flush_ticket_stats();
            s_recent_days_valid = book_ticket_recent_days(s_recent_days);
            s_reader_panel = READER_PANEL_STATS_RECENT;
        } else s_reader_panel = y < top ? READER_PANEL_NONE : READER_PANEL_MORE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_STATS_RECENT) {
        int top = READER_STATS_RECENT_TOP;
        if (y < top) s_reader_panel = READER_PANEL_NONE;
        else if (y < top + 112) s_reader_panel = READER_PANEL_STATS;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_BOOK_DISPLAY) return book_display_action(ctx, x, y);
    if (s_reader_panel == READER_PANEL_REFRESH_SETTINGS)
        return reading_settings_action(ctx, x, y);
    if (s_reader_panel == READER_PANEL_KEY_SETTINGS || s_reader_panel == READER_PANEL_KEY_PICKER) {
        bool picker=s_reader_panel==READER_PANEL_KEY_PICKER;
        int top=reader_controls_key_sheet_top(picker);
        if (y<top) s_reader_panel=READER_PANEL_NONE;
        else if (ui_rect_hit(reader_sheet_back_rect(top),x,y))
            s_reader_panel=picker?READER_PANEL_KEY_SETTINGS:READER_PANEL_REFRESH_SETTINGS;
        else {
            switch (reader_controls_key_sheet_tap(picker,x,y)) {
            case READER_KEY_SHEET_MISS: return APP_REDRAW_NONE;
            case READER_KEY_SHEET_EDIT: s_reader_panel=READER_PANEL_KEY_PICKER; break;
            case READER_KEY_SHEET_SAVED: s_reader_panel=READER_PANEL_KEY_SETTINGS; break;
            case READER_KEY_SHEET_REVERSE_ERROR:
                copy_text(s_reader_notice,sizeof(s_reader_notice),"设置未保存，请重试");
                s_reader_notice_until=ctx->now_ms+2000;
                break;
            case READER_KEY_SHEET_REDRAW: break;
            }
            return APP_REDRAW_PAGE;
        }
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_CHROME_SETTINGS) {
        if (ui_rect_hit(reader_sheet_back_rect(0),x,y)) {
            s_reader_panel=READER_PANEL_REFRESH_SETTINGS;
        } else {
            reader_controls_chrome_action_t intent;
            switch (reader_style_chrome_tap(x,y,&s_reader_chrome,&intent)) {
            case READER_STYLE_TRIAL: return apply_reader_chrome(&intent);
            case READER_STYLE_SAVED: break;
            case READER_STYLE_REDRAW: return APP_REDRAW_PAGE;
            case READER_STYLE_MISS: return APP_REDRAW_NONE;
            }
        }
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_TURN_SETTINGS) return reader_turn_settings_action(ctx, x, y);
    if (s_reader_panel == READER_PANEL_AUTO_TURN_SETTINGS) return reader_auto_turn_settings_action(ctx, x, y);
    if (s_reader_panel == READER_PANEL_TAP_GRID) return reader_tap_grid_action(ctx, x, y);
    if (s_reader_panel == READER_PANEL_WEIGHT_SETTINGS) {
        if (y < 580 || ui_rect_hit(reader_sheet_back_rect(580), x, y)) {
            s_reader_panel = y < 580 ? READER_PANEL_NONE : READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        int step=reader_weight_step(x,y),weight=app_settings_book_weight_fine();
        if(step) {
            int next=weight+step;if(next < -APP_BOOK_WEIGHT_FINE_MAX || next > APP_BOOK_WEIGHT_FINE_MAX)return APP_REDRAW_NONE;
            lock_draw();
            invalidate_prep();
            bool ok = app_settings_set_book_weight_fine(next);
            if (ok) ttf_set_stroke_adjust_fine(next);
            unlock_draw();
            if (!ok) {
                copy_text(s_reader_notice, sizeof(s_reader_notice), "保存失败，请重试");
                s_reader_notice_until = esp_timer_get_time() / 1000 + 1800;
            }
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_reader_panel == READER_PANEL_FONT_SETTINGS) {
        const int top = reader_font_top();
        EpdRect size = reader_slider_rect(0);
        EpdRect font = s_font_card;
        EpdRect layout = s_layout_card;
        EpdRect rule = s_rule_card;
        if (ui_rect_hit(reader_sheet_back_rect(top), x, y)) {
            s_reader_panel = READER_PANEL_TOOLS;
            invalidate_prep(); return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(ui_reader_presets_entry_rect(top), x, y)) {
            s_reader_slider = -1;
            reader_presets_reset_state(false);
            reader_presets_refresh_from_card();
            s_reader_panel = READER_PANEL_TYPOGRAPHY_PRESETS;
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(size, x, y)) {
            int px = reader_slider_tap_value(0, s_px, x, y);
            return apply_reader_layout(ctx, px, s_margin, app_settings_book_line_spacing(),
                                       app_settings_book_paragraph_spacing());
        }
        if (ui_rect_hit(font, x, y)) {
            reader_font_picker_begin();
            s_reader_panel = READER_PANEL_FONT_PICKER;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_weight_card, x, y)) {
            s_reader_panel = READER_PANEL_WEIGHT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_title_style_card, x, y)) {
            s_reader_slider = -1;
            reader_style_heading_begin();
            s_reader_panel = READER_PANEL_TITLE_STYLE;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_antialias_card, x, y)) {
            if (reader_night_active()) return APP_REDRAW_NONE;
            lock_draw();
            invalidate_prep();
            const app_book_antialias_t current = app_settings_book_antialias();
            const app_book_antialias_t next = current == APP_BOOK_AA_STANDARD ? APP_BOOK_AA_WEAK :
                current == APP_BOOK_AA_WEAK ? APP_BOOK_AA_OFF : APP_BOOK_AA_STANDARD;
            const bool ok = app_settings_set_book_antialias(next);
            if (ok) {
                ttf_set_antialias(next != APP_BOOK_AA_OFF);
                book_layout_set_weak_antialias(next == APP_BOOK_AA_WEAK);
            }
            unlock_draw();
            if (!ok) {
                copy_text(s_reader_notice, sizeof(s_reader_notice), "保存失败，请重试");
                s_reader_notice_until = esp_timer_get_time() / 1000 + 1800;
            }
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(layout, x, y)) {
            s_reader_slider = -1;
            s_reader_panel = READER_PANEL_LAYOUT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(rule, x, y)) {
            s_reader_panel = READER_PANEL_RULE_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_book_display_card, x, y)) {
            s_reader_panel = READER_PANEL_BOOK_DISPLAY;
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        if (y >= top) return APP_REDRAW_NONE;
        s_reader_panel = READER_PANEL_NONE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_LAYOUT_SETTINGS) {
        const int top = READER_LAYOUT_SHEET_TOP;
        if (ui_rect_hit(reader_sheet_back_rect(top), x, y)) {
            s_reader_slider = -1;
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        for (int i = 0; i < MARGIN_COUNT; ++i) {
            EpdRect margin = reader_slider_rect(1 + i);
            if (!ui_rect_hit(margin, x, y)) continue;
            int next[MARGIN_COUNT];
            memcpy(next, s_margin, sizeof(next));
            next[i] = reader_slider_tap_value(1 + i, s_margin[i], x, y);
            return apply_reader_layout(ctx, s_px, next, app_settings_book_line_spacing(),
                                       app_settings_book_paragraph_spacing());
        }
        EpdRect line = reader_slider_rect(5);
        EpdRect paragraph = reader_slider_rect(6);
        EpdRect tracking = reader_slider_rect(7);
        if (ui_rect_hit(line, x, y)) {
            uint8_t value = (uint8_t)reader_slider_tap_value(5, app_settings_book_line_spacing(), x, y);
            return apply_reader_layout(ctx, s_px, s_margin, value,
                                       app_settings_book_paragraph_spacing());
        }
        if (ui_rect_hit(paragraph, x, y))
            return apply_reader_layout(ctx, s_px, s_margin, app_settings_book_line_spacing(),
                                       (uint8_t)reader_slider_tap_value(6, app_settings_book_paragraph_spacing(), x, y));
        if (ui_rect_hit(tracking, x, y))
            return apply_reader_typography(ctx, reader_slider_tap_value(7, app_settings_book_tracking(), x, y));
        for (int i = 0; i < 4; ++i) {
            if (ui_rect_hit(indent_choice_rect(i), x, y))
                return apply_reader_indent(ctx, i, app_settings_book_indent_adjust());
        }
        for (int i = 0; i < 3; ++i) {
            if (indent_adjust_hit(x,y)!=i) continue;
            int adjustment = i == 1 ? 0 : app_settings_book_indent_adjust() + (i == 0 ? -1 : 1);
            if (adjustment < -100) adjustment = -100;
            if (adjustment > 100) adjustment = 100;
            return apply_reader_indent(ctx, app_settings_book_indent(), adjustment);
        }
        if (y < top) {
            s_reader_panel = READER_PANEL_NONE;
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_reader_panel == READER_PANEL_TITLE_STYLE) {
        if (y < TITLE_STYLE_SHEET_TOP || ui_rect_hit(reader_sheet_back_rect(TITLE_STYLE_SHEET_TOP), x, y)) {
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        uint8_t value;
        const reader_style_heading_action_t intent=reader_style_heading_tap(x,y,&value);
        if (intent==READER_STYLE_HEADING_MISS) return APP_REDRAW_NONE;
#ifdef ESP_PLATFORM
        const bool size=intent==READER_STYLE_HEADING_SIZE;
        return apply_heading_style(ctx,size?app_settings_book_title_style():value,
                                   size?value:app_settings_book_title_size());
#else
        if (intent==READER_STYLE_HEADING_SIZE) app_settings_set_book_title_size(value);
        else app_settings_set_book_title_style(value);
        return APP_REDRAW_PAGE;
#endif
    }
    if (s_reader_panel == READER_PANEL_RULE_SETTINGS) {
        int style = app_settings_book_reading_line();
        int top = reader_rule_top(style);
        if (y < top || ui_rect_hit(reader_sheet_back_rect(top), x, y)) {
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        for (int i = 0; i < 4; ++i) {
            if (!ui_rect_hit(rule_style_rect(style, i), x, y)) continue;
            if (i == style) return APP_REDRAW_NONE;
            invalidate_prep();
            app_settings_set_book_reading_line((uint8_t)i);
            book_layout_set_reading_line((unsigned)i);
            return APP_REDRAW_PAGE;
        }
        if (!style) return APP_REDRAW_NONE;
        book_guide_field_t field;
        int level = reader_rule_level_hit(style, reader_night_active(), x, y, &field);
        if (level >= 0) {
            if (app_settings_guide_levels().level[field] == level) return APP_REDRAW_NONE;
            if (!app_settings_set_guide_level(field, level)) {
                copy_text(s_reader_notice, sizeof(s_reader_notice), "设置未保存，请重试");
                s_reader_notice_until = ctx->now_ms + 2000;
                return APP_REDRAW_PAGE;
            }
            invalidate_prep();
            book_layout_set_guide_levels(app_settings_guide_levels());
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_rule_follow, x, y)) {
            bool follow = !app_settings_book_reading_line_follow_text();
            invalidate_prep();
            app_settings_set_book_reading_line_follow_text(follow);
            book_layout_set_reading_line_follow_text(follow);
            return APP_REDRAW_PAGE;
        }
        int offset = app_settings_book_reading_line_offset();
        if (ui_rect_hit(s_rule_offset_up, x, y)) offset -= 2;
        else if (ui_rect_hit(s_rule_offset_reset, x, y)) offset = 0;
        else if (ui_rect_hit(s_rule_offset_down, x, y)) offset += 2;
        else return APP_REDRAW_NONE;
        if (offset < -8 || offset > 8 || offset == app_settings_book_reading_line_offset()) return APP_REDRAW_NONE;
        invalidate_prep();
        app_settings_set_book_reading_line_offset((int8_t)offset);
        book_layout_set_reading_line_offset(offset);
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_FONT_PICKER) {
        const int top = reader_font_picker_top();
        if (y < top || ui_rect_hit(reader_sheet_back_rect(top), x, y)) {
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        const ttf_font_item_t *item = reader_font_picker_hit(x, y);
        return item ? select_reading_font_item(ctx, item) : APP_REDRAW_NONE;
    }
    if (s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) {
        return reader_presets_dispatch(ctx, (reader_presets_input_t){.event=reader_presets_tap(x, y)});
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t manage_action(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    if (ui_rect_hit(manage_back_rect(), x, y)) {
        if (s_clear_confirm) s_clear_confirm = false;
        else s_view = SHELF;
        return APP_REDRAW_PAGE;
    }
    if (!s_clear_confirm && !s_file_removed && ui_rect_hit((EpdRect){UI_MARGIN, manage_panel().y + manage_panel().height - 258, ui_content_width(), 58}, x, y)) {
        if(s_managed.category_id==BOOK_FOLDER_EXTERNAL){copy_text(s_manage_message,sizeof(s_manage_message),"仅可整理 TF books 内的书籍");return APP_REDRAW_PAGE;}
        category_begin(ctx,true,false); return APP_REDRAW_PAGE;
    }
    if (!s_clear_confirm && !s_file_removed && ui_rect_hit((EpdRect){UI_MARGIN, manage_panel().y + manage_panel().height - 190, ui_content_width(), 68}, x, y)) {
        extern void app_files_request_folder(int folder);
        app_files_request_folder(0);
        ui_nav_request(ctx, 2);
        return APP_REDRAW_NONE;
    }
    int count = s_clear_confirm || s_file_removed ? 2 : 4;
    for (int i = 0; i < count; ++i) if (ui_rect_hit(manage_rect(i, count), x, y)) {
        if (s_clear_confirm) { if (!i) s_clear_confirm = false; else manage_apply(ctx); }
        else if (!i) s_view = SHELF;
        else if (s_file_removed) manage_apply(ctx);
        else if (i == 1) {
            // 收藏开关与封面角标、收藏置顶共用一份 NVS 数据，保存后即时重排。
            // The favorite toggle shares the NVS data behind cover badges and favorite-first
            // sorting, resorting the shelf as soon as the save succeeds.
            if (!favorite_save(s_managed.path, !s_managed.favorite)) {
                copy_text(s_manage_message, sizeof(s_manage_message), "收藏保存失败");
            } else {
                s_managed.favorite = !s_managed.favorite;
                for (int n = 0; n < s_count; ++n)
                    if (!strcmp(s_shelf[n].path, s_managed.path)) s_shelf[n].favorite = s_managed.favorite;
                sort_shelf(ctx);
            }
        }
        else { s_clear_confirm = true; s_delete_confirm = i == 3; s_manage_message[0] = 0; }
        break;
    }
    return APP_REDRAW_PAGE;
}
static app_redraw_t editor_save(app_ctx_t* ctx) {
    if (ui_keyboard_pending()) {
        copy_text(s_editor_notice, sizeof(s_editor_notice), "请先选择候选字");
        return APP_REDRAW_PAGE;
    }
    char *start = s_editor_title;
    while (*start == ' ') ++start;
    if (start != s_editor_title) memmove(s_editor_title, start, strlen(start) + 1);
    size_t len = strlen(s_editor_title);
    while (len && s_editor_title[len - 1] == ' ') s_editor_title[--len] = 0;
    if (!s_editor_title[0]) {
        copy_text(s_editor_notice, sizeof(s_editor_notice), "书名不能为空");
        return APP_REDRAW_PAGE;
    }
    esp_err_t err = book_title_set(s_managed.path, s_editor_title);
    if (err != ESP_OK) {
        copy_text(s_editor_notice, sizeof(s_editor_notice), "保存失败，请检查书名或存储");
        return APP_REDRAW_PAGE;
    }
    book_store_notify_changed();
    for (int i = 0; i < s_count; ++i)
        if (!strcmp(s_shelf[i].path, s_managed.path)) copy_text(s_shelf[i].name, sizeof(s_shelf[i].name), s_editor_title);
    free(s_editor_cover); s_editor_cover = NULL;
    ui_keyboard_end();
    s_view = SHELF;
    sort_shelf(ctx);
    return APP_REDRAW_PAGE;
}
static app_redraw_t editor_paint(app_ctx_t* ctx, bool field) {
    bool search = s_view == SEARCH;
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, 560,
        search ? (EpdRect){UI_MARGIN, 200, ui_content_width(), 88} : (EpdRect){36, 424, 612, 83},
        search ? UI_PX_BODY : 31, false, NULL, field);
    s_area = update.area; s_mode = update.layout ? MODE_GL16 : MODE_DU; s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static app_redraw_t highlight_note_paint(app_ctx_t *ctx,bool force_field) {
    const ui_keyboard_update_t update=reader_annotations_note_update(ctx->fb,force_field);
    s_area=update.area;
    s_mode=update.layout?MODE_GL16:MODE_DU;
    s_input_settle=update.settle;
    return update.area.width?APP_REDRAW_AREA:APP_REDRAW_NONE;
}
static bool highlight_note_begin(uint32_t id) {
    if (!reader_annotations_note_stage(id)) return false;
    set_reader_view(HIGHLIGHT_NOTE);
    if (s_view!=HIGHLIGHT_NOTE) return false;
    reader_annotations_note_begin();
    return true;
}
static app_redraw_t highlight_note_action(app_ctx_t *ctx,int x,int y) {
    switch (reader_annotations_note_tap(x,y,ctx->now_ms)) {
    case READER_ANNOTATION_NOTE_REDRAW: return APP_REDRAW_PAGE;
    case READER_ANNOTATION_NOTE_FIELD: return highlight_note_paint(ctx,true);
    case READER_ANNOTATION_NOTE_INPUT: return highlight_note_paint(ctx,false);
    case READER_ANNOTATION_NOTE_CANCEL:
        set_reader_view(s_text?READING:SHELF);
        return APP_REDRAW_PAGE;
    case READER_ANNOTATION_NOTE_SAVED:
        set_reader_view(s_text?READING:SHELF);
        invalidate_prep();
        return APP_REDRAW_PAGE;
    default: return APP_REDRAW_NONE;
    }
}

/* ---- 弹窗内改词查询 / In-sheet query editor ---- */
static void draw_dict_edit(uint8_t *fb) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 34, "修改查询词", EPD_DRAW_ALIGN_CENTER, false);
    ui_text_vc(fb, 646, 107, 26, "查询", EPD_DRAW_ALIGN_RIGHT, false);
    ui_text_input_draw(fb, &s_dict_edit_input, ui_reader_presets_rename_field_rect(), 31, false, NULL);
    ui_text(fb, 36, 512, 21, "编辑后点「查询」重新查词", EPD_DRAW_ALIGN_LEFT, false);
    ui_keyboard_draw(fb, UI_READER_PRESETS_RENAME_KB_TOP);
}
static app_redraw_t dict_edit_paint(app_ctx_t *ctx, bool force_field) {
    const ui_keyboard_update_t update = ui_keyboard_update(
        ctx->fb, UI_READER_PRESETS_RENAME_KB_TOP, ui_reader_presets_rename_field_rect(),
        31, false, NULL, force_field);
    s_area = update.area;
    s_mode = update.layout ? MODE_GL16 : MODE_DU;
    s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static app_redraw_t dict_edit_begin(const char *query) {
    if (!query || !*query) return APP_REDRAW_NONE;
    copy_text(s_dict_edit_query, sizeof(s_dict_edit_query), query);
    ui_text_edit_init(&s_dict_edit_input, s_dict_edit_query, sizeof(s_dict_edit_query));
    ui_keyboard_begin(&s_dict_edit_input, false);
    set_reader_view_ex(DICT_EDIT, true);
    return s_view == DICT_EDIT ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
}
static app_redraw_t dict_edit_action(app_ctx_t *ctx, int x, int y) {
    if (x < 160 && y < 156) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        return APP_REDRAW_PAGE;
    }
    if (x > 540 && y < 156) {
        char next[129];
        copy_text(next, sizeof(next), s_dict_edit_query);
        size_t n = strlen(next);
        while (n && next[n - 1] == ' ') next[--n] = 0;
        ui_keyboard_end();
        set_reader_view_ex(s_text ? READING : SHELF, true);
        if (!next[0]) return APP_REDRAW_PAGE;
        dictionary_query_replace(next);
        return APP_REDRAW_PAGE;
    }
    if (ui_text_input_tap(&s_dict_edit_input, ui_reader_presets_rename_field_rect(),
                          31, false, NULL, x, y)) return dict_edit_paint(ctx, true);
    if (ui_keyboard_tap(x, y, UI_READER_PRESETS_RENAME_KB_TOP, ctx->now_ms) == UI_KEYBOARD_DONE) {
        return dict_edit_action(ctx, 620, 100);
    }
    return dict_edit_paint(ctx, false);
}

/* ---- 阅读排版样式交互、重命名与单次重排应用 / Reader typography presets logic ---- */

static app_redraw_t preset_rename_paint(app_ctx_t *ctx, bool force_field) {
    ui_keyboard_update_t update = ui_keyboard_update(
        ctx->fb, UI_READER_PRESETS_RENAME_KB_TOP,
        ui_reader_presets_rename_field_rect(), 31, false, NULL, force_field);
    s_area = update.area;
    s_mode = update.layout ? MODE_GL16 : MODE_DU;
    s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}

static app_redraw_t reader_presets_dispatch(app_ctx_t *ctx, reader_presets_input_t input) {
    switch (input.event) {
    case READER_PRESET_PANEL_FEEDBACK:
        if (!ctx || !ctx->fb) return APP_REDRAW_NONE;
        lock_draw();
        s_area = reader_presets_paint_feedback(ctx->fb, input.slot, input.pressed);
        unlock_draw();
        return s_area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
    case READER_PRESET_PANEL_PARTIAL: return APP_REDRAW_AREA;
    case READER_PRESET_PANEL_ENTER_EDITOR:
        set_reader_view(PRESET_RENAME);
        s_reader_panel = READER_PANEL_NONE;
        reader_presets_rename_begin_keyboard();
        return APP_REDRAW_PAGE;
    case READER_PRESET_PANEL_DISMISS: case READER_PRESET_PANEL_PARENT:
        s_reader_panel = input.event == READER_PRESET_PANEL_DISMISS ? READER_PANEL_NONE : READER_PANEL_FONT_SETTINGS;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    default: return APP_REDRAW_NONE;
    }
}

static app_redraw_t preset_rename_action(app_ctx_t *ctx, int x, int y) {
    const reader_presets_rename_t action = reader_presets_rename_tap(x, y, ctx->now_ms);
    switch (action) {
    case READER_PRESET_PANEL_RENAME_FIELD: return preset_rename_paint(ctx, true);
    case READER_PRESET_PANEL_RENAME_KEYS: return preset_rename_paint(ctx, false);
    case READER_PRESET_PANEL_RENAME_REDRAW: return APP_REDRAW_PAGE;
    case READER_PRESET_PANEL_RENAME_SAVED: case READER_PRESET_PANEL_RENAME_EXIT:
        set_reader_view(s_text ? READING : SHELF);
        s_reader_panel = s_text ? READER_PANEL_TYPOGRAPHY_PRESETS : READER_PANEL_NONE;
        if (action == READER_PRESET_PANEL_RENAME_SAVED) invalidate_prep();
        return APP_REDRAW_PAGE;
    default: return APP_REDRAW_NONE;
    }
}

static void reader_preset_preview_layout(const reader_preset_t *preset) {
    reader_preset_preview_settings(preset);
    s_book_fonts_applied = app_settings_book_fonts();
    book_set_embedded_fonts(s_book_fonts_applied);
    // 与开书共用同一套引擎同步，避免预设预览与开书快照走两条分歧的路径。
    // Share the engine sync with book open so preset preview and open snapshots cannot diverge.
    reader_sync_layout_engine();
    book_layout_set_image_bleed_width(reader_background_path()[0] ? 0 : READER_WIDTH);
}

static bool reader_preset_rebuild(void *context, size_t anchor, bool reload_chapter) {
    app_ctx_t *ctx=context;
    size_t page;
    if (reload_chapter) {
        // 重载同一章是排版操作，不是一次目录跳转。/ Re-typesetting the same chapter isn't a TOC jump.
        const size_t toc = s_selected_toc;
        char title[sizeof(s_reader_session.book.chapter_title)];
        copy_text(title, sizeof(title), s_reader_session.book.chapter_title);
        if (!load_chapter_at_impl(ctx, s_reader_session.position.chapter, anchor, false, NULL, SIZE_MAX, true))
            return false;
        page = s_reader_session.position.page;
        s_selected_toc = toc;
        copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), title);
    } else {
        lock_draw();
        invalidate_prep();
        const bool ok = reader_reflow_build(anchor, &page);
        unlock_draw();
        if (!ok) return false;
    }
    s_jump_page = s_reader_session.position.page = page;
    s_jump_offset = anchor;
    reader_font_layout_capture(&s_font_layout);
    return true;
}

static void reader_preset_finish_layout(void) {
    prepare_inline_image();
    reader_excerpt_reposition();
    s_reader_chrome_fp_valid = false;
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = s_reader_turn_pending = false;
    s_reader_text_frame = s_reader_stable_frame = false;
    invalidate_prep();
}

static bool reader_preset_has_body(void) { return s_text!=NULL; }

static app_redraw_t apply_reader_preset_now(app_ctx_t *ctx, int slot) {
    reader_preset_t target;
    if (s_view != READING || s_reader_panel != READER_PANEL_TYPOGRAPHY_PRESETS ||
        !s_text || !reader_presets_get(slot, &target)) return APP_REDRAW_NONE;
    const reader_preset_apply_ops_t ops={.context=ctx,.has_body=reader_preset_has_body,
        .preview=reader_preset_preview_layout,.rebuild=reader_preset_rebuild,.finish=reader_preset_finish_layout,
        .checkpoint=save_progress,.release_images=release_page_images};
    const bool can_reload=book_kind()==BOOK_KIND_EPUB && !s_reader_session.sliced;
    const reader_preset_apply_result_t result=reader_preset_apply(&target,
        reader_page_offset(s_reader_session.position.page),reader_night_active(),can_reload,s_book_fonts_applied,&ops);
    if (result.status==READER_PRESET_APPLIED) {
        reader_presets_applied(&target,slot,result.font_available,result.background_available,result.night_locked);
    } else {
        const char *notice=result.status==READER_PRESET_LAYOUT_FAILED?"排版失败，请重试":
            result.status==READER_PRESET_SAVE_UNCERTAIN?"设置保存失败，重启后的排版可能不同":"保存失败，请重试";
        if (result.restored) reader_presets_notice(ui_tr(notice));
        else {
            if (s_text) free_book();
            s_view=SHELF;
            s_reader_panel=READER_PANEL_NONE;
            ctx->leaf=0;
            copy_text(s_message,sizeof(s_message),ui_tr(notice));
        }
    }
    return APP_REDRAW_PAGE;
}

static app_redraw_t editor_action(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    if (y < 134) {
        if (x < 160) { ui_keyboard_end(); free(s_editor_cover); s_editor_cover = NULL; s_view = SHELF; return APP_REDRAW_PAGE; }
        if (x > 510) return editor_save(ctx);
        return APP_REDRAW_NONE;
    }
    if (ui_text_input_tap(&s_editor_input, (EpdRect){36, 424, 612, 83}, 31,
                          false, NULL, x, y)) return editor_paint(ctx, true);
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, 560, ctx->now_ms);
    if (result == UI_KEYBOARD_DONE) return editor_save(ctx);
    return result == UI_KEYBOARD_CHANGED ? editor_paint(ctx, false) : APP_REDRAW_NONE;
}
// 成功项退出选择，已删文件的失败项仅重试元数据。/ Deselect successes; removed-file failures retry metadata only.
static void batch_apply(app_ctx_t* ctx) {
    const bool unshelf = s_batch_kind == BATCH_UNSHELF;
    book_shelf_management_t management = shelf_management_context();
    book_shelf_manage_kind_t kind = unshelf ? BOOK_SHELF_HIDE :
        s_batch_kind == BATCH_DELETE ? BOOK_SHELF_DELETE : BOOK_SHELF_CLEAR;
    book_shelf_batch_result_t result = book_shelf_manage_batch(&management, s_shelf, &s_count,
                                                             kind, shelf_hidden_save);
    unsigned done = result.done, failed = result.failed, pending = result.cleanup_pending;
    refresh_capacity();
    int leaf = ctx->leaf;
    sort_shelf(ctx);
    ctx->leaf = leaf < leaves() ? leaf : leaves() - 1;
    s_batch_confirm = false;
    if (unshelf && pending)
        snprintf(s_batch_message, sizeof(s_batch_message), ui_tr("移出 %u · 隐藏失败 %u · 待清进度 %u"),
                 done, failed - pending, pending);
    else if (unshelf && failed)
        snprintf(s_batch_message, sizeof(s_batch_message), ui_tr("移出 %u · 隐藏失败 %u，可重试"), done, failed);
    else if (unshelf)
        snprintf(s_batch_message, sizeof(s_batch_message), ui_tr("已移出书架 %u 本"), done);
    else if (kind == BOOK_SHELF_DELETE && failed)
        snprintf(s_batch_message, sizeof(s_batch_message), ui_tr("完成 %u · 未删 %u · 待清进度 %u"),
                 done, failed - pending, pending);
    else
        snprintf(s_batch_message, sizeof(s_batch_message), ui_tr("成功 %u 本，失败 %u 本%s"),
                 done, failed, failed ? ui_tr("；所选可重试") : "");
}
static app_redraw_t batch_action(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    if (s_batch_confirm) {
        if (ui_rect_hit(bulk_confirm_btn_rect(0), x, y) || !ui_rect_hit(bulk_confirm_sheet_rect(), x, y)) {
            s_batch_confirm = false;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(bulk_confirm_btn_rect(1), x, y)) {
            batch_apply(ctx);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    for (int i = 0; i < 4; ++i) if (ui_rect_hit(bulk_action_rect(i), x, y)) {
        if (!selected_count()) return APP_REDRAW_NONE;
        s_batch_message[0] = 0;
        if (i == 0) {
            category_begin(ctx, true, true);
            return APP_REDRAW_PAGE;
        }
        s_batch_kind = i == 1 ? BATCH_CLEAR : i == 2 ? BATCH_UNSHELF : BATCH_DELETE;
        s_batch_confirm = true;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t bulk_turn_page(app_ctx_t* ctx, int direction) {
    int next = ctx->leaf + direction;
    if (!direction || s_scan_pending || s_batch_confirm || next < 0 || next >= leaves()) return APP_REDRAW_NONE;
    ctx->leaf = next;
    return APP_REDRAW_PAGE;
}
static app_redraw_t bulk_finish(app_ctx_t* ctx) {
    int first = ctx->leaf * BOOK_BULK_ROWS;
    shelf_initials_close();
    clear_selection();
    s_batch_message[0] = 0;
    s_batch_confirm = false;
    s_view = SHELF;
    ctx->leaf = first / shelf_rows();
    if (ctx->leaf >= leaves()) ctx->leaf = leaves() - 1;
    return APP_REDRAW_PAGE;
}
// 批量管理单独路由，不复用带示例菜单的旧底栏。
// Route batch management independently of the legacy bar and demo menu.
static app_redraw_t bulk_action(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    if (s_batch_confirm) return batch_action(ctx, x, y);
    if (ui_rect_hit(bulk_back_rect(), x, y)) return bulk_finish(ctx);
    if (ui_rect_hit(bulk_top_rect(0), x, y)) { shelf_initials_open(ctx); return APP_REDRAW_PAGE; }
    if (ui_rect_hit(bulk_top_rect(1), x, y)) {
        clear_selection(); s_batch_message[0] = 0; rescan_shelf(ctx);
        return APP_REDRAW_PAGE;
    }
    app_redraw_t result = batch_action(ctx, x, y);
    if (result != APP_REDRAW_NONE || s_batch_confirm || s_scan_pending) return result;
    if (ui_rect_hit(bulk_filter_rect(0), x, y)) {
        s_filter = (s_filter + 1) % 3;
        clear_selection(); s_batch_message[0] = 0;
        refresh_search_matches();
        sort_shelf(ctx);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(bulk_filter_rect(1), x, y)) {
        // 切换排序保留勾选，防误删仅对来源筛选、搜索和重扫清空。
        // Preserve selections on sort switches; only source filter, search and rescan clear selection.
        book_shelf_query_t q = shelf_query();
        s_sort_mode = shelf_next_sort_mode(book_shelf_query_sort_mode(&q));
        book_shelf_categories_set_sort_mode(&s_shelf_categories, s_sort_mode);
        app_settings_set_shelf_sort_mode((uint8_t)s_sort_mode);
        s_batch_message[0] = 0;
        sort_shelf(ctx);
        return APP_REDRAW_PAGE;
    }
    const bool toggle_clear = bulk_toggle_is_clear(ctx->leaf);
    if (selected_count() > 0 && !toggle_clear && ui_rect_hit(bulk_clear_sel_rect(), x, y)) {
        clear_selection(); s_batch_message[0] = 0;
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(bulk_select_page_rect(ctx->leaf), x, y)) {
        if (toggle_clear) { clear_selection(); s_batch_message[0] = 0; return APP_REDRAW_PAGE; }
        if (!s_visible_count) return APP_REDRAW_NONE;
        select_page(ctx->leaf); s_batch_message[0] = 0;
        return APP_REDRAW_PAGE;
    }
    if (shelf_filter_active()) {
        if (ui_rect_hit(bulk_search_clear_rect(), x, y)) {
            shelf_initials_clear(ctx);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(bulk_search_pill_rect(), x, y)) {
            if (s_initials[0]) shelf_initials_open(ctx);
            else search_begin();
            return APP_REDRAW_PAGE;
        }
    }
    int pager = book_selection_pager_hit(x, y);
    if (pager >= 0) return bulk_turn_page(ctx, ui_pager_target(pager, ctx->leaf, leaves()) - ctx->leaf);
    for (int row = 0; row < BOOK_BULK_ROWS; ++row) {
        int index = ctx->leaf * BOOK_BULK_ROWS + row;
        if (index < s_visible_count && ui_rect_hit(row_rect(row), x, y)) {
            toggle_selection(index); s_batch_message[0] = 0;
            return APP_REDRAW_PAGE;
        }
    }
    return APP_REDRAW_NONE;
}
static int bulk_control_at(app_ctx_t* ctx, uint16_t x, uint16_t y, EpdRect* rect) {
    if (s_batch_confirm) {
        for (int i = 0; i < 2; ++i) {
            *rect = bulk_confirm_btn_rect(i);
            if (ui_rect_hit(*rect, x, y)) return 600 + i;
        }
        if (!ui_rect_hit(bulk_confirm_sheet_rect(), x, y)) {
            *rect = (EpdRect){0};
            return 602;
        }
        return -1;
    }
    *rect = bulk_back_rect();
    if (ui_rect_hit(*rect, x, y)) return 711;
    for (int i = 0; i < 2; ++i) {
        *rect = bulk_top_rect(i);
        if (ui_rect_hit(*rect, x, y)) return 718 + i;
        *rect = bulk_filter_rect(i);
        if (ui_rect_hit(*rect, x, y)) return 110 + i;
    }
    const bool toggle_clear = bulk_toggle_is_clear(ctx->leaf);
    if (selected_count() > 0 && !toggle_clear) {
        *rect = bulk_clear_sel_rect();
        if (ui_rect_hit(*rect, x, y)) return 112;
    }
    *rect = bulk_select_page_rect(ctx->leaf);
    if ((toggle_clear || s_visible_count > 0) && ui_rect_hit(*rect, x, y)) return 113;
    if (shelf_filter_active()) {
        *rect = bulk_search_clear_rect();
        if (ui_rect_hit(*rect, x, y)) return 114;
        *rect = bulk_search_pill_rect();
        if (ui_rect_hit(*rect, x, y)) return 115;
    }
    int pager = book_selection_pager_hit(x, y);
    if (pager >= 0) {
        *rect = book_selection_pager_rect(pager == UI_PAGER_PREVIOUS ? -1 : 1);
        return 120 + pager;
    }
    if (selected_count() > 0) {
        for (int i = 0; i < 4; ++i) {
            *rect = bulk_action_rect(i);
            if (ui_rect_hit(*rect, x, y)) return 610 + i;
        }
    }
    for (int row = 0; row < BOOK_BULK_ROWS; ++row) {
        if (ctx->leaf * BOOK_BULK_ROWS + row < s_visible_count) {
            *rect = row_rect(row);
            if (ui_rect_hit(*rect, x, y)) return row;
        }
    }
    return -1;
}
static void play_notepad_title_ink(app_ctx_t *ctx, int row) {
    if (app_settings_shelf_style() != APP_SHELF_STYLE_NOTEPAD ||
        s_presented_view != (int)SHELF || s_shelf_page_pending || !ctx->hl ||
        ctx->request_app || ctx->request_menu || ctx->request_return) return;
    const EpdRect title = ui_notepad_title_ink(ctx->fb, row);
    if (!title.width) return;
    const bool held = display_present_begin();
    for (unsigned step = 0; step < UI_NOTEPAD_INK_STEPS; ++step) {
        const EpdRect dirty = ui_notepad_ink_step(ctx->fb, row, title, step);
        if (!dirty.width) continue;
        const enum EpdDrawError err = display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK,
                                                          dirty, DISPLAY_REFRESH_DEFAULT);
        if (err != EPD_DRAW_SUCCESS) {
            guard_draw_result(ctx->hl, err);
            break;
        }
    }
    display_present_end(held);
}

static app_redraw_t reader_grid_dispatch(app_ctx_t *ctx, app_reader_key_action_t action) {
    if (action != APP_READER_KEY_OPEN_TOC && action != APP_READER_KEY_TOGGLE_BOOKMARK)
        return reader_key_action(ctx, action);
    if (!app_book_reader_body_visible()) return APP_REDRAW_NONE;
    if (action == APP_READER_KEY_OPEN_TOC) {
        invalidate_prep();
        return reader_open_toc(ctx);
    }
    (void)bookmark_toggle_current();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_toc_select(app_ctx_t *ctx, size_t target) {
    const size_t chapter = book_navigation_chapter(target);
    if (chapter >= book_chapter_count()) return APP_REDRAW_NONE;
#if CONFIG_READER_PERF
    reader_perf_request("chapter_toc");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    save_progress();
    set_reader_view(READING);
    if (s_view != READING) return APP_REDRAW_PAGE;
    const reader_jump_origin_t origin = reader_jump_origin();
    if (!load_chapter_at(ctx, chapter, 0, false, book_navigation_anchor(target),
                         book_navigation_source_offset(target)) ||
        reader_scan_hidden_to(ctx, 1, chapter + 1) != READER_HIDDEN_VISIBLE) {
        // 点选特定章节只在本章找正文；没有可见页时保留原位置和目录。
        // Seek only within a selected chapter; retain the origin and TOC if there is no visible page.
        set_reader_view(reader_restore_jump_origin(ctx, &origin) ? TOC : SHELF);
        return APP_REDRAW_PAGE;
    }
    prepare_inline_image();
    reader_excerpt_reposition();
#if CONFIG_READER_PERF
    reader_perf_commit("chapter_toc");
#endif
    s_selected_toc = target;
    char entry_title[sizeof(s_reader_session.book.chapter_title)];
    if (book_navigation_title(target, entry_title, sizeof(entry_title)) == ESP_OK)
        copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), entry_title);
    s_reader_panel = READER_PANEL_NONE;
    save_progress();
    return APP_REDRAW_PAGE;
}

static int toc_hit_at(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    book_toc_bookmark_item_t bm_items[BOOK_TOC_BOOKMARK_ROWS];
    book_toc_bookmarks_view_t bm_view;
    book_toc_highlight_item_t hl_items[BOOK_TOC_HIGHLIGHT_ROWS];
    book_toc_highlights_view_t hl_view;
    toc_build_bookmarks_view(&bm_view, bm_items);
    toc_build_highlights_view(&hl_view, hl_items);
    return book_toc_hit_tab(x, y, s_toc_tab, ctx->leaf, book_navigation_count(), &bm_view, &hl_view);
}

static app_redraw_t action_at(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    if (s_view == BULK) return bulk_action(ctx, x, y);
    if (s_view == TOC) {
        const EpdRect body_area = {0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76};
        if (s_toc_jump_open) {
            int choice = book_toc_jump_hit(x, y);
            if (choice == BOOK_TOC_JUMP_TRACK) {
                s_toc_jump_percent = book_toc_jump_percent(x);
                s_toc_jump_shown = s_toc_jump_percent;
                toc_jump_update_preview();
                return toc_jump_feedback(ctx, TOC_JUMP_REFRESH_SETTLE);
            }
            if (choice == BOOK_TOC_JUMP_DEC || choice == BOOK_TOC_JUMP_INC) {
                int next = s_toc_jump_percent + (choice == BOOK_TOC_JUMP_DEC ? -1 : 1);
                if (next < 0) next = 0;
                if (next > 100) next = 100;
                if (next == s_toc_jump_percent) return APP_REDRAW_NONE;
                s_toc_jump_percent = next;
                s_toc_jump_shown = next;
                toc_jump_update_preview();
                return toc_jump_feedback(ctx, TOC_JUMP_REFRESH_DIFF);
            }
            if (choice == BOOK_TOC_JUMP_CONFIRM) {
                s_toc_jump_open = s_toc_jump_drag = false;
                if (s_toc_jump_mode == BOOK_TOC_JUMP_MODE_PROGRESS) {
                    (void)toc_jump_to_progress(ctx, s_toc_jump_percent);
                    return APP_REDRAW_PAGE;
                }
                ctx->leaf = book_toc_page_from_percent(s_toc_jump_percent, leaves());
                book_toc_warm_page(ctx->leaf, book_navigation_count());
                return toc_request_partial(body_area);
            }
            s_toc_jump_open = s_toc_jump_drag = false;
            return toc_request_partial(body_area);
        }
        int target = toc_hit_at(ctx, x, y);
        if (target == BOOK_TOC_BACK) {
            if (toc_unwind_local()) return toc_request_partial(body_area);
            s_message[0] = 0;
            set_reader_view(READING);
            s_reader_panel = READER_PANEL_NONE;
            return APP_REDRAW_PAGE;
        }
        if (target <= BOOK_TOC_TAB_0 && target >= BOOK_TOC_TAB_2) {
            return toc_switch_tab(ctx, BOOK_TOC_TAB_0 - target);
        }
        if (target == BOOK_TOC_CONFIRM_CANCEL || target == BOOK_TOC_CONFIRM_DELETE) {
            bool confirm = target == BOOK_TOC_CONFIRM_DELETE;
            if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS) {
                if (reader_bookmarks_confirm_delete(&s_reader_session, confirm) == READER_BOOKMARKS_NONE)
                    return APP_REDRAW_NONE;
            } else if (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS) {
                reader_annotations_event_t ev = reader_annotations_confirm_delete(&s_reader_session, confirm);
                if (ev == READER_ANNOTATIONS_NONE) return APP_REDRAW_NONE;
            }
            return toc_request_partial(body_area);
        }
        if (target == BOOK_TOC_EDIT_TOGGLE) {
            if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS) {
                reader_bookmarks_event_t ev = reader_bookmarks_toggle_edit(&s_reader_session);
                if (ev == READER_BOOKMARKS_NONE) return APP_REDRAW_NONE;
                return toc_request_partial(body_area);
            }
            if (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS) {
                reader_annotations_event_t ev = reader_annotations_toggle_edit(&s_reader_session);
                if (ev == READER_ANNOTATIONS_NONE) return APP_REDRAW_NONE;
                return toc_request_partial(body_area);
            }
            return APP_REDRAW_NONE;
        }
        if (target == BOOK_TOC_SELECT_ALL) {
            if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS &&
                reader_bookmarks_select_all_page(&s_reader_session) != READER_BOOKMARKS_NONE)
                return toc_request_partial(body_area);
            if (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS &&
                reader_annotations_select_all_page(&s_reader_session) != READER_ANNOTATIONS_NONE)
                return toc_request_partial(body_area);
            return APP_REDRAW_NONE;
        }
        if (target == BOOK_TOC_DELETE_SELECTED) {
            if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS &&
                reader_bookmarks_request_delete(&s_reader_session) != READER_BOOKMARKS_NONE)
                return toc_request_partial(book_toc_confirm_modal_rect());
            if (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS &&
                reader_annotations_request_delete(&s_reader_session) != READER_ANNOTATIONS_NONE)
                return toc_request_partial(book_toc_confirm_modal_rect());
            return APP_REDRAW_NONE;
        }
        if (target == BOOK_TOC_PREV || target == BOOK_TOC_NEXT ||
            target == BOOK_TOC_SKIP_PREV || target == BOOK_TOC_SKIP_NEXT) {
            int step = target == BOOK_TOC_SKIP_PREV || target == BOOK_TOC_SKIP_NEXT ? 10 : 1;
            int delta = (target == BOOK_TOC_PREV || target == BOOK_TOC_SKIP_PREV) ? -step : step;
            return toc_page_step(ctx, delta) ? toc_request_partial(body_area) : APP_REDRAW_NONE;
        }
        if (s_toc_tab == BOOK_TOC_TAB_CHAPTERS) {
            if (target == BOOK_TOC_PAGE_JUMP && leaves() > 1) {
                s_toc_jump_open = true;
                s_toc_jump_mode = BOOK_TOC_JUMP_MODE_TOC;
                s_toc_jump_percent = (ctx->leaf + 1) * 100 / leaves();
                toc_jump_update_preview();
                return toc_request_partial(book_toc_jump_modal_rect());
            }
            if (target == BOOK_TOC_JUMP && book_chapter_count() && book_total_bytes()) {
                s_toc_jump_open = true;
                s_toc_jump_mode = BOOK_TOC_JUMP_MODE_PROGRESS;
                s_toc_jump_percent = s_text ? (int)percent(s_reader_session.position.page) : 0;
                toc_jump_update_preview();
                return toc_request_partial(book_toc_jump_modal_rect());
            }
            if (!s_message[0] && target <= BOOK_TOC_TOGGLE_BASE && book_toc_toggle(target) >= 0) {
                if (ctx->leaf >= leaves()) ctx->leaf = leaves() - 1;
                book_toc_warm_page(ctx->leaf, book_navigation_count());
                return toc_request_partial(body_area);
            }
            if (target >= 0 && !s_message[0]) return reader_toc_select(ctx, (size_t)target);
            return APP_REDRAW_NONE;
        }
        if (s_toc_tab == BOOK_TOC_TAB_BOOKMARKS && target >= 0) {
            reader_bookmarks_target_t dest;
            reader_bookmarks_event_t ev = reader_bookmarks_row_action(&s_reader_session, target, &dest);
            if (ev == READER_BOOKMARKS_LAND) {
                reader_bookmark_land(ctx, &dest);
                return APP_REDRAW_PAGE;
            }
            return ev == READER_BOOKMARKS_NONE ? APP_REDRAW_NONE : toc_request_partial(body_area);
        }
        if (s_toc_tab == BOOK_TOC_TAB_HIGHLIGHTS && target >= 0) {
            reader_annotations_target_t dest;
            reader_annotations_event_t ev = reader_annotations_row_action(&s_reader_session, target, &dest);
            if (ev == READER_ANNOTATIONS_LAND) {
                (void)reader_highlight_land(ctx, &dest);
                return APP_REDRAW_PAGE;
            }
            return ev == READER_ANNOTATIONS_NONE ? APP_REDRAW_NONE : toc_request_partial(body_area);
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == MANAGE) return manage_action(ctx, x, y);
    if (s_view == SEARCH) {
        if (y < 160 && x < 160) { search_finish(ctx, false); return APP_REDRAW_PAGE; }
        if (ui_text_input_tap(&s_search_input, (EpdRect){UI_MARGIN, 200, ui_content_width(), 88},
                              UI_PX_BODY, false, NULL, x, y)) return editor_paint(ctx, true);
        if (ui_rect_hit((EpdRect){36, 392, 180, 66}, x, y)) { s_search_draft[0] = 0; ui_text_edit_init(&s_search_input, s_search_draft, sizeof(s_search_draft)); ui_keyboard_begin(&s_search_input, false); return APP_REDRAW_PAGE; }
        ui_keyboard_result_t result = ui_keyboard_tap(x, y, 560, ctx->now_ms);
        if (result == UI_KEYBOARD_DONE || (y < 160 && x > 510 && !ui_keyboard_pending())) { search_finish(ctx, true); return APP_REDRAW_PAGE; }
        if (result == UI_KEYBOARD_CHANGED) return editor_paint(ctx, false);
        return APP_REDRAW_NONE;
    }
    if (s_view == READING) {
        // 工具栏展开时点按正文只收起工具栏，不再顺带翻页；其他面板仍按各自规则处理。
        // A body tap with the tools bar open only dismisses it instead of also turning; the
        // other panels keep their own rules.
        if (s_toolbar) return reader_panel_action(ctx, x, y);
        // 脚注标记优先于翻页热区：它常落在正文右三分之一，先判内链再判翻页。
        // Footnote markers win over the turn zones: they often sit in the right third, so the
        // link test runs before the page-turn test.
#ifdef ESP_PLATFORM
        if (s_reader_controller.links.count && ui_rect_hit(reader_return_link_rect(),x,y)) {
            (void)reader_structural_land(ctx,READER_JUMP_RETURN,NULL);
            return APP_REDRAW_PAGE;
        }
        if (reader_follow_native_link(ctx,x,y)) return APP_REDRAW_PAGE;
        int link = book_layout_link_at(s_reader_session.position.page, x, y);
        if (link >= 0 && note_open_link(link)) return APP_REDRAW_PAGE;
#endif
        // 仅滑动翻页模式下轻点正文不翻页也不呼出工具栏（保留上方脚注与内链点击）。
        // In swipe-only mode, body taps neither turn pages nor open tools while retaining links/notes above.
        const app_reader_tap_mode_t tap_mode = app_settings_reader_tap_mode();
        if (tap_mode == APP_READER_TAP_SWIPE) return APP_REDRAW_NONE;
        // 可见页眉和页脚不翻页；隐藏页眉时，九格首行也接收状态栏上的轻点。
        // Visible headers and footers stay inert; without a header, first-row grid taps include the status bar.
        // 左右留白投到最近的正文边缘，九格上下留白投到首尾行；插图沿用整图热区。
        // Project side margins onto the nearest body edge and vertical margins into the first/last grid rows; illustrations retain their image area.
        EpdRect tap_area = body_rect();
        bool grid_tap = tap_mode == APP_READER_TAP_GRID;
        if (!grid_tap && reader_image_slots(s_reader_session.position.page)) tap_area = ui_rect_union(tap_area, book_layout_image_rect());
        int tap_y = grid_tap ? book_reader_grid_tap_y_in_area(tap_area, reader_grid_tap_area(), y) : y;
        int tap_x = book_reader_tap_x(tap_area, READER_WIDTH, x, tap_y);
        if (tap_x < 0 || tap_y < 0) return APP_REDRAW_NONE;
        if (grid_tap) {
            int cell = book_reader_grid_hit(tap_area, tap_x, tap_y);
            return cell < 0 ? APP_REDRAW_NONE : reader_grid_dispatch(ctx, app_settings_reader_tap_action((unsigned)cell));
        }
        int target = book_reader_tap_direction(tap_area, tap_x, y,
                                              app_settings_reader_vertical_turn(),
                                              app_settings_book_vertical());
#if CONFIG_TOUCH_DIAG
        TD_LOGI("TAPZ out=%d", target);
#endif
        if (target) return turn_page(ctx, target);
        return APP_REDRAW_NONE;
    }
    if (s_view == SHELF) {
        if(s_shelf_selecting) {
            int source=book_shelf_categories_selected(&s_shelf_categories);
            if(ui_rect_hit(book_selection_rect(BOOK_SELECTION_REVIEW),x,y)){
                category_start_books(ctx,BOOK_COLLECTION_ALL,true);return APP_REDRAW_PAGE;
            }
            if(ui_rect_hit(book_selection_rect(BOOK_SELECTION_SUBMIT),x,y)){
                if(!selected_count())return APP_REDRAW_NONE;
                category_begin(ctx,true,true);return APP_REDRAW_PAGE;
            }
            if(source>=2 && selected_count() && ui_rect_hit(book_selection_rect(BOOK_SELECTION_MORE),x,y)){
                category_begin(ctx,true,true);s_category_ui.source=book_shelf_categories_id(&s_shelf_categories,source);
                s_category_ui.screen=CATEGORY_SELECTED_ACTIONS;
                return APP_REDRAW_PAGE;
            }
            if(ui_rect_hit(book_selection_rect(BOOK_SELECTION_PAGE_ALL),x,y)){
                if(!s_visible_count)return APP_REDRAW_NONE;
                book_shelf_select_page(s_shelf,s_visible_count,ctx->leaf,shelf_rows());
                for(int i=0;i<s_count;++i)if(s_shelf[i].category_id==BOOK_FOLDER_EXTERNAL)s_shelf[i].selected=false;
                return APP_REDRAW_PAGE;
            }
        }
        if (s_view == SHELF) {
            int tab = s_shelf_selecting?-1:ui_nav_hit(x,y);
            if (tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
            int pager=s_shelf_selecting?book_selection_pager_hit(x,y):shelf_pager_hit(x,y);
            if(pager>=0)return shelf_turn_page(ctx,ui_pager_target(pager,ctx->leaf,leaves())-ctx->leaf);
        }
        if (s_view == SHELF && ui_rect_hit(shelf_import_rect(), x, y)) {
            s_shelf_selecting=!s_shelf_selecting;clear_selection();
            return APP_REDRAW_PAGE;
        }
        if (s_view == SHELF && ui_rect_hit(shelf_manage_rect(), x, y)) {
            shelf_initials_open(ctx);
            return APP_REDRAW_PAGE;
        }
        if(!s_shelf_selecting && ui_rect_hit(shelf_header_action_rect(2),x,y)){
            clear_selection();s_batch_confirm=false;s_batch_message[0]=0;s_view=BULK;ctx->leaf=0;
            return APP_REDRAW_PAGE;
        }
        if (s_view == SHELF && s_checkpoint.failed && y >= UI_CONTENT_BOTTOM - UI_PX_CAPTION && y < UI_CONTENT_BOTTOM) {
            retry_progress();
            return APP_REDRAW_PAGE;
        }
    }
    if (s_message[0] && !((s_view == SHELF || s_view == BULK) && s_visible_count)) return APP_REDRAW_NONE;
    int rows = s_view == BULK ? BOOK_BULK_ROWS : shelf_rows();
    for (int row = 0; row < rows; ++row) if (ui_rect_hit(row_rect(row), x, y)) {
        int i = ctx->leaf * rows + row;
        if (s_view == SHELF && i < s_visible_count) {
            if(s_shelf_selecting){if(s_shelf[i].category_id==BOOK_FOLDER_EXTERNAL)return APP_REDRAW_NONE;toggle_selection(i);return APP_REDRAW_PAGE;}
            shelf_category_remember(ctx);
            if (s_shelf[i].removed) {
                s_managed = s_shelf[i]; s_view = MANAGE; s_file_removed = s_delete_confirm = true; s_clear_confirm = false;
                copy_text(s_manage_message, sizeof(s_manage_message), "文件已删除，进度清理失败，请重试");
            } else {
                play_notepad_title_ink(ctx, row);
                open_book(ctx, s_shelf[i].path);
            }
        }
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static void on_enter(app_ctx_t* ctx) {
    ui_header_bg_sync();
    s_open_error[0] = 0;
    s_reader_progress_bar = app_settings_reader_progress_bar();
    book_layout_enable_selection(true);
    category_reset();
    s_shelf_selecting=false;
    shelf_initials_close();
    reader_indent_hold_cancel();
    reader_chapter_scrubber_reset();
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    shelf_category_init();
    book_shelf_categories_menu_close(&s_shelf_categories);
    s_shelf_page_pending = false;
    // 设置页试按的旧事件不得在开书后翻页。/ Discard remote tests from earlier pages before opening a book.
    ble_pt_event_t old_key;
    ble_pt_raw_t old_raw;
    while (ble_pt_pop_key(&old_key)) {}
    while (ble_pt_pop_raw(&old_raw)) {}
    book_layout_set_spacing(app_settings_book_line_spacing(), app_settings_book_paragraph_spacing());
    book_layout_set_book_styles(app_settings_book_styles());
    book_layout_set_text_ink(app_settings_book_text_ink());
    // 插图通栏：无背景时整屏宽是面板常量，进入阅读页说一次，之后每次重排都沿用同一条带。
    // 有阅读背景时不开通栏：背景内框靠用户调边距对齐，插图必须跟着正文栏，否则会压到框上。
    // 背景只能在设置页开关，离开阅读页会 free_book，回页重开时本句按新状态重新发布。
    // Full-bleed illustrations: without a background the panel width is a constant, so publish
    // it once per entry and every later re-layout reuses the same band. With a reading
    // background there is no bleed: its inner frame is aligned by the user's margins, so
    // illustrations must stay inside the body column instead of crossing that frame. The
    // background only changes on the settings page, and leaving this page frees the book, so
    // re-entry republishes from the current state.
    book_layout_set_image_bleed_width(app_settings_book_background_path()[0] ? 0 : UI_LOCK_WIDTH);
    // 竖排是阅读设置里的手动开关，进页时同步给排版；关着就是原来的横排。
    // Vertical setting is a manual reader switch, published to the layout on entry; off is the
    // original horizontal setting.
    book_layout_set_vertical(app_settings_book_vertical());
    book_layout_set_typography(((int)app_settings_book_tracking() + APP_BOOK_TRACK_MIN));
    book_layout_set_first_line_indent(app_settings_book_indent());
    book_layout_set_first_line_indent_adjust(app_settings_book_indent_adjust());
    book_layout_set_guide_levels(app_settings_guide_levels());
    book_layout_set_reading_line(app_settings_book_reading_line());
    book_layout_set_reading_line_follow_text(app_settings_book_reading_line_follow_text());
    book_layout_set_reading_line_offset(app_settings_book_reading_line_offset());
    // 字体页可能刚改过书内字体开关；回正文时重排当前章，别让用户对着旧排版猜。
    // The font page may have just changed the embedded-face switch; re-typeset this chapter
    // so the reader is not left guessing at stale type.
    reader_apply_book_fonts(ctx);
    reader_bookmarks_reset_panel();
    clear_selection();
    s_view = s_requested_manage ? BULK : SHELF;
    s_reader_return_home = false;
    s_requested_manage = false;
    s_presented_view = -1;
    ctx->leaf = s_view == SHELF ? book_shelf_categories_saved_page(&s_shelf_categories, shelf_layout()) : 0;
    s_px = app_settings_book_px();
    s_chrome_height[0] = app_settings_reader_chrome_height(0);
    s_chrome_height[1] = app_settings_reader_chrome_height(1);
    s_chrome_visible[0] = app_settings_reader_chrome_visible(0);
    s_chrome_visible[1] = app_settings_reader_chrome_visible(1);
    s_sort_mode = (book_shelf_sort_t)app_settings_shelf_sort_mode();
    s_margin[MARGIN_LEFT] = app_settings_book_margin_left();
    s_margin[MARGIN_RIGHT] = app_settings_book_margin_right();
    s_margin[MARGIN_TOP] = app_settings_book_margin_top();
    s_margin[MARGIN_BOTTOM] = app_settings_book_margin_bottom();
    // 悬挂标点的右侧余量跟正文右边距走，读到四值后再发布，之后每次重排同步。
    // Publish the hanging-punctuation slack from the body's right inset once the four values are
    // loaded; every later re-layout keeps it in sync.
    book_layout_set_right_slack(s_margin[MARGIN_RIGHT]);
#ifdef ESP_PLATFORM
    book_layout_set_legacy_art_top_gap(body_rect().y-reader_area().y-s_margin[MARGIN_TOP]);
#endif
    s_line_spacing = app_settings_book_line_spacing();
    // 传书页已停止并 join HTTP，安全注销且只丢弃对应路径的旧进度。
    // Transfer has stopped and joined HTTP; safely unregister only invalidated paths.
    pending_drop_invalidated();
    s_reader_panel = READER_PANEL_NONE;
    reader_auto_turn_stop();
    s_landscape_notice_open = s_landscape_notice_mute = false;
    s_reader_slider = -1;
    s_clear_confirm = s_batch_confirm = false;
    s_pressed_control = -1;
    s_du_count = 0;
    s_shelf_feedback_pending = false;
    s_cover_batch_present_pending = false;
    s_reader_cleanup = false;
    // 进页本身不整屏刷；只有真的开了书，首帧才需要擦掉上一页。
    // Entering the app alone does not force a full refresh; only an actually opened book does.
    s_reader_entry_full = false;
    s_poll_ms = 0;
    board_sd_info_t sd = {0};
    esp_err_t media_err = board_sd_get_info(&sd);
    bool reuse = s_shelf_cache_valid && media_err != ESP_ERR_NOT_FINISHED &&
                 !strcmp(s_cache_library,sd.mounted?sd.identity:"builtin") &&
                 sd.present == s_cache_sd_present && sd.mounted == s_cache_sd_mounted &&
                 s_cache_shelf_style == app_settings_shelf_style() &&
                 s_store_revision == book_store_revision() && s_collection_backup_revision==book_collection_backup_revision();
    s_scan_pending = !reuse;
    if (reuse) {
        refresh_cached_progress(ctx);
        refresh_search_matches();
        (void)open_requested_book(ctx);
    } else {
        s_count = s_visible_count = 0;
        s_message[0] = 0;
        s_storage[0] = 0;
        invalidate_covers();
        // 已指定文件可直接打开；书架目录留到真正进入书架时再扫描。
        // Open a requested file directly; scan the shelf only when it is actually shown.
        if (open_requested_book(ctx)) {
            if (s_view == READING) s_scan_pending = false;
            else if (media_err == ESP_ERR_NOT_FINISHED) board_sd_start_probe();
            return;
        }
        if (s_open_error[0] && media_err != ESP_ERR_NOT_FINISHED) {
            // 直开失败停在书架时立即扫描，避免错误弹窗盖在空书架上。
            // Scan immediately when a direct open fails on the shelf so the modal does not sit over an empty shelf.
            s_scan_pending = false;
            scan_shelf(ctx);
            return;
        }
        board_sd_start_probe();
    }

}
static void book_on_exit(app_ctx_t* ctx) {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
    if (s_text && (s_view == READING || s_view == TOC)) reader_perf_request("close_exit");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    reader_open_finish_pending(ctx, false);
    s_open_error[0] = 0;
    cancel_auto_resume();
    category_reset();
    s_shelf_selecting=false;clear_selection();
    shelf_initials_close();
    track_ticket_stats(ctx);
    reader_indent_hold_cancel();
    reader_chapter_scrubber_reset();
    // 离页恢复加速度计静默；门槛与静默窗口一并复位，下次进书重新起步。
    // Silence the accelerometer on exit; reset the gate and touch window so the next session starts clean.
    reader_motion_exit(ctx->acc);
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    book_shelf_covers_cancel(&s_shelf_covers);
    // 离页限时等待书架封面后台任务退出，防止残留的 /flash 封面读与目标页首刷并发关缓存。
    // Briefly quiesce shelf cover jobs on exit so residual /flash reads never overlap the next page's scan.
    {
#if CONFIG_READER_PERF && !CONFIG_READER_MEMORY
        READER_PERF_SCOPE(READER_PERF_CLOSE_COVERS);
#endif
        (void)book_cover_jobs_quiesce(250);
    }
    shelf_category_remember(ctx);
    book_shelf_categories_menu_close(&s_shelf_categories);
    s_shelf_page_pending = false;
    ui_keyboard_end();
    s_presented_view = -1;
    free(s_editor_cover); s_editor_cover = NULL;
    s_pressed_control = -1;
    s_reader_slider = -1;
    save_progress();
    s_reader_return_home = false;
    ui_reader_bg_sheet_close();
    reader_presets_reset_state(true);
    ui_reader_background_release();
    free_book();
    reader_prefetch_release();
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    reader_memory_snapshot("reader_exit");
#endif
}
// 先停止使用旧卡句柄与字体预渲染，主循环随后切换内置字体。
// Stop old-card handles and font preparation before the loop switches to the builtin font.
static void book_on_media_lost(app_ctx_t* ctx) {
    reader_open_finish_pending(ctx, false);
    book_ticket_set_live(NULL);
    s_open_error[0] = 0;
    cancel_auto_resume();
    book_excerpt_reset(); s_excerpt_forward = false;
    category_reset();
    s_shelf_selecting=false;
    shelf_initials_close();
    reader_indent_hold_cancel();
    reader_chapter_scrubber_reset();
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    shelf_category_remember(ctx);
    book_shelf_categories_menu_close(&s_shelf_categories);
    ui_keyboard_end();
    reader_presets_reset_state(true);
    lock_draw();
    save_progress();
    free_book();
    unlock_draw();
    free(s_editor_cover); s_editor_cover = NULL;
    s_view = SHELF;
    s_count = s_visible_count = 0;
    s_shelf_cache_valid = false;
    s_bookmark_migrated_card[0] = 0;
    free(s_shelf); s_shelf = NULL; s_shelf_capacity = 0;
    invalidate_covers();
    ctx->leaf = 0;
    s_reader_panel = READER_PANEL_NONE;
    reader_auto_turn_stop();
    s_landscape_notice_open = s_landscape_notice_mute = false;
    s_reader_slider = -1;
    s_clear_confirm = s_batch_confirm = false;
    s_pressed_control = -1;
    s_scan_pending = true;
    s_du_count = 0;
    copy_text(s_storage, sizeof(s_storage), "TF 卡已移除");
    copy_text(s_message, sizeof(s_message), "TF 卡已移除");
}
static void book_on_media_ready(app_ctx_t* ctx) {
    reader_presets_reset_state(true);
    shelf_initials_close();
    if(s_view==CATEGORIES || (s_view==SEARCH&&s_search_parent==CATEGORIES)){
        ui_keyboard_end();category_reset();s_view=SHELF;s_shelf_selecting=false;clear_selection();ctx->leaf=0;
    }
    s_shelf_cache_valid = false;
    if (s_view == SHELF) s_scan_pending = true;
}
// 控件编号仅用于保持按下与抬起命中同一个目标。/ IDs pair a press with release on the same control.
static int control_at(app_ctx_t* ctx, uint16_t x, uint16_t y, EpdRect* rect) {
    if(s_view==SHELF && s_shelf_selecting)return -1;
    if (s_view==SHELF && (book_shelf_categories_menu_is_open(&s_shelf_categories) || ui_rect_hit(shelf_category_title_rect(),x,y))) return -1;
    if (s_view == BULK) return bulk_control_at(ctx, x, y, rect);
    if (s_view == MANAGE) {
        *rect = manage_back_rect();
        if (ui_rect_hit(*rect, x, y)) return 711;
    }
    if (s_view == SEARCH) {
        for (int i = 0; i < 45; ++i) { *rect = search_rect(i); if (ui_rect_hit(*rect, x, y)) return 500 + i; }
        return -1;
    }
    if (s_view == MANAGE) {
        if (!s_clear_confirm && !s_file_removed) {
            *rect = (EpdRect){UI_MARGIN, manage_panel().y + manage_panel().height - 258, ui_content_width(), 58};
            if (ui_rect_hit(*rect, x, y)) return 407;
            *rect = (EpdRect){UI_MARGIN, manage_panel().y + manage_panel().height - 190, ui_content_width(), 68};
            if (ui_rect_hit(*rect, x, y)) return 404;
        }
        int count = s_clear_confirm || s_file_removed ? 2 : 4;
        for (int i = 0; i < count; ++i) {
            *rect = manage_rect(i, count);
            if (ui_rect_hit(*rect, x, y)) return s_clear_confirm ? 300 + i : s_file_removed && i == 1 ? 403 : 400 + i;
        }
        return -1;
    }
    if (s_clear_confirm) {
        for (int i = 0; i < 2; ++i) {
            *rect = ui_row_rect(i, 2, 610, UI_BTN_H);
            if (ui_rect_hit(*rect, x, y)) return 300 + i;
        }
        return -1;
    }
    if (s_view == READING) {
        if (s_reader_panel == READER_PANEL_TOOLS) {
            for (int i = 0; i < BOOK_TOOL_COUNT; ++i) {
                *rect = tool_rect(i);
                if (ui_rect_hit(*rect, x, y)) return 200 + i;
            }
            if (!s_chapter_scrubber_open) {
                for (int i = 0; i < 2; ++i) {
                    *rect = reader_chapter_jump_rect(i);
                    if (reader_chapter_jump_available(i) && ui_rect_hit(*rect, x, y)) return 210 + i;
                }
            }
        }
        return -1;
    }
    if (s_view != SHELF) for (int i = 0; i < 3; ++i) {
        *rect = ui_bar_rect(i, 3);
        if (ui_rect_hit(*rect, x, y)) return 100 + i;
    }
    if (s_view == SHELF && ui_rect_hit(shelf_manage_rect(), x, y)) { *rect = shelf_manage_rect(); return 114; }
    if (s_view == SHELF && ui_rect_hit(shelf_import_rect(), x, y)) { *rect = shelf_import_rect(); return 115; }
    if (s_view == SHELF && !s_shelf_selecting) {
        *rect = shelf_header_action_rect(2);
        if (ui_rect_hit(*rect, x, y)) return 120;
    }
    if (s_view == SHELF) {
        for (int i = UI_PAGER_FIRST; i <= UI_PAGER_LAST; ++i) {
            if (i != UI_PAGER_PREVIOUS && i != UI_PAGER_NEXT) continue;
            *rect = shelf_page_arrow_rect(i == UI_PAGER_PREVIOUS ? -1 : 1);
            if (ui_rect_hit(*rect, x, y)) return 116 + i;
        }
    }
    if (s_message[0] && !((s_view == SHELF || s_view == BULK) && s_visible_count)) return -1;
    int rows = s_view == BULK ? BOOK_BULK_ROWS : shelf_rows();
    int count = s_visible_count;
    for (int row = 0; row < rows && ctx->leaf * rows + row < count; ++row) {
        *rect = row_rect(row);
        if (ui_rect_hit(*rect, x, y)) return row;
    }
    return -1;
}
static app_redraw_t paint_control(app_ctx_t* ctx, EpdRect rect) {
    if(s_view==SHELF)for(int i=UI_PAGER_FIRST;i<=UI_PAGER_LAST;++i){
        if(i!=UI_PAGER_PREVIOUS&&i!=UI_PAGER_NEXT)continue;
        EpdRect r=shelf_page_arrow_rect(i==UI_PAGER_PREVIOUS?-1:1);
        if(!memcmp(&rect,&r,sizeof(r)))return shelf_key_paint(ctx);
    }
    if (s_view == SHELF && app_settings_shelf_style() == 5) {
        for (int row = 0; row < shelf_rows(); ++row) {
            EpdRect target = row_rect(row);
            if (memcmp(&rect, &target, sizeof(rect))) continue;
            s_area = paint_list_cover_feedback(ctx, row);
            s_mode = app_settings_main_fast_refresh() ? MODE_DU : MODE_GL16;
            s_shelf_feedback_pending = true;
            return APP_REDRAW_AREA;
        }
    }
    if (s_view == SHELF && app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD) {
        for (int row = 0; row < UI_NOTEPAD_ROWS; ++row) {
            const EpdRect target = row_rect(row);
            const int i = ctx->leaf * UI_NOTEPAD_ROWS + row;
            if (i >= s_visible_count || memcmp(&rect, &target, sizeof(rect))) continue;
            if (!s_shelf_selecting) return APP_REDRAW_NONE;
            const shelf_entry_t *item = &s_shelf[i];
            const bool fast = app_settings_main_fast_refresh();
            draw_notepad_row(ctx->fb, row, item, fast);
            s_area = target;
            s_mode = fast ? MODE_DU : MODE_GL16;
            s_shelf_feedback_pending = true;
            return APP_REDRAW_AREA;
        }
    }
    // 小按钮反馈只重画按钮，不重新绘制全部封面；其余装饰沿用原绘制路径。
    // Repaint small header buttons alone rather than every cover; other decorations retain their path.
    if(s_view==SHELF)for(int action=0;action<(s_shelf_selecting?2:3);++action){
        EpdRect target=action==0?shelf_manage_rect():action==1?shelf_import_rect():shelf_header_action_rect(action);
        if(memcmp(&rect,&target,sizeof(rect)))continue;
        draw_shelf_header_button(ctx->fb,rect,action);
        if(!s_shelf_selecting && ui_header_bg_active()) ui_header_bg_apply(ctx->fb,rect,NULL);
        s_area=rect;
        s_mode=(!s_shelf_selecting && ui_header_bg_active()) ? MODE_GL16 : MODE_DU;
        s_shelf_feedback_pending=true;
        return APP_REDRAW_AREA;
    }
    render(ctx,ctx->fb);
    s_mode = MODE_DU;
    s_shelf_feedback_pending = false;
    if (s_view == SHELF) {
        for (int row = 0; row < shelf_rows(); ++row) {
            EpdRect target = row_rect(row);
            if (rect.x != target.x || rect.y != target.y ||
                rect.width != target.width || rect.height != target.height) continue;
            // 覆盖抽出前后的并集，释放或取消时也擦净上方的旧封面。
            // Refresh both book positions so release or cancellation clears the lifted edge.
            rect.y -= SHELF_BOOK_LIFT_PX;
            rect.height += SHELF_BOOK_LIFT_PX;
            s_mode = MODE_GL16;
            s_shelf_feedback_pending = true;
            break;
        }
    }
    s_area = rect;
    return APP_REDRAW_AREA;
}
static app_redraw_t press_control(app_ctx_t *ctx, int control, EpdRect rect) {
    // 普通便签行在抬起确认后才画笔迹，按下、滑出或取消时无需补刷。
    // Normal notepad entries only draw ink on a confirmed tap; press, drag-out and cancel need no repaint.
    if (s_view == SHELF && !s_shelf_selecting && app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD &&
        control >= 0 && control < UI_NOTEPAD_ROWS) control = -1;
    // 管理书架行、分页箭头与确认外部收起区抬起即提交，不额外画按下态以避免双次刷新。
    // Manage-shelf rows, pager buttons and outside confirm dismiss commit directly on tap without a press repaint.
    if (s_view == BULK && ((control >= 0 && control < BOOK_BULK_ROWS) || control == 602 ||
                           (control >= 120 && control <= 123))) control = -1;
    s_pressed_control = control;
    return control >= 0 ? paint_control(ctx, rect) : APP_REDRAW_NONE;
}

// 阅读正文手势归入 8 个固定方向（4 正向 + 4 斜向），正方向按 2:1 斜率吸附；与顶部下拉快捷菜单对称。
// Classify reader swipes into 8 fixed directions (4 cardinal + 4 diagonal) with a 2:1 cardinal snap zone.
static bool reader_swipe_vector_dir(const ui_gesture_event_t *ev, bool allow_cancel, e0470_turn_dir_t *out) {
    if (!ev) return false;
    const bool swipe = ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R ||
                       ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D;
    const int32_t dx = (int32_t)ev->x - (int32_t)ev->x0;
    const int32_t dy = (int32_t)ev->y - (int32_t)ev->y0;
    const int32_t ax = dx < 0 ? -dx : dx;
    const int32_t ay = dy < 0 ? -dy : dy;
    if (!swipe) {
        if (!allow_cancel || ev->type != UI_GESTURE_CANCEL) return false;
        // 识别器在 45° 等距或二维位移达标但单轴略短的对角滑上返回 CANCEL，阅读正文补认斜向。
        // Recover exact-45° and Euclidean-length diagonal swipes that the shared recognizer cancels.
        if (ax >= 2 * ay || ay >= 2 * ax) return false;
        if ((int64_t)dx * dx + (int64_t)dy * dy < (int64_t)UI_SWIPE_MIN_PX * UI_SWIPE_MIN_PX) return false;
    }
    e0470_turn_dir_t dir;
    if (!ax && !ay) {
        dir = ev->type == UI_GESTURE_SWIPE_L ? E0470_TURN_RTL
            : ev->type == UI_GESTURE_SWIPE_R ? E0470_TURN_LTR
            : ev->type == UI_GESTURE_SWIPE_U ? E0470_TURN_BTT : E0470_TURN_TTB;
    } else if (ax >= 2 * ay) {
        dir = dx < 0 ? E0470_TURN_RTL : E0470_TURN_LTR;
    } else if (ay >= 2 * ax) {
        dir = dy < 0 ? E0470_TURN_BTT : E0470_TURN_TTB;
    } else {
        if (dx < 0) dir = dy < 0 ? E0470_TURN_BR_TL : E0470_TURN_TR_BL;
        else dir = dy < 0 ? E0470_TURN_BL_TR : E0470_TURN_TL_BR;
    }
    if (out) *out = dir;
    return true;
}

// 从屏幕底部120px纯垂直上滑呼出工具栏；斜滑（如右下角往左上角）优先走翻页。
// Open tools on a pure vertical swipe up from the bottom 120px; corner diagonals turn pages instead.
static bool reader_tools_swipe(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    e0470_turn_dir_t swipe_dir;
    if (s_view != READING || !s_text || s_reader_panel != READER_PANEL_NONE ||
        s_clear_confirm || s_landscape_notice_open || s_scan_pending || ctx->consumed ||
        ev->type != UI_GESTURE_SWIPE_U ||
        !reader_swipe_vector_dir(ev, false, &swipe_dir) || swipe_dir != E0470_TURN_BTT ||
        ev->x0 >= READER_WIDTH || ev->y0 < READER_HEIGHT - 120 || ev->y0 >= READER_HEIGHT) return false;
    s_pressed_control = s_reader_slider = -1;
    s_reader_panel = READER_PANEL_TOOLS;
    s_reader_tools_toggle = true;
    s_stats_activity_ms = ctx->now_ms;
    ctx->user_activity = true;
    invalidate_prep();
    return true;
}
// 所有阅读翻页模式均支持八向滑动：斜向按水平分量判定前后页，非仅滑动模式在竖排正文下反转水平/斜向。
// All reading turn modes accept 8-direction swipes; diagonals follow horizontal intent and mirror in vertical text outside swipe-only mode.
static int reader_swipe_turn_for_dir(e0470_turn_dir_t swipe_dir, app_reader_tap_mode_t mode) {
    int direction = 0;
    bool horizontal = false;
    switch (swipe_dir) {
        case E0470_TURN_RTL:
        case E0470_TURN_BR_TL:
        case E0470_TURN_TR_BL:
            direction = 1;
            horizontal = true;
            break;
        case E0470_TURN_LTR:
        case E0470_TURN_BL_TR:
        case E0470_TURN_TL_BR:
            direction = -1;
            horizontal = true;
            break;
        case E0470_TURN_BTT:
            direction = 1;
            break;
        case E0470_TURN_TTB:
            direction = -1;
            break;
        default:
            return 0;
    }
    if (horizontal && mode != APP_READER_TAP_SWIPE && app_settings_book_vertical()) direction = -direction;
    return direction;
}

static app_redraw_t reader_style_scroll_present(app_ctx_t *ctx,EpdRect dirty) {
    render(ctx,ctx->fb);
    s_area=dirty;
    s_mode=MODE_GL16;
    return APP_REDRAW_AREA;
}

static app_redraw_t title_style_scroll_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev) {
    EpdRect dirty;
    return reader_style_heading_scroll(ev,&dirty)?reader_style_scroll_present(ctx,dirty):APP_REDRAW_NONE;
}

static reader_selection_ui_t s_selection_ui = {
    .selection = &s_dictionary_selection, .dictionary = &s_dictionary_view, .result = &s_dictionary_result,
    .menu = &s_highlight_menu, .highlight_id = &s_highlight_active_id, .rehighlight = &s_highlight_rehighlight_mode,
    .feedback = &s_dictionary_feedback_pending, .notice_until = &s_dictionary_notice_until,
};

static void dictionary_cancel(void) { reader_selection_ui_cancel(&s_selection_ui); }
static app_redraw_t dictionary_dismiss(void) {
    dictionary_cancel();
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static bool dictionary_long_drag(app_ctx_t *ctx) {
    (void)ctx;
    return s_view == READING && s_text && !s_toolbar && !s_clear_confirm && !s_landscape_notice_open;
}
static void dictionary_invalidate_locked(void) { lock_draw(); invalidate_prep(); unlock_draw(); }
static void dictionary_page_notice(const char *message,int64_t until) {
    copy_text(s_reader_notice,sizeof(s_reader_notice),message);
    s_reader_notice_until = until;
}
static bool dictionary_selection_stale(void) {
    return usb_storage_active() || !reader_font_layout_matches(&s_font_layout);
}
static bool dictionary_highlights_loaded(void) { return reader_annotations_view()!=NULL; }
static uint32_t dictionary_highlight_hit(uint16_t chapter,uint32_t byte,uint32_t *start,uint32_t *end) {
    return reader_annotations_hit(&s_reader_session,chapter,byte,start,end);
}
static bool dictionary_highlight_range(uint32_t id,uint32_t *start,uint32_t *end) {
    return reader_annotations_range(&s_reader_session,id,start,end);
}
static bool dictionary_highlight_change(uint32_t id,uint32_t start,uint32_t end,uint32_t *saved) {
    return reader_annotations_change(&s_reader_session,id,start,end,saved);
}
static const reader_selection_ui_hooks_t s_selection_hooks = {
    .render = render, .invalidate = invalidate_prep, .invalidate_locked = dictionary_invalidate_locked,
    .copy_text = copy_text, .notice = dictionary_page_notice, .card_book = highlight_card_book,
    .highlights_loaded = dictionary_highlights_loaded, .highlights_load = highlights_snapshot_load,
    .hit = dictionary_highlight_hit, .has_note = reader_annotations_has_note, .range = dictionary_highlight_range,
    .change = dictionary_highlight_change, .remove_failed = reader_annotations_remove_failed, .note = highlight_note_begin,
    .edit_query = dict_edit_begin,
};

// 词典弹窗内改词后重新查询。/ Re-run the lookup after editing the headword in the dictionary sheet.
static void dictionary_query_replace(const char *next) {
    reader_selection_ui_set_query(&s_selection_ui, &s_selection_hooks, next);
    invalidate_prep();
}

static reader_selection_ui_frame_t dictionary_frame(void) {
    return (reader_selection_ui_frame_t){
        .text = s_text, .len = s_text_len, .page = s_reader_session.position.page, .chapter = s_reader_session.position.chapter,
        .width = READER_WIDTH, .height = READER_HEIGHT, .reading = s_view == READING,
        .blocked = s_toolbar || s_reader_panel != READER_PANEL_NONE || s_clear_confirm || s_landscape_notice_open, .presented = s_dictionary_presented,
        .stale = dictionary_selection_stale,
    };
}
static app_redraw_t dictionary_gesture(app_ctx_t *ctx,const ui_gesture_event_t *ev,bool *handled) {
    if (s_view != READING || !s_text) return APP_REDRAW_NONE;
    reader_selection_ui_frame_t frame = dictionary_frame();
    app_redraw_t redraw = reader_selection_ui_gesture(&s_selection_ui,&frame,&s_selection_hooks,ctx,ev,handled,&s_area);
    if (redraw == APP_REDRAW_AREA) s_mode = MODE_DU;
    return redraw;
}
static app_redraw_t dictionary_tick(app_ctx_t *ctx) {
    if (s_view != READING || !s_text) return APP_REDRAW_NONE;
    reader_selection_ui_frame_t frame = dictionary_frame();
    return reader_selection_ui_tick(&s_selection_ui,&frame,&s_selection_hooks,ctx);
}

/* ---- 划线模式 / Sweep highlight mode ---- */
#define SWEEP_TURN_EDGE_PX 56
#define SWEEP_TURN_DELAY_MS 700
#define SWEEP_PREVIEW_MS 140
#define SWEEP_DRAG_SLOP_PX 12 // 小于该位移视为轻点，不产生划线 / Below this displacement a contact is a tap, not a stroke
#define SWEEP_ACTIVE_NOTICE "划线模式：滑动选择文字后保存或取消"
#define SWEEP_NOTICE_MS 1000 // 开启提示短时自动消失，触摸即清，不要求用户多点一次 / Auto-dismiss the mode hint

// 命中当前页最近字格，给出章节字节区间；无可用字格返回 false。
// Hit the nearest glyph on the current page and return its chapter byte span.
static bool sweep_hit_span(int x, int y, uint32_t *start, uint32_t *end) {
    size_t count = 0;
    const book_layout_glyph_t *g = s_text ? book_layout_glyphs(s_reader_session.position.page, &count) : NULL;
    if (!g || !count) return false;
    uint32_t gs = 0, ge = 0;
    if (!reader_selection_hit_span(g, count, x, y, true, &gs, &ge)) return false;
    if (ge > s_text_len) ge = (uint32_t)s_text_len;
    if (ge <= gs) return false;
    if (start) *start = gs;
    if (end) *end = ge;
    return true;
}

// 按字节区间在当前页重建划线预览选区；返回可见预览是否变化。
// Rebuild the preview selection for the current page from the byte range; reports whether it changed.
static bool sweep_preview_sync(uint32_t start, uint32_t end) {
    const reader_selection_t old = s_sweep_selection;
    reader_selection_cancel(&s_sweep_selection);
    size_t count = 0;
    const book_layout_glyph_t *g = s_text ? book_layout_glyphs(s_reader_session.position.page, &count) : NULL;
    if (s_text && g && count && start < end &&
        !reader_selection_select_range(&s_sweep_selection, s_text, s_text_len, g, count,
            s_reader_session.position.page, book_layout_generation(), start, end))
        reader_selection_cancel(&s_sweep_selection);
    return old.active != s_sweep_selection.active ||
        (old.active && (old.page != s_sweep_selection.page || old.generation != s_sweep_selection.generation ||
                        old.anchor != s_sweep_selection.anchor || old.focus != s_sweep_selection.focus));
}

// 清掉所有划线模式状态（不弹提示）；供任何退出路径复用。
// Drop every sweep-mode state without a notice; shared by all exit paths.
static void sweep_clear_state(void) {
    reader_sweep_reset(&s_sweep);
    reader_selection_cancel(&s_sweep_selection);
    s_sweep_confirm = false;
    s_sweep_sel_start = s_sweep_sel_end = 0;
    s_sweep_moved = false;
    invalidate_prep();
}

static void sweep_disarm(void) {
    sweep_clear_state();
}

// 取消弹窗并退出划线模式（点“取消”、返回键或电源键取消都走这里）。
// Cancel the dialog and leave sweep mode (the Cancel button, Back or power-cancel all land here).
static app_redraw_t sweep_cancel_confirm(app_ctx_t *ctx) {
    if (!s_sweep_confirm) return APP_REDRAW_NONE;
    sweep_clear_state();
    copy_text(s_reader_notice, sizeof(s_reader_notice), "已取消划线");
    s_reader_notice_until = ctx->now_ms + 1600;
    return APP_REDRAW_PAGE;
}

// 保存待确认的划线区间后自动退出划线模式；不弹查词或写注释菜单。
// Save the pending range and leave sweep mode automatically; no dictionary or note menu follows.
static app_redraw_t sweep_confirm_save(app_ctx_t *ctx) {
    const uint32_t start = s_sweep_sel_start, end = s_sweep_sel_end;
    sweep_clear_state();
    if (!highlight_card_book()) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "当前书籍不支持划线");
        s_reader_notice_until = ctx->now_ms + 2200;
        return APP_REDRAW_PAGE;
    }
    if (!dictionary_highlights_loaded()) highlights_snapshot_load();
    uint32_t new_id = 0;
    if (!reader_annotations_change(&s_reader_session, 0, start, end, &new_id) || !new_id) {
        copy_text(s_reader_notice, sizeof(s_reader_notice), "保存划线失败，请检查 TF 卡");
        s_reader_notice_until = ctx->now_ms + 2200;
        return APP_REDRAW_PAGE;
    }
    s_highlight_active_id = 0;
    copy_text(s_reader_notice, sizeof(s_reader_notice), "已保存划线");
    s_reader_notice_until = ctx->now_ms + 1600;
    return APP_REDRAW_PAGE;
}

static app_redraw_t sweep_set_active(app_ctx_t *ctx, bool on) {
    if (on) {
        if (s_view != READING || !s_text) return APP_REDRAW_NONE;
        dictionary_cancel();
        s_highlight_menu = (ui_reader_highlight_menu_t){0};
        s_highlight_active_id = 0;
        s_highlight_rehighlight_mode = false;
        reader_selection_cancel(&s_sweep_selection);
        s_sweep_confirm = false;
        s_sweep_sel_start = s_sweep_sel_end = 0;
        s_sweep_moved = false;
        reader_sweep_reset(&s_sweep);
        (void)reader_sweep_toggle(&s_sweep);
        copy_text(s_reader_notice, sizeof(s_reader_notice), SWEEP_ACTIVE_NOTICE);
    } else {
        sweep_clear_state();
        copy_text(s_reader_notice, sizeof(s_reader_notice), "已退出划线模式");
    }
    s_reader_notice_until = ctx->now_ms + SWEEP_NOTICE_MS;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

// 抬手结算：按是否跨段扩成整句或整段，并弹出确认框。
// Release settlement: expand to whole sentences or paragraphs (by whether it crosses a line break), then open the confirm dialog.
static app_redraw_t sweep_finish_stroke(app_ctx_t *ctx) {
    (void)ctx;
    if (s_sweep.end <= s_sweep.start) {
        // 没有实际滑动（轻点）：只结束本次划线，保持划线模式。
        // No real drag (a tap): end this stroke and stay in sweep mode.
        reader_selection_cancel(&s_sweep_selection);
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    bool paragraph = false;
    for (uint32_t i = s_sweep.start; i < s_sweep.end && i < s_text_len; ++i)
        if (s_text[i] == '\n' || s_text[i] == '\r') { paragraph = true; break; }
    uint32_t start = 0, end = 0;
    if (!reader_sweep_resolved(&s_sweep, s_text, s_text_len, paragraph, &start, &end)) {
        reader_selection_cancel(&s_sweep_selection);
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    s_sweep_sel_start = start;
    s_sweep_sel_end = end;
    s_sweep_confirm = true;
    s_highlight_menu = (ui_reader_highlight_menu_t){0};
    (void)sweep_preview_sync(start, end);
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t sweep_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev, bool *handled) {
    *handled = false;
    if (s_view != READING || !s_text) return APP_REDRAW_NONE;
    if (s_sweep_confirm) {
        *handled = true;
        if (ev->type != UI_GESTURE_TAP) return APP_REDRAW_NONE;
        if (ui_rect_hit(sweep_confirm_button(true), ev->x0, ev->y0)) return sweep_confirm_save(ctx);
        if (ui_rect_hit(sweep_confirm_button(false), ev->x0, ev->y0)) return sweep_cancel_confirm(ctx);
        // 点按弹窗外等同取消，并自动退出划线模式。/ Outside taps cancel and also leave sweep mode.
        return sweep_cancel_confirm(ctx);
    }
    if (!s_sweep.active) return APP_REDRAW_NONE;
    *handled = true;
    // 用户一开始滑动就收起开启提示，避免遮挡正文或要求额外点按。
    // Dismiss the mode hint as soon as the user starts interacting.
    if (!strcmp(s_reader_notice, SWEEP_ACTIVE_NOTICE)) {
        s_reader_notice[0] = 0;
        s_reader_notice_until = 0;
    }
    switch (ev->type) {
        case UI_GESTURE_PRESS: {
            uint32_t gs = 0, ge = 0;
            reader_selection_cancel(&s_sweep_selection);
            if (!sweep_hit_span(ev->x0, ev->y0, &gs, &ge)) return APP_REDRAW_NONE;
            reader_sweep_begin(&s_sweep, (uint16_t)s_reader_session.position.chapter, gs, ge);
            s_sweep_x0 = ev->x0;
            s_sweep_y0 = ev->y0;
            s_sweep_moved = false;
            s_sweep_turn_ms = ctx->now_ms + SWEEP_TURN_DELAY_MS;
            s_sweep_preview_ms = ctx->now_ms;
            (void)sweep_preview_sync(s_sweep.start, s_sweep.end);
            // 不能返回 PAGE：推屏会取消已捕获的拖动手势；预览由下一次 tick 刷出。
            // Never return PAGE here: presenting would cancel the captured drag; the tick paints the preview.
            return APP_REDRAW_NONE;
        }
        case UI_GESTURE_MOVE:
            // 逐帧跟手在 sweep_tick 里按触摸坐标更新（捕获手势只在横向位移时发 MOVE）。
            // Tracking happens in sweep_tick from touch coordinates (a captured gesture emits MOVE only on horizontal motion).
            return APP_REDRAW_NONE;
        case UI_GESTURE_RELEASE: {
            if (!s_sweep.dragging) return APP_REDRAW_NONE;
            int dx = (int)ev->x - (int)ev->x0, dy = (int)ev->y - (int)ev->y0;
            if (dx < 0) dx = -dx;
            if (dy < 0) dy = -dy;
            // 轻点（没有滑动）只结束本次接触并清掉预览，不弹确认框，保持划线模式。
            // A tap (no drag) only ends the contact and clears the preview, keeping sweep mode with no dialog.
            if (!s_sweep_moved && dx + dy < SWEEP_DRAG_SLOP_PX) {
                reader_sweep_end(&s_sweep);
                reader_selection_cancel(&s_sweep_selection);
                invalidate_prep();
                return APP_REDRAW_PAGE;
            }
            if ((uint16_t)s_reader_session.position.chapter == s_sweep.chapter) {
                uint32_t gs = 0, ge = 0;
                if (sweep_hit_span(ev->x, ev->y, &gs, &ge))
                    reader_sweep_update(&s_sweep, s_sweep.chapter, gs, ge);
            }
            reader_sweep_end(&s_sweep);
            return sweep_finish_stroke(ctx);
        }
        case UI_GESTURE_CANCEL:
            reader_sweep_end(&s_sweep);
            reader_selection_cancel(&s_sweep_selection);
            invalidate_prep();
            return APP_REDRAW_PAGE;
        default:
            return APP_REDRAW_NONE;
    }
}

// 拖动中不能用 PAGE/FULL 推屏：推屏会取消已捕获的手势；改用正文区域刷新（同翻页绘制路径）。
// Never present PAGE/FULL during a captured drag (it cancels the gesture); refresh the body area via the turn paint path.
static app_redraw_t sweep_present_body(app_ctx_t *ctx) {
    return paint_reading(ctx, MODE_GL16);
}

// 拖动跟手与边缘跨页自动翻页：捕获手势期间每个 tick 读取触摸坐标。
// Drag tracking and edge cross-page auto-turn: read touch coordinates every tick during a captured stroke.
static app_redraw_t sweep_tick(app_ctx_t *ctx) {
    if (s_view != READING || !s_text || s_open_error[0] || s_clear_confirm || s_landscape_notice_open)
        return APP_REDRAW_NONE;
    if (s_sweep_confirm) return APP_REDRAW_NONE;
    if (!s_sweep.active) return APP_REDRAW_NONE;
    if (!s_sweep.dragging) {
        if (s_sweep_selection.active) {
            reader_selection_cancel(&s_sweep_selection);
            return sweep_present_body(ctx);
        }
        return APP_REDRAW_NONE;
    }
    const app_touch_t *touch = ctx->touch;
    if (!touch || !touch->touched) return APP_REDRAW_NONE;
    const int tx = touch->x, ty = touch->y;
    if (!s_sweep_moved) {
        int dx = tx - s_sweep_x0, dy = ty - s_sweep_y0;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        if (dx + dy >= SWEEP_DRAG_SLOP_PX) s_sweep_moved = true;
    }
    uint32_t gs = 0, ge = 0;
    if (sweep_hit_span(tx, ty, &gs, &ge))
        reader_sweep_update(&s_sweep, (uint16_t)s_reader_session.position.chapter, gs, ge);
    // 边缘自动翻页：只在当前章内跨页，节流触发；必须是真实滑动而非按住边缘。
    // Edge auto-turn: cross pages only within the current chapter, throttled, and only after a real drag starts.
    const EpdRect area = reader_area();
    int dir = 0;
    if (ty >= area.y + area.height - SWEEP_TURN_EDGE_PX) dir = 1;
    else if (ty <= area.y + SWEEP_TURN_EDGE_PX) dir = -1;
    if (s_sweep_moved && dir && ctx->now_ms >= s_sweep_turn_ms) {
        const size_t page = s_reader_session.position.page;
        const uint16_t chapter = (uint16_t)s_reader_session.position.chapter;
        const bool can = dir > 0 ? page + 1 < book_layout_page_count() : page > 0;
        s_sweep_turn_ms = ctx->now_ms + SWEEP_TURN_DELAY_MS;
        if (can) {
            reader_selection_cancel(&s_sweep_selection);
            (void)turn_page(ctx, dir);
            if (s_view != READING || !s_text) {
                sweep_disarm();
                return APP_REDRAW_PAGE;
            }
            if ((uint16_t)s_reader_session.position.chapter == chapter &&
                sweep_hit_span(tx, ty, &gs, &ge))
                reader_sweep_update(&s_sweep, s_sweep.chapter, gs, ge);
            (void)sweep_preview_sync(s_sweep.start, s_sweep.end);
            return sweep_present_body(ctx);
        }
    }
    if (ctx->now_ms - s_sweep_preview_ms >= SWEEP_PREVIEW_MS) {
        s_sweep_preview_ms = ctx->now_ms;
        if (sweep_preview_sync(s_sweep.start, s_sweep.end)) return sweep_present_body(ctx);
    }
    return APP_REDRAW_NONE;
}

static app_redraw_t shelf_initials_paint_control(app_ctx_t *ctx, int control) {
    if (control < 0 || control >= UI_SHELF_INITIALS_CONTROL_COUNT) return APP_REDRAW_NONE;
    const ui_shelf_initials_view_t view = shelf_initials_view();
    lock_draw();
    ui_text_set_system_scale(true);
    ui_shelf_initials_draw_control(ctx->fb, &view, control);
    ui_text_set_system_scale(false);
    unlock_draw();
    s_area = ui_shelf_initials_control_rect(control);
    s_mode = MODE_DU;
    s_shelf_feedback_pending = true;
    return APP_REDRAW_AREA;
}
static app_redraw_t shelf_initials_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    const ui_shelf_initials_view_t view = shelf_initials_view();
    const bool in_sheet = ev->y0 >= UI_SHELF_INITIALS_TOP;
    if (ev->type == UI_GESTURE_PRESS) {
        if (!in_sheet) return APP_REDRAW_NONE;
        int ctrl = ui_shelf_initials_hit(ev->x0, ev->y0);
        if (ctrl != UI_SHELF_INITIALS_NONE && ui_shelf_initials_control_enabled(&view, ctrl)) {
            s_initials_pressed = ctrl;
            return shelf_initials_paint_control(ctx, ctrl);
        }
        return APP_REDRAW_NONE;
    }
    int prev_pressed = s_initials_pressed;
    s_initials_pressed = UI_SHELF_INITIALS_NONE;
    if (in_sheet) {
        if (ev->type == UI_GESTURE_SWIPE_D) {
            shelf_initials_close();
            return APP_REDRAW_PAGE;
        }
        if (ev->type == UI_GESTURE_TAP) {
            int start = ui_shelf_initials_hit(ev->x0, ev->y0);
            int end = ui_shelf_initials_hit(ev->x, ev->y);
            if (start != UI_SHELF_INITIALS_NONE && start == end && ui_shelf_initials_control_enabled(&view, start)) {
                app_redraw_t redraw = shelf_initials_apply_control(ctx, start);
                if (redraw != APP_REDRAW_NONE) return redraw;
            }
        }
        return prev_pressed != UI_SHELF_INITIALS_NONE ? shelf_initials_paint_control(ctx, prev_pressed) : APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
        if (s_view == SHELF) return shelf_turn_page(ctx, ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D) {
        if (s_view == BULK) return bulk_turn_page(ctx, ev->type == UI_GESTURE_SWIPE_U ? 1 : -1);
        if (s_view == SHELF && s_shelf_selecting) return shelf_turn_page(ctx, ev->type == UI_GESTURE_SWIPE_U ? 1 : -1);
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_LONG_PRESS) {
        if (s_view == SHELF && ui_rect_hit(shelf_manage_rect(), ev->x0, ev->y0)) {
            search_begin();
            return APP_REDRAW_PAGE;
        }
        if (s_view == BULK && ui_rect_hit(bulk_top_rect(0), ev->x0, ev->y0)) {
            search_begin();
            return APP_REDRAW_PAGE;
        }
        if (s_view == SHELF && !s_shelf_selecting && !s_clear_confirm) {
            int rows = shelf_rows();
            for (int row = 0; row < rows && ctx->leaf * rows + row < s_visible_count; ++row) {
                EpdRect r = row_rect(row);
                if (r.y < UI_SHELF_INITIALS_TOP && ui_rect_hit(r, ev->x0, ev->y0)) {
                    shelf_initials_close();
                    s_managed = s_shelf[ctx->leaf * rows + row];
                    s_view = MANAGE;
                    s_clear_confirm = false;
                    s_delete_confirm = s_file_removed = s_managed.removed;
                    copy_text(s_manage_message, sizeof(s_manage_message), s_file_removed ? "文件已删除，进度清理失败，请重试" : "");
                    return APP_REDRAW_PAGE;
                }
            }
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type != UI_GESTURE_TAP || s_scan_pending) {
        return prev_pressed != UI_SHELF_INITIALS_NONE ? shelf_initials_paint_control(ctx, prev_pressed) : APP_REDRAW_NONE;
    }
    if (s_view == SHELF) {
        if (ui_rect_hit(shelf_manage_rect(), ev->x0, ev->y0)) {
            shelf_initials_close();
            return APP_REDRAW_PAGE;
        }
        if (!s_shelf_selecting && ui_rect_hit(shelf_category_title_rect(), ev->x0, ev->y0)) {
            shelf_initials_close();
            return shelf_category_gesture(ctx, ev);
        }
        if (s_shelf_selecting && ui_rect_hit(book_selection_rect(BOOK_SELECTION_FILTER), ev->x0, ev->y0)) {
            shelf_initials_close();
            return shelf_category_gesture(ctx, ev);
        }
        if (ui_rect_hit(shelf_import_rect(), ev->x0, ev->y0) ||
            (!s_shelf_selecting && ui_rect_hit(shelf_header_action_rect(2), ev->x0, ev->y0))) {
            shelf_initials_close();
            return action_at(ctx, ev->x0, ev->y0);
        }
        int rows = shelf_rows();
        for (int row = 0; row < rows && ctx->leaf * rows + row < s_visible_count; ++row) {
            EpdRect r = row_rect(row);
            if (r.y >= UI_SHELF_INITIALS_TOP || !ui_rect_hit(r, ev->x0, ev->y0)) continue;
            int i = ctx->leaf * rows + row;
            if (s_shelf_selecting) {
                if (s_shelf[i].category_id == BOOK_FOLDER_EXTERNAL) return APP_REDRAW_NONE;
                toggle_selection(i);
                return APP_REDRAW_PAGE;
            }
            shelf_initials_close();
            shelf_category_remember(ctx);
            if (s_shelf[i].removed) {
                s_managed = s_shelf[i]; s_view = MANAGE; s_file_removed = s_delete_confirm = true; s_clear_confirm = false;
                copy_text(s_manage_message, sizeof(s_manage_message), "文件已删除，进度清理失败，请重试");
            } else {
                play_notepad_title_ink(ctx, row);
                open_book(ctx, s_shelf[i].path);
            }
            return APP_REDRAW_PAGE;
        }
        shelf_initials_close();
        return APP_REDRAW_PAGE;
    }
    if (s_view == BULK) {
        if (ui_rect_hit(bulk_top_rect(0), ev->x0, ev->y0)) {
            shelf_initials_close();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(bulk_back_rect(), ev->x0, ev->y0)) return bulk_finish(ctx);
        for (int row = 0; row < BOOK_BULK_ROWS && ctx->leaf * BOOK_BULK_ROWS + row < s_visible_count; ++row) {
            EpdRect r = row_rect(row);
            if (r.y >= UI_SHELF_INITIALS_TOP || !ui_rect_hit(r, ev->x0, ev->y0)) continue;
            toggle_selection(ctx->leaf * BOOK_BULK_ROWS + row);
            s_batch_message[0] = 0;
            return APP_REDRAW_PAGE;
        }
        shelf_initials_close();
        return APP_REDRAW_PAGE;
    }
    shelf_initials_close();
    return APP_REDRAW_PAGE;
}

static app_redraw_t gesture_event(app_ctx_t* ctx, const ui_gesture_event_t* ev) {
    if (s_view == OPENING) {
        return ev->type == UI_GESTURE_TAP && ui_rect_hit(open_error_button(), ev->x0, ev->y0)
            ? reader_open_cancel(ctx) : APP_REDRAW_NONE;
    }
    if (s_reader_slider >= 0 || ev->type == UI_GESTURE_PRESS) {
        bool handled;
        const app_redraw_t redraw = reader_slider_gesture(ctx, ev, &handled);
        if (handled) {
            if (ev->type == UI_GESTURE_PRESS) cancel_auto_resume();
            else s_stats_activity_ms = ctx->now_ms;
            reader_motion_touch(ctx->now_ms);
            return redraw;
        }
    }
    if (s_chapter_scrubber_dragging || ev->type == UI_GESTURE_PRESS) {
        bool handled;
        const app_redraw_t redraw = reader_chapter_scrubber_gesture(ctx, ev, &handled);
        if (handled) {
            if (ev->type == UI_GESTURE_PRESS) cancel_auto_resume();
            else s_stats_activity_ms = ctx->now_ms;
            reader_motion_touch(ctx->now_ms);
            return redraw;
        }
    }
    if (s_open_error[0]) return open_error_gesture(ev);
    if (s_view == READING && s_landscape_notice_open) return reader_landscape_notice_gesture(ctx, ev);
    if (s_view == READING && (s_sweep_confirm || s_sweep.active)) {
        bool sweep_handled = false;
        const app_redraw_t sweep = sweep_gesture(ctx, ev, &sweep_handled);
        if (sweep_handled) return sweep;
    }
    if (ev->type == UI_GESTURE_PRESS || ev->type == UI_GESTURE_TAP) cancel_auto_resume();
    bool dictionary_handled = false;
    app_redraw_t dictionary = dictionary_gesture(ctx, ev, &dictionary_handled);
    if (dictionary_handled) return dictionary;
    if (s_view == CATEGORIES) return category_gesture(ctx, ev);
    if ((s_view == SHELF || s_view == BULK) && s_initials_open && !s_batch_confirm && !s_clear_confirm)
        return shelf_initials_gesture(ctx, ev);
    if(s_view==SHELF && s_shelf_selecting) {
        if(ev->type==UI_GESTURE_LONG_PRESS && ui_rect_hit(shelf_manage_rect(),ev->x0,ev->y0)){
            search_begin();
            return APP_REDRAW_PAGE;
        }
        if(ev->type==UI_GESTURE_TAP){
            if(book_shelf_categories_menu_is_open(&s_shelf_categories) || ui_rect_hit(book_selection_rect(BOOK_SELECTION_FILTER),ev->x0,ev->y0))return shelf_category_gesture(ctx,ev);
            return action_at(ctx,ev->x0,ev->y0);
        }
        if(ev->type==UI_GESTURE_SWIPE_L || ev->type==UI_GESTURE_SWIPE_U)return shelf_turn_page(ctx,1);
        if(ev->type==UI_GESTURE_SWIPE_R || ev->type==UI_GESTURE_SWIPE_D)return shelf_turn_page(ctx,-1);
        return APP_REDRAW_NONE;
    }
    bool indent_handled=false;
    app_redraw_t indent_redraw=reader_indent_gesture(ctx,ev,&indent_handled);
    if(indent_handled)return indent_redraw;
    if (s_view==SHELF && (book_shelf_categories_menu_is_open(&s_shelf_categories) || ui_rect_hit(shelf_category_title_rect(),ev->x0,ev->y0)))
        return shelf_category_gesture(ctx,ev);
    if (s_view == READING && s_reader_panel == READER_PANEL_TITLE_STYLE) {
        // TAP 留给 action_at 选样式；只在这里接住纵向移动与手势收尾。
        // TAP stays with action_at for picking a style; only vertical motion and gesture ends land here.
        if (ev->type == UI_GESTURE_PRESS) {
            s_pressed_control = -1;
            reader_style_heading_release();
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_CANCEL) { reader_style_heading_release(); return APP_REDRAW_NONE; }
        if (ev->type == UI_GESTURE_MOVE || ev->type == UI_GESTURE_SWIPE_U ||
            ev->type == UI_GESTURE_SWIPE_D)
            return title_style_scroll_gesture(ctx, ev);
    }
    if (s_view == READING && (s_reader_panel == READER_PANEL_KEY_SETTINGS ||
                              s_reader_panel == READER_PANEL_CHROME_SETTINGS)) {
        // 单屏不滚动，滑动不能触发选项。/ Swipes must not activate options on fixed sheets.
        if (ev->type != UI_GESTURE_TAP) { s_pressed_control = -1; return APP_REDRAW_NONE; }
    }
    if (s_view == READING && s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) {
        if (ev->type != UI_GESTURE_LONG_PRESS && ev->type != UI_GESTURE_TAP) s_pressed_control = -1;
        return reader_presets_dispatch(ctx, reader_presets_gesture(ev));
    }
    if (reader_tools_swipe(ctx, ev)) return APP_REDRAW_PAGE;
    bool input_feedback = false;
    if (s_view == SEARCH || s_view == EDIT || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME || s_view == DICT_EDIT) {
        if (ev->type == UI_GESTURE_PRESS) {
            if (ui_keyboard_press(ev->x0, ev->y0, 560, ctx->now_ms))
                return s_view == HIGHLIGHT_NOTE ? highlight_note_paint(ctx, false)
                     : s_view == PRESET_RENAME ? preset_rename_paint(ctx, false)
                     : s_view == DICT_EDIT ? dict_edit_paint(ctx, false)
                     : editor_paint(ctx, false);
            return APP_REDRAW_NONE;
        }
        input_feedback = ev->type != UI_GESTURE_LONG_PRESS && ui_keyboard_release();
    }
    if (s_view == DICT_EDIT) {
        if (ev->type == UI_GESTURE_TAP) return dict_edit_action(ctx, ev->x0, ev->y0);
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            if (!ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1) && !input_feedback) return APP_REDRAW_NONE;
            return dict_edit_paint(ctx, false);
        }
        return input_feedback ? dict_edit_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_view == PRESET_RENAME) {
        if (ev->type == UI_GESTURE_TAP) return preset_rename_action(ctx, ev->x0, ev->y0);
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            if (!ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1) && !input_feedback) return APP_REDRAW_NONE;
            return preset_rename_paint(ctx, false);
        }
        return input_feedback ? preset_rename_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_view == HIGHLIGHT_NOTE) {
        if (ev->type == UI_GESTURE_TAP) return highlight_note_action(ctx, ev->x0, ev->y0);
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            if (!ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1) && !input_feedback) return APP_REDRAW_NONE;
            return highlight_note_paint(ctx, false);
        }
        return input_feedback ? highlight_note_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_view == SEARCH) {
        if (ev->type == UI_GESTURE_TAP) return action_at(ctx, ev->x0, ev->y0);
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            if (!ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1) && !input_feedback) return APP_REDRAW_NONE;
            return editor_paint(ctx, false);
        }
        return input_feedback ? editor_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_view == TOC) {
        if (s_toc_jump_open) {
            if (ev->type == UI_GESTURE_PRESS &&
                book_toc_jump_hit(ev->x0, ev->y0) == BOOK_TOC_JUMP_TRACK) {
                s_toc_jump_drag = true;
                s_toc_jump_preview_painted = false;
                s_toc_jump_shown = s_toc_jump_percent;
                s_toc_jump_percent = book_toc_jump_percent(ev->x0);
                s_toc_jump_next_preview_ms = 0;
                return APP_REDRAW_NONE;
            }
            if (s_toc_jump_drag && ev->type == UI_GESTURE_MOVE) {
                s_toc_jump_percent = book_toc_jump_percent(ev->x);
                return APP_REDRAW_NONE;
            }
            if (s_toc_jump_drag && ev->type != UI_GESTURE_PRESS) {
                const bool painted = s_toc_jump_preview_painted;
                s_toc_jump_drag = false;
                s_toc_jump_preview_painted = false;
                if (ev->type == UI_GESTURE_CANCEL) {
                    if (!painted && s_toc_jump_shown == s_toc_jump_percent) return APP_REDRAW_NONE;
                    s_toc_jump_percent = s_toc_jump_shown;
                    toc_jump_update_preview();
                    return toc_jump_feedback(ctx, TOC_JUMP_REFRESH_SETTLE);
                }
                s_toc_jump_percent = book_toc_jump_percent(ev->x);
                s_toc_jump_shown = s_toc_jump_percent;
                toc_jump_update_preview();
                return toc_jump_feedback(ctx, TOC_JUMP_REFRESH_SETTLE);
            }
            if (ev->type == UI_GESTURE_TAP) return action_at(ctx, ev->x0, ev->y0);
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_TAP) {
            int start = toc_hit_at(ctx, ev->x0, ev->y0);
            int end = toc_hit_at(ctx, ev->x, ev->y);
            if (start != -1 && start == end) return action_at(ctx, ev->x0, ev->y0);
        }
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R) {
            return toc_switch_tab(ctx, (int)s_toc_tab + (ev->type == UI_GESTURE_SWIPE_L ? 1 : -1));
        }
        if (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D) {
            if (toc_page_step(ctx, ev->type == UI_GESTURE_SWIPE_U ? 1 : -1))
                return toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76});
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == EDIT) {
        if (ev->type == UI_GESTURE_TAP) return editor_action(ctx, ev->x0, ev->y0);
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R)
            return (ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1) || input_feedback) ? editor_paint(ctx, false) : APP_REDRAW_NONE;
        return input_feedback ? editor_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_view == SHELF && !s_shelf_selecting && !s_initials_open && shelf_filter_active() &&
        ev->type == UI_GESTURE_TAP && !s_scan_pending) {
        if (ui_rect_hit(shelf_filter_clear_rect(), ev->x0, ev->y0)) {
            shelf_initials_clear(ctx);
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(shelf_filter_pill_rect(), ev->x0, ev->y0)) {
            if (s_initials[0]) shelf_initials_open(ctx);
            else search_begin();
            return APP_REDRAW_PAGE;
        }
    }
    if (s_view == SHELF && ev->type == UI_GESTURE_TAP && ui_nav_hit(ev->x0, ev->y0) >= 0) {
        ui_nav_request(ctx, ui_nav_hit(ev->x0, ev->y0));
        return APP_REDRAW_NONE;
    }
    if (s_view == READING && ev->type != UI_GESTURE_PRESS) s_stats_activity_ms = ctx->now_ms;
    // 触摸全程压制晃动翻页，抬手后留一个短窗口吸收点按与翻页回弹。
    // Suppress shake turns throughout touch; keep a short post-release window to absorb taps and turn rebounds.
    if (s_view == READING) reader_motion_touch(ctx->now_ms);
    if (s_view == READING && s_reader_panel == READER_PANEL_BACKGROUND) {
        if (ev->type == UI_GESTURE_PRESS) return APP_REDRAW_NONE;
        if (ev->type == UI_GESTURE_TAP) {
            if (ev->y0 < UI_READER_BG_SHEET_TOP) {
                ui_reader_bg_sheet_close();
                s_reader_panel = READER_PANEL_NONE;
                invalidate_prep();
                return APP_REDRAW_PAGE;
            }
            if (ui_rect_hit(reader_sheet_back_rect(UI_READER_BG_SHEET_TOP), ev->x0, ev->y0)) {
                ui_reader_bg_sheet_close();
                s_reader_panel = READER_PANEL_MORE;
                invalidate_prep();
                return APP_REDRAW_PAGE;
            }
        }
        bool bg_changed = false;
        app_redraw_t res = ui_reader_bg_sheet_gesture(ev, &bg_changed);
        if (bg_changed) reader_background_changed();
        return res;
    }
    if (s_view == READING && s_reader_panel == READER_PANEL_FONT_PICKER &&
        (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D)) {
        return reader_font_picker_turn(ev->type == UI_GESTURE_SWIPE_U)
            ? APP_REDRAW_AREA : APP_REDRAW_NONE;
    }
    EpdRect start_rect = {0}, end_rect = {0};
    int start = control_at(ctx, ev->x0, ev->y0, &start_rect);
    int end = control_at(ctx, ev->x, ev->y, &end_rect);
    if (ev->type == UI_GESTURE_PRESS) return press_control(ctx, start, start_rect);
    bool decorated = s_pressed_control >= 0;
    s_pressed_control = -1;
    if (ev->type == UI_GESTURE_LONG_PRESS && start == end) {
        if ((s_view == SHELF && start == 114) || (s_view == BULK && !s_batch_confirm && start == 718)) {
            search_begin();
            return APP_REDRAW_PAGE;
        }
        if (s_view == SHELF && start >= 0 && start < shelf_rows() && !s_clear_confirm) {
            s_managed = s_shelf[ctx->leaf * shelf_rows() + start];
            s_view = MANAGE;
            s_clear_confirm = false;
            s_delete_confirm = s_file_removed = s_managed.removed;
            copy_text(s_manage_message, sizeof(s_manage_message), s_file_removed ? "文件已删除，进度清理失败，请重试" : "");
            return APP_REDRAW_PAGE;
        }

    }
    if (ev->type == UI_GESTURE_TAP && !s_scan_pending) {
        if (start >= 0 && start == end) {
            // 列表先完成回弹，才释放封面缓存并开书；没有人为等待或整页预刷新。
            // Settle a list bounce before opening frees artwork, without a delay or whole-page pre-refresh.
            if (decorated && s_view == SHELF && app_settings_shelf_style() == 5 && start < shelf_rows())
                (void)present(ctx, paint_control(ctx, start_rect));
            app_redraw_t result = action_at(ctx, ev->x0, ev->y0);
            if (ctx->request_app || ctx->request_menu || ctx->request_return) return result;
            return result != APP_REDRAW_NONE ? result : paint_control(ctx, start_rect);
        }
        if (start < 0 && end < 0 && s_view == READING && !s_clear_confirm)
            return action_at(ctx, ev->x0, ev->y0);
    }
    if (!s_clear_confirm && !s_scan_pending) {
        if (s_view == READING && (!s_toolbar || (s_reader_panel == READER_PANEL_TOOLS && ev->y0 < READER_BAR_TOP &&
                !ui_rect_hit(reader_chapter_float_rect(), ev->x0, ev->y0)))) {
            const app_reader_tap_mode_t tap_mode = app_settings_reader_tap_mode();
            const int swipe_y = (tap_mode == APP_READER_TAP_GRID || tap_mode == APP_READER_TAP_SWIPE)
                ? book_reader_grid_tap_y_in_area(body_rect(), reader_area(), ev->y0) : ev->y0;
            if (book_reader_tap_x(body_rect(), READER_WIDTH, ev->x0, swipe_y) >= 0) {
                const bool allow_diag = !s_toolbar && ctx->released && !ctx->consumed &&
                    ctx->touch && ctx->touch->count <= 1 && ctx->now_ms >= 0;
                e0470_turn_dir_t swipe_dir;
                if (reader_swipe_vector_dir(ev, allow_diag, &swipe_dir)) {
                    int direction = reader_swipe_turn_for_dir(swipe_dir, tap_mode);
                    if (direction) {
                        ctx->user_activity = true;
                        app_redraw_t redraw = turn_page(ctx, direction);
                        if (s_water_turn_pending) s_water_turn_dir = swipe_dir;
                        return redraw;
                    }
                }
            }
        } else if (s_view == SHELF && (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R)) {
            app_redraw_t result = shelf_turn_page(ctx, ev->type == UI_GESTURE_SWIPE_L ? 1 : -1);
            if (result != APP_REDRAW_NONE) return result;
        } else if ((s_view == BULK && !s_batch_confirm) &&
                   (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D)) {
            return bulk_turn_page(ctx, ev->type == UI_GESTURE_SWIPE_U ? 1 : -1);
        }
    }
    return decorated ? paint_control(ctx, start_rect) : APP_REDRAW_NONE;
}
// 只有 NONE↔TOOLS 是纯开关；从设置卡片切过来会整张换掉，必须保留整页差分。
// Only NONE↔TOOLS is a pure toggle; switching in from a settings sheet replaces a whole
// card and must keep the page-wide differential.
static void toggle_reader_tools_panel(void) {
    const bool pure = s_reader_panel == READER_PANEL_NONE || s_reader_panel == READER_PANEL_TOOLS;
    if (s_reader_panel == READER_PANEL_BACKGROUND) ui_reader_bg_sheet_close();
    reader_chapter_scrubber_reset();
    s_reader_panel = s_reader_panel == READER_PANEL_TOOLS ? READER_PANEL_NONE : READER_PANEL_TOOLS;
    if (pure) s_reader_tools_toggle = true;
}
static app_redraw_t reader_key_action(app_ctx_t *ctx, app_reader_key_action_t action) {
    // 划线模式绑定键：在正文上进入/退出划线模式；弹窗打开时视为取消并退出。
    // Highlight-mode binding: toggles sweep mode on the reader body; with the dialog open it cancels and exits.
    if (action == APP_READER_KEY_HIGHLIGHT) {
        if (s_sweep_confirm) {
            ctx->user_activity = true;
            s_stats_activity_ms = ctx->now_ms;
            return sweep_cancel_confirm(ctx);
        }
        if (s_sweep.active) {
            ctx->user_activity = true;
            s_stats_activity_ms = ctx->now_ms;
            return sweep_set_active(ctx, false);
        }
        const bool blocked = s_scan_pending || s_clear_confirm || s_landscape_notice_open;
        if (!blocked && s_view == READING && s_text && s_reader_panel == READER_PANEL_NONE && !s_toolbar) {
            if (s_dictionary_selection.active) (void)dictionary_dismiss();
            ctx->user_activity = true;
            s_stats_activity_ms = ctx->now_ms;
            return sweep_set_active(ctx, true);
        }
        return APP_REDRAW_NONE;
    }
    // 其他按键/遥控动作一律先退出划线模式，避免模式锁住后续面板与翻页交互。
    // Any other key/remote action first leaves sweep mode so it never locks later panels or turns.
    if (s_sweep.active) sweep_disarm();
    if (action == APP_READER_KEY_TOUCH) return reader_toggle_touch(ctx);
    if (action == APP_READER_KEY_SCREENSHOT) {
        (void)app_screenshot_capture(ctx);
        return APP_REDRAW_NONE;
    }
    if (s_dictionary_selection.active) return dictionary_dismiss();
    switch (action) {
        case APP_READER_KEY_PREV: case APP_READER_KEY_NEXT:
            s_stats_activity_ms = ctx->now_ms;
            return turn_page(ctx, action == APP_READER_KEY_PREV ? -1 : 1);
        case APP_READER_KEY_PREV_CHAPTER: case APP_READER_KEY_NEXT_CHAPTER:
            if (!app_book_reader_body_visible()) return APP_REDRAW_NONE;
            return reader_jump_chapter(ctx, action == APP_READER_KEY_PREV_CHAPTER ? -1 : 1);
        case APP_READER_KEY_BACK: return book_edge_back(ctx).redraw;
        case APP_READER_KEY_HOME: return reader_return(ctx);
        case APP_READER_KEY_REFRESH: return reader_manual_refresh(ctx);
#if MOGO_READER_NIGHT_27
        case APP_READER_KEY_NIGHT:
            if (!app_book_reader_body_visible() || !reader_night_switch_visible()) return APP_REDRAW_NONE;
            return reader_night_toggle(ctx);
#endif
        case APP_READER_KEY_FRONTLIGHT: {
            // 前光开关只驱动灯，不重画正文；无前光的板保持不操作。
            // The frontlight toggle only drives the light without repainting the body; boards
            // without one stay a no-op.
            if (!frontlight_ready()) return APP_REDRAW_NONE;
            const bool on = !app_settings_frontlight_on();
            app_settings_set_frontlight_on(on);
            (void)frontlight_apply(on, app_settings_frontlight_brightness(), app_settings_frontlight_cct());
            return APP_REDRAW_NONE;
        }
        case APP_READER_KEY_SHAKE:
            app_settings_set_reader_shake_turn(!app_settings_reader_shake_turn());
            return APP_REDRAW_NONE;
        case APP_READER_KEY_TOOLS:
            s_reader_slider = -1;
            toggle_reader_tools_panel();
            invalidate_prep();
            return APP_REDRAW_PAGE;
        default: return APP_REDRAW_NONE;
    }
}
static app_redraw_t shelf_back_level(app_ctx_t *ctx) {
    if (s_view == CATEGORIES) return category_back(ctx);
    if (s_view == EDIT) { ui_keyboard_end(); free(s_editor_cover); s_editor_cover = NULL; s_view = MANAGE; return APP_REDRAW_PAGE; }
    if (s_view == HIGHLIGHT_NOTE) { ui_keyboard_end(); set_reader_view(s_text ? READING : SHELF); return APP_REDRAW_PAGE; }
    if (s_view == PRESET_RENAME) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        s_reader_panel = s_text ? READER_PANEL_TYPOGRAPHY_PRESETS : READER_PANEL_NONE;
        return APP_REDRAW_PAGE;
    }
    if (s_view == DICT_EDIT) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        return APP_REDRAW_PAGE;
    }
    if (s_view == SEARCH) { search_finish(ctx, false); return APP_REDRAW_PAGE; }
    if (s_batch_confirm) { s_batch_confirm = false; return APP_REDRAW_PAGE; }
    if (s_view == MANAGE || s_view == BULK) {
        if (s_view == BULK) return bulk_finish(ctx);
        s_view = SHELF; return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t on_key(app_ctx_t* ctx, int key) {
    if (s_view == OPENING) return key == UI_KEY_1 || key == UI_KEY_2 ? reader_open_cancel(ctx) : APP_REDRAW_NONE;
    if (s_open_error[0]) return key == UI_KEY_1 || key == UI_KEY_2 ? dismiss_open_error() : APP_REDRAW_NONE;
    cancel_auto_resume();
    if (s_view == READING && s_landscape_notice_open) {
        if (key == UI_KEY_1 || key == UI_KEY_2 || key == UI_KEY_3) {
            app_reader_key_action_t act = app_settings_reader_key_action(key == UI_KEY_1 ? 0 : key == UI_KEY_2 ? 1 : 2);
            if (act == APP_READER_KEY_TOUCH) return reader_toggle_touch(ctx);
        }
        return key == UI_KEY_2 ? reader_landscape_notice_dismiss(ctx, true) : APP_REDRAW_NONE;
    }
    if (s_dictionary_selection.active) return dictionary_dismiss();
    reader_indent_hold_cancel();
    s_pressed_control = -1;
    if (s_view == CATEGORIES) {
        if (key == UI_KEY_2) { category_reset(); ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
        return category_back(ctx);
    }
    if (s_view == TOC && s_toc_jump_open) {
        if (key == UI_KEY_2) {
            s_toc_jump_open = s_toc_jump_drag = false;
            return toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76});
        }
        if (key == UI_KEY_1 || key == UI_KEY_3) {
            s_toc_jump_percent += key == UI_KEY_1 ? -5 : 5;
            if (s_toc_jump_percent < 0) s_toc_jump_percent = 0;
            if (s_toc_jump_percent > 100) s_toc_jump_percent = 100;
            s_toc_jump_shown = s_toc_jump_percent;
            toc_jump_update_preview();
            return toc_jump_feedback(ctx, TOC_JUMP_REFRESH_DIFF);
        }
        return APP_REDRAW_NONE;
    }
    if ((s_view == SHELF || s_view == BULK) && s_initials_open) {
        shelf_initials_close();
        return APP_REDRAW_PAGE;
    }
    if (s_view != READING && s_view != TOC) {
        if (key == UI_KEY_2) { ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
        if (s_view != SHELF) return shelf_back_level(ctx);
        if (s_view == SHELF) { ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
    }
    // 注释弹层和点按一致：任意键只收起弹层，不顺手翻页或换面板。
    // The note sheet behaves like a tap: any key only dismisses it, without also turning or
    // switching panels.
    if (s_view == READING && s_reader_panel == READER_PANEL_NOTE) {
#ifdef ESP_PLATFORM
        reader_close_rich_note();
#endif
        s_reader_panel = READER_PANEL_NONE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_scan_pending || s_clear_confirm) return APP_REDRAW_NONE;
    if (s_view == READING && (key == UI_KEY_1 || key == UI_KEY_2 || key == UI_KEY_3)) {
        return reader_key_action(ctx, app_settings_reader_key_action(key - UI_KEY_1));
    }
    if (key == UI_KEY_2) {
        if (s_view == BULK) s_view = SHELF;
        else if (s_view == SHELF) { ui_nav_request(ctx, 3); return APP_REDRAW_NONE; }
        else if (s_view == READING) {
            s_reader_slider = -1;
            toggle_reader_tools_panel();
            invalidate_prep();
        } else if (s_view == TOC) {
            if (toc_unwind_local())
                return toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76});
            set_reader_view(s_text ? READING : SHELF);
            s_reader_panel = READER_PANEL_NONE;
        } else {
            ui_nav_request(ctx, 0);
            return APP_REDRAW_NONE;
        }
        return APP_REDRAW_PAGE;
    }
    if (key != UI_KEY_1 && key != UI_KEY_3) return APP_REDRAW_NONE;
    int dir = key == UI_KEY_1 ? -1 : 1;
    if (s_view == READING) { s_stats_activity_ms = ctx->now_ms; return turn_page(ctx, dir); }
    if (s_view == TOC) {
        return toc_page_step(ctx, dir)
            ? toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76})
            : APP_REDRAW_NONE;
    }
    int next = ctx->leaf + dir;
    if (next < 0 || next >= leaves()) return APP_REDRAW_NONE;
    ctx->leaf = next;
    return APP_REDRAW_PAGE;
}
bool app_book_power_short_turns_page(void) {
    return s_view == READING && s_text && !s_clear_confirm && !s_landscape_notice_open &&
        !s_dictionary_selection.active && !s_sweep.active && !s_sweep_confirm &&
        app_settings_reader_power_turn();
}

static app_redraw_t on_power_short(app_ctx_t* ctx) {
    if (s_sweep_confirm) return sweep_cancel_confirm(ctx);
    if (s_dictionary_selection.active) { dictionary_cancel(); return APP_REDRAW_NONE; }
    if (!app_book_power_short_turns_page()) return APP_REDRAW_NONE;
    s_stats_activity_ms = ctx->now_ms;
    app_redraw_t result = turn_page(ctx, 1);
    return result == APP_REDRAW_NONE ? APP_REDRAW_DONE : result;
}
static app_redraw_t on_key_long(app_ctx_t* ctx, int key) {
    if (s_view == OPENING) return APP_REDRAW_NONE;
    if (s_open_error[0]) return APP_REDRAW_NONE;
    cancel_auto_resume();
    if (s_view == READING && s_landscape_notice_open) {
        if (key == UI_KEY_2 && app_settings_reader_hold_action() == APP_READER_KEY_TOUCH)
            return reader_toggle_touch(ctx);
        return APP_REDRAW_NONE;
    }
    if (s_sweep_confirm) return sweep_cancel_confirm(ctx);
    if (s_dictionary_selection.active) return dictionary_dismiss();
    reader_indent_hold_cancel();
    if (key != UI_KEY_2) return APP_REDRAW_NONE;
    if (s_view == TOC && toc_unwind_local()) {
        return toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76});
    }
    if ((s_view == SHELF || s_view == BULK) && s_initials_open) {
        shelf_initials_close();
        return APP_REDRAW_PAGE;
    }
    if (s_view != READING && s_view != TOC) { ui_nav_request(ctx, 0); return APP_REDRAW_NONE; }
    if (s_view == READING) {
        return reader_key_action(ctx, app_settings_reader_hold_action());
    }
    s_message[0] = 0;
    set_reader_view(s_text ? READING : SHELF);
    s_reader_panel = READER_PANEL_NONE;
    return APP_REDRAW_PAGE;
}
static bool menu_handle_enabled(app_ctx_t* ctx) {
    (void)ctx;
    // 图书所有视图只使用产品导航，旧菜单不能抢占右侧分页按钮。
    // All book views use product navigation; the legacy menu must never steal the right pager.
    return false;
}
static uint16_t reader_short_tap_slop(const app_ctx_t *ctx) {
    (void)ctx;
    return app_book_reader_body_visible() && app_settings_reader_tap_mode() != APP_READER_TAP_SWIPE ? 40 : 0;
}
static bool share_top_edge_tap(const app_ctx_t *ctx) {
    (void)ctx;
    return app_book_reader_body_visible() && !s_chrome_visible[0] &&
        app_settings_reader_tap_mode() == APP_READER_TAP_GRID;
}
static bool screen_touch_disabled(app_ctx_t *ctx) {
    (void)ctx;
    return s_view == READING && app_settings_reader_touch_disabled();
}
// 仅在阅读插图页保留非黑等灰保护；阅读背景正文（内置方格/点阵与自定义图片）关闭面板或
// 快捷栏时走完整归一，避免覆盖区（13 拍推黑）与未覆盖区（背景表 9 拍推黑）字边深浅割裂。
// Hold non-black equal pairs only on book illustration pages; reading-background text pages
// (built-in Grid/Dots and custom photos) run full normalization on close so covered (13-push)
// and uncovered (9-push bg-table) antialiased glyph edges stay uniform.
static bool normalize_hold_gray(app_ctx_t* ctx) {
    (void)ctx;
    return s_view == READING && s_text && !s_dictionary_view.open &&
        book_layout_page_image_count(s_reader_session.position.page) > 0;
}
static app_redraw_t shelf_turn_page(app_ctx_t *ctx, int direction) {
    int next = ctx->leaf + direction;
    if (s_view != SHELF || s_scan_pending || s_clear_confirm || next == ctx->leaf || next < 0 || next >= leaves())
        return APP_REDRAW_NONE;
    ctx->leaf = next;
    shelf_category_remember(ctx);
    book_shelf_categories_menu_close(&s_shelf_categories);
    s_shelf_page_pending = true;
    s_pressed_control = -1;
    prepare_covers(ctx);
    render(ctx, ctx->fb);
    s_area = (EpdRect){0, 176, UI_LOCK_WIDTH, 912};
    s_mode = MODE_GL16;
    return APP_REDRAW_AREA;
}

static app_redraw_t shelf_key_tick(app_ctx_t *ctx) {
    if(s_view!=SHELF || ctx->request_app){
        s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
        return APP_REDRAW_NONE;
    }
    if(!s_shelf_key_mode || !s_shelf_key_pressed || ctx->now_ms<s_shelf_key_until || ctx->consumed)
        return APP_REDRAW_NONE;
    int dir=(s_shelf_key_delta>0)-(s_shelf_key_delta<0);
    if(dir)s_shelf_key_delta-=dir;
    s_shelf_key_pressed=0;
    app_redraw_t redraw=dir?shelf_turn_page(ctx,dir):APP_REDRAW_NONE;
    if(s_shelf_key_delta){s_shelf_key_pressed=s_shelf_key_delta<0?-1:1;s_shelf_key_until=ctx->now_ms+35;}
    return redraw==APP_REDRAW_NONE?shelf_key_paint(ctx):redraw;
}

// 接收主循环派发的蓝牙动作：书架与正文执行翻页，正文同时处理返回、手动全刷和前光开关。
// Apply loop-dispatched BLE actions: shelf and reader turn pages; reader also handles Back, manual refresh and frontlight.
app_redraw_t app_book_remote_action(app_ctx_t *ctx, app_reader_key_action_t action) {
    if (s_view == OPENING) return action == APP_READER_KEY_BACK ? reader_open_cancel(ctx) : APP_REDRAW_NONE;
    if (s_open_error[0]) return APP_REDRAW_NONE;
    if (s_view == SHELF && (action == APP_READER_KEY_PREV || action == APP_READER_KEY_NEXT))
        return shelf_turn_page(ctx, action == APP_READER_KEY_PREV ? -1 : 1);
    const bool blocked = s_scan_pending || s_clear_confirm || s_landscape_notice_open;
    return s_view == READING && reader_controller_remote_allowed(action, blocked) ?
        reader_key_action(ctx, action) : APP_REDRAW_NONE;
}
static app_redraw_t reader_volume_tick(app_ctx_t *ctx) {
    bool locked_reader = s_view == READING && app_settings_reader_touch_disabled() && !s_landscape_notice_open;
    const bool enabled=app_settings_reader_volume_turn() &&
        (locked_reader || app_book_reader_body_visible() || s_dictionary_selection.active);
    int dir=reader_volume_poll(ctx->now_ms,enabled,enabled && app_settings_reader_volume_reverse());
    if (!dir) return APP_REDRAW_NONE;
    s_stats_activity_ms=ctx->now_ms;
    return turn_page(ctx,dir);
}
bool app_book_reader_keys_active(void) { return s_view == READING; }

app_redraw_t app_book_key_gesture(app_ctx_t *ctx, unsigned key, app_key_gesture_t gesture) {
    if (!app_book_reader_keys_active() || s_open_error[0]) return APP_REDRAW_NONE;
    const bool blocked = s_scan_pending || s_clear_confirm || s_landscape_notice_open;
    // 确认弹窗打开时只接受返回/取消，其余按键不穿透到翻页或面板；取消后自动退出划线模式。
    // While the confirm dialog is open only Back stops it; other keys never fall through to turns or panels.
    if (s_sweep_confirm) {
        ctx->user_activity = true;
        s_stats_activity_ms = ctx->now_ms;
        const app_reader_key_action_t confirm_action = app_settings_key_binding(key, gesture);
        if (confirm_action == APP_READER_KEY_BACK || confirm_action == APP_READER_KEY_HOME ||
            (key == UI_KEY_2 && gesture == APP_KEY_SINGLE))
            return sweep_cancel_confirm(ctx);
        return APP_REDRAW_NONE;
    }
    const app_reader_key_action_t action = app_settings_key_binding(key, gesture);
    ctx->user_activity = true;
    s_stats_activity_ms = ctx->now_ms;
    // 上键在正文隐藏时保持原有忽略规则，但“划线模式”必须能从工具栏/面板外随时进入。
    // The Up key keeps its hidden-body ignore rule, except the Highlight binding which must be reachable anytime.
    const bool up_hidden = key == APP_KEY_UP && !app_settings_reader_touch_disabled() &&
        !app_book_reader_body_visible() && !s_dictionary_selection.active &&
        action != APP_READER_KEY_HIGHLIGHT;
    switch (reader_controller_key_route(key, gesture, action, blocked, up_hidden)) {
        case READER_KEY_PHYSICAL_TAP: return on_key(ctx, key);
        case READER_KEY_BOUND_ACTION: reader_indent_hold_cancel(); break;
        case READER_KEY_BYPASS: break;
        default: return APP_REDRAW_NONE;
    }
    return reader_key_action(ctx, action);
}
static app_redraw_t reader_shake_tick(app_ctx_t *ctx) {
    reader_motion_action_t action=reader_motion_poll((reader_motion_input_t){
        .sensor=ctx->acc,.now_ms=ctx->now_ms,.orientation_retry_ms=s_orientation_retry_ms,
        .screen=display_orientation_get(),.touched=ctx->touch && ctx->touch->touched,
        .visible=!s_sweep.active && !s_sweep_confirm &&
            (app_book_reader_body_visible() || (s_view==READING && s_text && s_dictionary_view.open)),
        .dictionary_open=s_dictionary_view.open,.shake=app_settings_reader_shake_turn(),
    },&s_orientation);
    if (action.rotate) {
        if (!reader_orientation_apply(action.orientation)) return APP_REDRAW_NONE;
        s_orientation.locked=s_text?action.orientation:DISPLAY_ORIENTATION_PORTRAIT;
        s_stats_activity_ms=ctx->now_ms;
        return APP_REDRAW_FULL;
    }
    if (!action.turn) return APP_REDRAW_NONE;
    s_stats_activity_ms=ctx->now_ms;
    return turn_page(ctx,action.turn);
}
static app_redraw_t reader_auto_turn_tick(app_ctx_t *ctx) {
    const bool eligible = app_book_reader_body_visible() && !s_dictionary_selection.active &&
        !s_dictionary_view.open && !(ctx->touch && ctx->touch->touched) && s_reader_slider < 0 &&
        !s_sweep.active && !s_sweep_confirm;
    if (!reader_auto_turn_step(&s_auto_turn, ctx->now_ms, app_settings_reader_auto_turn_sec(), eligible))
        return APP_REDRAW_NONE;
    const size_t before_chapter = s_reader_session.position.chapter;
    const size_t before_page = s_reader_session.position.page;
    uint32_t before_slice = UINT32_MAX;
    const bool before_sliced = book_layout_slice_info(&before_slice, NULL, NULL);
    s_stats_activity_ms = ctx->now_ms;
    app_redraw_t redraw = turn_page(ctx, 1);
    uint32_t after_slice = UINT32_MAX;
    const bool after_sliced = book_layout_slice_info(&after_slice, NULL, NULL);
    const bool stayed = s_view == READING && s_text &&
        s_reader_session.position.chapter == before_chapter &&
        s_reader_session.position.page == before_page &&
        before_sliced == after_sliced && (!before_sliced || before_slice == after_slice);
    if (s_view != READING || !s_text) {
        reader_auto_turn_stop();
        return redraw;
    }
    if (stayed && !s_reader_controller.hidden.direction) {
        reader_auto_turn_stop();
        copy_text(s_reader_notice, sizeof(s_reader_notice), "已到末页，自动翻页已停止");
        s_reader_notice_until = ctx->now_ms + 2200;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    return redraw;
}
// 读取状态跟书走，不在 tick 之间保存行号；翻页或重排时重新取可见条目。
// Stage results on books, not row numbers between ticks: paging or sorting changes the visible slice.
static app_redraw_t shelf_author_tick(app_ctx_t *ctx) {
    const book_shelf_layout_t layout = shelf_layout();
    if (layout == BOOK_SHELF_LAYOUT_GRID || s_scan_pending || s_pressed_control >= 0 ||
        book_shelf_categories_menu_is_open(&s_shelf_categories) || s_initials_open ||
        ctx->now_ms < s_shelf_author_retry_ms) return APP_REDRAW_NONE;
    const int count = shelf_rows(), first = ctx->leaf * count;
    unsigned rows = 0;
    bool probed = false;
    for (int r = 0; r < count && first + r < s_visible_count; ++r) {
        shelf_entry_t *item = &s_shelf[first + r];
        if (!item->author_checked) {
            if (probed || usb_storage_active()) return APP_REDRAW_NONE;
            if (item->removed) item->author_checked = true;
            else book_shelf_resolve_author(item, false);
            item->author_pending = true;
            probed = true;
        }
        if (item->author_pending) rows |= 1u << r;
    }
    if (!rows || usb_storage_active()) return APP_REDRAW_NONE;
    lock_draw();
    EpdRect area = {0};
    for (int r = 0; r < count; ++r) {
        if (!(rows & (1u << r))) continue;
        const shelf_entry_t *item = &s_shelf[first + r];
        const EpdRect cell = layout == BOOK_SHELF_LAYOUT_LIST ? draw_list_author(ctx->fb, r, item) :
            ui_notepad_paint_author(ctx->fb, r, s_shelf_selecting, item->author[0] ? item->author : ui_tr("未知"));
        area = ui_rect_union(area, cell);
    }
    unlock_draw();
    s_area = area;
    s_shelf_author_rows = rows;
    return APP_REDRAW_AREA;
}
// 目录借用不把同一个字体当作新布局；故障恢复则强制分页，哪怕快速签名相同。
// A directory borrow does not change an identical layout; recovery repaginates even if the layout key matches.
static bool reader_sync_font_layout(bool force) {
    if (s_view != READING || !s_text || (!force && reader_font_layout_matches(&s_font_layout))) return false;
    const size_t anchor = reader_page_offset(s_reader_session.position.page);
    dictionary_cancel();
    save_progress();
    lock_draw();
    invalidate_prep();
    size_t page;
    const bool ok = reader_reflow_build(anchor, &page);
    if (ok) {
        s_jump_page = s_reader_session.position.page = page;
        s_jump_offset = anchor;
        reader_font_layout_capture(&s_font_layout);
    }
    unlock_draw();
    if (ok) reader_excerpt_reposition();
    else reader_font_layout_failed();
    return true;
}

static void on_font_changed(app_ctx_t *ctx) {
    (void)ctx;
    (void)reader_sync_font_layout(true);
}

static app_redraw_t on_tick(app_ctx_t* ctx) {
    if (s_view == OPENING) return ctx->touch && ctx->touch->touched ? APP_REDRAW_NONE : reader_open_tick(ctx);
    // 回放结束后才画一次最新档位；按住期间不插入后台整页重画。/ Paint only the latest post-replay value; defer incidental page redraws while held.
    if (s_reader_slider >= 0) return reader_slider_tick(ctx);
    if (s_chapter_scrubber_dragging) return reader_chapter_scrubber_tick(ctx);
    if (s_view == TOC && s_toc_jump_open && s_toc_jump_drag) return toc_jump_tick(ctx);
    // 书架空闲时小批搬迁，无需插卡；遇卷满/损坏退避，不阻塞启动或在 render 中写入。
    // Drain small batches while the shelf is idle, even without a card; back off on failure and never migrate in render.
    static int64_t migrate_after;
    if (s_view == SHELF && !s_scan_pending && !ctx->consumed && !usb_storage_active() &&
        !(ctx->touch && ctx->touch->touched) && ctx->now_ms >= migrate_after) {
        size_t moved;
        esp_err_t e = book_progress_migrate(2, &moved);
        migrate_after = e == ESP_OK && moved < 2 ? INT64_MAX : ctx->now_ms + (e == ESP_OK ? 500 : 60000);
    }
    if (s_open_error[0]) {
        // 弹窗期间若 TF 卡刚探测就绪，仍补完书架扫描，避免背景停留在 0 本书。
        // Finish a pending shelf scan behind the open-error modal once TF media becomes ready.
        if (s_view == SHELF && s_scan_pending && ctx->now_ms - s_poll_ms >= 500) {
            s_poll_ms = ctx->now_ms;
            board_sd_info_t info = {0};
            if (board_sd_get_info(&info) == ESP_ERR_NOT_FINISHED) return APP_REDRAW_NONE;
            s_scan_pending = false;
            scan_shelf(ctx);
            return ctx->request_app ? APP_REDRAW_NONE : APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    app_redraw_t dictionary = dictionary_tick(ctx);
    if (dictionary != APP_REDRAW_NONE) return dictionary;
    app_redraw_t sweep = sweep_tick(ctx);
    if (sweep != APP_REDRAW_NONE) return sweep;
    if (s_view == CATEGORIES) return category_tick(ctx);
    app_redraw_t indent=reader_indent_hold_tick(ctx);
    if(indent!=APP_REDRAW_NONE)return indent;
    app_redraw_t keys=shelf_key_tick(ctx);
    if(keys!=APP_REDRAW_NONE || ctx->request_app)return keys;
    // 字体开关留下的重排在这里做：触摸回调的栈太深，一章排下来会把主任务栈顶穿（实测溢出过）。
    // The font switch's re-typeset happens here: the touch callback runs too deep, and laying out a
    // chapter from there overran the main task stack (measured).
    if (s_fonts_reload_pending) {
        reader_apply_book_fonts(ctx);
        return APP_REDRAW_PAGE;
    }
    const int preset_slot = reader_presets_take_apply();
    if (preset_slot >= 0) return apply_reader_preset_now(ctx, preset_slot);
    TD_TIME("ticket", track_ticket_stats(ctx));
    if (s_view == SEARCH || s_view == EDIT || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME || s_view == DICT_EDIT) {
        if (ctx->consumed) return APP_REDRAW_NONE;
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0,
            ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return s_view == HIGHLIGHT_NOTE ? highlight_note_paint(ctx, false)
                 : s_view == PRESET_RENAME ? preset_rename_paint(ctx, false)
                 : s_view == DICT_EDIT ? dict_edit_paint(ctx, false)
                 : editor_paint(ctx, false);
        if (ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return s_view == HIGHLIGHT_NOTE ? highlight_note_paint(ctx, false)
                 : s_view == PRESET_RENAME ? preset_rename_paint(ctx, false)
                 : s_view == DICT_EDIT ? dict_edit_paint(ctx, false)
                 : editor_paint(ctx, false);
        return APP_REDRAW_NONE;
    }
    if (ctx->consumed) return APP_REDRAW_NONE;
    app_redraw_t volume = reader_volume_tick(ctx);
    if (volume != APP_REDRAW_NONE) return volume;
    app_redraw_t shake = reader_shake_tick(ctx);
    if (shake != APP_REDRAW_NONE) return shake;
    app_redraw_t auto_turn = reader_auto_turn_tick(ctx);
    if (auto_turn != APP_REDRAW_NONE) return auto_turn;
    app_redraw_t notice = reader_notice_tick(ctx);
    if (notice != APP_REDRAW_NONE) return notice;
    if (s_view == READING && s_reader_panel == READER_PANEL_BACKGROUND) {
        bool bg_changed = false;
        app_redraw_t bg = ui_reader_bg_sheet_tick(ctx->touch && ctx->touch->touched, &bg_changed);
        if (bg_changed) reader_background_changed();
        if (bg != APP_REDRAW_NONE) return bg;
    }
    const app_redraw_t progress = reader_progress_tick(ctx);
    if (progress != APP_REDRAW_NONE) return progress;
    if (s_requested_resume && s_view == SHELF && !ctx->request_app && !ctx->request_menu && !ctx->request_return &&
        ctx->now_ms >= s_resume_next_ms) {
        if (open_requested_book(ctx)) {
            if (s_view == READING) s_scan_pending = false;
            return APP_REDRAW_PAGE;
        }
        if (s_open_error[0]) return APP_REDRAW_PAGE;
    }
    if (s_scan_pending && ctx->now_ms - s_poll_ms >= 500) {
        s_poll_ms = ctx->now_ms;
        board_sd_info_t info = {0};
        if (board_sd_get_info(&info) == ESP_ERR_NOT_FINISHED) return APP_REDRAW_NONE;
        s_scan_pending = false;
        scan_shelf(ctx);
        if (ctx->request_app) return APP_REDRAW_NONE;
        if (info.mounted && !usb_storage_active()) {
            // 每张已挂载 TF 卡首次进书架时主动迁移旧 NVS 书签，提前释放 NVS 空间。
            // Proactively migrate legacy TF-card bookmarks out of NVS once per mounted card.
            const char *card_id = info.identity[0] ? info.identity : "mounted";
            if (strcmp(s_bookmark_migrated_card, card_id)) {
                copy_text(s_bookmark_migrated_card, sizeof(s_bookmark_migrated_card), card_id);
                (void)book_bookmark_migrate_card_nvs();
            }
        }
        (void)open_requested_book(ctx);
        return APP_REDRAW_PAGE;
    }
    if ((s_view == SHELF || s_view == MANAGE) && !(ctx->touch && ctx->touch->touched)) {
        if (s_view == SHELF && app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD)
            return shelf_author_tick(ctx);
        (void)prepare_cover_batch(ctx, false);
        // 整页准备好再合并推屏；占位页或失败输出不能消费已加载封面的待刷标记。
        // Reveal only a complete cover group; placeholders and failed output cannot consume pending artwork.
        unsigned changed=shelf_cover_reveal_mask();
        if (ctx->request_app) return APP_REDRAW_NONE;
        EpdRect area = {0};
        for (int row = 0; row < shelf_rows(); ++row) {
            if (!(changed & (1u << row))) continue;
            EpdRect r = row_rect(row);
            if (!area.width) area = r;
            else {
                int right = area.x+area.width > r.x+r.width ? area.x+area.width : r.x+r.width;
                int bottom = area.y+area.height > r.y+r.height ? area.y+area.height : r.y+r.height;
                if (r.x < area.x) area.x = r.x;
                if (r.y < area.y) area.y = r.y;
                area.width = right-area.x; area.height = bottom-area.y;
            }
        }
        if (area.width) {
            if (s_view == SHELF && s_initials_open) {
                if (area.y >= UI_SHELF_INITIALS_TOP) area.width = 0;
                else if (area.y + area.height > UI_SHELF_INITIALS_TOP) area.height = UI_SHELF_INITIALS_TOP - area.y;
            }
            if (area.width) {
                render(ctx, ctx->fb);
                s_area = area;
                s_mode = s_view == SHELF && app_settings_main_fast_refresh() ? MODE_DU : MODE_GL16;
                s_shelf_feedback_pending = s_view == SHELF;
                s_cover_batch_present_pending = true;
                book_shelf_covers_presenting(&s_shelf_covers, changed);
                return APP_REDRAW_AREA;
            }
        }
        if (s_view == SHELF && shelf_layout() == BOOK_SHELF_LAYOUT_LIST) {
            app_redraw_t authors = shelf_author_tick(ctx);
            if (authors != APP_REDRAW_NONE) return authors;
        }
    }
    warm_shelf_lock_cover(ctx);
    if (ctx->request_app) return APP_REDRAW_NONE;
    if (reader_sync_font_layout(false)) return APP_REDRAW_PAGE;
    reader_prefetch_idle(ctx);
    return APP_REDRAW_NONE;
}
static void before_lock(app_ctx_t* ctx) {
    reader_auto_turn_stop();
    if (s_view == OPENING) return;
    dictionary_cancel();
    reader_chapter_scrubber_reset();
    if (s_reader_panel == READER_PANEL_BACKGROUND) {
        ui_reader_bg_sheet_close();
        s_reader_panel = READER_PANEL_NONE;
    }
    if (s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) {
        reader_presets_reset_state(false);
    }
    if (s_view == PRESET_RENAME) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        s_reader_panel = READER_PANEL_NONE;
    }
    s_reader_slider = -1;
    if(s_view==CATEGORIES || (s_view==SEARCH&&s_search_parent==CATEGORIES) || s_shelf_selecting){
        ui_keyboard_end();book_category_ui_suspend(&s_category_ui);category_reset();s_view=SHELF;s_shelf_selecting=false;clear_selection();sort_shelf(ctx);shelf_category_restore(ctx);
    }
    reader_indent_hold_cancel();
    // 浅睡会给加速度计配拿起唤醒，醒来由晃动采样重放阅读配置。
    // Light sleep rearms the accelerometer for pickup wake; the shake sampler replays the reading config after wake.
    reader_motion_after_sleep();
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    shelf_category_remember(ctx);
    book_shelf_categories_menu_close(&s_shelf_categories);
    track_ticket_stats_impl(ctx, false);
    // 锁屏前丢弃分行预绘，后续只按当前字体重建。/ Discard idle prefetch before lock; rebuild only with the current face.
    lock_draw();
    invalidate_prep();
    unlock_draw();
    s_stats_last_ms = 0;
    reader_orientation_cancel(&s_orientation);
    on_system_overlay_opts(ctx, false);
    // 出图前仅发布内存快照供票根和封面壁纸读取；慢速落盘推迟到锁屏推屏后由 lock_persist 提交。
    // Publish an in-memory snapshot for ticket/cover lock art; defer slow storage writes to lock_persist after presentation.
    if (s_text && s_reader_session.book.path[0] && book_layout_page_count()) {
        book_ticket_live_t live = {
            .active = true,
            .file_size = s_reader_session.book.file_size,
            .chapter = (uint16_t)s_reader_session.position.chapter,
            .pct = (uint8_t)percent(s_reader_session.position.page),
            .pending_seconds = s_stats_pending_ms / 1000,
            .pending_turns = s_stats_pending_turns,
        };
        copy_text(live.path, sizeof(live.path), s_reader_session.book.path);
        book_ticket_set_live(&live);
    } else {
        book_ticket_set_live(NULL);
    }
}
static void lock_persist(app_ctx_t* ctx) {
    reader_open_finish_pending(ctx, false);
    save_progress();
    // 票根和封面壁纸以当前正在阅读的书为准，不依赖书架最近项是否已同步。
    // Ticket and cover wallpaper follow the current book without waiting for the shelf to sync.
    if (s_text && s_reader_session.book.path[0] &&
        !book_file_path_is_highlight_export(s_reader_session.book.path)) {
        reader_progress_set_last_before_lock(s_reader_session.book.path);
    }
    flush_ticket_stats();
    (void)app_reading_journal_flush();
    book_ticket_set_live(NULL);
}
static display_rect_t area_hint(app_ctx_t* ctx) { (void)ctx; return display_rect_from_epd(s_area); }
static bool main_page_visible(app_ctx_t* ctx) {
    (void)ctx;
    return s_view == SHELF && !s_shelf_selecting && !s_initials_open && !s_clear_confirm && !s_batch_confirm && !s_open_error[0];
}

static app_horizontal_zone_t book_horizontal_zone(app_ctx_t *ctx, int x, int y) {
    if (s_view == OPENING || s_open_error[0] || s_clear_confirm || s_batch_confirm ||
        ((s_view == SHELF || s_view == BULK) && s_initials_open && y >= UI_SHELF_INITIALS_TOP) ||
        (s_view == TOC && toc_tabs_locked()) ||
        (s_view == READING && s_landscape_notice_open) ||
        (s_view == READING && s_reader_panel == READER_PANEL_TOOLS && ui_rect_hit(reader_chapter_float_rect(), x, y)) ||
        (s_view == SHELF && book_shelf_categories_menu_is_open(&s_shelf_categories))) return APP_HORIZONTAL_BLOCK;
    if (s_view == TOC) return APP_HORIZONTAL_TABS;
    if (s_view == SHELF) {
        int rows = shelf_rows();
        for (int i = 0; i < rows && ctx->leaf * rows + i < s_visible_count; ++i)
            if (ui_rect_hit(row_rect(i), x, y)) return APP_HORIZONTAL_LOCAL;
    }
    if (s_view == SEARCH || s_view == EDIT || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME || s_view == DICT_EDIT || (s_view == CATEGORIES && s_category_ui.screen == CATEGORY_EDIT))
        return ui_keyboard_contains(x, y, 560) ? APP_HORIZONTAL_LOCAL : APP_HORIZONTAL_BLOCK;
    if (s_view == READING && s_reader_panel == READER_PANEL_BACKGROUND)
        return ui_reader_bg_sheet_zone(x, y);
    if (s_view == READING && s_reader_panel == READER_PANEL_REFRESH_SETTINGS && y >= reading_settings_top())
        return APP_HORIZONTAL_TABS;
    return APP_HORIZONTAL_DEFAULT;
}
static app_redraw_t reader_step_tab(app_ctx_t *ctx, int delta) {
    if (s_view == TOC) return toc_switch_tab(ctx, (int)s_toc_tab + delta);
    return s_reader_panel == READER_PANEL_REFRESH_SETTINGS ? select_settings_group((int)s_reader_settings_group + delta) : APP_REDRAW_NONE;
}
static app_back_result_t book_edge_back(app_ctx_t *ctx) {
    if (s_view == OPENING) return (app_back_result_t){reader_open_cancel(ctx), true};
    cancel_auto_resume(); reader_indent_hold_cancel();
    if (s_open_error[0]) return (app_back_result_t){dismiss_open_error(), true};
    if (s_view == READING && s_landscape_notice_open)
        return (app_back_result_t){reader_landscape_notice_dismiss(ctx, false), true};
    if (s_sweep_confirm) return (app_back_result_t){sweep_cancel_confirm(ctx), true};
    if (s_dictionary_selection.active) return (app_back_result_t){dictionary_dismiss(), true};
    if (s_clear_confirm) { s_clear_confirm = false; return (app_back_result_t){APP_REDRAW_PAGE, true}; }
    if (s_batch_confirm) { s_batch_confirm = false; return (app_back_result_t){APP_REDRAW_PAGE, true}; }
    if (s_view == SHELF) {
        if (book_shelf_categories_menu_is_open(&s_shelf_categories)) book_shelf_categories_menu_close(&s_shelf_categories);
        else if (s_initials_open) shelf_initials_close();
        else if (s_shelf_selecting) { s_shelf_selecting = false; clear_selection(); }
        else if (shelf_filter_active()) shelf_initials_clear(ctx);
        else return (app_back_result_t){APP_REDRAW_NONE, false};
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_view == BULK && s_initials_open) {
        shelf_initials_close();
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_view == TOC) {
        if (toc_unwind_local())
            return (app_back_result_t){toc_request_partial((EpdRect){0, 76, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - 76}), true};
        set_reader_view(s_text ? READING : SHELF);
        s_reader_panel = s_text ? READER_PANEL_TOOLS : READER_PANEL_NONE;
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_view == CATEGORIES && s_category_ui.command != CATEGORY_IDLE) return (app_back_result_t){APP_REDRAW_NONE, false};
    if (s_view != READING) return (app_back_result_t){shelf_back_level(ctx), true};
    s_reader_slider = -1;
    switch (s_reader_panel) {
        case READER_PANEL_NONE: ui_nav_request(ctx, 0); return (app_back_result_t){APP_REDRAW_NONE, true};
        case READER_PANEL_TOOLS:
            if (s_chapter_scrubber_open) {
                reader_chapter_scrubber_reset();
                s_reader_tools_toggle = true;
            } else toggle_reader_tools_panel();
            break;
        case READER_PANEL_NOTE:
#ifdef ESP_PLATFORM
            reader_close_rich_note();
#endif
            s_reader_panel = READER_PANEL_NONE; break;
        case READER_PANEL_KEY_PICKER: s_reader_panel = READER_PANEL_KEY_SETTINGS; break;
        case READER_PANEL_KEY_SETTINGS: case READER_PANEL_CHROME_SETTINGS:
        case READER_PANEL_TURN_SETTINGS: case READER_PANEL_AUTO_TURN_SETTINGS:
            s_reader_panel = READER_PANEL_REFRESH_SETTINGS; break;
        case READER_PANEL_TAP_GRID:
            if (!reader_controls_grid_back()) s_reader_panel = READER_PANEL_TURN_SETTINGS;
            break;
        case READER_PANEL_BOOK_DISPLAY: case READER_PANEL_WEIGHT_SETTINGS:
        case READER_PANEL_LAYOUT_SETTINGS: case READER_PANEL_RULE_SETTINGS:
        case READER_PANEL_TITLE_STYLE: case READER_PANEL_FONT_PICKER: s_reader_panel = READER_PANEL_FONT_SETTINGS; break;
        case READER_PANEL_TYPOGRAPHY_PRESETS:
            if (!reader_presets_back()) s_reader_panel = READER_PANEL_FONT_SETTINGS;
            break;
        case READER_PANEL_STATS_RECENT: s_reader_panel = READER_PANEL_STATS; break;
        case READER_PANEL_STATS: s_reader_panel = READER_PANEL_MORE; break;
        case READER_PANEL_BACKGROUND:
            ui_reader_bg_sheet_close();
            s_reader_panel = READER_PANEL_MORE;
            break;
        case READER_PANEL_FONT_SETTINGS: case READER_PANEL_REFRESH_SETTINGS: case READER_PANEL_MORE:
            s_reader_panel = READER_PANEL_TOOLS; break;
    }
    invalidate_prep();
    return (app_back_result_t){APP_REDRAW_PAGE, true};
}

const app_desc_t app_book = {
    .title = "图书 Books", .detail = "TF 卡 txt / epub 阅读", .enter_full = false, .owns_keys = true,
    .defer_middle_short = true,
    .menu_handle_enabled = menu_handle_enabled,
    .modal_input_owned = open_error_input_owned,
    .edge_back = book_edge_back, .horizontal_zone = book_horizontal_zone, .step_tab = reader_step_tab,
    .main_page_visible = main_page_visible,
    .normalize_hold_gray = normalize_hold_gray,
    .rotation_available = rotation_available, .rotation_enabled = rotation_enabled,
    .on_rotation_toggle = on_rotation_toggle, .on_system_overlay = on_system_overlay,
#if MOGO_READER_NIGHT_27
    .on_quick_full_refresh = reader_night_quick_full_refresh,
#endif
    .render = render, .present = present, .on_enter = on_enter, .on_exit = book_on_exit,
    .on_media_lost = book_on_media_lost, .on_media_ready = book_on_media_ready,
    .on_font_changed = on_font_changed,
    .on_before_lock = before_lock, .on_lock_persist = lock_persist, .on_main_key = shelf_main_key,
    .on_deferred_press = cancel_auto_resume, .gesture_long_drag = dictionary_long_drag,
    .gesture_capture_drag = book_gesture_capture_drag,
    .gesture_short_tap_slop = reader_short_tap_slop,
    .share_top_edge_tap = share_top_edge_tap,
    .screen_touch_disabled = screen_touch_disabled,
    .on_gesture = gesture_event, .on_key = on_key, .on_key_long = on_key_long,
    .on_power_short = on_power_short,
    .on_tick = on_tick, .area_hint = area_hint,
};

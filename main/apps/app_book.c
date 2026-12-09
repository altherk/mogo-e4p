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
 * 用户同日重设计修订：书内样式放在「页面」，关闭触摸放在「操作」，整行显示说明与开关，保留两项功能。
 * Same-day redesign revision: book styles live under Page and touch lock under Input, each with a full-width description and switch.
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
 * 用户修订：首页、书架、文件、设置四栏导航；切换界面采用 GL16，章节首页单独排标题。
 * 用户修订：EPUB 章节首页以书内目录标题为准，正文题头仅在相同时折叠，避免引言误判。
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
 * 正文与可见栏位、屏幕边缘或细线预留带保留 9px 基础间距，用户边距另加。
 * Keep a 9px base gap from visible bars, the screen edge, or the bottom progress strip, plus user margins.
 * 翻页收起工具栏与滑块，不改变显隐；重排以已选目标页的文字位置为锚，不跳过未读文字。
 * Turns dismiss tools/sliders without changing visibility; reflow anchors the selected destination so unread text is not skipped.
 * 用户修订：字重用横向减/加胶囊，每次微调1/16像素覆盖率；保持字形比例/字宽，不加载额外整份字库。
 * User revision: a horizontal minus/plus pill adjusts coverage by 1/16 pixel per tap, preserving advances/proportions without another font.
 * 用户确认：字体/字重与书内字体/排版分别并排，移除阅读背景入口；字号和阅读线继续可调。
 * User approval: pair face/weight and embedded-face/typography, removing the background entry while keeping size and reading rules adjustable.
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
 * User revision: home, shelf, files and settings have four-tab navigation; view changes use GL16 and chapter starts have a title lead.
 * User revision: EPUB chapter leads use navigation titles; body headings are folded only when matching, preventing front matter from being mislabeled.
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
 * 用户最新修订：阅读书名与章节标题复用当前阅读字体，以原32/48px直接光栅化；首页另用其活动系统字体，不同时加载两份字库。
 * Latest user revision: book/chapter titles reuse the current reader face at the original 32/48px; Home uses its active system face, never retaining both fonts.
 * 用户2026-11-23修订：题头下拉切换真实目录，旧逻辑分类仅经预览确认后迁移；各类别/布局记住页码，普通浏览主体不变，多选单独留出筛选与操作带。
 * User revision 2026-11-23: title choices are real folders; legacy assignments require a confirmed migration; retain per-category/layout pages and browsing geometry, reserving separate selection/filter bands while selecting.
 * 用户2026-11-06修订：普通书架移除题头下重复数量，搜索、选择、管理、导入同排等距；分类标题与按钮命中互不重叠，保留底部分页数量。
 * User revision2026-11-06: remove the duplicate header count, evenly space search/select/manage/import in one row, isolate title hits and retain the pager count.
 * 用户2026-11-08修订：普通书架移除题头下添加图书、新增归类提示和底部归类结果栏，避免挤占书架；取消分类会话撤回，添加图书仍从管理分类进入。
 * User revision2026-11-08: remove the add-books shortcut, new-book classification prompt and result band from ordinary shelves to preserve their geometry; remove session undo and retain add-books in category management.
 * 用户修订：页眉去掉返回钮与收藏图标，书名左置；右侧改画状态栏同款时间与电池；三键新增「返回」动作（按来路回退），收藏开关移到书架详情页。
 * User revision: drop the header back/favorite controls and left-align the title; the right side draws the status-bar clock and battery; key actions gain "back" (undoing the entry path) and the favorite toggle moves to the shelf details panel.
 * 用户修订：工具栏展开时点按正文只收起工具栏，不再顺带翻页；滑动、按键与电源键仍翻页。
 * User revision: a body tap with the tools bar open only dismisses it; swipes, keys and the power key still turn pages.
 * 用户 2026-10-31 修订：页眉页脚各分左中右三槽，内容在阅读设置内自选；默认页眉变为
 * 书名/时间/电量图标，页脚保持章节名/空/页码·进度。页眉合成文本指纹随翻页对比，
 * 内容变化才推顶部差分带，静置仍不单刷。
 * User revision of 2026-10-31: each bar splits into left/center/right slots picked in the reading
 * sheet; the default header becomes title/clock/battery icon while the footer keeps
 * chapter/blank/page·progress. The composed header fingerprint is compared per turn and the top
 * diff band only presents when it changed; idle stays silent.
 * 用户 2026-11-02 修订：页眉页脚高度独立调节，默认几何不变；正文、信息栏绘制与刷新边界同步重排；隐藏栏不预留高度。
 * User revision 2026-11-02: independent bar heights retain default geometry; body, chrome and refresh bounds reflow together, reserving no height for hidden bars.
 * 用户 2026-11-14 修订：页眉页脚独立显示/隐藏，隐藏整栏后回收正文空间并保持阅读位置；显隐与高度同行，设置主面板一屏显示。
 * User revision 2026-11-14: independently hide each bar and reclaim its body space around the reading anchor; inline visibility and height controls keep the settings on one sheet.
 * 用户 2026-11-07 修订：栏内进度条从12px减为6px；进度条开关默认开启。实屏反馈后改为隐藏时回收进度带并按当前文字位置重排，保留页脚文字位置和用户边距。
 * User revision 2026-11-07: halve the in-footer bar to 6px and default the progress switch to on. After screen feedback, hiding reclaims the progress band and reflows around the current text position, preserving footer text placement and user margins.
 * 用户 2026-10-21 修订：工具栏开关恢复为带内 GL16 差分；此前改 GC16 只因实心进度条擦除后留轮廓，
 * 差分脏区膨胀已补推边缘邻行/邻列，不再需要整块全像素驱动。
 * User revision 2026-10-21: the tools toggle returns to a band GL16 differential. GC16 was only
 * needed while erasing the solid progress bar left an outline; dirty-mask dilation now re-drives
 * the neighbouring rows/columns, so the full-pixel pass is no longer required.
 */
#include "../ui/ui_locale.h"
#include "../app/app_screenshot.h"
#include "../book/reader_selection.h"
#include "../book/reader_dictionary.h"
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
#include "reader_session.h"
#include "reader_turn.h"
#include "reader_reflow.h"
#include "reader_orientation.h"
#include "reader_open.h"
#include "reader_session_layout.h"
#include "reader_chapter.h"
#include "reader_prefetch.h"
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
#include "book/book_reader_input.h"
#include "ttf_font.h"
#include "ui_kit.h"
#include "ui_shelf_notepad.h"
#include "ui_reader_heading.h"
#include "ui_reader_settings.h"
#include "ui_reader_presets.h"
#include "ui_reader_tap_grid.h"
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
#include "app_transfer_mode.h"

// 五项底栏共用图标尺寸；坐标随阅读方向计算。
// Five tools share an icon size and follow the reader orientation.
#define READER_TOOL_ICON_PX 40
// 二级面板返回键里的箭头边长；圆底半径 24，原来的箭头是 20 像素高。
// Chevron box inside a secondary panel's back control; the old arrow was 20 px tall.
#define READER_SHEET_BACK_PX 52

#define BOOK_ROWS 13
#define BOOK_GRID_ROWS 9
#define BOOK_BULK_ROWS 6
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
#define BOOK_TOOL_COUNT 5
#define BOOK_FONT_PAGE 9
#define BOOKMARK_ROWS 6

typedef enum { SHELF, READING, TOC, MANAGE, BULK, IMPORT, SEARCH, EDIT, CATEGORIES, HIGHLIGHT_NOTE, PRESET_RENAME, OPENING } book_view_t;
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
    READER_PANEL_BOOKMARKS,
    READER_PANEL_HIGHLIGHTS,
    READER_PANEL_STATS_RECENT,
    READER_PANEL_REFRESH_SETTINGS,
    READER_PANEL_TURN_SETTINGS,
    READER_PANEL_TAP_GRID,
    READER_PANEL_KEY_SETTINGS,
    READER_PANEL_KEY_PICKER,
    READER_PANEL_CHROME_SETTINGS,
    READER_PANEL_CHROME_PICKER,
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
static bool s_recent_sort;
// 目录记录有界增长；同一开机周期按完整路径保存两种布局的页码。
// Bounded folder records retain pages by full path for the two layouts during this boot.
#define SHELF_CATEGORY_ROWS BOOK_SHELF_CATEGORY_MENU_ROWS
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
static void shelf_category_init(void);
static void shelf_category_remember(app_ctx_t *ctx);
static void shelf_category_restore(app_ctx_t *ctx);
static void shelf_category_selection_save(void);
static void shelf_categories_recount(void);
static void draw_category_menu(uint8_t *fb);
static const char *shelf_category_name(int index);
static int shelf_category_add(const char *path);
static app_redraw_t shelf_category_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev);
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
typedef struct pending_progress {
    char path[BOOK_STORE_PATH_MAX];
    book_progress_t value;
    uint32_t persisted_revision;
    bool dirty, progress_saved;
    book_progress_watch_t* watch;
    struct pending_progress* next;
} pending_progress_t;
static pending_progress_t* s_pending;
typedef book_shelf_retry_t delete_retry_t;
static delete_retry_t* s_delete_retries;
static char s_latest_path[BOOK_STORE_PATH_MAX];
static char s_editor_title[121], s_editor_notice[96];
static ui_text_edit_t s_editor_input;
static uint8_t* s_editor_cover;
static bool s_save_failed;
static bool s_pending_invalidated;
enum { READER_PROGRESS_SAVE_TURNS = 8, READER_PROGRESS_IDLE_MS = 2500, READER_PROGRESS_RETRY_MS = 15000 };
static int64_t s_progress_frame_ms;
static int64_t s_save_retry_ms;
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
// 已推屏页眉的合成文本指纹；内容不变时不随翻页重复推顶部带。
// Fingerprint of the presented header's composed texts; unchanged content never re-presents the top band on turns.
static uint32_t s_reader_chrome_fp;
static bool s_reader_chrome_fp_valid;
static char s_message[128], s_storage[128];
static char s_open_error[128];

typedef enum { BOOK_OPEN_FAILED, BOOK_OPEN_READY, BOOK_OPEN_PENDING } book_open_status_t;
typedef struct {
    memory_peak_token_t peak;
    reader_position_t origin;
    size_t offset;
    int leaf, direction;
    bool rewind, return_home;
} reader_open_pending_t;
static reader_open_pending_t s_open_pending;

static char s_chapter_heading_title[READER_HEADING_TITLE_BYTES], s_chapter_heading_label[READER_HEADING_LABEL_BYTES];
static char s_chapter_toc_title[READER_HEADING_TITLE_BYTES];
static size_t s_chapter_lead_start, s_chapter_lead_skip;
static unsigned s_chapter_lead_height;
// 横排题头该占的行高，与当前模式无关地记着：首块是插图时它是 0，
// 切回横排要用它，而不是拿竖排留下的 0 去算。
// The row height a horizontal heading should take, remembered independently of the current mode:
// it is zero when the chapter opens with an illustration, and switching back must use it rather
// than the zero a vertical heading left behind.
static unsigned s_chapter_lead_row_height;
// 竖排题头页预留的列宽；横排为 0。/ Columns reserved for a vertical heading; 0 horizontally.
static unsigned s_chapter_lead_width;
static char s_font_path[192];
static uint64_t s_font_layout_key;
static reader_session_t s_reader_session;
// 迁移期间保留页面的借用视图；已接收章节只由会话释放，交接后统一重绑定。
// Keep borrowed page views during migration; only the session frees adopted chapters and handoffs rebind together.
static char* s_text;
static reader_selection_t s_dictionary_selection;
static ui_reader_dictionary_t s_dictionary_view;
// 只把界面持有的查词结果放在 PSRAM，不改变后台查询的交还顺序。
// Place only the UI-owned dictionary result in PSRAM; keep worker handoff unchanged.
static EXT_RAM_BSS_ATTR book_dictionary_result_t s_dictionary_result;
static size_t s_dictionary_history[128], s_dictionary_history_count;
static size_t s_dictionary_character;
static size_t s_dictionary_chapter;
static int64_t s_dictionary_feedback_ms;
static int64_t s_dictionary_notice_until;
static bool s_dictionary_feedback_pending;
static book_highlights_t s_highlights;
static bool s_highlights_loaded;
static ui_reader_highlight_menu_t s_highlight_menu;
static uint32_t s_highlight_active_id;
static bool s_highlight_rehighlight_mode;
static bool s_highlight_existing_hold;
static int s_highlight_list_page;
static bool s_highlight_list_edit;
static uint32_t s_hl_note_id;
static char s_hl_note_quote[256];
static char s_hl_note_draft[BOOK_HIGHLIGHT_NOTE_MAX + 1];
static char s_hl_note_notice[64];
static ui_text_edit_t s_hl_note_input;
// 阅读排版样式（5 槽位预设）状态：数据缓存在 PSRAM，仅存 TF 卡，零 NVS 占用。
// Reader typography presets (5 slots) state: cached in PSRAM, TF-only storage with zero NVS footprint.
static EXT_RAM_BSS_ATTR reader_preset_store_t s_presets_store;
static bool s_presets_loaded;
static bool s_presets_card_mounted;
static ui_preset_modal_t s_preset_modal;
static int s_preset_modal_slot = -1;
static int s_preset_pressed_more = -1;
static bool s_preset_feedback_pending;
static bool s_preset_sheet_partial_pending;
static char s_preset_notice[96];
static int s_preset_apply_pending = -1;
static int s_preset_rename_slot = -1;
static char s_preset_rename_draft[READER_PRESET_NAME_MAX];
static char s_preset_rename_notice[64];
static ui_text_edit_t s_preset_rename_input;
static void dictionary_cancel(void);
static app_redraw_t dictionary_dismiss(void);
static EpdRect dictionary_union(EpdRect a, EpdRect b);
static bool dictionary_handle(const book_layout_glyph_t *g, size_t count, int x, int y, bool *first);
static app_redraw_t dictionary_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev, bool *handled);
static app_redraw_t dictionary_tick(app_ctx_t *ctx);
static bool reader_text_body(void);
static bool normalize_hold_gray(app_ctx_t* ctx);
static bool s_landscape_notice_open;
static bool s_landscape_notice_mute;
bool app_book_reader_body_visible(void) {
    return s_view == READING && s_text && s_reader_panel == READER_PANEL_NONE && !s_clear_confirm &&
        !s_dictionary_selection.active && !s_landscape_notice_open;
}
static blk_t* s_blocks;
// 书内字体的 run 表与块表同生共死：都来自同一次 html_text 解析，排版直接借用。
// The face run table lives and dies with the block table: both come from the same html_text
// parse, and the layout borrows them.
// 内链与锚点和 run 表同源，随章节一起换。点按脚注只查这两张表，不再解析章节。
// Body links and anchors come from the same parse as the run table and change with the
// chapter. A footnote tap only reads these tables; it never re-parses the chapter.
static html_link_t* s_links;
static size_t s_link_count;
static html_anchor_t* s_anchors;
static size_t s_anchor_count;
static char* s_link_strings;
// 注释弹层只保存一段纯文本；脚注通常一两行，2 KB 足够，超长截断。
// The note sheet holds one plain paragraph; footnotes are a line or two, so 2 KB is plenty
// and longer notes are truncated.
#define READER_NOTE_BYTES 2048u
static char s_note_text[READER_NOTE_BYTES];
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
// PR #7 的当前页图片集合：只保留显示页的灰阶，不限制为八张。
// PR #7's current-page image set retains visible grayscale only, without an eight-image limit.
typedef struct { uint8_t *gray; int width, height; bool comic; } reader_image_t;
static reader_image_t *s_page_images;
static int s_page_image_count;
static size_t s_page_images_for = SIZE_MAX;
static uint32_t s_page_images_generation;
static size_t s_block_count;
static size_t s_text_len;
static size_t s_selected_toc = SIZE_MAX;
static bool s_toc_jump_open, s_toc_jump_drag;
static int s_toc_jump_percent;
static book_toc_jump_mode_t s_toc_jump_mode;
static char s_toc_jump_label[64], s_toc_jump_title[160];
static size_t s_jump_offset = SIZE_MAX, s_jump_page;
static reader_hidden_cursor_t s_hidden_turn;
static int s_px, s_margin[MARGIN_COUNT], s_line_spacing, s_turns, s_unsaved;
static int64_t s_poll_ms, s_last_turn_ms;
static int64_t s_stats_last_ms, s_stats_activity_ms;
// 晃动翻页状态：判定门槛、触摸静默时间与传感器供电标志，采样和生命周期钩子共同维护。
// Shake-turn state: the gate, touch-quiet timestamp and sensor-power flag, maintained by
// sampling and the lifecycle hooks together.
static book_shake_gate_t s_shake_gate;
static int64_t s_shake_touch_ms;
static bool s_shake_sensor_on, s_shake_cfg_pending = true;
static uint32_t s_stats_pending_ms, s_stats_pending_turns;
static uint32_t s_session_read_ms, s_session_turns;
static int s_font_page;
static bool s_font_picker_page_pending;
static int s_reader_slider = -1;
static bool s_reader_slider_dragged, s_reader_slider_feedback_pending;
static int s_reader_slider_origin_x, s_reader_slider_shown;
static int64_t s_reader_slider_next_preview_ms;
static int s_reader_preview_px, s_reader_preview_margin[MARGIN_COUNT], s_reader_preview_line, s_reader_preview_para;
static int s_reader_preview_tracking;
static uint32_t s_recent_days[30];
static bool s_recent_days_valid;
static const char s_landscape_turn_notice[] = "横屏阅读\n仅支持普通翻页";
static char s_reader_notice[128];
static int64_t s_reader_notice_until;
static reader_bookmarks_unbounded_t *s_reader_bookmarks;
static int s_bookmark_page;
static reader_panel_t s_bookmark_parent;
static bool s_bookmark_edit, s_bookmark_delete_confirm, s_bookmark_delete_error;
static uint8_t *s_bookmark_selection_bits;
static size_t s_bookmark_selection_bytes;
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
static bool s_water_turn_pending;
static e0470_turn_dir_t s_water_turn_dir;
static int s_pressed_control = -1;
static bool s_shelf_feedback_pending;
static unsigned s_shelf_author_rows; // 仅本次同步推屏借用行号。/ Row mask for the immediate synchronous present only.
static int64_t s_shelf_author_retry_ms;
static bool s_cover_batch_present_pending;
static bool s_shelf_page_pending;
static unsigned s_key_tab;
static app_key_gesture_t s_key_gesture;
static char s_reader_key_error[64];
// 页眉页脚设置面板状态：选中槽位、列表滚动与保存错误提示。
// Chrome settings panel state: the picked slot, list scroll and the save-error notice.
static unsigned s_chrome_pick_bar;   // 0=页眉 1=页脚 / 0 header, 1 footer
static unsigned s_chrome_pick_slot;  // 0/1/2 = 左/中/右 / left/center/right
static int s_chrome_scroll;
static int s_chrome_height[2] = {APP_READER_HEADER_HEIGHT_DEFAULT, APP_READER_FOOTER_HEIGHT_DEFAULT};
static bool s_reader_progress_bar = true;
static bool s_chrome_visible[2] = {true, true};
static bool s_chrome_drag;
static int s_chrome_pick_scroll;
static bool s_chrome_pick_drag;
static char s_chrome_error[64];
static int64_t s_du_ms;
static unsigned s_du_count;
static EpdRect s_du_area;

static ui_reader_settings_group_t s_reader_settings_group;
static uint8_t s_tap_draft[APP_READER_TAP_CELLS];
static int s_tap_selected = -1;
static bool s_tap_picker;
static char s_tap_error[64];
static app_back_result_t book_edge_back(app_ctx_t *ctx);
static app_redraw_t reader_presets_action(app_ctx_t *ctx, uint16_t x, uint16_t y);
static app_redraw_t reader_key_action(app_ctx_t *ctx, app_reader_key_action_t action);
static const app_reader_key_action_t s_tap_order[UI_READER_TAP_ACTION_COUNT] = {
    APP_READER_KEY_PREV, APP_READER_KEY_NEXT, APP_READER_KEY_TOOLS,
    APP_READER_KEY_OPEN_TOC, APP_READER_KEY_TOGGLE_BOOKMARK,
    APP_READER_KEY_HOME, APP_READER_KEY_REFRESH, APP_READER_KEY_FRONTLIGHT,
    APP_READER_KEY_SCREENSHOT, APP_READER_KEY_NONE,
};
#define s_toolbar (s_reader_panel != READER_PANEL_NONE)

static void render(app_ctx_t* ctx, uint8_t* fb);
static void draw_reader_panel(uint8_t* fb);
static EpdRect reader_slider_rect(int slider);
static const char* reader_title_style_name(int style);
static void scan_shelf(app_ctx_t* ctx);
static void rescan_shelf(app_ctx_t* ctx);
static void copy_text(char* dst, size_t cap, const char* src);
static size_t reader_page_offset(size_t page);
static void fit_text(char* text, int px, int width);
static void fit_fixed_text(char* text, int px, int width);
static void free_book(void);
static void save_progress(void);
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
        !path || strlen(s_reader_session.book.path) >= capacity || s_save_failed) return false;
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
#define READER_CHAPTER_BAR_GAP 18
#define READER_CHAPTER_BAR_SHADOW 4
#define READER_CHAPTER_BAR_TOP (READER_BAR_TOP - READER_CHAPTER_BAR_GAP - READER_CHAPTER_BAR_HEIGHT)
#define READER_FOOTER_PROGRESS_SPACE 19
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
// 工具栏覆盖底部 120px 及其上方悬浮章节跳转栏（含阴影与间距）；默认页脚带仍在其内。
// The tools band covers the bottom 120 px plus the floating chapter-jump bar above it.
static EpdRect reader_tools_area(void) {
    const int top = READER_CHAPTER_BAR_TOP - 2;
    return (EpdRect){0, top, READER_WIDTH, READER_HEIGHT - top};
}
static EpdRect body_rect_for_tracking(int tracking_index) {
    (void)tracking_index;
    const EpdRect area = reader_area();
    const int gap = 9;
    const int top = area.y + gap;
    const int bottom = area.y + area.height - gap;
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
    // 固定底边与左右边距，增高时向正文方向扩展；进度条和文字随上沿移动。
    // Keep the bottom and side insets fixed; growth expands toward the body, moving the bar and text with its top.
    const int height = reader_footer_height();
    return (EpdRect){36, READER_BAR_TOP + UI_BAR_H - height, READER_WIDTH - 72, height};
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
#define SHELF_FURNITURE_BOTTOM 226
#define SHELF_LIST_BOUNCE_PX 8
#define SHELF_FAST_COVER_WIDTH 164
#define SHELF_FAST_COVER_HEIGHT 214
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
static EpdRect row_rect(int row) {
    if (s_view == SHELF && app_settings_shelf_style() == APP_SHELF_STYLE_NOTEPAD)
        return ui_notepad_row(row, s_shelf_selecting);
    if (s_view == SHELF && app_settings_shelf_style() == 5)
        return s_shelf_selecting?(EpdRect){36,280+row*180,612,180}:(EpdRect){36,184+row*197,612,197};
    if (s_view != BULK) {
        int col = row % 3, line = row / 3;
        int cell = (ui_content_width() - 2 * UI_GAP) / 3;
        if(s_view==SHELF && s_shelf_selecting)
            return (EpdRect){UI_MARGIN+col*(cell+UI_GAP),280+line*244,cell,240};
        return (EpdRect){UI_MARGIN + col * (cell + UI_GAP), (s_view == SHELF ? 192 : 224) + line * 282, cell, 260};
    }
    return (EpdRect){UI_MARGIN, 308 + row * (UI_BTN_H + UI_GAP), ui_content_width(), UI_BTN_H};
}
static EpdRect shelf_cover_image(int row) {
    EpdRect card = row_rect(row);
    if (s_view != SHELF || app_settings_shelf_style() != 5)
        return (EpdRect){card.x + (card.width - 164) / 2, card.y, 164, 214};
    // 列表所有封面统一尺寸；原图按比例铺满并居中裁切。/ Uniform list boxes use aspect fill and center crop.
    return (EpdRect){71, card.y + (197-156)/2, 120, 156};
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
    if (!style || style == 5) return;
    for (int row = 0; row < 3; ++row) {
        int top = row_rect(row*3).y;
        if (style == 1) {
            ui_fill_rect_fast((EpdRect){36, top + 214, 612, SHELF_FURNITURE_BOTTOM - 214}, UI_GRAY_BLACK, fb);
            ui_hairline(fb, top + 214, 36, 612, 0x58);
            ui_hairline(fb, top + SHELF_FURNITURE_BOTTOM - 1, 36, 612, 0x10);
        } else if (style == 2) {
            EpdRect acrylic = {20, top + 181, 644, SHELF_FURNITURE_BOTTOM - 181};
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
    if (reader_night_switch_visible()) return 5;
#endif
    return 4;
}

static int reader_more_top(void) {
    return 804 - (reader_more_rows() - 3) * 96;
}

static EpdRect reader_more_rect(int index) {
    if (index < 0 || index >= reader_more_rows()) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){36, reader_more_top() + 112 + index * 96, 612, 88};
}
static int leaves(void) {
    if (s_view == TOC) return book_toc_pages(book_navigation_count());
    int count = s_visible_count;
    int rows = s_view == BULK ? BOOK_BULK_ROWS : shelf_rows();
    return count ? 1 + (count - 1) / rows : 1;
}
static EpdRect shelf_header_action_rect(int action) { return (EpdRect){292 + action * 92,80,80,80}; }
static EpdRect shelf_category_title_rect(void) { return (EpdRect){36,80,244,80}; }
static EpdRect shelf_manage_rect(void) { return s_shelf_selecting?book_selection_rect(BOOK_SELECTION_SEARCH):shelf_header_action_rect(0); }
static EpdRect shelf_import_rect(void) { return s_shelf_selecting?book_selection_rect(BOOK_SELECTION_CANCEL):shelf_header_action_rect(1); }
static void draw_shelf_header_button(uint8_t *fb, EpdRect r, int action) {
    bool pressed = s_pressed_control == (action < 2 ? 114 + action : 118 + action);
    ui_fill_rect_fast(r,UI_GRAY_WHITE,fb);
    if(s_shelf_selecting)ui_draw_control_frame(fb,r,8,0x50);
    if(!action)ui_draw_icon(fb,r.x+r.width/2,r.y+r.height/2+(pressed?2:0),34,UI_ICON_SEARCH,0);
    else {
        const char *labels[] = {s_shelf_selecting ? "取消" : "选择", "管理", "导入"};
        int px = ui_text_effective_px(24);
        for (int i = 0; i < (s_shelf_selecting ? 1 : 3); ++i)
            px = ui_text_fit_px(px, r.width - 4, r.height - 8, labels[i]);
        ui_text_fixed_vc(fb, r.x + r.width/2, r.y + r.height/2 + (pressed ? 2 : 0),
                         px, labels[action-1], EPD_DRAW_ALIGN_CENTER, false);
    }
}
static EpdRect shelf_page_arrow_rect(int direction) {
    return ui_pager_rect(direction<0?UI_PAGER_PREVIOUS:UI_PAGER_NEXT);
}
static void draw_shelf_pager(uint8_t *fb, int count, int page, int pages) {
    char label[64];
    snprintf(label, sizeof(label), ui_tr("%d本书 · %02d/%02d"), count, page + 1, pages);
    if(s_shelf_selecting){book_selection_pager_draw(fb,label,page,pages);return;}
    int pressed=s_shelf_key_mode&&s_shelf_key_pressed?
        (s_shelf_key_pressed<0?UI_PAGER_PREVIOUS:UI_PAGER_NEXT):UI_PAGER_NONE;
    if(s_pressed_control>=116&&s_pressed_control<=119)pressed=s_pressed_control-116;
    ui_pager_draw(fb,label,page,pages,s_shelf_key_mode,pressed);
}
// 只推分页小区；按压不重绘封面，翻页在下一轮输入后执行，可被切页打断。
// Update only the pager; presses do not redraw covers. Page work follows on the next input tick and is cancellable by navigation.
static app_redraw_t shelf_key_paint(app_ctx_t *ctx) {
    s_area=ui_pager_area();
    ui_fill_rect_fast(s_area,UI_GRAY_WHITE,ctx->fb);
    draw_shelf_pager(ctx->fb,s_visible_count,ctx->leaf,leaves());
    s_shelf_key_paint_pending=true;
    return APP_REDRAW_AREA;
}
static bool shelf_main_key(app_ctx_t *ctx,int key,app_redraw_t *redraw) {
    if(s_view!=SHELF || s_clear_confirm || s_batch_confirm)return false;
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
static EpdRect import_rect(int index) { return (EpdRect){36, 230 + index * 164, 612, 136}; }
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
static size_t reader_excerpt_start(size_t page) {
    size_t anchor = reader_page_offset(page);
    size_t body = book_layout_page_text_start_offset(page);
    return anchor > body ? anchor : body;
}
static void reader_excerpt_reposition(void) {
    size_t page = s_reader_session.position.page;
    book_excerpt_reposition(s_reader_session.position.chapter, reader_excerpt_start(page),
        book_layout_page_start_offset(page + 1));
    s_excerpt_forward = false;
}
static void reader_excerpt_presented(bool body_ok, bool body_updated) {
    if (body_ok && body_updated) {
        size_t page = s_reader_session.position.page;
        size_t begin = reader_excerpt_start(page), end = book_layout_page_start_offset(page + 1);
        if (begin < end)
            book_excerpt_observe(reader_session_content(&s_reader_session), s_reader_session.position.chapter,
                                 begin, end, s_excerpt_forward);
    }
    s_excerpt_forward = false;
}
static unsigned percent(size_t page) {
    uint32_t total = book_total_bytes();
    if (!total) return 0;
    if (s_reader_session.position.chapter + 1 == book_chapter_count() && page + 1 == book_layout_page_count()) return 100;
    uint32_t off = book_position_bytes(book_chapter_byte_offset(s_reader_session.position.chapter), chapter_end(),
                                       reader_page_offset(page), s_text_len);
    return (unsigned)((uint64_t)off * 100 / total);
}
static pending_progress_t* pending_find(const char* path) {
    for (pending_progress_t* p = s_pending; p; p = p->next) if (!strcmp(p->path, path)) return p;
    return NULL;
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
// 六个批量按钮排成两行各三格：上排选择与重扫，下排三个需要二次确认的操作。
// Six batch controls in two rows of three: selection and rescan on top, the three actions that
// ask for confirmation below.
static EpdRect batch_rect(int id) {
    return (EpdRect){36 + (id % 3) * 208, id < 3 ? 918 : 988, 196, 58};
}
static EpdRect manage_back_rect(void) { return (EpdRect){36, 92, 44, 44}; }
static EpdRect bulk_filter_rect(int id) { return (EpdRect){36 + id * 208, 216, 196, 70}; }
static EpdRect search_rect(int id) {
    if (id < 40) {
        int width = (ui_content_width() - 54) / 10;
        return (EpdRect){UI_MARGIN + id % 10 * (width + 6), 388 + id / 10 * 100, width, 88};
    }
    if (id < 43) return ui_row_rect(id - 40, 3, 808, 80);
    return ui_bar_rect(id - 43, 2);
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

static void search_begin(void) {
    s_search_parent = s_view;
    memcpy(s_search_draft, s_view==CATEGORIES?s_category_ui.query:s_query, sizeof(s_query));
    ui_text_edit_init(&s_search_input, s_search_draft, sizeof(s_search_draft));
    ui_keyboard_begin(&s_search_input, false);
    s_view = SEARCH;
}
static void refresh_search_matches(void) {
    for (int i = 0; i < s_count; ++i)
        s_shelf[i].search_match = book_search_match(s_shelf[i].name, s_query);
}
static void search_finish(app_ctx_t* ctx, bool apply) {
    ui_keyboard_end();
    s_view = s_search_parent;
    if (apply) {
        if(s_view==CATEGORIES){memcpy(s_category_ui.query,s_search_draft,sizeof(s_query));s_category_ui.review=false;s_category_ui.page=0;}
        else {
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

static bool pending_reserve(const char* path) {
    if (pending_find(path)) return true;
    pending_progress_t* p = heap_caps_malloc(sizeof(*p), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(sizeof(*p));
    if (!p) return false;
    memset(p, 0, sizeof(*p));
    copy_text(p->path, sizeof(p->path), path);
    // 阅读页内注册；传书 HTTP 尚未启动，退出后也不注销失败项。
    // Register in reading before transfer HTTP starts; failed records survive page exit.
    p->watch = book_progress_watch_create(path);
    if (!p->watch) { free(p); return false; }
    pending_progress_t** tail = &s_pending;
    while (*tail) tail = &(*tail)->next;
    *tail = p;
    return true;
}
static bool pending_restore(const char* path, uint32_t size, book_progress_t* out) {
    pending_progress_t* pending = pending_find(path);
    if (!pending || !pending->dirty || pending->value.file_size != size) return false;
    *out = pending->value;
    return true;
}
static void pending_discard(const char* path) {
    pending_progress_t** p = &s_pending;
    while (*p) {
        if (!strcmp((*p)->path, path)) {
            pending_progress_t* old = *p;
            *p = old->next;
            book_progress_watch_destroy(old->watch);
            free(old);
            break;
        }
        p = &(*p)->next;
    }
    s_save_failed = false;
    for (pending_progress_t* item = s_pending; item; item = item->next) if (item->dirty) s_save_failed = true;
}
static void pending_mark_latest(const char* path) {
    pending_progress_t** item = &s_pending;
    while (*item && strcmp((*item)->path, path)) item = &(*item)->next;
    if (*item) {
        pending_progress_t* current = *item;
        *item = current->next;
        current->next = NULL;
        pending_progress_t** tail = &s_pending;
        while (*tail) tail = &(*tail)->next;
        *tail = current;
    }
    copy_text(s_latest_path, sizeof(s_latest_path), path);
}
static void pending_drop_invalidated(void) {
    pending_progress_t* p = s_pending;
    while (p) {
        pending_progress_t* next = p->next;
        if (book_progress_watch_invalidated(p->watch)) {
            if (p->dirty) s_pending_invalidated = true;
            pending_discard(p->path);
        }
        p = next;
    }
}
static const delete_retry_t *delete_retry_find(const char *path) {
    return book_shelf_retry_find(s_delete_retries, path);
}
static bool pending_flush(pending_progress_t* p) {
    if (!p->dirty) return true;
    if (!p->progress_saved) {
        if (book_progress_save(p->path, &p->value) != ESP_OK) return false;
        p->progress_saved = true;
    }
    if (!strcmp(p->path, s_latest_path) && book_progress_set_last_path(p->path) != ESP_OK) return false;
    p->persisted_revision = book_progress_revision();
    p->dirty = false;
    return true;
}
static void retry_progress(void) {
    s_save_failed = false;
    bool had_dirty = false;
    pending_progress_t* p = s_pending;
    while (p) {
        pending_progress_t* next = p->next;
        bool dirty = p->dirty;
        had_dirty |= dirty;
        if (s_text && !strcmp(p->path, s_reader_session.book.path)) { p = next; continue; }
        if (!pending_flush(p)) s_save_failed = true;
        else if (strcmp(p->path, s_reader_session.book.path)) pending_discard(p->path);
        else if (dirty) s_unsaved = 0;
        p = next;
    }
    if (s_text && (s_unsaved || had_dirty)) save_progress();
    s_save_failed = false;
    for (pending_progress_t* item = s_pending; item; item = item->next) if (item->dirty) s_save_failed = true;
}

bool app_book_flush_for_sync(void) {
    pending_drop_invalidated(); retry_progress(); return !s_save_failed;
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
static void draw_import(uint8_t* fb) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 34, "导入图书", EPD_DRAW_ALIGN_CENTER, false);
    ui_text(fb, 36, 166, 20, "选择导入方式", EPD_DRAW_ALIGN_LEFT, false);
    ui_hairline(fb, 207, 36, 612, UI_GRAY_LIGHT);
    static const char *titles[] = {"浏览 TF 卡", "WiFi 传书", "热点传书", "USB 读卡"};
    static const char *details[] = {
        "查看目录，打开或管理已有图书", "手机与墨水屏连接同一网络",
        "连接 mogo 热点后上传图书", "连接电脑，把图书放入 books 文件夹"
    };
    for (int i = 0; i < 4; ++i) {
        EpdRect r = import_rect(i);
        ui_fill_round_rect(fb, r, 22, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r, 22, 0xb0);
        ui_text(fb, r.x + 24, r.y + 25, 27, titles[i], EPD_DRAW_ALIGN_LEFT, false);
        ui_text(fb, r.x + 24, r.y + 78, 19, details[i], EPD_DRAW_ALIGN_LEFT, false);
        ui_text_vc(fb, r.x + r.width - 24, r.y + r.height / 2, 26, "›", EPD_DRAW_ALIGN_RIGHT, false);
    }
    ui_text(fb, 36, 925, 19, "图书放入 TF 卡的 books 文件夹后会自动出现在书架。",
            EPD_DRAW_ALIGN_LEFT, false);
    ui_nav_draw(fb, 1);
}
static void draw_batch_confirmation(uint8_t* fb) {
    if (!s_batch_confirm) return;
    EpdRect panel = {54, 406, 576, 330};
    ui_fill_round_rect(fb, panel, 25, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, panel, 25, 0x48);
    char title[96];
    const char* verb = s_batch_kind == BATCH_DELETE ? "删除" :
                       s_batch_kind == BATCH_CLEAR ? "清除进度：" : "从书架移除";
    const char* note = s_batch_kind == BATCH_DELETE ? "删除文件不可撤销，失败项可重试" :
                       s_batch_kind == BATCH_CLEAR ? "仅清阅读进度，所有文件保留" :
                       "只移出书架，文件与阅读进度都保留";
    snprintf(title, sizeof(title), ui_tr("%s %u 本图书？"), verb, (unsigned)selected_count());
    ui_text_vc(fb, 342, 477, 28, title, EPD_DRAW_ALIGN_CENTER, false);
    ui_text_vc(fb, 342, 541, 19, note, EPD_DRAW_ALIGN_CENTER, false);
    draw_control(fb, ui_row_rect(0, 2, 620, UI_BTN_H), "取消", 600);
    draw_control(fb, ui_row_rect(1, 2, 620, UI_BTN_H), "确认", 601);
}

static EpdRect bulk_nav_rect(int i) { return (EpdRect){36 + i * 208, UI_BAR_TOP, 196, UI_BAR_H}; }
static int bulk_nav_hit(int x, int y) {
    for (int i=0;i<3;++i) if(ui_rect_hit(bulk_nav_rect(i),x,y)) return i;
    return -1;
}
static void draw_bulk(uint8_t* fb, int leaf) {
    ui_clear_page(fb);
    ui_nav_status(fb);
    ui_nav_back(fb, 36, 79);
    ui_text_vc(fb, 342, 107, 34, "管理书架", EPD_DRAW_ALIGN_CENTER, false);
    ui_draw_icon(fb, 620, 107, 38, UI_ICON_FOLDER_INPUT, UI_GRAY_BLACK);
    char summary[96];
    snprintf(summary, sizeof(summary), ui_tr("%d 本图书 · 已选 %u 本"), s_visible_count, (unsigned)selected_count());
    if (s_batch_message[0])
        ui_text_box(fb, (EpdRect){36, 154, 612, 46}, 20, s_batch_message, EPD_DRAW_ALIGN_LEFT, false);
    else ui_text(fb, 36, 166, 20, summary, EPD_DRAW_ALIGN_LEFT, false);
    ui_hairline(fb, 200, 36, 612, 0x70);
    const char *filters[] = {s_filter == 0 ? "全部来源" : s_filter == 1 ? "TF 卡" : "内置",
                             shelf_query().recent_sort ? "按最近" : "按名称", s_query[0] ? "搜索中" : "搜索"};
    for (int i = 0; i < 3; ++i) {
        EpdRect r = bulk_filter_rect(i);
        ui_fill_round_rect(fb, r, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r, 20, 0x70);
        ui_text_vc(fb, r.x + r.width / 2, r.y + 35, 21, filters[i], EPD_DRAW_ALIGN_CENTER, false);
    }
    for (int row = 0; row < BOOK_BULK_ROWS; ++row) {
        int index = leaf * BOOK_BULK_ROWS + row;
        if (index >= s_visible_count) break;
        EpdRect r = row_rect(row);
        bool selected = s_shelf[index].selected;
        ui_fill_round_rect(fb, r, 18, selected ? 0xd0 : UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r, 18, selected ? 0x60 : 0x70);
        char title[128]; copy_text(title, sizeof(title), s_shelf[index].name);
        fit_text(title, 26, 495);
        ui_text_vc(fb, r.x + 22, r.y + 31, 26, title, EPD_DRAW_ALIGN_LEFT, false);
        char detail[48];
        snprintf(detail, sizeof(detail), "%s · %s", s_shelf[index].is_flash ? ui_tr("内置") : ui_tr("TF 卡"),
                 s_shelf[index].removed ? ui_tr("文件已删，待清进度") :
                 s_shelf[index].has_progress ? ui_tr("已有阅读进度") : ui_tr("未开始阅读"));
        if (s_shelf[index].removed)
            ui_text_box(fb, (EpdRect){r.x + 22, r.y + 42, r.width - 76, 40},
                        20, detail, EPD_DRAW_ALIGN_LEFT, false);
        else ui_text_vc(fb, r.x + 22, r.y + 62, 20, detail, EPD_DRAW_ALIGN_LEFT, false);
        epd_draw_circle(r.x + r.width - 37, r.y + 42, 12, UI_GRAY_BLACK, fb);
        if (selected) epd_fill_circle(r.x + r.width - 37, r.y + 42, 7, UI_GRAY_BLACK, fb);
    }
    if (!s_visible_count)
        ui_text_vc(fb, 342, 570, 26, s_message[0] ? s_message : "当前筛选没有图书", EPD_DRAW_ALIGN_CENTER, false);
    // 三列格宽只有 193 像素，标签控制在四字以内，放大系统字号也不会顶出按钮。
    // A three-column cell is 193 px wide, so labels stay within four characters and still fit
    // once the system font scale is turned up.
    static const char *labels[] = {"本页全选", "清除勾选", "重新扫描",
                                   "删除所选", "清进度", "移出书架"};
    for (int i = 0; i < 6; ++i) {
        EpdRect r = batch_rect(i);
        ui_fill_round_rect(fb, r, 18, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r, 18, 0x70);
        ui_text_vc(fb, r.x + r.width / 2, r.y + r.height / 2, 20, labels[i], EPD_DRAW_ALIGN_CENTER, false);
    }
    const char *nav[] = {"上一页", "完成", "下一页"};
    char page[48];
    snprintf(page, sizeof(page), ui_tr("%d / %d 页"), leaf + 1, leaves());
    ui_text_vc(fb, 342, 1072, 20, page, EPD_DRAW_ALIGN_CENTER, false);
    for (int i = 0; i < 3; ++i) {
        EpdRect r = bulk_nav_rect(i);
        bool available = i == 1 || (i == 0 ? leaf > 0 : leaf + 1 < leaves());
        ui_fill_round_rect(fb, r, 20, i == 1 ? 0x20 : UI_GRAY_WHITE);
        ui_draw_control_frame(fb, r, 20, available ? 0x70 : 0xb0);
        ui_text_vc(fb, r.x + r.width / 2, r.y + r.height / 2, 25, nav[i], EPD_DRAW_ALIGN_CENTER, i == 1);
    }
    draw_batch_confirmation(fb);
}
static void save_progress(void) {
    if (s_view == OPENING || !s_text || !s_reader_session.book.path[0] || !book_layout_page_count() ||
        book_layout_page_is_hidden_image(s_reader_session.position.page) ||
        book_file_path_is_highlight_export(s_reader_session.book.path)) return;
    (void)book_excerpt_flush(s_reader_session.book.path);
    bool was_failed = s_save_failed;
    pending_progress_t* pending = pending_find(s_reader_session.book.path);
    if (!pending || book_progress_watch_invalidated(pending->watch)) { s_save_failed = true; return; }
    book_progress_t p = {
        .file_size = s_reader_session.book.file_size, .chapter = (uint16_t)s_reader_session.position.chapter,
        .byte_off = (uint32_t)reader_page_offset(s_reader_session.position.page),
        .px = (uint8_t)s_px, .pct = (uint8_t)percent(s_reader_session.position.page),
        .last_open_s = 0,
    };
    // 别把新会话当成已保存；存储版本变化后须重写书位，防止重试旧书改变当前书的最近顺序。
    // A fresh session is not saved yet. Reassert recency if the store changed, e.g. while retrying an older book.
    const bool checkpoint_stale = !pending->dirty &&
        (!pending->progress_saved || pending->persisted_revision != book_progress_revision());
    if (checkpoint_stale || pending->value.file_size != p.file_size || pending->value.chapter != p.chapter ||
        pending->value.byte_off != p.byte_off || pending->value.px != p.px || pending->value.pct != p.pct) {
        pending->value = p;
        pending->progress_saved = false;
        pending->dirty = true;
    }
    if (pending_flush(pending)) {
        s_unsaved = 0;
        s_save_failed = false;
        for (pending_progress_t* item = s_pending; item; item = item->next) if (item->dirty) s_save_failed = true;
    }
    else { if (!s_unsaved) s_unsaved = 1; s_save_failed = true; }
    if (was_failed != s_save_failed) invalidate_prep();
}
static void reader_progress_note_turn(bool chapter_changed) {
    // 新页还没推屏；跨章翻页立即标满待保存，同章累计到阈值，均由空闲轮询取届时的最新位置。
    // The new page isn't on screen yet. Chapter turns arm the checkpoint immediately while same-chapter turns saturate at the threshold; idle polling saves the then-current position.
    if (chapter_changed) s_unsaved = READER_PROGRESS_SAVE_TURNS;
    else if (s_unsaved < READER_PROGRESS_SAVE_TURNS) ++s_unsaved;
    s_progress_frame_ms = 0;
}
static void reader_progress_note_frame(bool ready) {
    s_progress_frame_ms = ready ? esp_timer_get_time() / 1000 : 0;
}
static app_redraw_t reader_progress_tick(const app_ctx_t *ctx) {
    const bool retry = s_save_failed;
    const bool reading = s_view == READING;
    if (!retry && (!reading || s_unsaved < READER_PROGRESS_SAVE_TURNS)) return APP_REDRAW_NONE;
    if (ctx->consumed || ctx->user_activity || ctx->pressed || ctx->released ||
        ctx->request_app || ctx->request_menu || ctx->request_return ||
        (ctx->touch && ctx->touch->touched) || usb_storage_active() ||
        ctx->now_ms - ctx->last_input_ms < READER_PROGRESS_IDLE_MS) return APP_REDRAW_NONE;
    if (reading && (!app_book_reader_body_visible() || s_dictionary_view.open || s_dictionary_notice_until ||
        s_reader_notice[0] || !s_progress_frame_ms || ctx->now_ms - s_progress_frame_ms < READER_PROGRESS_IDLE_MS))
        return APP_REDRAW_NONE;
    if (retry && ctx->now_ms - s_save_retry_ms < READER_PROGRESS_RETRY_MS) return APP_REDRAW_NONE;
    // 写盘与扫描仍须互斥；跳过当前输入窗口，不把写入挪到推屏返回的同一轮。
    // Flash writes and scanning still exclude each other; wait for idle rather than write in the presenting iteration.
    s_save_retry_ms = ctx->now_ms;
    if (retry) retry_progress();
    else TD_TIME("save_progress", save_progress());
    if (s_save_failed == retry) return APP_REDRAW_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static void invalidate_prep(void) { reader_prefetch_invalidate(); }


// 目录使用系统字体；切换前等待预渲染结束，回正文时恢复阅读字体与字形缓存。
// The directory uses the system face; join painting before switching and restore the reader face on return.
static void set_reader_view(book_view_t view) {
    dictionary_cancel();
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

/* ---- 阅读工具层 / Reader overlays ---- */
static void bookmark_key(const char* path, char key[11]) {
    uint32_t hash = UINT32_C(2166136261);
    for (const unsigned char* p = (const unsigned char*)path; *p; ++p)
        hash = (hash ^ *p) * UINT32_C(16777619);
    snprintf(key, 11, "m_%08lx", (unsigned long)hash);
}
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
static reader_bookmarks_unbounded_t *bookmark_alloc(uint32_t count) {
    size_t bytes = 0;
    if (!reader_bookmarks_unbounded_size(count, &bytes)) return NULL;
    reader_bookmarks_unbounded_t *marks = calloc(1, bytes);
    if (!marks) return NULL;
    marks->magic = UINT32_C(0x52504d33);
    marks->count = count;
    return marks;
}
static reader_bookmarks_unbounded_t *bookmark_from_legacy(const legacy_reader_bookmark_t *old) {
    if (!old) return NULL;
    reader_bookmarks_unbounded_t *marks = bookmark_alloc(1);
    if (!marks) return NULL;
    marks->file_size = old->file_size;
    copy_text(marks->path, sizeof(marks->path), old->path);
    marks->entries[0] = (reader_bookmark_entry_t){.chapter = old->chapter, .byte_off = old->byte_off};
    return marks;
}
static reader_bookmarks_unbounded_t *bookmark_from_v2(const reader_bookmarks_t *old) {
    if (!old || old->count > BOOKMARK_LEGACY_MAX) return NULL;
    reader_bookmarks_unbounded_t *marks = bookmark_alloc(old->count);
    if (!marks) return NULL;
    marks->file_size = old->file_size;
    copy_text(marks->path, sizeof(marks->path), old->path);
    memcpy(marks->entries, old->entries, (size_t)old->count * sizeof(old->entries[0]));
    return marks;
}
static esp_err_t bookmark_read_handle(nvs_handle_t h, reader_bookmarks_unbounded_t **out) {
    const char *path = s_reader_session.book.path;
    char key[11]; bookmark_key(path, key);
    size_t size = 0;
    esp_err_t err = nvs_get_blob(h, key, NULL, &size);
    if (err != ESP_OK) return err == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NOT_FOUND : err;
    if (size < sizeof(uint32_t)) return ESP_ERR_INVALID_STATE;
    void *raw = malloc(size);
    if (!raw) return ESP_ERR_NO_MEM;
    err = nvs_get_blob(h, key, raw, &size);
    if (err == ESP_OK) {
        reader_bookmarks_unbounded_t *v3 = raw;
        reader_bookmarks_t *v2 = raw;
        legacy_reader_bookmark_t *v1 = raw;
        const char *owner = reader_bookmarks_owner(raw, size);
        if (!owner || strcmp(owner, path)) err = ESP_ERR_INVALID_STATE;
        else if (v3->file_size != s_reader_session.book.file_size) err = ESP_ERR_INVALID_SIZE;
        else if (out) {
            if (v3->magic == UINT32_C(0x52504d33)) { *out = v3; raw = NULL; }
            else *out = v2->magic == UINT32_C(0x52504d32) ? bookmark_from_v2(v2) : bookmark_from_legacy(v1);
            if (!*out) err = ESP_ERR_NO_MEM;
        }
    }
    free(raw);
    return err;
}
static bool bookmark_card_book(void) {
    return !strncmp(s_reader_session.book.path, "/sdcard/", 8);
}
static esp_err_t bookmark_legacy_erase(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open("rp_marks", NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    err = bookmark_read_handle(h, NULL);
    nvs_close(h);
    if (err == ESP_ERR_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK && err != ESP_ERR_INVALID_SIZE) return err;
    err = nvs_open("rp_marks", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    char key[11]; bookmark_key(s_reader_session.book.path, key);
    err = nvs_erase_key(h, key);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
// 仅迁移当前已挂载 TF 卡上文件存在且大小匹配的旧 NVS 书签；内置书、异卡或损坏侧车一律保留不动。
// Migrate only legacy NVS bookmarks whose TF-card book is present with matching size; leave internal books, other cards, and corrupt sidecars untouched.
static size_t bookmark_migrate_card_nvs(void) {
    size_t migrated = 0;
    for (unsigned pass = 0; pass < 16; ++pass) {
        nvs_handle_t h;
        if (nvs_open("rp_marks", NVS_READONLY, &h) != ESP_OK) break;
        char erase_keys[16][16];
        size_t erase_count = 0;
        nvs_iterator_t it = NULL;
        for (esp_err_t next = nvs_entry_find_in_handle(h, NVS_TYPE_ANY, &it);
             next == ESP_OK && erase_count < 16; next = nvs_entry_next(&it)) {
            nvs_entry_info_t info = {0};
            if (nvs_entry_info(it, &info) != ESP_OK) continue;
            if (info.type != NVS_TYPE_BLOB || strncmp(info.key, "m_", 2) || strlen(info.key) != 10) continue;
            size_t size = 0;
            if (nvs_get_blob(h, info.key, NULL, &size) != ESP_OK || size < sizeof(uint32_t) || size > 65536u) continue;
            void *raw = malloc(size);
            if (!raw) break;
            if (nvs_get_blob(h, info.key, raw, &size) != ESP_OK) { free(raw); continue; }
            const char *owner = reader_bookmarks_owner(raw, size);
            char expected[11];
            if (!owner || strncmp(owner, "/sdcard/", 8)) { free(raw); continue; }
            bookmark_key(owner, expected);
            if (strcmp(expected, info.key)) { free(raw); continue; }
            uint32_t magic = 0, file_size = 0;
            memcpy(&magic, raw, sizeof(magic));
            if (magic == UINT32_C(0x52504d33)) file_size = ((const reader_bookmarks_unbounded_t *)raw)->file_size;
            else if (magic == UINT32_C(0x52504d32)) file_size = ((const reader_bookmarks_t *)raw)->file_size;
            else if (magic == UINT32_C(0x52504d31)) file_size = ((const legacy_reader_bookmark_t *)raw)->file_size;
            else { free(raw); continue; }
            struct stat st;
            if (stat(owner, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0 ||
                (uint64_t)st.st_size != (uint64_t)file_size) {
                free(raw);
                continue;
            }
            reader_bookmarks_unbounded_t *existing = NULL;
            esp_err_t load_err = book_bookmark_store_load(owner, file_size, &existing);
            free(existing);
            bool ready_to_erase = false;
            if (load_err == ESP_OK) {
                ready_to_erase = true;
            } else if (load_err == ESP_ERR_NOT_FOUND) {
                reader_bookmarks_unbounded_t *converted = NULL;
                const reader_bookmarks_unbounded_t *marks = NULL;
                if (magic == UINT32_C(0x52504d33)) marks = raw;
                else if (magic == UINT32_C(0x52504d32)) marks = converted = bookmark_from_v2(raw);
                else marks = converted = bookmark_from_legacy(raw);
                if (marks && (!marks->count || book_bookmark_store_save(marks) == ESP_OK))
                    ready_to_erase = true;
                free(converted);
            }
            free(raw);
            if (ready_to_erase) copy_text(erase_keys[erase_count++], sizeof(erase_keys[0]), info.key);
        }
        if (it) nvs_release_iterator(it);
        nvs_close(h);
        if (!erase_count) break;
        if (nvs_open("rp_marks", NVS_READWRITE, &h) != ESP_OK) break;
        size_t erased = 0;
        for (size_t i = 0; i < erase_count; ++i) {
            if (nvs_erase_key(h, erase_keys[i]) == ESP_OK) ++erased;
        }
        esp_err_t commit_err = erased ? nvs_commit(h) : ESP_OK;
        nvs_close(h);
        if (commit_err != ESP_OK || !erased) break;
        migrated += erased;
        if (erase_count < 16) break;
    }
    return migrated;
}
static esp_err_t bookmark_load(reader_bookmarks_unbounded_t **out) {
    *out = NULL;
    if (!s_reader_session.book.path[0]) return ESP_ERR_INVALID_ARG;
    if (bookmark_card_book()) {
        esp_err_t err = book_bookmark_store_load(s_reader_session.book.path, s_reader_session.book.file_size, out);
        if (err == ESP_ERR_INVALID_SIZE) return ESP_ERR_NOT_FOUND;
        if (err != ESP_ERR_NOT_FOUND) return err;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open("rp_marks", NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_ERR_NOT_FOUND;
    if (err != ESP_OK) return err;
    err = bookmark_read_handle(h, out);
    nvs_close(h);
    return err == ESP_ERR_INVALID_SIZE ? ESP_ERR_NOT_FOUND : err;
}
static esp_err_t bookmark_save_current(const reader_bookmarks_unbounded_t *marks) {
    if (bookmark_card_book()) {
        esp_err_t err = book_bookmark_store_save(marks);
        // 已提交的卡记录优先；旧键清理失败可在后续编辑重试。/ The committed file wins; later edits can retry legacy cleanup.
        if (err == ESP_OK) (void)bookmark_legacy_erase();
        return err;
    }
    nvs_handle_t h;
    esp_err_t err = nvs_open("rp_marks", NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    char key[11]; bookmark_key(s_reader_session.book.path, key);
    size_t bytes;
    err = reader_bookmarks_unbounded_size(marks->count, &bytes) ? nvs_set_blob(h, key, marks, bytes) : ESP_ERR_INVALID_SIZE;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}
static esp_err_t bookmark_remove_current(void) {
    // 先清旧键，避免最后一个卡书签删除后复活。/ Clear legacy first so removing the last card bookmark cannot resurrect it.
    esp_err_t err = bookmark_legacy_erase();
    return err == ESP_OK && bookmark_card_book() ? book_bookmark_store_remove(s_reader_session.book.path) : err;
}
static void bookmark_selection_clear(void) {
    free(s_bookmark_selection_bits);
    s_bookmark_selection_bits = NULL;
    s_bookmark_selection_bytes = 0;
}
static bool bookmark_selection_prepare(size_t count) {
    size_t bytes = count / 8 + (count % 8 != 0);
    if (bytes == s_bookmark_selection_bytes) return true;
    uint8_t *next = bytes ? calloc(1, bytes) : NULL;
    if (bytes && !next) return false;
    free(s_bookmark_selection_bits);
    s_bookmark_selection_bits = next;
    s_bookmark_selection_bytes = bytes;
    return true;
}
static bool bookmark_selected_at(size_t index) {
    return s_bookmark_selection_bits && index / 8u < s_bookmark_selection_bytes &&
        (s_bookmark_selection_bits[index / 8u] & (uint8_t)(1u << (index % 8u)));
}
static void bookmark_selected_set(size_t index, bool selected) {
    if (!s_bookmark_selection_bits || index / 8u >= s_bookmark_selection_bytes) return;
    uint8_t mask = (uint8_t)(1u << (index % 8u));
    if (selected) {
        s_bookmark_selection_bits[index / 8u] |= mask;
    } else s_bookmark_selection_bits[index / 8u] &= (uint8_t)~mask;
}
// 正文和预绘补画只查询开书时的快照；写入成功后才替换，不在绘制中读卡或 NVS。
// Body and prefetched chrome read the open book's snapshot; replace it only after successful writes, never read TF/NVS from the painter.
static void bookmark_snapshot_replace(reader_bookmarks_unbounded_t *marks) {
    free(s_reader_bookmarks);
    s_reader_bookmarks = marks;
}
static void bookmark_snapshot_load(void) {
    reader_bookmarks_unbounded_t *marks = NULL;
    (void)bookmark_load(&marks);
    bookmark_snapshot_replace(marks);
}
typedef struct {
    size_t start, end;
    bool last;
} bookmark_page_span_t;

static bookmark_page_span_t bookmark_page_span(size_t page, size_t pages) {
    return (bookmark_page_span_t){book_layout_page_start_offset(page),
                                  book_layout_page_start_offset(page + 1), page + 1 == pages};
}
// 书签跟随字节锚点而不是页号；重排后仍落在包含该位置的页上。
// Match the page containing the byte anchor, not the old page number, after reflow.
static bool bookmark_in_span(const reader_bookmark_entry_t *mark, bookmark_page_span_t span) {
    return mark->chapter == s_reader_session.position.chapter && mark->byte_off >= span.start &&
        (mark->byte_off < span.end || (span.last && mark->byte_off == span.end));
}
static bool bookmark_page_marked(size_t page) {
    if (!s_reader_bookmarks || !s_reader_bookmarks->count) return false;
    const size_t pages = book_layout_page_count();
    if (page >= pages) return false;
    const bookmark_page_span_t span = bookmark_page_span(page, pages);
    for (size_t i = 0; i < s_reader_bookmarks->count; ++i)
        if (bookmark_in_span(&s_reader_bookmarks->entries[i], span)) return true;
    return false;
}
static bool bookmark_is_current(void) {
    return bookmark_page_marked(s_reader_session.position.page);
}
static size_t bookmark_count(void) {
    reader_bookmarks_unbounded_t *marks = NULL;
    if (bookmark_load(&marks) != ESP_OK) return 0;
    size_t count = marks->count;
    free(marks);
    return count;
}
static int bookmark_row_step(void) {
    int scale=app_settings_system_font_size();
    if(scale<100)scale=100;
    if(scale>200)scale=200;
    return 82+(scale-100)/2;
}
static int bookmark_rows(void) { return (s_bookmark_edit?424:492)/bookmark_row_step(); }
static EpdRect bookmark_row_rect(int row) {
    int step=bookmark_row_step();
    return (EpdRect){36,656+row*step,612,step-10};
}
static int bookmark_pages(size_t count) {
    return count ? ((int)count + bookmark_rows() - 1) / bookmark_rows() : 1;
}
static size_t bookmark_selected_count(void) {
    size_t count = 0;
    for (size_t i = 0; i < s_bookmark_selection_bytes; ++i) {
        uint8_t bits = s_bookmark_selection_bits[i];
        while (bits) { count += bits & 1u; bits >>= 1; }
    }
    return count;
}
static void bookmark_compact(reader_bookmarks_unbounded_t* marks) {
    size_t write = 0;
    for (size_t i = 0; i < marks->count; ++i)
        if (!bookmark_selected_at(i)) marks->entries[write++] = marks->entries[i];
    marks->count = (uint32_t)write;
}
static bool bookmark_delete_selected(void) {
    if (!bookmark_selected_count() || !s_reader_session.book.path[0]) return false;
    reader_bookmarks_unbounded_t *marks = NULL;
    if (bookmark_load(&marks) != ESP_OK) return false;
    bookmark_compact(marks);
    esp_err_t err = marks->count ? bookmark_save_current(marks) : bookmark_remove_current();
    if (err != ESP_OK) { free(marks); return false; }
    bookmark_snapshot_replace(marks);
    bookmark_selection_clear();
    s_bookmark_page = 0;
    s_bookmark_edit = marks->count != 0;
    return true;
}
static bool bookmark_save_failed(void) {
    copy_text(s_reader_notice, sizeof(s_reader_notice), "书签保存失败");
    s_reader_notice_until = esp_timer_get_time() / 1000 + 2200;
    return false;
}
static bool bookmark_toggle_current(void) {
    const size_t page = s_reader_session.position.page;
    const size_t pages = book_layout_page_count();
    if (!s_reader_session.book.path[0] || page >= pages) return false;
    const bookmark_page_span_t span = bookmark_page_span(page, pages);
    reader_bookmarks_unbounded_t *marks = NULL;
    esp_err_t loaded = bookmark_load(&marks);
    if (loaded == ESP_ERR_NOT_FOUND) {
        marks = bookmark_alloc(0);
        if (marks) {
            marks->file_size = s_reader_session.book.file_size;
            copy_text(marks->path, sizeof(marks->path), s_reader_session.book.path);
        }
    }
    if (!marks) return bookmark_save_failed();
    // 重排可把多个锚点合到同一页；取消时清除该页全部锚点，保留其他页和章节。
    // Reflow may merge anchors onto one page; clear all anchors on that page only.
    uint32_t keep = 0;
    for (uint32_t i = 0; i < marks->count; ++i) {
        if (!bookmark_in_span(&marks->entries[i], span)) marks->entries[keep++] = marks->entries[i];
    }
    if (keep != marks->count) {
        marks->count = keep;
    } else {
        uint32_t next_count = marks->count + 1u;
        size_t bytes = 0;
        if (next_count == 0 || !reader_bookmarks_unbounded_size(next_count, &bytes)) { free(marks); return bookmark_save_failed(); }
        reader_bookmarks_unbounded_t *grown = realloc(marks, bytes);
        if (!grown) { free(marks); return bookmark_save_failed(); }
        marks = grown;
        time_t now = time(NULL);
        marks->entries[marks->count++] = (reader_bookmark_entry_t){
            .chapter = (uint16_t)s_reader_session.position.chapter, .byte_off = (uint32_t)span.start,
            .saved_s = now >= 1704067200 ? (uint32_t)now : 0,
        };
    }
    esp_err_t err = marks->count ? bookmark_save_current(marks) : bookmark_remove_current();
    if (err != ESP_OK) { free(marks); return bookmark_save_failed(); }
    bookmark_snapshot_replace(marks);
    return true;
}

static void draw_reader_tool_icon(uint8_t* fb, int cx, int cy, int kind, bool selected) {
    // 阅读工具栏图标全部来自 Lucide；已保存的书签用带勾的一档区分未保存。
    // Reader toolbar icons all come from Lucide; a saved bookmark uses the check
    // variant for the saved state.
    static const ui_icon_t tools[] = {
        UI_ICON_LIST, UI_ICON_BOOKMARK, UI_ICON_TYPE,
        UI_ICON_SLIDERS_HORIZONTAL, UI_ICON_ELLIPSIS,
    };
    if (kind < 0 || kind >= BOOK_TOOL_COUNT) return;
    const ui_icon_t icon = kind == 1 && selected ? UI_ICON_BOOKMARK_CHECK : tools[kind];
    ui_draw_icon(fb, cx, cy, READER_TOOL_ICON_PX, icon, 0x38);
}

// 单行辅助文字保持在当前控件内；本机只使用当前活动字库，按原轮廓重新光栅化。
// Keep one-line UI text inside its slot, rasterizing native outlines in the existing active font.
static void reader_panel_text_vc(uint8_t *fb,int x,int cy,int px,const char *text,
                                  enum EpdFontFlags align,bool inverted) {
    int width=align==EPD_DRAW_ALIGN_LEFT?642-x:align==EPD_DRAW_ALIGN_RIGHT?x-42:
              2*(x<342?x-42:642-x);
    int left=align==EPD_DRAW_ALIGN_LEFT?x:align==EPD_DRAW_ALIGN_RIGHT?x-width:x-width/2;
    ui_text_box(fb,(EpdRect){left,cy-22,width,44},px,text,align,inverted);
}
static void reader_panel_text(uint8_t *fb,int x,int y,int px,const char *text,
                               enum EpdFontFlags align,bool inverted) {
    int height=ui_text_effective_px(px);if(height>44)height=44;
    reader_panel_text_vc(fb,x,y+height/2,px,text,align,inverted);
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

static void draw_pill_slider(uint8_t* fb, EpdRect r, const char* left, const char* right,
                             const char* value, int index, int count, int left_px, int right_px) {
    // 静止和拖动都只生成黑白像素，避免切换波形时重刷滑杆。/ Use binary pixels at rest and in motion to avoid a waveform settle.
    ui_draw_control_frame(fb, r, r.height / 2, UI_GRAY_BLACK);
    int cy = r.y + r.height / 2;
    ui_text_box_bw(fb,(EpdRect){r.x+12,cy-26,40,52},left_px,left,EPD_DRAW_ALIGN_CENTER,false);
    ui_text_box_bw(fb,(EpdRect){r.x+r.width-52,cy-26,40,52},right_px,right,EPD_DRAW_ALIGN_CENTER,false);
    int span = r.width - 128;
    int cx = r.x + 64 + (count > 1 ? span * index / (count - 1) : 0);
    EpdRect track = {r.x + 59, cy - 3, r.width - 118, 6};
    ui_draw_round_rect(fb, track, 3, UI_GRAY_BLACK);
    track.width = cx - track.x;
    if (track.width > 0) ui_fill_round_rect(fb, track, 3, UI_GRAY_BLACK);
    epd_fill_circle(cx, cy, 37, UI_GRAY_WHITE, fb);
    epd_draw_circle(cx, cy, 37, UI_GRAY_BLACK, fb);
    ui_text_box_bw(fb,(EpdRect){cx-31,cy-28,62,56},22,value,EPD_DRAW_ALIGN_CENTER,false);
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

static void draw_reader_size_slider(uint8_t *fb, int px) {
    char label[16];
    snprintf(label, sizeof(label), "%d", px);
    draw_pill_slider(fb, reader_slider_rect(0), "A", "A", label,
                     px - BOOK_PX_MIN, BOOK_PX_MAX - BOOK_PX_MIN + 1, 20, 31);
}

static void draw_reader_slider(uint8_t *fb, int slider, bool preview) {
    const int value = reader_slider_value(slider, preview);
    const EpdRect rect = reader_slider_rect(slider);
    char label[24];
    if (slider == 0) {
        draw_reader_size_slider(fb, value);
    } else if (slider <= 4) {
        static const char *const names[MARGIN_COUNT] = {"左", "右", "上", "下"};
        const int side = slider - 1;
        snprintf(label, sizeof(label), "%s%d", names[side], value);
        draw_pill_slider(fb, rect, "小", "大", label,
                         reader_margin_level_for(side, value), reader_margin_choices(side), 21, 21);
    } else if (slider == 5) {
        const int index = value < 110 ? 0 : value > 150 ? 40 : value - 110;
        draw_pill_slider(fb, rect, "紧", "松", "行距", index, 41, 21, 21);
    } else if (slider == 6) {
        snprintf(label, sizeof(label), ui_tr("段%d%%"), value);
        draw_pill_slider(fb, rect, "紧", "松", label, app_settings_book_paragraph_level((uint8_t)value), APP_BOOK_PARAGRAPH_COUNT, 21, 21);
    } else {
        snprintf(label, sizeof(label), ui_tr("字距%+d"), value + APP_BOOK_TRACK_MIN);
        draw_pill_slider(fb, rect, "紧", "松", label, value, APP_BOOK_TRACK_COUNT, 21, 21);
    }
}

static const char* font_friendly_name(const ttf_font_item_t* item) {
    return item ? ttf_font_localized_name(item->name) : "";
}

// 排版使用七个整行，放大界面文字时向上扩展；绘制和命中共用坐标。
// Seven full-width typography rows expand upward for larger UI text; paint and hits share bounds.
static int reader_ui_extra(int maximum) {
    int scale = app_settings_system_font_size();
    if (scale < 100) scale = 100;
    if (scale > 200) scale = 200;
    return (scale-100)*maximum/100;
}
static int reader_font_top(void) { return 388-reader_ui_extra(182); }
static EpdRect reader_font_card(int index) {
    if (index < 0 || index >= 7) return (EpdRect){0, 0, 0, 0};
    return (EpdRect){36, 616-reader_ui_extra(182)+index*(84+reader_ui_extra(26)),
                     612, 76+reader_ui_extra(26)};
}
#define s_font_card reader_font_card(0)
#define s_weight_card reader_font_card(1)
#define s_title_style_card reader_font_card(2)
#define s_layout_card reader_font_card(3)
#define s_bookfont_card reader_font_card(4)
#define s_rule_card reader_font_card(5)
#define s_antialias_card reader_font_card(6)
static void draw_reading_switch(uint8_t *fb, EpdRect track, bool on);
static const EpdRect s_rule_follow = {36, 924, 612, 112};
static const EpdRect s_rule_offset_up = {36, 1092, 190, 88};
static const EpdRect s_rule_offset_reset = {246, 1092, 192, 88};
static const EpdRect s_rule_offset_down = {458, 1092, 190, 88};

// 阅读背景选择面板已随 2026-10-25 入口迁移删除；本文件只保留背景的解码与绘制调用。
// The reading-background picker panel was removed when its entry moved to Settings on
// 2026-10-25; this file keeps only the background decode and paint calls.
// 字体名称复用已加载的阅读字库；不让UI字体选择规则把它换成内建界面字形。
// Preview the name in the loaded reader face, bypassing the built-in UI-face preference.
static void draw_reading_font_name(uint8_t *fb,EpdRect box,const char *name) {
    char shown[TTF_FONT_NAME_MAX];copy_text(shown,sizeof(shown),name);
    int prior_slot=ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    bool prior_aa=ttf_get_antialias();ttf_set_antialias(true);
    int px=ui_text_effective_px(27),above=0,below=0;
    while(px>1){
        ttf_measure_line_px(px,shown,&above,&below);
        if(above+below+2<=box.height)break;
        --px;
    }
    while(*shown && ttf_text_width_px(px,shown)>box.width){
        size_t n=strlen(shown)-1;
        while(n && ((unsigned char)shown[n]&0xc0)==0x80)--n;
        shown[n]=0;
    }
    ttf_measure_line_px(px,shown,&above,&below);
    ttf_draw_text_px(fb,box.x,box.y+box.height/2+(above-below)/2,px,shown,
                     EPD_DRAW_ALIGN_LEFT,UI_INK_BLACK,UI_INK_WHITE);
    ttf_set_antialias(prior_aa);ttf_font_select(prior_slot);
}
static void draw_font_pair(uint8_t *fb, EpdRect card, const char *title, const char *value, ui_icon_t icon) {
    ui_text_box(fb, (EpdRect){card.x+20, card.y+8, 244, card.height-16}, 27, title, EPD_DRAW_ALIGN_LEFT, false);
    EpdRect value_box = {card.x+278, card.y+8, card.width-332, card.height-16};
    if (!strcmp(title, "阅读字体")) draw_reading_font_name(fb, value_box, value);
    else ui_text_box(fb, value_box, 24, value, EPD_DRAW_ALIGN_RIGHT, false);
    ui_draw_icon(fb, card.x+card.width-20, card.y+card.height/2, 26,
                 icon, 0x38);
    ui_hairline(fb, card.y+card.height-1, card.x+20, card.width-40, 0xa0);
}
static void reader_weight_value(char *out,size_t size,int steps){
    if(!steps){snprintf(out,size,ui_tr("标准"));return;}
    unsigned amount=steps<0?-steps:steps,whole=amount/16,fraction=(amount%16)*625;
    snprintf(out,size,"%c%u.%04u",steps<0?'-':'+',whole,fraction);
    size_t n=strlen(out);while(n&&out[n-1]=='0')out[--n]=0;if(n&&out[n-1]=='.')out[--n]=0;
}
static void draw_font_settings(uint8_t* fb) {
    bool prior_aa=ttf_get_antialias();ttf_set_antialias(true);
    draw_sheet(fb, reader_font_top(), "字体与排版");
    draw_sheet_back(fb, reader_font_top());
    ui_reader_presets_draw_entry(fb, reader_font_top(), s_presets_loaded && s_presets_card_mounted &&
                                 reader_preset_used_count(&s_presets_store) > 0);
    draw_reader_size_slider(fb, s_px);
    draw_font_pair(fb, s_font_card, "阅读字体", ttf_font_display_name(), UI_ICON_CHEVRON_RIGHT);
    char weight_value[20];reader_weight_value(weight_value,sizeof(weight_value),app_settings_book_weight_fine());
    draw_font_pair(fb, s_weight_card, "字重", weight_value, UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, s_title_style_card, "标题样式", reader_title_style_name(app_settings_book_title_style()), UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, s_layout_card, "行距与边距", "段距 · 缩进", UI_ICON_CHEVRON_RIGHT);
    const EpdRect row = s_bookfont_card;
    ui_text_box(fb, (EpdRect){row.x+20, row.y+8, row.width-130, row.height-16}, 27, "书内字体", EPD_DRAW_ALIGN_LEFT, false);
    draw_reading_switch(fb, (EpdRect){row.x+row.width-90, row.y+row.height/2-19, 69, 39}, app_settings_book_fonts());
    ui_hairline(fb, row.y+row.height-1, row.x+20, row.width-40, 0xa0);
    const bool night_locked = reader_night_active();
    const app_book_antialias_t aa = night_locked ? APP_BOOK_AA_OFF : app_settings_book_antialias();
    draw_font_pair(fb, s_antialias_card, "抗锯齿",
                   aa == APP_BOOK_AA_WEAK ? "弱" : aa == APP_BOOK_AA_OFF ? "关闭" : "标准",
                   night_locked ? UI_ICON_LOCK : UI_ICON_ROTATE_CW);
    static const char *const rule_names[] = {"无", "虚线", "点线", "实线"};
    draw_font_pair(fb, s_rule_card, "阅读线", rule_names[app_settings_book_reading_line()], UI_ICON_CHEVRON_RIGHT);
    ttf_set_antialias(prior_aa);
}

static void draw_reader_more(uint8_t *fb) {
    char bg_summary[64];
    char hl_summary[48];
    const bool night_locked = reader_night_active();
    if (!strncmp(s_reader_session.book.path, "/sdcard/", 8) && !book_is_epub_comic()) {
        if (s_highlights_loaded && s_highlights.count)
            snprintf(hl_summary, sizeof(hl_summary), ui_tr("共 %u 条"), (unsigned)s_highlights.count);
        else
            copy_text(hl_summary, sizeof(hl_summary), "查看与管理");
    } else {
        copy_text(hl_summary, sizeof(hl_summary), "仅支持 TF 卡书籍");
    }
    draw_sheet(fb, reader_more_top(), "更多");
    draw_sheet_back(fb, reader_more_top());
    draw_font_pair(fb, reader_more_rect(0), "阅读统计", "时长与翻页", UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, reader_more_rect(1), "书签列表", "已保存的位置", UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, reader_more_rect(2), "划线笔记", hl_summary, UI_ICON_CHEVRON_RIGHT);
    draw_font_pair(fb, reader_more_rect(3), "阅读背景", night_locked ? "夜间暂停" :
                   ui_reader_bg_settings_summary(bg_summary, sizeof(bg_summary)), night_locked ? UI_ICON_LOCK : UI_ICON_CHEVRON_RIGHT);
#if MOGO_READER_NIGHT_27
    if (reader_night_switch_visible())
        draw_font_pair(fb, reader_more_rect(4), "夜间模式", night_locked ? "开启" : "关闭", UI_ICON_CHEVRON_RIGHT);
#endif
}

static void draw_reader_background_sheet(uint8_t *fb) {
    draw_sheet(fb, UI_READER_BG_SHEET_TOP, "阅读背景");
    draw_sheet_back(fb, UI_READER_BG_SHEET_TOP);
    ui_reader_bg_sheet_render(fb);
}

/* ---- 阅读排版样式抽屉绘制与状态辅助 / Reader typography presets drawer ---- */

static void reader_presets_reset_state(bool clear_cache) {
    s_preset_modal = UI_PRESET_MODAL_NONE;
    s_preset_modal_slot = -1;
    s_preset_pressed_more = -1;
    s_preset_feedback_pending = false;
    s_preset_sheet_partial_pending = false;
    s_preset_apply_pending = -1;
    s_preset_notice[0] = 0;
    if (clear_cache) {
        s_presets_loaded = false;
        s_presets_card_mounted = false;
        reader_preset_store_init(&s_presets_store);
    }
}

static void reader_presets_refresh_from_card(void) {
    board_sd_info_t sd = {0};
    board_sd_get_info(&sd);
    const bool mounted = sd.present && sd.mounted && !usb_storage_active();
    s_presets_card_mounted = mounted;
    if (!mounted) {
        s_presets_loaded = false;
        reader_preset_store_init(&s_presets_store);
        return;
    }
    if (!s_presets_loaded)
        s_presets_loaded = reader_preset_store_load(&s_presets_store) == ESP_OK;
}

static ui_reader_presets_view_t reader_presets_build_view(void) {
    ui_reader_presets_view_t view = {
        .store = (s_presets_loaded && s_presets_card_mounted) ? &s_presets_store : NULL,
        .card_mounted = s_presets_card_mounted,
        .active_slot = (s_presets_loaded && s_presets_card_mounted)
            ? reader_preset_find_matching_current(&s_presets_store) : -1,
        .pressed_more_slot = s_preset_pressed_more,
        .modal = s_preset_modal,
        .modal_slot = s_preset_modal_slot,
        .notice = s_preset_notice,
    };
    return view;
}

static void draw_reader_presets_sheet(uint8_t *fb) {
    bool prior_aa = ttf_get_antialias();
    ttf_set_antialias(true);
    draw_sheet(fb, UI_READER_PRESETS_SHEET_TOP, "排版预设");
    draw_sheet_back(fb, UI_READER_PRESETS_SHEET_TOP);
    const ui_reader_presets_view_t view = reader_presets_build_view();
    ui_reader_presets_draw(fb, &view);
    ttf_set_antialias(prior_aa);
}

static app_redraw_t reader_presets_paint_more_feedback(app_ctx_t *ctx, int slot, bool pressed) {
    if (!ctx || !ctx->fb || slot < 0 || slot >= READER_PRESET_SLOTS) return APP_REDRAW_NONE;
    const bool active = s_presets_loaded && s_presets_card_mounted &&
                        reader_preset_find_matching_current(&s_presets_store) == slot;
    lock_draw();
    ui_reader_presets_draw_more_button(ctx->fb, slot, active, pressed);
    unlock_draw();
    s_area = ui_reader_presets_more_rect(slot);
    s_preset_feedback_pending = true;
    return APP_REDRAW_AREA;
}

static app_redraw_t reader_presets_sheet_redraw(void) {
    s_preset_sheet_partial_pending = true;
    return APP_REDRAW_AREA;
}

static EpdRect reader_weight_rect(int index) { return (EpdRect){index?542:56,909,86,86}; }
static int reader_weight_step(int x,int y) {
    if(ui_rect_hit(reader_weight_rect(0),x,y))return -1;
    if(ui_rect_hit(reader_weight_rect(1),x,y))return 1;
    return 0;
}
static void draw_weight_settings(uint8_t *fb) {
    draw_sheet(fb, 580, "字重");
    draw_sheet_back(fb, 580);
    reader_panel_text_vc(fb, 342, 730, 22, "调整阅读文字粗细", EPD_DRAW_ALIGN_CENTER, false);
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    int weight=app_settings_book_weight_fine(),prior_weight=ttf_get_stroke_adjust_fine();
    ttf_set_stroke_adjust_fine(weight);
    ttf_draw_text_px(fb, 342, 833, 48, ui_tr("阅读文字 Aa 123"), EPD_DRAW_ALIGN_CENTER, 0, 15);
    ttf_set_stroke_adjust_fine(prior_weight);
    ui_fill_round_rect(fb,(EpdRect){36,895,612,114},57,0xe0);
    ui_draw_control_frame(fb,(EpdRect){36,895,612,114},57,0x30);
    for(int i=0;i<2;++i){EpdRect control=reader_weight_rect(i);epd_fill_circle(control.x+43,952,43,UI_GRAY_WHITE,fb);ui_draw_control_frame(fb,control,43,0x30);}
    ui_fill_rect_fast((EpdRect){87,951,24,3},weight<=-APP_BOOK_WEIGHT_FINE_MAX?UI_GRAY_LIGHT:UI_GRAY_BLACK,fb);
    ui_fill_rect_fast((EpdRect){573,951,24,3},weight>=APP_BOOK_WEIGHT_FINE_MAX?UI_GRAY_LIGHT:UI_GRAY_BLACK,fb);
    ui_fill_rect_fast((EpdRect){584,941,3,24},weight>=APP_BOOK_WEIGHT_FINE_MAX?UI_GRAY_LIGHT:UI_GRAY_BLACK,fb);
    char value[20];reader_weight_value(value,sizeof(value),weight);
    reader_panel_text_vc(fb,342,936,44,value,EPD_DRAW_ALIGN_CENTER,false);
    reader_panel_text_vc(fb,342,975,20,"像素 · 每次 1/16",EPD_DRAW_ALIGN_CENTER,false);
    reader_panel_text_vc(fb, 342, 1030, 20, "标准保留字体原始笔画", EPD_DRAW_ALIGN_CENTER, false);
    reader_panel_text_vc(fb, 342, 1070, 20, "同时适用于导入字体和书内字体", EPD_DRAW_ALIGN_CENTER, false);
}

static EpdRect rule_style_rect(int index) {
    return (EpdRect){36 + index * 156, 788, 144, 120};
}

static void draw_rule_settings(uint8_t *fb) {
    const int top = 580;
    draw_sheet(fb, top, "阅读线");
    draw_sheet_back(fb, top);
    reader_panel_text(fb, 42, 741, 21, "选择样式", EPD_DRAW_ALIGN_LEFT, false);
    static const char *const names[] = {"无", "虚线", "点线", "实线"};
    int selected = app_settings_book_reading_line();
    for (int i = 0; i < 4; ++i) {
        EpdRect card = rule_style_rect(i);
        bool active = selected == i;
        ui_fill_round_rect(fb, card, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, card, 20, UI_GRAY_BLACK);
        if (active) {
            ui_draw_control_frame(fb, (EpdRect){card.x+2, card.y+2, card.width-4, card.height-4}, 18, UI_GRAY_BLACK);
            epd_fill_circle(card.x+card.width-20, card.y+36, 11, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, card.x+card.width-20, card.y+36, 18, UI_ICON_CHECK, UI_GRAY_WHITE);
        }
        ui_text_box(fb, (EpdRect){card.x+8, card.y+10, card.width-48, 54}, 24, names[i], EPD_DRAW_ALIGN_CENTER, false);
        if (i) {
            int start = card.x + 25, end = card.x + card.width - 25;
            int span = i == 1 ? 12 : i == 2 ? 3 : end - start;
            int step = i == 1 ? 20 : i == 2 ? 13 : end - start;
            for (int x = start; x < end; x += step)
                ui_fill_rect_fast((EpdRect){x, card.y + 83, x + span <= end ? span : end - x, 2}, UI_GRAY_BLACK, fb);
        } else ui_text_box(fb, (EpdRect){card.x+8, card.y+64, card.width-16, 46}, 17, "不显示", EPD_DRAW_ALIGN_CENTER, false);
    }
    bool follow = app_settings_book_reading_line_follow_text();
    ui_text_box(fb, (EpdRect){s_rule_follow.x+20, s_rule_follow.y+6, 480, 46}, 27, "跟随正文", EPD_DRAW_ALIGN_LEFT, false);
    ui_text_box(fb, (EpdRect){s_rule_follow.x+20, s_rule_follow.y+58, 480, 44}, 19,
                follow ? "仅显示在文字下方" : "沿正文区域铺满整行", EPD_DRAW_ALIGN_LEFT, false);
    draw_reading_switch(fb, (EpdRect){558, s_rule_follow.y+36, 69, 39}, follow);
    ui_hairline(fb, s_rule_follow.y+s_rule_follow.height-1, 56, 572, 0xa0);
    char offset[36];
    snprintf(offset, sizeof(offset), ui_tr("上下位置  %+d"), app_settings_book_reading_line_offset());
    ui_text_box(fb, (EpdRect){42, 1042, 600, 42}, 21, selected ? offset : "选择样式后可调整位置", EPD_DRAW_ALIGN_LEFT, false);
    const EpdRect controls[] = {s_rule_offset_up, s_rule_offset_reset, s_rule_offset_down};
    const char *const labels[] = {"上移 2px", "恢复居中", "下移 2px"};
    for (int i = 0; i < 3; ++i) {
        ui_fill_round_rect(fb, controls[i], 20, selected ? 0xe0 : 0xf0);
        ui_draw_control_frame(fb, controls[i], 20, selected ? 0x60 : 0xa0);
        ui_text_box(fb, (EpdRect){controls[i].x+8, controls[i].y+8, controls[i].width-16, controls[i].height-16},
                    22, labels[i], EPD_DRAW_ALIGN_CENTER, false);
    }
}

// 底部返回按钮移除后拉开滑杆和缩进控件间距；标题样式已提升至排版主面板。
// Spread sliders and indent controls into the reclaimed footer; heading style opens from Typography.
#define READER_LAYOUT_SHEET_TOP 420

static EpdRect indent_choice_rect(int index) { return (EpdRect){214 + index * 108, 952, 100, 80}; }
static EpdRect indent_adjust_rect(int index) {
    const EpdRect controls[] = {{214,1064,100,96}, {322,1064,208,96}, {538,1064,100,96}};
    return controls[index];
}
static int indent_adjust_hit(int x, int y) {
    for(int i=0;i<3;++i){
        EpdRect r=indent_adjust_rect(i);
        r.x-=4;r.width+=8;r.y-=6;r.height+=16;
        if(ui_rect_hit(r,x,y))return i;
    }
    return -1;
}
static void reader_indent_hold_cancel(void) {
    memset(&s_indent_hold,0,sizeof(s_indent_hold));
    s_indent_feedback_pending=false;
}
static void draw_indent_adjustments(uint8_t *fb) {
    bool preview=s_indent_hold.active&&!s_indent_hold.cancelled;
    int value=preview?s_indent_hold.value:app_settings_book_indent_adjust();
    char adjustment[28];snprintf(adjustment,sizeof(adjustment),ui_tr("%+d px · 复位"),value);
    const char *labels[]={"−",adjustment,"+"};
    for(int i=0;i<3;++i){
        EpdRect control=indent_adjust_rect(i);
        bool pressed=preview&&s_indent_hold.control==i;
        ui_fill_round_rect(fb,control,16,pressed?UI_GRAY_BLACK:0xf0);
        ui_draw_control_frame(fb,control,16,0x50);
        ui_text_box(fb,(EpdRect){control.x+8,control.y+5,control.width-16,control.height-10},i==1?22:31,labels[i],EPD_DRAW_ALIGN_CENTER,pressed);
    }
}
static app_redraw_t reader_indent_feedback(app_ctx_t *ctx) {
    ui_text_set_system_scale(true);draw_indent_adjustments(ctx->fb);ui_text_set_system_scale(false);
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
static void draw_layout_settings(uint8_t* fb) {
    const int top = READER_LAYOUT_SHEET_TOP;
    draw_sheet(fb, top, "排版设置");
    draw_sheet_back(fb, top);
    for (int i = 1; i < 8; ++i) draw_reader_slider(fb, i, false);
    EpdRect indent_row=indent_choice_rect(0);
    ui_text_box(fb,(EpdRect){42,indent_row.y,154,indent_row.height},24,"首行缩进",EPD_DRAW_ALIGN_LEFT,false);
    static const char* indent_names[] = {"无", "1字", "2字", "3字"};
    int indent = app_settings_book_indent();
    for (int i = 0; i < 4; ++i) {
        EpdRect choice = indent_choice_rect(i);
        bool selected = i == indent;
        ui_fill_round_rect(fb, choice, 16, selected ? UI_GRAY_BLACK : 0xe4);
        ui_draw_control_frame(fb, choice, 16, selected ? UI_GRAY_BLACK : 0x98);
        ui_text_box(fb,(EpdRect){choice.x+8,choice.y+5,choice.width-16,choice.height-10},23,indent_names[i],EPD_DRAW_ALIGN_CENTER,selected);
    }
    // 标签、长按与局部刷新共用微调行的高度。/ The label, hold hits and local refresh share the nudge row height.
    EpdRect adjust_row=indent_adjust_rect(0);
    ui_text_box(fb,(EpdRect){42,adjust_row.y,154,adjust_row.height},24,"缩进微调",EPD_DRAW_ALIGN_LEFT,false);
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
static void draw_reading_switch(uint8_t *fb, EpdRect track, bool on) {
    ui_reader_settings_switch(fb, track, on);
}
static void draw_reading_settings(uint8_t* fb) {
    draw_sheet(fb, reading_settings_top(), "阅读设置");
    draw_sheet_back(fb, reading_settings_top());
    const bool night_locked = reader_night_active();
    const ui_reader_settings_values_t values = {
        .system_font_size = app_settings_system_font_size(),
        .full_pages = app_settings_reader_full_pages(),
        .turn_effect = !night_locked && app_settings_reader_turn_effect(),
        .night_locked = night_locked,
        .vertical_turn = app_settings_reader_vertical_turn(),
        .grid_tap = app_settings_reader_tap_mode() == APP_READER_TAP_GRID,
        .statusbar = app_settings_reader_statusbar(),
        .hide_images = reader_images_hidden(),
        .vertical_text = app_settings_book_vertical(),
        .book_styles = app_settings_book_styles(),
        .touch_disabled = app_settings_reader_touch_disabled(),
        .group = s_reader_settings_group,
    };
    ui_reader_settings_draw(fb, &values);
}

static void draw_turn_settings(uint8_t *fb) {
    draw_sheet(fb, 270, "翻页模式");
    draw_sheet_back(fb, 270);
    ui_reader_turn_settings_draw(fb, app_settings_reader_tap_mode(), app_settings_reader_shake_turn());
}

static const char *reader_key_label(app_reader_key_action_t action) {
    static const char *const labels[APP_READER_KEY_COUNT] = {
        [APP_READER_KEY_PREV] = "上一页",
        [APP_READER_KEY_NEXT] = "下一页",
        [APP_READER_KEY_PREV_CHAPTER] = "上一章",
        [APP_READER_KEY_NEXT_CHAPTER] = "下一章",
        [APP_READER_KEY_TOOLS] = "阅读工具栏",
        [APP_READER_KEY_LEGACY_FULLSCREEN] = "阅读工具栏",
        [APP_READER_KEY_BACK] = "返回",
        [APP_READER_KEY_HOME] = "返回主页",
        [APP_READER_KEY_REFRESH] = "手动全刷",
        [APP_READER_KEY_NONE] = "不操作",
        // 旧测试固件存过的 7 是已撤销动作，按不操作显示。/ Stored 7 is the withdrawn action and reads as no-op.
        [APP_READER_KEY_LEGACY_BACK] = "不操作",
        [APP_READER_KEY_FRONTLIGHT] = "前光开关",
        [APP_READER_KEY_TOUCH] = "触摸开关",
        [APP_READER_KEY_OPEN_TOC] = "打开目录",
        [APP_READER_KEY_TOGGLE_BOOKMARK] = "切换书签",
        [APP_READER_KEY_SCREENSHOT] = "截屏",
        [APP_READER_KEY_LOCK] = "锁屏",
        [APP_READER_KEY_NIGHT] = "夜间模式",
    };
    return labels[action >= 0 && action < APP_READER_KEY_COUNT ? action : APP_READER_KEY_NONE];
}
static const char *reader_tap_label(app_reader_key_action_t action) {
    return action == APP_READER_KEY_TOOLS ? "工具栏" : reader_key_label(action);
}
static void draw_tap_grid(uint8_t *fb) {
    EpdRect cells[APP_READER_TAP_CELLS];
    const char *labels[APP_READER_TAP_CELLS];
    EpdRect body = body_rect();
    for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) {
        cells[i] = book_reader_grid_cell(body, i);
        labels[i] = reader_tap_label((app_reader_key_action_t)s_tap_draft[i]);
    }
    ui_reader_tap_grid_draw(fb, cells, labels, s_tap_selected, s_tap_error);
    if (s_tap_picker) {
        const char *options[UI_READER_TAP_ACTION_COUNT];
        int selected = -1;
        for (unsigned i = 0; i < UI_READER_TAP_ACTION_COUNT; ++i) {
            options[i] = reader_tap_label(s_tap_order[i]);
            if (s_tap_order[i] == (app_reader_key_action_t)s_tap_draft[s_tap_selected]) selected = (int)i;
        }
        ui_reader_tap_picker_draw(fb, (unsigned)s_tap_selected, options, selected);
    }
}
#define KEY_SETTINGS_TOP 300
#define KEY_ROW_COUNT 5
// 可见顺序遵循盖板；顶键在最右独立列出。绘制与命中共用几何。
// Follow the cover order, with the upper key last. Paint and hit testing share geometry.
static const unsigned s_reader_key_slots[] = {1, 0, 2, APP_KEY_UP};
static const char *const s_key_names[] = {"中键", "左键", "右键", "上键"};
static const char *const s_key_gestures[] = {"单击", "双击", "长按"};
static EpdRect reader_key_card(unsigned tab) { return (EpdRect){36 + (int)tab * 155, 422, 147, 112}; }
static EpdRect reader_key_row_rect(int row) {
    return row < 3 ? (EpdRect){36, 619 + row * 88, 612, 88} : (EpdRect){36, 970 + (row-3)*98, 612, 98};
}
static void draw_key_settings(uint8_t *fb) {
    draw_sheet(fb, KEY_SETTINGS_TOP, "按键控制");
    draw_sheet_back(fb, KEY_SETTINGS_TOP);
    for (unsigned tab = 0; tab < 4; ++tab) {
        EpdRect r = reader_key_card(tab);
        bool active = tab == s_key_tab;
        uint8_t ink = active ? UI_GRAY_WHITE : UI_GRAY_BLACK;
        if (active) ui_fill_round_rect(fb, r, 16, UI_GRAY_BLACK);
        else ui_draw_control_frame(fb, r, 16, 0xa0);
        int cx = r.x + r.width/2, cy = r.y + 33;
        if (!tab) {
            epd_draw_circle(cx,cy,11,ink,fb); epd_draw_circle(cx,cy,10,ink,fb);
        } else {
            ui_draw_icon(fb,cx,cy,27,tab == 1 ? UI_ICON_CHEVRON_LEFT : tab == 2 ? UI_ICON_CHEVRON_RIGHT : UI_ICON_CHEVRON_UP,ink);
        }
        ui_text_box(fb,(EpdRect){r.x+6,r.y+54,r.width-12,44},25,s_key_names[tab],EPD_DRAW_ALIGN_CENTER,active);
    }
    reader_panel_text_vc(fb,42,580,23,"按键动作",EPD_DRAW_ALIGN_LEFT,false);
    reader_panel_text_vc(fb,642,580,20,s_key_names[s_key_tab],EPD_DRAW_ALIGN_RIGHT,false);
    ui_draw_separator(fb,612,36,612,0x38);
    for (int row = 0; row < APP_KEY_GESTURES; ++row) {
        EpdRect r = reader_key_row_rect(row);
        int cy = r.y + r.height/2;
        // 节奏标记：一点、两点、一条长线。不靠灰度分辨手势。/ One dot, two dots, one bar: distinguish rhythms without gray tones.
        if (row == APP_KEY_HOLD) ui_fill_round_rect(fb,(EpdRect){52,cy-3,29,6},3,UI_GRAY_BLACK);
        else {
            epd_fill_circle(row == APP_KEY_DOUBLE ? 58 : 66,cy,4,UI_GRAY_BLACK,fb);
            if (row == APP_KEY_DOUBLE) epd_fill_circle(74,cy,4,UI_GRAY_BLACK,fb);
        }
        ui_text_box(fb,(EpdRect){100,r.y+12,178,64},28,s_key_gestures[row],EPD_DRAW_ALIGN_LEFT,false);
        const char *label = reader_key_label(app_settings_key_binding(s_reader_key_slots[s_key_tab], row));
        ui_text_box(fb,(EpdRect){284,r.y+12,304,64},26,label,EPD_DRAW_ALIGN_RIGHT,false);
        ui_draw_icon(fb,625,cy,20,UI_ICON_CHEVRON_RIGHT,0x48);
        ui_hairline(fb,r.y+r.height-1,36,612,0xb0);
    }
    reader_panel_text_vc(fb,42,933,23,"音量键",EPD_DRAW_ALIGN_LEFT,false);
    ui_draw_separator(fb,966,36,612,0x38);
    for (int row = 3; row < KEY_ROW_COUNT; ++row) {
        EpdRect r = reader_key_row_rect(row);
        bool on = row == 3 ? app_settings_reader_volume_turn() : app_settings_reader_volume_reverse();
        ui_text_box(fb,(EpdRect){52,r.y+(row==3?19:5),470,55},26,row==3?"音量键翻页":"音量键反向",EPD_DRAW_ALIGN_LEFT,false);
        if (row == 4) ui_text_box(fb,(EpdRect){52,r.y+54,470,36},21,on?"上键下一页，下键上一页":"上键上一页，下键下一页",EPD_DRAW_ALIGN_LEFT,false);
        draw_reading_switch(fb,(EpdRect){561,r.y+30,69,39},on);
        if (row == 3) ui_hairline(fb,r.y+r.height-1,36,612,0xb0);
    }
}
// 页面、章节、返回、工具与开关依次成对；仅调整展示，不改变持久化编号。
// Pair pages, chapters, destinations, tools and toggles without renumbering stored actions.
static const app_reader_key_action_t s_reader_key_order[] = {
    APP_READER_KEY_PREV, APP_READER_KEY_NEXT,
    APP_READER_KEY_PREV_CHAPTER, APP_READER_KEY_NEXT_CHAPTER,
    APP_READER_KEY_BACK, APP_READER_KEY_HOME,
    APP_READER_KEY_TOOLS, APP_READER_KEY_REFRESH,
    APP_READER_KEY_FRONTLIGHT, APP_READER_KEY_TOUCH,
    APP_READER_KEY_SCREENSHOT,
#if MOGO_READER_NIGHT_27
    APP_READER_KEY_NIGHT,
#endif
    APP_READER_KEY_NONE, APP_READER_KEY_LOCK,
};
#define KEY_ACTION_COUNT ((int)(sizeof(s_reader_key_order) / sizeof(s_reader_key_order[0])))

static int reader_key_action_count(void) {
    return KEY_ACTION_COUNT - (s_reader_key_slots[s_key_tab] != APP_KEY_UP);
}
static int reader_key_picker_top(void) {
    return UI_LOCK_HEIGHT / 2 - (reader_key_action_count() > 12 ? 56 : 0);
}
// 同一矩形用于绘制与点击；分组留白和列间距不接受点击。
// Share paint and hit bounds; gutters and group spacing are not tap targets.
static EpdRect reader_key_action_card(int index) {
    const int row = index / 2;
    const int y = reader_key_picker_top() + 100 + row * 72 + (row >= 2 ? 14 : 0);
    const int margin = 36, gap = 16, width = UI_LOCK_WIDTH - 2 * margin;
    const int column = (width - gap) / 2;
    const bool full_row = index % 2 == 0 && s_reader_key_order[index] == APP_READER_KEY_LOCK;
    return (EpdRect){margin + (index % 2) * (column + gap), y, full_row ? width : column, 64};
}
static void draw_key_picker(uint8_t *fb) {
    char title[96];
    snprintf(title, sizeof(title), "%s · %s", ui_tr(s_key_names[s_key_tab]), ui_tr(s_key_gestures[s_key_gesture]));
    draw_sheet(fb, reader_key_picker_top(), title);
    draw_sheet_back(fb, reader_key_picker_top());
    const app_reader_key_action_t current = app_settings_key_binding(s_reader_key_slots[s_key_tab], s_key_gesture);
    const ui_icon_t directions[] = {UI_ICON_CHEVRON_LEFT, UI_ICON_CHEVRON_RIGHT,
                                    UI_ICON_PAGER_CHEVRON_FIRST, UI_ICON_PAGER_CHEVRON_LAST};
    for (int i = 0; i < reader_key_action_count(); ++i) {
        const app_reader_key_action_t action = s_reader_key_order[i];
        const EpdRect r = reader_key_action_card(i);
        const int cy = r.y + r.height / 2;
        const bool selected = current == action;
        if (selected) {
            ui_draw_control_frame(fb, r, 10, UI_GRAY_BLACK);
            epd_fill_circle(r.x + r.width - 24, cy, 13, UI_GRAY_BLACK, fb);
            ui_draw_icon(fb, r.x + r.width - 24, cy, 18, UI_ICON_CHECK, UI_GRAY_WHITE);
        } else if (i < 4 || action == APP_READER_KEY_NONE) {
            ui_draw_round_rect(fb, r, 10, UI_GRAY_LIGHT);
        } else {
            ui_hairline(fb, r.y + r.height - 1, r.x, r.width, UI_GRAY_LIGHT);
        }
        int inset = 16;
        if (i < 4) {
            ui_draw_icon(fb, r.x + 29, cy, 25, directions[i], UI_GRAY_BLACK);
            inset = 56;
        }
        ui_text_box(fb, (EpdRect){r.x + inset, r.y + 6, r.width - inset - 46, r.height - 12},
                    28, reader_key_label(action), EPD_DRAW_ALIGN_LEFT, false);
    }
    reader_panel_text_vc(fb, 342, 1186, 20, s_reader_key_error[0] ? s_reader_key_error : "从底部上滑可随时打开阅读工具栏", EPD_DRAW_ALIGN_CENTER, false);
}

/* ---- 页眉页脚设置面板 / Header & footer chrome panels ---- */
// 显隐与高度共用一行，六槽、两条信息栏、进度条和恢复默认一屏可见。
// Visibility and height share each bar's row, keeping all six slots, both bars, progress and reset visible.
#define CHROME_SETTINGS_TOP (UI_LOCK_HEIGHT / 3)
#define CHROME_ROW_TOP (CHROME_SETTINGS_TOP + 104)
#define CHROME_ROW_HEIGHT 60
#define CHROME_ROW_GAP 4
#define CHROME_ROW_PITCH (CHROME_ROW_HEIGHT + CHROME_ROW_GAP)
#define CHROME_ROW_VISIBLE 10
#define CHROME_ROW_VIEW_HEIGHT (CHROME_ROW_VISIBLE * CHROME_ROW_HEIGHT + (CHROME_ROW_VISIBLE - 1) * CHROME_ROW_GAP)
#define CHROME_PROGRESS_ROW 8
#define CHROME_ROW_COUNT 10
#define CHROME_ROW_MAX_SCROLL ((CHROME_ROW_COUNT - CHROME_ROW_VISIBLE) * CHROME_ROW_PITCH)
#define CHROME_PICK_TOP 390
#define CHROME_PICK_PITCH 86
#define CHROME_PICK_HEIGHT 78
#define CHROME_PICK_VISIBLE 9
#define CHROME_PICK_VIEW_HEIGHT ((CHROME_PICK_VISIBLE - 1) * CHROME_PICK_PITCH + CHROME_PICK_HEIGHT)
// 显示顺序与存储枚举解耦：内容项在前，「不显示」压尾。/ Display order decouples from the stored
// enum: content items first, "blank" last.
static const app_reader_slot_item_t s_chrome_item_order[] = {
    APP_READER_SLOT_TITLE, APP_READER_SLOT_CHAPTER, APP_READER_SLOT_PAGE,
    APP_READER_SLOT_PAGE_PROGRESS, APP_READER_SLOT_PERCENT, APP_READER_SLOT_CLOCK,
    APP_READER_SLOT_BATTERY, APP_READER_SLOT_DATE, APP_READER_SLOT_ICON_BATTERY,
    APP_READER_SLOT_BATTERY_ICON, APP_READER_SLOT_BLANK,
};
#define READER_CHROME_ITEM_ROWS ((int)(sizeof(s_chrome_item_order) / sizeof(s_chrome_item_order[0])))
#define CHROME_PICK_MAX_SCROLL ((READER_CHROME_ITEM_ROWS - CHROME_PICK_VISIBLE) * CHROME_PICK_PITCH)
_Static_assert(CHROME_ROW_TOP >= CHROME_SETTINGS_TOP + 92, "chrome rows must clear the title");
_Static_assert(CHROME_ROW_TOP + CHROME_ROW_VIEW_HEIGHT <= 1174, "chrome rows must clear the hint");
_Static_assert(CHROME_PICK_TOP + CHROME_PICK_VIEW_HEIGHT <= 1156, "chrome picker must clear the hint");
static EpdRect chrome_row_rect(int row) {
    return (EpdRect){36, CHROME_ROW_TOP - s_chrome_scroll + row * CHROME_ROW_PITCH, 612, CHROME_ROW_HEIGHT};
}
static bool chrome_row_visible(EpdRect card, int top, int height) {
    return card.y >= top && card.y + card.height <= top + height;
}
// 视口外的整行不画；滚动量总是整行，所以不会出现半张卡片。
// Rows outside the viewport are skipped; the offset is always whole rows, so no card is partial.
static void draw_chrome_row(uint8_t *fb, int row) {
    static const char *const names[] = {"页眉左侧", "页眉中间", "页眉右侧",
                                        "页脚左侧", "页脚中间", "页脚右侧"};
    EpdRect card = chrome_row_rect(row);
    if (!chrome_row_visible(card, CHROME_ROW_TOP, CHROME_ROW_VIEW_HEIGHT)) return;
    const int cy = card.y + card.height / 2;
    ui_fill_round_rect(fb, card, 20, 0xf0);
    ui_draw_control_frame(fb, card, 20, 0x58);
    if (row == CHROME_ROW_COUNT - 1) {
        reader_panel_text_vc(fb, 342, cy, 26, "恢复默认布局", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    if (row == CHROME_PROGRESS_ROW) {
        ui_text_box(fb, (EpdRect){58, cy - 24, 300, 48}, 26, "页脚进度条", EPD_DRAW_ALIGN_LEFT, false);
        draw_reading_switch(fb, (EpdRect){556, cy - 19, 69, 39}, s_reader_progress_bar);
        return;
    }
    if (row == 6 || row == 7) {
        const unsigned bar = (unsigned)row - 6;
        char value[24];
        snprintf(value, sizeof(value), "%d px", s_chrome_height[bar]);
        ui_text_box(fb, (EpdRect){58, cy - 24, 140, 48}, 26,
                    bar ? "页脚" : "页眉", EPD_DRAW_ALIGN_LEFT, false);
        draw_reading_switch(fb, (EpdRect){218, cy - 19, 69, 39}, s_chrome_visible[bar]);
        ui_text_box(fb, (EpdRect){414, cy - 24, 140, 48}, 25, value, EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){338, cy - 27, 72, 54}, 30, "−", EPD_DRAW_ALIGN_CENTER, false);
        ui_text_box(fb, (EpdRect){566, cy - 27, 72, 54}, 30, "+", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    const app_reader_slot_item_t item = app_settings_reader_chrome_item((unsigned)row / 3, (unsigned)row % 3);
    ui_text_box(fb,(EpdRect){58,cy-24,238,48},26,names[row],EPD_DRAW_ALIGN_LEFT,false);
    ui_text_box(fb,(EpdRect){322,cy-24,270,48},25,reader_chrome_item_label(item),EPD_DRAW_ALIGN_RIGHT,false);
    ui_draw_icon(fb, 625, cy, 20, UI_ICON_CHEVRON_DOWN, 0x38);
}
static void draw_chrome_settings(uint8_t *fb) {
    draw_sheet(fb, CHROME_SETTINGS_TOP, "页眉页脚");
    draw_sheet_back(fb, CHROME_SETTINGS_TOP);
    for (int row = 0; row < CHROME_ROW_COUNT; ++row) draw_chrome_row(fb, row);
    reader_panel_text_vc(fb, 342, 1193, 21, s_chrome_error[0] ? s_chrome_error : "隐藏信息栏后，正文会自动填满空出的区域", EPD_DRAW_ALIGN_CENTER, false);
}
static EpdRect chrome_pick_card(int index) {
    return (EpdRect){36, CHROME_PICK_TOP - s_chrome_pick_scroll + index * CHROME_PICK_PITCH, 612, CHROME_PICK_HEIGHT};
}
static void draw_chrome_picker(uint8_t *fb) {
    static const char *const titles[2][3] = {
        {"页眉左侧内容", "页眉中间内容", "页眉右侧内容"},
        {"页脚左侧内容", "页脚中间内容", "页脚右侧内容"},
    };
    draw_sheet(fb, 270, titles[s_chrome_pick_bar < 2 ? s_chrome_pick_bar : 0]
                                 [s_chrome_pick_slot < 3 ? s_chrome_pick_slot : 0]);
    draw_sheet_back(fb, 270);
    const app_reader_slot_item_t current = app_settings_reader_chrome_item(s_chrome_pick_bar, s_chrome_pick_slot);
    for (int i = 0; i < READER_CHROME_ITEM_ROWS; ++i) {
        const app_reader_slot_item_t item = s_chrome_item_order[i];
        EpdRect card = chrome_pick_card(i);
        if (!chrome_row_visible(card, CHROME_PICK_TOP, CHROME_PICK_VIEW_HEIGHT)) continue;
        ui_fill_round_rect(fb, card, 20, current == item ? 0xd8 : UI_GRAY_WHITE);
        ui_draw_control_frame(fb, card, 20, 0x58);
        reader_panel_text_vc(fb, 58, card.y + 39, 27, reader_chrome_item_label(item), EPD_DRAW_ALIGN_LEFT, false);
        epd_draw_circle(608, card.y + 39, 11, UI_GRAY_BLACK, fb);
        if (current == item) epd_fill_circle(608, card.y + 39, 6, UI_GRAY_BLACK, fb);
    }
    reader_panel_text_vc(fb, 342, 1186, 20, s_chrome_error[0] ? s_chrome_error : "选择该位置显示的内容", EPD_DRAW_ALIGN_CENTER, false);
}
// 内容选择面板使用整行滚动；设置主面板十行全部可见。
// The content picker uses whole-row scrolling; all ten settings rows remain visible.
static app_redraw_t chrome_list_scroll(app_ctx_t *ctx, const ui_gesture_event_t *ev,
                                       int view_top, int view_height, int pitch, int max_scroll,
                                       int *scroll, bool *drag) {
    if (ev->y0 < view_top || ev->y0 >= view_top + view_height) return APP_REDRAW_NONE;
    if (*drag) {
        if (ev->type != UI_GESTURE_MOVE) *drag = false;
        return APP_REDRAW_NONE;
    }
    int dy = (int)ev->y - ev->y0, dx = (int)ev->x - ev->x0;
    int distance = dy < 0 ? -dy : dy;
    if (ev->type == UI_GESTURE_MOVE) {
        int across = dx < 0 ? -dx : dx;
        if (distance < 108 || distance <= across) return APP_REDRAW_NONE;
    }
    bool up = ev->type == UI_GESTURE_SWIPE_U || (ev->type == UI_GESTURE_MOVE && dy < 0);
    int next = *scroll + (up ? pitch : -pitch);
    if (next < 0) next = 0;
    if (next > max_scroll) next = max_scroll;
    if (ev->type == UI_GESTURE_MOVE) *drag = true;
    if (next == *scroll) return APP_REDRAW_NONE;
    *scroll = next;
    render(ctx, ctx->fb);
    s_area = (EpdRect){0, view_top, UI_LOCK_WIDTH, view_height};
    s_mode = MODE_GL16;
    return APP_REDRAW_AREA;
}

/* ---- 标题样式选择面板 / Heading style picker ---- */
// 卡片里贴的是真实题头带 [y+4, y+176] 的 1:1 结果：四种样式的内容都落在这 172 像素里
// （最上沿是边框索引的框顶 y+10，最下沿是静页余白的细线 y+175）。
// A card holds the real heading band's [y+4, y+176] window at 1:1: every style fits in those 172
// pixels, the frame's y+10 being the topmost art and the plain hairline at y+175 the lowest.
// 用户 2026-11-08 修订：取消底部返回按钮后，面板仍占三分之二屏，内容按 230 一槽整槽滚动；视口正好三槽，卡片永远整张可见，
// 不需要给 ui_kit 加裁剪。槽 0 是说明与字号行，槽 1..4 是四张样式卡。
// User revision 2026-11-08: without a footer button the sheet keeps two thirds of the screen and scrolls in 230 px slots; the
// viewport is exactly three slots, so every card stays whole and ui_kit needs no clipping. Slot 0
// holds the note and size row, slots 1..4 the four style cards.
#define TITLE_STYLE_SHEET_TOP 405
#define TITLE_STYLE_VIEW_TOP 501
#define TITLE_STYLE_VIEW_BOTTOM 1191
#define TITLE_STYLE_VIEW_HEIGHT 690
#define TITLE_STYLE_VIEW_SLOTS 3
#define TITLE_STYLE_CARD_PITCH 230
#define TITLE_STYLE_CARD_HEIGHT 222
#define TITLE_STYLE_WINDOW_TOP 38
#define TITLE_STYLE_WINDOW_HEIGHT 176
// 预览窗贴的是题头块本身：块在带内居中，窗口偏移就是带高与块高之差的一半。
// The preview window holds the heading block itself: the block is centred in the band, so the
// window's offset is half the difference between the band and the block.
#define TITLE_STYLE_BAND_WINDOW_TOP 59
_Static_assert(TITLE_STYLE_BAND_WINDOW_TOP ==
                   (READER_HEADING_BAND_HEIGHT - READER_HEADING_BLOCK_HEIGHT) / 2,
               "preview window must keep showing the centred heading block");
_Static_assert(TITLE_STYLE_WINDOW_HEIGHT == READER_HEADING_BLOCK_HEIGHT,
               "preview window height must equal the heading block height");
_Static_assert(TITLE_STYLE_VIEW_TOP + TITLE_STYLE_VIEW_HEIGHT == TITLE_STYLE_VIEW_BOTTOM,
               "viewport bottom must follow from its top and height");
_Static_assert(TITLE_STYLE_VIEW_HEIGHT == TITLE_STYLE_VIEW_SLOTS * TITLE_STYLE_CARD_PITCH,
               "viewport must hold whole slots only");
_Static_assert(TITLE_STYLE_SHEET_TOP == UI_LOCK_HEIGHT / 3,
               "sheet covers two thirds of the screen");

// 滚动量只取槽高的整数倍，绘制与命中共用；拖动闩保证一次手势只走一步。
// The offset is always a whole number of slots and shared by painting and hit testing; the drag
// latch keeps one step per gesture.
static int s_title_style_scroll;
static bool s_title_style_drag;

// 槽顶含滚动量：负值表示该槽已滚到视口上方。
// Slot top including the scroll offset: a negative value means the slot has scrolled above the viewport.
static int title_style_slot_y(int slot) {
    return TITLE_STYLE_VIEW_TOP - s_title_style_scroll + slot * TITLE_STYLE_CARD_PITCH;
}

static const char* const s_title_style_names[] = {"中央章徽", "边框索引", "左锋题签", "静页余白"};
static const char* const s_title_style_details[] = {
    "胶囊式章节序号居中悬于章名上方",
    "完整细框搭配主题色粗边，结构清晰醒目",
    "左对齐标题，以主题色竖线强调",
    "极简居中标题，以细线收束留白",
};
static const char* reader_title_style_name(int style) {
    return style >= 0 && style < APP_BOOK_TITLE_STYLE_COUNT ? s_title_style_names[style] : "";
}
static EpdRect title_style_card_rect(int index) {
    return (EpdRect){36, title_style_slot_y(index + 1), 612, TITLE_STYLE_CARD_HEIGHT};
}
static EpdRect title_style_window_rect(int index) {
    EpdRect card = title_style_card_rect(index);
    return (EpdRect){card.x, card.y + TITLE_STYLE_WINDOW_TOP, card.width, TITLE_STYLE_WINDOW_HEIGHT};
}
// 卡片上方那行说明：没有横排题头的书先说清楚，其余时候显示选中样式的描述。
// The line above the cards: a book without a horizontal heading says so, otherwise the selected
// style's description.
static const char* title_style_note(void) {
    if (!book_has_chapter_headings()) return "当前书籍没有章节题头，样式对 EPUB / MOBI / AZW3 生效";
    if (app_settings_book_vertical()) return "竖排沿用两列题头，样式对横排生效";
    return s_title_style_details[app_settings_book_title_style()];
}
// 预览文案优先用当前章的编号与章名，没有题头时退回样本。
// Previews prefer the current chapter's label and title and fall back to the sample.
static const char* title_style_preview_label(void) {
    return s_chapter_heading_label[0] ? s_chapter_heading_label : "第十二章";
}
static const char* title_style_preview_title(void) {
    return s_chapter_heading_title[0] ? s_chapter_heading_title : "远方来信";
}
// 字号行：左标签加「−／当前值 · 复位／+」三段，与「缩进微调」同款；绘制与命中共用同一组矩形。
// 行顶相对槽 0 计算，随滚动一起移动。
// The size row: a left label plus the -/value-reset/+ trio, the same shape as the indent nudge, with
// one set of rectangles shared by painting and hit testing. Its top is relative to slot 0 and moves
// with the scroll.
#define TITLE_STYLE_SIZE_ROW_TOP 76
static EpdRect heading_size_rect(int index) {
    const EpdRect controls[] = {{214, TITLE_STYLE_SIZE_ROW_TOP, 100, 64},
                                {322, TITLE_STYLE_SIZE_ROW_TOP, 208, 64},
                                {538, TITLE_STYLE_SIZE_ROW_TOP, 100, 64}};
    EpdRect rect = controls[index];
    rect.y += title_style_slot_y(0);
    return rect;
}

// 面板里只显示当前档位，改档立刻重画面板；预览固定基准档，所以这里的反馈就是数字与位置本身。
// The row only reports the current level and a tap repaints the panel; previews stay at the reference
// level, so this row's feedback is the number itself.
static void draw_heading_size_row(uint8_t *fb) {
    char value[32];
    snprintf(value, sizeof(value), ui_tr("%d px · 复位"), app_settings_book_title_size());
    const char *labels[] = {"−", value, "+"};
    ui_text_box(fb, (EpdRect){42, heading_size_rect(0).y, 154, 64}, 24, "标题字号",
                EPD_DRAW_ALIGN_LEFT, false);
    for (int i = 0; i < 3; ++i) {
        EpdRect control = heading_size_rect(i);
        ui_fill_round_rect(fb, control, 16, 0xf0);
        ui_draw_control_frame(fb, control, 16, 0x50);
        ui_text_box(fb, (EpdRect){control.x + 8, control.y + 5, control.width - 16, control.height - 10},
                    i == 1 ? 22 : 31, labels[i], EPD_DRAW_ALIGN_CENTER, false);
    }
}

// 点三段控件：两端进退一档、中间回到基准档，越界不动。
// A tap on the trio: the ends step one level, the middle returns to the reference level, and the
// ends stop at the legal range.
static app_redraw_t apply_heading_size(int control) {
    int next = app_settings_book_title_size();
    if (control == 1) next = APP_BOOK_TITLE_SIZE_DEFAULT;
    else if (control == 0) next -= APP_BOOK_TITLE_SIZE_STEP;
    else next += APP_BOOK_TITLE_SIZE_STEP;
    if (next < APP_BOOK_TITLE_SIZE_MIN) next = APP_BOOK_TITLE_SIZE_MIN;
    if (next > APP_BOOK_TITLE_SIZE_MAX) next = APP_BOOK_TITLE_SIZE_MAX;
    app_settings_set_book_title_size((uint8_t)next);
    return APP_REDRAW_PAGE;
}

static void draw_title_style_picker(uint8_t* fb) {
    draw_sheet(fb, TITLE_STYLE_SHEET_TOP, "标题样式");
    draw_sheet_back(fb, TITLE_STYLE_SHEET_TOP);
    // 只画完整落在视口里的槽；滚动步长与槽高同为 230，落点永远对齐，不会切出半张卡。
    // Paint only slots fully inside the viewport; the step equals the slot height, so a card is never
    // cut in half.
    int first = s_title_style_scroll / TITLE_STYLE_CARD_PITCH;
    int selected = app_settings_book_title_style();
    for (int slot = first; slot < first + TITLE_STYLE_VIEW_SLOTS && slot <= APP_BOOK_TITLE_STYLE_COUNT; ++slot) {
        if (slot == 0) {
            int y = title_style_slot_y(0);
            ui_text_box(fb,(EpdRect){36,y+12,612,30},19,title_style_note(),EPD_DRAW_ALIGN_CENTER,false);
            draw_heading_size_row(fb);
            char current[64];
            snprintf(current, sizeof(current), ui_tr("当前样式 · %s"), reader_title_style_name(selected));
            ui_text_box(fb,(EpdRect){42,y+160,360,30},19,current,EPD_DRAW_ALIGN_LEFT,false);
            ui_text_box(fb,(EpdRect){420,y+160,222,30},19,"上滑查看更多",EPD_DRAW_ALIGN_RIGHT,false);
            continue;
        }
        int i = slot - 1;
        EpdRect card = title_style_card_rect(i);
        bool active = i == selected;
        // 卡片底 → 预览窗底 → 内容 → 卡片边框：白色预览窗铺到卡片边缘，边框必须最后画，
        // 否则底边与左右两边会被它擦掉，卡片看着像开口的。
        // Card fill, window fill, content, then the card frame: the white window reaches the card's
        // edge, so the frame has to come last or the bottom and side borders are erased.
        ui_fill_round_rect(fb, card, 20, active ? 0xe6 : 0xf2);
        EpdRect window = title_style_window_rect(i);
        ui_fill_rect_fast(window, UI_GRAY_WHITE, fb);
        ui_hairline(fb, window.y, window.x, window.width, 0xb0);
        ui_text_box(fb,(EpdRect){card.x+16,card.y+2,card.width-60,36},21,s_title_style_names[i],EPD_DRAW_ALIGN_LEFT,false);
        if (active) epd_fill_circle(card.x+card.width-27,card.y+16,7,UI_GRAY_BLACK,fb);
        // 窗口里就是真题头：把题头带摆到窗口对应的位置，用同一支绘制函数画一次。预览固定画基准档，
        // 不跟随字号设置——挑样式时四种画法要能一一对比，字号在下面那行单独调。
        // The window holds the real heading: place the band where the window looks and paint it with
        // the same function the reader uses. Previews always draw the reference level and never
        // follow the size setting, so the four styles stay directly comparable while the size has
        // its own row below.
        draw_reader_title_style(fb, (EpdRect){window.x, window.y - TITLE_STYLE_BAND_WINDOW_TOP,
                                              window.width, READER_HEADING_BAND_HEIGHT},
                                i, APP_BOOK_TITLE_SIZE_DEFAULT, title_style_preview_label(),
                                title_style_preview_title());
        ui_draw_control_frame(fb, card, 20, active ? UI_GRAY_BLACK : 0x88);
        if (active) ui_draw_control_frame(fb,(EpdRect){card.x+1,card.y+1,card.width-2,card.height-2},19,UI_GRAY_BLACK);
    }
    // 滚动条：五槽内容对三槽视口，拇指按比例落位；只有两档位移，开销可忽略。
    // Scroll indicator: five slots of content against a three-slot viewport, thumb placed by ratio.
    const int track_top = TITLE_STYLE_VIEW_TOP + 8;
    const int track_height = TITLE_STYLE_VIEW_HEIGHT - 16;
    const int content_height = (APP_BOOK_TITLE_STYLE_COUNT + 1) * TITLE_STYLE_CARD_PITCH;
    const int max_scroll = content_height - TITLE_STYLE_VIEW_HEIGHT;
    int thumb_height = track_height * TITLE_STYLE_VIEW_HEIGHT / content_height;
    int thumb_top = track_top + (track_height - thumb_height) * s_title_style_scroll / max_scroll;
    ui_fill_round_rect(fb,(EpdRect){660,track_top,4,track_height},2,0xd8);
    ui_fill_round_rect(fb,(EpdRect){660,thumb_top,4,thumb_height},2,0x78);
}

static int reader_font_picker_top(void) { return app_settings_system_font_size()>=150?270:584; }
static EpdRect reader_font_pick_rect(int slot) {
    bool large=app_settings_system_font_size()>=150;
    int columns=large?2:3;
    return (EpdRect){36+(slot%columns)*(large?314:204),
                     reader_font_picker_top()+(large?150:131)+(slot/columns)*146,
                     large?298:180,126};
}
// 预览缓存与绘制共用同一套名称与尺寸口径；系统字号缩放必须在调用方保持一致。
// Preview preparation and drawing share the exact same label and box spec under system text scaling.
static void font_picker_label_spec(const ttf_font_item_t *item, EpdRect card,
                                   char *label, size_t cap,
                                   int *max_px, int *max_w, int *max_h) {
    copy_text(label, cap, font_friendly_name(item));
    *max_w = card.width - 32;
    *max_h = card.height - 24;
    *max_px = ui_text_effective_px(25);
    fit_text(label, 25, *max_w);
}
static void prepare_font_picker_previews(void) {
    int count = ttf_font_count();
    int start = s_font_page * BOOK_FONT_PAGE;
    ui_text_set_system_scale(true);
    for (int slot = 0; slot < BOOK_FONT_PAGE && start + slot < count; ++slot) {
        const ttf_font_item_t *item = ttf_font_item(start + slot);
        if (!item) continue;
        EpdRect card = reader_font_pick_rect(slot);
        char label[TTF_FONT_NAME_MAX];
        int max_px = 0, max_w = 0, max_h = 0;
        font_picker_label_spec(item, card, label, sizeof(label), &max_px, &max_w, &max_h);
        (void)ttf_font_preview_prepare(item->path, label, max_px, max_w, max_h);
    }
    ui_text_set_system_scale(false);
}
static void draw_font_picker(uint8_t* fb) {
    const int top = reader_font_picker_top();
    draw_sheet(fb, top, "字体");
    draw_sheet_back(fb, top);
    int count = ttf_font_count();
    int pages = count > 0 ? (count + BOOK_FONT_PAGE - 1) / BOOK_FONT_PAGE : 1;
    char current[96];
    snprintf(current, sizeof(current), ui_tr("当前选择 · %s  %d/%d"), ttf_font_display_name(), s_font_page + 1, pages);
    fit_text(current, 20, 540);
    ui_text_box(fb,(EpdRect){90,top+94,504,32},20,current,EPD_DRAW_ALIGN_CENTER,false);
    int start = s_font_page * BOOK_FONT_PAGE;
    const char *active = ttf_font_path();
    for (int slot = 0; slot < BOOK_FONT_PAGE && start + slot < count; ++slot) {
        const ttf_font_item_t* item = ttf_font_item(start + slot);
        EpdRect card = reader_font_pick_rect(slot);
        bool selected = !strcmp(active, item->path);
        // 阅读字体卡片统一纯白底，去除灰底；选中态用加粗黑框和角点区分，避免浅灰残影与白边。
        // Keep reading-font cards pure white (no gray fills); indicate selection with a bold frame and corner dot.
        ui_fill_round_rect(fb, card, 18, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, card, 18, selected ? UI_GRAY_BLACK : 0x88);
        if (selected) {
            ui_draw_control_frame(fb, (EpdRect){card.x + 1, card.y + 1, card.width - 2, card.height - 2},
                                  17, UI_GRAY_BLACK);
        }
        char label[TTF_FONT_NAME_MAX];
        int max_px = 0, max_w = 0, max_h = 0;
        font_picker_label_spec(item, card, label, sizeof(label), &max_px, &max_w, &max_h);
        if (!ttf_font_preview_draw_cached(fb, card.x + card.width / 2, card.y + card.height / 2,
                                          item->path, label, max_px, max_w, max_h)) {
            char fallback[TTF_FONT_NAME_MAX];
            copy_text(fallback, sizeof(fallback), font_friendly_name(item));
            fit_fixed_text(fallback, max_px, max_w);
            ui_text_box(fb, ui_inset_rect(card, 16), 25, fallback, EPD_DRAW_ALIGN_CENTER, false);
        }
        if (selected) epd_fill_circle(card.x+card.width-22,card.y+22,7,UI_GRAY_BLACK,fb);
    }
    if (!count) reader_panel_text_vc(fb, 342, 780, 24, "所选字体目录中没有可用字体", EPD_DRAW_ALIGN_CENTER, false);
}

static void draw_reader_stats(uint8_t* fb) {
    const int top = 768;
    draw_sheet(fb, top, "阅读统计");
    draw_sheet_back(fb, top);
    char values[3][32];
    snprintf(values[0], sizeof(values[0]), "%u%%", percent(s_reader_session.position.page));
    snprintf(values[1], sizeof(values[1]), ui_tr("%lu 分钟"), (unsigned long)(s_session_read_ms / 60000));
    snprintf(values[2], sizeof(values[2]), ui_tr("%lu 次"), (unsigned long)s_session_turns);
    const char* labels[] = {"阅读进度", "本次阅读", "翻页"};
    for (int i = 0; i < 3; ++i) {
        int cx = 114 + i * 228;
        ui_text_box(fb,(EpdRect){cx-100,top+100,200,48},33,values[i],EPD_DRAW_ALIGN_CENTER,false);
        ui_text_box(fb,(EpdRect){cx-100,top+154,200,36},20,labels[i],EPD_DRAW_ALIGN_CENTER,false);
        if (i < 2) ui_fill_rect_fast((EpdRect){228 + i * 228, top + 99, 1, 74}, UI_GRAY_LIGHT, fb);
    }
    ui_text_box(fb,(EpdRect){54,top+192,576,42},21,"本书进度",EPD_DRAW_ALIGN_LEFT,false);
    EpdRect track = {54, top + 245, 576, 12};
    ui_fill_round_rect(fb, track, 6, 0xd0);
    EpdRect fill = track; fill.width = fill.width * (int)percent(s_reader_session.position.page) / 100;
    if (fill.width) ui_fill_round_rect(fb, fill, 6, 0x40);
    if (book_chapter_count() == 1) {
        char left[32], right[32];
        snprintf(left, sizeof(left), ui_tr("第 %u 页"), (unsigned)s_reader_session.position.page + 1);
        snprintf(right, sizeof(right), ui_tr("共 %u 页"), (unsigned)book_layout_page_count());
        reader_panel_text(fb, 54, top + 272, 19, left, EPD_DRAW_ALIGN_LEFT, false);
        reader_panel_text(fb, 630, top + 272, 19, right, EPD_DRAW_ALIGN_RIGHT, false);
    } else {
        reader_panel_text(fb, 54, top + 272, 19, "当前页 —", EPD_DRAW_ALIGN_LEFT, false);
        reader_panel_text(fb, 630, top + 272, 19, "总页数 —", EPD_DRAW_ALIGN_RIGHT, false);
    }
    EpdRect details = {36, top + 319, 294, 78}, recent = {354, top + 319, 294, 78};
    ui_fill_round_rect(fb, details, 20, 0xd8); ui_draw_control_frame(fb, details, 20, 0x68);
    ui_fill_round_rect(fb, recent, 20, 0xd8); ui_draw_control_frame(fb, recent, 20, 0x68);
    char marks[32]; snprintf(marks, sizeof(marks), ui_tr("查看书签 · %u"), (unsigned)bookmark_count());
    ui_text_box(fb,(EpdRect){48,top+331,270,54},24,marks,EPD_DRAW_ALIGN_CENTER,false);
    ui_text_box(fb,(EpdRect){366,top+331,270,54},24,"最近 30 天",EPD_DRAW_ALIGN_CENTER,false);
}

static void draw_reader_bookmarks(uint8_t* fb) {
    const int top = 560;
    draw_sheet(fb, top, "书签");
    epd_draw_line(55, top + 49, 64, top + 58, UI_GRAY_BLACK, fb);
    epd_draw_line(64, top + 58, 73, top + 49, UI_GRAY_BLACK, fb);
    reader_bookmarks_unbounded_t *marks = NULL;
    esp_err_t loaded = bookmark_load(&marks);
    bool valid = loaded == ESP_OK;
    int pages = bookmark_pages(valid ? marks->count : 0);
    if (s_bookmark_page >= pages) s_bookmark_page = pages - 1;
    if (valid && marks->count) {
        EpdRect manage = {544, top + 30, 104, 54};
        ui_fill_round_rect(fb, manage, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, manage, 20, s_bookmark_edit ? UI_GRAY_BLACK : 0x78);
        if (s_bookmark_edit) {
            ui_draw_control_frame(fb, (EpdRect){manage.x + 1, manage.y + 1, manage.width - 2, manage.height - 2},
                                  19, UI_GRAY_BLACK);
        }
        reader_panel_text_vc(fb, 596, top + 57, 20, s_bookmark_edit ? "完成" : "管理", EPD_DRAW_ALIGN_CENTER, false);
    }
    if (!valid && loaded != ESP_ERR_NOT_FOUND) {
        reader_panel_text_vc(fb, 342, top + 260, 26, "书签读取失败", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    if (!valid || !marks->count) {
        reader_panel_text_vc(fb, 342, top + 260, 26, "还没有保存书签", EPD_DRAW_ALIGN_CENTER, false);
        reader_panel_text_vc(fb, 342, top + 309, 18, "阅读时点按“书签”即可保存当前位置", EPD_DRAW_ALIGN_CENTER, false);
        free(marks);
        return;
    }
    int first = s_bookmark_page * bookmark_rows();
    for (int row = 0; row < bookmark_rows() && first + row < (int)marks->count; ++row) {
        int newest = (int)marks->count - 1 - (first + row);
        const reader_bookmark_entry_t* mark = &marks->entries[newest];
        EpdRect item = bookmark_row_rect(row);
        bool current = mark->chapter == s_reader_session.position.chapter && mark->byte_off == book_layout_page_start_offset(s_reader_session.position.page);
        bool selected = s_bookmark_edit && bookmark_selected_at((size_t)newest);
        // 书签列表卡片统一纯白底，去除灰底，当前位置/选中态以双黑框区分。
        // Keep bookmark rows pure white (no gray fill); highlight current/selected with a double border.
        ui_fill_round_rect(fb, item, 14, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, item, 14, (selected || current) ? UI_GRAY_BLACK : 0x88);
        if (selected || current) {
            ui_draw_control_frame(fb, (EpdRect){item.x + 1, item.y + 1, item.width - 2, item.height - 2},
                                  13, UI_GRAY_BLACK);
        }
        char chapter[96];
        if (book_chapter_title(mark->chapter, chapter, sizeof(chapter)) != ESP_OK)
            snprintf(chapter, sizeof(chapter), ui_tr("第 %u 节"), (unsigned)mark->chapter + 1);
        char where[52];
        if (mark->chapter == s_reader_session.position.chapter)
            snprintf(where, sizeof(where), ui_tr("第 %u 页"), (unsigned)book_layout_page_for_offset(mark->byte_off) + 1);
        else snprintf(where, sizeof(where), ui_tr("章节 %u"), (unsigned)mark->chapter + 1);
        int end=item.x+item.width-(s_bookmark_edit?70:20);
        int where_width=ui_text_fixed_width_px(ui_text_effective_px(20),where);
        if(where_width>220)where_width=220;
        int chapter_width=end-where_width-item.x-34;
        fit_text(chapter,24,chapter_width);
        ui_text_box(fb,(EpdRect){item.x+18,item.y+5,chapter_width,item.height/2-10},24,chapter,EPD_DRAW_ALIGN_LEFT,false);
        ui_text_box(fb,(EpdRect){end-where_width,item.y+5,where_width,item.height/2-10},20,where,EPD_DRAW_ALIGN_RIGHT,false);
        ui_text_box(fb,(EpdRect){item.x+18,item.y+item.height/2,item.width-90,item.height/2-5},18,
                    s_bookmark_edit?"点按选择":current?"当前阅读位置":"点按跳转到此处",EPD_DRAW_ALIGN_LEFT,false);
        if (s_bookmark_edit) {
            epd_draw_circle(item.x + item.width - 35, item.y + 36, 12, UI_GRAY_BLACK, fb);
            if (selected) epd_fill_circle(item.x + item.width - 35, item.y + 36, 7, UI_GRAY_BLACK, fb);
        }
    }
    if (s_bookmark_edit) {
        EpdRect all = {36, top + 520, 258, 64}, remove = {312, top + 520, 336, 64};
        ui_draw_button(fb, all, "全选本页", false);
        char label[40]; snprintf(label, sizeof(label), ui_tr("删除已选 · %u"), (unsigned)bookmark_selected_count());
        ui_draw_button(fb, remove, label, bookmark_selected_count() > 0);
    }
    free(marks);
    char page[64]; snprintf(page, sizeof(page), "‹   %d / %d   ›", s_bookmark_page + 1, pages);
    reader_panel_text_vc(fb, 342, top + 606, 22, page, EPD_DRAW_ALIGN_CENTER, false);
    if (s_bookmark_delete_confirm) {
        EpdRect panel = {54, top + 196, 576, 240};
        ui_fill_round_rect(fb, panel, 24, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, panel, 24, 0x48);
        reader_panel_text_vc(fb, 342, top + 252, 27,
                   s_bookmark_delete_error ? "删除失败，请重试" : "删除选中的书签？", EPD_DRAW_ALIGN_CENTER, false);
        reader_panel_text_vc(fb, 342, top + 298, 18, "只删除书签，不影响阅读进度", EPD_DRAW_ALIGN_CENTER, false);
        ui_draw_button(fb, (EpdRect){76, top + 348, 244, 64}, "取消", false);
        ui_draw_button(fb, (EpdRect){364, top + 348, 244, 64}, "确认删除", true);
    }
}

static bool highlight_card_book(void) {
    return !strncmp(s_reader_session.book.path, "/sdcard/", 8) &&
        !book_file_path_is_highlight_export(s_reader_session.book.path) && !book_is_epub_comic();
}
static void highlights_snapshot_clear(void) {
    book_highlights_free(&s_highlights);
    s_highlights_loaded = false;
    s_highlight_menu = (ui_reader_highlight_menu_t){0};
    s_highlight_active_id = 0;
    s_highlight_rehighlight_mode = false;
    s_highlight_list_page = 0;
    s_highlight_list_edit = false;
}
static void highlights_snapshot_load(void) {
    highlights_snapshot_clear();
    if (!highlight_card_book()) return;
    const char *title = s_reader_session.book.title[0] ? s_reader_session.book.title : "";
    book_highlights_init(&s_highlights, s_reader_session.book.path, s_reader_session.book.file_size, title);
    esp_err_t err = book_highlight_store_load(s_reader_session.book.path, s_reader_session.book.file_size, &s_highlights);
    if (err == ESP_OK) {
        if (title[0] && !s_highlights.book_title[0])
            copy_text(s_highlights.book_title, sizeof(s_highlights.book_title), title);
    } else if (err != ESP_ERR_NOT_FOUND) {
        book_highlights_free(&s_highlights);
        book_highlights_init(&s_highlights, s_reader_session.book.path, s_reader_session.book.file_size, title);
    }
    s_highlights_loaded = true;
}
static int64_t highlight_now_timestamp(void) {
    time_t now = time(NULL);
    return now >= 1704067200 ? (int64_t)now : 0;
}
static void highlight_chapter_title(uint16_t chapter, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (book_chapter_title_cached(chapter, out, cap) == ESP_OK && out[0]) return;
    if (book_chapter_title(chapter, out, cap) == ESP_OK && out[0]) return;
    if (chapter == s_reader_session.position.chapter && s_reader_session.book.chapter_title[0]) {
        copy_text(out, cap, s_reader_session.book.chapter_title);
        return;
    }
    snprintf(out, cap, ui_tr("第 %u 章"), (unsigned)chapter + 1);
}
static int highlight_list_rows(void) { return 5; }
static int highlight_list_pages(size_t count) {
    int rows = highlight_list_rows();
    return count ? (int)((count + (size_t)rows - 1) / (size_t)rows) : 1;
}
static EpdRect highlight_list_row_rect(int row) {
    return (EpdRect){36, 560 + 98 + row * 94, 612, 84};
}
static void draw_reader_highlights(uint8_t *fb) {
    const int top = 560;
    draw_sheet(fb, top, "划线笔记");
    draw_sheet_back(fb, top);
    if (!highlight_card_book()) {
        reader_panel_text_vc(fb, 342, top + 270, 25, "仅 TF 卡书籍支持划线笔记", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    size_t count = s_highlights_loaded ? s_highlights.count : 0;
    int pages = highlight_list_pages(count);
    if (s_highlight_list_page >= pages) s_highlight_list_page = pages - 1;
    if (s_highlight_list_page < 0) s_highlight_list_page = 0;
    if (count > 0) {
        EpdRect manage = {544, top + 30, 104, 54};
        ui_fill_round_rect(fb, manage, 20, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, manage, 20, s_highlight_list_edit ? UI_GRAY_BLACK : 0x78);
        if (s_highlight_list_edit) {
            ui_draw_control_frame(fb, (EpdRect){manage.x + 1, manage.y + 1, manage.width - 2, manage.height - 2},
                                  19, UI_GRAY_BLACK);
        }
        reader_panel_text_vc(fb, 596, top + 57, 20, s_highlight_list_edit ? "完成" : "管理",
                             EPD_DRAW_ALIGN_CENTER, false);
    }
    if (!count) {
        reader_panel_text_vc(fb, 342, top + 260, 26, "还没有保存划线", EPD_DRAW_ALIGN_CENTER, false);
        reader_panel_text_vc(fb, 342, top + 309, 18, "在正文长按拖动即可划线或写注释", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    int first = s_highlight_list_page * highlight_list_rows();
    for (int row = 0; row < highlight_list_rows() && first + row < (int)count; ++row) {
        const book_highlight_entry_t *e = &s_highlights.entries[first + row];
        EpdRect item = highlight_list_row_rect(row);
        // 划线笔记卡片统一纯白底，去除灰底。/ Keep highlight list cards pure white without gray fill.
        ui_fill_round_rect(fb, item, 14, UI_GRAY_WHITE);
        ui_draw_control_frame(fb, item, 14, 0x88);

        char quote_line[128] = {0};
        if (e->quote && e->quote[0]) {
            size_t j = 0;
            for (const char *p = e->quote; *p && j + 1 < sizeof(quote_line); ++p)
                quote_line[j++] = (*p == '\n' || *p == '\r') ? ' ' : *p;
            quote_line[j] = 0;
        }
        int text_w = item.width - (s_highlight_list_edit ? 116 : 36);
        fit_text(quote_line, 22, text_w);
        ui_text_box(fb, (EpdRect){item.x + 18, item.y + 8, text_w, 34}, 22, quote_line, EPD_DRAW_ALIGN_LEFT, false);

        char sub[128] = {0};
        if (e->note && e->note[0]) {
            snprintf(sub, sizeof(sub), "%s：%s", ui_tr("注释"), e->note);
            for (char *p = sub; *p; ++p) if (*p == '\n' || *p == '\r') *p = ' ';
        } else if (e->chapter_title[0]) {
            copy_text(sub, sizeof(sub), e->chapter_title);
        } else {
            snprintf(sub, sizeof(sub), ui_tr("第 %u 章"), (unsigned)e->chapter + 1);
        }
        fit_text(sub, 18, text_w);
        ui_text_box(fb, (EpdRect){item.x + 18, item.y + 44, text_w, 30}, 18, sub, EPD_DRAW_ALIGN_LEFT, false);

        if (s_highlight_list_edit) {
            EpdRect del = {item.x + item.width - 88, item.y + 20, 74, 44};
            ui_fill_round_rect(fb, del, 12, UI_GRAY_WHITE);
            ui_draw_control_frame(fb, del, 12, UI_GRAY_BLACK);
            reader_panel_text_vc(fb, del.x + del.width / 2, del.y + del.height / 2, 18, "删除",
                                 EPD_DRAW_ALIGN_CENTER, false);
        }
    }
    char page_label[64];
    snprintf(page_label, sizeof(page_label), "‹   %d / %d   ›", s_highlight_list_page + 1, pages);
    reader_panel_text_vc(fb, 342, top + 606, 22, page_label, EPD_DRAW_ALIGN_CENTER, false);
}

static void draw_reader_stats_recent(uint8_t* fb) {
    const int top = 584;
    draw_sheet(fb, top, "最近 30 天");
    epd_draw_line(55, top + 49, 64, top + 58, UI_GRAY_BLACK, fb);
    epd_draw_line(64, top + 58, 73, top + 49, UI_GRAY_BLACK, fb);
    if (!s_recent_days_valid) {
        reader_panel_text_vc(fb, 342, top + 280, 23, "请先完成日期与时间设置", EPD_DRAW_ALIGN_CENTER, false);
        reader_panel_text_vc(fb, 342, top + 326, 18, "完成对时后开始记录每天的阅读时长", EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    uint64_t sum = 0;
    uint32_t maximum = 0;
    for (int i = 0; i < 30; ++i) {
        sum += s_recent_days[i];
        if (s_recent_days[i] > maximum) maximum = s_recent_days[i];
    }
    char total[64];
    snprintf(total, sizeof(total), ui_tr("累计 %llu 小时 %llu 分钟"),
             (unsigned long long)(sum / 3600), (unsigned long long)((sum / 60) % 60));
    reader_panel_text_vc(fb, 342, top + 112, 28, total, EPD_DRAW_ALIGN_CENTER, false);
    const int base_y = top + 438, max_h = 250;
    ui_hairline(fb, base_y, 42, 600, 0xb0);
    for (int i = 0; i < 30; ++i) {
        int h = maximum ? (int)((uint64_t)s_recent_days[i] * max_h / maximum) : 0;
        if (s_recent_days[i] && h < 5) h = 5;
        if (h) ui_fill_round_rect(fb, (EpdRect){47 + i * 20, base_y - h, 10, h}, 5, 0x38);
    }
    reader_panel_text(fb, 42, base_y + 22, 19, "30 天前", EPD_DRAW_ALIGN_LEFT, false);
    reader_panel_text(fb, 642, base_y + 22, 19, "今天", EPD_DRAW_ALIGN_RIGHT, false);
}

/* ---- 脚注 / Footnotes ---- */

// 点中的脚注标记若指向本章锚点，直接从内存表取段；若指向其他章节/分段，按需提取目标段落
// 进弹层，不切换当前章节、不丢阅读位置。
// A tapped footnote marker pulls same-chapter notes directly from RAM, or resolves cross-chapter
// targets on demand into the note sheet without switching chapters or losing reading position.
static bool note_open_link(int link) {
    if (link < 0 || (size_t)link >= s_link_count || !s_links || !s_link_strings) return false;
    const html_link_t *entry = &s_links[link];
    if (entry->offset >= s_text_len || entry->len > s_text_len - entry->offset) return false;
    if (!entry->image_noteref && !html_text_note_is_marker(s_text + entry->offset, entry->len)) return false;
    const char *href = s_link_strings + entry->href;
    if (!entry->href_len) return false;
    const char *hash = memchr(href, '#', entry->href_len);
    bool same_chapter = false;
    if (hash && hash + 1 < href + entry->href_len) {
        size_t path_len = (size_t)(hash - href);
        if (!path_len) {
            same_chapter = true;
        } else {
            char chapter_name[128];
            char path[160];
            size_t path_bytes = 0;
            if (book_chapter_source_name(s_reader_session.position.chapter,
                                         chapter_name, sizeof(chapter_name)) == ESP_OK &&
                html_text_decode_uri(href, path_len, path, sizeof(path), &path_bytes)) {
                const char *base = strrchr(path, '/');
                base = base ? base + 1 : path;
                same_chapter = !strcmp(base, chapter_name);
            }
        }
    }
    bool resolved = false;
    if (same_chapter) {
        char fragment[128];
        size_t fragment_len = 0;
        if (html_text_decode_uri(hash + 1, entry->href_len - (size_t)(hash + 1 - href),
                                 fragment, sizeof(fragment), &fragment_len) && fragment_len) {
            html_text_t view = {.anchors = s_anchors, .anchor_count = s_anchor_count, .strings = s_link_strings};
            size_t offset = SIZE_MAX;
            if (html_text_find_anchor(&view, fragment, fragment_len, &offset)) {
                resolved = html_text_extract_note(s_text, s_text_len, s_blocks, s_block_count,
                                                  offset, s_note_text, sizeof(s_note_text));
            }
        }
    } else {
        resolved = book_source_resolve_note(s_reader_session.position.chapter, href, entry->href_len,
                                            s_note_text, sizeof(s_note_text)) == ESP_OK && s_note_text[0] != 0;
    }
    if (!resolved) return false;
    s_reader_panel = READER_PANEL_NOTE;
    invalidate_prep();
    return true;
}

// 按 UI 字号折行；返回行数，truncated 表示还有内容没放下。
// Wrap by the UI font size; return the line count and whether content was left over.
static int note_wrap(int px, int width, int *starts, int *lens, int max_lines, bool *truncated) {
    static char line[1024];
    size_t total = strlen(s_note_text), pos = 0;
    int lines = 0;
    *truncated = false;
    while (pos < total && lines < max_lines) {
        size_t at = 0, best = 0;
        while (pos + at < total) {
            unsigned char lead = (unsigned char)s_note_text[pos + at];
            size_t n = lead < 0x80 ? 1 : lead >= 0xc2 && lead <= 0xdf ? 2 :
                       lead >= 0xe0 && lead <= 0xef ? 3 :
                       lead >= 0xf0 && lead <= 0xf4 ? 4 : 1;
            if (at + n >= sizeof(line)) break;
            memcpy(line, s_note_text + pos, at + n);
            line[at + n] = 0;
            if (ttf_text_width_px(px, line) > width) break;
            at += n;
            best = at;
        }
        // 单字就比整行还宽时至少前进一个完整字，不能切在 UTF-8 中间。
        // If one glyph is wider than the line, advance by that whole glyph and never split a
        // UTF-8 sequence.
        if (!best) {
            unsigned char lead = (unsigned char)s_note_text[pos];
            best = lead < 0x80 ? 1 : lead >= 0xc2 && lead <= 0xdf ? 2 :
                   lead >= 0xe0 && lead <= 0xef ? 3 :
                   lead >= 0xf0 && lead <= 0xf4 ? 4 : 1;
            if (best > total - pos) best = total - pos;
        }
        starts[lines] = (int)pos;
        lens[lines] = (int)best;
        ++lines;
        pos += best;
    }
    if (pos < total) *truncated = true;
    return lines;
}

static void draw_note_sheet(uint8_t *fb) {
    // 注释正文跟随阅读字体，但字号固定 32px：弹层是辅助信息，不随正文设置变大变小。
    // The note body uses the reader face at a fixed 32 px: the sheet is auxiliary information
    // and does not scale with the body setting.
    const int px = 32;
    int line_height = px * 150 / 100;
    const int width = UI_LOCK_WIDTH - 2 * 48;
    int available = UI_LOCK_HEIGHT - 150 - 104 - 56;
    int max_lines = available / line_height;
    if (max_lines > 18) max_lines = 18;
    if (max_lines < 1) max_lines = 1;
    int starts[18], lens[18];
    int previous_slot = ttf_font_selected();
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    bool truncated = false;
    int lines = note_wrap(px, width, starts, lens, max_lines, &truncated);
    if (lines < 1) lines = 1;
    int top = UI_LOCK_HEIGHT - (104 + lines * line_height + 56);
    if (top < 150) top = 150;
    draw_sheet(fb, top, "注释");
    static char line[1024];
    for (int i = 0; i < lines; ++i) {
        size_t n = (size_t)lens[i];
        if (n >= sizeof(line)) n = sizeof(line) - 1;
        memcpy(line, s_note_text + starts[i], n);
        line[n] = 0;
        if (truncated && i == lines - 1) {
            size_t used = strlen(line);
            if (used + sizeof("…") <= sizeof(line)) memcpy(line + used, "…", sizeof("…"));
        }
        int baseline = top + 104 + i * line_height + ttf_ascender_px(px);
        ttf_draw_text_px(fb, 48, baseline, px, line, EPD_DRAW_ALIGN_LEFT, 0, 15);
    }
    reader_panel_text(fb, 342, top + 104 + lines * line_height + 4, 22,
                      "点击任意处关闭", EPD_DRAW_ALIGN_CENTER, false);
    ttf_font_select(previous_slot);
}

static bool reader_chapter_jump_available(int index);
static void reader_chapter_bar_title(char *dst, size_t cap);

// 悬浮章节栏中央章名优先复用已装载的阅读字库，避免被内建 UI 字库截断缺轮廓；
// 仅在使用内建字体时回退到 ui_text_value_box 以保留位图补字。
// Paint the floating chapter title with the active reading TTF when loaded, avoiding missing
// builtin UI outlines; fall back to ui_text_value_box only when the builtin face is active.
static void draw_reader_chapter_bar_title(uint8_t *fb, EpdRect box, int max_px, const char *title) {
    if (!fb || !title || !*title || box.width <= 0 || box.height <= 0) return;
    if (!ttf_font_ready() || ttf_font_is_builtin()) {
        ui_text_value_box(fb, box, 22, title, EPD_DRAW_ALIGN_CENTER, false);
        return;
    }
    int prior_slot = ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    bool prior_aa = ttf_get_antialias();
    ttf_set_antialias(true);
    int px = ui_text_effective_px(22);
    if (max_px > 0 && px > max_px) px = max_px;
    int above = 0, below = 0;
    while (px > 12) {
        ttf_measure_line_px(px, title, &above, &below);
        if (above + below + 2 <= box.height) break;
        --px;
    }
    int min_px = px * 3 / 4;
    if (min_px < 12) min_px = 12;
    char shown[128];
    snprintf(shown, sizeof(shown), "%s", title);
    if (ttf_text_width_px(min_px, shown) <= box.width) {
        while (px > min_px && ttf_text_width_px(px, shown) > box.width) --px;
    } else {
        px = min_px;
        size_t lo = 0, hi = strnlen(title, sizeof(shown) - sizeof("…")), best = 0;
        while (lo <= hi) {
            size_t mid = lo + (hi - lo) / 2, end = mid;
            while (end && ((unsigned char)title[end] & 0xc0) == 0x80) --end;
            memcpy(shown, title, end);
            memcpy(shown + end, "…", sizeof("…"));
            if (ttf_text_width_px(px, shown) <= box.width) { best = end; lo = mid + 1; }
            else if (mid) hi = mid - 1;
            else break;
        }
        memcpy(shown, title, best);
        memcpy(shown + best, "…", sizeof("…"));
    }
    ttf_measure_line_px(px, shown, &above, &below);
    ttf_draw_text_px(fb, box.x + box.width / 2, box.y + box.height / 2 + (above - below) / 2,
                     px, shown, EPD_DRAW_ALIGN_CENTER, UI_INK_BLACK, UI_INK_WHITE);
    ttf_set_antialias(prior_aa);
    ttf_font_select(prior_slot);
}

static void draw_reader_chapter_bar(uint8_t *fb) {
    EpdRect bar = reader_chapter_bar_rect();
    EpdRect shadow = {bar.x + 2, bar.y + READER_CHAPTER_BAR_SHADOW, bar.width, bar.height};
    ui_fill_round_rect(fb, shadow, 20, 0xC8);
    ui_fill_round_rect(fb, bar, 20, UI_GRAY_WHITE);
    ui_draw_control_frame(fb, bar, 20, UI_GRAY_BLACK);
    const int cy = bar.y + bar.height / 2;
    const bool can_prev = reader_chapter_jump_available(0);
    const bool can_next = reader_chapter_jump_available(1);
    EpdRect prev = reader_chapter_jump_rect(0);
    EpdRect next = reader_chapter_jump_rect(1);
    // 细竖线分隔左右章节跳转按钮与中间章节名，两钮共用同一适配字号；禁用态平滑淡化抗锯齿像素。
    // Thin vertical dividers separate the chapter title; Previous and Next share one fitted size,
    // and disabled labels smoothly lift antialiased ink toward white to avoid hollow stroke edges.
    ui_fill_rect_fast((EpdRect){prev.x + prev.width, bar.y + 20, 1, bar.height - 40}, 0xB8, fb);
    ui_fill_rect_fast((EpdRect){next.x - 1, bar.y + 20, 1, bar.height - 40}, 0xB8, fb);
    int px = ui_text_effective_px(24);
    px = ui_text_fit_px(px, prev.width - 62, bar.height - 20, "上一章");
    px = ui_text_fit_px(px, next.width - 62, bar.height - 20, "下一章");
    ui_draw_icon(fb, prev.x + 26, cy, 26, UI_ICON_CHEVRON_LEFT, can_prev ? UI_GRAY_BLACK : 0xA0);
    EpdRect prev_label = {prev.x + 44, prev.y + 8, prev.width - 56, prev.height - 16};
    ui_text_fixed_vc(fb, prev_label.x + prev_label.width / 2, cy, px, "上一章", EPD_DRAW_ALIGN_CENTER, false);
    if (!can_prev)
        for (int y = prev_label.y; y < prev_label.y + prev_label.height; ++y)
            for (int x = prev_label.x; x < prev_label.x + prev_label.width; ++x) {
                uint8_t p = ui_read_pixel(fb, x, y);
                if (p < 15) epd_draw_pixel(x, y, (uint8_t)((10 + (p * 5 + 7) / 15) << 4), fb);
            }
    char title[128];
    reader_chapter_bar_title(title, sizeof(title));
    if (title[0]) {
        EpdRect mid = {prev.x + prev.width + 14, bar.y + 10, next.x - (prev.x + prev.width) - 28, bar.height - 20};
        draw_reader_chapter_bar_title(fb, mid, px, title);
    }
    ui_draw_icon(fb, next.x + next.width - 26, cy, 26, UI_ICON_CHEVRON_RIGHT, can_next ? UI_GRAY_BLACK : 0xA0);
    EpdRect next_label = {next.x + 12, next.y + 8, next.width - 56, next.height - 16};
    ui_text_fixed_vc(fb, next_label.x + next_label.width / 2, cy, px, "下一章", EPD_DRAW_ALIGN_CENTER, false);
    if (!can_next)
        for (int y = next_label.y; y < next_label.y + next_label.height; ++y)
            for (int x = next_label.x; x < next_label.x + next_label.width; ++x) {
                uint8_t p = ui_read_pixel(fb, x, y);
                if (p < 15) epd_draw_pixel(x, y, (uint8_t)((10 + (p * 5 + 7) / 15) << 4), fb);
            }
}

static void draw_reader_toolbar(uint8_t *fb) {
    draw_reader_chapter_bar(fb);
    EpdRect band = (EpdRect){0, READER_BAR_TOP, READER_WIDTH, READER_HEIGHT - READER_BAR_TOP};
    ui_fill_rect_fast(band, UI_GRAY_WHITE, fb);
    // 1px 浅灰线在白底工具栏上几乎看不见；结构分隔改用深色双像素。
    // A 1 px light-gray rule reads as almost nothing on the white bar; use the dark two-pixel separator.
    ui_draw_separator(fb, band.y, 0, READER_WIDTH, 0x70);
    const char *labels[] = {"目录", "书签", "排版", "设置", "更多"};
    // 同组共用字号，包括两种书签状态，切换时其他标签也不会跳动。
    // Fit both bookmark states so changing state never resizes its neighbors.
    int px = ui_text_effective_px(24);
    for (int i = 0; i < BOOK_TOOL_COUNT; ++i)
        px = ui_text_fit_px(px, tool_rect(i).width - 12, 40, labels[i]);
    px = ui_text_fit_px(px, tool_rect(1).width - 12, 40, "已书签");
    for (int i = 0; i < BOOK_TOOL_COUNT; ++i) {
        EpdRect rect = tool_rect(i);
        int cx = rect.x + rect.width / 2;
        bool bookmarked = i == 1 && bookmark_is_current();
        draw_reader_tool_icon(fb, cx, rect.y + 42, i, bookmarked);
        ui_text_fixed_vc(fb, cx, rect.y + 83, px, bookmarked ? "已书签" : labels[i], EPD_DRAW_ALIGN_CENTER, false);
    }
}

static void draw_reader_panel(uint8_t* fb) {
    if (s_reader_panel==READER_PANEL_NONE) return;
    ui_text_set_system_scale(true);
    if (s_reader_panel == READER_PANEL_TOOLS) {
        draw_reader_toolbar(fb);
    } else if (s_reader_panel == READER_PANEL_MORE) draw_reader_more(fb);
    else if (s_reader_panel == READER_PANEL_FONT_SETTINGS) draw_font_settings(fb);
    else if (s_reader_panel == READER_PANEL_WEIGHT_SETTINGS) draw_weight_settings(fb);
    else if (s_reader_panel == READER_PANEL_LAYOUT_SETTINGS) draw_layout_settings(fb);
    else if (s_reader_panel == READER_PANEL_RULE_SETTINGS) draw_rule_settings(fb);
    else if (s_reader_panel == READER_PANEL_FONT_PICKER) draw_font_picker(fb);
    else if (s_reader_panel == READER_PANEL_STATS) draw_reader_stats(fb);
    else if (s_reader_panel == READER_PANEL_BOOKMARKS || s_reader_panel == READER_PANEL_HIGHLIGHTS ||
             s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) {
        // 书签列表、划线笔记与排版样式借用系统字体绘制，避免内置字库缺字/缺轮廓；离开后零重载还原阅读字体。
        // Borrow the system face for bookmarks, highlights and typography presets, then restore reader face.
        app_lock_font_t saved_font;
        app_font_begin_lock(&saved_font);
        if (s_reader_panel == READER_PANEL_BOOKMARKS) draw_reader_bookmarks(fb);
        else if (s_reader_panel == READER_PANEL_HIGHLIGHTS) draw_reader_highlights(fb);
        else draw_reader_presets_sheet(fb);
        app_font_end_lock(&saved_font);
    }
    else if (s_reader_panel == READER_PANEL_STATS_RECENT) draw_reader_stats_recent(fb);
    else if (s_reader_panel == READER_PANEL_REFRESH_SETTINGS) draw_reading_settings(fb);
    else if (s_reader_panel == READER_PANEL_TURN_SETTINGS) draw_turn_settings(fb);
    else if (s_reader_panel == READER_PANEL_TAP_GRID) draw_tap_grid(fb);
    else if (s_reader_panel == READER_PANEL_KEY_SETTINGS) draw_key_settings(fb);
    else if (s_reader_panel == READER_PANEL_KEY_PICKER) draw_key_picker(fb);
    else if (s_reader_panel == READER_PANEL_CHROME_SETTINGS) draw_chrome_settings(fb);
    else if (s_reader_panel == READER_PANEL_CHROME_PICKER) draw_chrome_picker(fb);
    else if (s_reader_panel == READER_PANEL_TITLE_STYLE) draw_title_style_picker(fb);
    else if (s_reader_panel == READER_PANEL_NOTE) draw_note_sheet(fb);
    else if (s_reader_panel == READER_PANEL_BACKGROUND) draw_reader_background_sheet(fb);
    ui_text_set_system_scale(false);
}

/* ---- 绘制与预渲染 / Drawing and preparation ---- */
static uint8_t inline_ink_gray(uint8_t gray) {
    // 解码器已提供灰阶；再次加深并叠加系统对比度会压死抖动前的中间色阶。
    // The decoder already supplies grayscale; extra darkening and UI contrast clip midtones.
    return gray;
}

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
             s_save_failed ? ui_tr("未保存 · ") : "", chapter_name);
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
// 翻页时对比页眉合成文本，决定顶部差分带是否随本帧推屏。
// Composed header texts decide on each turn whether the top diff band joins this frame.
static uint32_t reader_chrome_fingerprint(void) {
    if (!s_chrome_visible[0]) return 0;
    reader_chrome_data_t data;
    reader_chrome_data(&data);
    return reader_chrome_header_fingerprint(&data);
}

static void draw_reader_header(uint8_t *fb) {
    if (!s_chrome_visible[0]) return;
    // 信息居中，分隔线固定在信息栏下沿；开启阅读背景时隐藏底部分隔线，避免破坏方格/点阵及底图观感。
    // Center the slots and keep the rule at the bar's bottom; hide the bottom rule when a reading
    // background is active so it does not clash with grids, dots or wallpaper artwork.
    const int top = app_settings_reader_statusbar() ? 80 : 0;
    reader_chrome_data_t data;
    reader_chrome_data(&data);
    reader_chrome_draw_header(fb, &data, top + s_chrome_height[0] / 2 + 1);
    if (!reader_background_path()[0])
        ui_hairline(fb, top + s_chrome_height[0] - 2, 36, READER_WIDTH - 72, UI_GRAY_LIGHT);
}
// 竖排章节题头：右列是编号（第三章），左列是章名，读序依旧自右向左；两列整体留出列宽，
// 排版用同一个宽度在首页右边缘预留，绘制与预留因此不会错位。
// A vertical chapter heading: the number column (第三章) on the right and the title on the left,
// still read right to left. Both columns reserve their width, and the layout reserves the same
// width at the right edge of the first page, so drawing and reservation cannot drift apart.
typedef struct {
    int width;       ///< 首页右起需要预留的列宽 / columns to reserve at the first page's right
    int title_px;    ///< 章名字号 / title type size
    int title_x;     ///< 章名列左边缘 / title column's left edge
    int label_px;    ///< 编号字号，无编号时为 0 / number size, 0 without a label
    int label_x;     ///< 编号列左边缘 / label column's left edge
    int text_height; ///< 较长一列的高度，用来垂直居中 / taller column, used to center
} reader_heading_t;

static reader_heading_t reader_heading_metrics(const char *title, const char *label, EpdRect body) {
    reader_heading_t metrics = {0};
    if (title == NULL || title[0] == 0 || body.height <= 0 || body.width <= 0) return metrics;
    // 题头跟横排的题头一样走系统字体：正文换卡上字体不改变章节标题。
    // The heading uses the system face exactly like the horizontal one, so swapping the body face
    // never changes chapter titles.
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    const int avail = body.height - 48;
    int px = 48;
    int need = ttf_vertical_text_height_px(px, title, 0);
    // 一列放不下就缩字号；竖排的题头不折列，缩到 24 为止。
    // Shrink the size when one column cannot hold the title; a vertical heading does not break
    // into more columns and stops at 24.
    if (need > avail && avail > 0) {
        px = px * avail / need;
        px &= ~3;
        if (px < 24) px = 24;
    }
    int label_px = label != NULL && label[0] ? 24 : 0;
    const int gap = 12;
    metrics.title_px = px;
    metrics.label_px = label_px;
    metrics.width = px + (label_px ? label_px + gap : 0);
    // 题头最多占正文带的三分之一，留够列给正文。
    // A heading takes at most a third of the body band, leaving the rest for body columns.
    if (metrics.width > body.width / 3) {
        int scale = body.width / 3 * 100 / metrics.width;
        metrics.title_px = metrics.title_px * scale / 100;
        if (metrics.title_px < 24) metrics.title_px = 24;
        metrics.label_px = label_px ? label_px * scale / 100 : 0;
        if (metrics.label_px && metrics.label_px < 18) metrics.label_px = 18;
        metrics.width = metrics.title_px + (metrics.label_px ? metrics.label_px + gap : 0);
    }
    const int right = body.x + body.width;
    metrics.title_x = right - metrics.width;
    metrics.label_x = right - metrics.label_px;
    int title_h = ttf_vertical_text_height_px(metrics.title_px, title, 0);
    int label_h = metrics.label_px ? ttf_vertical_text_height_px(metrics.label_px, label, 0) : 0;
    metrics.text_height = title_h > label_h ? title_h : label_h;
    return metrics;
}

static void draw_vertical_heading(uint8_t *fb, EpdRect body) {
    reader_heading_t metrics = reader_heading_metrics(s_chapter_heading_title, s_chapter_heading_label, body);
    if (!metrics.width) return;
    int y = body.y + (body.height - metrics.text_height) / 2;
    if (y < body.y + 8) y = body.y + 8;
    ttf_font_select(TTF_FONT_SLOT_SYSTEM);
    if (metrics.label_px)
        ttf_draw_text_px_vertical(fb, metrics.label_x, y, metrics.label_px, s_chapter_heading_label, 0, 0, 15);
    ttf_draw_text_px_vertical(fb, metrics.title_x, y, metrics.title_px, s_chapter_heading_title, 0, 0, 15);
}

/* ---- 横排题头样式 / Horizontal heading styles ---- */
// 四种样式共用同一块题头带：带高即排版预留的高度，所以换样式与换字号都只重画题头，不重排整章。
// 字号按档缩放整块设计（48px 档就是历史那块整体移到带心），横向位置不随字号变，整块在带里居中。
// 任何档位、任何样式都必须留在带内；越界会压到正文上。
// All four styles share one band, and the band height is exactly what the layout reserves, so
// switching a style or a size repaints the first page instead of re-typesetting the chapter. The
// size scales the whole design (the 48 px level is the historical block moved to the band's centre)
// with horizontal positions fixed and the block centred in the band. Any level and any style has to
// stay inside the band, or it lands on the body text.
// 重排前把章节题头的几何重新说给排版：竖排留右侧列宽、横排留顶部行高，
// 绘制侧读的是同一组 s_chapter_lead_*。切模式、改显隐、改字号都必须走这里，
// 否则排版按旧模式预留、题头按新模式绘制，题头就会压到正文上。
// Tell the layout the chapter heading geometry before every re-layout: columns to the right in
// vertical setting, rows at the top in horizontal. Drawing reads the same s_chapter_lead_*
// values. Changing mode, bar visibility or type size must all come through here;
// otherwise the layout reserves for the old mode while the heading draws in the new one and lands
// on top of the body.
// 题头几何按当前模式重算：竖排留右侧列宽、横排留顶部行高。
// height 由调用方按原有规矩算好（首块是插图、或没有可用标题时为 0），这里不再自己推导——
// 无条件按 214 算会把不该出现的题头带出来，正文里那份标题就与它并排成了两个标题。
// Heading geometry for the current mode: columns to the right vertically, rows at the top
// horizontally. `height` arrives already decided by the caller (zero when the first block is an
// illustration or no title is usable); deriving it here unconditionally brought a heading onto
// sheets that should have none, leaving it side by side with the body's own copy.
static void apply_chapter_lead(const char *title, const char *label, size_t start, size_t skip, unsigned height) {
    s_chapter_lead_start = start;
    s_chapter_lead_skip = skip;
    if (!book_has_chapter_headings() || title == NULL || title[0] == 0 || !height) {
        s_chapter_lead_height = s_chapter_lead_width = 0;
        book_layout_set_chapter_lead(0, 0);
        book_layout_set_chapter_lead_width(0);
        return;
    }
    if (app_settings_book_vertical()) {
        // 量竖排题头会光栅化字形，调用方须已持有绘制锁。
        // Measuring the vertical heading rasterizes glyphs; the caller must hold the draw lock.
        s_chapter_lead_height = 0;
        s_chapter_lead_width = (unsigned)reader_heading_metrics(title, label, body_rect()).width;
        book_layout_set_chapter_lead_after(start, skip, 0);
        book_layout_set_chapter_lead_width(s_chapter_lead_width);
    } else {
        s_chapter_lead_width = 0;
        s_chapter_lead_height = height;
        book_layout_set_chapter_lead_after(start, skip, s_chapter_lead_height);
        book_layout_set_chapter_lead_width(0);
    }
}

// 重排前把题头几何交给排版；调用方须持有绘制锁。所有正文重排都要走这一句，
// 否则换了模式或字号之后，排版按上一次的题头尺寸预留，题头就会压住正文。
// Hand the heading geometry to the layout before a re-layout; the caller holds the draw lock.
// Every body re-layout needs this line, otherwise a mode or size change reserves room for the
// previous heading and the heading lands on the body.
static void refresh_chapter_lead(void) {
    const html_text_t *content = reader_session_content(&s_reader_session);
    if (book_has_chapter_headings() && content->len && s_chapter_toc_title[0]) {
        reader_chapter_lead_t lead = {0};
        reader_chapter_resolve_lead(content, s_chapter_toc_title,
                                    book_layout_book_styles(), book_layout_images_visible(),
                                    body_rect().height, READER_HEADING_BAND_HEIGHT, &lead);
        s_chapter_lead_start = lead.lead_start;
        s_chapter_lead_skip = lead.lead_skip;
        s_chapter_lead_row_height = lead.lead_height;
        copy_text(s_chapter_heading_title, sizeof(s_chapter_heading_title), lead.heading);
        copy_text(s_chapter_heading_label, sizeof(s_chapter_heading_label), lead.label);
    }
    apply_chapter_lead(s_chapter_heading_title, s_chapter_heading_label, s_chapter_lead_start,
                       s_chapter_lead_skip,
                       s_chapter_lead_row_height);
}

// PR9 未知尺寸整页图没有混排槽；在调用侧适配原有位图缓存。/ PR9's unknown-size page has no inline slot; adapt the bitmap cache here.
static int reader_image_slots(size_t page) {
    int count = book_layout_page_image_count(page);
    return count ? count : book_layout_page_image(page) >= 0 ? 1 : 0;
}
static bool reader_image_slot(size_t page, int slot, int *index, int *y, int *width, int *height) {
    if (book_layout_page_image_count(page))
        return book_layout_page_image_at(page, slot, index, y, width, height);
    int image = book_layout_page_image(page);
    if (slot != 0 || image < 0) return false;
    // 未知尺寸的整页图同样通栏，不能拿正文栏宽当上限。
    // An unknown-size whole-page image bleeds as well, so the body column is not its ceiling.
    EpdRect band = book_layout_image_rect();
    if (index) *index = image;
    if (y) *y = 0;
    if (width) *width = band.width;
    if (height) *height = band.height;
    return true;
}
static void draw_reader_images(uint8_t *fb, size_t page, EpdRect body) {
    // 位图和布局代次必须匹配；预渲染另一页不能复用当前页插图。
    // Match page and layout generation; a prefetched page must never borrow current-page bitmaps.
    if (!reader_images_hidden() && page == s_reader_session.position.page &&
        s_page_images_for == page && s_page_images_generation == book_layout_generation()) {
        // 横向按插图区域居中：通栏时图片铺满整屏，不再留正文边距。
        // Center horizontally in the illustration region: with full bleed the image spans the
        // panel and no longer carries the body margins.
        EpdRect band = book_layout_image_rect();
        for (int i = 0; i < reader_image_slots(page); ++i) {
            int y, width, height;
            if (!reader_image_slot(page, i, NULL, &y, &width, &height)) continue;
            const reader_image_t *image = s_page_images && i < s_page_image_count ? &s_page_images[i] : NULL;
            if (image && image->gray) {
                int left = band.x + (band.width - image->width) / 2;
                int top = band.y + y + (height - image->height) / 2;
                // 页首插图贴到阅读区顶端：正文上方那点呼吸空间只属于正文，不该把插图压下来。
                // 用户设置的上边距则要保留，否则页首图会无视新留白。有阅读背景时插图跟着
                // 正文栏走，那道固定留白也要算进去，否则图会越过背景内框的上边。
                // A page-start illustration sits at the top of the reading area: the fixed inset
                // above body text belongs to text and must not push the illustration down. A
                // user-set top margin is honoured, otherwise the first image ignores it. With a
                // reading background the illustration follows the body column, so the fixed inset
                // counts too or the image crosses the background's top edge.
                if (y == 0 && !app_settings_book_background_path()[0])
                    top = reader_area().y + s_margin[MARGIN_TOP];

                if (image->comic) {
                    ui_blit_gray_bitmap(fb, (EpdRect){left, top, image->width, image->height}, image->gray);
                    continue;
                }
                for (int iy = 0; iy < image->height; ++iy)
                    for (int ix = 0; ix < image->width; ++ix)
                        epd_draw_pixel(left + ix, top + iy,
                            ui_image_dither_gray(inline_ink_gray(image->gray[(size_t)iy * image->width + ix]),
                                                 left + ix, top + iy), fb);
            } else if (height >= UI_PX_CAPTION + 4 && width >= 70) {
                char notice[64]; copy_text(notice, sizeof(notice), "此插图暂无法显示");
                fit_text(notice, UI_PX_CAPTION, width - 8);
                ui_text_vc(fb, body.x + body.width / 2, body.y + y + height / 2,
                           UI_PX_CAPTION, notice, EPD_DRAW_ALIGN_CENTER, false);
            }
        }
    }
}
// 页脚整行固定一种字体：有卡上字体时跟随阅读字体，否则用内建补充位图。
// 页脚字体面与量宽/绘制已随三段槽位迁入 main/book/reader_chrome.c。
// The footer face with its metrics and painting moved to main/book/reader_chrome.c with the slots.
static void draw_reader_bookmark_mark(uint8_t *fb, size_t page, EpdRect body) {
    if (!bookmark_page_marked(page)) return;
    const int y = reader_area().y + 2;
    int height = 20;
    // 优先放右侧留白；边距很窄时缩进顶部空隙，不覆盖正文或改变分页。
    // Prefer the right gutter; with tight margins, fit into the top gap without covering text or reflowing.
    if (READER_WIDTH - body.x - body.width < 20 && body.y - y < height) height = body.y - y;
    if (height < 4) return;
    const int width = height * 7 / 10;
    const int x = READER_WIDTH - 4 - width;
    const int notch = height / 3;
    ui_fill_rect_fast((EpdRect){x, y, width, height - notch}, UI_GRAY_BLACK, fb);
    for (int row = 0; row < notch; ++row) {
        const int arm = 1 + (width - 2) * (notch - row - 1) / (2 * notch);
        const int py = y + height - notch + row;
        ui_fill_rect_fast((EpdRect){x, py, arm, 1}, UI_GRAY_BLACK, fb);
        ui_fill_rect_fast((EpdRect){x + width - arm, py, arm, 1}, UI_GRAY_BLACK, fb);
    }
}

// 只补画外框：进来的帧缓冲里已经有正文（整页重绘是 draw_reader 先清再画，预绘命中是整帧拷来的）。
// 这里再清一次会把刚画好的正文整块擦掉，页面上就只剩页眉、页脚和状态栏。
// Chrome only: the incoming frame already holds the body (draw_reader clears and paints it first;
// a prefetch hit copies the whole frame in). Clearing here again would erase the fresh body text and
// leave nothing on the page but the header, footer and status bar.
#if MOGO_READER_NIGHT_27
static void reader_night_copy_invert(uint8_t *restrict dst, const uint8_t *restrict src, size_t size) {
    // 两帧独立且正常为对齐内存；用等宽字一次读、反色、写入，保留逐字节兜底。
    // Frames are separate and normally aligned: read, invert and write once; keep a byte fallback.
    if (!(((uintptr_t)dst | (uintptr_t)src) & 3u)) {
        while (size >= 4) {
            uint32_t word;
            memcpy(&word, __builtin_assume_aligned(src, 4), sizeof(word));
            word = ~word;
            memcpy(__builtin_assume_aligned(dst, 4), &word, sizeof(word));
            src += 4;
            dst += 4;
            size -= 4;
        }
    }
    while (size--) *dst++ = (uint8_t)~*src++;
}

static void reader_night_invert(uint8_t *fb, EpdRect bounds) {
    // 区域转到物理坐标后按 4bpp 半字节反相，不碰相邻栏位。
    // Rotate to physical coordinates and invert packed 4bpp without touching adjacent chrome.
    const int width = epd_width(), height = epd_height();
    EpdRect r = bounds;
    switch (epd_get_rotation()) {
        case EPD_ROT_PORTRAIT: r = (EpdRect){width - r.y - r.height, r.x, r.height, r.width}; break;
        case EPD_ROT_INVERTED_LANDSCAPE: r.x = width - r.x - r.width; r.y = height - r.y - r.height; break;
        case EPD_ROT_INVERTED_PORTRAIT: r = (EpdRect){r.y, height - r.x - r.width, r.height, r.width}; break;
        default: break;
    }
    const int left = r.x < 0 ? 0 : r.x, right = r.x + r.width < width ? r.x + r.width : width;
    const int top = r.y < 0 ? 0 : r.y, bottom = r.y + r.height < height ? r.y + r.height : height;
    if (left >= right || top >= bottom) return;
    for (int y = top; y < bottom; ++y) {
        uint8_t *row = fb + (size_t)y * (width / 2);
        if (left & 1) row[left / 2] ^= 0xf0;
        if (right & 1) row[right / 2] ^= 0x0f;
        uint8_t *it = row + (left + 1) / 2;
        uint8_t *end = row + right / 2;
        // 半字节与非对齐边缘按字节处理；正文大块用对齐字，减少逐字节 PSRAM 读改写。
        // Keep the edges byte-wise and use aligned words for the body to reduce byte-wide PSRAM writes.
        while (it < end && ((uintptr_t)it & 3u)) *it++ ^= 0xff;
        while (end - it >= 4) {
            uint8_t *aligned = __builtin_assume_aligned(it, 4);
            uint32_t word;
            memcpy(&word, aligned, sizeof(word));
            word = ~word;
            memcpy(aligned, &word, sizeof(word));
            it += sizeof(word);
        }
        while (it < end) *it++ ^= 0xff;
    }
}
#endif

static void draw_reader_composite(uint8_t *fb, uint8_t *base, size_t page) {
    ui_text_set_system_scale(false);
    if (app_settings_reader_statusbar()) ui_nav_status(base);
    draw_reader_header(base);
    EpdRect body=body_rect();
    if (book_layout_page_has_chapter_lead(page) && s_chapter_heading_title[0] &&
        (s_chapter_lead_height || s_chapter_lead_width)) {
        if (app_settings_book_vertical()) {
            // 竖排题头站在本页预留的列里，正文从它左边接着排。
            // The heading occupies this page’s reserved columns; the body continues to its left.
            draw_vertical_heading(base, body);
        } else {
            // 样式与字号都来自阅读设置：只改这两个实参，绘制与排版预留仍然同源。
            // The style and the size both come from the reader's settings, so wiring them changes
            // these two arguments while painting stays tied to the reservation.
            draw_reader_title_style(base, reader_heading_band(body.y + book_layout_chapter_lead_y(page)),
                                    (int)app_settings_book_title_style(),
                                    (int)app_settings_book_title_size(),
                                    s_chapter_heading_label, s_chapter_heading_title);
        }
    }
#if MOGO_READER_NIGHT_27
    const bool night = reader_night_active();
    if (night) {
        if (s_highlights_loaded && s_highlights.count) {
            size_t hl_count = 0;
            const book_layout_glyph_t *hl_glyphs = book_layout_glyphs(page, &hl_count);
            uint32_t skip_id = s_dictionary_selection.active ? s_highlight_active_id : 0;
            ui_reader_highlight_draw_saved(base, &s_highlights, (uint16_t)s_reader_session.position.chapter,
                                           skip_id, hl_glyphs, hl_count, book_layout_vertical(),
                                           app_settings_book_reading_line() != 0);
        }
        draw_reader_bookmark_mark(base, page, body);
    } else
#endif
    {
        ui_reader_background_paint(base, (EpdRect){0,0,READER_WIDTH,READER_HEIGHT}, true);
        draw_reader_images(base, page, body);
        if (s_highlights_loaded && s_highlights.count) {
            size_t hl_count = 0;
            const book_layout_glyph_t *hl_glyphs = book_layout_glyphs(page, &hl_count);
            uint32_t skip_id = s_dictionary_selection.active ? s_highlight_active_id : 0;
            ui_reader_highlight_draw_saved(base, &s_highlights, (uint16_t)s_reader_session.position.chapter,
                                           skip_id, hl_glyphs, hl_count, book_layout_vertical(),
                                           app_settings_book_reading_line() != 0);
        }
        draw_reader_bookmark_mark(base, page, body);
    }
    EpdRect track = progress_rect();
    if (s_chrome_visible[1]) {
        // 显示时文字顶为带顶+27；隐藏后带顶下移19px，文字顶仍保持原位置。
        // Text starts 27px below the shown band; hiding moves the band down 19px and keeps the text fixed.
        if (s_reader_progress_bar) {
            EpdRect bar = {track.x, track.y + 8, track.width, 6};
            ui_fill_round_rect(base, bar, 3, UI_GRAY_LIGHT);
            bar.width = bar.width * (int)percent(page) / 100;
            if (bar.width) ui_fill_round_rect(base, bar, 3, UI_GRAY_BLACK);
        }
        // 页脚文字行三段槽位：字号不随正文设置，布局与截短在 reader_chrome 内完成。
        // The footer text row's three slots: the size never follows body settings; layout and
        // trimming live in reader_chrome.
        reader_chrome_data_t data;
        reader_chrome_data(&data);
        const int text_top = track.y + 27 - (s_reader_progress_bar ? 0 : READER_FOOTER_PROGRESS_SPACE);
        reader_chrome_draw_footer_row(base, &data, text_top, 28, track.x, track.x + track.width);
    } else if (s_reader_progress_bar) {
        EpdRect bar = {track.x, track.y + 3, track.width, 3};
        ui_fill_round_rect(base, bar, 1, 0x90);
        bar.width = bar.width * (int)percent(page) / 100;
        if (bar.width) ui_fill_round_rect(base, bar, 1, UI_GRAY_BLACK);
    }
#if MOGO_READER_NIGHT_27
    if (night) {
        // 整张页面反色，包含状态栏、页眉页脚和留白。/ Invert all chrome and gutters with the body.
        if (base == fb) reader_night_invert(fb, (EpdRect){0, 0, READER_WIDTH, READER_HEIGHT});
        else reader_night_copy_invert(fb, base, (size_t)epd_width() * epd_height() / 2);
    }
#endif
    draw_reader_panel(fb);
    if (s_dictionary_notice_until) ui_reader_dictionary_notice(fb);
    if (s_dictionary_selection.active) {
        size_t count = 0; const book_layout_glyph_t *glyphs = book_layout_glyphs(page, &count);
        ui_reader_dictionary_selection_ex(fb, &s_dictionary_selection, glyphs, count, book_layout_vertical());
        if (s_highlight_menu.mode != UI_HL_MENU_NONE) {
            ui_reader_highlight_menu_draw(fb, &s_highlight_menu);
        } else if (s_dictionary_view.open) {
            ui_reader_dictionary_draw(fb, &s_dictionary_view, &s_dictionary_result,
                s_dictionary_result.query[0] ? s_dictionary_result.query : s_dictionary_selection.query);
        }
    }
    if (s_landscape_notice_open)
        ui_reader_notice_confirm_draw(fb, s_landscape_turn_notice, "今后不再提示", "确认",
                                      s_landscape_notice_mute, app_settings_system_font_size());
    ui_reader_notice_draw(fb, s_reader_notice, app_settings_system_font_size());
}
static void draw_reader_outer(uint8_t *fb, size_t page) {
    draw_reader_composite(fb, fb, page);
}
static void draw_reader(uint8_t *fb,size_t page) {
    ui_text_set_system_scale(false);ui_clear_page(fb);
    book_layout_draw_page(fb,page,body_rect(),s_px);
    draw_reader_outer(fb,page);
}
// 页面决定是否允许预绘；任务只借用本次推屏的稳定几何和布局。
// The page authorizes prefetch; the worker borrows stable geometry and layout for this presentation.
static bool reader_prefetch_target(size_t *target) {
    if (s_view != READING || !s_text || s_toolbar || s_clear_confirm || s_landscape_notice_open ||
        s_reader_panel != READER_PANEL_NONE || s_dictionary_selection.active) return false;
    const size_t page = s_reader_session.position.page, pages = book_layout_page_count();
    if (page >= pages) return false;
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
        return true;
    }
#endif
    if (page + 1 >= pages || book_layout_page_image_count(page) || book_layout_page_image_count(page + 1)) return false;
    *target = page + 1;
    return true;
}
static bool kick_prep(void) {
    size_t target;
    return reader_prefetch_target(&target) && reader_prefetch_start(target, body_rect(), s_px, fb_bytes());
}
static void reader_prefetch_idle(app_ctx_t *ctx) {
    size_t target;
    if (ctx->consumed || ctx->request_app || ctx->request_menu || ctx->request_return ||
        (ctx->touch && ctx->touch->touched) || !reader_prefetch_target(&target)) return;
    reader_prefetch_work_idle(target);
}
static size_t current_toc_position(void) {
    size_t txt;
    if (book_navigation_txt_position(s_reader_session.position.chapter,
            reader_page_offset(s_reader_session.position.page), &txt)) return txt;
    size_t count = book_navigation_count();
    if (s_selected_toc < count && book_navigation_chapter(s_selected_toc) == s_reader_session.position.chapter)
        return s_selected_toc;
    size_t selected = SIZE_MAX;
    size_t best_chapter = 0;
    for (size_t i = 0; i < count; ++i) {
        size_t chapter = book_navigation_chapter(i);
        if (chapter > s_reader_session.position.chapter) break;
        if (selected == SIZE_MAX || chapter > best_chapter) { selected = i; best_chapter = chapter; }
    }
    return selected;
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
    if (s_view == HIGHLIGHT_NOTE) { ui_reader_highlight_editor_draw(fb, s_hl_note_quote, &s_hl_note_input, s_hl_note_notice); unlock_draw(); return; }
    if (s_view == PRESET_RENAME) {
        const reader_preset_t *p = (s_preset_rename_slot >= 0 && s_preset_rename_slot < READER_PRESET_SLOTS)
            ? &s_presets_store.slots[s_preset_rename_slot] : NULL;
        ui_reader_presets_rename_draw(fb, p, s_preset_rename_slot, &s_preset_rename_input, s_preset_rename_notice);
        unlock_draw();
        return;
    }
    if (s_view == SEARCH) { draw_search(fb); unlock_draw(); return; }
    if (s_view == IMPORT) { draw_import(fb); unlock_draw(); return; }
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
        book_toc_render(fb, s_reader_session.book.title[0] ? s_reader_session.book.title : s_reader_session.book.chapter_title,
                        book_navigation_count(), current_toc_position(), ctx->leaf,
                        s_text ? percent(s_reader_session.position.page) : 0u, s_message);
        if (s_toc_jump_open)
            book_toc_render_jump(fb, s_toc_jump_mode, book_navigation_count(), s_toc_jump_percent,
                                 s_toc_jump_label, s_toc_jump_title);
        unlock_draw();
        return;
    }
    if (s_view == READING && s_text) {
        draw_reader(fb, s_reader_session.position.page);
        unlock_draw();
        return;
    }
    ui_clear_page(fb);
    // 留白保持纯白，灰阶只由封面和书架材质生成，避免整块背景被当成灰色驱动。
    // Keep whitespace white; only covers and shelf materials create grays, avoiding gray drive over the whole background.
    ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,UI_NAV_TOP},UI_GRAY_WHITE,fb);
    // 题头和分页使用白底，避免整块灰底在进入书架时产生不必要的深色过渡。
    // Keep title and pagination white so entering the shelf does not drive an unnecessary gray-background transition.
    ui_fill_rect_fast((EpdRect){0,0,UI_LOCK_WIDTH,192},UI_GRAY_WHITE,fb);
    ui_fill_rect_fast((EpdRect){0,992,UI_LOCK_WIDTH,UI_NAV_TOP-992},UI_GRAY_WHITE,fb);
    ui_nav_status(fb);
    char category_title[BOOK_STORE_PATH_MAX];
    const int category_selected = book_shelf_categories_selected(&s_shelf_categories);
    if(s_shelf_selecting)snprintf(category_title,sizeof(category_title),ui_tr("已选 %u 本"),(unsigned)selected_count());
    else copy_text(category_title,sizeof(category_title),shelf_category_name(category_selected));
    EpdRect title=s_shelf_selecting?(EpdRect){36,80,256,80}:shelf_category_title_rect();
    if(!s_shelf_selecting)title.width-=54;
    int title_px=34;
    if(!s_shelf_selecting && category_selected<2)
        while(title_px>12 && ui_text_fixed_width_px(ui_text_effective_px(title_px),category_title)>title.width)--title_px;
    fit_text(category_title,title_px,title.width);
    shelf_label(fb,title,title_px,category_title,false);
    int title_width=ui_text_fixed_width_px(ui_text_effective_px(title_px),category_title);
    if(!s_shelf_selecting)ui_draw_icon(fb,36+title_width+27,120,26,
        book_shelf_categories_menu_is_open(&s_shelf_categories) ? UI_ICON_CHEVRON_UP : UI_ICON_CHEVRON_DOWN,UI_GRAY_BLACK);
    draw_shelf_header_button(fb, shelf_manage_rect(), 0);
    draw_shelf_header_button(fb, shelf_import_rect(), 1);
    if(!s_shelf_selecting)for(int action=2;action<4;++action)
        draw_shelf_header_button(fb,shelf_header_action_rect(action),action);
    if(!s_shelf_selecting && ui_header_bg_active())
        ui_header_bg_apply_fade(fb,(EpdRect){0,0,UI_LOCK_WIDTH,176},NULL,176,UI_HEADER_BG_FADE_OTHER_PX);
    if(s_shelf_selecting && category_selected>=2){
        EpdRect more=book_selection_rect(BOOK_SELECTION_MORE);
        ui_draw_control_frame(fb,more,8,selected_count()?0x50:0x90);
        ui_draw_icon(fb,more.x+more.width/2,more.y+more.height/2,34,UI_ICON_ELLIPSIS,selected_count()?0:0x90);
    }
    if(s_shelf_selecting){
        EpdRect filter=book_selection_rect(BOOK_SELECTION_FILTER);
        ui_draw_control_frame(fb,filter,8,0x50);
        shelf_label(fb,(EpdRect){52,184,280,76},24,shelf_category_name(category_selected),false);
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
        EpdRect list=s_shelf_selecting?(EpdRect){36,280,612,720}:(EpdRect){36,184,612,788};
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
    if (s_message[0] || s_shelf_warning[0]) {
        const int notice_y = notepad ? (s_shelf_selecting ? 995 : 1063) :
                             show_titles ? (s_shelf_selecting ? 260 : 170) :
                                           (s_shelf_selecting ? 998 : 984);
        shelf_label(fb,(EpdRect){UI_MARGIN,notice_y,612,show_titles ? 20 : 22},17,
                    s_message[0]?s_message:s_shelf_warning,false);
    }
    if(!notepad && app_settings_main_refresh_mode()==APP_MAIN_REFRESH_NORMAL){
        // 32列对齐后的封面/书架区；顶部状态栏、题头和下方分页不做黑色强整理。
        // Aligned cover/furniture area; status, title and lower pagination never enter the dark settling pass.
        const EpdRect artwork=s_shelf_selecting?(EpdRect){0,272,UI_LOCK_WIDTH,736}:(EpdRect){0,192,UI_LOCK_WIDTH,800};
        display_main_transition_gray_bands(&artwork,1);
    }
    draw_shelf_pager(fb, s_visible_count, ctx->leaf, leaves());
    if(s_shelf_selecting) {
        for(int row=0;!notepad && row<shelf_rows() && ctx->leaf*shelf_rows()+row<s_visible_count;++row){
            EpdRect card=row_rect(row),check={card.x+12,card.y+10,38,38};
            ui_fill_round_rect(fb,check,5,UI_GRAY_WHITE);ui_draw_control_frame(fb,check,5,0);
            if(s_shelf[ctx->leaf*shelf_rows()+row].selected)ui_draw_icon(fb,check.x+19,check.y+19,32,UI_ICON_CHECK,0);
        }
        char selected[64];snprintf(selected,sizeof(selected),ui_tr("查看已选 (%u)"),selected_count());
        book_selection_button(fb,book_selection_rect(BOOK_SELECTION_REVIEW),26,selected,true,false);
        snprintf(selected,sizeof(selected),ui_tr("归类 %u 本"),selected_count());
        book_selection_button(fb,book_selection_rect(BOOK_SELECTION_SUBMIT),28,selected,selected_count()>0,true);
    }
    if(!s_shelf_selecting)ui_nav_draw(fb,1);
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
    stats.chapter = reader_memory_owned(chapter->utf8) + reader_memory_owned(chapter->blocks) +
        reader_memory_owned(chapter->images) + reader_memory_owned(chapter->runs) +
        reader_memory_owned(chapter->links) + reader_memory_owned(chapter->anchors) +
        reader_memory_owned(chapter->strings);
    for (size_t i = 0; i < chapter->image_count; ++i)
        stats.chapter += reader_memory_owned(chapter->images[i]);
    stats.page_images = reader_memory_owned(s_page_images);
    for (int i = 0; i < s_page_image_count; ++i)
        stats.page_images += reader_memory_owned(s_page_images[i].gray);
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
    const bool pending = s_font_picker_page_pending;
    s_font_picker_page_pending = false;
    if (!pending || redraw != APP_REDRAW_AREA || s_view != READING ||
        s_reader_panel != READER_PANEL_FONT_PICKER || ctx->request_app) return false;
    // 翻页只准备当前页预览并局部刷新底部字体面板，避免重绘整页正文。
    // Page flips prepare only the visible page's previews and refresh only the bottom sheet without repainting the book body.
    prepare_font_picker_previews();
    lock_draw();
    ui_text_set_system_scale(true);
    draw_font_picker(ctx->fb);
    ui_text_set_system_scale(false);
    unlock_draw();
    const int top = reader_font_picker_top();
    const EpdRect area = {0, top, UI_LOCK_WIDTH, UI_LOCK_HEIGHT - top};
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_DETAIL, area, DISPLAY_REFRESH_DEFAULT));
    return true;
}

static bool reader_presets_present(app_ctx_t *ctx, app_redraw_t redraw) {
    const bool feedback = s_preset_feedback_pending;
    const bool partial = s_preset_sheet_partial_pending;
    s_preset_feedback_pending = false;
    s_preset_sheet_partial_pending = false;
    if ((!feedback && !partial) || redraw != APP_REDRAW_AREA || s_view != READING ||
        s_reader_panel != READER_PANEL_TYPOGRAPHY_PRESETS || ctx->request_app) {
        return false;
    }
    if (feedback) {
        guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    // 弹层切换、保存与删除只重绘并局刷底部预设抽屉，不重绘整页正文。
    // Modal toggles, saves and deletes repaint and locally refresh only the bottom presets sheet.
    lock_draw();
    app_lock_font_t saved_font;
    app_font_begin_lock(&saved_font);
    ui_text_set_system_scale(true);
    draw_reader_presets_sheet(ctx->fb);
    ui_text_set_system_scale(false);
    app_font_end_lock(&saved_font);
    unlock_draw();
    const EpdRect area = {0, UI_READER_PRESETS_SHEET_TOP, UI_LOCK_WIDTH,
                          UI_LOCK_HEIGHT - UI_READER_PRESETS_SHEET_TOP};
    // 沿用阅读无黑闪 GL16 差分波形局刷底部抽屉，避免 DISPLAY_REFRESH_DETAIL 触发默认波形黑闪。
    // Use the non-flashing reader GL16 differential intent for the bottom sheet instead of DISPLAY_REFRESH_DETAIL.
    guard_draw_result(ctx->hl, display_refresh_area(ctx->hl, DISPLAY_REFRESH_READER_BODY, area, DISPLAY_REFRESH_DEFAULT));
    return true;
}

static bool present(app_ctx_t* ctx, app_redraw_t redraw) {
    if (redraw != APP_REDRAW_NONE && redraw != APP_REDRAW_DONE && reader_orientation_sync())
        redraw = APP_REDRAW_FULL;
    // 开关标记只对本次推屏有效：提前返回也不留给下一帧。
    // The toggle flag applies to this present only; consume it even on an early return.
    const bool tools_toggle = s_reader_tools_toggle;
    s_reader_tools_toggle = false;
    if (reader_slider_present(ctx, redraw)) return true;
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
    if(s_shelf_key_paint_pending && redraw==APP_REDRAW_AREA && s_view==SHELF && !ctx->request_app){
        s_shelf_key_paint_pending=false;
        guard_draw_result(ctx->hl,display_refresh_area(ctx->hl, DISPLAY_REFRESH_FEEDBACK, s_area, DISPLAY_REFRESH_DEFAULT));
        return true;
    }
    // 输入不准备封面或正文；候选停顿只整理词栏，不累计整页清屏次数。
    // Input skips cover/body preparation; idle candidate settling affects only its strip and not whole-page cleanup counting.
    if (redraw == APP_REDRAW_AREA && (s_view == EDIT || s_view == SEARCH || s_view == CATEGORIES || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME)) {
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
    if (s_view == READING && s_text) {
        (void)ui_reader_background_prepare(reader_background_path());
        prepare_inline_image();
        if (s_reader_panel == READER_PANEL_FONT_PICKER) prepare_font_picker_previews();
    }
    int64_t start = esp_timer_get_time();
    const int64_t frame_minute=ui_nav_clock_minute();
    const int frame_power=reader_status_power();
    const uint32_t frame_chrome=s_view == READING && s_text ? reader_chrome_fingerprint() : 0;
    if (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL) render(ctx, ctx->fb);
    const bool status_pending=reader_status_prepare(ctx,redraw,frame_minute,frame_power,frame_chrome);
    bool prep = kick_prep();
    int64_t drawn = esp_timer_get_time();
#if CONFIG_READER_PERF
    reader_perf_scope_t display_scope = reader_perf_scope_begin(READER_PERF_DISPLAY);
#endif
    // 本地细点阵挡板已是黑白目标，不注册灰区，省去暂存和第二轮GL16。
    // Local fine-dot guards are already BW targets; omit gray bands to skip staging and the second GL16 pass.
    if (s_view == SHELF && s_shelf_page_pending) display_main_transition_shelf_page();
    s_shelf_page_pending = false;
    enum EpdDrawError err;
    bool image_gray_refresh = s_reader_image_refresh_pending && s_view == READING &&
        s_reader_panel == READER_PANEL_NONE && !s_toolbar && !s_clear_confirm;
    const bool any_notice = s_reader_notice[0] != 0 || s_landscape_notice_open;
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
        .area = s_area, .body_area = reader_area(), .status_area = reader_status_area(), .footer_area = progress_rect(),
        .tools_area = reader_tools_area(),
        .screen_area = {0, 0, READER_WIDTH, READER_HEIGHT},
        .water_dir = s_water_turn_dir,
        .reading = s_view == READING, .reader_body = s_view == READING && s_text,
        .prior_reader = s_presented_view == (int)READING,
        .image_page = reader_image_slots(s_reader_session.position.page) > 0,
        .image_gray_refresh = image_gray_refresh,
        .comic_page = image_gray_refresh && s_page_images && s_page_images[0].comic,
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
    reader_present_result_t output = reader_present_output(ctx->hl, &output_request);
    err = output.error;
    tools_band = output.tools_band;
    if (output.footer_updated) {
        if (s_reader_footer_strong)
            ESP_LOGI(TAG, "reader footer gl16 pct=%u", percent(s_reader_session.position.page));
        else
            ESP_LOGI(TAG, "reader regions body_h=%d footer=diff pct=%u", s_area.height, percent(s_reader_session.position.page));
    }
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
    ESP_LOGI(TAG, "present draw=%lld display=%lld join=%lld ms", (drawn - start) / 1000,
             (displayed - drawn) / 1000, (esp_timer_get_time() - displayed) / 1000);
    if (!output.defer_error_recovery) guard_draw_result(ctx->hl, err);
#if CONFIG_READER_PERF
    reader_perf_finish(err == EPD_DRAW_SUCCESS);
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
    const bool body_updated = !tools_band &&
        (redraw == APP_REDRAW_PAGE || redraw == APP_REDRAW_FULL ||
         (s_area.x <= output_request.body_area.x && s_area.y <= output_request.body_area.y &&
          s_area.x + s_area.width >= output_request.body_area.x + output_request.body_area.width &&
          s_area.y + s_area.height >= output_request.body_area.y + output_request.body_area.height));
    reader_excerpt_presented(reader_frame_ok && reader_image_slots(s_reader_session.position.page) == 0 &&
        !s_reader_notice[0] && !s_dictionary_notice_until, body_updated);
    s_reader_text_frame = reader_frame_ok && !reader_background_path()[0];
    s_reader_stable_frame = reader_frame_ok;
    s_reader_cleanup = false;
    s_reader_image_refresh_pending = false;
    s_presented_view = (int)s_view;
    s_presented_panel = (int)s_reader_panel;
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
        reader_progress_note_frame(err == EPD_DRAW_SUCCESS && app_book_reader_body_visible() && !s_dictionary_view.open);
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
        reader_image_slots(s_reader_session.position.page) > 0 && s_page_images;
    lock_draw();
    const uint8_t *prepared = NULL;
    if (!s_toolbar && !s_clear_confirm) {
        prepared = reader_prefetch_frame(s_reader_session.position.page);
        if (!prepared && reader_prefetch_resume(s_reader_session.position.page)) prepared = reader_prefetch_frame(s_reader_session.position.page);
    }
    bool cached = prepared != NULL;
    if (cached) {
        const size_t page = s_reader_session.position.page;
        memcpy(ctx->fb, prepared, fb_bytes());
        // 这一页没有经过同步绘制，接管预绘时记下的内链命中表。
        // This page skipped the synchronous draw, so take over the hit table recorded during
        // its prefetch.
        book_layout_adopt_page(page);
        draw_reader_outer(ctx->fb, page);
    }
    else draw_reader(ctx->fb, s_reader_session.position.page);
    // 下一页可能预渲染于数分钟前，复制后以当前时间重绘状态栏。
    // A prefetched page can be minutes old; replace its status with the current time.
    if (cached && reader_status_visible()) reader_status_paint(ctx->fb);
    unlock_draw();
    ESP_LOGI(TAG, "paint cached=%d ms=%lld", cached, (esp_timer_get_time() - started) / 1000);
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
static void flush_ticket_stats(void) {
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
    s_blocks = content->blocks;
    s_block_count = content->count;
    s_links = content->links;
    s_link_count = content->link_count;
    s_anchors = content->anchors;
    s_anchor_count = content->anchor_count;
    s_link_strings = content->strings;
    s_images = content->images;
    s_image_count = content->image_count;
}
static void free_book(void) {
    const bool had_book = s_reader_session.book.path[0] != 0;
    ui_reader_bg_sheet_close();
    bookmark_snapshot_replace(NULL);
    highlights_snapshot_clear();
    book_ticket_set_live(NULL);
    dictionary_cancel();
    (void)book_excerpt_flush(s_reader_session.book.path);
    book_excerpt_reset(); s_excerpt_forward = false;
    flush_ticket_stats();
    (void)app_reading_journal_flush();
    e0470_page_turn_release();
    s_water_turn_pending = false;
    s_reader_notice[0] = 0;
    s_landscape_notice_open = s_landscape_notice_mute = false;
    s_progress_frame_ms = 0;
    s_reader_turn_pending = s_reader_text_frame = s_reader_stable_frame = false;
    pending_progress_t* pending = pending_find(s_reader_session.book.path);
    if (pending && !pending->dirty) pending_discard(s_reader_session.book.path);
    // 关书所在的 UI 边界已交还预绘；不把上一册的帧留到书架。
    // The close runs after prefetch handoff; don't retain the previous book's frame on the shelf.
    if (had_book) reader_prefetch_discard();
    else invalidate_prep();
    book_layout_set_image_dims(NULL, NULL);
    s_reader_dims_ctx = (reader_dims_ctx_t){0};
    reader_session_release_layout(&s_reader_session);
    book_layout_set_chapter_lead(0, 0);
    book_layout_set_chapter_lead_width(0);
    s_chapter_lead_skip = s_chapter_lead_height = s_chapter_lead_row_height = 0;
    s_chapter_lead_width = 0;
    s_chapter_heading_title[0] = s_chapter_heading_label[0] = s_chapter_toc_title[0] = 0;
    reader_session_release_chapter(&s_reader_session);
    reader_bind_chapter();
    release_page_images();
    s_reader_image_refresh_pending = false;
    s_selected_toc = SIZE_MAX;
    s_jump_offset = SIZE_MAX;
    reader_session_close(&s_reader_session);
    display_orientation_set(DISPLAY_ORIENTATION_PORTRAIT);
    s_orientation = (reader_orientation_t){.locked = s_reader_locked_orientation};
    s_orientation_retry_ms = 0;
    book_layout_set_image_bleed_width(app_settings_book_background_path()[0] ? 0 : UI_LOCK_WIDTH);
    app_font_activate_system();
#if MOGO_READER_NIGHT_27
    app_font_suppress_reading_antialias(false);
#endif
#if CONFIG_READER_PERF && CONFIG_READER_MEMORY
    reader_memory_snapshot("book_closed");
#endif
}
// 通栏之后一页位图更大：装不下就按最大空闲块等比缩一档——图小一圈也胜过整页消失。
// A full-bleed page bitmap is larger: when it does not fit, step the aspect-preserving size down
// into the largest free block. A slightly smaller illustration still beats a missing one.
static uint8_t *alloc_page_bitmap(int *width, int *height, size_t *pixels) {
    uint8_t *gray = heap_caps_malloc(*pixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (gray) return gray;
    size_t room = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (room == 0) return NULL;
    for (int guard = 0; guard < 24 && *pixels > room; ++guard) {
        *width = *width > 1 ? *width * 7 / 8 : 1;
        *height = *height > 1 ? *height * 7 / 8 : 1;
        *pixels = (size_t)*width * (size_t)*height;
    }
    if (*pixels > room) return NULL;
    gray = heap_caps_malloc(*pixels, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (gray)
        ESP_LOGW(TAG, "inline illustration shrunk to %dx%d, free block %u KB",
                 *width, *height, (unsigned)(room / 1024));
    return gray;
}
static void release_page_images(void) {
    for (int i = 0; i < s_page_image_count; ++i) free(s_page_images[i].gray);
    free(s_page_images); s_page_images = NULL; s_page_image_count = 0;
    s_page_images_for = SIZE_MAX;
}

static void prepare_inline_image(void) {
    if (reader_images_hidden()) {
        release_page_images();
        return;
    }
    uint32_t generation = book_layout_generation();
    if (s_page_images_for == s_reader_session.position.page && s_page_images_generation == generation) return;
    // 纯文字跨页不应作废已排好的下一页；布局代次改变或任一侧有插图时才失效。
    // Preserve the prefetched next text page; invalidate only across layout generations or image-bearing pages.
    const bool changed_layout_or_image = s_page_images_generation != generation || s_page_image_count > 0;
    release_page_images();
    s_page_images_for = s_reader_session.position.page; s_page_images_generation = generation;
    // 插图不显示没有别的症状，每条失败路径以前都是静默 continue；这里把结局记下来，
    // 免得继续靠猜。
    // A missing illustration has no other symptom and every failure path used to be a silent
    // continue; record the outcome instead of guessing.
    int count = reader_image_slots(s_reader_session.position.page);
    if (changed_layout_or_image || count > 0) invalidate_prep();
    size_t psram_before = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!count || count > (int)HTML_TEXT_MAX_BLOCKS) {
        ESP_LOGI(TAG, "inline page %u: %d image slots", (unsigned)s_reader_session.position.page, count);
        return;
    }
    s_page_images = heap_caps_calloc((size_t)count, sizeof(*s_page_images), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_page_images) {
        // 分配失败时计数必须跟着归零：release_page_images 会按计数遍历这张表。
        // The count has to follow the table to zero: release_page_images walks it by count.
        s_page_image_count = 0;
        ESP_LOGW(TAG, "inline page %u: no PSRAM for %d slots", (unsigned)s_reader_session.position.page, count);
        return;
    }
    s_page_image_count = count;
    // 逐张解码并立即释放压缩数据；全页灰阶位图的总面积不超过插图区域。
    // Decode serially and release each encoded buffer; the page's bitmap area stays within its
    // illustration region.
    EpdRect band = book_layout_image_rect();
    size_t pixels_left = (size_t)band.width * band.height;
    int decoded = 0;
    for (int i = 0; i < count; ++i) {
        int index = -1, width = 0, height = 0;
        if (!reader_image_slot(s_reader_session.position.page, i, &index, NULL, &width, &height) ||
            index < 0 || (size_t)index >= s_image_count || width <= 0 || height <= 0) {
            ESP_LOGW(TAG, "inline %d: slot i=%d width=%d height=%d", i, index, width, height);
            continue;
        }
        uint8_t *encoded = NULL; size_t size = 0; bool png = false;
        esp_err_t err = book_chapter_image(s_reader_session.position.chapter, s_images[index], &encoded, &size, &png);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "inline %d %s: read %s", i, s_images[index], esp_err_to_name(err));
            free(encoded);
            continue;
        }
        unsigned source_w = 0, source_h = 0;
        if (book_image_dimensions(encoded, size, png, &source_w, &source_h) && source_w && source_h) {
            // 回退槽也使用真实宽高等比缩小，避免尺寸探测失败时拉伸图片。
            // Aspect-fit even fallback slots from decoded dimensions, avoiding stretched unknown-size images.
            uint64_t w = source_w, h = source_h;
            if (w > (unsigned)width) { h = h * width / w; w = width; }
            if (h > (unsigned)height) { w = w * height / h; h = height; }
            width = w ? (int)w : 1; height = h ? (int)h : 1;
            size_t pixels = (size_t)width * height;
            if (pixels > pixels_left) {
                ESP_LOGW(TAG, "inline %d: %ux%u over %u px budget",
                         i, (unsigned)width, (unsigned)height, (unsigned)pixels_left);
                free(encoded);
                continue;
            }
            uint8_t *gray = alloc_page_bitmap(&width, &height, &pixels);
            if (gray == NULL) {
                ESP_LOGW(TAG, "inline %d: no PSRAM for %u px (free %u)",
                         i, (unsigned)pixels,
                         (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
                free(encoded);
                continue;
            }
            const bool comic = book_is_epub_comic() && book_layout_page_image(s_reader_session.position.page) == index;
            bool ok = comic ? image_comic_grayscale(encoded, size, png, width, height, gray)
                            : book_image_grayscale(encoded, size, png, width, height, gray);
            if (ok) {
                if (comic)
                    image_enhance_comic(gray, width, height, source_w > (unsigned)width || source_h > (unsigned)height);
                s_page_images[i] = (reader_image_t){gray, width, height, comic};
                pixels_left -= pixels;
                ++decoded;
            } else {
                ESP_LOGW(TAG, "inline %d: grayscale decode failed", i);
                free(gray);
            }
        } else {
            ESP_LOGW(TAG, "inline %d: unknown dimensions (%u bytes, png=%d)", i, (unsigned)size, (int)png);
        }
        free(encoded);
        vTaskDelay(1);
    }
    // 只在有图没画出来时汇总：插图缺失没有别的症状，而每次都打会把日志淹掉。
    // Summary only when something did not make it: a missing illustration has no other symptom,
    // and logging every page would drown the console.
    if (decoded < count) {
        ESP_LOGW(TAG, "inline page %u: %d/%d decoded, psram %u->%u KB", (unsigned)s_reader_session.position.page, decoded, count,
                 (unsigned)(psram_before / 1024),
                 (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) / 1024));
    }
}
typedef struct {
    size_t start, skip;
    unsigned height, width;
    reader_dims_ctx_t dims;
} chapter_layout_undo_t;

static void chapter_restore_images(void *ctx) {
    const chapter_layout_undo_t *undo = ctx;
    // 候选章释放前恢复图片借用。/ Restore image borrows before freeing the candidate.
    s_reader_dims_ctx = undo->dims;
}

static void chapter_restore_lead(void *ctx) {
    const chapter_layout_undo_t *undo = ctx;
    s_chapter_lead_start = undo->start;
    s_chapter_lead_skip = undo->skip;
    s_chapter_lead_height = undo->height;
    s_chapter_lead_width = undo->width;
    book_layout_set_chapter_lead_after(undo->start, undo->skip, undo->height);
    book_layout_set_chapter_lead_width(undo->width);
}

static bool load_chapter_at_impl(app_ctx_t *ctx, size_t chapter, size_t offset,
                                bool last_page, const char *anchor, size_t source_offset,
                                bool keep_session_on_layout_loss) {
    dictionary_cancel();
    bool clear_toc = chapter != s_reader_session.position.chapter || (!anchor && source_offset == SIZE_MAX);
    reader_chapter_t candidate = {0};
    esp_err_t err = reader_chapter_read_styled(&candidate, chapter, anchor, source_offset,
                                               body_rect().height, READER_HEADING_BAND_HEIGHT,
                                               book_layout_book_styles(), book_layout_images_visible());
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "chapter load failed: %s", esp_err_to_name(err));
        copy_text(s_message, sizeof(s_message), "加载失败，请检查存储卡后重试");
        return false;
    }
    chapter_layout_undo_t undo = {
        .start = s_chapter_lead_start, .skip = s_chapter_lead_skip, .height = s_chapter_lead_height,
        .width = s_chapter_lead_width, .dims = s_reader_dims_ctx,
    };
    reader_chapter_rollback_t rollback = {
        .ctx = &undo, .restore_images = chapter_restore_images,
        .restore_lead = chapter_restore_lead,
    };
    lock_draw();
    invalidate_prep();
    // 题头几何按当前模式重算，横排留顶部行高、竖排留右侧列宽，绘制与预留不会错开。
    // Recompute the heading geometry for the current mode -- rows at the top horizontally,
    // columns at the right vertically -- so drawing and reservation cannot drift apart.
    apply_chapter_lead(candidate.heading, candidate.label, candidate.lead_start,
                       candidate.lead_skip, candidate.lead_height);
    s_reader_dims_ctx = (reader_dims_ctx_t){chapter, candidate.content.images, candidate.content.image_count};
    book_layout_set_image_dims(reader_image_dims, &s_reader_dims_ctx);
    reader_chapter_result_t result = reader_chapter_apply_locked(&s_reader_session, &candidate,
                                                                body_rect(), s_px, &rollback);
    if (result != READER_CHAPTER_APPLIED) {
        unlock_draw();
        // 预设试排的调用方会用旧设置恢复；普通跳转仍在失去页表时关书。
        // Preset trials restore under the old settings; ordinary navigation still closes on layout loss.
        if (result == READER_CHAPTER_LOST_LAYOUT && !keep_session_on_layout_loss) {
            free_book();
            s_view = SHELF;
            ctx->leaf = 0;
        }
        copy_text(s_message, sizeof(s_message), "排版失败：内存不足或章节过长");
        return false;
    }
    reader_bind_chapter();
    release_page_images();
    s_reader_session.position.chapter = chapter;
    if (clear_toc) s_selected_toc = SIZE_MAX;
    s_chapter_lead_start = candidate.lead_start;
    s_chapter_lead_skip = candidate.lead_skip;
    s_chapter_lead_row_height = candidate.lead_height;
    copy_text(s_chapter_heading_title, sizeof(s_chapter_heading_title), candidate.heading);
    copy_text(s_chapter_heading_label, sizeof(s_chapter_heading_label), candidate.label);
    copy_text(s_chapter_toc_title, sizeof(s_chapter_toc_title), candidate.toc_title);
    s_reader_session.position.page = last_page ? book_layout_page_count() - 1 :
             book_layout_page_for_offset(anchor || source_offset != SIZE_MAX ? candidate.anchor_offset : offset);
    s_jump_offset = anchor || source_offset != SIZE_MAX ? candidate.anchor_offset : SIZE_MAX;
    s_jump_page = s_reader_session.position.page;
    if (book_chapter_title(chapter, s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title)) != ESP_OK)
        snprintf(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), ui_tr("第 %u 节"), (unsigned)chapter + 1);
    copy_text(s_font_path, sizeof(s_font_path), ttf_font_path());
    s_font_layout_key = ttf_font_layout_key();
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
    return true;
}
static bool load_chapter_at(app_ctx_t *ctx, size_t chapter, size_t offset,
                            bool last_page, const char *anchor, size_t source_offset) {
    return load_chapter_at_impl(ctx, chapter, offset, last_page, anchor, source_offset, false);
}

static bool load_chapter(app_ctx_t* ctx, size_t chapter, size_t offset, bool last_page) {
    return load_chapter_at(ctx, chapter, offset, last_page, NULL, SIZE_MAX);
}
// 按源字节比例跨章加载并落到对应正文页；保持 load_chapter_at 原契约供现有回归独立复用。
// Cross-chapter load with proportional source-byte targeting, keeping load_chapter_at unchanged for existing tests.
static bool load_chapter_byte_target(app_ctx_t *ctx, size_t chapter,
                                     uint32_t ch_start, uint32_t ch_end,
                                     uint32_t target_byte, bool last_page) {
    dictionary_cancel();
    reader_chapter_t candidate = {0};
    esp_err_t err = reader_chapter_read_styled(&candidate, chapter, NULL, SIZE_MAX,
                                               body_rect().height, READER_HEADING_BAND_HEIGHT,
                                               book_layout_book_styles(), book_layout_images_visible());
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "chapter load failed: %s", esp_err_to_name(err));
        copy_text(s_message, sizeof(s_message), "加载失败，请检查存储卡后重试");
        return false;
    }
    chapter_layout_undo_t undo = {
        .start = s_chapter_lead_start, .skip = s_chapter_lead_skip, .height = s_chapter_lead_height,
        .width = s_chapter_lead_width, .dims = s_reader_dims_ctx,
    };
    reader_chapter_rollback_t rollback = {
        .ctx = &undo, .restore_images = chapter_restore_images,
        .restore_lead = chapter_restore_lead,
    };
    lock_draw();
    invalidate_prep();
    apply_chapter_lead(candidate.heading, candidate.label, candidate.lead_start,
                       candidate.lead_skip, candidate.lead_height);
    s_reader_dims_ctx = (reader_dims_ctx_t){chapter, candidate.content.images, candidate.content.image_count};
    book_layout_set_image_dims(reader_image_dims, &s_reader_dims_ctx);
    reader_chapter_result_t result = reader_chapter_apply_locked(&s_reader_session, &candidate,
                                                                 body_rect(), s_px, &rollback);
    if (result != READER_CHAPTER_APPLIED) {
        unlock_draw();
        if (result == READER_CHAPTER_LOST_LAYOUT) {
            free_book();
            s_view = SHELF;
            ctx->leaf = 0;
        }
        copy_text(s_message, sizeof(s_message), "排版失败：内存不足或章节过长");
        return false;
    }
    reader_bind_chapter();
    release_page_images();
    s_reader_session.position.chapter = chapter;
    s_selected_toc = SIZE_MAX;
    s_chapter_lead_start = candidate.lead_start;
    s_chapter_lead_skip = candidate.lead_skip;
    s_chapter_lead_row_height = candidate.lead_height;
    copy_text(s_chapter_heading_title, sizeof(s_chapter_heading_title), candidate.heading);
    copy_text(s_chapter_heading_label, sizeof(s_chapter_heading_label), candidate.label);
    copy_text(s_chapter_toc_title, sizeof(s_chapter_toc_title), candidate.toc_title);
    size_t text_off = last_page ? s_text_len
        : book_offset_from_bytes(ch_start, ch_end, target_byte, s_text_len);
    while (text_off > 0 && text_off < s_text_len &&
           ((unsigned char)s_text[text_off] & 0xc0) == 0x80) --text_off;
    s_reader_session.position.page = last_page ? book_layout_page_count() - 1
                                               : book_layout_page_for_offset(text_off);
    s_jump_offset = SIZE_MAX;
    s_jump_page = s_reader_session.position.page;
    if (book_chapter_title(chapter, s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title)) != ESP_OK)
        snprintf(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), ui_tr("第 %u 节"), (unsigned)chapter + 1);
    copy_text(s_font_path, sizeof(s_font_path), ttf_font_path());
    s_font_layout_key = ttf_font_layout_key();
    s_message[0] = 0;
    unlock_draw();
    prepare_inline_image();
    return true;
}
static bool reader_turn_load(void *context, size_t chapter, bool last) {
    return load_chapter(context, chapter, 0, last);
}
static reader_hidden_status_t reader_scan_hidden_to(app_ctx_t *ctx, int direction, size_t chapters) {
    const reader_turn_ops_t ops = {.context = ctx, .load = reader_turn_load};
    return reader_turn_skip_hidden(&s_reader_session.position, direction, chapters,
                                   book_layout_page_count, book_layout_page_is_hidden_image, &ops).status;
}
static reader_hidden_status_t skip_hidden_image_pages(app_ctx_t *ctx, int direction) {
    return reader_scan_hidden_to(ctx, direction, book_chapter_count());
}

typedef struct {
    reader_position_t position;
    size_t offset, toc, jump_offset, jump_page;
    char title[sizeof(s_reader_session.book.chapter_title)];
} reader_jump_origin_t;

static reader_jump_origin_t reader_jump_origin(void) {
    reader_jump_origin_t origin = {
        .position = s_reader_session.position, .offset = reader_page_offset(s_reader_session.position.page),
        .toc = s_selected_toc, .jump_offset = s_jump_offset, .jump_page = s_jump_page,
    };
    memcpy(origin.title, s_reader_session.book.chapter_title, sizeof(origin.title));
    return origin;
}

// 只有可见落点能成功；失败时恢复原页，无法恢复时退回书架而不保存临时位置。
// Only visible landings succeed; restore the origin on failure, or close without saving the transient position.
static bool reader_restore_jump_origin(app_ctx_t *ctx, const reader_jump_origin_t *origin) {
    if (s_text && (s_reader_session.position.chapter == origin->position.chapter ||
                   load_chapter(ctx, origin->position.chapter, origin->offset, false)) &&
        origin->position.page < book_layout_page_count() &&
        !book_layout_page_is_hidden_image(origin->position.page)) {
        s_reader_session.position = origin->position;
        s_selected_toc = origin->toc;
        s_jump_offset = origin->jump_offset;
        s_jump_page = origin->jump_page;
        memcpy(s_reader_session.book.chapter_title, origin->title, sizeof(origin->title));
        invalidate_prep();
        prepare_inline_image();
        return true;
    }
    if (s_text) free_book();
    s_view = SHELF;
    ctx->leaf = 0;
    return false;
}
static size_t book_chapter_for_bytes(uint32_t target_byte) {
    const size_t count = book_chapter_count();
    if (!count) return SIZE_MAX;
    size_t lo = 0, hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (book_chapter_byte_offset(mid) <= target_byte) lo = mid + 1;
        else hi = mid;
    }
    return lo ? lo - 1 : 0;
}
static size_t toc_nav_for_target(size_t target_chapter, uint32_t within_bytes) {
    const size_t nav_count = book_navigation_count();
    const size_t ch_count = book_chapter_count();
    if (!nav_count || !ch_count || target_chapter >= ch_count) return SIZE_MAX;
    size_t best = SIZE_MAX, best_ch = 0, best_off = 0;
    for (size_t i = 0; i < nav_count; ++i) {
        size_t ch = book_navigation_chapter(i);
        if (ch >= ch_count || ch > target_chapter) continue;
        size_t src = book_navigation_source_offset(i);
        if (ch == target_chapter && src != SIZE_MAX && src > within_bytes && best != SIZE_MAX)
            continue;
        size_t rank_off = (ch == target_chapter && src != SIZE_MAX) ? src : 0;
        if (best == SIZE_MAX || ch > best_ch || (ch == best_ch && rank_off >= best_off)) {
            best = i; best_ch = ch; best_off = rank_off;
        }
    }
    return best;
}
// 纯内存刷新目标进度预览，拖动滑杆期间绝不读取 TF 卡或解压 EPUB。
// Refresh target-progress preview from RAM only; dragging never performs card I/O or EPUB inflation.
static void toc_jump_update_preview(void) {
    s_toc_jump_label[0] = 0;
    s_toc_jump_title[0] = 0;
    if (s_toc_jump_mode != BOOK_TOC_JUMP_MODE_PROGRESS) return;
    const size_t ch_count = book_chapter_count();
    const uint32_t total = book_total_bytes();
    if (!ch_count || !total) return;
    int pct = s_toc_jump_percent;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    const bool to_end = pct >= 100;
    const uint32_t target_byte = book_percent_to_bytes(total, (unsigned)pct);
    const size_t target_ch = to_end ? ch_count - 1 : pct == 0 ? 0 : book_chapter_for_bytes(target_byte);
    const uint32_t ch_start = book_chapter_byte_offset(target_ch);
    const uint32_t ch_end = target_ch + 1 < ch_count ? book_chapter_byte_offset(target_ch + 1) : total;
    const uint32_t within = target_byte > ch_start ? target_byte - ch_start : 0;
    size_t nav = SIZE_MAX;
    if (book_kind() == BOOK_KIND_TXT && target_ch == s_reader_session.position.chapter && s_text && s_text_len) {
        size_t text_off = to_end ? s_text_len : book_offset_from_bytes(ch_start, ch_end, target_byte, s_text_len);
        (void)book_navigation_txt_position(target_ch, text_off, &nav);
    }
    if (nav == SIZE_MAX) nav = toc_nav_for_target(target_ch, to_end && ch_end > ch_start ? ch_end - ch_start : within);
    const size_t nav_count = book_navigation_count();
    if (pct == 0)
        copy_text(s_toc_jump_label, sizeof(s_toc_jump_label), ui_tr("目标位置 · 全书开头"));
    else if (to_end)
        copy_text(s_toc_jump_label, sizeof(s_toc_jump_label), ui_tr("目标位置 · 全书末尾"));
    else if (nav != SIZE_MAX && nav_count)
        snprintf(s_toc_jump_label, sizeof(s_toc_jump_label), ui_tr("目标位置 · 第 %u / %u 节"),
                 (unsigned)nav + 1, (unsigned)nav_count);
    else
        snprintf(s_toc_jump_label, sizeof(s_toc_jump_label), ui_tr("目标位置 · 第 %u / %u 节"),
                 (unsigned)target_ch + 1, (unsigned)ch_count);
    if (nav == SIZE_MAX || book_navigation_title_cached(nav, s_toc_jump_title, sizeof(s_toc_jump_title)) != ESP_OK ||
        !s_toc_jump_title[0]) {
        if (book_chapter_title_cached(target_ch, s_toc_jump_title, sizeof(s_toc_jump_title)) != ESP_OK ||
            !s_toc_jump_title[0]) {
            size_t shown = nav != SIZE_MAX ? nav + 1 : target_ch + 1;
            snprintf(s_toc_jump_title, sizeof(s_toc_jump_title), ui_tr("第 %u 节"), (unsigned)shown);
        }
    }
}
static bool toc_jump_to_progress(app_ctx_t *ctx, int pct) {
    const size_t ch_count = book_chapter_count();
    const uint32_t total = book_total_bytes();
    if (!ch_count || !total) return false;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    const bool to_end = pct >= 100;
    const uint32_t target_byte = book_percent_to_bytes(total, (unsigned)pct);
    const size_t target_chapter = to_end ? ch_count - 1 : pct == 0 ? 0 : book_chapter_for_bytes(target_byte);
    const uint32_t ch_start = book_chapter_byte_offset(target_chapter);
    const uint32_t ch_end = target_chapter + 1 < ch_count
        ? book_chapter_byte_offset(target_chapter + 1) : total;

    save_progress();
    set_reader_view(READING);
    if (s_view != READING) return false;
    const reader_jump_origin_t origin = reader_jump_origin();

    const bool same_chapter = s_text && target_chapter == s_reader_session.position.chapter &&
                              book_layout_page_count() > 0;
    if (same_chapter) {
        size_t text_off = to_end ? s_text_len
            : book_offset_from_bytes(ch_start, ch_end, target_byte, s_text_len);
        while (text_off > 0 && text_off < s_text_len &&
               ((unsigned char)s_text[text_off] & 0xc0) == 0x80) --text_off;
        size_t page = to_end ? book_layout_page_count() - 1
                             : book_layout_page_for_offset(text_off);
        lock_draw();
        invalidate_prep();
        s_reader_session.position.page = page;
        s_jump_offset = SIZE_MAX;
        s_jump_page = page;
        s_selected_toc = SIZE_MAX;
        s_message[0] = 0;
        unlock_draw();
    } else {
        if (!load_chapter_byte_target(ctx, target_chapter, ch_start, ch_end, target_byte, to_end)) {
            set_reader_view(s_text ? TOC : SHELF);
            s_reader_panel = READER_PANEL_NONE;
            return false;
        }
    }
    const reader_position_t target = s_reader_session.position;
    const size_t target_offset = reader_page_offset(target.page);
    reader_hidden_status_t scan = skip_hidden_image_pages(ctx, to_end ? -1 : 1);
    if (!to_end && scan == READER_HIDDEN_EDGE && s_text && (target.chapter || target.page)) {
        // 从原目标回扫，不再次加载已经确认隐藏的书尾章节。
        // Look back from the target, not from the already verified hidden suffix.
        if (s_reader_session.position.chapter == target.chapter || load_chapter(ctx, target.chapter, target_offset, false)) {
            s_reader_session.position = target;
            scan = skip_hidden_image_pages(ctx, -1);
        } else scan = READER_HIDDEN_FAILED;
    }
    if (scan != READER_HIDDEN_VISIBLE || !s_text) {
        set_reader_view(reader_restore_jump_origin(ctx, &origin) ? TOC : SHELF);
        s_reader_panel = READER_PANEL_NONE;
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
    save_progress();
    invalidate_prep();
    return true;
}
static void reader_open_replace(void) {
    save_progress();
    free_book();
    app_font_activate_reading();
}
static void reader_open_describe(const char *path) {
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
}
static bool reader_open_load(void *ctx, size_t chapter, size_t offset) {
    return load_chapter(ctx, chapter, offset, false);
}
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
    s_reader_return_home = return_home;
    bookmark_snapshot_load();
    highlights_snapshot_load();
    book_excerpt_begin(s_reader_session.book.path);
    s_view = READING;
    s_reader_entry_full = true;
    s_reader_image_refresh_pending = !reader_images_hidden() &&
        reader_image_slots(s_reader_session.position.page) > 0 && s_page_images;
    s_stats_last_ms = s_stats_activity_ms = ctx->now_ms;
    app_reading_journal_record(s_reader_session.book.path,s_reader_session.book.title,
        s_reader_session.book.file_size,(unsigned)s_reader_session.position.chapter,0,0,
        (int)percent(s_reader_session.position.page));
    s_reader_panel = READER_PANEL_NONE;
    s_clear_confirm = s_batch_confirm = false;
    s_session_read_ms = s_session_turns = 0;
    s_reader_notice[0] = 0;
    s_turns = s_unsaved = 0;
    pending_mark_latest(s_reader_session.book.path);
    save_progress();
    // 打开即重新上书架：移出书架只隐藏条目，重新读这本书就是它该在架上的信号。
    // Opening puts the book back on the shelf: removal only hides the entry, and reading it
    // again is the signal that it belongs there.
    if (shelf_hidden_load(s_reader_session.book.path)) (void)shelf_hidden_save(s_reader_session.book.path, false);
    ESP_LOGI(TAG, "opened kind=%d chapters=%u pages=%u px=%d", book_kind(), (unsigned)book_chapter_count(), (unsigned)book_layout_page_count(), s_px);
}
static book_open_status_t open_book_impl(app_ctx_t *ctx, const char *path, uint32_t size, bool return_home) {
#if CONFIG_READER_PERF
    reader_perf_begin("open");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    reader_open_t open = {
        .session = &s_reader_session, .px = &s_px,
        .reserve = pending_reserve, .replace = reader_open_replace,
        .describe = reader_open_describe, .pending_restore = pending_restore,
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
        pending_progress_t* pending = pending_find(path);
        if (pending && !pending->dirty) pending_discard(path);
        copy_text(s_message, sizeof(s_message),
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
        .origin = s_reader_session.position,
        .offset = reader_page_offset(s_reader_session.position.page),
        .leaf = ctx->leaf, .direction = 1, .return_home = return_home,
    };
    s_view = OPENING;
    return BOOK_OPEN_PENDING;
}
static book_open_status_t open_book_attempt(app_ctx_t *ctx, const char *path, bool return_home, bool *retry) {
    *retry = false;
    if (s_open_pending.peak) {
        *retry = true;
        return BOOK_OPEN_FAILED;
    }
    const char *root = app_settings_books_dir();
    size_t root_len = strlen(root);
    if (path && !strncmp(path, root, root_len) && path[root_len] == '/' && book_category_pending(root)) {
        copy_text(s_message,sizeof(s_message),"分类整理未完成，请在管理分类中重试恢复"); return BOOK_OPEN_FAILED;
    }
    uint32_t size;
    if (!open_book_preflight(path, &size)) return BOOK_OPEN_FAILED;
    memory_peak_token_t peak;
    const esp_err_t admitted = memory_peak_try_begin(MEMORY_PEAK_READER, &peak);
    if (admitted != ESP_OK) {
        *retry = memory_peak_is_busy(admitted);
        copy_text(s_message, sizeof(s_message), memory_peak_hint(admitted));
        return BOOK_OPEN_FAILED;
    }
    if (!book_cover_jobs_quiesce(2000)) {
        copy_text(s_message,sizeof(s_message),"封面任务正在收尾，请稍后再试");
        memory_peak_finish(peak);
        return BOOK_OPEN_FAILED;
    }
    // 旧书关闭后才归还布局和字体，不因旧书仍占内存而提前拒绝替换。
    // Closing the old book returns layout and faces; do not reject a replacement based on that live usage.
    const size_t block = s_reader_session.book.path[0] ? 0 : book_open_min_psram_block(path);
    const memory_peak_heap_t need = {.psram_free = block, .psram_block = block};
    // 软线只触发一轮按序回收；足够就停，最终只用确定需求作硬准入。
    // Soft targets trigger one ordered reclaim pass; stop when met and gate only on known needs.
    const memory_peak_heap_t target = {
        .psram_free = block > 768u * 1024u ? block : 768u * 1024u,
        .psram_block = block > 256u * 1024u ? block : 256u * 1024u,
    };
    memory_peak_heap_t heap = memory_peak_snapshot();
    if (memory_peak_check_at(heap, target) != ESP_OK) {
        invalidate_covers();
        heap = memory_peak_snapshot();
        if (memory_peak_check_at(heap, target) != ESP_OK && reader_prefetch_trim())
            heap = memory_peak_snapshot();
        if (memory_peak_check_at(heap, target) != ESP_OK && reader_prefetch_try_lock()) {
            (void)ttf_font_cache_clear_all();
            (void)ttf_font_preview_cache_clear();
            reader_prefetch_unlock();
            heap = memory_peak_snapshot();
        }
    } else {
        // 队列已交还；保留已取走的封面和未完成槽位，回书架时用新代次补齐。
        // Jobs have handed back; retain collected covers and resume pending slots in a new generation.
        book_shelf_covers_cancel(&s_shelf_covers);
    }
    const esp_err_t capacity = memory_peak_check_at(heap, need);
    if (capacity != ESP_OK) {
        copy_text(s_message, sizeof(s_message), memory_peak_hint(capacity));
        memory_peak_finish(peak);
        return BOOK_OPEN_FAILED;
    }
    esp_err_t checkpoint_error=pico_boot_book_begin(path);
    if (checkpoint_error == ESP_ERR_NVS_NOT_ENOUGH_SPACE) {
        // NVS 空间不足时先迁移当前 TF 卡的旧书签，仍不足再清可重建的天气预报缓存。
        // Under NVS pressure, migrate legacy TF-card bookmarks first, then evict rebuildable weather cache.
        board_sd_info_t sd = {0};
        board_sd_get_info(&sd);
        if (sd.present && sd.mounted && !usb_storage_active() && bookmark_migrate_card_nvs() > 0)
            checkpoint_error = pico_boot_book_begin(path);
        if (checkpoint_error == ESP_ERR_NVS_NOT_ENOUGH_SPACE && app_weather_evict_cache())
            checkpoint_error = pico_boot_book_begin(path);
    }
    if (checkpoint_error != ESP_OK) {
        ESP_LOGW("book", "open checkpoint failed: %s", esp_err_to_name(checkpoint_error));
        copy_text(s_message, sizeof(s_message), "启动记录保存失败，请重试");
        memory_peak_finish(peak);
        return BOOK_OPEN_FAILED;
    }
    book_open_status_t result = open_book_impl(ctx, path, size, return_home);
    if (result == BOOK_OPEN_PENDING) s_open_pending.peak = peak;
    else {
        pico_boot_book_end(result == BOOK_OPEN_READY);
        memory_peak_finish(peak);
    }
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
    pico_boot_book_end(ready);
    memory_peak_finish(open.peak);
}

static app_redraw_t reader_open_cancel(app_ctx_t *ctx) {
    reader_open_finish_pending(ctx, false);
    s_message[0] = 0;
    return APP_REDRAW_PAGE;
}

static bool reader_open_slice_expired(void *context) {
    return esp_timer_get_time() >= *(const int64_t *)context;
}

static app_redraw_t reader_open_tick(app_ctx_t *ctx) {
    if (s_open_pending.rewind) {
        const reader_position_t origin = s_open_pending.origin;
        if (s_reader_session.position.chapter != origin.chapter &&
            !load_chapter(ctx, origin.chapter, s_open_pending.offset, false)) {
            reader_open_finish_pending(ctx, false);
            show_open_error();
            return APP_REDRAW_PAGE;
        }
        s_reader_session.position = origin;
        s_open_pending.rewind = false;
        return APP_REDRAW_NONE;
    }
    // 每轮至多载四章，单次载章开始前检查时间；不在一章的解压或排版中间打断。
    // Load at most four chapters per tick and check time before starting each; never interrupt a load or layout.
    int64_t deadline = esp_timer_get_time() + 25000;
    const reader_turn_ops_t ops = {.context = ctx, .load = reader_turn_load};
    reader_hidden_status_t status = reader_turn_scan_hidden(&s_reader_session.position, s_open_pending.direction,
        book_chapter_count(), book_layout_page_count, book_layout_page_is_hidden_image,
        &ops, 4, reader_open_slice_expired, &deadline).status;
    if (status == READER_HIDDEN_MORE) return APP_REDRAW_NONE;
    const reader_position_t origin = s_open_pending.origin;
    if (status == READER_HIDDEN_EDGE && s_open_pending.direction > 0 && (origin.chapter || origin.page)) {
        s_open_pending.direction = -1;
        s_open_pending.rewind = true;
        return APP_REDRAW_NONE;
    }
    const bool ready = status == READER_HIDDEN_VISIBLE && s_text;
    reader_open_finish_pending(ctx, ready);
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
static book_shelf_query_t shelf_query(void) {
    return book_shelf_categories_query(&s_shelf_categories, s_filter, s_recent_sort);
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
    return (EpdRect){36,s_shelf_selecting?272:158,400,16+count*83+128+(shelf_category_available()>SHELF_CATEGORY_ROWS ? 56 : 0)};
}
static void draw_category_menu(uint8_t *fb) {
    const int menu_page=book_shelf_categories_menu_page(&s_shelf_categories);
    EpdRect box=shelf_category_box();
    ui_fill_round_rect(fb,box,23,UI_GRAY_WHITE);
    ui_draw_control_frame(fb,box,23,0x50);
    for (int row=0;row<SHELF_CATEGORY_ROWS;++row) {
        int index=shelf_category_at(menu_page*SHELF_CATEGORY_ROWS+row);
        if (index<0) break;
        int y=box.y+8+row*83;
        bool selected=index==book_shelf_categories_selected(&s_shelf_categories);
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
    book_shelf_categories_set_sort(&s_shelf_categories,query.recent_sort);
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
            else {
                int index=ev->y0>=previous.y+8 && row<SHELF_CATEGORY_ROWS
                    ? shelf_category_at(menu_page*SHELF_CATEGORY_ROWS+row) : -1;
                if (index>=0) {
                    shelf_category_remember(ctx); (void)book_shelf_categories_select(&s_shelf_categories,index);
                    shelf_category_selection_save();
                    if(!s_shelf_selecting)clear_selection();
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
    sort_shelf(ctx);
    if (s_view==SHELF) shelf_category_restore(ctx);
    s_latest_path[0] = 0;
    char last_path[BOOK_STORE_PATH_MAX];
    if (book_progress_last_path(last_path, sizeof(last_path))) {
        for (int i = 0; i < s_count; ++i) {
            if (!strcmp(s_shelf[i].path, last_path) && !s_shelf[i].removed) {
                copy_text(s_latest_path, sizeof(s_latest_path), last_path);
                break;
            }
        }
    }
    if (!n) copy_text(s_storage, sizeof(s_storage), "存储不可用，请检查 TF 卡");
    if (truncated) snprintf(s_shelf_warning, sizeof(s_shelf_warning), ui_tr("内存不足，仅列 %d 本；释放后重扫"), s_count);
    else if (unreadable) copy_text(s_shelf_warning, sizeof(s_shelf_warning), "部分目录或文件不可读，请检查后重扫");
    else if (skipped) copy_text(s_shelf_warning, sizeof(s_shelf_warning), "部分文件过大或名称过长，未列入");
    else if (s_pending_invalidated) copy_text(s_shelf_warning, sizeof(s_shelf_warning), "图书已更新，旧待保存进度已作废");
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
        int index=book_shelf_categories_index(&s_shelf_categories,app_settings_shelf_category(s_collection_library));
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
            if(s_save_failed || !app_reading_journal_flush()){copy_text(s_category_ui.notice,sizeof(s_category_ui.notice),"阅读记录尚未保存，未开始整理");return APP_REDRAW_PAGE;}}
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
            copy_text(s_latest_path, sizeof(s_latest_path), latest);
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
static app_redraw_t turn_page(app_ctx_t* ctx, int dir) {
    s_excerpt_forward = false;
    if (s_dictionary_selection.active) return dictionary_dismiss();
#if CONFIG_READER_PERF
    reader_perf_begin("turn");
    READER_PERF_SCOPE(READER_PERF_ACTION);
#endif
    // 翻页就是用户操作：音量键、上键和蓝牙翻页器都不经过触摸帧，只有在这里登记才能重置自动休眠计时。
    // A turn is user activity: the side keys, the up key and the page turner never pass a touch frame,
    // so only noting it here restarts the idle-lock clock.
    ctx->user_activity = true;
    TD_LOGI("TURN dir=%d ch=%u pg=%u", dir, (unsigned)s_reader_session.position.chapter, (unsigned)s_reader_session.position.page);
    s_reader_footer_strong = false;
    if (!s_text || s_clear_confirm || s_landscape_notice_open) return APP_REDRAW_NONE;
    const reader_position_t prior = s_reader_session.position;
    const size_t prior_chapter = prior.chapter, prior_anchor = reader_page_offset(prior.page);
    const size_t prior_toc = s_selected_toc, prior_jump = s_jump_offset, prior_jump_page = s_jump_page;
    char prior_title[sizeof(s_reader_session.book.chapter_title)];
    memcpy(prior_title, s_reader_session.book.chapter_title, sizeof(prior_title));
    const int prior_pct = (int)percent(s_reader_session.position.page);
    // 页面图片表可能随跨章加载替换，旧页资格以实际成功显示的画面为准。
    // Chapter loads may replace the image table; the old-page eligibility comes from the displayed frame.
    bool from_text_frame = s_reader_text_frame;
    bool from_stable_frame = s_reader_stable_frame;
    // 跨章翻页不再在加载前阻塞写盘；成功换章后直接标满待保存并交由空闲窗口落盘。
    // Cross-chapter turns no longer block on flash saves before loading; successful crossings arm the idle checkpoint instead.
    const reader_turn_ops_t turn_ops = {
        .context = ctx, .save = NULL, .load = reader_turn_load,
    };
    const bool resume = dir && s_hidden_turn.direction == dir && s_hidden_turn.origin.chapter == prior.chapter &&
                        s_hidden_turn.origin.page == prior.page && s_hidden_turn.generation == book_layout_generation();
    const size_t resume_chapter = s_hidden_turn.next_chapter;
    s_hidden_turn.direction = 0;
    reader_turn_result_t moved = resume
        ? (reader_turn_load(ctx, resume_chapter, dir < 0) ? READER_TURN_MOVED : READER_TURN_LOAD_FAILED)
        : reader_turn_move(&s_reader_session.position, dir, book_layout_page_count(), book_chapter_count(), &turn_ops);
    if (moved == READER_TURN_EDGE) return reader_turn_chrome(ctx) ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
    if (moved == READER_TURN_LOAD_FAILED) {
        if (s_text) save_progress();
        set_reader_view(s_text ? TOC : SHELF);
        ctx->leaf = s_text ? s_reader_session.position.chapter / BOOK_TOC_ROWS : 0;
        return APP_REDRAW_PAGE;
    }
    const reader_hidden_result_t scan = reader_turn_skip_hidden(&s_reader_session.position, dir, book_chapter_count(),
            book_layout_page_count, book_layout_page_is_hidden_image, &turn_ops);
    if (!s_text) { s_view = SHELF; return APP_REDRAW_PAGE; }
    // 隐藏落点不提交。耗尽预算时只记未扫描的章，下一次同向翻页继续。
    // Never commit a hidden landing. At the budget limit remember the next chapter for a same-direction turn.
    if (scan.status != READER_HIDDEN_VISIBLE) {
        if (s_reader_session.position.chapter != prior_chapter &&
            !load_chapter(ctx, prior_chapter, prior_anchor, false)) {
            set_reader_view(s_text ? TOC : SHELF);
            ctx->leaf = s_text ? prior_chapter / BOOK_TOC_ROWS : 0;
            return APP_REDRAW_PAGE;
        }
        s_reader_session.position = prior;
        s_jump_offset = prior_jump;
        s_jump_page = prior_jump_page;
        s_selected_toc = prior_toc;
        memcpy(s_reader_session.book.chapter_title, prior_title, sizeof(prior_title));
        const bool changed = reader_turn_chrome(ctx);
        if (scan.status == READER_HIDDEN_MORE)
            s_hidden_turn = (reader_hidden_cursor_t){.origin = prior, .next_chapter = scan.next_chapter,
                .direction = dir, .generation = book_layout_generation()};
        return changed ? APP_REDRAW_PAGE : APP_REDRAW_NONE;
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
    reader_progress_note_turn(chapter_changed);
    ESP_LOGI(TAG, "turn chapter=%u page=%u/%u pct=%u", (unsigned)s_reader_session.position.chapter, (unsigned)s_reader_session.position.page + 1, (unsigned)book_layout_page_count(), percent(s_reader_session.position.page));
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
        s_page_images && s_page_images[0].comic;
    s_reader_turn_pending = effects.text || comic_turn;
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
    lock_draw();
    invalidate_prep();
}

static bool reader_reflow_build(void) {
    return reader_session_build_layout(&s_reader_session, reader_session_content(&s_reader_session), body_rect(), s_px);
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
        .refresh_lead = refresh_chapter_lead, .build = reader_reflow_build, .save = save_progress,
    };
    return &reflow;
}

// 方向与布局一起提交：先交还预绘，按同一文字偏移重建；失败回滚，双失败沿用关书回退。
// Commit orientation with layout: join prefetch, rebuild around the same text offset, roll back failures and close on a double failure.
static bool reader_orientation_apply_opts(display_orientation_t next, bool save_after) {
    const display_orientation_t previous = display_orientation_get();
    if (previous == next) return false;
    size_t offset = s_text ? reader_page_offset(s_reader_session.position.page) : 0;
    dictionary_cancel();
    lock_draw();
    invalidate_prep();
    display_orientation_set(next);
    book_layout_set_image_bleed_width(app_settings_book_background_path()[0] ? 0 : READER_WIDTH);
    bool ok = true, restored = true;
    if (s_text) {
        refresh_chapter_lead();
        ok = reader_reflow_build();
        if (!ok) {
            display_orientation_set(previous);
            book_layout_set_image_bleed_width(app_settings_book_background_path()[0] ? 0 : READER_WIDTH);
            refresh_chapter_lead();
            restored = reader_reflow_build();
        }
        if (ok || restored) {
            s_reader_session.position.page = book_layout_page_for_offset(offset);
            s_jump_offset = offset;
            s_jump_page = s_reader_session.position.page;
        }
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
    s_shake_gate = (book_shake_gate_t){0};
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
    if (out_nav) *out_nav = SIZE_MAX;
    if (out_chapter) *out_chapter = SIZE_MAX;
    if (!dir) return false;
    const size_t ch_count = book_chapter_count();
    if (!ch_count) return false;
    const size_t nav_count = book_navigation_count();
    if (nav_count) {
        const size_t current = current_toc_position();
        if (current == SIZE_MAX) {
            if (dir < 0) return false;
            for (size_t i = 0; i < nav_count; ++i) {
                size_t ch = book_navigation_chapter(i);
                if (ch < ch_count) {
                    if (out_nav) *out_nav = i;
                    if (out_chapter) *out_chapter = ch;
                    return true;
                }
            }
            return false;
        }
        if (dir < 0) {
            for (size_t i = current; i > 0; --i) {
                size_t ch = book_navigation_chapter(i - 1);
                if (ch < ch_count) {
                    if (out_nav) *out_nav = i - 1;
                    if (out_chapter) *out_chapter = ch;
                    return true;
                }
            }
            return false;
        }
        for (size_t i = current + 1; i < nav_count; ++i) {
            size_t ch = book_navigation_chapter(i);
            if (ch < ch_count) {
                if (out_nav) *out_nav = i;
                if (out_chapter) *out_chapter = ch;
                return true;
            }
        }
        return false;
    }
    if (dir < 0) {
        if (!s_reader_session.position.chapter) return false;
        if (out_chapter) *out_chapter = s_reader_session.position.chapter - 1;
        return true;
    }
    if (s_reader_session.position.chapter + 1 >= ch_count) return false;
    if (out_chapter) *out_chapter = s_reader_session.position.chapter + 1;
    return true;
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
    ctx->user_activity = true;
    s_stats_activity_ms = ctx->now_ms;
    save_progress();
    const reader_jump_origin_t origin = reader_jump_origin();
    const char *anchor = target_nav != SIZE_MAX ? book_navigation_anchor(target_nav) : NULL;
    size_t source_offset = target_nav != SIZE_MAX ? book_navigation_source_offset(target_nav) : SIZE_MAX;
    if (!load_chapter_at(ctx, target_chapter, 0, false, anchor, source_offset)) {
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
    // 上一章先找目标章内最早的可见落点；无可见页才向更早的章节回找。
    // Previous first scans forward within its target only; cross to earlier chapters if that suffix is hidden.
    reader_hidden_status_t scan = dir > 0 ? skip_hidden_image_pages(ctx, 1) :
        reader_scan_hidden_to(ctx, 1, target_chapter + 1);
    if (dir < 0 && scan == READER_HIDDEN_EDGE && s_text) {
        scan = skip_hidden_image_pages(ctx, -1);
        if (scan == READER_HIDDEN_VISIBLE && s_text && s_reader_session.position.chapter < target_chapter) {
            // 章节快捷键落在替代章的开头，而不是上一页的章末。
            // A chapter shortcut lands at the replacement chapter's start, not the previous page's tail.
            const size_t visible_chapter = s_reader_session.position.chapter;
            scan = load_chapter(ctx, visible_chapter, 0, false)
                ? reader_scan_hidden_to(ctx, 1, visible_chapter + 1) : READER_HIDDEN_FAILED;
        }
    }
    if (scan != READER_HIDDEN_VISIBLE || !s_text) {
        if (!reader_restore_jump_origin(ctx, &origin)) s_reader_panel = READER_PANEL_NONE;
        return APP_REDRAW_PAGE;
    }
    prepare_inline_image();
    reader_excerpt_reposition();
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
    save_progress();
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
    s_shake_gate = (book_shake_gate_t){0};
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

static void reader_probe_inline_dimensions(void) {
    // 恢复插图前补齐尺寸；文件读取必须在绘制锁外。/ Probe missing dimensions before restoring illustrations, outside the drawing lock.
    for (size_t i = 0; i < s_block_count; ++i) {
        blk_t *block = &s_blocks[i];
        if (block->image < 0 || (size_t)block->image >= s_image_count ||
            (block->image_width && block->image_height)) continue;
        unsigned width = 0, height = 0;
        if (book_chapter_image_dimensions(s_reader_session.position.chapter, s_images[block->image], &width, &height) == ESP_OK) {
            block->image_width = width; block->image_height = height;
        }
        vTaskDelay(1);
    }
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
    if (reflow && !hidden) reader_probe_inline_dimensions();

    lock_draw();
    invalidate_prep();
    book_layout_set_images_visible(!hidden);
    if (reflow) refresh_chapter_lead();
    bool ok = !reflow || reader_reflow_build();
    bool restored = true;
    if (!ok) {
        s_night_enabled = previous;
        book_layout_set_images_visible(!was_hidden);
        if (reflow) refresh_chapter_lead();
        restored = reader_reflow_build();
    }
    if (reflow && restored) {
        s_reader_session.position.page = book_layout_page_for_offset(offset);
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
    if (kind == 1 && previous) reader_probe_inline_dimensions();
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
    save_progress();
    free_book();
    s_view = SHELF;
    s_reader_panel = READER_PANEL_NONE;
    return_to_cached_shelf(ctx);
    return APP_REDRAW_PAGE;
}


static app_redraw_t select_reading_font_item(app_ctx_t* ctx, const ttf_font_item_t* item) {
    if (!item || !strcmp(ttf_font_path(), item->path)) return APP_REDRAW_NONE;
    unsigned embedded_slots = 0;
    for (int slot = TTF_FONT_SLOT_SYSTEM + 1; slot < TTF_FONT_SLOTS; ++slot) {
        if (ttf_font_slot_ready(slot)) ++embedded_slots;
    }
    char previous[TTF_FONT_PATH_MAX];
    copy_text(previous, sizeof(previous), ttf_font_path());
    esp_err_t open_err = ttf_font_open(item->path);
    if (open_err != ESP_OK) {
        const ttf_font_open_diag_t *d = ttf_font_last_open_diag();
        ESP_LOGW(TAG, "[DIAG/FONT_SWITCH] result=open_fail err=%d stage=%s errno=%d tables=%u magic=%08lx "
                 "tag=%s need=%lu psram_max=%lu book_fonts=%d embedded=%u target=%.96s",
                 (int)open_err, d ? ttf_font_open_stage_name(d->stage) : "?",
                 d ? d->err_no : 0, d ? (unsigned)d->num_tables : 0u,
                 d ? (unsigned long)d->magic : 0ul,
                 (d && d->missing_tag[0]) ? d->missing_tag : "none",
                 d ? (unsigned long)d->need_bytes : 0ul,
                 d ? (unsigned long)d->largest_psram : 0ul,
                 (int)app_settings_book_fonts(), embedded_slots, item->path);
        return APP_REDRAW_NONE;
    }
    size_t off = book_layout_page_start_offset(s_reader_session.position.page);
    lock_draw();
    invalidate_prep();
    bool ok = reader_session_build_layout(&s_reader_session, reader_session_content(&s_reader_session), body_rect(), s_px);
    if (ok) s_reader_session.position.page = book_layout_page_for_offset(off);
    else if (previous[0]) {
        (void)ttf_font_open(previous);
        (void)reader_session_build_layout(&s_reader_session, reader_session_content(&s_reader_session), body_rect(), s_px);
    }
    unlock_draw();
    if (!ok) {
        ESP_LOGW(TAG, "[DIAG/FONT_SWITCH] result=reflow_fail px=%d psram=%u/%u book_fonts=%d embedded=%u target=%.96s",
                 s_px,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (int)app_settings_book_fonts(), embedded_slots, item->path);
        return APP_REDRAW_NONE;
    }
    app_settings_set_font_path(item->path);
    const bool nvs_matched = !strcmp(app_settings_font_path(), item->path);
    if (!nvs_matched) {
        ESP_LOGW(TAG, "[DIAG/FONT_SWITCH] result=nvs_mismatch saved=%.64s target=%.64s",
                 app_settings_font_path(), item->path);
    } else {
        ESP_LOGI(TAG, "[DIAG/FONT_SWITCH] result=ok px=%d book_fonts=%d embedded=%u target=%.96s",
                 s_px, (int)app_settings_book_fonts(), embedded_slots, item->path);
    }
    copy_text(s_font_path, sizeof(s_font_path), item->path);
    s_font_layout_key = ttf_font_layout_key();
    save_progress();
    return APP_REDRAW_PAGE;
}

// 高度与显隐先在阅读状态试排，保存成功后才接受；失败恢复旧几何。
// Trial height/visibility in reader state before persistence and restore the old geometry on failure.
static app_redraw_t apply_reader_chrome_layout(int header, int footer, bool progress, bool reset) {
    const int previous[2] = {s_chrome_height[0], s_chrome_height[1]};
    const bool previous_visible[2] = {s_chrome_visible[0], s_chrome_visible[1]};
    const bool previous_progress = s_reader_progress_bar;
    const bool reflow = progress != previous_progress ||
        (previous_visible[0] && header != previous[0]) ||
        (previous_visible[1] && footer != previous[1]) ||
        (reset && (!previous_visible[0] || !previous_visible[1]));
    size_t offset = book_layout_page_start_offset(s_reader_session.position.page);
    lock_draw();
    invalidate_prep();
    s_chrome_height[0] = header;
    s_chrome_height[1] = footer;
    s_reader_progress_bar = progress;
    if (reset) s_chrome_visible[0] = s_chrome_visible[1] = true;
    bool ok = true, restored = true;
    if (reflow) {
        refresh_chapter_lead();
        ok = reader_reflow_build();
    }
    if (ok) ok = reset ? app_settings_set_reader_chrome_default()
        : progress != previous_progress ? app_settings_set_reader_progress_bar(progress)
        : app_settings_set_reader_chrome_heights((uint8_t)header, (uint8_t)footer);
    if (ok && reflow) s_reader_session.position.page = book_layout_page_for_offset(offset);
    if (!ok) {
        s_chrome_height[0] = previous[0];
        s_chrome_height[1] = previous[1];
        s_reader_progress_bar = previous_progress;
        s_chrome_visible[0] = previous_visible[0];
        s_chrome_visible[1] = previous_visible[1];
        if (reflow) {
            refresh_chapter_lead();
            restored = reader_reflow_build();
        }
    }
    unlock_draw();
    if (!restored) {
        free_book();
        s_view = SHELF;
        copy_text(s_message, sizeof(s_message), "排版失败，请重新扫描并打开图书");
    } else if (!ok) copy_text(s_chrome_error, sizeof(s_chrome_error), "调整失败，请重试");
    else {
        s_chrome_error[0] = 0;
        if (reflow) {
            release_page_images();
            prepare_inline_image();
            s_jump_offset = SIZE_MAX;
            save_progress();
        }
    }
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = false;
    return APP_REDRAW_PAGE;
}

static app_redraw_t apply_reader_chrome_visibility(bool header_visible, bool footer_visible) {
    const bool previous[2] = {s_chrome_visible[0], s_chrome_visible[1]};
    const bool reflow = header_visible != previous[0] || footer_visible != previous[1];
    size_t offset = book_layout_page_start_offset(s_reader_session.position.page);
    lock_draw();
    invalidate_prep();
    s_chrome_visible[0] = header_visible;
    s_chrome_visible[1] = footer_visible;
    bool ok = true, restored = true;
    if (reflow) {
        refresh_chapter_lead();
        ok = reader_reflow_build();
    }
    if (ok) ok = app_settings_set_reader_chrome_visibility(header_visible, footer_visible);
    if (ok && reflow) s_reader_session.position.page = book_layout_page_for_offset(offset);
    if (!ok) {
        s_chrome_visible[0] = previous[0];
        s_chrome_visible[1] = previous[1];
        if (reflow) {
            refresh_chapter_lead();
            restored = reader_reflow_build();
        }
    }
    unlock_draw();
    if (!restored) {
        free_book();
        s_view = SHELF;
        copy_text(s_message, sizeof(s_message), "排版失败，请重新扫描并打开图书");
    } else if (!ok) copy_text(s_chrome_error, sizeof(s_chrome_error), "调整失败，请重试");
    else {
        s_chrome_error[0] = 0;
        if (reflow) {
            release_page_images();
            prepare_inline_image();
            s_jump_offset = SIZE_MAX;
            save_progress();
        }
    }
    s_reader_footer_pending = s_reader_image_refresh_pending = false;
    s_reader_footer_strong = s_water_turn_pending = false;
    return APP_REDRAW_PAGE;
}

static app_redraw_t apply_reader_chrome_heights(int header, int footer, bool reset) {
    return apply_reader_chrome_layout(header, footer, reset || s_reader_progress_bar, reset);
}

static int slider_index(EpdRect rect, int x, int count) {
    int span = rect.width - 128;
    int pos = x - rect.x - 64;
    int index = span > 0 && count > 1 ? (pos * (count - 1) + span / 2) / span : 0;
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    return index;
}
static int reader_margin_input_for(int side, EpdRect rect, int x, int current) {
    int level = reader_margin_level_for(side, current);
    if (x < rect.x + 64) --level;
    else if (x >= rect.x + rect.width - 64) ++level;
    else level = slider_index(rect, x, reader_margin_choices(side));
    if (level == reader_margin_level_for(side, current)) return current;
    return reader_margin_value_for(side, level);
}

static EpdRect reader_slider_rect(int slider) {
    // 字号滑杆位于排版整行列表上方，绘制与拖动共用位置。/ The size rail sits above the typography list; paint and drag share its position.
    // 1..4 是四向边距的 2×2 块，5/6 是行距与段距，7 是字间距。
    // Rails 1..4 form the 2x2 margin block, 5/6 are line and paragraph spacing, 7 is tracking.
    if (slider == 0) return (EpdRect){36,508-reader_ui_extra(182),612,76};
    if (slider == 1) return (EpdRect){36, 540, 294, 76};
    if (slider == 2) return (EpdRect){354, 540, 294, 76};
    if (slider == 3) return (EpdRect){36, 636, 294, 76};
    if (slider == 4) return (EpdRect){354, 636, 294, 76};
    if (slider == 5) return (EpdRect){36, 732, 294, 76};
    if (slider == 6) return (EpdRect){354, 732, 294, 76};
    return (EpdRect){36, 828, 612, 76};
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

static bool book_gesture_capture_drag(const app_ctx_t *ctx, int x, int y) {
    if (s_view == READING && s_dictionary_selection.active && s_highlight_rehighlight_mode &&
        !s_dictionary_selection.dragging) {
        size_t gcount = 0;
        const book_layout_glyph_t *g = book_layout_glyphs(s_reader_session.position.page, &gcount);
        bool first = false;
        if (dictionary_handle(g, gcount, x, y, &first)) return true;
    }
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
    else if (slider == 5) s_reader_preview_line = 110 + slider_index(reader_slider_rect(5), x, 41);
    else if (slider == 6) s_reader_preview_para = app_settings_book_paragraph_value((uint8_t)slider_index(reader_slider_rect(6), x, APP_BOOK_PARAGRAPH_COUNT));
    else if (slider == 7) s_reader_preview_tracking = slider_index(reader_slider_rect(7), x, APP_BOOK_TRACK_COUNT);
}

static void reader_slider_begin(int slider, int x) {
    s_reader_slider = slider;
    s_reader_preview_px = s_px;
    memcpy(s_reader_preview_margin, s_margin, sizeof(s_reader_preview_margin));
    s_reader_preview_line = app_settings_book_line_spacing();
    s_reader_preview_para = app_settings_book_paragraph_spacing();
    s_reader_preview_tracking = app_settings_book_tracking();
    EpdRect rect = reader_slider_rect(slider);
    if (slider >= 1 && slider <= 4) {
        int *value = &s_reader_preview_margin[slider - 1];
        *value = reader_margin_input_for(slider - 1, rect, x, *value);
        return;
    }
    if (slider == 6) {
        int level = app_settings_book_paragraph_level((uint8_t)s_reader_preview_para);
        if (x < rect.x + 64) --level;
        else if (x >= rect.x + rect.width - 64) ++level;
        else level = slider_index(rect, x, APP_BOOK_PARAGRAPH_COUNT);
        if (level < 0) level = 0;
        if (level >= APP_BOOK_PARAGRAPH_COUNT) level = APP_BOOK_PARAGRAPH_COUNT - 1;
        s_reader_preview_para = app_settings_book_paragraph_value((uint8_t)level);
        return;
    }
    int *value = slider == 0 ? &s_reader_preview_px : slider == 5 ? &s_reader_preview_line :
                 &s_reader_preview_tracking;
    int min = slider == 0 ? BOOK_PX_MIN : slider == 5 ? 110 : 0;
    int max = slider == 0 ? BOOK_PX_MAX : slider == 5 ? 150 : APP_BOOK_TRACK_COUNT - 1;
    if (x < rect.x + 64) --*value;
    else if (x >= rect.x + rect.width - 64) ++*value;
    else reader_slider_map(slider, x);
    if (*value < min) *value = min;
    if (*value > max) *value = max;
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
    ui_text_set_system_scale(true);
    ui_fill_rect_fast(area, UI_GRAY_WHITE, ctx->fb);
    draw_reader_slider(ctx->fb, slider, preview);
    ui_text_set_system_scale(false);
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
        reader_slider_begin(slider, ev->x0);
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
        s_key_tab = 0;
    } else if (ui_rect_hit(reading_setting_rect(7), x, y)) {
        s_reader_panel = READER_PANEL_CHROME_SETTINGS;
        s_chrome_scroll = 0;
        s_chrome_drag = false;
        s_chrome_error[0] = 0;
    } else if (ui_rect_hit(reading_setting_rect(8), x, y)) {
        return apply_reader_option(ctx, 3);
    } else if (ui_rect_hit(reading_setting_rect(9), x, y)) {
        return reader_toggle_touch(ctx);
    } else {
        for (int i = 0; i < 3; ++i) {
            if (!ui_rect_hit(reading_setting_rect(4 + i), x, y)) continue;
            if (i == 1 && reader_night_active()) return APP_REDRAW_NONE;
            return apply_reader_option(ctx, i);
        }
        return APP_REDRAW_NONE;
    }
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_tap_grid_action(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    (void)ctx;
    if (ui_rect_hit(ui_reader_tap_cancel_rect(), x, y)) {
        s_tap_picker = false;
        s_reader_panel = READER_PANEL_TURN_SETTINGS;
    } else if (ui_rect_hit(ui_reader_tap_save_rect(), x, y)) {
        s_tap_picker = false;
        if (app_settings_set_reader_tap_config(APP_READER_TAP_GRID, s_tap_draft)) s_reader_panel = READER_PANEL_TURN_SETTINGS;
        else copy_text(s_tap_error, sizeof(s_tap_error), "保存失败，请重试");
    } else if (s_tap_picker) {
        if (y < 494 || ui_rect_hit(ui_reader_tap_picker_back_rect(), x, y)) s_tap_picker = false;
        else for (unsigned i = 0; i < UI_READER_TAP_ACTION_COUNT; ++i) {
            if (!ui_rect_hit(ui_reader_tap_option_rect(i), x, y)) continue;
            s_tap_draft[s_tap_selected] = (uint8_t)s_tap_order[i];
            s_tap_picker = false;
            s_tap_error[0] = 0;
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        if (s_tap_picker) return APP_REDRAW_NONE;
    } else if (y >= 106) {
        EpdRect body = body_rect();
        int tap_y = book_reader_grid_tap_y_in_area(body, reader_area(), y);
        int tap_x = book_reader_tap_x(body, READER_WIDTH, x, tap_y);
        if (tap_x < 0 || tap_y < 0) return APP_REDRAW_NONE;
        int cell = book_reader_grid_hit(body, tap_x, tap_y);
        if (cell < 0) return APP_REDRAW_NONE;
        s_tap_selected = cell;
        s_tap_picker = true;
    } else return APP_REDRAW_NONE;
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_turn_settings_action(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    if (y < 270) s_reader_panel = READER_PANEL_NONE;
    else if (ui_rect_hit(reader_sheet_back_rect(270), x, y)) s_reader_panel = READER_PANEL_REFRESH_SETTINGS;
    else if (ui_rect_hit(ui_reader_turn_shake_rect(), x, y)) {
        app_settings_set_reader_shake_turn(!app_settings_reader_shake_turn());
    } else {
        unsigned mode;
        for (mode = 0; mode < 3; ++mode) if (ui_rect_hit(ui_reader_turn_mode_rect(mode), x, y)) break;
        if (mode == 3) return APP_REDRAW_NONE;
        if (mode == APP_READER_TAP_GRID) {
            for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) s_tap_draft[i] = (uint8_t)app_settings_reader_tap_action(i);
            s_tap_selected = -1;
            s_tap_picker = false;
            s_tap_error[0] = 0;
            s_reader_panel = READER_PANEL_TAP_GRID;
        } else {
            uint8_t actions[APP_READER_TAP_CELLS];
            for (unsigned i = 0; i < APP_READER_TAP_CELLS; ++i) actions[i] = (uint8_t)app_settings_reader_tap_action(i);
            if (!app_settings_set_reader_tap_config((app_reader_tap_mode_t)mode, actions)) {
                copy_text(s_reader_notice, sizeof(s_reader_notice), "设置未保存，请重试");
                s_reader_notice_until = ctx->now_ms + 2000;
            }
        }
    }
    invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_open_toc(app_ctx_t *ctx) {
    save_progress();
    set_reader_view(TOC);
    s_message[0] = 0;
    s_toc_jump_open = s_toc_jump_drag = false;
    s_reader_panel = READER_PANEL_NONE;
    size_t toc = current_toc_position();
    ctx->leaf = toc == SIZE_MAX ? 0 : (int)(toc / BOOK_TOC_ROWS);
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_panel_action(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    // 注释弹层没有按钮：点任意处收起，回到刚才那一页。
    // The note sheet has no buttons: any tap dismisses it and returns to the same page.
    if (s_reader_panel == READER_PANEL_NOTE) {
        s_reader_panel = READER_PANEL_NONE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_TOOLS) {
        for (int i = 0; i < 2; ++i) if (ui_rect_hit(reader_chapter_jump_rect(i), x, y))
            return reader_jump_chapter(ctx, i ? 1 : -1);
        if (ui_rect_hit(reader_chapter_bar_rect(), x, y)) return APP_REDRAW_NONE;
        for (int i = 0; i < BOOK_TOOL_COUNT; ++i) if (ui_rect_hit(tool_rect(i), x, y)) {
            invalidate_prep();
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
            s_bookmark_page = 0;
            s_bookmark_edit = s_bookmark_delete_confirm = s_bookmark_delete_error = false;
            bookmark_selection_clear();
            s_bookmark_parent = s_reader_panel;
            s_reader_panel = READER_PANEL_BOOKMARKS;
        } else if (ui_rect_hit(reader_more_rect(2), x, y)) {
            s_highlight_list_page = 0;
            s_highlight_list_edit = false;
            s_reader_panel = READER_PANEL_HIGHLIGHTS;
        }
#if MOGO_READER_NIGHT_27
        else if (ui_rect_hit(reader_more_rect(4), x, y)) return reader_night_toggle(ctx);
#endif
        else if (ui_rect_hit(reader_more_rect(3), x, y)) {
            if (reader_night_active()) return APP_REDRAW_NONE;
            ui_reader_bg_sheet_open();
            s_reader_panel = READER_PANEL_BACKGROUND;
        }
        else return APP_REDRAW_NONE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_STATS) {
        const int top = 768;
        EpdRect details = {36, top + 319, 294, 78}, recent = {354, top + 319, 294, 78};
        if (ui_rect_hit(details, x, y)) {
            s_bookmark_page = 0;
            s_bookmark_edit = s_bookmark_delete_confirm = s_bookmark_delete_error = false;
            bookmark_selection_clear();
            s_bookmark_parent = s_reader_panel;
            s_reader_panel = READER_PANEL_BOOKMARKS;
        }
        else if (ui_rect_hit(recent, x, y)) {
            flush_ticket_stats();
            s_recent_days_valid = book_ticket_recent_days(s_recent_days);
            s_reader_panel = READER_PANEL_STATS_RECENT;
        } else s_reader_panel = y < top ? READER_PANEL_NONE : READER_PANEL_MORE;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_BOOKMARKS) {
        const int top = 560;
        if (s_bookmark_delete_confirm) {
            if (y >= top + 348 && y < top + 412) {
                if (x < 342) s_bookmark_delete_confirm = s_bookmark_delete_error = false;
                else if (bookmark_delete_selected()) s_bookmark_delete_confirm = s_bookmark_delete_error = false;
                else s_bookmark_delete_error = true;
            }
        } else if (y < top) s_reader_panel = READER_PANEL_NONE;
        else if (y < top + 86) {
            if (x >= 544 && bookmark_count()) {
                s_bookmark_edit = !s_bookmark_edit;
                bookmark_selection_clear();
                s_bookmark_page = 0;
            } else s_reader_panel = READER_PANEL_MORE;
        } else {
            reader_bookmarks_unbounded_t *marks = NULL;
            bool valid = bookmark_load(&marks) == ESP_OK;
            if (s_bookmark_edit && (!valid || !bookmark_selection_prepare(marks->count))) {
                free(marks);
                copy_text(s_reader_notice, sizeof(s_reader_notice), valid ? "内存不足，无法选择书签" : "书签读取失败");
                s_reader_notice_until = ctx->now_ms + 2200;
                return APP_REDRAW_PAGE;
            }
            int pages = bookmark_pages(valid ? marks->count : 0);
            if (s_bookmark_edit && y >= top + 520 && y < top + 584) {
                if (x < 303) {
                    int first = s_bookmark_page * bookmark_rows();
                    for (int row = 0; row < bookmark_rows() && marks && first + row < (int)marks->count; ++row)
                        bookmark_selected_set(marks->count - 1u - (size_t)(first + row), true);
                } else if (bookmark_selected_count()) s_bookmark_delete_confirm = true;
            } else if (y >= top + (s_bookmark_edit ? 590 : 570)) {
                if (x < UI_LOCK_WIDTH / 2 && s_bookmark_page > 0) --s_bookmark_page;
                else if (x >= UI_LOCK_WIDTH / 2 && s_bookmark_page + 1 < pages) ++s_bookmark_page;
            } else if (valid && y >= top + 96) {
                int row = ((int)y - (top + 96)) / bookmark_row_step();
                int position = s_bookmark_page * bookmark_rows() + row;
                if (row >= 0 && row < bookmark_rows() && marks && position < (int)marks->count &&
                    ui_rect_hit(bookmark_row_rect(row),x,y)) {
                    int newest = (int)marks->count - 1 - position;
                    reader_bookmark_entry_t mark = marks->entries[newest];
                    if (s_bookmark_edit) bookmark_selected_set((size_t)newest, !bookmark_selected_at((size_t)newest));
                    else if (mark.chapter < book_chapter_count() && load_chapter(ctx, mark.chapter, mark.byte_off, false)) {
                        reader_excerpt_reposition();
                        s_reader_panel = READER_PANEL_NONE;
                        save_progress();
                    }
                }
            }
            free(marks);
        }
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_HIGHLIGHTS) {
        const int top = 560;
        if (y < top) {
            s_highlight_list_edit = false;
            s_reader_panel = READER_PANEL_NONE;
        } else if (y < top + 86) {
            if (x >= 544 && s_highlights_loaded && s_highlights.count) {
                s_highlight_list_edit = !s_highlight_list_edit;
            } else {
                s_highlight_list_edit = false;
                s_reader_panel = READER_PANEL_MORE;
            }
        } else if (s_highlights_loaded && s_highlights.count) {
            int pages = highlight_list_pages(s_highlights.count);
            if (y >= top + 570) {
                if (x < UI_LOCK_WIDTH / 2 && s_highlight_list_page > 0) --s_highlight_list_page;
                else if (x >= UI_LOCK_WIDTH / 2 && s_highlight_list_page + 1 < pages) ++s_highlight_list_page;
            } else if (y >= top + 98) {
                int row = ((int)y - (top + 98)) / 94;
                int pos = s_highlight_list_page * highlight_list_rows() + row;
                if (row >= 0 && row < highlight_list_rows() && pos < (int)s_highlights.count &&
                    ui_rect_hit(highlight_list_row_rect(row), x, y)) {
                    const book_highlight_entry_t *e = &s_highlights.entries[pos];
                    if (s_highlight_list_edit) {
                        uint32_t del_id = e->id;
                        if (book_highlights_delete(&s_highlights, del_id)) {
                            if (book_highlight_store_save(&s_highlights) != ESP_OK) {
                                copy_text(s_reader_notice, sizeof(s_reader_notice), "删除保存失败，请检查 TF 卡");
                                s_reader_notice_until = ctx->now_ms + 2200;
                            }
                            if (!s_highlights.count) s_highlight_list_edit = false;
                        }
                    } else if (e->chapter < book_chapter_count() && load_chapter(ctx, e->chapter, e->start_byte, false)) {
                        reader_excerpt_reposition();
                        s_reader_panel = READER_PANEL_NONE;
                        save_progress();
                    }
                }
            }
        }
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_STATS_RECENT) {
        int top = 584;
        if (y < top) s_reader_panel = READER_PANEL_NONE;
        else if (y < top + 112) s_reader_panel = READER_PANEL_STATS;
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_REFRESH_SETTINGS)
        return reading_settings_action(ctx, x, y);
    if (s_reader_panel == READER_PANEL_KEY_SETTINGS || s_reader_panel == READER_PANEL_KEY_PICKER) {
        bool picker = s_reader_panel == READER_PANEL_KEY_PICKER;
        int top = picker ? reader_key_picker_top() : KEY_SETTINGS_TOP;
        if (y < top) s_reader_panel = READER_PANEL_NONE;
        else if (ui_rect_hit(reader_sheet_back_rect(top), x, y))
            s_reader_panel = picker ? READER_PANEL_KEY_SETTINGS : READER_PANEL_REFRESH_SETTINGS;
        else if (picker) {
            for (int i = 0; i < reader_key_action_count(); ++i) if (ui_rect_hit(reader_key_action_card(i), x, y)) {
                app_reader_key_action_t action = s_reader_key_order[i];
                unsigned key = s_reader_key_slots[s_key_tab];
                bool saved = app_settings_set_key_binding(key, s_key_gesture, action);
                if (!saved) {
                    copy_text(s_reader_key_error, sizeof(s_reader_key_error),
                        !app_settings_key_binding_allowed(key, s_key_gesture, action)
                            ? "请保留至少一个触摸开关快捷键" : "保存失败，请重试");
                    return APP_REDRAW_PAGE;
                }
                s_reader_panel = READER_PANEL_KEY_SETTINGS;
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        } else {
            for (unsigned tab = 0; tab < 4; ++tab) if (ui_rect_hit(reader_key_card(tab), x, y)) {
                if (tab == s_key_tab) return APP_REDRAW_NONE;
                s_key_tab = tab;
                return APP_REDRAW_PAGE;
            }
            for (int row = 0; row < KEY_ROW_COUNT; ++row) {
                if (!ui_rect_hit(reader_key_row_rect(row), x, y)) continue;
                if (row == 3) {
                    app_settings_set_reader_volume_turn(!app_settings_reader_volume_turn());
                    return APP_REDRAW_PAGE;
                }
                if (row == 4) {
                    if (!app_settings_set_reader_volume_reverse(!app_settings_reader_volume_reverse())) {
                        copy_text(s_reader_notice, sizeof(s_reader_notice), "设置未保存，请重试");
                        s_reader_notice_until = ctx->now_ms + 2000;
                    }
                    return APP_REDRAW_PAGE;
                }
                s_key_gesture = (app_key_gesture_t)row;
                s_reader_key_error[0] = 0;
                s_reader_panel = READER_PANEL_KEY_PICKER;
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        }
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_CHROME_SETTINGS || s_reader_panel == READER_PANEL_CHROME_PICKER) {
        bool picker = s_reader_panel == READER_PANEL_CHROME_PICKER;
        int top = picker ? 270 : CHROME_SETTINGS_TOP;
        if (y < top) s_reader_panel = READER_PANEL_NONE;
        else if (ui_rect_hit(reader_sheet_back_rect(top), x, y))
            s_reader_panel = picker ? READER_PANEL_CHROME_SETTINGS : READER_PANEL_REFRESH_SETTINGS;
        else if (picker) {
            for (int i = 0; i < READER_CHROME_ITEM_ROWS; ++i) {
                EpdRect card = chrome_pick_card(i);
                if (!chrome_row_visible(card, CHROME_PICK_TOP, CHROME_PICK_VIEW_HEIGHT) || !ui_rect_hit(card, x, y)) continue;
                if (!app_settings_set_reader_chrome_item(s_chrome_pick_bar, s_chrome_pick_slot, s_chrome_item_order[i])) {
                    copy_text(s_chrome_error, sizeof(s_chrome_error), "保存失败，请重试");
                    return APP_REDRAW_PAGE;
                }
                s_chrome_error[0] = 0;
                s_reader_panel = READER_PANEL_CHROME_SETTINGS;
                invalidate_prep();
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        } else {
            for (int row = 0; row < CHROME_ROW_COUNT; ++row) {
                EpdRect card = chrome_row_rect(row);
                if (!chrome_row_visible(card, CHROME_ROW_TOP, CHROME_ROW_VIEW_HEIGHT) || !ui_rect_hit(card, x, y)) continue;
                if (row == CHROME_ROW_COUNT - 1) {
                    return apply_reader_chrome_heights(APP_READER_HEADER_HEIGHT_DEFAULT, APP_READER_FOOTER_HEIGHT_DEFAULT, true);
                }
                if (row == CHROME_PROGRESS_ROW) {
                    return apply_reader_chrome_layout(s_chrome_height[0], s_chrome_height[1],
                                                      !s_reader_progress_bar, false);
                }
                if (row == 6 || row == 7) {
                    const unsigned bar = (unsigned)row - 6;
                    if (x < 320)
                        return apply_reader_chrome_visibility(bar ? s_chrome_visible[0] : !s_chrome_visible[0],
                                                             bar ? !s_chrome_visible[1] : s_chrome_visible[1]);
                    int next = s_chrome_height[bar];
                    if (x >= 338 && x < 410) next -= APP_READER_CHROME_HEIGHT_STEP;
                    else if (x >= 566 && x < 638) next += APP_READER_CHROME_HEIGHT_STEP;
                    else return APP_REDRAW_NONE;
                    const int min = bar ? APP_READER_FOOTER_HEIGHT_MIN : APP_READER_HEADER_HEIGHT_MIN;
                    const int max = bar ? APP_READER_FOOTER_HEIGHT_MAX : APP_READER_HEADER_HEIGHT_MAX;
                    if (next < min || next > max) return APP_REDRAW_NONE;
                    return apply_reader_chrome_heights(bar ? s_chrome_height[0] : next,
                                                       bar ? next : s_chrome_height[1], false);
                }
                s_chrome_pick_bar = (unsigned)row / 3;
                s_chrome_pick_slot = (unsigned)row % 3;
                s_chrome_error[0] = 0;
                s_chrome_pick_scroll = 0;
                s_chrome_pick_drag = false;
                s_reader_panel = READER_PANEL_CHROME_PICKER;
                invalidate_prep();
                return APP_REDRAW_PAGE;
            }
            return APP_REDRAW_NONE;
        }
        invalidate_prep();
        return APP_REDRAW_PAGE;
    }
    if (s_reader_panel == READER_PANEL_TURN_SETTINGS) return reader_turn_settings_action(ctx, x, y);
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
        EpdRect bookfont = s_bookfont_card;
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
            int px = BOOK_PX_MIN + slider_index(size, x, BOOK_PX_MAX - BOOK_PX_MIN + 1);
            return apply_reader_layout(ctx, px, s_margin, app_settings_book_line_spacing(),
                                       app_settings_book_paragraph_spacing());
        }
        if (ui_rect_hit(font, x, y)) {
            ttf_font_scan();
            s_font_page = 0;
            int count = ttf_font_count();
            const char* active = ttf_font_path();
            for (int i = 0; i < count; ++i) {
                const ttf_font_item_t* item = ttf_font_item(i);
                if (item && !strcmp(active, item->path)) { s_font_page = i / BOOK_FONT_PAGE; break; }
            }
            s_reader_panel = READER_PANEL_FONT_PICKER;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_weight_card, x, y)) {
            s_reader_panel = READER_PANEL_WEIGHT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_title_style_card, x, y)) {
            s_reader_slider = -1;
            s_title_style_scroll = 0;
            s_title_style_drag = false;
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
        if (ui_rect_hit(bookfont, x, y)) {
            // 触摸回调的栈比 on_tick 深得多：在这里直接重排一章会把主任务栈顶穿（实测溢出过一次）。
            // 只记下意愿，交给下一轮 on_tick 在浅栈上做。
            // The touch callback runs far deeper than on_tick, and laying a chapter out from here
            // overran the main task stack (measured once). Record the intent and let the next
            // on_tick do it on a shallow stack.
            bool on = !app_settings_book_fonts();
            app_settings_set_book_fonts(on);
            s_book_fonts_applied = on;
            book_set_embedded_fonts(on);
            s_fonts_reload_pending = true;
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
            next[i] = reader_margin_input_for(i, margin, x, s_margin[i]);
            return apply_reader_layout(ctx, s_px, next, app_settings_book_line_spacing(),
                                       app_settings_book_paragraph_spacing());
        }
        EpdRect line = reader_slider_rect(5);
        EpdRect paragraph = reader_slider_rect(6);
        EpdRect tracking = reader_slider_rect(7);
        if (ui_rect_hit(line, x, y)) {
            uint8_t value = (uint8_t)(110 + slider_index(line, x, 41));
            return apply_reader_layout(ctx, s_px, s_margin, value,
                                       app_settings_book_paragraph_spacing());
        }
        if (ui_rect_hit(paragraph, x, y))
            return apply_reader_layout(ctx, s_px, s_margin, app_settings_book_line_spacing(),
                                       app_settings_book_paragraph_value((uint8_t)slider_index(paragraph, x, APP_BOOK_PARAGRAPH_COUNT)));
        if (ui_rect_hit(tracking, x, y))
            return apply_reader_typography(ctx, slider_index(tracking, x, APP_BOOK_TRACK_COUNT));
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
        // 槽位坐标已含滚动量；视口外的旧矩形不参与命中。
        // Slot coordinates already include the scroll offset; rects outside the viewport never hit.
        if (y < TITLE_STYLE_VIEW_TOP || y >= TITLE_STYLE_VIEW_BOTTOM) return APP_REDRAW_NONE;
        for (int i = 0; i < 3; ++i) {
            if (ui_rect_hit(heading_size_rect(i), x, y)) return apply_heading_size(i);
        }
        for (int i = 0; i < APP_BOOK_TITLE_STYLE_COUNT; ++i) {
            if (!ui_rect_hit(title_style_card_rect(i), x, y)) continue;
            // 样式只改题头的画法，不重排也不动预绘；收紧面板后重画当前页即可。
            // A style only changes how the heading is painted, so nothing is
            // re-typeset and the prefetch stays; the next page repaint shows it.
            app_settings_set_book_title_style((uint8_t)i);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_reader_panel == READER_PANEL_RULE_SETTINGS) {
        if (y < 580 || ui_rect_hit(reader_sheet_back_rect(580), x, y)) {
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        for (int i = 0; i < 4; ++i) {
            if (!ui_rect_hit(rule_style_rect(i), x, y)) continue;
            app_settings_set_book_reading_line((uint8_t)i);
            book_layout_set_reading_line((unsigned)i);
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(s_rule_follow, x, y)) {
            bool follow = !app_settings_book_reading_line_follow_text();
            app_settings_set_book_reading_line_follow_text(follow);
            book_layout_set_reading_line_follow_text(follow);
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        if (app_settings_book_reading_line()) {
            int offset = app_settings_book_reading_line_offset();
            if (ui_rect_hit(s_rule_offset_up, x, y)) offset -= 2;
            else if (ui_rect_hit(s_rule_offset_reset, x, y)) offset = 0;
            else if (ui_rect_hit(s_rule_offset_down, x, y)) offset += 2;
            else return APP_REDRAW_NONE;
            if (offset < -8) offset = -8;
            if (offset > 8) offset = 8;
            app_settings_set_book_reading_line_offset((int8_t)offset);
            book_layout_set_reading_line_offset(offset);
            invalidate_prep();
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_reader_panel == READER_PANEL_FONT_PICKER) {
        const int top = reader_font_picker_top();
        if (y < top || ui_rect_hit(reader_sheet_back_rect(top), x, y)) {
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            return APP_REDRAW_PAGE;
        }
        int count = ttf_font_count(), start = s_font_page * BOOK_FONT_PAGE;
        for (int slot = 0; slot < BOOK_FONT_PAGE && start + slot < count; ++slot) {
            EpdRect card = reader_font_pick_rect(slot);
            if (ui_rect_hit(card, x, y)) return select_reading_font_item(ctx, ttf_font_item(start + slot));
        }
        return APP_REDRAW_NONE;
    }
    if (s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) {
        return reader_presets_action(ctx, x, y);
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
static app_redraw_t highlight_note_paint(app_ctx_t *ctx, bool force_field) {
    ui_keyboard_update_t update = ui_keyboard_update(ctx->fb, UI_HL_EDITOR_KEYBOARD_TOP,
        (EpdRect){0, 0, 0, 0}, 25, false, NULL, force_field);
    if (update.field || force_field) {
        EpdRect field_area = ui_reader_highlight_editor_draw_field(ctx->fb, &s_hl_note_input);
        if (field_area.width) {
            update.area = update.area.width ? dictionary_union(update.area, field_area) : field_area;
        }
    }
    s_area = update.area;
    s_mode = update.layout ? MODE_GL16 : MODE_DU;
    s_input_settle = update.settle;
    return update.area.width ? APP_REDRAW_AREA : APP_REDRAW_NONE;
}
static bool highlight_note_begin(uint32_t id) {
    if (!s_highlights_loaded) return false;
    const book_highlight_entry_t *e = book_highlights_find_by_id(&s_highlights, id);
    if (!e) return false;
    s_hl_note_id = e->id;
    copy_text(s_hl_note_quote, sizeof(s_hl_note_quote), e->quote ? e->quote : "");
    copy_text(s_hl_note_draft, sizeof(s_hl_note_draft), e->note ? e->note : "");
    s_hl_note_notice[0] = 0;
    set_reader_view(HIGHLIGHT_NOTE);
    if (s_view != HIGHLIGHT_NOTE) return false;
    ui_text_edit_init(&s_hl_note_input, s_hl_note_draft, sizeof(s_hl_note_draft));
    ui_keyboard_begin(&s_hl_note_input, false);
    return true;
}
static app_redraw_t highlight_note_save(app_ctx_t *ctx) {
    if (ui_keyboard_pending()) {
        copy_text(s_hl_note_notice, sizeof(s_hl_note_notice), "请先选择候选字");
        return APP_REDRAW_PAGE;
    }
    if (s_highlights_loaded) {
        esp_err_t err = book_highlights_set_note(&s_highlights, s_hl_note_id, s_hl_note_draft);
        if (err == ESP_OK) err = book_highlight_store_save(&s_highlights);
        if (err != ESP_OK) {
            copy_text(s_hl_note_notice, sizeof(s_hl_note_notice), "保存失败，请检查 TF 卡");
            return APP_REDRAW_PAGE;
        }
    }
    ui_keyboard_end();
    set_reader_view(s_text ? READING : SHELF);
    if (ctx) invalidate_prep();
    return APP_REDRAW_PAGE;
}
static app_redraw_t highlight_note_action(app_ctx_t *ctx, int x, int y) {
    if (y < 146 && x < 160) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        return APP_REDRAW_PAGE;
    }
    if (y < 146 && x >= 524) return highlight_note_save(ctx);
    if (s_hl_note_draft[0] && ui_rect_hit(ui_reader_highlight_editor_clear_rect(), x, y)) {
        s_hl_note_draft[0] = 0;
        s_hl_note_notice[0] = 0;
        ui_text_edit_init(&s_hl_note_input, s_hl_note_draft, sizeof(s_hl_note_draft));
        ui_keyboard_begin(&s_hl_note_input, false);
        return APP_REDRAW_PAGE;
    }
    if (ui_reader_highlight_editor_tap_field(&s_hl_note_input, x, y)) {
        return highlight_note_paint(ctx, true);
    }
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, UI_HL_EDITOR_KEYBOARD_TOP, ctx->now_ms);
    if (result == UI_KEYBOARD_DONE) return highlight_note_save(ctx);
    return result == UI_KEYBOARD_CHANGED ? highlight_note_paint(ctx, false) : APP_REDRAW_NONE;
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

static bool preset_rename_begin(int slot) {
    if (!s_presets_loaded || !s_presets_card_mounted ||
        slot < 0 || slot >= READER_PRESET_SLOTS || !s_presets_store.slots[slot].used) {
        return false;
    }
    s_preset_rename_slot = slot;
    copy_text(s_preset_rename_draft, sizeof(s_preset_rename_draft), s_presets_store.slots[slot].name);
    s_preset_rename_notice[0] = 0;
    s_preset_modal = UI_PRESET_MODAL_NONE;
    s_preset_modal_slot = -1;
    set_reader_view(PRESET_RENAME);
    if (s_view != PRESET_RENAME) return false;
    ui_text_edit_init(&s_preset_rename_input, s_preset_rename_draft, sizeof(s_preset_rename_draft));
    ui_keyboard_begin(&s_preset_rename_input, false);
    return true;
}

static app_redraw_t preset_rename_save(app_ctx_t *ctx) {
    if (ui_keyboard_pending()) {
        copy_text(s_preset_rename_notice, sizeof(s_preset_rename_notice), ui_tr("请先选择候选字"));
        return APP_REDRAW_PAGE;
    }
    if (!s_presets_loaded || !s_presets_card_mounted ||
        s_preset_rename_slot < 0 || s_preset_rename_slot >= READER_PRESET_SLOTS ||
        !s_presets_store.slots[s_preset_rename_slot].used) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        s_reader_panel = s_text ? READER_PANEL_TYPOGRAPHY_PRESETS : READER_PANEL_NONE;
        return APP_REDRAW_PAGE;
    }
    char prev_name[READER_PRESET_NAME_MAX];
    copy_text(prev_name, sizeof(prev_name), s_presets_store.slots[s_preset_rename_slot].name);
    reader_preset_set_name(&s_presets_store, (unsigned)s_preset_rename_slot, s_preset_rename_draft);
    if (reader_preset_store_save(&s_presets_store) != ESP_OK) {
        copy_text(s_presets_store.slots[s_preset_rename_slot].name,
                  sizeof(s_presets_store.slots[s_preset_rename_slot].name), prev_name);
        copy_text(s_preset_rename_notice, sizeof(s_preset_rename_notice), ui_tr("保存失败，请检查 TF 卡"));
        return APP_REDRAW_PAGE;
    }
    char shown[READER_PRESET_NAME_MAX];
    ui_reader_presets_display_name(&s_presets_store.slots[s_preset_rename_slot],
                                   s_preset_rename_slot, shown, sizeof(shown));
    snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已重命名为「%s」"), shown);
    ui_keyboard_end();
    set_reader_view(s_text ? READING : SHELF);
    s_reader_panel = s_text ? READER_PANEL_TYPOGRAPHY_PRESETS : READER_PANEL_NONE;
    if (ctx) invalidate_prep();
    return APP_REDRAW_PAGE;
}

static app_redraw_t preset_rename_action(app_ctx_t *ctx, int x, int y) {
    if (ui_rect_hit(ui_reader_presets_rename_back_rect(), x, y) || (y < 146 && x < 160)) {
        ui_keyboard_end();
        set_reader_view(s_text ? READING : SHELF);
        s_reader_panel = s_text ? READER_PANEL_TYPOGRAPHY_PRESETS : READER_PANEL_NONE;
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(ui_reader_presets_rename_save_rect(), x, y) || (y < 146 && x >= 524)) {
        return preset_rename_save(ctx);
    }
    if (s_preset_rename_draft[0] && ui_rect_hit(ui_reader_presets_rename_clear_rect(), x, y)) {
        s_preset_rename_draft[0] = 0;
        s_preset_rename_notice[0] = 0;
        ui_text_edit_init(&s_preset_rename_input, s_preset_rename_draft, sizeof(s_preset_rename_draft));
        ui_keyboard_begin(&s_preset_rename_input, false);
        return APP_REDRAW_PAGE;
    }
    if (ui_text_input_tap(&s_preset_rename_input, ui_reader_presets_rename_field_rect(),
                          31, false, NULL, x, y)) {
        return preset_rename_paint(ctx, true);
    }
    ui_keyboard_result_t result = ui_keyboard_tap(x, y, UI_READER_PRESETS_RENAME_KB_TOP, ctx->now_ms);
    if (result == UI_KEYBOARD_DONE) return preset_rename_save(ctx);
    return result == UI_KEYBOARD_CHANGED ? preset_rename_paint(ctx, false) : APP_REDRAW_NONE;
}

static bool preset_regular_file_exists(const char *path) {
    if (!path || !path[0]) return false;
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

// 空设置与内置字体的运行时标识等价；避免在同一字体上重复重载。
// Empty settings and the runtime built-in token are equivalent; don't reload the same face.
static bool reader_preset_open_font(const char *path) {
    const char *target = ttf_font_path_is_builtin(path) ? TTF_FONT_BUILTIN : path;
    return (ttf_font_ready() && strcmp(ttf_font_path(), target) == 0) || ttf_font_open(target) == ESP_OK;
}

static void reader_preset_preview_layout(const reader_preset_t *preset) {
    const bool was_hidden = reader_images_hidden();
    reader_preset_preview_settings(preset);
    s_book_fonts_applied = app_settings_book_fonts();
    book_set_embedded_fonts(s_book_fonts_applied);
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

    if (was_hidden && !reader_images_hidden()) reader_probe_inline_dimensions();
    const bool night = reader_night_active();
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
    book_layout_set_reading_line(app_settings_book_reading_line());
    book_layout_set_reading_line_follow_text(app_settings_book_reading_line_follow_text());
    book_layout_set_reading_line_offset(app_settings_book_reading_line_offset());
    book_layout_set_reading_line_monochrome(night);
    book_layout_set_images_visible(!reader_images_hidden());
    book_layout_set_image_bleed_width(reader_background_path()[0] ? 0 : READER_WIDTH);
}

static bool reader_preset_rebuild(app_ctx_t *ctx, size_t anchor, bool reload_chapter) {
    if (reload_chapter) {
        // 重载同一章是排版操作，不是一次目录跳转。/ Re-typesetting the same chapter isn't a TOC jump.
        const size_t toc = s_selected_toc;
        char title[sizeof(s_reader_session.book.chapter_title)];
        copy_text(title, sizeof(title), s_reader_session.book.chapter_title);
        if (!load_chapter_at_impl(ctx, s_reader_session.position.chapter, anchor, false, NULL, SIZE_MAX, true))
            return false;
        s_selected_toc = toc;
        copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), title);
    } else {
        lock_draw();
        invalidate_prep();
        refresh_chapter_lead();
        const bool ok = reader_reflow_build();
        unlock_draw();
        if (!ok) return false;
    }
    s_jump_page = s_reader_session.position.page = book_layout_page_for_offset(anchor);
    s_jump_offset = anchor;
    copy_text(s_font_path, sizeof(s_font_path), ttf_font_path());
    s_font_layout_key = ttf_font_layout_key();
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

static app_redraw_t reader_preset_restore(app_ctx_t *ctx, const reader_preset_t *previous,
                                         const char *previous_font, size_t anchor,
                                         bool reload_chapter, const char *notice) {
    if (s_text) {
        const bool font_ok = reader_preset_open_font(previous_font);
        reader_preset_preview_layout(previous);
        if (!reader_night_active()) {
            const char *path = reader_background_path();
            if (path[0]) (void)ui_reader_background_prepare(path);
            else ui_reader_background_release();
        }
        if (font_ok && reader_preset_rebuild(ctx, anchor, reload_chapter)) {
            release_page_images();
            reader_preset_finish_layout();
            copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr(notice));
            return APP_REDRAW_PAGE;
        }
    }
    reader_preset_preview_settings(previous);
    if (s_text) free_book();
    s_view = SHELF;
    s_reader_panel = READER_PANEL_NONE;
    ctx->leaf = 0;
    copy_text(s_message, sizeof(s_message), ui_tr(notice));
    return APP_REDRAW_PAGE;
}

// 先试排正文，再写入日间偏好；选择槽位不改写预设文件。
// Trial the layout before saving daytime preferences; selecting a slot never rewrites the preset file.
static app_redraw_t apply_reader_preset_now(app_ctx_t *ctx, int slot) {
    if (s_view != READING || s_reader_panel != READER_PANEL_TYPOGRAPHY_PRESETS ||
        !s_text || !s_presets_loaded || !s_presets_card_mounted ||
        slot < 0 || slot >= READER_PRESET_SLOTS || !s_presets_store.slots[slot].used) {
        return APP_REDRAW_NONE;
    }
    reader_preset_t previous;
    reader_preset_capture_current(&previous, NULL);
    char previous_font[TTF_FONT_PATH_MAX];
    copy_text(previous_font, sizeof(previous_font), ttf_font_path());
    const size_t anchor = reader_page_offset(s_reader_session.position.page);
    // 保留尚未落盘的旧书位；如果两种排版都失败，关书后仍可续读。
    // Checkpoint the current position before either layout can fail and force a close.
    save_progress();
    reader_preset_t target = s_presets_store.slots[slot];
    reader_preset_sanitize(&target);

    const bool night = reader_night_active();
    const bool night_locked = night && (target.antialias != previous.antialias ||
        target.hide_images != previous.hide_images || strcmp(target.background_path, previous.background_path));
    if (night) {
        target.antialias = previous.antialias;
        target.hide_images = previous.hide_images;
        copy_text(target.background_path, sizeof(target.background_path), previous.background_path);
    }
    const bool font_available = (ttf_font_path_is_builtin(target.font_path) ||
        preset_regular_file_exists(target.font_path)) && reader_preset_open_font(target.font_path);
    if (!font_available) {
        if (ttf_font_path_is_builtin(target.font_path) || !reader_preset_open_font("")) {
            return reader_preset_restore(ctx, &previous, previous_font, anchor, false, "排版失败，请重试");
        }
        target.font_path[0] = 0;
    }
    bool bg_available = true;
    if (!night) {
        if (target.background_path[0])
            bg_available = app_settings_book_background_path_valid(target.background_path) &&
                           ui_reader_background_prepare(target.background_path);
        if (!bg_available) target.background_path[0] = 0;
        if (!target.background_path[0]) ui_reader_background_release();
    }
    const bool reload_chapter = book_kind() == BOOK_KIND_EPUB &&
        (target.book_fonts != 0) != s_book_fonts_applied;
    release_page_images();
    reader_preset_preview_layout(&target);
    if (!reader_preset_rebuild(ctx, anchor, reload_chapter)) {
        // 章节候选仅在试排成功后替换原文，失败时可直接用旧设置重排现有正文。
        // The trial only adopts a successfully laid out chapter; on failure, reflow the retained text.
        return reader_preset_restore(ctx, &previous, previous_font, anchor, false, "排版失败，请重试");
    }
    const reader_preset_commit_result_t commit = reader_preset_commit_settings(&target, night);
    if (commit != READER_PRESET_COMMIT_OK) {
        return reader_preset_restore(ctx, &previous, previous_font, anchor, reload_chapter,
            commit == READER_PRESET_COMMIT_UNCERTAIN ? "设置保存失败，重启后的排版可能不同" : "保存失败，请重试");
    }

    reader_preset_finish_layout();
    save_progress();
    char shown[READER_PRESET_NAME_MAX];
    ui_reader_presets_display_name(&target, slot, shown, sizeof(shown));
    if (!font_available && !bg_available) {
        copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("字体和背景未找到，已回退默认"));
    } else if (!font_available) {
        copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("外部字体未找到，已回退内置字体"));
    } else if (!bg_available) {
        copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("背景图片未找到，已回退纯白背景"));
    } else if (night_locked) {
        copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("已切换，夜间锁定项未更改"));
    } else {
        snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已切换至「%s」"), shown);
    }
    return APP_REDRAW_PAGE;
}

static app_redraw_t reader_presets_action(app_ctx_t *ctx, uint16_t x, uint16_t y) {
    (void)ctx;
    const ui_reader_presets_view_t view = reader_presets_build_view();
    const ui_preset_hit_t hit = ui_reader_presets_hit_test(&view, x, y);
    switch (hit.kind) {
        case UI_PRESET_HIT_NONE:
            return APP_REDRAW_NONE;
        case UI_PRESET_HIT_OUTSIDE:
            reader_presets_reset_state(false);
            s_reader_panel = READER_PANEL_NONE;
            invalidate_prep();
            return APP_REDRAW_PAGE;
        case UI_PRESET_HIT_BACK:
            reader_presets_reset_state(false);
            s_reader_panel = READER_PANEL_FONT_SETTINGS;
            invalidate_prep();
            return APP_REDRAW_PAGE;
        case UI_PRESET_HIT_RETRY:
            reader_presets_refresh_from_card();
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_CARD: {
            if (!s_presets_loaded || !s_presets_card_mounted ||
                hit.slot < 0 || hit.slot >= READER_PRESET_SLOTS) {
                return APP_REDRAW_NONE;
            }
            if (!s_presets_store.slots[hit.slot].used) {
                // 空槽位一键保存当前真实日间排版。/ One-tap save into empty slot.
                reader_preset_t prev = s_presets_store.slots[hit.slot];
                reader_preset_capture_current(&s_presets_store.slots[hit.slot], NULL);
                if (reader_preset_store_save(&s_presets_store) != ESP_OK) {
                    s_presets_store.slots[hit.slot] = prev;
                    copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("保存失败，请检查 TF 卡"));
                } else {
                    char shown[READER_PRESET_NAME_MAX];
                    ui_reader_presets_display_name(&s_presets_store.slots[hit.slot], hit.slot, shown, sizeof(shown));
                    snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已保存当前排版到「%s」"), shown);
                }
                return reader_presets_sheet_redraw();
            }
            // 已保存槽位交由 on_tick 浅栈执行单次切换与重排。/ Defer full apply/reflow to shallow on_tick stack.
            s_preset_apply_pending = hit.slot;
            return APP_REDRAW_NONE;
        }
        case UI_PRESET_HIT_CARD_MORE:
            s_preset_modal = UI_PRESET_MODAL_ACTIONS;
            s_preset_modal_slot = hit.slot;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_REPLACE:
            s_preset_modal = UI_PRESET_MODAL_CONFIRM_REPLACE;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_DELETE:
            s_preset_modal = UI_PRESET_MODAL_CONFIRM_DELETE;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_RENAME:
            if (preset_rename_begin(s_preset_modal_slot)) return APP_REDRAW_PAGE;
            s_preset_modal = UI_PRESET_MODAL_NONE;
            s_preset_modal_slot = -1;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_CANCEL:
            s_preset_modal = UI_PRESET_MODAL_NONE;
            s_preset_modal_slot = -1;
            return reader_presets_sheet_redraw();
        case UI_PRESET_HIT_MODAL_CONFIRM: {
            const int slot = s_preset_modal_slot;
            const ui_preset_modal_t mode = s_preset_modal;
            s_preset_modal = UI_PRESET_MODAL_NONE;
            s_preset_modal_slot = -1;
            if (!s_presets_loaded || !s_presets_card_mounted ||
                slot < 0 || slot >= READER_PRESET_SLOTS || !s_presets_store.slots[slot].used) {
                return reader_presets_sheet_redraw();
            }
            reader_preset_t prev = s_presets_store.slots[slot];
            char shown[READER_PRESET_NAME_MAX];
            ui_reader_presets_display_name(&prev, slot, shown, sizeof(shown));
            if (mode == UI_PRESET_MODAL_CONFIRM_REPLACE) {
                reader_preset_capture_current(&s_presets_store.slots[slot], prev.name);
            } else if (mode == UI_PRESET_MODAL_CONFIRM_DELETE) {
                reader_preset_clear_slot(&s_presets_store, (unsigned)slot);
            }
            if (reader_preset_store_save(&s_presets_store) != ESP_OK) {
                s_presets_store.slots[slot] = prev;
                copy_text(s_preset_notice, sizeof(s_preset_notice), ui_tr("保存失败，请检查 TF 卡"));
            } else if (mode == UI_PRESET_MODAL_CONFIRM_REPLACE) {
                snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已用当前排版替换「%s」"), shown);
            } else {
                snprintf(s_preset_notice, sizeof(s_preset_notice), ui_tr("已删除「%s」"), shown);
            }
            return reader_presets_sheet_redraw();
        }
    }
    return APP_REDRAW_NONE;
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
        if (ui_rect_hit(ui_row_rect(0, 2, 620, UI_BTN_H), x, y)) {
            s_batch_confirm = false;
            return APP_REDRAW_PAGE;
        }
        if (ui_rect_hit(ui_row_rect(1, 2, 620, UI_BTN_H), x, y)) {
            batch_apply(ctx);
            return APP_REDRAW_PAGE;
        }
        return APP_REDRAW_NONE;
    }
    for (int i = 0; i < 6; ++i) if (ui_rect_hit(batch_rect(i), x, y)) {
        s_batch_message[0] = 0;
        if (!i) select_page(ctx->leaf);
        else if (i == 1) clear_selection();
        else if (i == 2) { clear_selection(); s_batch_message[0] = 0; rescan_shelf(ctx); }
        else if (selected_count()) {
            s_batch_kind = i == 3 ? BATCH_DELETE : i == 4 ? BATCH_CLEAR : BATCH_UNSHELF;
            s_batch_confirm = true;
        }
        else copy_text(s_batch_message, sizeof(s_batch_message), "请先选择图书");
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t bulk_turn_page(app_ctx_t* ctx, int direction) {
    int next = ctx->leaf + direction;
    if (s_scan_pending || s_batch_confirm || next < 0 || next >= leaves()) return APP_REDRAW_NONE;
    ctx->leaf = next;
    return APP_REDRAW_PAGE;
}
static app_redraw_t bulk_finish(app_ctx_t* ctx) {
    int first = ctx->leaf * BOOK_BULK_ROWS;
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
    if (!s_batch_confirm && ui_rect_hit((EpdRect){584,79,64,60},x,y)) {
        if (!selected_count()) copy_text(s_batch_message,sizeof(s_batch_message),"请先选择图书");
        else category_begin(ctx,true,true);
        return APP_REDRAW_PAGE;
    }
    if (ui_rect_hit(manage_back_rect(), x, y)) {
        if (s_batch_confirm) { s_batch_confirm = false; return APP_REDRAW_PAGE; }
        return bulk_finish(ctx);
    }
    app_redraw_t result = batch_action(ctx, x, y);
    if (result != APP_REDRAW_NONE || s_batch_confirm || s_scan_pending) return result;
    for (int i = 0; i < 3; ++i) if (ui_rect_hit(bulk_filter_rect(i), x, y)) {
        if (i == 2) { search_begin(); return APP_REDRAW_PAGE; }
        if (i == 0) s_filter = (s_filter + 1) % 3;
        else { s_recent_sort = !shelf_query().recent_sort; book_shelf_categories_set_sort(&s_shelf_categories,s_recent_sort); app_settings_set_shelf_recent_sort(s_recent_sort); }
        clear_selection(); s_batch_message[0] = 0;
        sort_shelf(ctx);
        return APP_REDRAW_PAGE;
    }
    int nav = bulk_nav_hit(x, y);
    if (nav == 1) return bulk_finish(ctx);
    if (nav == 0 || nav == 2) return bulk_turn_page(ctx, nav == 0 ? -1 : 1);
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
    *rect = manage_back_rect();
    if (ui_rect_hit(*rect, x, y)) return 711;
    if (s_batch_confirm) {
        for (int i = 0; i < 2; ++i) {
            *rect = ui_row_rect(i, 2, 620, UI_BTN_H);
            if (ui_rect_hit(*rect, x, y)) return 600 + i;
        }
        return -1;
    }
    *rect=(EpdRect){584,79,64,60}; if(ui_rect_hit(*rect,x,y))return 718;
    for (int i = 0; i < 3; ++i) {
        *rect = bulk_filter_rect(i);
        if (ui_rect_hit(*rect, x, y)) return 110 + i;
        *rect = bulk_nav_rect(i);
        if (ui_rect_hit(*rect, x, y)) return 100 + i;
    }
    for (int i = 0; i < 6; ++i) {
        *rect = batch_rect(i);
        if (ui_rect_hit(*rect, x, y)) return 610 + i;
        if (ctx->leaf * BOOK_BULK_ROWS + i < s_visible_count) {
            *rect = row_rect(i);
            if (ui_rect_hit(*rect, x, y)) return i;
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
    s_selected_toc = target;
    char entry_title[sizeof(s_reader_session.book.chapter_title)];
    if (book_navigation_title(target, entry_title, sizeof(entry_title)) == ESP_OK)
        copy_text(s_reader_session.book.chapter_title, sizeof(s_reader_session.book.chapter_title), entry_title);
    s_reader_panel = READER_PANEL_NONE;
    save_progress();
    return APP_REDRAW_PAGE;
}

static app_redraw_t action_at(app_ctx_t* ctx, uint16_t x, uint16_t y) {
    if (s_view == BULK) return bulk_action(ctx, x, y);
    if (s_view == IMPORT) {
        if (y < 160 && x < 120) { s_view = SHELF; return APP_REDRAW_PAGE; }
        int tab = ui_nav_hit(x, y);
        if (tab == 1) { s_view = SHELF; return APP_REDRAW_PAGE; }
        if (tab >= 0) { ui_nav_request(ctx, tab); return APP_REDRAW_NONE; }
        for (int i = 0; i < 4; ++i) if (ui_rect_hit(import_rect(i), x, y)) {
            if (i == 0) {
                extern const app_desc_t app_files;
                ctx->request_app = &app_files;
            } else {
                extern const app_desc_t app_transfer;
                if (i == 1) app_transfer_request_wifi_upload();
                else if (i == 2) app_transfer_request_hotspot_start();
                else app_transfer_request_usb_start();
                ctx->request_app = &app_transfer;
            }
            return APP_REDRAW_NONE;
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == TOC) {
        if (s_toc_jump_open) {
            int choice = book_toc_jump_hit(x, y);
            if (choice == BOOK_TOC_JUMP_TRACK) {
                s_toc_jump_percent = book_toc_jump_percent(x);
                toc_jump_update_preview();
                render(ctx, ctx->fb);
                s_area = (EpdRect){44, 356, 596, 572};
                s_mode = MODE_GL16;
                return APP_REDRAW_AREA;
            }
            if (choice == BOOK_TOC_JUMP_DEC || choice == BOOK_TOC_JUMP_INC) {
                int next = s_toc_jump_percent + (choice == BOOK_TOC_JUMP_DEC ? -1 : 1);
                if (next < 0) next = 0;
                if (next > 100) next = 100;
                if (next == s_toc_jump_percent) return APP_REDRAW_NONE;
                s_toc_jump_percent = next;
                toc_jump_update_preview();
                render(ctx, ctx->fb);
                s_area = (EpdRect){44, 356, 596, 572};
                s_mode = MODE_GL16;
                return APP_REDRAW_AREA;
            }
            if (choice == BOOK_TOC_JUMP_CONFIRM) {
                s_toc_jump_open = s_toc_jump_drag = false;
                if (s_toc_jump_mode == BOOK_TOC_JUMP_MODE_PROGRESS) {
                    (void)toc_jump_to_progress(ctx, s_toc_jump_percent);
                    return APP_REDRAW_PAGE;
                }
                ctx->leaf = book_toc_page_from_percent(s_toc_jump_percent, leaves());
                return APP_REDRAW_PAGE;
            }
            s_toc_jump_open = s_toc_jump_drag = false;
            return APP_REDRAW_PAGE;
        }
        int target = book_toc_hit(x, y, ctx->leaf, book_navigation_count());
        if (target == BOOK_TOC_BACK) {
            s_message[0] = 0;
            set_reader_view(READING);
            s_reader_panel = READER_PANEL_NONE;
            return APP_REDRAW_PAGE;
        }
        if (target == BOOK_TOC_PREV || target == BOOK_TOC_NEXT ||
            target == BOOK_TOC_SKIP_PREV || target == BOOK_TOC_SKIP_NEXT) {
            int step = target == BOOK_TOC_SKIP_PREV || target == BOOK_TOC_SKIP_NEXT ? 10 : 1;
            int next = ctx->leaf + (target == BOOK_TOC_PREV || target == BOOK_TOC_SKIP_PREV ? -step : step);
            if (next < 0) next = 0;
            if (next >= leaves()) next = leaves() - 1;
            if (next != ctx->leaf) { ctx->leaf = next; return APP_REDRAW_PAGE; }
            return APP_REDRAW_NONE;
        }
        if (target == BOOK_TOC_PAGE_JUMP && leaves() > 1) {
            s_toc_jump_open = true;
            s_toc_jump_mode = BOOK_TOC_JUMP_MODE_TOC;
            s_toc_jump_percent = (ctx->leaf + 1) * 100 / leaves();
            toc_jump_update_preview();
            return APP_REDRAW_PAGE;
        }
        if (target == BOOK_TOC_JUMP && book_chapter_count() && book_total_bytes()) {
            s_toc_jump_open = true;
            s_toc_jump_mode = BOOK_TOC_JUMP_MODE_PROGRESS;
            s_toc_jump_percent = s_text ? (int)percent(s_reader_session.position.page) : 0;
            toc_jump_update_preview();
            return APP_REDRAW_PAGE;
        }
        if (target >= 0 && !s_message[0]) return reader_toc_select(ctx, (size_t)target);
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
        int link = book_layout_link_at(s_reader_session.position.page, x, y);
        if (link >= 0 && note_open_link(link)) return APP_REDRAW_PAGE;
        // 可见页眉和页脚不翻页；隐藏页眉时，九格首行也接收状态栏上的轻点。
        // Visible headers and footers stay inert; without a header, first-row grid taps include the status bar.
        // 左右留白投到最近的正文边缘，九格上下留白投到首尾行；插图沿用整图热区。
        // Project side margins onto the nearest body edge and vertical margins into the first/last grid rows; illustrations retain their image area.
        EpdRect tap_area = body_rect();
        bool grid_tap = app_settings_reader_tap_mode() == APP_READER_TAP_GRID;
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
            int pager=s_shelf_selecting?book_selection_pager_hit(x,y):ui_pager_hit(x,y);
            if(pager>=0)return shelf_turn_page(ctx,ui_pager_target(pager,ctx->leaf,leaves())-ctx->leaf);
        }
        if (s_view == SHELF && ui_rect_hit(shelf_import_rect(), x, y)) {
            s_shelf_selecting=!s_shelf_selecting;clear_selection();
            return APP_REDRAW_PAGE;
        }
        if (s_view == SHELF && ui_rect_hit(shelf_manage_rect(), x, y)) {
            search_begin();
            return APP_REDRAW_PAGE;
        }
        if(!s_shelf_selecting && ui_rect_hit(shelf_header_action_rect(2),x,y)){
            clear_selection();s_batch_confirm=false;s_batch_message[0]=0;s_view=BULK;ctx->leaf=0;
            return APP_REDRAW_PAGE;
        }
        if(!s_shelf_selecting && ui_rect_hit(shelf_header_action_rect(3),x,y)){
            s_view=IMPORT;return APP_REDRAW_PAGE;
        }
        if (s_view == SHELF && s_save_failed && y >= UI_CONTENT_BOTTOM - UI_PX_CAPTION && y < UI_CONTENT_BOTTOM) {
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
    reader_indent_hold_cancel();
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
    book_layout_set_reading_line(app_settings_book_reading_line());
    book_layout_set_reading_line_follow_text(app_settings_book_reading_line_follow_text());
    book_layout_set_reading_line_offset(app_settings_book_reading_line_offset());
    // 字体页可能刚改过书内字体开关；回正文时重排当前章，别让用户对着旧排版猜。
    // The font page may have just changed the embedded-face switch; re-typeset this chapter
    // so the reader is not left guessing at stale type.
    bool book_fonts = app_settings_book_fonts();
    if (book_fonts != s_book_fonts_applied) {
        s_book_fonts_applied = book_fonts;
        book_set_embedded_fonts(book_fonts);
        if (s_text && book_kind() == BOOK_KIND_EPUB)
            (void)load_chapter(ctx, s_reader_session.position.chapter, book_layout_page_start_offset(s_reader_session.position.page), false);
    }
    s_bookmark_edit = s_bookmark_delete_confirm = s_bookmark_delete_error = false;
    bookmark_selection_clear();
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
    s_recent_sort = app_settings_shelf_recent_sort();
    s_margin[MARGIN_LEFT] = app_settings_book_margin_left();
    s_margin[MARGIN_RIGHT] = app_settings_book_margin_right();
    s_margin[MARGIN_TOP] = app_settings_book_margin_top();
    s_margin[MARGIN_BOTTOM] = app_settings_book_margin_bottom();
    // 悬挂标点的右侧余量跟正文右边距走，读到四值后再发布，之后每次重排同步。
    // Publish the hanging-punctuation slack from the body's right inset once the four values are
    // loaded; every later re-layout keeps it in sync.
    book_layout_set_right_slack(s_margin[MARGIN_RIGHT]);
    s_line_spacing = app_settings_book_line_spacing();
    // 传书页已停止并 join HTTP，安全注销且只丢弃对应路径的旧进度。
    // Transfer has stopped and joined HTTP; safely unregister only invalidated paths.
    pending_drop_invalidated();
    s_reader_panel = READER_PANEL_NONE;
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
    reader_open_finish_pending(ctx, false);
    s_open_error[0] = 0;
    cancel_auto_resume();
    category_reset();
    s_shelf_selecting=false;clear_selection();
    track_ticket_stats(ctx);
    reader_indent_hold_cancel();
    // 离页恢复加速度计静默；门槛与静默窗口一并复位，下次进书重新起步。
    // Silence the accelerometer on exit; reset the gate and touch window so the next session starts clean.
    if (s_shake_sensor_on && ctx->acc) board_sensor_sleep(ctx->acc);
    s_shake_sensor_on = ctx->acc && sc7a20h_powered(ctx->acc);
    s_shake_cfg_pending = true;
    s_shake_gate = (book_shake_gate_t){0};
    s_shake_touch_ms = 0;
    s_shelf_key_mode=s_shelf_key_paint_pending=false;s_shelf_key_delta=s_shelf_key_pressed=0;
    book_shelf_covers_cancel(&s_shelf_covers);
    // 离页限时等待书架封面后台任务退出，防止残留的 /flash 封面读与目标页首刷并发关缓存。
    // Briefly quiesce shelf cover jobs on exit so residual /flash reads never overlap the next page's scan.
    (void)book_cover_jobs_quiesce(250);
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
    reader_indent_hold_cancel();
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
    if (s_view == IMPORT) {
        *rect = (EpdRect){36, 79, 58, 58};
        if (ui_rect_hit(*rect, x, y)) return 700;
        for (int i = 0; i < 4; ++i) {
            *rect = import_rect(i);
            if (ui_rect_hit(*rect, x, y)) return 701 + i;
        }
        int tab = ui_nav_hit(x, y);
        if (tab >= 0) { *rect = (EpdRect){tab * 171, UI_NAV_TOP, 171, UI_LOCK_HEIGHT - UI_NAV_TOP}; return 705 + tab; }
        return -1;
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
            for (int i = 0; i < 2; ++i) {
                *rect = reader_chapter_jump_rect(i);
                if (reader_chapter_jump_available(i) && ui_rect_hit(*rect, x, y)) return 210 + i;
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
    if(s_view==SHELF && !s_shelf_selecting)for(int action=2;action<4;++action){
        *rect=shelf_header_action_rect(action);
        if(ui_rect_hit(*rect,x,y))return 118+action;
    }
    if (s_view == SHELF) {
        for (int i = UI_PAGER_FIRST; i <= UI_PAGER_LAST; ++i) {
            *rect = i==UI_PAGER_PREVIOUS?shelf_page_arrow_rect(-1):i==UI_PAGER_NEXT?shelf_page_arrow_rect(1):ui_pager_rect(i);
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
        EpdRect r=ui_pager_rect(i);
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
    if(s_view==SHELF)for(int action=0;action<(s_shelf_selecting?2:4);++action){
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
    s_pressed_control = control;
    return control >= 0 ? paint_control(ctx, rect) : APP_REDRAW_NONE;
}

// 左右滑动始终可用；上下点按模式另外保留上下滑动。
// Horizontal swipes work in both tap modes; vertical mode also keeps vertical swipes.
// 从屏幕底部120px上滑呼出工具栏；其他面板保留自己的滑动，正文滑动仍按翻页模式解释。
// Open tools from the bottom 120px; other panels keep their own swipes and mid-body gestures retain turn semantics.
static bool reader_tools_swipe(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    if (s_view != READING || !s_text || s_reader_panel != READER_PANEL_NONE ||
        s_clear_confirm || s_landscape_notice_open || s_scan_pending || ctx->consumed || ev->type != UI_GESTURE_SWIPE_U ||
        ev->x0 >= READER_WIDTH || ev->y0 < READER_HEIGHT - 120 || ev->y0 >= READER_HEIGHT) return false;
    s_pressed_control = s_reader_slider = -1;
    s_reader_panel = READER_PANEL_TOOLS;
    s_reader_tools_toggle = true;
    s_stats_activity_ms = ctx->now_ms;
    ctx->user_activity = true;
    invalidate_prep();
    return true;
}
static int reader_swipe_direction(ui_gesture_type_t type, bool vertical) {
    int direction = 0;
    if (type == UI_GESTURE_SWIPE_L || (vertical && type == UI_GESTURE_SWIPE_U)) direction = 1;
    else if (type == UI_GESTURE_SWIPE_R || (vertical && type == UI_GESTURE_SWIPE_D)) direction = -1;
    if (direction && !vertical && app_settings_book_vertical()) direction = -direction;
    return direction;
}

// 标题样式面板：一次手势走一槽或两槽，落点始终对齐槽边界，卡片不会被切开。
// Heading-style sheet: one gesture moves one or two slots and always lands on a slot boundary, so no
// card is ever cut in half.
static app_redraw_t title_style_scroll_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev) {
    // 只接管视口内起手的纵向手势，头部返回区域独立处理。
    // Take over only vertical gestures starting inside the viewport; Back stays in the header.
    if (ev->y0 < TITLE_STYLE_VIEW_TOP || ev->y0 >= TITLE_STYLE_VIEW_BOTTOM) return APP_REDRAW_NONE;
    if (s_title_style_drag) {
        if (ev->type != UI_GESTURE_MOVE) s_title_style_drag = false;
        return APP_REDRAW_NONE;
    }
    int dy = (int)ev->y - ev->y0, dx = (int)ev->x - ev->x0;
    int distance = dy < 0 ? -dy : dy;
    if (ev->type == UI_GESTURE_MOVE) {
        int across = dx < 0 ? -dx : dx;
        if (distance < 108 || distance <= across) return APP_REDRAW_NONE;
    }
    int steps = distance < 320 ? 1 : 2;
    bool up = ev->type == UI_GESTURE_SWIPE_U || (ev->type == UI_GESTURE_MOVE && dy < 0);
    int content_height = (APP_BOOK_TITLE_STYLE_COUNT + 1) * TITLE_STYLE_CARD_PITCH;
    int max_scroll = content_height - TITLE_STYLE_VIEW_HEIGHT;
    int next = s_title_style_scroll + (up ? steps : -steps) * TITLE_STYLE_CARD_PITCH;
    if (next < 0) next = 0;
    if (next > max_scroll) next = max_scroll;
    if (ev->type == UI_GESTURE_MOVE) s_title_style_drag = true;
    if (next == s_title_style_scroll) return APP_REDRAW_NONE;
    s_title_style_scroll = next;
    render(ctx, ctx->fb);
    s_area = (EpdRect){0, TITLE_STYLE_VIEW_TOP, UI_LOCK_WIDTH, TITLE_STYLE_VIEW_HEIGHT};
    s_mode = MODE_GL16;
    return APP_REDRAW_AREA;
}


static void dictionary_cancel(void) {
    reader_dictionary_cancel();
    reader_selection_cancel(&s_dictionary_selection);
    s_dictionary_view = (ui_reader_dictionary_t){0};
    s_highlight_menu = (ui_reader_highlight_menu_t){0};
    s_highlight_active_id = 0;
    s_highlight_rehighlight_mode = false;
    s_highlight_existing_hold = false;
    s_dictionary_feedback_pending = false;
    s_dictionary_notice_until = 0;
    s_dictionary_history_count = 0;
}
static app_redraw_t dictionary_dismiss(void) {
    dictionary_cancel();
    invalidate_prep();
    return APP_REDRAW_PAGE;
}
static bool dictionary_long_drag(app_ctx_t *ctx) {
    (void)ctx;
    return s_view == READING && s_text && !s_toolbar && !s_clear_confirm && !s_landscape_notice_open;
}
static void dictionary_query(const char *query, book_dictionary_kind_t kind) {
    char saved[129]; copy_text(saved, sizeof(saved), query);
    memset(&s_dictionary_result, 0, sizeof(s_dictionary_result));
    copy_text(s_dictionary_result.query, sizeof(s_dictionary_result.query), saved);
    s_dictionary_result.kind = s_dictionary_view.kind = kind;
    s_dictionary_view.can_character = false;
    s_dictionary_view.next_offset = 0;
    s_dictionary_view.loading = reader_dictionary_start(kind, saved);
    if (!s_dictionary_view.loading) s_dictionary_result.status = BOOK_DICTIONARY_BUSY;
    s_dictionary_view.open = true; s_dictionary_view.offset = 0;
    s_dictionary_history_count = 0;
    s_dictionary_chapter = s_reader_session.position.chapter;
}
static void dictionary_update_next_page(void) {
    s_dictionary_view.next_offset = s_dictionary_history_count < sizeof(s_dictionary_history) / sizeof(s_dictionary_history[0])
        ? ui_reader_dictionary_next_page(&s_dictionary_result, s_dictionary_view.offset) : 0;
}
static EpdRect dictionary_union(EpdRect a, EpdRect b) {
    int right = a.x + a.width > b.x + b.width ? a.x + a.width : b.x + b.width;
    int bottom = a.y + a.height > b.y + b.height ? a.y + a.height : b.y + b.height;
    if (b.x < a.x) a.x = b.x;
    if (b.y < a.y) a.y = b.y;
    a.width = right - a.x; a.height = bottom - a.y; return a;
}
static bool dictionary_handle(const book_layout_glyph_t *g, size_t count, int x, int y, bool *first) {
    if (!g || !s_dictionary_selection.active) return false;
    size_t ends[] = {s_dictionary_selection.anchor, s_dictionary_selection.focus};
    for (int i = 0; i < 2; ++i) if (ends[i] < count) {
        const book_layout_glyph_t *p = &g[ends[i]];
        if (x >= p->x - 24 && x < p->x + p->width + 24 && y >= p->y - 24 && y < p->y + p->height + 30) { *first = i == 0; return true; }
    }
    return false;
}
static EpdRect highlight_selection_bounds(const book_layout_glyph_t *g, size_t count) {
    uint32_t start = 0, end = 0;
    if (!reader_selection_range(&s_dictionary_selection, g, count, &start, &end))
        return (EpdRect){READER_WIDTH / 2 - 40, READER_HEIGHT / 2 - 20, 80, 40};
    int x0 = READER_WIDTH, y0 = READER_HEIGHT, x1 = 0, y1 = 0;
    for (size_t i = 0; i < count; ++i) {
        if (g[i].start >= start && g[i].start < end) {
            if (g[i].x < x0) x0 = g[i].x;
            if (g[i].y < y0) y0 = g[i].y;
            if (g[i].x + g[i].width > x1) x1 = g[i].x + g[i].width;
            if (g[i].y + g[i].height > y1) y1 = g[i].y + g[i].height;
        }
    }
    if (x0 >= x1 || y0 >= y1) return (EpdRect){READER_WIDTH / 2 - 40, READER_HEIGHT / 2 - 20, 80, 40};
    return (EpdRect){x0, y0, x1 - x0, y1 - y0};
}
static void highlight_open_menu(ui_hl_menu_mode_t mode, const book_layout_glyph_t *g, size_t count) {
    bool has_note = false;
    if (s_highlight_active_id && s_highlights_loaded) {
        const book_highlight_entry_t *e = book_highlights_find_by_id(&s_highlights, s_highlight_active_id);
        has_note = e && e->note && e->note[0];
    }
    EpdRect bounds = highlight_selection_bounds(g, count);
    (void)ui_reader_highlight_menu_layout(&s_highlight_menu, mode, highlight_card_book(),
                                          s_dictionary_selection.dict_eligible, has_note,
                                          bounds, READER_WIDTH, READER_HEIGHT, 48);
}
static void highlight_open_dictionary(const book_layout_glyph_t *g, size_t count) {
    uint32_t start, end; int max_y = 0;
    if (reader_selection_range(&s_dictionary_selection, g, count, &start, &end))
        for (size_t i = 0; i < count; ++i)
            if (g[i].start >= start && g[i].start < end && g[i].y + g[i].height > max_y) max_y = g[i].y + g[i].height;
    s_dictionary_view.top = max_y >= READER_HEIGHT / 2 ? 0 : READER_HEIGHT - 584;
    char english[READER_SELECTION_BYTES + 1];
    book_dictionary_kind_t kind = reader_selection_english_key(s_dictionary_selection.query, english)
        ? BOOK_DICTIONARY_EN_ZH : BOOK_DICTIONARY_CHINESE;
    s_dictionary_character = 0;
    dictionary_query(s_dictionary_selection.query, kind);
}
static app_redraw_t dictionary_gesture(app_ctx_t *ctx, const ui_gesture_event_t *ev, bool *handled) {
    if (s_view != READING || !s_text) return APP_REDRAW_NONE;
    bool active = s_dictionary_selection.active;
    if (!active && (ev->type != UI_GESTURE_LONG_PRESS || s_toolbar || s_clear_confirm || s_landscape_notice_open)) return APP_REDRAW_NONE;
    *handled = true;
    size_t count = 0;
    const book_layout_glyph_t *g = book_layout_glyphs(s_reader_session.position.page, &count);
    if (active && (s_dictionary_selection.generation != book_layout_generation() ||
        s_dictionary_selection.page != s_reader_session.position.page || !g)) return dictionary_dismiss();
    const bool vertical = book_layout_vertical();
    if (ev->type == UI_GESTURE_CANCEL) {
        if (s_highlight_existing_hold) {
            s_highlight_existing_hold = false;
            return dictionary_dismiss();
        }
        if (!s_dictionary_selection.dragging) return APP_REDRAW_NONE;
        EpdRect old = ui_reader_dictionary_selection_ex(ctx->fb, &s_dictionary_selection, g, count, vertical);
        dictionary_cancel(); s_area = old; s_mode = MODE_DU; s_dictionary_feedback_pending = true;
        return APP_REDRAW_AREA;
    }
    if (active && (s_dictionary_view.open || s_highlight_menu.mode != UI_HL_MENU_NONE || s_highlight_rehighlight_mode) &&
        !s_dictionary_selection.dragging &&
        (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R ||
         ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D)) return dictionary_dismiss();
    if (ev->type == UI_GESTURE_PRESS && active && s_highlight_rehighlight_mode && !s_dictionary_selection.dragging) {
        bool first = false;
        if (dictionary_handle(g, count, ev->x0, ev->y0, &first)) {
            if (first) { size_t at = s_dictionary_selection.anchor; s_dictionary_selection.anchor = s_dictionary_selection.focus; s_dictionary_selection.focus = at; }
            s_dictionary_selection.dragging = true;
            s_dictionary_selection.extend_word = false;
            s_dictionary_feedback_ms = ctx->now_ms;
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_LONG_PRESS) {
        if (active && (s_dictionary_view.open || s_highlight_menu.mode != UI_HL_MENU_NONE || s_highlight_rehighlight_mode)) {
            bool first = false;
            if (!dictionary_handle(g, count, ev->x0, ev->y0, &first)) return APP_REDRAW_NONE;
            if (first) { size_t at = s_dictionary_selection.anchor; s_dictionary_selection.anchor = s_dictionary_selection.focus; s_dictionary_selection.focus = at; }
            reader_dictionary_cancel();
            s_dictionary_view.open = false;
            s_highlight_menu = (ui_reader_highlight_menu_t){0};
            s_dictionary_selection.dragging = true;
            s_dictionary_selection.extend_word = false;
            s_dictionary_feedback_ms = ctx->now_ms;
            // 当前接触只能区域绘制；先重绘原页，再恢复选区。/ Active contacts use area output; restore the base page and then its selection.
            render(ctx, ctx->fb); s_area = (EpdRect){0,0,READER_WIDTH,READER_HEIGHT};
            s_mode = MODE_DU; s_dictionary_feedback_pending = true; return APP_REDRAW_AREA;
        }
        lock_draw(); invalidate_prep(); unlock_draw();
        if (!g) {
            s_dictionary_notice_until = ctx->now_ms + 2400;
            render(ctx, ctx->fb); s_area = (EpdRect){208,150,268,68};
            s_mode = MODE_DU; s_dictionary_feedback_pending = true; return APP_REDRAW_AREA;
        }
        s_dictionary_notice_until = 0;
        // 长按命中已划线内容时，自动框选整条划线供重划、写注释或删除。
        // Holding an existing highlight selects the whole highlight for re-highlighting, notes or deletion.
        if (highlight_card_book() && s_highlights_loaded && s_highlights.count) {
            uint32_t hit_byte = 0;
            if (reader_selection_hit_byte(g, count, ev->x0, ev->y0, &hit_byte)) {
                const book_highlight_entry_t *ex = book_highlights_find_at(
                    &s_highlights, (uint16_t)s_reader_session.position.chapter, hit_byte);
                if (ex && reader_selection_select_range(&s_dictionary_selection, s_text, s_text_len, g, count,
                        s_reader_session.position.page, book_layout_generation(), ex->start_byte, ex->end_byte)) {
                    s_dictionary_chapter = s_reader_session.position.chapter;
                    s_highlight_active_id = ex->id;
                    s_highlight_existing_hold = true;
                    s_highlight_rehighlight_mode = false;
                    s_highlight_menu = (ui_reader_highlight_menu_t){0};
                    render(ctx, ctx->fb);
                    s_area = (EpdRect){0, 0, READER_WIDTH, READER_HEIGHT};
                    s_mode = MODE_DU; s_dictionary_feedback_pending = true;
                    return APP_REDRAW_AREA;
                }
            }
        }
        if (!reader_selection_begin(&s_dictionary_selection, s_text, s_text_len, g, count,
            s_reader_session.position.page, book_layout_generation(), ev->x0, ev->y0)) return APP_REDRAW_NONE;
        s_dictionary_chapter = s_reader_session.position.chapter;
        s_highlight_active_id = 0;
        s_highlight_rehighlight_mode = false;
        s_highlight_existing_hold = false;
        s_highlight_menu = (ui_reader_highlight_menu_t){0};
        s_dictionary_feedback_ms = ctx->now_ms;
        s_area = ui_reader_dictionary_selection_ex(ctx->fb, &s_dictionary_selection, g, count, vertical);
        s_mode = MODE_DU; s_dictionary_feedback_pending = true; return APP_REDRAW_AREA;
    }
    if (ev->type == UI_GESTURE_MOVE && s_dictionary_selection.dragging && ctx->now_ms - s_dictionary_feedback_ms >= 120) {
        reader_selection_t previous = s_dictionary_selection;
        if (!reader_selection_move(&s_dictionary_selection, s_text, s_text_len, g, count, ev->x, ev->y)) return APP_REDRAW_NONE;
        EpdRect old = ui_reader_dictionary_selection_ex(ctx->fb, &previous, g, count, vertical);
        EpdRect next = ui_reader_dictionary_selection_ex(ctx->fb, &s_dictionary_selection, g, count, vertical);
        s_area = dictionary_union(old, next); s_mode = MODE_DU; s_dictionary_feedback_pending = true;
        s_dictionary_feedback_ms = ctx->now_ms; return APP_REDRAW_AREA;
    }
    if (ev->type == UI_GESTURE_RELEASE && s_highlight_existing_hold) {
        s_highlight_existing_hold = false;
        highlight_open_menu(UI_HL_MENU_EXISTING, g, count);
        return APP_REDRAW_PAGE;
    }
    if (ev->type == UI_GESTURE_RELEASE && s_dictionary_selection.dragging) {
        (void)reader_selection_move(&s_dictionary_selection, s_text, s_text_len, g, count, ev->x, ev->y);
        s_dictionary_selection.dragging = false;
        if (s_highlight_active_id && highlight_card_book() && s_highlights_loaded) {
            uint32_t start = 0, end = 0, updated_id = 0;
            if (reader_selection_range(&s_dictionary_selection, g, count, &start, &end) &&
                book_highlights_update_range(&s_highlights, s_highlight_active_id, start, end,
                                             s_text, s_text_len, &updated_id) == ESP_OK &&
                book_highlight_store_save(&s_highlights) == ESP_OK) {
                s_highlight_active_id = updated_id;
                const book_highlight_entry_t *e = book_highlights_find_by_id(&s_highlights, updated_id);
                if (e) {
                    (void)reader_selection_select_range(&s_dictionary_selection, s_text, s_text_len, g, count,
                        s_reader_session.position.page, book_layout_generation(), e->start_byte, e->end_byte);
                }
                s_highlight_rehighlight_mode = false;
                highlight_open_menu(UI_HL_MENU_EXISTING, g, count);
                return APP_REDRAW_PAGE;
            }
            copy_text(s_reader_notice, sizeof(s_reader_notice), "更新划线失败，请检查 TF 卡");
            s_reader_notice_until = ctx->now_ms + 2200;
            return dictionary_dismiss();
        }
        if (highlight_card_book()) {
            highlight_open_menu(UI_HL_MENU_SELECT, g, count);
            return APP_REDRAW_PAGE;
        }
        if (s_dictionary_selection.dict_eligible) {
            highlight_open_dictionary(g, count);
            return APP_REDRAW_PAGE;
        }
        copy_text(s_reader_notice, sizeof(s_reader_notice), "选区超过查词长度上限");
        s_reader_notice_until = ctx->now_ms + 2200;
        return dictionary_dismiss();
    }
    if (ev->type == UI_GESTURE_TAP && s_highlight_menu.mode != UI_HL_MENU_NONE) {
        ui_hl_action_t action = ui_reader_highlight_menu_hit(&s_highlight_menu, ev->x0, ev->y0);
        if (action == UI_HL_ACTION_NONE) return dictionary_dismiss();
        if (action == UI_HL_ACTION_HIGHLIGHT) {
            if (!highlight_card_book()) return dictionary_dismiss();
            if (!s_highlights_loaded) highlights_snapshot_load();
            uint32_t start = 0, end = 0, new_id = 0;
            char ch_title[BOOK_HIGHLIGHT_CHAPTER_TITLE_MAX];
            highlight_chapter_title((uint16_t)s_reader_session.position.chapter, ch_title, sizeof(ch_title));
            if (reader_selection_range(&s_dictionary_selection, g, count, &start, &end) &&
                book_highlights_upsert(&s_highlights, (uint16_t)s_reader_session.position.chapter,
                                       start, end, highlight_now_timestamp(), ch_title,
                                       s_text, s_text_len, NULL, &new_id) == ESP_OK &&
                book_highlight_store_save(&s_highlights) == ESP_OK) {
                s_highlight_active_id = new_id;
                const book_highlight_entry_t *e = book_highlights_find_by_id(&s_highlights, new_id);
                if (e) {
                    (void)reader_selection_select_range(&s_dictionary_selection, s_text, s_text_len, g, count,
                        s_reader_session.position.page, book_layout_generation(), e->start_byte, e->end_byte);
                }
                highlight_open_menu(UI_HL_MENU_JUST_SAVED, g, count);
                return APP_REDRAW_PAGE;
            }
            copy_text(s_reader_notice, sizeof(s_reader_notice), "保存划线失败，请检查 TF 卡");
            s_reader_notice_until = ctx->now_ms + 2200;
            return dictionary_dismiss();
        }
        if (action == UI_HL_ACTION_DICTIONARY) {
            if (!s_dictionary_selection.dict_eligible) return APP_REDRAW_NONE;
            s_highlight_menu = (ui_reader_highlight_menu_t){0};
            highlight_open_dictionary(g, count);
            return APP_REDRAW_PAGE;
        }
        if (action == UI_HL_ACTION_NOTE) {
            uint32_t target_id = s_highlight_active_id;
            if (target_id && highlight_note_begin(target_id)) return APP_REDRAW_PAGE;
            return dictionary_dismiss();
        }
        if (action == UI_HL_ACTION_REHIGHLIGHT) {
            s_highlight_menu = (ui_reader_highlight_menu_t){0};
            s_highlight_rehighlight_mode = true;
            return APP_REDRAW_PAGE;
        }
        if (action == UI_HL_ACTION_DELETE) {
            if (s_highlight_active_id && s_highlights_loaded &&
                book_highlights_delete(&s_highlights, s_highlight_active_id)) {
                if (book_highlight_store_save(&s_highlights) != ESP_OK) {
                    copy_text(s_reader_notice, sizeof(s_reader_notice), "删除保存失败，请检查 TF 卡");
                    s_reader_notice_until = ctx->now_ms + 2200;
                }
            }
            return dictionary_dismiss();
        }
        return APP_REDRAW_NONE;
    }
    if (ev->type == UI_GESTURE_TAP && s_highlight_rehighlight_mode && !s_dictionary_selection.dragging) {
        return dictionary_dismiss();
    }
    if (ev->type == UI_GESTURE_TAP && s_dictionary_view.open) {
        ui_dictionary_action_t action = ui_reader_dictionary_action(&s_dictionary_view, ev->x0, ev->y0);
        if (action == UI_DICTIONARY_CLOSE) return dictionary_dismiss();
        if (action == UI_DICTIONARY_EN_ZH || action == UI_DICTIONARY_EN_EN) {
            book_dictionary_kind_t kind = action == UI_DICTIONARY_EN_ZH ? BOOK_DICTIONARY_EN_ZH : BOOK_DICTIONARY_EN_EN;
            if (kind == s_dictionary_view.kind) return APP_REDRAW_NONE;
            dictionary_query(s_dictionary_selection.query, kind);
        } else if (action == UI_DICTIONARY_PREV && s_dictionary_history_count) {
            s_dictionary_view.offset = s_dictionary_history[--s_dictionary_history_count];
            dictionary_update_next_page();
        } else if (action == UI_DICTIONARY_NEXT) {
            s_dictionary_history[s_dictionary_history_count++] = s_dictionary_view.offset;
            s_dictionary_view.offset = s_dictionary_view.next_offset;
            dictionary_update_next_page();
        } else if (action == UI_DICTIONARY_CHARACTER) {
            char one[READER_SELECTION_BYTES + 1];
            s_dictionary_character = reader_selection_character(s_dictionary_selection.query, s_dictionary_character, one);
            if (!one[0]) return APP_REDRAW_NONE;
            dictionary_query(one, BOOK_DICTIONARY_CHINESE);
        } else return APP_REDRAW_NONE;
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
}
static app_redraw_t dictionary_tick(app_ctx_t *ctx) {
    // 调整端点时只做跟手输出；取消并抬手后再归一，不把整页刷新塞进拖动中。
    // Endpoint drags use live output; normalize a cancelled drag after release, outside the active contact.
    if (s_view == READING && s_dictionary_presented && !s_dictionary_view.open &&
        s_highlight_menu.mode == UI_HL_MENU_NONE && !s_dictionary_selection.dragging &&
        !s_highlight_existing_hold && !s_highlight_rehighlight_mode &&
        (!ctx->touch || !ctx->touch->touched))
        return APP_REDRAW_PAGE;
    if (s_dictionary_notice_until && ctx->now_ms >= s_dictionary_notice_until &&
        (!ctx->touch || !ctx->touch->touched)) {
        s_dictionary_notice_until = 0;
        return APP_REDRAW_PAGE;
    }
    if (!s_dictionary_selection.active) return APP_REDRAW_NONE;
    if (s_view != READING || !s_text || s_dictionary_chapter != s_reader_session.position.chapter ||
        s_dictionary_selection.generation != book_layout_generation() ||
        s_dictionary_selection.page != s_reader_session.position.page || usb_storage_active() ||
        strcmp(s_font_path, ttf_font_path()) || s_font_layout_key != ttf_font_layout_key()) return dictionary_dismiss();
    if (s_dictionary_view.loading && (!ctx->touch || !ctx->touch->touched) &&
        reader_dictionary_poll(&s_dictionary_result)) {
        s_dictionary_view.loading = false;
        s_dictionary_view.can_character = s_dictionary_view.kind == BOOK_DICTIONARY_CHINESE &&
            (s_dictionary_result.status == BOOK_DICTIONARY_OK || s_dictionary_result.status == BOOK_DICTIONARY_NOT_FOUND);
        dictionary_update_next_page();
        return APP_REDRAW_PAGE;
    }
    return APP_REDRAW_NONE;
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
            s_shake_touch_ms = ctx->now_ms;
            return redraw;
        }
    }
    if (s_open_error[0]) return open_error_gesture(ev);
    if (s_view == READING && s_landscape_notice_open) return reader_landscape_notice_gesture(ctx, ev);
    if (ev->type == UI_GESTURE_PRESS || ev->type == UI_GESTURE_TAP) cancel_auto_resume();
    bool dictionary_handled = false;
    app_redraw_t dictionary = dictionary_gesture(ctx, ev, &dictionary_handled);
    if (dictionary_handled) return dictionary;
    if (s_view == CATEGORIES) return category_gesture(ctx, ev);
    if(s_view==SHELF && s_shelf_selecting) {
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
            s_title_style_drag = false;
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_CANCEL) { s_title_style_drag = false; return APP_REDRAW_NONE; }
        if (ev->type == UI_GESTURE_MOVE || ev->type == UI_GESTURE_SWIPE_U ||
            ev->type == UI_GESTURE_SWIPE_D)
            return title_style_scroll_gesture(ctx, ev);
    }
    if (s_view == READING && s_reader_panel == READER_PANEL_KEY_SETTINGS) {
        // 单屏不滚动，滑动不能打开动作选择器。/ Fixed sheet: swipes must not open a picker.
        if (ev->type != UI_GESTURE_TAP) { s_pressed_control = -1; return APP_REDRAW_NONE; }
    }
    if (s_view == READING && s_reader_panel == READER_PANEL_TYPOGRAPHY_PRESETS) {
        if (ev->type == UI_GESTURE_PRESS) {
            s_pressed_control = -1;
            if (s_preset_modal == UI_PRESET_MODAL_NONE) {
                const ui_reader_presets_view_t view = reader_presets_build_view();
                const ui_preset_hit_t hit = ui_reader_presets_hit_test(&view, ev->x0, ev->y0);
                if (hit.kind == UI_PRESET_HIT_CARD_MORE) {
                    s_preset_pressed_more = hit.slot;
                    return reader_presets_paint_more_feedback(ctx, hit.slot, true);
                }
            }
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_LONG_PRESS) {
            const int prev_more = s_preset_pressed_more;
            s_preset_pressed_more = -1;
            const ui_reader_presets_view_t view = reader_presets_build_view();
            const int slot = ui_reader_presets_long_press_slot(&view, ev->x0, ev->y0);
            if (slot >= 0) {
                s_preset_modal = UI_PRESET_MODAL_ACTIONS;
                s_preset_modal_slot = slot;
                return reader_presets_sheet_redraw();
            }
            return prev_more >= 0 ? reader_presets_paint_more_feedback(ctx, prev_more, false) : APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_TAP) {
            const int prev_more = s_preset_pressed_more;
            s_preset_pressed_more = -1;
            app_redraw_t res = reader_presets_action(ctx, ev->x0, ev->y0);
            if (res == APP_REDRAW_NONE && prev_more >= 0) {
                return reader_presets_paint_more_feedback(ctx, prev_more, false);
            }
            return res;
        }
        s_pressed_control = -1;
        if (ev->type != UI_GESTURE_MOVE && s_preset_pressed_more >= 0) {
            const int prev_more = s_preset_pressed_more;
            s_preset_pressed_more = -1;
            return reader_presets_paint_more_feedback(ctx, prev_more, false);
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == READING && (s_reader_panel == READER_PANEL_CHROME_SETTINGS ||
                              s_reader_panel == READER_PANEL_CHROME_PICKER)) {
        // TAP 留给命中测试，这里只处理列表滚动。/ Keep taps for hit testing; handle list scrolling here.
        if (ev->type == UI_GESTURE_PRESS) {
            s_pressed_control = -1;
            s_chrome_drag = s_chrome_pick_drag = false;
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_CANCEL) {
            s_chrome_drag = s_chrome_pick_drag = false;
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_MOVE || ev->type == UI_GESTURE_SWIPE_U ||
            ev->type == UI_GESTURE_SWIPE_D) {
            if (s_reader_panel == READER_PANEL_CHROME_SETTINGS)
                return chrome_list_scroll(ctx, ev, CHROME_ROW_TOP, CHROME_ROW_VIEW_HEIGHT,
                                          CHROME_ROW_PITCH, CHROME_ROW_MAX_SCROLL,
                                          &s_chrome_scroll, &s_chrome_drag);
            return chrome_list_scroll(ctx, ev, CHROME_PICK_TOP, CHROME_PICK_VIEW_HEIGHT,
                                      CHROME_PICK_PITCH, CHROME_PICK_MAX_SCROLL,
                                      &s_chrome_pick_scroll, &s_chrome_pick_drag);
        }
    }
    if (reader_tools_swipe(ctx, ev)) return APP_REDRAW_PAGE;
    bool input_feedback = false;
    if (s_view == SEARCH || s_view == EDIT || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME) {
        if (ev->type == UI_GESTURE_PRESS) {
            if (ui_keyboard_press(ev->x0, ev->y0, 560, ctx->now_ms))
                return s_view == HIGHLIGHT_NOTE ? highlight_note_paint(ctx, false)
                     : s_view == PRESET_RENAME ? preset_rename_paint(ctx, false)
                     : editor_paint(ctx, false);
            return APP_REDRAW_NONE;
        }
        input_feedback = ev->type != UI_GESTURE_LONG_PRESS && ui_keyboard_release();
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
                s_toc_jump_percent = book_toc_jump_percent(ev->x0);
                toc_jump_update_preview();
                render(ctx, ctx->fb);
                s_area = (EpdRect){44, 356, 596, 572};
                s_mode = MODE_GL16;
                return APP_REDRAW_AREA;
            }
            if (s_toc_jump_drag && ev->type == UI_GESTURE_MOVE) {
                int next = book_toc_jump_percent(ev->x);
                if (next == s_toc_jump_percent) return APP_REDRAW_NONE;
                s_toc_jump_percent = next;
                toc_jump_update_preview();
                render(ctx, ctx->fb);
                s_area = (EpdRect){44, 356, 596, 572};
                s_mode = MODE_GL16;
                return APP_REDRAW_AREA;
            }
            if (s_toc_jump_drag && ev->type != UI_GESTURE_PRESS) {
                s_toc_jump_drag = false;
                if (ev->type == UI_GESTURE_CANCEL) return APP_REDRAW_NONE;
                s_toc_jump_percent = book_toc_jump_percent(ev->x);
                toc_jump_update_preview();
                render(ctx, ctx->fb);
                s_area = (EpdRect){44, 356, 596, 572};
                s_mode = MODE_GL16;
                return APP_REDRAW_AREA;
            }
            if (ev->type == UI_GESTURE_TAP) return action_at(ctx, ev->x0, ev->y0);
            return APP_REDRAW_NONE;
        }
        if (ev->type == UI_GESTURE_TAP) {
            int start = book_toc_hit(ev->x0, ev->y0, ctx->leaf, book_navigation_count());
            int end = book_toc_hit(ev->x, ev->y, ctx->leaf, book_navigation_count());
            if (start != -1 && start == end) return action_at(ctx, ev->x0, ev->y0);
        }
        if (ev->type == UI_GESTURE_SWIPE_U || ev->type == UI_GESTURE_SWIPE_D) {
            int next = ctx->leaf + (ev->type == UI_GESTURE_SWIPE_U ? 1 : -1);
            if (next >= 0 && next < leaves()) { ctx->leaf = next; return APP_REDRAW_PAGE; }
        }
        return APP_REDRAW_NONE;
    }
    if (s_view == EDIT) {
        if (ev->type == UI_GESTURE_TAP) return editor_action(ctx, ev->x0, ev->y0);
        if (ev->type == UI_GESTURE_SWIPE_L || ev->type == UI_GESTURE_SWIPE_R)
            return (ui_keyboard_page(ev->type == UI_GESTURE_SWIPE_L ? 1 : -1) || input_feedback) ? editor_paint(ctx, false) : APP_REDRAW_NONE;
        return input_feedback ? editor_paint(ctx, false) : APP_REDRAW_NONE;
    }
    if (s_view == SHELF && ev->type == UI_GESTURE_TAP && ui_nav_hit(ev->x0, ev->y0) >= 0) {
        ui_nav_request(ctx, ui_nav_hit(ev->x0, ev->y0));
        return APP_REDRAW_NONE;
    }
    if (s_view == READING && ev->type != UI_GESTURE_PRESS) s_stats_activity_ms = ctx->now_ms;
    // 触摸全程压制晃动翻页，抬手后留一个短窗口吸收点按与翻页回弹。
    // Suppress shake turns throughout touch; keep a short post-release window to absorb taps and turn rebounds.
    if (s_view == READING) s_shake_touch_ms = ctx->now_ms;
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
        int count = ttf_font_count();
        int pages = count > 0 ? (count + BOOK_FONT_PAGE - 1) / BOOK_FONT_PAGE : 1;
        if (ev->type == UI_GESTURE_SWIPE_U && s_font_page + 1 < pages) ++s_font_page;
        else if (ev->type == UI_GESTURE_SWIPE_D && s_font_page > 0) --s_font_page;
        else return APP_REDRAW_NONE;
        s_font_picker_page_pending = true;
        return APP_REDRAW_AREA;
    }
    EpdRect start_rect = {0}, end_rect = {0};
    int start = control_at(ctx, ev->x0, ev->y0, &start_rect);
    int end = control_at(ctx, ev->x, ev->y, &end_rect);
    if (ev->type == UI_GESTURE_PRESS) return press_control(ctx, start, start_rect);
    bool decorated = s_pressed_control >= 0;
    s_pressed_control = -1;
    if (ev->type == UI_GESTURE_LONG_PRESS && start == end) {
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
                !ui_rect_hit(reader_chapter_bar_rect(), ev->x0, ev->y0))) &&
            book_reader_tap_x(body_rect(), READER_WIDTH, ev->x0,
                app_settings_reader_tap_mode() == APP_READER_TAP_GRID ?
                    book_reader_grid_tap_y_in_area(body_rect(), reader_area(), ev->y0) : ev->y0) >= 0) {
            int direction = reader_swipe_direction(ev->type, app_settings_reader_vertical_turn());
            if (direction) { ctx->user_activity = true; return turn_page(ctx, direction); }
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
    s_reader_panel = s_reader_panel == READER_PANEL_TOOLS ? READER_PANEL_NONE : READER_PANEL_TOOLS;
    if (pure) s_reader_tools_toggle = true;
}
static app_redraw_t reader_key_action(app_ctx_t *ctx, app_reader_key_action_t action) {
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
    if (s_view == SEARCH) { search_finish(ctx, false); return APP_REDRAW_PAGE; }
    if (s_batch_confirm) { s_batch_confirm = false; return APP_REDRAW_PAGE; }
    if (s_view == MANAGE || s_view == BULK || s_view == IMPORT) {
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
        if (key == UI_KEY_2) s_toc_jump_open = s_toc_jump_drag = false;
        else if (key == UI_KEY_1 || key == UI_KEY_3) {
            s_toc_jump_percent += key == UI_KEY_1 ? -5 : 5;
            if (s_toc_jump_percent < 0) s_toc_jump_percent = 0;
            if (s_toc_jump_percent > 100) s_toc_jump_percent = 100;
            toc_jump_update_preview();
        }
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
    int next = ctx->leaf + dir;
    if (next < 0 || next >= leaves()) return APP_REDRAW_NONE;
    ctx->leaf = next;
    return APP_REDRAW_PAGE;
}
bool app_book_power_short_turns_page(void) {
    return s_view == READING && s_text && !s_clear_confirm && !s_landscape_notice_open &&
        !s_dictionary_selection.active && app_settings_reader_power_turn();
}

static app_redraw_t on_power_short(app_ctx_t* ctx) {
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
    if (s_dictionary_selection.active) return dictionary_dismiss();
    reader_indent_hold_cancel();
    if (key != UI_KEY_2) return APP_REDRAW_NONE;
    if (s_view == TOC && s_toc_jump_open) {
        s_toc_jump_open = s_toc_jump_drag = false;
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
    if (action == APP_READER_KEY_PREV || action == APP_READER_KEY_NEXT) {
        const int dir = action == APP_READER_KEY_PREV ? -1 : 1;
        if (s_view == SHELF) return shelf_turn_page(ctx, dir);
        if (s_view != READING || s_scan_pending || s_clear_confirm || s_landscape_notice_open)
            return APP_REDRAW_NONE;
        if (s_dictionary_selection.active) return dictionary_dismiss();
        s_stats_activity_ms = ctx->now_ms;
        return turn_page(ctx, dir);
    }
    if (s_view != READING) return APP_REDRAW_NONE;
    if (action == APP_READER_KEY_BACK) return reader_key_action(ctx, APP_READER_KEY_BACK);
    if (action == APP_READER_KEY_FRONTLIGHT) return reader_key_action(ctx, APP_READER_KEY_FRONTLIGHT);
    if (action == APP_READER_KEY_REFRESH) {
        if (s_scan_pending || s_clear_confirm || s_landscape_notice_open) return APP_REDRAW_NONE;
        return reader_key_action(ctx, APP_READER_KEY_REFRESH);
    }
    return APP_REDRAW_NONE;
}
// 音量键翻页只取按下沿，一次按下翻一页；关闭触摸时阅读弹层仍响应，书架不响应。
// Volume-key turns: the side keys read low when pressed; only the press edge counts, one turn per
// press; locked reader panels retain turns while the shelf stays inert.
#define READER_VOLUME_POLL_MS 30
static app_redraw_t reader_volume_tick(app_ctx_t* ctx) {
    static int64_t s_poll_ms;
    static uint8_t s_last_keys = 0xff;
    bool locked_reader = s_view == READING && app_settings_reader_touch_disabled() && !s_landscape_notice_open;
    if (!app_settings_reader_volume_turn() || (!locked_reader && !app_book_reader_body_visible() && !s_dictionary_selection.active)) {
        s_last_keys = 0xff;
        return APP_REDRAW_NONE;
    }
    if (ctx->now_ms - s_poll_ms < READER_VOLUME_POLL_MS) return APP_REDRAW_NONE;
    s_poll_ms = ctx->now_ms;
    uint8_t keys = 0;
    if (board_read_volume_keys(&keys) != ESP_OK) {
        s_last_keys = 0xff;
        return APP_REDRAW_NONE;
    }
    uint8_t edges = (uint8_t)(keys & ~s_last_keys);
    s_last_keys = keys;
    if (!edges) return APP_REDRAW_NONE;
    s_stats_activity_ms = ctx->now_ms;
    int dir = (edges & BOARD_VOLUME_UP) ? -1 : 1;
    if (app_settings_reader_volume_reverse()) dir = -dir;
    return turn_page(ctx, dir);
}
bool app_book_reader_keys_active(void) { return s_view == READING; }

app_redraw_t app_book_key_gesture(app_ctx_t *ctx, unsigned key, app_key_gesture_t gesture) {
    if (!app_book_reader_keys_active() || s_open_error[0]) return APP_REDRAW_NONE;
    const app_reader_key_action_t action = app_settings_key_binding(key, gesture);
    ctx->user_activity = true;
    s_stats_activity_ms = ctx->now_ms;
    if (action == APP_READER_KEY_TOUCH) return reader_toggle_touch(ctx);
    if (action == APP_READER_KEY_SCREENSHOT) {
        (void)app_screenshot_capture(ctx);
        return APP_REDRAW_NONE;
    }
    if (key != APP_KEY_UP && gesture == APP_KEY_SINGLE) return on_key(ctx, key);
    if (s_scan_pending || s_clear_confirm) return APP_REDRAW_NONE;
    if (s_landscape_notice_open) return APP_REDRAW_NONE;
    if (key == APP_KEY_UP && !app_settings_reader_touch_disabled() && !app_book_reader_body_visible() &&
        !s_dictionary_selection.active && action != APP_READER_KEY_BACK && action != APP_READER_KEY_HOME &&
        action != APP_READER_KEY_REFRESH && action != APP_READER_KEY_FRONTLIGHT) return APP_REDRAW_NONE;
    if (action == APP_READER_KEY_NONE) return APP_REDRAW_NONE;
    reader_indent_hold_cancel();
    return reader_key_action(ctx, action);
}
// 屏轴映射：基准为倒置竖屏，整机 X（board_accel_to_device 已转换）为屏幕短边横轴，
// Y 为长边、Z 出屏。sx 符号已按真机校准（2026-10-31）：整机 x 与屏幕右向相反，取负号，
// 右晃为下一页；若换装或面板方向变更需重新校准。
// Screen-axis mapping: the baseline is inverted portrait; device X (already converted by
// board_accel_to_device) is the screen's short-edge horizontal axis, Y the long edge and Z out
// of the screen. The sx sign is device-calibrated (2026-10-31): device x opposes the screen's
// rightward direction, so it is negated to make a right shake turn forward. Recalibrate if the
// board mounting changes. Reading rotation then remaps both screen axes.
static void reader_shake_screen_axes(const sc7a20h_sample_t* sample, int* sx, int* sy, int* sz) {
    *sx = -sample->x_mg;
    *sy = sample->y_mg;
    *sz = sample->z_mg;
    const int x = *sx, y = *sy;
    switch (display_orientation_get()) {
        case DISPLAY_ORIENTATION_RIGHT: *sx = y; *sy = -x; break;
        case DISPLAY_ORIENTATION_INVERTED: *sx = -x; *sy = -y; break;
        case DISPLAY_ORIENTATION_LEFT: *sx = -y; *sy = x; break;
        default: break;
    }
}
// 晃动翻页：阅读正文横晃一次翻一页，判定在 book_policy.h；触摸 600ms 内与回弹由门槛屏蔽。
// 传感器只在正文可见时上电（25Hz HR 约 10µA），离页、锁屏与重排窗口自动断电；浅睡会被
// 拿起唤醒重配，醒来靠 pending 重放本配置。
// Shake turns: one horizontal shake turns one page in the reader body; the book_policy gate
// rejects the 600ms touch window and rebounds. The sensor powers up only while the body is
// visible (25Hz HR, ~10uA) and sleeps on exit, lock or panel windows; light sleep may leave the
// pickup-wake config behind, so the pending flag replays ours after wake.
// 轮询周期必须不小于传感器出数周期（25Hz 即 40ms）：30ms 会把同一样本读两次，重复样本的
// jerk=0 会被策略当作静止而打开重力跟踪，基准在甩动中途被拖走，门槛从此无法重臂。
// The poll period must not go below the sensor's output period (40ms at 25Hz): polling faster
// feeds the gate the same sample twice, whose zero jerk reads as rest and opens gravity
// tracking mid-swing, dragging the baseline away until nothing re-arms.
#define READER_SHAKE_POLL_MS 50
#define READER_SHAKE_TOUCH_QUIET_MS 600
#define READER_SHAKE_CFG_BACKOFF_MS 2000
static const sc7a20h_sensor_config_t READER_SHAKE_SENSOR_CONFIG = {
    .odr = SC7A20H_ODR_25, .fs = SC7A20H_FS_2G, .mode = SC7A20H_MODE_HR,
    .osr = SC7A20H_OSR_OFF, .dlpf = SC7A20H_DLPF_OFF, .hpf = SC7A20H_HPF_OFF,
    .axis_mask = SC7A20H_AXIS_XYZ,
};
static app_redraw_t reader_shake_tick(app_ctx_t* ctx) {
    static int64_t s_poll_ms, s_cfg_fail_ms, s_sleep_retry_ms;
    if (ctx->touch && ctx->touch->touched) s_shake_touch_ms = ctx->now_ms;
    const bool active = (app_settings_reader_shake_turn() || s_orientation.automatic) &&
                        (app_book_reader_body_visible() || (s_view == READING && s_text && s_dictionary_view.open)) &&
                        ctx->acc != NULL;
    if (!active) {
        reader_orientation_cancel(&s_orientation);
        if (s_shake_sensor_on && ctx->acc && ctx->now_ms >= s_sleep_retry_ms) {
            board_sensor_sleep(ctx->acc);
            s_shake_sensor_on = sc7a20h_powered(ctx->acc);
            s_sleep_retry_ms = s_shake_sensor_on ? ctx->now_ms + READER_SHAKE_CFG_BACKOFF_MS : 0;
            s_shake_cfg_pending = true;
        }
        return APP_REDRAW_NONE;
    }
    s_sleep_retry_ms = 0;
    if (ctx->now_ms - s_poll_ms < READER_SHAKE_POLL_MS) return APP_REDRAW_NONE;
    s_poll_ms = ctx->now_ms;
    if (!sc7a20h_powered(ctx->acc) || s_shake_cfg_pending) {
        if (ctx->now_ms - s_cfg_fail_ms < READER_SHAKE_CFG_BACKOFF_MS) return APP_REDRAW_NONE;
        // apply_config 本身会置起供电；失败退避 2s 再试，不给坏总线刷 I2C。
        // apply_config powers the sensor up itself; back off 2s on failure instead of
        // hammering a broken bus.
        if (sc7a20h_apply_config(ctx->acc, &READER_SHAKE_SENSOR_CONFIG) != ESP_OK) {
            s_cfg_fail_ms = ctx->now_ms;
            return APP_REDRAW_NONE;
        }
        s_shake_cfg_pending = false;
        s_shake_sensor_on = true;
    }
    sc7a20h_sample_t sample;
    if (board_accel_read(ctx->acc, &sample) != ESP_OK) {
        reader_orientation_cancel(&s_orientation);
        return APP_REDRAW_NONE;
    }
    display_orientation_t next;
    if (s_orientation.automatic && ctx->now_ms >= s_orientation_retry_ms &&
        reader_orientation_feed(&s_orientation, sample.x_mg, sample.y_mg, sample.z_mg,
            ctx->now_ms - s_shake_touch_ms < READER_SHAKE_TOUCH_QUIET_MS || s_dictionary_view.open,
            ctx->now_ms, &next)) {
        s_shake_gate = (book_shake_gate_t){0};
        if (reader_orientation_apply(next)) {
            s_orientation.locked = s_text ? next : DISPLAY_ORIENTATION_PORTRAIT;
            s_stats_activity_ms = ctx->now_ms;
            return APP_REDRAW_FULL;
        }
        return APP_REDRAW_NONE;
    }
    // 候选换向期间不把转动解释为晃动翻页。/ Never interpret an in-progress orientation change as a shake turn.
    if (!app_settings_reader_shake_turn() || s_orientation.candidate) {
        s_shake_gate = (book_shake_gate_t){0};
        return APP_REDRAW_NONE;
    }
    int sx, sy, sz;
    reader_shake_screen_axes(&sample, &sx, &sy, &sz);
    int dir = book_shake_feed(&s_shake_gate, sx, sy, sz,
                              ctx->now_ms - s_shake_touch_ms < READER_SHAKE_TOUCH_QUIET_MS,
                              ctx->now_ms);
    if (!dir) return APP_REDRAW_NONE;
    s_stats_activity_ms = ctx->now_ms;
    return turn_page(ctx, dir);
}
// 读取状态跟书走，不在 tick 之间保存行号；翻页或重排时重新取可见条目。
// Stage results on books, not row numbers between ticks: paging or sorting changes the visible slice.
static app_redraw_t shelf_author_tick(app_ctx_t *ctx) {
    const book_shelf_layout_t layout = shelf_layout();
    if (layout == BOOK_SHELF_LAYOUT_GRID || s_scan_pending || s_pressed_control >= 0 || book_shelf_categories_menu_is_open(&s_shelf_categories) ||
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
// 目录借用不把同一个字体当作新布局；故障恢复则强制更新题头和分页，哪怕快速签名相同。
// A directory borrow does not change an identical layout; recovery refreshes heading and pagination even if the layout key matches.
static bool reader_sync_font_layout(bool force) {
    if (s_view != READING || !s_text || (!force && !strcmp(s_font_path, ttf_font_path()) &&
        s_font_layout_key == ttf_font_layout_key())) return false;
    const size_t anchor = reader_page_offset(s_reader_session.position.page);
    dictionary_cancel();
    save_progress();
    lock_draw();
    invalidate_prep();
    refresh_chapter_lead();
    const bool ok = reader_reflow_build();
    if (ok) {
        s_jump_page = s_reader_session.position.page = book_layout_page_for_offset(anchor);
        s_jump_offset = anchor;
        copy_text(s_font_path, sizeof(s_font_path), ttf_font_path());
        s_font_layout_key = ttf_font_layout_key();
    }
    unlock_draw();
    if (ok) reader_excerpt_reposition();
    else { free_book(); s_view = SHELF; copy_text(s_message, sizeof(s_message), "字体重排失败，请重新打开图书"); }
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
    if (s_view == CATEGORIES) return category_tick(ctx);
    app_redraw_t indent=reader_indent_hold_tick(ctx);
    if(indent!=APP_REDRAW_NONE)return indent;
    app_redraw_t keys=shelf_key_tick(ctx);
    if(keys!=APP_REDRAW_NONE || ctx->request_app)return keys;
    // 字体开关留下的重排在这里做：触摸回调的栈太深，一章排下来会把主任务栈顶穿（实测溢出过）。
    // The font switch's re-typeset happens here: the touch callback runs too deep, and laying out a
    // chapter from there overran the main task stack (measured).
    if (s_fonts_reload_pending) {
        s_fonts_reload_pending = false;
        if (s_text && book_kind() == BOOK_KIND_EPUB)
            (void)load_chapter(ctx, s_reader_session.position.chapter, book_layout_page_start_offset(s_reader_session.position.page), false);
        return APP_REDRAW_PAGE;
    }
    if (s_preset_apply_pending >= 0) {
        const int slot = s_preset_apply_pending;
        s_preset_apply_pending = -1;
        return apply_reader_preset_now(ctx, slot);
    }
    TD_TIME("ticket", track_ticket_stats(ctx));
    if (s_view == SEARCH || s_view == EDIT || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME) {
        if (ctx->consumed) return APP_REDRAW_NONE;
        bool held = !ctx->released && ctx->touch && ctx->touch->touched && ctx->touch->count == 1;
        if (ui_keyboard_hold_tick(held, ctx->touch ? ctx->touch->x : 0,
            ctx->touch ? ctx->touch->y : 0, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return s_view == HIGHLIGHT_NOTE ? highlight_note_paint(ctx, false)
                 : s_view == PRESET_RENAME ? preset_rename_paint(ctx, false)
                 : editor_paint(ctx, false);
        if (ui_keyboard_idle_tick(ctx->touch && ctx->touch->touched, ctx->now_ms) == UI_KEYBOARD_CHANGED)
            return s_view == HIGHLIGHT_NOTE ? highlight_note_paint(ctx, false)
                 : s_view == PRESET_RENAME ? preset_rename_paint(ctx, false)
                 : editor_paint(ctx, false);
        return APP_REDRAW_NONE;
    }
    if (ctx->consumed) return APP_REDRAW_NONE;
    app_redraw_t volume = reader_volume_tick(ctx);
    if (volume != APP_REDRAW_NONE) return volume;
    app_redraw_t shake = reader_shake_tick(ctx);
    if (shake != APP_REDRAW_NONE) return shake;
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
                (void)bookmark_migrate_card_nvs();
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
            render(ctx, ctx->fb);
            s_area = area;
            s_mode = s_view == SHELF && app_settings_main_fast_refresh() ? MODE_DU : MODE_GL16;
            s_shelf_feedback_pending = s_view == SHELF;
            s_cover_batch_present_pending = true;
            book_shelf_covers_presenting(&s_shelf_covers, changed);
            return APP_REDRAW_AREA;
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
    if (s_view == OPENING) return;
    dictionary_cancel();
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
    s_shake_cfg_pending = true;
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
        if (book_progress_set_last_path(s_reader_session.book.path) == ESP_OK) {
            pending_progress_t* pending = pending_find(s_reader_session.book.path);
            if (pending && !pending->dirty && pending->progress_saved) {
                pending->persisted_revision = book_progress_revision();
            }
        }
    }
    flush_ticket_stats();
    (void)app_reading_journal_flush();
    book_ticket_set_live(NULL);
}
static display_rect_t area_hint(app_ctx_t* ctx) { (void)ctx; return display_rect_from_epd(s_area); }
static bool main_page_visible(app_ctx_t* ctx) {
    (void)ctx;
    return s_view == SHELF && !s_shelf_selecting && !s_clear_confirm && !s_batch_confirm && !s_open_error[0];
}

static app_horizontal_zone_t book_horizontal_zone(app_ctx_t *ctx, int x, int y) {
    if (s_view == OPENING || s_open_error[0] || s_clear_confirm || s_batch_confirm ||
        (s_view == TOC && s_toc_jump_open) ||
        (s_view == READING && s_landscape_notice_open) ||
        (s_view == READING && s_reader_panel == READER_PANEL_TOOLS && ui_rect_hit(reader_chapter_bar_rect(), x, y)) ||
        (s_view == SHELF && book_shelf_categories_menu_is_open(&s_shelf_categories))) return APP_HORIZONTAL_BLOCK;
    if (s_view == SHELF) {
        int rows = shelf_rows();
        for (int i = 0; i < rows && ctx->leaf * rows + i < s_visible_count; ++i)
            if (ui_rect_hit(row_rect(i), x, y)) return APP_HORIZONTAL_LOCAL;
    }
    if (s_view == SEARCH || s_view == EDIT || s_view == HIGHLIGHT_NOTE || s_view == PRESET_RENAME || (s_view == CATEGORIES && s_category_ui.screen == CATEGORY_EDIT))
        return ui_keyboard_contains(x, y, 560) ? APP_HORIZONTAL_LOCAL : APP_HORIZONTAL_BLOCK;
    if (s_view == READING && s_reader_panel == READER_PANEL_BACKGROUND)
        return ui_reader_bg_sheet_zone(x, y);
    if (s_view == READING && s_reader_panel == READER_PANEL_REFRESH_SETTINGS && y >= reading_settings_top())
        return APP_HORIZONTAL_TABS;
    return APP_HORIZONTAL_DEFAULT;
}
static app_redraw_t reader_step_tab(app_ctx_t *ctx, int delta) {
    (void)ctx;
    return s_reader_panel == READER_PANEL_REFRESH_SETTINGS ? select_settings_group((int)s_reader_settings_group + delta) : APP_REDRAW_NONE;
}
static app_back_result_t book_edge_back(app_ctx_t *ctx) {
    if (s_view == OPENING) return (app_back_result_t){reader_open_cancel(ctx), true};
    cancel_auto_resume(); reader_indent_hold_cancel();
    if (s_open_error[0]) return (app_back_result_t){dismiss_open_error(), true};
    if (s_view == READING && s_landscape_notice_open)
        return (app_back_result_t){reader_landscape_notice_dismiss(ctx, false), true};
    if (s_dictionary_selection.active) return (app_back_result_t){dictionary_dismiss(), true};
    if (s_clear_confirm) { s_clear_confirm = false; return (app_back_result_t){APP_REDRAW_PAGE, true}; }
    if (s_batch_confirm) { s_batch_confirm = false; return (app_back_result_t){APP_REDRAW_PAGE, true}; }
    if (s_view == SHELF) {
        if (book_shelf_categories_menu_is_open(&s_shelf_categories)) book_shelf_categories_menu_close(&s_shelf_categories);
        else if (s_shelf_selecting) { s_shelf_selecting = false; clear_selection(); }
        else return (app_back_result_t){APP_REDRAW_NONE, false};
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_view == TOC) {
        if (s_toc_jump_open) s_toc_jump_open = s_toc_jump_drag = false;
        else { set_reader_view(s_text ? READING : SHELF); s_reader_panel = s_text ? READER_PANEL_TOOLS : READER_PANEL_NONE; }
        return (app_back_result_t){APP_REDRAW_PAGE, true};
    }
    if (s_view == CATEGORIES && s_category_ui.command != CATEGORY_IDLE) return (app_back_result_t){APP_REDRAW_NONE, false};
    if (s_view != READING) return (app_back_result_t){shelf_back_level(ctx), true};
    s_reader_slider = -1;
    switch (s_reader_panel) {
        case READER_PANEL_NONE: ui_nav_request(ctx, 0); return (app_back_result_t){APP_REDRAW_NONE, true};
        case READER_PANEL_TOOLS: toggle_reader_tools_panel(); break;
        case READER_PANEL_NOTE: s_reader_panel = READER_PANEL_NONE; break;
        case READER_PANEL_KEY_PICKER: s_reader_panel = READER_PANEL_KEY_SETTINGS; break;
        case READER_PANEL_CHROME_PICKER: s_reader_panel = READER_PANEL_CHROME_SETTINGS; break;
        case READER_PANEL_KEY_SETTINGS: case READER_PANEL_CHROME_SETTINGS: case READER_PANEL_TURN_SETTINGS:
            s_reader_panel = READER_PANEL_REFRESH_SETTINGS; break;
        case READER_PANEL_TAP_GRID:
            if (s_tap_picker) s_tap_picker = false; else s_reader_panel = READER_PANEL_TURN_SETTINGS;
            break;
        case READER_PANEL_WEIGHT_SETTINGS: case READER_PANEL_LAYOUT_SETTINGS: case READER_PANEL_RULE_SETTINGS:
        case READER_PANEL_TITLE_STYLE: case READER_PANEL_FONT_PICKER: s_reader_panel = READER_PANEL_FONT_SETTINGS; break;
        case READER_PANEL_TYPOGRAPHY_PRESETS:
            if (s_preset_modal == UI_PRESET_MODAL_CONFIRM_REPLACE ||
                s_preset_modal == UI_PRESET_MODAL_CONFIRM_DELETE) {
                s_preset_modal = UI_PRESET_MODAL_ACTIONS;
            } else if (s_preset_modal == UI_PRESET_MODAL_ACTIONS) {
                s_preset_modal = UI_PRESET_MODAL_NONE;
                s_preset_modal_slot = -1;
            } else {
                reader_presets_reset_state(false);
                s_reader_panel = READER_PANEL_FONT_SETTINGS;
            }
            break;
        case READER_PANEL_STATS_RECENT: s_reader_panel = READER_PANEL_STATS; break;
        case READER_PANEL_BOOKMARKS:
            if (s_bookmark_delete_confirm) s_bookmark_delete_confirm = s_bookmark_delete_error = false;
            else if (s_bookmark_edit) { s_bookmark_edit = false; bookmark_selection_clear(); }
            else s_reader_panel = s_bookmark_parent;
            break;
        case READER_PANEL_HIGHLIGHTS:
            if (s_highlight_list_edit) s_highlight_list_edit = false;
            else s_reader_panel = READER_PANEL_MORE;
            break;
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
    .share_top_edge_tap = share_top_edge_tap,
    .screen_touch_disabled = screen_touch_disabled,
    .on_gesture = gesture_event, .on_key = on_key, .on_key_long = on_key_long,
    .on_power_short = on_power_short,
    .on_tick = on_tick, .area_hint = area_hint,
};

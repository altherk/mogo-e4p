# 显示刷新契约 / Display refresh contract

页面和控件提交“刷新意图 + 区域 + 画面属性”，显示层决定波形、驱动模式和像素覆盖。绘制、输入、页面状态和计数仍归原模块；接口同步执行，不排队、不安排延迟补刷。原有整页导航、强刷、图片清白和错相翻页保留语义出口。
Pages and controls submit intent, bounds and frame attributes. Display selects waveforms, drive modes and pixel coverage. Original modules retain painting, input, page state and counters. Calls execute synchronously without queues or deferred passes. Semantic exits remain for navigation, full refresh, image whitening and staggered turns.

## 分层 / Ownership

| 文件 / File | 职责 / Responsibility |
| --- | --- |
| `main/display/display_refresh.h` | 页面唯一的通用局部/整屏意图接口。/ Public area/screen intent interface. |
| `display_refresh_policy.c` | 纯解析：意图和属性 → 波形编号、模式、覆盖、脏区膨胀。/ Pure intent/attribute → waveform ID, mode, coverage and dilation. |
| `display_refresh_context.c` | 每次同步读取现有主页与背景设置，不缓存状态。/ Read existing main/background settings for each call without caching. |
| `display_refresh.c` | 解析后只调用一次既有物理出口，原样返回错误。/ Resolve and invoke exactly one existing physical exit, returning its error. |
| `display_waveform_catalog.c` | 26 个稳定编号、来源、主要基底、派生说明和用途；惰性调用原构造器。/ 26 stable IDs with sources, primary bases, recipes and roles; resolve original builders lazily. |
| `display.c` | 物理执行、导航多段输出、清屏计数、扫描档、OTA 互斥、供电准入与失败恢复。/ Physical execution, staged navigation, counters, scan profiles, OTA exclusion, power admission and recovery. |
| `display_list.h` | 设置列表预览与定稿的专用入口，驱动和回写严格裁在视口内。/ Dedicated Settings list preview and settle with exact viewport drive and commit. |
| `display_static_black.c` | 复用差分缓冲同帧合成局刷和区外纯黑补偿，不改源波形。/ Merge the requested update and outside-black reinforcement in the existing difference buffer without modifying source waveforms. |
| `display_main_waveform.c` / `display_reader_waveform.c` / `display_normalize.c` | 原有派生构造与分配失败回退，不属于页面接口。/ Existing derivation builders and allocation-failure fallbacks, outside the page API. |
| `components/e0470_epaper_waveform/` | 原始表、基础裁剪及基础短表；生成/供应商表不手改。/ Source tables, base trims and short tables; do not hand-edit generated/vendor data. |

`display_refresh_area()` 的面积由调用方给出，策略不扩大矩形；有膨胀的意图交给原出口扩大 dirty masks。`display_refresh_screen()` 支持 AUTO/DIFF 且无膨胀的策略；不支持的组合在构造波形前拒绝。整屏范围不代表全像素驱动。
Callers own the rectangle passed to `display_refresh_area()`. Policy does not enlarge it; padded intents let the existing exit dilate dirty masks. `display_refresh_screen()` accepts unpadded AUTO/DIFF policies, rejecting unsupported combinations before waveform construction. Screen bounds do not imply full-pixel drive.

## 意图矩阵 / Intent matrix

AUTO 保留旧出口行为：区域 GL16 会全像素驱动，DU 按原差分；整屏走原 high-level 路径。DIFF 通常只驱动变化像素（静态纯黑补偿见下文）；FULL 强制区域全像素。`QUICK` 仅表示已选短刷新状态，不能让调用方自由指定波形。
AUTO retains the old exit behavior: area GL16 drives all pixels, DU uses the original differential, and screen requests use the original high-level path. DIFF normally drives changed pixels (see the static-black exception below); FULL forces all pixels in the region. QUICK conveys an already-selected short-refresh state without allowing arbitrary waveforms.

| 意图 / Intent | 波形 / Waveform | 模式 / Mode | 覆盖 / Coverage |
| --- | --- | --- | --- |
| DETAIL | default | GL16 | DIFF |
| LAYOUT | default | GL16 | AUTO |
| SETTLE / OVERLAY | default | GL16 | FULL |
| FEEDBACK | follow | DU | DIFF |
| MOTION | follow | DU | AUTO |
| READER_FOOTER | follow | DU | AUTO |
| DYNAMIC | default | APP_DYNAMIC_REFRESH_MODE | AUTO |
| MAIN_CLOCK | 主页快刷 main-bw，否则 main-gray / fast main-bw, otherwise main-gray | DU / GL16 | DIFF |
| MAIN_DETAIL | 普通 main-normal，否则 main-gray / ordinary main-normal, otherwise main-gray | GL16 | DIFF |
| MAIN_SCROLL | 普通 main-normal，否则 default / ordinary main-normal, otherwise default | GL16 | DIFF，1 行 + 1 列字节膨胀 / 1 row + 1 column byte padding |
| READER_TEXT | reader-text；有背景用 reader-background / reader-background when configured | GL16 | DIFF；有背景保留 AUTO 回退 / AUTO fallback for backgrounds |
| READER_BODY | IMAGE 优先 reader-image；否则背景 reader-background / 无背景 reader-ink / IMAGE wins, otherwise background reader-background or reader-ink | QUICK DU，否则 GL16 / QUICK DU, otherwise GL16 | DIFF |
| READER_LAYOUT | 背景 reader-background，否则 reader-ink / background reader-background, otherwise reader-ink | QUICK DU，否则 GL16 / QUICK DU, otherwise GL16 | AUTO |
| READER_IMAGE | full | GC16 | AUTO |
| READER_COMIC | reader-comic | GC16 | 正文 FULL、栏位 DIFF，同帧 / FULL body and DIFF chrome in one scan |
| READER_CLEANUP | full | GC16 | FULL |
| RESTORE | HOLD_GRAY 为 normalize-gray，否则 normalize / HOLD_GRAY normalize-gray, otherwise normalize | GL16 | FULL |
| CAPSULE | default | DU | DIFF，1 行 + 1 列字节膨胀 / 1 row + 1 column byte padding |

仅 READER_BODY 接受 QUICK/IMAGE，READER_LAYOUT 接受 QUICK，RESTORE 接受 HOLD_GRAY；其余意图只接受 DEFAULT。无效意图、无效标志或整屏组合返回 `EPD_DRAW_INVALID_CROP`，缺表返回 `EPD_DRAW_NO_PHASES_AVAILABLE`；都不扫描。
Only READER_BODY accepts QUICK/IMAGE, READER_LAYOUT accepts QUICK, and RESTORE accepts HOLD_GRAY. Other intents accept DEFAULT only. Invalid intents, flags or screen combinations return EPD_DRAW_INVALID_CROP; missing tables return EPD_DRAW_NO_PHASES_AVAILABLE. Neither scans.

### 设置分页局部水波纹与保留列表出口 / Settings tabbed local ripple and retained list exit

2026-12-14 起设置主页改为四页一屏横向循环切换，不再使用纵向拖动。主页刷新模式为「水波纹」时，标签切换调用 `update_display_main_water_area()`，复用 `main-water` 与 `E0470_TURN_FAST_BANDS` / `E0470_TURN_FAST_TICK_US`，将定向水波纹严格裁在内容带（`y: 160..1112`）内而不触碰状态栏与底栏（缺相回退局部 GL16，失败走 `main_recover()`）；普通刷新模式与行内开关切换仍走 `MAIN_SCROLL` 局部 GL16。下方 `display_list.h` 及两张 `settings-scroll-*` 派生波形继续保留在显示层与目录中，供既有显示测试与未来列表视图复用。
Since 2026-12-14, the Settings root uses four single-screen cyclic horizontal tabs instead of vertical scrolling. When Home Refresh Mode is Water Ripple, tab switches call `update_display_main_water_area()`, reusing `main-water` with `E0470_TURN_FAST_BANDS` / `E0470_TURN_FAST_TICK_US` clipped strictly to the content band (`y: 160..1112`) while leaving status bar and navigation untouched (falling back to local GL16 on missing phases and `main_recover()` on failure); normal refresh mode and inline toggles keep `MAIN_SCROLL` local GL16. `display_list.h` and both `settings-scroll-*` waveforms remain in the display layer and catalog for existing display tests and future list views.

### 设置主列表滚动（保留出口）/ Settings root list scrolling (retained exit)

仅从主列表内起手的接触使用 12 px 容差；超过容差且纵向位移大于横向才开始跟手，一旦确认不转成横滑或点按。题头、底栏、子页与其他页面继续使用原手势门槛。触摸回放只更新目标，主循环按最新位置绘制列表窗口并使用 `FOLLOW` 前 6 相执行 DU 差分；预览像素按灰度 8 量化到黑白端点，成功扫描后才更新显示基准。不分配新帧缓冲，题头、底栏与子页刷新保持原样。
Contacts that begin in the root list use a 12 px slop. Scroll only when vertical displacement exceeds both the slop and horizontal displacement; once claimed, the drag does not become a swipe or tap. Chrome, subpages and other pages retain their usual thresholds. Replay updates the destination only; the loop paints the latest viewport and presents it with the first six `FOLLOW` phases as a DU differential. Preview pixels are quantized to binary endpoints at gray level 8 and committed to the display baseline only after a successful scan. No new framebuffer is allocated. Header, navigation and subpage refresh are unchanged.


DU 预览只编码原生视口，单次遍历同时生成行列差分掩码。6 相表对任意不同灰阶都从首相开始驱动，因此预览不统计可省略的前导相。整行一致则跳过差分缓冲写入，LCD 直接输出保持；没有变化就不扫描。成功时只回写变化行的视口。空闲 GL16 保留原差分和前导相处理。
The DU preview packs only the native viewport and derives both dirty masks in the same pass. The six-phase prefix drives any unequal pair in the first phase, so the preview skips leading-phase analysis. An equal row skips diff-buffer writes because the LCD emits hold directly. An unchanged preview does not scan; a successful scan commits the viewport only on changed rows. Idle GL16 keeps its original diff and leading-phase handling.

同一次触摸的后续 DU 帧可从已成功显示的黑白基准搬移中间重叠区，仅重绘上下露出的边缘和保护带。内置与自定义字体都测量标题、资料卡和版本行的实际墨迹边界，不以标称字号假定字形高度；头像只扩大顶部保护带，版本行只扩大底部保护带。保留实际像素位移（包括竖屏奇数位移），头像等依赖屏上坐标的内容始终重绘。不缓存新画布。首次预览、位移过大、可见状态改变、保护带过宽或基准不可信时完整绘制。列表区刷在检查基准前解除主循环为普通区刷挂起的底栏许可；列表本身按精确视口保护底栏，仍不复用故障或待整屏恢复的基准。
Later DU frames of the same contact may shift the trusted displayed overlap and repaint only the exposed edges and guard bands. Both built-in and custom faces use measured ink bounds for titles, profile text and the version line rather than nominal sizes. The avatar widens only the top guard, and the version line only the bottom guard. Preserve exact displacement, including odd portrait offsets, and repaint screen-anchored content such as the avatar. No extra framebuffer is cached. The first preview, large jumps, changed visible state, excessive guard bands and untrusted baselines use a full viewport paint. Before checking baseline trust, the list discards the loop’s generic navigation permission: its exact viewport protects navigation independently. A fault or pending full recovery still prevents reuse.

松手时仅在最终位置未上屏时用短 DU 补齐，不插入 GL16。主列表无触摸满 0.8 秒后，至多一次覆盖列表窗口的 GL16 恢复灰阶，允许白→白像素接受白推。期间任何新接触（含轻点）暂停定稿，在再次松手后重新计时；若触摸回放中的新按下抢先到达，丢弃上一手势未上屏的位置，并从已显示的位置开始。无位移且未出现预览时不扫描，无惯性；多指取消不提交新位置，离页、锁屏与整页重绘清除待定稿状态。两阶段均将原生列掩码和成功回写严格裁在视口内，不驱动题头或底栏。已经开始的 GL16 不会被中途打断。
On release, use short DU only if the final position is still unpublished; do not insert GL16. After 0.8 seconds without touch, restore grayscale with at most one viewport-wide GL16 pass, including the white-to-white pulse. Any new contact, including a tap, defers the settle until another idle window after release. If replay receives a new press before presentation, discard the old unpublished position and start at the last displayed position. Do not scan without movement or a preview, and do not coast. Multitouch cancellation commits no new position; leaving, locking and full-page redraw clear the pending settle. Both passes clip the native column mask and successful commit to the exact viewport, excluding header and navigation. GL16 already in flight is not interrupted.

只有真正完成 DU 扫描且基准仍可信的预览才保留已有 100 ms 空闲关电期限。无变化、扫描失败、恢复与 GL16 定稿使用正常关断；Flash 写入等原有高压互斥仍可立即关电。其他页面、VCOM 与面板供电时序不变。
Only a completed DU preview with a still-trusted baseline retains the existing 100 ms idle shutdown deadline. No-op, failed or recovery scans and the GL16 settle use normal shutdown. Existing high-voltage exclusion, including immediate shutdown before Flash writes, remains in effect. Other pages, VCOM and panel power sequencing are unchanged.

只记录成功 DU 擦除的深色（0–7）→纯白位置。位图在连续手势间保留，离页、整页重画、失败、整屏恢复和定稿后丢弃。空闲 GL16 仅给视口内、仍为白→白且 3×3 邻域都是纯白的旧墨位置做六次推白（原白底一相 + 原黑→白尾段五相），不推黑、不增加扫描次数或相数；当前文字和灰边不受影响。若存在真实 14→15、无位图或无符合条件的像素，继续使用原 GL16。
Only successful DU erases from dark (0–7) to pure white contribute to the bitmap. Keep it across consecutive gestures; discard it on exit, full repaint/recovery, failure or settle. Idle GL16 gives six white pushes only to previously erased white-to-white pixels with an all-white 3×3 neighborhood inside the viewport (the original white tick plus five late black-to-white slots). It adds no dark push, phase or scan and preserves current ink and gray edges. A real 14→15 transition, unavailable bitmap or no eligible pixels retains ordinary GL16.

## 阅读状态与输出顺序 / Reader status and output order

### 排版滑杆 / Typography sliders

排版滑杆静止和拖动都使用黑白控件。回放先收集最新档位，主循环最多每 60 ms 通过 `CAPSULE` 对发生变化的滑杆推一次局部差分，不重画正文或追加清屏。正常松手用最后一个有效触点提交并重排；接触中断或重排失败时，只局部恢复仍可见且实际预览过的轨道。
Typography sliders stay binary at rest and in motion. The loop coalesces replayed samples and presents a changed rail with a local `CAPSULE` differential at least 60 ms apart, with no body redraw or extra wipe. Normal lift commits and reflows from the last valid touch position. Interruption or failed reflow restores only a still-visible rail that displayed an uncommitted value.

解锁恢复与退出阅读到主页面（包括同页返回书架）统一使用完整48相 `E0470_FULL_WAVEFORM`、GC16及整屏全像素输出，包含固定底栏和未变化像素。定时关机后启动恢复的首张目标页也使用这一策略。阅读返回按状态转场识别，与触发该动作的按键绑定无关。`display_request_full_refresh()` 只在目标输出成功后消费请求，失败重试保留48相；输出后恢复默认波形。锁屏出图成功时保留真实前后帧，不增加预清白；供电或输出故障仍按真实白底重建。日常阅读翻页、主页切页及未请求转场的手动全刷保持既有策略。软件验证不代表实屏残影改善。
Unlocks and reader-to-main returns (including an in-app shelf return) use complete 48-phase `E0470_FULL_WAVEFORM`, GC16 and whole-screen full-pixel coverage, including fixed navigation and unchanged pixels. The first resumed frame after timed power-off uses the same policy. Reader returns are identified by the view transition, independently of the key binding that triggers the action. `display_request_full_refresh()` is consumed only on successful target output; retries retain 48 phases and output restores the default waveform. Successful lock output retains real frame references without an extra pre-clear; power/output faults retain physical-white reconstruction. Ordinary reader turns, main transitions and manual full refreshes without a transition request retain their policies. Software validation does not establish optical improvement.

阅读正文静置时，分钟、电量及充电变化不单独触发顶部刷新；下一次正文翻页或整页重绘显示当前状态。窗口化页眉与系统状态栏共用80/160像素顶部带，全屏隐藏状态栏时不刷新顶部；主页面和快捷栏仍按原规则更新状态。
Minute, battery and charging changes do not independently refresh a resting reader. The next body turn or whole-page redraw shows current status. Windowed headers and system status share the 80/160-pixel top band; full screen with a hidden status bar has no top output. Main pages and the quick layer retain their status rules.

稳定文字页的局部翻页在开始扫描前准备正文、变化后的顶部和可见页脚；能合并时一次推屏，不在正文后再刷顶底栏。未开扫且无法合并时才走分步路径：先正文，再页脚，最后更新有变化的顶部；普通页脚仍用 8 相短 DU，顶部及换章/插图的较强页脚使用 37 相 DETAIL GL16。只有成功输出后才确认顶部状态；中途扫描失败不以差分回放，沿用真实基准恢复。插图、手动/周期清理、工具带与关闭面板归一仍走原出口。

Stable partial text turns prepare body, changed status and visible footer before scan. A joined turn presents them together with no trailing chrome scan. If joining is unavailable before scanning, the split order is body, footer, then changed status. Ordinary split footers retain eight-phase short DU; split status and stronger chapter/image footers use 37-phase DETAIL GL16. Acknowledge status only after success; never replay a differential after interrupted output. Illustration, manual/periodic cleanup, tools bands, and panel-close normalization keep their existing exits.

## 局刷同帧静态纯黑补偿 / Same-scan static-black reinforcement

`DETAIL`、`MAIN_CLOCK` 和 `MAIN_DETAIL` 在最终选择 GL16 差分、区域裁剪后且确有变化时计数。每第 4 次尝试补偿，整屏 GC16 成功后重新计数；无变化不计。DU、跟手/按压反馈、显式扩边的动效、整页与清理仍走原路径。策略与页面无关，不要求调用方重画静止区域。

`DETAIL`, `MAIN_CLOCK`, and `MAIN_DETAIL` count when the effective mode is differential GL16 and the final cropped area really changes. Try reinforcement every fourth eligible update; a successful full-screen GC16 restarts the count. No-ops do not count. DU, motion/press feedback, explicitly padded motion, whole-page updates, and cleaning keep their existing paths. The policy is page-independent and does not require callers to repaint resting regions.

补偿轮在同一次扫描中保留区域内变化像素的原波形；区外只根据已提交的 `back_fb` 识别 `0x0` 纯黑，复用当前 GL16 白→黑的最后四次推黑相，不推白、不增加相位。其他未变化像素保持，白底、中灰、抗锯齿灰边不补偿；固定导航也仅允许已显示的纯黑受驱动，不能改写内容。补偿轮不使用常规脏掩码膨胀，成功后仅回写请求区域（保留边界邻接半字节），不提前提交区外待绘图。没有区外纯黑、波形不适用或临时 LUT 分配失败则使用原差分。扫描失败不回写，走既有整屏恢复机制。

The merged scan retains the original transitions for changed pixels in the area. Outside it, only committed `back_fb` pixels at gray level `0x0` reuse the final four white-to-black pushes from the effective GL16 table, with no whitening or added phases. Other unchanged pixels hold, including whites, midgrays and antialiased edges. Fixed navigation may only receive drive on already-visible black; its content cannot change. The merged scan does not dilate dirty masks; on success it commits only the requested area, including exact nibble edges, and does not leak staged outside targets. No outside black, unsupported waveforms or temporary LUT allocation failure fall back to the original differential. Failed scans do not commit; they use existing full-recovery handling.

相数不增加不代表耗时无变化：合并轮会多做整屏差分编码，实际前导相跳过也取决于像素迁移。4 次 / 4 相是起始参数，需用实屏比较静态纯黑墨度、保持中的灰边、黑→白残影和局刷耗时。

No extra phases does not guarantee unchanged latency: merged updates encode a full-screen difference, and leading-phase skips depend on the transitions in it. The four-update/four-pulse values are starting points; verify static black density, held gray edges, black-to-white ghosting and partial-update latency on panel.

### 阅读翻页顶底栏保墨 / Reader turn chrome reinforcement

稳定正文的普通 GL16 和水波纹翻页将有变化的栏位并入正文的扫描窗口，在原相位预算内擦旧字、写新字；未变化的纯黑仍可同帧补四相，不等通用局刷计数。正文外纯白仅在新旧帧以该点为中心的 5×5 邻域都为白时，借最后一个黑→白拍同向补一次；这样文字、图标、抗锯齿灰边和周围两像素都不会被补白。其他不变灰阶保持；未请求更新的栏位不提交新内容。静置时不产生保墨请求。

Ordinary GL16 and ripple turns of stable text publish changed chrome in the body scan window. Old and new glyphs fit the existing phase budget; unchanged pure black can still receive four reinforcement pulses without waiting for generic partial-update counts. Drive a white pixel outside the body once on the last black-to-white tick only if its 5×5 neighborhood is white in both frames. This excludes glyphs, icons, antialiased edges and their two-pixel margin. Hold other unchanged chrome levels; never publish staged content outside requested regions. Reinforcement never schedules an idle scan.

普通翻页使用当前正文表响应栏位差分；带背景时正文保留原迁移，包括白→白。水波纹正文保留 8 带/37 相的揭页顺序，栏位在同一轮的前 37 拍走独立、未错相的 LUT。已变化和静态纯黑分开编码，未启动的正文条带保持；整体仍是 44 拍、11090 µs 目标节拍。扫描成功才提交准确范围。宿主验证相数和范围，不保证实际耗时与光学表现；实机须检查跨章和跨分钟的擦除、墨度以及连翻白底和稳定性。

Ordinary turns use the current body table for chrome differences; with a background the body retains original transitions, including white-to-white. Ripple retains the eight-band/37-phase body reveal, and chrome uses an independent, unstaggered LUT within the first 37 ticks. Changed pixels and static black are encoded separately, and unstarted body bands hold; the full turn still takes 44 ticks at the 11090 µs target. Commit exact regions only on success. Host tests establish phase counts and bounds, not physical latency or optical behavior; verify chapter/minute erasure, ink density, background whiteness and consecutive-turn stability on panel.

阅读水波纹先编码正文和栏位差分，再在首拍前请求面板上电。正文不生成每拍都会被重建的脏行列统计；成组处理纯白时仍严格遵守上述逐像素补白条件。S31 只在阅读水波纹的单拍开始及结束时直接切换 XOE/MODE，不重复写扩展器 OUT0。面板空闲关断期限不变，普通翻页和主页水波纹仍用原路径。
Reader ripple packs body and chrome transitions before requesting panel power for the first tick. It skips dirty-row/column statistics that its scan masks would overwrite. White-run packing preserves the per-pixel reinforcement rule above. On S31 only the edges of single reader ripple ticks drive XOE/MODE directly, without rewriting expander OUT0. The panel idle cutoff, ordinary turns, and main-page ripple paths are unchanged.

已解码的整页 EPUB 漫画普通翻页时，正文使用完整 GC16，页眉、状态栏和页脚只驱动变化像素，同一次扫描更新。正文取当前布局的全宽阅读区域，四个方向均按实际边界处理。GC16 原表中 2→0 与 3→0 的驱动逐相相同。`reader-comic` 将这两种真实转换合用一个编码，用空出的编码保持栏位中的静止像素。正文所有 256 种转换均保留原驱动与时序。首次构造校验两种转换并分配 3 KiB PSRAM。原表变化导致校验失败、分配失败或三栏全隐藏时，使用原表完整扫描。周期清理和手动全刷保留整屏 GC16。扫描失败时保留旧帧基准并请求完整刷新。
On ordinary full-page EPUB comic turns, the current body receives full GC16 and only changed pixels in the status, header and footer bars are driven in the same scan. The body follows the current full-width layout in all four orientations. Full GC16 has identical pulses for 2→0 and 3→0 in every phase. The `reader-comic` table shares one code between these real transitions and uses the spare code to hold stationary chrome. All 256 body transitions retain their original drive and timing. First use checks the equivalence and allocates 3 KiB of PSRAM. A failed equivalence check or allocation, or a body occupying the whole screen, uses the original full table. Periodic and manual cleanup retain whole-screen GC16. Scan failure preserves the previous frame baseline and requests a full refresh.

### 混排大图翻页 / Large illustrations in prose

日间正文翻页与跳章时，单张已解码插图在全宽正文带内的可见矩形达到该带面积 15% 即纳入保护。以实际绘制位置为准，包括书内样式、通栏、页首上移及回退缩放。每页最多六框；新页和上一次成功呈现的同方向旧页取矩形并集，不填满框间空隙。`update_display_reader_art()` 复用 `reader-comic` 的 48 相 GC16 编码：并集内包含同灰像素，区外只驱动变化像素，栏位同帧提交，不额外清白。表不可用时沿用漫画的原表整屏回退。输出失败丢弃区域历史并请求完整恢复。手动全刷、开书与周期清理优先；小图单独翻页、漫画、隐藏插图及夜间保持原路径。实屏墨色、残影与耗时须另验。
On daytime prose turns and chapter jumps, each decoded picture qualifies when its visible rectangle covers at least 15% of the full-width reading band. Use painted bounds including authored placement, bleed, leading offsets and fallback scaling. Combine up to six boxes per page from the target and last successful frame in the same orientation, excluding gaps. `update_display_reader_art()` reuses the 48-phase `reader-comic` GC16 encoding: drive all pixels in the union, including equal grays, and only changed pixels elsewhere, with chrome in one scan and no extra clear. If the derived table is unavailable, use the comic path’s full-screen vendor fallback. Failure drops region history and requests full recovery. Manual, opening and periodic refreshes take precedence. Small-art-only turns, comics, hidden artwork and night reading retain their paths. Verify ink density, ghosting and timing on hardware.

## 界面三色 / UI palette

界面底色和控件目标统一为白、黑及固定灰（`UI_GRAY_LIGHT=0x90`，4 位灰阶第 9 档），不随系统对比度漂移。卡片和导航以白底为主，文字使用黑色或明确的反白；固定灰用于进度底槽、未启用控件及活动状态。边框使用黑色，底栏分隔线使用固定灰0x90。共享底栏只有四枚图标与选中横条，高104像素，图标垂直居中；内容扫描止于1088，2像素0x90灰分隔线位于1112，保留24行白色保护带。
UI surfaces and controls target white, black and one fixed gray (`UI_GRAY_LIGHT=0x90`, level 9 in the 4-bit framebuffer), independent of system contrast. Cards and navigation favor white, text uses black or explicit white, and fixed gray marks tracks, disabled controls and active states. Frames are black and the footer divider uses fixed gray 0x90. The shared footer contains four icons and a selection marker in 104 pixels with vertically centered icons; content scans end at 1088, and a two-pixel 0x90 gray divider at 1112 retains a 24-row white guard.

三色约束发生在控件绘制入口，不对整帧量化。封面、图片、头像、时钟图像、阅读正文背景及字体和图标抗锯齿保留原路径；书架亚克力挡板保留原来的模糊、灰阶与透明合成，快刷模式原有的点阵处理继续生效。需要保留灰阶的绘制使用原始接口，不能经过控件调色板。
Apply the palette at control drawing entry points rather than quantizing the finished frame. Covers, artwork, avatars, clock artwork, reading backgrounds and font/icon antialiasing retain their existing paths. Acrylic shelf guards retain blur, tones and translucency, including the existing fast-mode dither. Drawing that must retain gray uses raw interfaces rather than the control palette.

快捷栏使用不透明白底；前光胶囊为黑底白填充，图标位于固定白色圆盘内。拖动和松手走 CAPSULE 的完整 DU 差分（复用 default，20相），脏掩模外扩1行和1列字节，不追加松手定稿。展开覆盖新旧层高的并集；收起重画底页后，通过 RESTORE 整屏全像素归一。归一表复用既有37相，对最终黑色像素统一18相擦白及18相推黑；只有当前显示阅读背景正文时才使用 HOLD_GRAY 保护未变化的图片灰阶，其他页面完整归一。退出阅读到主页面，包括同页退回书架，使用整屏GC16。刷新失败保留可靠全刷恢复。三色与软件验证不保证光学无残影，须实屏验证累计拖动、开合、图片与背景正文。
The quick layer uses opaque white; frontlight capsules use black tracks, white fills and icons on fixed white disks. Dragging and release use CAPSULE complete DU differences (the existing 20-phase default table), with one row and one column byte of dirty-mask padding and no release settle pass. Opening covers the union of old/new heights. Closing repaints the underlay and uses RESTORE for whole-screen full-pixel normalization. The existing 37-phase table gives final black pixels the same 18 erase and 18 black pushes; only a visible reading body with a background requests HOLD_GRAY to protect unchanged picture grays, while other pages use full normalization. Leaving the reader for a main page, including the shelf in the same app, uses whole-screen GC16. Failed output retains reliable full recovery. Neither the palette nor software checks prove optical ghost removal; verify repeated drags, open/close, images and background reading on the panel.

## 波形目录与依赖 / Catalog and dependencies

| 组 / Group | 编号对应的诊断名 / Diagnostic names |
| --- | --- |
| 基础 / Base (11) | default, full, gray8, follow, text-base, capsule-drag, capsule-white, capsule-gray, apply, settings-scroll-du6, settings-scroll-white |
| 主页 / Main (7) | main-gray, shelf-exit, main-water, main-bw, main-normal, shelf-gl16, shelf-gc16 |
| 阅读 / Reader (6) | reader-text, reader-ink, reader-water, reader-background, reader-image, reader-comic |
| 归一 / Normalize (2) | normalize, normalize-gray |

gray8、capsule-white、capsule-gray 是保留的备用表；apply 是错相逐带执行壳。两张设置表只用于设置主列表，补白表须配合排除真实迁移的专用标记。目录不因为无当前产品调用而删除表，也不合并光学目的不同的派生表。
gray8, capsule-white and capsule-gray are reserved; apply is the staggered-band execution shell. The two Settings tables are only for the root list; the whitening table requires a collision-checked alias. The catalog neither removes unused product alternatives nor merges derivatives with different optical purposes.

`parent` 是首要基底，并非完整依赖图。`reader-background` 和 `reader-image` 都从无背景的 `reader-water` 裁出。为应对背景翻页的残影、字边发灰与方格/点阵重合灰点反馈，背景表取消二次黑饱和裁剪（33 相，末尾 3 相保持），全部 `to=1..14` 完整保留与无背景表一致的 13 拍（`to=4` 12 拍）黑饱和段，未变纯黑 `(0,0)` 在 `15→0` 末尾补 4 拍单向推黑（其余非白等灰保持），黑→白连续推白 21 拍，灰→白恢复从主页水波纹借来的单向序列；无背景普通阅读表 `reader-text` 与快刷阈值 DU `main-bw` 同样对未变纯黑 `(0,0)` 补 4 拍末尾单向推黑（其余等灰保持），`display_static_black` 在周期局刷触发时同步覆盖局刷区内外未变纯黑；独立插图表维持原 33 相与无背景 `reader-water` 白列。黑白闪、字边黑度、灰点消除与擦白余量须实屏确认。归一以 `reader-ink` 为基底。目录 getter 不隐式读取背景设置，原低层兼容 getter 保留设置和回退规则。
The parent field identifies the primary base, not every dependency. Both `reader-background` and `reader-image` are trimmed from the plain `reader-water` table. In response to background-turn ghosting, pale-text and grid/dot gray-speck reports, the background table omits the second black-saturation cut (33 phases with three trailing holds) so every `to=1..14` pair keeps the plain table's full 13-push (`12` for `to=4`) black saturation run, reinforces unchanged black `(0,0)` with 4 trailing darken pushes aligned to `15→0` (holding non-black equal grays), uses 21 consecutive white pushes from black and restores the one-way gray-to-white sequence from main-page water. Both `reader-text` and fast threshold DU `main-bw` likewise reinforce unchanged black `(0,0)` on the last four `15→0` pushes while holding other equal pairs, and `display_static_black` covers unchanged black both inside and outside the partial area during periodic reinforcement. The separate illustration table keeps its existing 33-phase trim and the plain `reader-water` white column. Flashing, edge blackness, gray-speck removal and whitening margin require panel validation. Normalize builds on `reader-ink`. Catalog getters do not read background settings implicitly; compatibility getters retain their settings and fallbacks.

描述查询不分配、不初始化。get/inspect 可能触发原有惰性构造；分配失败或缺模式时保留原构造器的回退。inspect 统计实际返回表的相数、相等灰度对驱动和黑白端点推动次数，不能证明拿到了描述中期望的派生表，也不能据此推断光学效果。未被选用的阅读/归一表不再因页面预选指针而提前构造，分配时机可能晚于旧实现。
Descriptor queries neither allocate nor initialize. get/inspect may trigger existing lazy builders and preserve their allocation/missing-mode fallbacks. inspect reports the resolved table's phases, equal-gray activity and endpoint pushes; it does not prove the intended derivative was constructed or establish optical quality. Unselected reader/normalize tables no longer build merely because a page preselected a pointer, so allocation can occur later than before.

当前基础波形只有一个温度档，显示出口固定传入 25°C，目录检查与原 getter 一样读取第一个档；它没有新增温度传感器或温度补偿。未来引入多温度档必须同时修改选择与检查契约。
Current base waveforms have one temperature range. Display passes a fixed 25°C, and catalog inspection reads the first range like the existing getter. This adds neither sensing nor compensation. Multiple ranges require coordinated selection and inspection changes.

## 夜间阅读 / Night reading

标准固件提供夜间模式，无需额外构建参数，系统「显示」页不另设开关。开机默认关闭夜间；在正文为竖屏的普通文本书籍中，从「阅读工具 → 更多 → 夜间模式」开启。开启后沿用阅读器的自动旋转与方向锁定，可在两个竖屏和两个横屏方向继续夜间阅读，并在任一方向从「更多」关闭。夜间临时关闭抗锯齿和阅读背景、隐藏插图并使用普通翻页；这四项显示锁定标记，点按不修改设置。关闭夜间后解除锁定并恢复日间偏好，这四项不会被写回；漫画不适用。
Night mode is included in standard firmware without a special build option and has no switch in system Display settings. Night mode starts off after reboot and can be enabled under Reader tools → More → Night mode from the portrait text reader. Once enabled, it follows the reader’s auto-rotation and orientation lock, stays active in both portrait and both landscape directions, and can be turned off via More in any direction. It temporarily disables antialiasing and reading backgrounds, hides illustrations, and selects ordinary turns. All four controls show lock icons and ignore taps. Leaving Night mode unlocks them and restores daytime preferences without writing them back. Comics are excluded.

也可在「阅读设置 → 操作 → 按键控制」将「夜间模式」绑定到中、左、右或上键的单击、双击或长按。快捷键仅在纯正文生效，与「更多」入口共用切换逻辑：竖屏可开启，已开启时横竖屏均可关闭。不加入全局快捷键或九宫格。
Under Reader Settings → Input → Button controls, assign Night mode to a single press, double press, or hold on Middle, Left, Right or Up. The shortcut works only on the unobstructed reading page and uses the same toggle as More: enable in portrait, disable in any orientation. It is not a global or tap-grid shortcut.

横竖屏的普通翻页均使用指纹 `d151b466` 的 46 相 27 号整屏 GL16 差分，不参加系统普通页面的 GC16 升档。夜间正文的手动全刷（阅读按键或顶部快捷面板）最多执行一轮物理清白；确认全部扫描完成后才用从 46 相 27 号 GL16 派生的 `reader-night-clean` 波形从白底重画当前页。派生表只取消白到白的补驱，其他迁移与 27 号一致。清白失败不重画；清白或重画失败都登记后续恢复，不在同一次手动操作中补清。周期自动全刷仍按既有频率执行单次整屏 GC16；日间全刷与常规故障恢复不变。
Ordinary turns in portrait and landscape use the fixed 46-phase recipe 27 (`d151b466`) as a whole-panel GL16 differential, exempt from system-page GC16 promotion. Manual full refresh in the night reader (from a reader key or the top quick panel) attempts one physical clear at most and redraws the current page only after every clear phase completes, using `reader-night-clean`, derived from the 46-phase recipe-27 GL16 table. It holds white-to-white instead of reinforcing it and preserves every other transition. A failed clear skips the redraw. A failure in either step schedules recovery for a later output rather than clearing again in the same request. Periodic cleanup retains one full-screen GC16 pass at the existing cadence; daytime refresh and normal fault recovery are unchanged.

纯正文通过按键跳到上一章或下一章时，目标页重绘后也走同一夜间差分，不单独触发全刷或计入周期清理页数。工具栏保持打开时的跳章仍走面板刷新路径。
Previous/Next Chapter keys in the bare reader repaint the destination page and use the same night differential, without requesting a full refresh or advancing the periodic cleanup counter. Chapter jumps with the toolbar open retain the panel refresh path.

夜间阅读线和关闭抗锯齿的正文同为反色前纯黑、反色后纯白；直接绘入同一帧（包含预绘），不经单独推屏或中间灰阶。只要像素的前一状态相同，线与字就走相同的 27 号过渡；不改波形。
Night guides and aliased body text are both pure black before inversion and pure white after it. They are drawn into the same frame, including prefetch, with no separate update or intermediate gray. Guide and text pixels with the same prior state use the same recipe-27 transition; the waveform is unchanged.

## 清理周期与扫描 / Cleanup and scan timing

`display_refresh_config.h` 集中既有阈值：系统整页 40 次、主页内容 12 次、非普通子页每 3 次全像素 GL16；阅读缺省 15 页，仍支持原来的 0/5/10/15/30 设置。局部按钮/弹窗不累计系统整页清理；正文计数、手动清理和成功提交规则仍在原模块。
display_refresh_config.h centralizes existing thresholds: 40 system pages, 12 main-content updates, and full-pixel GL16 every third nonordinary subpage. Reader defaults to 15 turns and retains 0/5/10/15/30 settings. Local controls/dialogs do not advance the system-page cadence. Original modules retain reader counters, manual cleanup and successful-commit rules.

FOLLOW DU 与胶囊拖动选择 FAST 扫描档，其余保留 FULL。FAST/FULL 是时序配置名，不能直接推断物理帧时长。S31 默认 20 MHz、8-bit 总线下，两档当前均求解为 16 μs/行、11,008 μs/相；这是板级公式结果，不是实测刷新耗时。错相翻页还要计入带数、错相节拍、计算与供电开销。
FOLLOW DU and capsule drag select FAST; other outputs retain FULL. These are timing profile names, not latency guarantees. With the current S31 20 MHz 8-bit bus, both solve to 16 microseconds per line and 11,008 per phase. These are timing calculations, not measured refresh latency. Staggered turns also include band offsets, ticks, computation and power overhead.

OTA/display 递归互斥、供电检查、成功后提交 back buffer、失败后重建真实基准、欠载降频与自动恢复继续由原物理出口负责。新策略不绕过这些出口，不提前确认一帧成功。非 48 相转场请求的白底 GC16 恢复（`guard_draw_result` / `main_recover` / `recover_water_turn`）成功后同步清除 `retain_failed_frame` 挂起的全刷标记，避免下一翻再连发一次冗余全刷；同时通过 `display_full_refresh_count()` 向阅读页同步真实完成的整屏全刷，归零周期清残影翻页计数，防止刚全刷完紧接着撞上周期全刷。S31 8-bit 常规扫描统一预填 64 行（底层夹到双 32 槽队列满容 62 行，约 1 ms 抗抖动余量）；发生欠载退回 12 MHz 后，在非大文件 I/O 且无供电/主页面故障时按「冷却（15 s + ≥2 次成功刷新，或 30 s 静默）→ 20 MHz 高预填试探（5 次或 30 s 确认稳定）→ 试探失败指数退避（60 s / 5 min / 15 min / 4 次熔断）→ 浅睡唤醒重置」自动恢复，升频前同步自检并修复 `CACHE_L1` 仲裁快照。
Existing physical exits retain recursive OTA/display exclusion, power checks, success-only back-buffer commits, baseline reconstruction after failures, and underrun clock fallback with auto-recovery. Policy never bypasses these exits or confirms success early. Successful white-baseline GC16 recoveries (`guard_draw_result` / `main_recover` / `recover_water_turn`) without a pending 48-phase transition request clear the full-refresh flag left by `retain_failed_frame` so the next turn does not flash GC16 again, and `display_full_refresh_count()` keeps the reader's periodic cleanup turn counter aligned with completed whole-screen full refreshes. On the S31 8-bit bus, normal scans prefill 64 lines (clamped to the full 62-slot capacity of the dual 32-slot queues for ~1 ms jitter slack). After an underrun drops pclk to 12 MHz, `display.c` auto-recovers to 20 MHz outside bulk I/O and active faults via cooldown (15 s + ≥2 clean scans, or 30 s quiet), high-prefill probing (5 clean scans or 30 s to confirm), exponential backoff on probe underrun (60 s / 5 min / 15 min / 4-failure stop), and light-sleep wake reset, checking and restoring the `CACHE_L1` snapshot before stepping back up.

LCD 帧提前结束或丢失 VSYNC 时，中断只快照内部 RAM 中的计数，渲染任务待帧结束后再打印；中断路径不读取 Flash 日志字符串。
For an early frame end or missing VSYNC, the LCD ISR snapshots counters in internal RAM; the rendering task reports them after frame completion. The ISR must not read flash-resident log strings.

横屏阅读固定使用普通翻页，丢弃换向前等待输出的水波纹请求；保留普通正文、阅读背景、插图以及周期/手动全刷出口。效果设置不写回，竖屏阅读重新使用所选效果；主页水波纹与板级扫描时钟策略不变。
Landscape reading always uses ordinary turns and discards any queued pre-rotation ripple. Ordinary text, reading backgrounds, illustrations and periodic/manual cleanups keep their existing paths. Do not rewrite the preference: portrait uses the selected effect again, and main-page ripple and board clock policy are unchanged.

## 维护与验证 / Maintenance and verification

新增场景先增加意图/属性和固定期望测试，再迁移调用方。新增波形登记来源、用途、基底、构造器回退与实屏依据。产品层禁止直接引用表、派生 getter 或带波形参数的原始出口，也禁止包含内部策略/目录头；工厂 VCOM 路径保留原有低层例外。
Add an intent/attribute and fixed expected tests before migrating a new scene. Register each waveform's source, purpose, base, fallback and panel evidence. Product layers must not reference tables, derivative getters, raw waveform-taking exits or internal policy/catalog headers. Factory VCOM calibration retains its original low-level exception.

```sh
python3 tools/run_reader_baseline.py refresh present quick loop lock navigation display ripple architecture
python3 tools/run_reader_baseline.py
idf.py --preview build
```

refresh 专项覆盖 26 表身份与实际驱动统计、1,280 组策略输入、唯一出口、面积/膨胀、错误透传、无效请求和页面呈现边界。结构检查包含拒绝反例。测试中的目录/硬件替身与真实策略分开，阅读/快捷栏原有输出断言继续有效。
The refresh suite covers 26 table identities/statistics, 1,280 policy inputs, one-exit dispatch, bounds/padding, errors, rejection and page presentation boundaries. Structural checks include rejecting fixtures. Catalog/hardware doubles remain separate from real policy, retaining existing reader/quick-layer output assertions.

波形合并或改参数前，用同一设备、温度、VCOM、电源和固定图案，对比黑白文字互换、16 灰阶、背景正文、插图、时钟、输入候选、快捷栏开合。记录残影、白底回灰、字芯黑度、闪烁及实测延迟，包含多次累积和睡眠/失败恢复。宿主与编译结果不能代替这一步。
Before merging or retuning waveforms, use the same device, temperature, VCOM, power and fixed patterns to compare black/white text reversals, 16 grays, background text, illustrations, clocks, input candidates and overlay open/close. Record ghosting, white drift, glyph darkness, flashing and measured latency, including repeated accumulation and sleep/failure recovery. Host tests and compilation do not replace this step.

## 高压生命周期 / High-voltage lifecycle

高压生命周期由 epdiy 底层统一管理。产品显示出口只在真实扫描前上电；帧缓冲绘制、图片解码、波形准备、无变化返回均不提前上电。完整显示组通过 `display_present_begin/end()` 配对，最外层结束通常主动关电（设置主列表成功 DU 预览沿用原空闲期限）；阅读正文、页脚和顶部属于同一组，内部子输出不逐段关电。显示组可以嵌套，但不会持供电锁等待准备工作，也不会延长空闲期限。
The epdiy layer owns the HV lifecycle. Product display paths power on only before physical scans; framebuffer drawing, image decoding, waveform preparation and unchanged updates do not power on early. Pair complete display groups with `display_present_begin/end()`; the outermost end normally requests immediate shutdown (completed Settings root DU previews keep the existing idle deadline). Reader body, footer and header share one group without power cycling at each sub-output. Groups may nest but neither hold the power mutex during preparation nor extend idle deadlines.

独立的微秒绝对定时器唤醒高优先级任务，在最后一次物理扫描结束后100ms发起空闲关断，作为显示组内停顿或直接使用底层输出时的兜底。普通更新、清屏盲推、开机、锁屏和出厂测试共用这条路径；应用循环、图片解码、书籍加载和OTA显示锁不参与计时。独立显式上电而没有扫描也有100ms期限；重复上电请求、无变化刷新、失败返回和过期通知不延后已有期限。
An absolute microsecond timer wakes an independent high-priority task to request shutdown 100 ms after the last physical scan, covering pauses inside groups and direct low-level output. Normal updates, blind clearing pulses, boot, lock screens and factory tests share this fallback. The application loop, image decoding, book loading and OTA display lock do not own the deadline. Explicit standalone power-on without a scan also expires after 100 ms; repeated on requests, unchanged updates, failed draws and stale notifications do not extend an existing deadline.

实际扫描与关断共用专用递归锁，扫描进行期间不截断波形。下一次扫描在锁内重新确认供电；扫描结束立即通过GPIO撤MODE/XOE，再开始空闲计时。关断命令失败时保留“可能带电”状态，5ms后重试；成功仅表示扩展口接受了关断写入。关断未确认时开始新刷新，须先确认关闭并重新完整上电，不复用不确定供电。马达与供电位使用原子状态，获得I2C事务锁后才形成OUT0快照，防止排队的马达写入恢复过期供电位。
Physical scanning and shutdown share a dedicated recursive mutex so active waveforms are never cut off. Each new scan ensures power under that lock; completion immediately lowers MODE/XOE through GPIO and starts idle timing. An unconfirmed shutdown retains the possibly-powered state and retries after 5 ms. Success means the expander accepted the shutdown write. A new scan after unconfirmed shutdown must confirm off and fully repower, rather than reuse uncertain power. Motor and power bits use atomic state, and OUT0 is sampled only after taking the I2C transaction lock so queued motor writes cannot restore old power bits.

板级关断顺序为：GPIO拉低XOE/MODE，等待至少12µs，再发布并写入VCOM/PWRUP关闭位，等待原有2ms，最后关闭WAKEUP。供电关闭位在12µs等待后才可被马达等共享扩展口写入者看到，避免并发写入提前断轨。VCOM参数和波形数据不由该机制修改。
Board shutdown lowers XOE/MODE through GPIO, waits at least 12 µs, publishes and writes VCOM/PWRUP off, waits the existing 2 ms, then disables WAKEUP. Shared expander writers such as the motor see the off bits only after the 12 µs wait, preventing concurrent writes from disabling rails early. This mechanism does not alter VCOM parameters or waveform data.

设置模块写事务及联网/TF OTA在Flash写入前调用 `epd_flash_begin()`：确认关电后持供电锁直到 `epd_flash_end()`，期间新扫描等待。确认失败则禁止写入并返回失败；仅成功的begin需要同任务配对end。锁顺序固定为显示/OTA锁→供电锁→I2C，不得持供电锁再请求显示锁。初始化前允许调用，但屏幕初始化/销毁必须与写入串行；保护不覆盖所有其他模块的NVS或系统内部Flash写入。
Settings write transactions and online/card OTA call `epd_flash_begin()` before flash access: confirm shutdown and hold the power mutex until `epd_flash_end()`, blocking new scans meanwhile. Failed confirmation forbids writing and returns failure; only a successful begin is paired with end on the same task. Lock order is display/OTA -> power -> I2C; never request the display lock while holding the power mutex. Calls before display initialization are allowed, but initialization/teardown must serialize with writes. This protection does not cover every other module's NVS or internal system flash writes.

100ms是空闲关断的软件期限，不能等同于实际高压已在100.000ms降到零。RTOS调度、共享I2C占用、总线故障和未接入保护的Flash操作仍可能造成延迟；诊断开关 DISPLAY_POWER_DIAG 记录期限、处理开始、完成和延迟，显示组提前关电时延迟可以为负值，均不能替代引脚或电压测量。若需要故障条件下也有严格电气上限，现有I2C扩展口控制路径需要独立硬件关断支持。
The 100 ms idle deadline is a software limit, not proof that physical voltage reaches zero at exactly 100.000 ms. RTOS scheduling, shared I2C contention, bus faults and unguarded flash operations can still delay it. DISPLAY_POWER_DIAG records deadlines, processing start, completion and lateness; early group shutdown can produce negative lateness. Logs do not replace pin or voltage measurements. A strict electrical limit under faults requires independent hardware shutdown support beyond the present I2C expander path.

## 显示与触摸坐标 / Display and touch coordinates

显示使用面板默认居中位置，不做软件平移。屏内触点只随阅读方向旋转，屏外三键坐标不变。旧固件的本机偏移不参与启动、解锁或备份恢复；清理规则见[持久化契约](../guides/PERSISTENCE.md)。启动仍在供电守卫内建立白底，再呈现开机图；不得将旧锁屏图当作差分基准。
The display uses the centered panel coordinates without software translation. Only on-panel contacts rotate with reading orientation; physical keys stay fixed. Legacy offsets never affect boot, unlock or restore; see the [persistence contract](../guides/PERSISTENCE.md). Boot still establishes a white baseline under the power guard before presenting the splash, never using cached lock art as a differential baseline.

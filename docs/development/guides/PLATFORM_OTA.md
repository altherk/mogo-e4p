# Mogo 平台 OTA 发布

1. 在 mogo-platform 后端设置 `MOGO_INTEGRATION_FIRMWARE_TOKEN` 为至少 32 字符的随机密钥，并通过 HTTPS 部署；确认机器接口没有其他入口绕过认证。
2. 在本仓库 GitHub Actions 的变量中设置 `MOGO_PLATFORM_URL`（HTTPS 网站根地址），在 Secrets 中设置 `MOGO_FIRMWARE_SUBMISSION_TOKEN`（与网站相同），并按[正式发布契约](RELEASE.md)配置 `MOGO_CLOUDZAO_INTEGRATION_ID`。限制有权创建或移动发布标签的人，避免不可信代码借发布工作流读取密钥。
3. 推送 `v1.2.3` 或 `v1.2.3-rc1` 标签。工作流以 ESP-IDF 6.1 的 ESP32-S31 产品配置构建；普通版本进入 stable，rc 版本进入 beta。设备默认读取 stable，beta 不会自动推送给默认设备。
4. 在网站后台检查版本、来源、文件、更新说明和最低基础版本后手动发布。第一次使用联网升级的设备可能需要先通过网页或 TF 卡安装包含升级入口和正确分区布局的引导版本。
5. 在真实设备上验证升级、断网恢复、数据保留后再宣布可用。轮换草稿提交令牌时同步更新网站和 GitHub Secret；OTA 签名私钥不属于提交令牌。不要把密钥提交到仓库。

## 分段与恢复 / Stages and recovery

执行命令和计时见[正式发布契约](RELEASE.md)。同一标签串行，不取消前次提交。`build` 只编译一次并验证原命令重链接，封存候选固件、配置和实际托管组件；`host` 在五个独立检出中分别校验候选 SHA-256、执行完整基线的互斥子集和分配的独立测试，保留严格编译器、ASan/UBSan 与 30 秒静默上限。`verify` 从验证提交重新枚举所有套件，五组成功凭证、候选、源/工作流/夹具 SHA、补丁和应用摘要一致才产生正式 `firmware`。`submit` 不检出源码，核对该归档 ID 和摘要，只有上传步骤获得平台令牌。`candidate-*`、`checked-*`、失败诊断和提前可见的 LGPL 归档都不能单独证明可发布。

经授权且输入不变时，网络或单组暂态故障优先 `gh run rerun "$RUN" --failed`，不重跑已成功的构建；分组失败看对应 `ota-host-regressions-<分组>-<尝试>`。平台超时先查询草稿，已写入或状态未知时不要重复 POST。输入变化、证据过期或构建已留同名正式附件且需重建时，核实是否已经分发，必要时另开新 run，不跨 run 混用。已发布的 tag/附件不得改变。

Build once, validate five isolated shards, verify exact coverage and provenance, then submit the verified archive from a separate job. Retry failed jobs only for unchanged inputs and inspect ambiguous draft writes first. A new run requires new evidence. Never use the candidate or early LGPL artifact alone as approval.

既有标签的宿主测试夹具失效时，可从当前工作流手动重试原标签，并将 `validation_commit` 指定为已提交修复的完整 SHA。入口拒绝该提交在 `tools/` 以外的任何差异；正式构建仍使用原标签的干净源码，完整宿主回归在独立检出中运行。验证前后核对应用摘要与两份源码身份，保存验证提交、差异补丁和 `validation-provenance.json`。不得借此改变产品实现或移动标签。
When only the tagged host harness needs repair, retry the unchanged tag with an exact committed `validation_commit`. Reject every difference outside `tools/`, build clean tagged sources and run the full host suite in a separate checkout. Verify source identities and the application digest afterward, preserving the validation commit, patch and provenance. This cannot change product implementation or move a tag.

## 发布附件与 LGPL / Release assets and LGPL

正式标签工作流保留两组同源产物：`firmware-<tag>-<run>` 用于 USB、TF 与 OTA；`lgpl-relink-<tag>-<run>` 保存静态库、应用入口目标文件、链接脚本、工具链响应文件与 specs、原始链接命令、工具链标识与实际使用的托管组件源码。工作流先执行原链接命令并逐字节比较 ELF；不通过就不提交 OTA 草稿。
Official tag runs preserve firmware delivery inputs and a separate LGPL relinking artifact with static libraries, the application entry object, linker scripts, toolchain response files and specs, the original link command, toolchain identity and managed-component sources. The original command must reproduce the ELF byte for byte before OTA draft submission.

GitHub Release 不再手动附加整仓源码包。发版前须确认对应标签源码和同次构建的可重链接材料另有长期可访问的获取途径，在 USB 包和发布说明中标注获取方式。材料包括实际使用的第三方源码与许可、静态库和应用目标代码、原工作目录、IDF 环境和重链接步骤，不包含生成的 CloudZao 接入 ID 头文件。不能只保留有期限的 Actions artifact 或仅提供固件；材料未准备好时不要开始公开分发。本仓库其他许可条款不限制第三方许可保障的修改、调试和重新链接权利。
Do not manually attach a repository source bundle to GitHub Release. Before publishing, verify durable access to the tagged corresponding source and same-build relinking materials, and document access in the USB bundle and release notes. Supply the third-party source and licenses, libraries and application objects, original working directory, IDF environment and relinking instructions, excluding the generated CloudZao integration header. Expiring Actions artifacts or firmware alone are insufficient; do not distribute publicly before the materials are ready. Preserve third-party modification, debugging and relinking rights.

## 签名线路 / Signed route

为解决部分网络无法访问官网的问题，签名模式把**传输站点**与**发布决定**分开。1.3.4 起发布构建必须启用。旧客户端继续只读官网 `update.json`，旧地址和管理员发布审核不变。首个支持版必须先通过原路线或可信离线升级方式安装一次。不能通过服务器重定向为旧设备增加验签、备用站或续传能力。

1. 平台先部署兼容后端，确保 `GET https://mogo.mantake.shop/api/v2/ota/devices/mogo-e4p/signed/stable.json` 可匿名获取官方决定，具备准确 Content-Length、no-store、无重定向。多实例共享同一序号库和密钥配置；不要还原旧序号。
2. 为发布构建配置仓库级 Actions **Variables** `MOGO_OTA_SIGNER_HEX` 与 `MOGO_OTA_BACKUP_HEX`。两者均为独立的 P-256 SEC1 非压缩公钥（`04` 开头的 130 位小写十六进制）；由 `tools/ota_signer_config.py` 分角色固定 DER SPKI 的 SHA-256，1.3.4 起发布构建两者均空、单缺、重复、错位、无效或指纹不符均失败。普通开发构建两者均空仍可使用原线路。严禁上传签名私钥、CNB 令牌到固件仓库。首个支持版和之后每次构建都须核对签名选项与公钥指纹。日常签名私钥和镜像令牌只在平台侧使用，备用私钥独立保管，均不复用主题签名密钥。
3. 超级管理员启用镜像后，无需逐版重开或手工上传 CNB。平台只处理 `mogo-e4p/stable` 已发布的有效正式版。复用同一 BIN，校验完整下载和非零 Range，再回读 CNB `main:ota/mogo-e4p/stable.json`。仅在同步成功后官网授权该镜像。首版公告独立提供版本、摘要、大小、源码/重链接材料和兼容迁移说明；不能把应用 BIN 当整机包。发布前须完成原失败网络和真机断线、恢复、撤回演练。
4. 官网优先。网络失败、截断、408/429/5xx 才换站；证书、验签、目标、时效、权限拒绝和暂停不得绕过。备用清单固定 `https://cnb.cool/mogo-ota/mogo-e4p/-/git/raw/main/ota/mogo-e4p/stable.json`。应用附件仅允许同仓 `v<版本>/mogo-e4p-update-<版本>.bin` 和一次 `302` 到 `https://asset.cnb.cool/assets/t/<标识>`。只在本次下载内跨站续传，偏移不符或返回整包立即停止；仍验头、大小、全量 SHA-256 和非活动槽。自动检查不自动安装。
5. schema 2 外层为 `schema/kid/payload/sig`。验签输入为 `mogo-ota-v2`、NUL、`primary` 或 `backup`、NUL、原始 payload；ECDSA P-256/SHA-256，64 字节 `r||s`，payload 与 sig 为无填充 base64url。载荷限定设备、渠道、`seq`、`issued_at`、`expires_at`（UTC 秒）、`state`；仅 `active` 包含 `cnb_enabled` 和原 schema 1 的 `release`。`paused` 无下载字段。独立 NVS 保存水位与摘要，拒绝回退和同序号不同内容。授权最长 72 小时，离线镜像无法即时撤回；停发签名线路不影响旧客户端，旧版须另行下架。更换签名密钥前须先部署能验证备用公钥的版本。
6. 每次下载随机生成独立 UUID，只有官网下载请求携带 `X-Mogo-Ota-Task`。备用下载接受有效响应后本地暂存补报，最多 4 条、7 天，每次官网清单成功时最多补报一条。按任务统计请求活动，不代表安装成功；长期不上线会漏计。不得把 CNB 站点计数另加到官网总数。

The optional transport carries only signed stable decisions and identical app bytes. Keep the original feed for legacy devices. Verify both public keys, cross-origin resume and withdrawal on target networks and hardware before rollout. Anonymous task receipts are best-effort, not proof of installation.

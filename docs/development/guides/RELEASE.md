# 正式发布契约 / Release Contract

本页是版本标签、发布命名和同源交付的权威；平台草稿操作见[平台 OTA](PLATFORM_OTA.md)。发布前仍须有本次发布授权。
This is the authority for tags, naming and consistent delivery; platform draft operations are separate and each publication requires authorization.

### OTA 版本更新日志 / OTA release notes

每次用户要求创建 OTA 版本标签时，基于上一个对应发布版本到本次提交的实际差异，先整理准确的中文更新日志，写入 `docs/ota-release-notes/<版本号>.txt` 并与代码一起提交，然后再创建版本标签。日志以 UTF-8 编码，去除首尾空白后不得为空或超过 383 字节；不要虚构功能、修复或验证结果。标签构建自动读取对应文件，随固件提交到平台草稿；发布仍须管理员审核。已存在的版本或标签不得覆盖或重新指向。

For each OTA version tag, summarize actual changes since the appropriate previous release in `docs/ota-release-notes/<version>.txt`, commit it before tagging, and keep the nonempty UTF-8 text within 383 bytes. Never invent changes or verification. The workflow submits it with the firmware draft; an administrator still reviews and publishes. Do not overwrite existing versions or move tags.

### 30 分钟发布路径 / 30-minute release path

从收到明确发布请求计时，涵盖预检、正式 CI、GitHub Release、平台草稿与公开状态核对，不计管理员审核和未获授权的设备操作。目标分配：0–4 分钟预检与打标，4–15 分钟构建和回归，15–25 分钟材料与分发，25–30 分钟核验和恢复余量。排队、重试也计时；第 25 分钟仍有阻塞就报告原因，不再盲开新 run。到 30 分钟保留断点、报告缺口，未经确认不继续新写入；不取消进行中的远端写入，不跳过门禁或把未完成写成成功。
Start the clock at authorization. Include queues and retries, not human approval or unauthorized device work. Budget 4 min for preflight, 11 for CI, 10 for delivery and 5 for verification/recovery. Report blockers at minute 25 and checkpoint at 30 without cancelling in-flight writes or weakening gates.

1. 按[上手指南](../../ONBOARDING.md)激活固定 IDF、Python 与 CLT。确认版本、当前 `origin`、源树、远端标签/Release/平台版本无冲突，已具备当前依赖及 Docker 的 CI 同摘要 `linux/amd64` 镜像。先运行 `python3 tools/release_checks.py --preflight "$VERSION"`（不带 `v`），检查中文日志、易失效阅读夹具和八个独立入口；独立入口不借用基线的强制头文件。自 1.3.4 起快检另跑 `ota_release_gate`；打标前再运行 `python3 tools/ota_signer_config.py --check-github`，只读核对当前 `origin` 的两枚 Actions 公钥。受影响区域另补定向验证。先修失败再提交和推标签。`--plan` 只输出套件分组，不执行测试。普通分支构建不作正式来源，也不串行等待两轮 CI。
2. 明确授权推送标签后锁定唯一 `ota-submit.yml` 的 `RUN`（数字 ID），不要再 dispatch。下列命令在仓库根目录运行；各阶段只写 `build/`，不创建 Git 引用、上传或部署。第一条在排队或构建时跑；第二条在 `build` 成功且 `host` 运行时跑；第三条仅在整轮成功后跑。预取不是放行。`--baseline` 必须在本次官网上线前保存旧版清单；重新执行时不能以新版覆盖旧证据。1.3.4 起 stable 的 `--baseline` 同时验签旧清单并保存序号与签发时间，供新版防回退核对。

```sh
TAG="v$VERSION"; B="build/release-$VERSION-$RUN"
python3 tools/release_fetch.py "$TAG" "$RUN" --baseline
python3 tools/release_fetch.py "$TAG" "$RUN" --prefetch
python3 tools/release_fetch.py "$TAG" "$RUN"
python3 tools/release_materials.py "$B"
```

3. `release_fetch.py` 仅从当前 GitHub `origin` 对应的正式 run 按精确名称读取，校验大小、SHA-256、来源和解包内容；分片超时后重跑同一命令续传。只有本机已获准且在线时，才可按次设置 `RELEASE_ARTIFACT_PROXY=http://127.0.0.1:<端口>`，首次分片失败后仅切换剩余下载，不改全局代理。`release_materials.py` 以同摘要镜像、原始路径和标签源码离线重链接，生成 `materials/` 与核验记录。已有成功记录直接复用，不重新重链接。Docker 镜像缺失或配置不符时停下，不换浮动镜像。
4. 仅在本次正式分发授权内，确认 `refs/heads/codex/relink-$VERSION` 不存在，将 **`$B/materials/` 内容作为独立 Git 根**，只提交 `chunks/`、`README.md`、`SHA256SUMS`、`INPUT_SHA256SUMS`、`RELINK_ARCHIVE.sha256`，遵守中文提交规范，在同一 `origin` 创建该新引用。不把父项目、日志或 `.git` 内容混入；不强推，不替换既有引用。写入失败先查远端，已存在则仅接受已核实的同一提交。取得完整 `MATERIAL_COMMIT` 后执行：

```sh
python3 tools/release_bundle.py "$B" "$MATERIAL_COMMIT"
(cd "$B/delivery/assets" && shasum -a 256 -c SHA256SUMS)
```

5. 当前打包入口仅适用于 stable、未改变的基础布局和新建的 DRAFT。工具匿名核对材料公开引用和完整 Git 树、来源、主题镜像、兼容性、USB 部件及许可，原子生成 `delivery/{assets,web-stage,release-body.md,packaging-result.json}`；不覆盖现有目录。`web-stage` 仅为本地核验，不能覆盖线上链接。按下文契约检查说明，在同库创建 GitHub 草稿，按返回的 ID 上传六项并比对文件名、大小与摘要后再公开；若已有部分附件，仅补缺失项。上传后执行 `python3 tools/release_verify.py "$B" "$RELEASE_ID" --draft`，公开后去掉 `--draft` 再执行，按 ID 与匿名 tag 核对六个附件及平台清单（不代表设备或全部公网字节验收）。摘要缺失时停止并单独核验文件。官网/TF/OTA 依管理员审核状态如实报告。rc、布局迁移、复用的草稿或来源冲突需单独核实，不自动放行。

Run the preflight before tagging. Capture the old public baseline during the build and prefetch LGPL inputs while isolated tests run. After success, fetch verified inputs and replay the link offline. Publish only the separate materials tree under an authorized new ref, then verify it anonymously and stage the six stable assets. These scripts neither push nor deploy; human approval remains separate. For failed jobs see [平台 OTA](PLATFORM_OTA.md).

### 双通道发布检查 / Dual-channel release checks

- **构建**：1.3.4 起 `ota-submit.yml` 使用工作流提交固定的公钥检查工具。编译前核对两枚公钥，编译后核对 `sdkconfig.h`、应用内公钥、官网和 CNB 路径及 5 MiB 槽位上限。打包再次检查同一产物，在 `release-provenance.json` 记录 `signedOta` 公钥指纹，在说明中给出旧版迁移方式。勿临时生成替代密钥、关闭签名或另编 CNB 包。rc 仍只提交 beta 草稿，不镜像 beta。
- **审核**：GitHub 草稿、六个附件、平台草稿与人工审核的步骤不变。`targetPublic: false` 仅表示官网仍在旧版，不表示 CNB 已验收。管理员在官网发布 stable 后，平台自动同步；在后台核对目标版本、`MIRROR`、`SYNCED`、失败次数为零。不要在 GitHub Actions 中直接写 CNB。
- **审核后必跑**：`python3 tools/release_verify.py "$B" "$RELEASE_ID" --require-public`。核对旧协议与签名清单、签名时效和序号推进、官网应用 HEAD、CNB Raw 原始字节、完整 BIN 摘要和末尾 16 字节 206 续传。要求 `targetPublic: true` 和 `signedOta.rangeVerified: true`。官网已上线但同步未完成时只重试核验；若持续失败，检查平台镜像状态与错误，禁止重发标签、覆盖附件或重复提交草稿。未授权不调整镜像模式。
- **独立巡检**：`python3 tools/ota_release_verify.py` 用 Actions 公钥与当前 GitHub 发布附件核验线上 stable，不依赖本地发版目录，不代替同次构建和基线核对。两种联网验收都会真实请求 CNB 附件，不向官网补报设备下载；不代表已完成真机升级。首次发布前仍须完成[真机和故障演练](PLATFORM_OTA.md#签名线路--signed-route)。

From 1.3.4, release builds must contain both pinned keys. After administrator approval, the platform mirrors the same stable app. Require public verification of the signed decision, replay watermark, matching CNB bytes and resumed download. Retry verification, not publication.

### 正式版发布 / Official releases

GitHub Release 只手动上传经验证的固件、USB 刷机包、校验值和构建来源文件；不制作、不上传整仓源码包或包含源码的自定义附件。此规则不影响 GitHub 按 tag 自动生成的 `Source code (zip)` / `Source code (tar.gz)` 链接，也不取消单独的 LGPL 合规和重链接验证。
Manually attach only verified firmware, USB flash bundles, checksums and build provenance. Do not create or attach a repository source bundle or other custom asset containing source. This does not affect the `Source code (zip)` and `Source code (tar.gz)` links GitHub generates from the tag, or separate LGPL compliance and relinking checks.

正式制品仅从干净的版本标签构建，启用 `-D MOGO_PUBLIC_RELEASE=ON`；只有 `Build and submit OTA firmware` 的构建步骤从 GitHub Actions Secret `MOGO_CLOUDZAO_INTEGRATION_ID` 注入 CloudZao 接入 ID。发版前由维护者在仓库 `Settings → Secrets and variables → Actions` 配置该 Secret，并限制发布标签的写权限。缺少或格式无效时构建失败；产物检查确认应用 BIN 已包含 ID，才继续打包与提交。相同应用 BIN 供 OTA、TF、USB 和官网刷机使用，不用无 ID 的普通 CI 构建代替。
Build release artifacts only from a clean version tag with `-D MOGO_PUBLIC_RELEASE=ON`. The firmware build step of `Build and submit OTA firmware` injects the ID from the GitHub Actions secret `MOGO_CLOUDZAO_INTEGRATION_ID`. Before releasing, the maintainer sets the secret in Settings → Secrets and variables → Actions and restricts who can write release tags. Invalid or missing values fail the build; verify the application BIN contains the ID before packaging and submission. Reuse that application BIN for OTA, TF, USB and the web flasher; never substitute a normal CI build without an ID.

接入 ID 不写入源码、sdkconfig、发布日志或编译命令；只在 build 下生成临时头文件，该文件不得打包。接入 ID 可从正式固件和同次构建的目标代码中提取，因此不是设备令牌，也不能拿设备令牌或开发者密钥代替。
Keep the ID out of sources, sdkconfig, release logs and compiler command lines. Do not package the temporary header generated in the build tree. The ID is extractable from release firmware and the corresponding object code; never substitute a device token or developer key.

用户 2026-11-03 确认：今后提到「发布版本」，均指发布到本仓库当前 `origin` 远端，替代此前固定的旧发布仓库；发布前核对 `git remote get-url origin`，当前为 `chopper1026/mogo-e4p`。推送代码，创建并推送对应版本的 Git tag，触发 OTA 网站的固件草稿构建与提交，并在同一远端创建 GitHub Release。附上经验证的 TF/OTA 应用 Bin、完整 USB 刷机包、SHA-256 校验值和简要更新日志；所有附件与 OTA 提交必须来自同一次正式构建。OTA 草稿仍须管理员审核发布，不得把草稿提交成功视为已经上线。
Per the user's 2026-11-03 decision, "publish a version" means publishing to this repository's current `origin`, replacing the previously fixed legacy release repository. Check `git remote get-url origin` before publishing; it currently points to `chopper1026/mogo-e4p`. Push the code and a matching Git tag to trigger the OTA website's draft build/submission, and create a GitHub Release in the same remote repository. Attach the verified TF/OTA application Bin, complete USB flash bundle, SHA-256 checksums and brief release notes; all attachments and the OTA submission must come from the same official build. OTA drafts still require administrator review and publication; successful submission does not mean they are live.

用户 2026-11-04 确认 GitHub Release 的展示与命名规范如下；`<版本号>` 不含 `v`，Git tag 仍使用 `v<版本号>`（例如 `v1.0.3`）。
Per the user's 2026-11-04 decision, use the following GitHub Release presentation and naming rules. `<version>` excludes `v`; Git tags remain `v<version>` (for example, `v1.0.3`).

| 项目 / Item | 格式 / Format | 1.0.3 示例 / Example |
| --- | --- | --- |
| Release 标题 / Release title | `mogo E4p <版本号>` / `mogo E4p <version>` | `mogo E4p 1.0.3` |
| TF/OTA 应用镜像 / TF/OTA application | `mogo-e4p-update-<版本号>.bin` / `mogo-e4p-update-<version>.bin` | `mogo-e4p-update-1.0.3.bin` |
| USB 单文件整机镜像 / Single-file USB image | `mogo-e4p-<版本号>-full.bin` / `mogo-e4p-<version>-full.bin` | `mogo-e4p-1.0.3-full.bin` |
| 完整 USB 刷机包 / Complete USB bundle | `mogo-e4p-<版本号>-usb.zip` / `mogo-e4p-<version>-usb.zip` | `mogo-e4p-1.0.3-usb.zip` |

Release 说明按更新日志、下载、验证组织，下载文件名与实际附件、包外 `README.txt`、`SHA256SUMS` 保持一致，保留 `release-provenance.json` 构建来源。保留当前目标硬件与刷写方式说明，不再添加「不适用于旧ESP32-S3设备」一句。以上仅调整 GitHub Release 的标题、下载文件名及说明，不改变固件界面品牌、目标硬件、构建部件名、备份文件名、内部协议或官网/OTA 地址；未经用户明确要求，不更名或替换已经发布的附件。
Organize Release descriptions as updates, downloads and verification. Keep download names consistent across assets, the outer `README.txt` and `SHA256SUMS`, and retain build provenance in `release-provenance.json`. Describe the current target hardware and flashing methods without adding the old ESP32-S3 exclusion sentence. These rules affect only GitHub Release titles, download filenames and descriptions, not firmware UI branding, hardware targets, build component names, backup filenames, internal protocols or website/OTA URLs. Do not rename or replace published assets without an explicit user request.

包含 TXT 旧编码映射的新制品，须随二进制提供或在配套发布说明中链接 [WHATWG BSD-3-Clause 声明](../../../licenses/WHATWG-Encoding-BSD-3-Clause.txt)；不替换历史包。
For new binaries containing the legacy TXT maps, reproduce the WHATWG BSD-3-Clause notice with the artifacts or link it in their accompanying release documentation. Do not replace historical bundles.

GitHub Release 与官网刷机、TF 下载和联网 OTA 同步发布。保留官网现有刷机清单、固件及版本下载地址；OTA 保留官方 HTTPS 主站；[签名线路](PLATFORM_OTA.md#签名线路--signed-route)自 1.3.4 起是发布构建的必检项，CNB 只运送官方批准的 stable 清单与同源应用包。核对三种交付的版本、大小、校验值和基础包兼容性，避免影响正在刷机或升级的用户。本地测试仍只生成本地包，不创建正式 Release。
Publish GitHub Releases alongside the web flasher, TF downloads and online OTA. Preserve existing website manifests, firmware and versioned download URLs; keep the official HTTPS primary. From 1.3.4, release builds require signed stable OTA and post-approval mirror verification. Verify matching versions, sizes, checksums and base-layout compatibility across the deliveries so ongoing flashes and updates remain valid. Local tests remain local bundles without official Releases.


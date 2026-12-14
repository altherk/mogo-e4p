#pragma once
#include "ota_online.h"

#define OTA_V2_PRIMARY "https://mogo.mantake.shop/api/v2/ota/devices/mogo-e4p/signed/stable.json"
#define OTA_CNB_ROOT "https://cnb.cool/mogo-ota/mogo-e4p/-/"
#define OTA_V2_BACKUP OTA_CNB_ROOT "git/raw/main/ota/mogo-e4p/stable.json"

typedef struct {
    uint64_t seq;           ///< 渠道水位。/ Channel sequence.
    int64_t issued;         ///< 最近签发时间。/ Last authenticated issue time.
    int64_t expires;        ///< 旧站回读时的授权上限。/ Expiry for a stale-primary retry.
    uint8_t mirror;         ///< 已验证的备用许可。/ Authenticated mirror eligibility.
    uint8_t digest[32];     ///< 签名内容摘要。/ Signed payload digest.
} ota_floor_t;
typedef struct {
    ota_floor_t floor;      ///< 仅对已认证决定持久化。/ Persist authenticated decisions only.
    int64_t issued, expires; ///< 授权时间窗。/ Authorization window.
    bool paused, mirror;    ///< 停发决定和镜像许可。/ Pause and mirror permission.
} ota_decision_t;
/// 不访问网络或存储；拒绝未知密钥和非本机稳定渠道。/ Verify known keys and the stable E4P channel without I/O.
bool ota_signed_verify(const char *wire, size_t length, const char *primary, const char *backup,
                       int64_t now, ota_decision_t *decision, pico_release_t *release);
/// 禁止同序号不同内容和回退。/ Reject conflicts and rollback.
bool ota_floor_accepts(const ota_floor_t *stored, const ota_floor_t *incoming);
/// 只允许 CNB 附件的一次固定跳转。/ Allow only the fixed CNB asset hop.
bool ota_asset_location(const char *url);

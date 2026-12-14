#pragma once
#include "ota_signed.h"

typedef struct {
    char id[37];           ///< 随机任务号，不标识设备。/ Random per-transfer UUID, not a device ID.
    char version[33];      ///< 目标正式版本。/ Target stable release.
    bool switched;         ///< 是否由官网切换。/ Whether the official route was attempted first.
    int64_t created;       ///< 用于本机淘汰，不上报。/ Local eviction only, never transmitted.
} ota_receipt_t;
/// 官网序号暂时落后时只允许已授权设备重查镜像。/ Retry stale primary only under a live mirror grant.
bool ota_floor_retry(const ota_floor_t *incoming, int64_t now);
/// 持久化已验签的水位。/ Commit an authenticated sequence floor.
bool ota_floor_commit(const ota_floor_t *incoming);
/// 生成匿名下载任务。/ Create an anonymous download task.
void ota_receipt_init(ota_receipt_t *event, const char *version);
/// 仅排队备用线路下载，失败不阻止升级。/ Queue only mirror attempts, without blocking an update on failure.
void ota_receipt_queue(const ota_receipt_t *event);
/// 每次官网检查最多补报一项。/ Retry at most one item per official check.
bool ota_receipt_peek(ota_receipt_t *out);
/// 仅移除当前确认的任务。/ Drop only the acknowledged task.
void ota_receipt_ack(const char *id);

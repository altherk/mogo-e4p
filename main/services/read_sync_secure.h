// 单个前台连接独占双向计数器，明文长度有界。/ A foreground connection owns its directional counters and bounds plaintext sizes.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define RS_FRAME 4096
typedef bool (*rs_io_t)(int fd, void* data, size_t len, bool writing);
typedef struct {
    int fd;
    rs_io_t io;
    uint32_t key, tx_seq, rx_seq;
    bool host;
    bool offer_structural_positions; ///< 本端可通告结构进度扩展 / Local endpoint can advertise structural progress
} rs_link_t;
/// 协商一次性加密会话（不认证设备身份）；失败后关闭。/ Establish an encrypted session without peer authentication; close on failure.
bool rs_pair(rs_link_t* link, bool host);
/// 发送或接收一帧；长度必须精确匹配。/ Send or receive one authenticated frame of the expected size.
bool rs_message(rs_link_t* link, void* data, size_t len, bool writing);
/// 销毁密钥；调用者负责关闭文件描述符。/ Destroy the key; caller owns the descriptor.
void rs_link_close(rs_link_t* link);

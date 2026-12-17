// 以种子重建本轮顺序，不保存文件清单。/ Replay the seeded order without persisting a file list.
#include "wallpaper_order.h"
#include <strings.h>

static uint32_t shuffle_step(uint32_t x) {
    x ^= x << 13;
    x ^= x >> 17;
    return x ^ (x << 5);
}
static void build_order(wallpaper_order_t *o) {
    o->count = 0;
    for (int i = 0; i < o->total; ++i)
        if (!strncasecmp(o->items[i].path, WALLPAPER_DIR "/", sizeof(WALLPAPER_DIR)))
            o->indices[o->count++] = i;
    if (!o->state.shuffle) return;
    uint32_t seed = o->state.seed;
    for (int i = o->count - 1; i > 0; --i) {
        seed = shuffle_step(seed);
        int j = seed % (i + 1);
        int tmp = o->indices[i];
        o->indices[i] = o->indices[j];
        o->indices[j] = tmp;
    }
}
void wallpaper_order_begin(wallpaper_order_t *o, const lock_image_item_t *items, int total,
                           int *indices, wallpaper_rotation_t state, const char *current) {
    *o = (wallpaper_order_t){.items = items, .total = total, .indices = indices, .state = state};
    build_order(o);
    if (state.position >= (unsigned)o->count) o->state.position = 0;
    for (int i = 0; i < o->count; ++i) {
        if (!strcasecmp(items[indices[i]].path, current)) {
            o->at = i;
            return;
        }
    }
    o->state.position = o->state.used = 0;
}
void wallpaper_order_next(wallpaper_order_t *o) {
    o->state.used = 0;
    if (o->state.shuffle && ++o->state.position >= (unsigned)o->count) {
        // 切轮时从不同图片开始，保留完整新排列，重启可按路径继续。
        // Start on a different image without altering the permutation, so a reboot can resume by path.
        int last = o->indices[o->at];
        o->state.position = 0;
        o->state.seed = shuffle_step(o->state.seed);
        build_order(o);
        o->at = o->count > 1 && o->indices[0] == last ? 1 : 0;
    } else {
        o->at = (o->at + 1) % o->count;
    }
}

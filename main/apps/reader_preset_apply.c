#include "reader_preset_apply.h"
#include "font/ttf_font.h"
#include "settings/settings.h"
#include "ui/ui_reader_background.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static bool regular_face_file(const char *path) {
    struct stat st;
    return path[0] && stat(path,&st)==0 && S_ISREG(st.st_mode);
}

// 空设置与内置字体的运行时标识等价，不重载同一字体。/ Empty settings and the built-in token are equivalent; do not reload the same face.
static bool open_face(const char *path) {
    const char *target=ttf_font_path_is_builtin(path)?TTF_FONT_BUILTIN:path;
    return (ttf_font_ready() && !strcmp(ttf_font_path(),target)) || ttf_font_open(target)==ESP_OK;
}

static bool restore_preset(const reader_preset_t *previous,const char *previous_font,size_t anchor,
                           bool night,bool reload_chapter,const reader_preset_apply_ops_t *ops) {
    if (ops->has_body()) {
        const bool font_ok=open_face(previous_font);
        ops->preview(previous);
        if (!night) {
            const char *path=app_settings_book_background_path();
            if (path[0]) (void)ui_reader_background_prepare(path);
            else ui_reader_background_release();
        }
        if (font_ok && ops->rebuild(ops->context,anchor,reload_chapter)) {
            ops->release_images();
            ops->finish();
            return true;
        }
    }
    reader_preset_preview_settings(previous);
    return false;
}

reader_preset_apply_result_t reader_preset_apply(reader_preset_t *target,size_t anchor,bool night,
                                                bool can_reload_embedded,bool embedded_active,
                                                const reader_preset_apply_ops_t *ops) {
    reader_preset_t previous;
    reader_preset_capture_current(&previous,NULL);
    char previous_font[TTF_FONT_PATH_MAX];
    snprintf(previous_font,sizeof(previous_font),"%s",ttf_font_path());
    reader_preset_apply_result_t result={.status=READER_PRESET_LAYOUT_FAILED,.background_available=true};
    bool restore_chapter=false;
    // 保存尚未落盘的旧书位，再试排会改变当前页的设置。/ Checkpoint the old position before a trial can change the active page.
    ops->checkpoint();
    reader_preset_sanitize(target);

    if (night) {
        result.night_locked=target->guide.level[BOOK_GUIDE_INK]!=previous.guide.level[BOOK_GUIDE_INK] ||
                            target->antialias!=previous.antialias || target->hide_images!=previous.hide_images ||
                            strcmp(target->background_path,previous.background_path)!=0;
        target->guide.level[BOOK_GUIDE_INK]=previous.guide.level[BOOK_GUIDE_INK];
        target->antialias=previous.antialias;
        target->hide_images=previous.hide_images;
        memcpy(target->background_path,previous.background_path,sizeof(target->background_path));
    }
    const bool builtin=ttf_font_path_is_builtin(target->font_path);
    result.font_available=(builtin || regular_face_file(target->font_path)) && open_face(target->font_path);
    if (!result.font_available) {
        if (builtin || !open_face("")) goto rollback;
        target->font_path[0]=0;
    }
    if (!night) {
        if (target->background_path[0])
            result.background_available=app_settings_book_background_path_valid(target->background_path) &&
                                        ui_reader_background_prepare(target->background_path);
        if (!result.background_available) target->background_path[0]=0;
        if (!target->background_path[0]) ui_reader_background_release();
    }
    const bool reload_chapter=can_reload_embedded && (target->book_fonts!=0)!=embedded_active;
    ops->release_images();
    ops->preview(target);
    // 未采用的候选不替换原章；只有保存失败才需要撤回已换入的章节。/ A rejected trial retains the old chapter; only a commit failure may need to reload it.
    if (!ops->rebuild(ops->context,anchor,reload_chapter)) goto rollback;
    const reader_preset_commit_result_t commit=reader_preset_commit_settings(target,night);
    if (commit!=READER_PRESET_COMMIT_OK) {
        restore_chapter=reload_chapter;
        result.status=commit==READER_PRESET_COMMIT_UNCERTAIN?READER_PRESET_SAVE_UNCERTAIN:READER_PRESET_SAVE_FAILED;
        goto rollback;
    }
    ops->finish();
    ops->checkpoint();
    result.status=READER_PRESET_APPLIED;
    return result;

rollback:
    result.restored=restore_preset(&previous,previous_font,anchor,night,restore_chapter,ops);
    return result;
}

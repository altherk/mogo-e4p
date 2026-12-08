/* 中文：检查全目录与真实表的对应关系及驱动统计；不把软件结果当光学验收。
 * English: Check the complete catalog against real tables and pulse statistics without claiming optical acceptance.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "display_waveform_catalog.h"
#include "display_main_waveform.h"
#include "display_reader_waveform.h"
#include "display_normalize.h"
#include "e0470_epaper_waveform.h"
static const char *background="";
const char *app_settings_book_background_path(void) {return background;}
static void check_comic_waveform(void) {
    const EpdWaveform *wave = display_waveform_get(DISPLAY_WAVE_READER_COMIC);
    const EpdWaveformPhases *comic = e0470_waveform_phases(wave, MODE_GC16);
    const EpdWaveformPhases *full = e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GC16);
    assert(wave != &E0470_FULL_WAVEFORM && wave->temp_intervals == E0470_FULL_WAVEFORM.temp_intervals);
    assert(full && comic && comic->phases == full->phases && comic->phases == 48);
    assert(comic->phase_times == full->phase_times);
    assert(!e0470_waveform_phases(wave, MODE_GL16));
    for (int frame = 0; frame < full->phases; ++frame) {
        for (int from = 0; from < 16; ++from) {
            for (int to = 0; to < 16; ++to) {
                const int pair = (to << 4) | from;
                const int body = pair == DISPLAY_COMIC_HOLD ? DISPLAY_COMIC_EQUIVALENT : pair;
                const int chrome = from == to ? DISPLAY_COMIC_HOLD : body;
                const int original = e0470_phase_action(full, frame, to, from);
                assert(e0470_phase_action(comic, frame, body >> 4, body & 15) == original);
                assert(e0470_phase_action(comic, frame, chrome >> 4, chrome & 15) == (from == to ? 0 : original));
            }
        }
    }
    display_waveform_info_t original;
    assert(display_waveform_inspect(DISPLAY_WAVE_FULL, MODE_GC16, &original) && original.equal_pairs_driven == 16);
}

static void check_settings_du6(void) {
    const EpdWaveform *wave = &E0470_SETTINGS_SCROLL_DU6_WAVEFORM;
    const EpdWaveformPhases *shorter = e0470_waveform_phases(wave, MODE_DU);
    const EpdWaveformPhases *follow = e0470_waveform_phases(&E0470_FOLLOW_WAVEFORM, MODE_DU);
    assert(shorter && follow && shorter->phases == 6 && follow->phases == 8);
    assert(shorter->luts == follow->luts && shorter->phase_times == follow->phase_times);
    assert(wave->temp_intervals == E0470_FOLLOW_WAVEFORM.temp_intervals && wave->num_temp_ranges == 1);
    assert(!e0470_waveform_phases(wave, MODE_GL16) && !e0470_waveform_phases(wave, MODE_GC16));
    // 预览差分编码依赖任意非同阶转换在首相有驱动。
    // The preview diff encoder relies on first-phase drive for every unequal pair.
    for (int to = 0; to < 16; ++to) for (int from = 0; from < 16; ++from) {
        const int expected = to == from ? 0 : (to < from ? 1 : 2);
        assert(e0470_phase_action(follow, 0, to, from) == expected);
        assert(e0470_phase_action(shorter, 0, to, from) == expected);
    }
    for (int phase = 0; phase < shorter->phases; ++phase) {
        for (int gray = 0; gray < 16; ++gray) assert(e0470_phase_action(shorter, phase, gray, gray) == 0);
        assert(e0470_phase_action(shorter, phase, 0, 15) == 1);
        assert(e0470_phase_action(shorter, phase, 15, 0) == 2);
    }
    assert(e0470_phase_action(shorter, 6, 0, 15) == 0 && e0470_phase_action(follow, 6, 0, 15) == 1);
    assert(e0470_phase_action(shorter, 6, 15, 0) == 0 && e0470_phase_action(follow, 6, 15, 0) == 2);
}

static void check_settings_white(void) {
    const EpdWaveform *wave=e0470_settings_scroll_white_waveform();
    const EpdWaveformPhases *base=e0470_waveform_phases(&E0470_WAVEFORM,MODE_GL16);
    const EpdWaveformPhases *settle=e0470_waveform_phases(wave,MODE_GL16);
    assert(wave && wave->temp_intervals==E0470_WAVEFORM.temp_intervals);
    assert(base && settle && settle->phases==base->phases && settle->phases==37);
    assert(settle->phase_times==base->phase_times);
    assert(!e0470_waveform_phases(wave,MODE_DU) && !e0470_waveform_phases(wave,MODE_GC16));
    unsigned borrowed=0, original_white=0;
    // 旧四推的三个尾相保留，只增加其前面的两个推白相。/ Keep the three borrowed tail slots of the four-push baseline and add only the preceding two white slots.
    for(int f=settle->phases-1;f>=0;--f) {
        const bool white=e0470_phase_action(base,f,15,15)==2;
        const bool extra=!white && borrowed<5 && e0470_phase_action(base,f,15,0)==2;
        original_white+=white;
        borrowed+=extra;
        for(int code=0;code<256;++code) {
            const int action=e0470_phase_action(settle,f,code>>4,code&15);
            if(code==E0470_SETTINGS_SCROLL_WHITE_PAIR) {
                assert(action==(white || extra ? 2 : 0));
            } else {
                assert(action==e0470_phase_action(base,f,code>>4,code&15));
            }
        }
    }
    assert(original_white==1 && borrowed==5 && original_white+borrowed==E0470_SETTINGS_SCROLL_WHITE_PUSHES);
}

int main(void) {
    e0470_waveform_init();
    check_settings_du6();
    check_settings_white();
    const EpdWaveform *legacy[DISPLAY_WAVE_COUNT]={
        &E0470_WAVEFORM,&E0470_FULL_WAVEFORM,&E0470_GRAY8_WAVEFORM,&E0470_FOLLOW_WAVEFORM,
        &E0470_TEXTTURN_WAVEFORM,&E0470_CAPSULE_DRAG_WAVEFORM,&E0470_CAPSULE_WHITE_WAVEFORM,&E0470_CAPSULE_GRAY_WAVEFORM,&E0470_APPLY_WAVEFORM,
        display_main_gray_waveform(),display_main_shelf_exit_waveform(),display_main_water_waveform(),display_main_bw_waveform(),display_main_normal_waveform(),display_main_shelf_waveform(MODE_GL16),display_main_shelf_waveform(MODE_GC16),
        display_reader_text_waveform(),display_reader_ink_waveform(),display_reader_water_waveform(),display_reader_bg_waveform(),display_reader_image_waveform(),display_normalize_waveform(false),display_normalize_waveform(true),display_reader_comic_waveform(), &E0470_SETTINGS_SCROLL_DU6_WAVEFORM, e0470_settings_scroll_white_waveform(),
#if MOGO_READER_NIGHT_27
        [DISPLAY_WAVE_READER_NIGHT] = display_reader_night_waveform(),
        [DISPLAY_WAVE_READER_NIGHT_CLEAN] = display_reader_night_clean_waveform(),
#endif
    };
    int reserved=0,executor=0;
    for(int i=0;i<DISPLAY_WAVE_COUNT;++i) {
        const display_waveform_descriptor_t *d=display_waveform_descriptor(i);
        assert(d&&d->name[0]&&d->source[0]&&d->recipe[0]);
        assert((int)d->parent!=i&&(unsigned)d->parent<=DISPLAY_WAVE_COUNT);
        for(int j=0;j<i;++j)assert(strcmp(d->name,display_waveform_descriptor(j)->name));
        int parent=i;
        for(int n=0;parent!=DISPLAY_WAVE_COUNT;++n) {assert(n<DISPLAY_WAVE_COUNT);parent=display_waveform_descriptor(parent)->parent;}
        reserved+=d->role==DISPLAY_WAVE_RESERVED;executor+=d->role==DISPLAY_WAVE_EXECUTOR;
        assert(legacy[i] && display_waveform_get(i)==legacy[i]);
        // 每个实际支持模式独立扫描 LUT，与目录查询的结果核对。/ Independently scan every supported LUT mode and compare catalog statistics.
        for(int m=0;m<legacy[i]->num_modes;++m) {
            const EpdWaveformMode *mode=legacy[i]->mode_data[m];
            const EpdWaveformPhases *p=mode->range_data[0];
            display_waveform_info_t info;
            assert(display_waveform_inspect(i,mode->type,&info)&&info.phases==p->phases);
            int equal=0,black=0,white=0;
            for(int g=0;g<16;++g){bool driven=false;for(int f=0;f<p->phases;++f)driven|=e0470_phase_action(p,f,g,g)!=0;equal+=driven;}
            for(int f=0;f<p->phases;++f){black+=e0470_phase_action(p,f,0,15)==1;white+=e0470_phase_action(p,f,15,0)==2;}
            assert(info.equal_pairs_driven==equal&&info.black_pushes_from_white==black&&info.white_pushes_from_black==white);
        }
    }
    const EpdWaveformPhases *apply = e0470_waveform_phases(&E0470_APPLY_WAVEFORM, MODE_DU);
    assert(apply && apply->phases == 1 && e0470_phase_action(apply, 0, 15, 0) == 2 &&
           e0470_phase_action(apply, 0, 15, 15) == 0);
    // 单轮清白后的书封保留完整灰阶，白底绝不再次压黑。/ After one cover clear, retain full grays without blackening the white background again.
    const EpdWaveformPhases *cover_redraw = e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GL16);
    assert(cover_redraw && cover_redraw->phases == 48);
    for (int f = 0; f < cover_redraw->phases; ++f) {
        const int white = e0470_phase_action(cover_redraw, f, 15, 15);
        assert(white == 0 || white == 2);
    }
    check_comic_waveform();
#if MOGO_READER_NIGHT_27
    // 27 号保留所有非等阶动作；等黑等白只在最后三相同向补驱。
    // Recipe 27 keeps every unequal drive and only reinforces equal black/white in the final three phases.
    const EpdWaveformPhases *src = e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GL16);
    const EpdWaveformPhases *night = e0470_waveform_phases(legacy[DISPLAY_WAVE_READER_NIGHT], MODE_GL16);
    assert(src && src->phases == 48 && night && night->phases == 46 && !night->phase_times);
    for (int to = 0; to < 16; ++to) for (int from = 0; from < 16; ++from) {
        for (int f = 0; f < 46; ++f) {
            int want = e0470_phase_action(src, f, to, from);
            if (from == to) want = f >= 43 && to == 0 ? 1 : f >= 43 && to == 15 ? 2 : 0;
            assert(e0470_phase_action(night, f, to, from) == want);
        }
    }
    const EpdWaveformPhases *clean = e0470_waveform_phases(legacy[DISPLAY_WAVE_READER_NIGHT_CLEAN], MODE_GL16);
    assert(clean && clean->phases == night->phases && !clean->phase_times);
    assert(display_waveform_descriptor(DISPLAY_WAVE_READER_NIGHT_CLEAN)->parent == DISPLAY_WAVE_READER_NIGHT);
    int redraw_black_pushes = 0;
    for (int f = 0; f < clean->phases; ++f) {
        redraw_black_pushes += e0470_phase_action(clean, f, 0, 15) == 1;
        for (int to = 0; to < 16; ++to) for (int from = 0; from < 16; ++from) {
            const int expected = from == 15 && to == 15 ? 0 : e0470_phase_action(night, f, to, from);
            assert(e0470_phase_action(clean, f, to, from) == expected);
        }
    }
    assert(redraw_black_pushes == 18);
    assert(DISPLAY_WAVE_COUNT==28);
#else
    assert(DISPLAY_WAVE_COUNT==26);
#endif
    assert(reserved==3&&executor==1);
    background="/background.png";
    assert(display_waveform_get(DISPLAY_WAVE_READER_WATER)==legacy[DISPLAY_WAVE_READER_WATER]);
    display_waveform_info_t info;
    assert(!display_waveform_descriptor(-1)&&!display_waveform_descriptor(DISPLAY_WAVE_COUNT));
    assert(!display_waveform_get(-1)&&!display_waveform_get(DISPLAY_WAVE_COUNT));
    assert(!display_waveform_inspect(-1,MODE_DU,&info)&&!display_waveform_inspect(DISPLAY_WAVE_DEFAULT,63,&info));
    assert(!display_waveform_inspect(DISPLAY_WAVE_DEFAULT,MODE_DU,NULL));
    // 黑白胶囊复用完整 DU，双向推动强于跟随短表；表本身保持原样。
    // Binary capsules reuse complete DU with stronger pushes in both directions than follow DU; neither table changes.
    display_waveform_info_t complete, follow;
    assert(display_waveform_inspect(DISPLAY_WAVE_DEFAULT,MODE_DU,&complete));
    assert(display_waveform_inspect(DISPLAY_WAVE_FOLLOW,MODE_DU,&follow));
    assert(complete.black_pushes_from_white>follow.black_pushes_from_white);
    assert(complete.white_pushes_from_black>follow.white_pushes_from_black);
    puts("catalog: PASS (table identities, all 48 phases of every comic transition, unique acyclic descriptors, reserved/executor roles, all-mode pulse statistics and invalid inputs)");
}

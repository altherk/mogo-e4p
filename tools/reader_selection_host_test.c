/* SPDX-FileCopyrightText: 2026 chopper1026
 * SPDX-License-Identifier: GPL-3.0-only
 * 中文：真实 UTF-8 选区的正反向、跨行、上限与字格命中测试。
 * English: Actual UTF-8 selection tests for reverse/cross-line ranges, limits and cell hits. */
#include "reader_selection.h"
#include "reader_sweep.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    const char *text="踽踽独行\n𠮷\xEF\xB8\x80";
    book_layout_glyph_t g[]={{0,3,10,10,20,20},{3,3,30,10,20,20},{6,3,10,40,20,20},{9,3,30,40,20,20},
        {13,4,10,70,20,20},{17,3,30,70,1,20}};
    reader_selection_t s={0};
    assert(!reader_selection_begin(&s,text,strlen(text),g,6,0,1,2,2));
    assert(reader_selection_begin(&s,text,strlen(text),g,6,0,1,15,15));assert(!strcmp(s.query,"踽"));
    assert(reader_selection_move(&s,text,strlen(text),g,6,45,45));assert(!strcmp(s.query,"踽踽独行"));
    reader_selection_cancel(&s);assert(!s.active);
    assert(reader_selection_begin(&s,text,strlen(text),g,6,0,1,45,45));
    assert(reader_selection_move(&s,text,strlen(text),g,6,15,15));assert(!strcmp(s.query,"踽踽独行"));
    assert(reader_selection_begin(&s,text,strlen(text),g,6,0,1,15,75));assert(!strcmp(s.query,"𠮷\xEF\xB8\x80"));
    assert(reader_selection_begin(&s,text,strlen(text),g,6,0,1,30,75));assert(!strcmp(s.query,"𠮷\xEF\xB8\x80"));
    assert(reader_selection_utf8("\xf4\x8f\xbf\xbf",4)==1);
    char one[READER_SELECTION_BYTES+1];
    size_t next=reader_selection_character("𠮷\xEF\xB8\x80踽",0,one);
    assert(next==7&&!strcmp(one,"𠮷\xEF\xB8\x80"));
    assert(reader_selection_character("𠮷\xEF\xB8\x80踽",next,one)==10&&!strcmp(one,"踽"));
    assert(reader_selection_character("　\n踽",0,one)==7&&!strcmp(one,"踽"));
    const char *invalid[]={"\xc0\xaf","\xed\xa0\x80","\xf4\x90\x80\x80","\xe4\xb8"};
    for(unsigned i=0;i<4;++i)assert(!reader_selection_utf8(invalid[i],strlen(invalid[i])));
    char many[34];memset(many,'a',33);many[33]=0;book_layout_glyph_t cells[33];
    for(int i=0;i<33;++i)cells[i]=(book_layout_glyph_t){i,1,i*5,0,5,10};
    // 33 个连续英文字母起选即扩选整词，允许划线但超出查词 32 标量上限（dict_eligible=false）。
    // A 33-letter English word selects in full for highlighting with dict_eligible=false.
    assert(reader_selection_begin(&s,many,33,cells,33,1,2,1,1));
    assert(!s.dict_eligible && s.query[0]==0);
    uint32_t r0=0,r1=0;
    assert(reader_selection_range(&s,cells,33,&r0,&r1) && r0==0 && r1==33);
    s.extend_word=false;
    assert(reader_selection_move(&s,many,33,cells,33,158,1) && s.dict_eligible && strlen(s.query)==32);
    // 命中测试与按范围选中已有划线。/ Hit byte lookup and programmatic range selection.
    uint32_t hit_off=0;
    assert(reader_selection_hit_byte(cells,33,12,5,&hit_off) && hit_off==2);
    assert(!reader_selection_hit_byte(cells,33,999,999,&hit_off));
    assert(reader_selection_select_range(&s,many,33,cells,33,1,2,2,10) && s.dict_eligible && strlen(s.query)==8);
    const char *phrase="中take off, don’t well‑being中";
    book_layout_glyph_t latin[40]; size_t count=0;
    for(size_t at=0;at<strlen(phrase);) {
        size_t n=(unsigned char)phrase[at]<128?1:3;
        latin[count]=(book_layout_glyph_t){at,n,count*10,10,10,10};
        at+=n; ++count;
    }
    assert(reader_selection_begin(&s,phrase,strlen(phrase),latin,count,3,2,32,12));
    assert(!strcmp(s.query,"take")&&!reader_selection_move(&s,phrase,strlen(phrase),latin,count,32,12));
    assert(reader_selection_move(&s,phrase,strlen(phrase),latin,count,82,12)&&!strcmp(s.query,"take off"));
    assert(reader_selection_begin(&s,phrase,strlen(phrase),latin,count,3,2,72,12)&&!strcmp(s.query,"off"));
    assert(reader_selection_move(&s,phrase,strlen(phrase),latin,count,12,12)&&!strcmp(s.query,"take off"));
    assert(reader_selection_begin(&s,phrase,strlen(phrase),latin,count,3,2,112,12)&&!strcmp(s.query,"don’t"));
    s.extend_word=false;
    assert(reader_selection_move(&s,phrase,strlen(phrase),latin,count,132,12)&&!strcmp(s.query,"don"));
    assert(reader_selection_begin(&s,phrase,strlen(phrase),latin,count,3,2,182,12)&&!strcmp(s.query,"well‑being"));
    // 选区只能扩到本页字格，不能从章节原文扩入邻页。/ Expand only over visible cells, not chapter bytes outside the page.
    assert(reader_selection_begin(&s,phrase,strlen(phrase),latin+2,3,4,2,32,12)&&!strcmp(s.query,"ake"));
    assert(reader_selection_english_key("《  Don’t! 》",one)&&!strcmp(one,"don't"));
    assert(reader_selection_english_key("Ｔ Take 　\nOFF！",one)==false);
    assert(reader_selection_english_key(" Take 　\nOFF！",one)&&!strcmp(one,"take off"));
    assert(reader_selection_english_key("Élan well‑being",one)&&!strcmp(one,"élan well-being"));
    assert(!reader_selection_english_key("take…off",one));
    assert(!reader_selection_english_key("中hello",one));
    assert(!reader_selection_english_key("123",one));

    // 划线模式句/段边界扩展 / Sweep-highlight sentence and paragraph expansion.
    {
        const char *t="第一句内容。第二句内容！第三段开头\n第四段句子。";
        uint32_t bs,be;
        // 句中点到句末标点（含"。"）。/ Mid-sentence expands to the sentence-ending punctuation.
        uint32_t p1=(uint32_t)strlen("第一句内");
        assert(reader_selection_expand_clause(t,strlen(t),p1,p1+3,false,&bs,&be));
        assert(bs==0 && be==strlen("第一句内容。"));
        // 句子扩展不跨段：第二段到"！"止。/ Sentence expansion stops at the paragraph line break.
        uint32_t p2=(uint32_t)strlen("第一句内容。第二句");
        assert(reader_selection_expand_clause(t,strlen(t),p2,p2+3,false,&bs,&be));
        assert(bs==strlen("第一句内容。") && be==strlen("第一句内容。第二句内容！"));
        // 段落扩展到整行（含句末标点，止于换行）。/ Paragraph expansion covers the whole line up to the newline.
        assert(reader_selection_expand_clause(t,strlen(t),p2,p2+3,true,&bs,&be));
        assert(bs==0 && be==strlen("第一句内容。第二句内容！第三段开头"));
        // 英文句末标点与闭合引号。/ English sentence punctuation and trailing quote.
        const char *e="Hello there. \"Next one!\" done";
        uint32_t e1=(uint32_t)strlen("Hello th");
        assert(reader_selection_expand_clause(e,strlen(e),e1,e1+3,false,&bs,&be));
        assert(bs==0 && be==strlen("Hello there."));
        uint32_t e2=(uint32_t)strlen("Hello there. \"Next");
        assert(reader_selection_expand_clause(e,strlen(e),e2,e2+3,false,&bs,&be));
        assert(bs==strlen("Hello there. ") && be==strlen("Hello there. \"Next one!\""));
    }
    // AI键划线模式状态机 / AI-key sweep highlight state machine.
    {
        uint32_t hs=0,he=0;
        assert(reader_selection_hit_span(g,6,25,25,false,&hs,&he) && hs==0 && he==3);
        assert(!reader_selection_hit_span(g,6,0,0,false,&hs,&he));
        assert(reader_selection_hit_span(g,6,0,0,true,&hs,&he) && hs==0 && he==3);
        const char *t="第一句内容。第二句内容！第三段开头\n第四段句子。";
        const uint32_t sp=(uint32_t)strlen("第一句内");
        reader_sweep_t sw; reader_sweep_reset(&sw);
        assert(!sw.active && !sw.dragging);
        assert(reader_sweep_toggle(&sw) && sw.active);
        reader_sweep_begin(&sw, 0, sp, sp+3);
        assert(sw.dragging && sw.start==sp && sw.end==sp+3);
        reader_sweep_update(&sw, 0, sp+3, sp+6); // 正向划到句号 / forward to the period
        assert(sw.start==sp && sw.end==sp+6);
        reader_sweep_update(&sw, 1, 999, 1000); // 跨章不累积 / cross-chapter ignored
        assert(sw.start==sp && sw.end==sp+6 && sw.chapter==0);
        reader_sweep_update(&sw, 0, 0, 3); // 反向划到句首 / backward to the sentence start
        assert(sw.start==0 && sw.end==sp+3);
        reader_sweep_update(&sw, 0, sp+3, sp+6); // 回到句尾 / back to the period
        assert(sw.start==sp && sw.end==sp+6);
        reader_sweep_end(&sw); assert(!sw.dragging);
        uint32_t bs,be;
        assert(reader_sweep_resolved(&sw,t,strlen(t),false,&bs,&be));
        assert(bs==0 && be==strlen("第一句内容。"));
        assert(reader_sweep_resolved(&sw,t,strlen(t),true,&bs,&be));
        assert(bs==0 && be==strlen("第一句内容。第二句内容！第三段开头"));
        // 跨段滑动（含换行）按段落扩到整段 / A sweep across a line break expands to paragraphs.
        const uint32_t p3=(uint32_t)strlen("第一句内容。第二句内容！");
        const uint32_t p4=(uint32_t)strlen("第一句内容。第二句内容！第三段开头\n");
        reader_sweep_begin(&sw, 0, p3, p3+3);
        reader_sweep_update(&sw, 0, p4, p4+3);
        reader_sweep_end(&sw);
        assert(reader_sweep_resolved(&sw,t,strlen(t),true,&bs,&be));
        assert(bs==0 && be==strlen(t));
        // 退出划线模式 / Leave sweep mode.
        assert(!reader_sweep_toggle(&sw) && !sw.active);
        reader_sweep_begin(&sw, 0, 3, 6); assert(!sw.dragging); // 未激活时不能再划 / cannot begin while inactive
    }
    puts("PASS: actual UTF-8 selection, exact/reverse/cross-line ranges, extension codepoint, variation cluster, bounded rejection, clause expansion and sweep state machine");
}

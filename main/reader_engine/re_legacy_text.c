/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 * 中文：共用的标记词法和兼容字符规则，保留旧书位与 Kindle 目录文字的精确字节。
 * English: Shared markup lexing and compatibility character rules, preserving legacy offsets and exact Kindle label bytes.
 * 冻结：不能采用 HTML5 的宽实体集合或 C1 映射；这些差异会改变已保存的 UTF-8 偏移。
 * Frozen: Do not adopt the wider HTML5 entity set or C1 mapping; those differences change stored UTF-8 offsets.
 */
#include "re_legacy_text.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef enum { URI_TOC, URI_BODY, URI_KINDLE } uri_profile_t;

static bool decode_uri(const char *src,size_t length,char *out,size_t cap,uri_profile_t profile) {
    if (!cap) return false;
    size_t n=0;
    for (size_t i=0;i<length;++i) {
        unsigned byte=(unsigned char)src[i];
        if (byte=='%' && length-i>=3) {
            const unsigned a=re_legacy_hex((unsigned char)src[i+1]),b=re_legacy_hex((unsigned char)src[i+2]);
            if ((a|b)<16u) { byte=(a<<4)|b; i+=2; }
        } else if (profile==URI_KINDLE && byte=='&' && length-i>=5 && !memcmp(src+i,"&amp;",5)) {
            byte='&'; i+=4;
        }
        if (!byte || n+1>=cap || (profile==URI_BODY && (byte<32 || byte==127))) return false;
        out[n++]=(char)byte;
    }
    out[n]=0;
    return profile!=URI_BODY || n!=0;
}
bool re_legacy_fragment_id(const char *src,char *out,size_t cap,bool body) {
    return decode_uri(src,strlen(src),out,cap,body?URI_BODY:URI_TOC);
}
bool re_legacy_link_path(const char *src,size_t length,char *out,size_t cap) {
    return decode_uri(src,length,out,cap,URI_KINDLE);
}

const char *re_markup_find_end(const char *start, const char *end, bool comment) {
    if (comment) {
        unsigned tail=0;
        for (const char *at=start;at<end;++at)
            if (re_markup_comment_feed(&tail,(uint8_t)*at,false)) return at;
    } else {
        re_markup_tag_scan_t tag={0};
        for (const char *at=start;at<end;++at)
            if (re_markup_tag_feed(&tag,(uint8_t)*at,false)==RE_MARKUP_TAG_END) return at;
    }
    return end;
}

static const char *markup_name(const char *at, const char *end, re_markup_profile_t profile, char *name, size_t cap) {
    size_t n = 0;
    if (profile == RE_MARKUP_PALM) {
        while (at < end && n + 1 < cap && (isalnum((unsigned char)*at) || *at == ':' || *at == '-'))
            name[n++] = (char)tolower((unsigned char)*at++);
    } else {
        const char *start = at;
        while (at < end && re_legacy_ascii_name((unsigned char)*at)) ++at;
        const size_t len = (size_t)(at - start);
        if (len < cap) while (n < len) { name[n] = (char)re_legacy_lower((unsigned char)start[n]); ++n; }
    }
    name[n] = 0;
    return at;
}

/* ---- 共用标记词法 / Shared markup tokenizer ---- */

enum { RAW_NONE, RAW_HEAD, RAW_STYLE, RAW_SCRIPT, RAW_HEAD_STYLE, RAW_HEAD_SCRIPT };

static unsigned raw_name(const char *name) {
    if (!strcmp(name,"head")) return RAW_HEAD;
    if (!strcmp(name,"style")) return RAW_STYLE;
    return !strcmp(name,"script")?RAW_SCRIPT:RAW_NONE;
}

static bool starts_comment(const char *at,const char *end) {
    return end-at>=4 && !memcmp(at,"<!--",4);
}

static const char *text_end(const char *at,const char *end) {
    const char *next=memchr(at,'<',(size_t)(end-at));
    return next?next:end;
}

static const char *open_name(const char *at,const char *end,re_markup_profile_t profile,re_markup_token_t *token) {
    ++at;
    if (profile==RE_MARKUP_PALM) while (at<end && isspace((unsigned char)*at)) ++at;
    token->closing=at<end && *at=='/';
    if (token->closing) ++at;
    return at;
}

size_t re_markup_palm_next(const char *bytes,size_t len,bool final,re_markup_token_t *out) {
    *out=(re_markup_token_t){.bytes=bytes};
    if (!len) return 0;
    const char *end=bytes+len;
    if (*bytes!='<') {
        out->len=(size_t)(text_end(bytes,end)-bytes);
        return out->len;
    }
    out->tag=true;
    out->comment=starts_comment(bytes,end);
    // Palm 的 `<!-->` 在起首的两个连字符处结束；不能使用 XHTML 注释起点。
    // Palm's `<!-->` closes at the opener's two dashes; do not use the XHTML comment start.
    const char *close=re_markup_find_end(bytes+!out->comment,end,out->comment);
    if (close==end) {
        if (final) { out->len=len;out->comment=true; }
        return out->len;
    }
    out->len=(size_t)(close-bytes)+1;
    const char *name=open_name(bytes,close,RE_MARKUP_PALM,out);
    (void)markup_name(name,close,RE_MARKUP_PALM,out->name,sizeof(out->name));
    return out->len;
}

bool re_markup_palm_attr(const re_markup_token_t *t,const char *name,const char **value,size_t *len) {
    if (!t->tag || t->comment || t->closing) return false;
    size_t at=1;
    while (at<t->len && isspace((unsigned char)t->bytes[at])) ++at;
    while (at<t->len && !isspace((unsigned char)t->bytes[at]) && t->bytes[at]!='>') ++at;
    return re_legacy_markup_attr(t->bytes+at,t->bytes+t->len,RE_MARKUP_PALM,name,value,len);
}

static re_markup_buffer_result_t xhtml_next(re_markup_xhtml_t *input,re_markup_token_t *out,
                                           const char **attrs,bool final,re_legacy_sites_t *sites,uint32_t *position,const char *window,size_t base) {
    const char *at=input->cursor,*end=input->end;
    while (at<end) {
        const char *limit=end;
        const size_t offset=sites?base+(size_t)(at-window):0;
        if (sites && sites->next!=sites->end) {
            while (sites->next!=sites->end && sites->next->effective<offset) ++sites->next;
            if (sites->next!=sites->end) {
                const size_t gap=sites->next->effective-offset;
                if (!gap) {
                    const uint32_t raw=sites->next++->raw;
                    if (input->raw || input->comment) continue;
                    *position=sites->origin+raw;
                    input->cursor=at;
                    return RE_MARKUP_BUFFER_SITE;
                }
                if (gap<(size_t)(end-at)) limit=at+gap;
            }
        }
        if (sites && sites->extent && *at=='<' && sites->palm<=offset) {
            // 原始 Palm 记号须完整后才能覆盖 XHTML 解释；只跨窗口保留绝对游标。
            // Override XHTML only with a complete Palm token; carry just its absolute cursor between windows.
            if (sites->palm<base) sites->palm=base;
            do {
                const char *p=window+(sites->palm-base);
                const size_t n=re_markup_palm_next(p,(size_t)(end-p),final,out);
                if (!n) break;
                sites->palm+=n;
            } while (sites->palm<=offset);
            if (sites->palm<=offset) break;
            if (out->bytes!=at) goto ordinary;

            const bool br=!strcmp(out->name,"mbp:pagebreak");
            const char *value;
            size_t n;
            if (br || (!strcmp(out->name,"a") && re_markup_palm_attr(out,"filepos",&value,&n))) {
                at+=out->len;
                if (input->comment) input->comment=1;
                if (input->raw || input->comment) continue;
                input->cursor=at;
                *attrs=at-1;
                if (br) {
                    memcpy(out->name,"br",3);
                    out->closing=false;
                    return RE_MARKUP_BUFFER_TAG;
                }
                out->tag=re_legacy_palm_number(value,n,position);
                return RE_MARKUP_BUFFER_FILEPOS;
            }
        }
ordinary:
        if (input->comment) {
            unsigned tail=input->comment-1;
            input->comment=re_markup_comment_feed(&tail,(uint8_t)*at++,false)?0:tail+1;
            continue;
        }
        if (*at!='<') {
            const char *text=at;
            at=text_end(at,limit);
            if (input->raw) continue;
            *out=(re_markup_token_t){.bytes=text,.len=(size_t)(at-text)};
            input->cursor=at;
            return RE_MARKUP_BUFFER_TEXT;
        }
        if (!final && end-at<4) break;
        if ((input->raw==RAW_NONE || input->raw==RAW_HEAD) && starts_comment(at,end)) {
            at+=4;
            input->comment=1;
            continue;
        }
        *out=(re_markup_token_t){.bytes=at};
        const char *name=open_name(at,end,RE_MARKUP_XHTML,out);
        // 兼容 XHTML 丢弃超过 15 字节的标签名，即使仍将区间识别作标签。
        // Compatibility XHTML drops names longer than 15 bytes while still recognizing the tag span.
        const char *attributes=markup_name(name,end,RE_MARKUP_XHTML,out->name,16);
        if (!final && attributes==end) break;
        const unsigned kind=raw_name(out->name);
        const unsigned raw=input->raw;
        const bool head_child=raw==RAW_HEAD && !out->closing && (kind==RAW_STYLE || kind==RAW_SCRIPT);
        const unsigned expected=raw==RAW_HEAD_STYLE?RAW_STYLE:raw==RAW_HEAD_SCRIPT?RAW_SCRIPT:raw;
        if (raw && !head_child && (!out->closing || kind!=expected)) { ++at;continue; }
        const bool declaration=name<end && (*name=='!' || *name=='?');
        const unsigned char initial=name<end?re_legacy_lower((unsigned char)*name):0;
        if (!declaration && !(attributes>name && initial>='a' && initial<='z')) {
            out->len=1;out->closing=false;input->cursor=at+1;
            return RE_MARKUP_BUFFER_TEXT;
        }
        const char *close=re_markup_find_end(attributes,end,false);
        if (close==end) break;
        at=close+1;
        const bool empty=close>attributes && close[-1]=='/';
        if (raw) {
            if (head_child) {
                if (!empty) input->raw=kind==RAW_STYLE?RAW_HEAD_STYLE:RAW_HEAD_SCRIPT;
            } else input->raw=(raw==RAW_HEAD_STYLE || raw==RAW_HEAD_SCRIPT)?RAW_HEAD:RAW_NONE;
            continue;
        }
        if (declaration) continue;
        if (!out->closing && !empty && kind) { input->raw=kind;continue; }
        out->tag=true;out->len=(size_t)(at-out->bytes);*attrs=attributes;
        input->cursor=at;
        return RE_MARKUP_BUFFER_TAG;
    }
    input->cursor=at;
    return at==end?RE_MARKUP_BUFFER_END:RE_MARKUP_BUFFER_TRUNCATED;
}

re_markup_buffer_result_t re_markup_xhtml_next(re_markup_xhtml_t *input,re_markup_token_t *out,const char **attrs) {
    return xhtml_next(input,out,attrs,true,NULL,NULL,NULL,0);
}

static bool markup_space(unsigned char c,re_markup_profile_t profile) {
    if (profile==RE_MARKUP_PALM) return isspace(c)!=0;
    return re_legacy_ascii_space(c) && (profile!=RE_MARKUP_XML || c!='\f');
}

static const char *attr_name_end(const char *at,const char *end,re_markup_profile_t profile) {
    switch (profile) {
    case RE_MARKUP_XML:
        while (at<end && !markup_space((unsigned char)*at,RE_MARKUP_XML) &&
               *at!='/' && *at!='>' && *at!='=' && *at!='<' && *at!='\'' && *at!='"') ++at;
        break;
    case RE_MARKUP_HTML:
        while (at<end && !re_legacy_ascii_space((unsigned char)*at) && *at!='=' && *at!='/') ++at;
        break;
    case RE_MARKUP_PALM:
        while (at<end && (isalnum((unsigned char)*at) || strchr("_:-",*at))) ++at;
        break;
    default:
        while (at<end && re_legacy_ascii_name((unsigned char)*at)) ++at;
        break;
    }
    return at;
}

re_markup_result_t re_markup_attr_next(const char **cursor,const char *end,re_markup_profile_t profile,re_markup_attr_t *out) {
    const bool html=profile==RE_MARKUP_HTML, xml=profile==RE_MARKUP_XML, palm=profile==RE_MARKUP_PALM;
    const char *at=*cursor;
    while (at<end) {
        while (at<end && (markup_space((unsigned char)*at,profile) || (!html && !xml && *at=='/'))) ++at;
        if (at==end) break;
        if (html && *at=='/' && at+1==end) { *cursor=end; return RE_MARKUP_SELF_CLOSE; }
        const char *name=at;
        at=attr_name_end(at,end,profile);
        const size_t key=(size_t)(at-name);
        if (!key) {
            if (palm) break;
            if (xml) return RE_MARKUP_INVALID;
            if (html) { ++at;continue; }
        }
        while (at<end && markup_space((unsigned char)*at,profile)) ++at;
        if (at==end || *at!='=') {
            if (xml) return RE_MARKUP_INVALID;
            if (html) {
                *out=(re_markup_attr_t){name,at,key,0};*cursor=at;return RE_MARKUP_ATTR;
            }
            // XHTML 历史上会越过缺失等号的位置；Palm 保留它作为下一键的开头。
            // XHTML historically steps over the missing '='; Palm leaves the next key intact.
            if (at<end && !palm) ++at;
            continue;
        }
        ++at;
        while (at<end && markup_space((unsigned char)*at,profile)) ++at;
        if (at==end && profile==RE_MARKUP_XHTML) break;
        const char quote=at<end && (*at=='\'' || *at=='"')?*at++:0;
        if (xml && !quote) return RE_MARKUP_INVALID;
        const char *value=at;
        if (quote) {
            while (at<end && *at!=quote) {
                if (xml && *at=='<') return RE_MARKUP_INVALID;
                ++at;
            }
            if (xml && at==end) return RE_MARKUP_INVALID;
        } else {
            while (at<end && (html || *at!='>') && !markup_space((unsigned char)*at,profile)) ++at;
        }
        *out=(re_markup_attr_t){name,value,key,(size_t)(at-value)};
        *cursor=at+(quote && at<end);
        return RE_MARKUP_ATTR;
    }
    *cursor=end;
    return RE_MARKUP_END;
}

bool re_legacy_markup_attr(const char *at,const char *end,re_markup_profile_t profile,const char *wanted,
                           const char **value,size_t *length) {
    const size_t wanted_len=strlen(wanted);
    re_markup_attr_t attr;
    while (re_markup_attr_next(&at,end,profile,&attr)==RE_MARKUP_ATTR) {
        if (attr.name_len==wanted_len && !strncasecmp(attr.name,wanted,wanted_len)) {
            *value=attr.value;*length=attr.value_len;return true;
        }
    }
    return false;
}

// 保留旧 CSS／语义标记的 ASCII 词界与大小写规则。/ Retain legacy CSS and semantic-token whitespace and case rules.
bool re_legacy_class_has(const char* classes, size_t len, const char* wanted) {
    size_t n = strlen(wanted);
    for (size_t i = 0; i < len;) {
        while (i < len && re_legacy_ascii_space((unsigned char)classes[i])) ++i;
        size_t start = i;
        while (i < len && !re_legacy_ascii_space((unsigned char)classes[i])) ++i;
        if (i - start == n && !strncasecmp(classes + start, wanted, n)) return true;
    }
    return false;
}

bool re_legacy_auxiliary_label(const char *value, size_t length) {
    static const char *const tokens[] = {"toc", "contents", "doc-toc", "copyright", "doc-copyright",
        "titlepage", "cover", "frontmatter", "colophon", "imprint", "dedication", "abstract"};
    for (size_t i = 0; i < sizeof(tokens) / sizeof(*tokens); ++i)
        if (re_legacy_class_has(value, length, tokens[i])) return true;
    return false;
}

// 实体查找有固定上限；未知名称原样保留，非法数值替换为 U+FFFD。
// Bound entity lookahead; preserve unknown names and replace invalid numeric values with U+FFFD.
static size_t entity(const char *s,size_t len,bool partial,uint32_t *cp) {
    size_t end = 1;
    while (end < len && end <= 32 && s[end] != ';' && !re_legacy_ascii_space((unsigned char)s[end]) && s[end] != '&' && s[end] != '<') end++;
    if (end>=len) return partial && end<=32?SIZE_MAX:0;
    if (end>32 || s[end]!=';') return 0;
    static const struct { const char* name; uint32_t cp; } names[] = {
        {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '},
    };
    if (end > 2 && s[1] == '#') {
        size_t i = 2;
        unsigned base = 10;
        if (i < end && (s[i] == 'x' || s[i] == 'X')) { base = 16; i++; }
        if (i == end) return 0;
        uint32_t value = 0;
        bool overflow = false;
        for (; i < end; i++) {
            unsigned digit = re_legacy_hex((unsigned char)s[i]);
            if (digit >= base) return 0;
            if (value > (0x10ffffu - digit) / base) overflow = true;
            else if (!overflow) value = value * base + digit;
        }
        *cp = overflow || !value || (value >= 0xd800 && value <= 0xdfff) ? 0xfffd : value;
        return end + 1;
    }
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (strlen(names[i].name) == end - 1 && memcmp(s + 1, names[i].name, end - 1) == 0) {
            *cp = names[i].cp;
            return end + 1;
        }
    }
    return 0;
}

size_t re_legacy_entity(const char *s,size_t len,uint32_t *cp) {
    return entity(s,len,false,cp);
}

size_t re_legacy_scalar_next(const char *s,size_t len,bool partial,bool single_byte,uint32_t *cp) {
    const unsigned first=(uint8_t)*s;
    if (first=='&') {
        const size_t n=entity(s,len,partial,cp);
        if (n) return n;
    }
    if (single_byte) { *cp=first; return 1; }
    if (partial && first>=0xc2 && first<=0xf4 && len<2u+(first>=0xe0)+(first>=0xf0)) return SIZE_MAX;
    return re_utf8_read_nonzero(s,len,cp);
}

bool re_legacy_void_tag(const char* name) {
    static const char* const tags[] = {"br", "hr", "img", "image", "svg:image", "meta", "link",
        "input", "area", "base", "col", "embed", "param", "source", "track", "wbr"};
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); ++i)
        if (!strcmp(name, tags[i])) return true;
    return false;
}


bool re_legacy_block_tag(const char* name) {
    static const char* const tags[] = {"p", "div", "li", "tr", "br", "hr", "blockquote"};
    if (name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && !name[2]) return true;
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) if (!strcmp(name, tags[i])) return true;
    return false;
}


// 只接受有脚注语义且指向书内片段的链接，不按图名或尺寸猜测。
// Require a declared note reference to a local fragment, never an image name or size heuristic.
static bool xhtml_attr(const char *at,const char *end,const char *name,const char **value,size_t *len) {
    return re_legacy_markup_attr(at,end,RE_MARKUP_XHTML,name,value,len);
}
bool re_legacy_image_noteref(const char* attrs, const char* end, const char* href, size_t len) {
    if (len > RE_LEGACY_HREF_MAX || href[0] == '/') return false;
    const char* hash = memchr(href, '#', len);
    if (!hash || hash + 1 == href + len || memchr(href, ':', (size_t)(hash - href))) return false;
    const char* value; size_t n;
    return (xhtml_attr(attrs, end, "class", &value, &n) && re_legacy_class_has(value, n, "duokan-footnote")) ||
           (xhtml_attr(attrs, end, "epub:type", &value, &n) && re_legacy_class_has(value, n, "noteref")) ||
           (xhtml_attr(attrs, end, "role", &value, &n) && re_legacy_class_has(value, n, "doc-noteref"));
}


// 识别常见惰性图片属性及 SVG 引用，并解码路径中的 XML 实体。
// Recognize common lazy image attributes and SVG references, decoding XML entities in paths.
bool re_legacy_image_path(const char* at, const char* end, bool object,
                       char path[RE_LEGACY_IMAGE_PATH_MAX + 1]) {
    static const char* const image_names[] = {
        "data-src", "data-original", "data-lazy-src", "src", "xlink:href", "href", "srcset", "data-srcset"
    };
    const char* value = NULL; size_t length = 0;
    if (object) {
        if (!xhtml_attr(at, end, "data", &value, &length)) return false;
    } else {
        for (size_t i = 0; i < sizeof(image_names) / sizeof(image_names[0]); ++i) {
            if (xhtml_attr(at, end, image_names[i], &value, &length) && length &&
                !(length >= 5 && !strncasecmp(value, "data:", 5))) {
                if (strstr(image_names[i], "srcset")) {
                    while (length && re_legacy_ascii_space((unsigned char)*value)) { ++value; --length; }
                    size_t n = 0;
                    while (n < length && !re_legacy_ascii_space((unsigned char)value[n]) && value[n] != ',') ++n;
                    length = n;
                }
                break;
            }
        }
    }
    if (!value || !length || length > RE_LEGACY_IMAGE_PATH_MAX) return false;
    size_t used = 0;
    for (size_t i = 0; i < length;) {
        uint32_t cp = 0;
        size_t consumed = value[i] == '&' ? re_legacy_entity(value + i, length - i, &cp) : 0;
        if (consumed) {
            char bytes[4];
            const size_t count = re_utf8_encode_scalar(cp, bytes);
            if (used + count > RE_LEGACY_IMAGE_PATH_MAX) return false;
            memcpy(path + used, bytes, count); used += count; i += consumed;
        } else {
            if (used == RE_LEGACY_IMAGE_PATH_MAX) return false;
            path[used++] = value[i++];
        }
    }
    path[used] = 0;
    return used != 0;
}


bool re_legacy_background_path(const char *at,size_t len,char path[RE_LEGACY_IMAGE_PATH_MAX+1]) {
    const char *stop=at?at+len:NULL;
    if (!at || stop - at < 5 || strncasecmp(at, "url(", 4)) return false;
    at += 4;
    while (at < stop && re_legacy_ascii_space((unsigned char)*at)) ++at;
    char quote = at < stop && (*at == '\'' || *at == '"') ? *at++ : 0;
    const char *value = at;
    while (at < stop && (quote ? *at != quote : *at != ')')) ++at;
    const char *value_end = at;
    if (quote) {
        if (at == stop) return false;
        ++at;
    }
    while (at < stop && re_legacy_ascii_space((unsigned char)*at)) ++at;
    if (at == stop || *at++ != ')') return false;
    while (at < stop && re_legacy_ascii_space((unsigned char)*at)) ++at;
    if (at != stop) return false;
    while (value_end > value && re_legacy_ascii_space((unsigned char)value_end[-1])) --value_end;
    size_t length = (size_t)(value_end - value);
    if (!length || length > RE_LEGACY_IMAGE_PATH_MAX || memchr(value, '\\', length)) return false;
    memcpy(path, value, length); path[length] = 0;
    return true;
}

size_t re_legacy_fold_scalar(re_legacy_fold_t *state,bool has_blocks,uint32_t cp,char bytes[5],size_t *prefix) {
    *prefix=0;
    if (cp==0xa0 || (cp<128 && re_legacy_ascii_space((unsigned char)cp))) {
        state->pending=state->active;
        return 0;
    }
    if ((!state->active && has_blocks) || state->pending) {
        bytes[0]=state->active?' ':'\n';
        *prefix=1;
    }
    *state=(re_legacy_fold_t){.active=true};
    return *prefix+re_utf8_encode_scalar(cp,bytes+*prefix);
}

size_t re_legacy_note_label(const char *href,size_t len,char label[6]) {
    const char *end=href+len,*digits=end;
    while (digits>href && digits[-1]>='0' && digits[-1]<='9') --digits;
    size_t count=(size_t)(end-digits);
    label[0]='[';
    if (count && count<=4) memcpy(label+1,digits,count);
    else { label[1]='*'; count=1; }
    label[count+1]=']';
    return count+2;
}

static size_t scan_close_depth(const re_legacy_tag_frame_t *frames,size_t depth,const char *name) {
    const size_t fallback=depth?depth-1u:0;
    if (!frames || depth>RE_LEGACY_TAG_DEPTH || !name[0]) return fallback;
    for (;depth;--depth) {
        const char *tag=frames[depth-1].tag;
        if (!strcmp(name,tag)) return depth-1;
        if (strcmp(tag,"p") && strcmp(tag,"li")) break;
    }
    return fallback;
}

uint32_t re_legacy_hash(uint32_t hash, const void *data, size_t size) {
    const uint8_t *p = data;
    for (size_t i = 0; i < size; ++i) hash = (hash ^ p[i]) * 16777619u;
    return hash;
}

bool re_legacy_palm_number(const char *s, size_t n, uint32_t *v) {
    if (!n || n > 10) return false;
    uint32_t result = 0;
    for (size_t i = 0; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9' || result > (UINT32_MAX - (unsigned)(s[i] - '0')) / 10) return false;
        result = result * 10 + (unsigned)(s[i] - '0');
    }
    *v = result;
    return true;
}

bool re_legacy_mobi_note_block(const char *name) {
    return !strcmp(name,"p") || !strcmp(name,"li") || !strcmp(name,"dd") || !strcmp(name,"aside") || !strcmp(name,"div");
}

// 冷扫描与点击复核共用同一套标记形态；它不是普通内链的脚注判据。
// Cold scans and tap-time checks share this shape test. It never classifies ordinary links on its own.
static size_t note_scalar(const char *text,size_t len,bool raw,uint32_t *cp) {
    return raw?re_legacy_scalar_next(text,len,false,false,cp):re_utf8_read_nonzero(text,len,cp);
}
static bool note_space(uint32_t cp) {
    return cp<=0x20 || cp==0xa0 || (cp>=0x2000 && cp<=0x200b) || cp==0x202f || cp==0x3000 || cp==0xfeff;
}
bool re_legacy_mobi_note_content(const char *text,size_t len,bool raw) {
    for (size_t i=0;i<len;) {
        uint32_t cp;
        size_t n=note_scalar(text+i,len-i,raw,&cp);
        if (!n) break;
        if (!note_space(cp)) return true;
        i+=n;
    }
    return false;
}
bool re_legacy_mobi_note_marker(const char *text,size_t len,bool raw) {
    uint32_t label[7]; size_t count=0;
    for (size_t i=0;i<len;) {
        uint32_t cp;
        size_t n=note_scalar(text+i,len-i,raw,&cp);
        if (!n) return false;
        i+=n;
        if (note_space(cp)) continue;
        if (count==sizeof(label)/sizeof(*label)) return false;
        // 全角数字和括号折为半角，只用于识别，不改原文。/ Fold fullwidth digits and brackets for classification only.
        label[count++]=cp>=0xff01 && cp<=0xff5e?cp-0xfee0:cp;
    }
    const uint32_t *p=label;
    if (count>=2 && ((p[0]=='[' && p[count-1]==']') || (p[0]=='(' && p[count-1]==')') ||
                     (p[0]==0x3010 && p[count-1]==0x3011))) { ++p; count-=2; }
    if (!count) return false;
    // 单个符号、重复符号或带变体选择符的符号；不把短标题或普通词当作回链。
    // Accept a symbol, its repetition or a presentation variant, not short titles or ordinary words.
    const uint32_t c=*p;
    if (c=='*' || (c>=0x2020 && c<=0x2023) || (c>=0x203b && c<=0x203d) ||
        (c>=0x2190 && c<=0x21ff) || (c>=0x2460 && c<=0x27bf) || (c>=0x2b00 && c<=0x2bff))
        return count==1 || (count==2 && (p[1]==c || p[1]==0xfe0e || p[1]==0xfe0f));
    if (c==0x6ce8) { ++p; --count; } // 可选的「注」前缀。/ Optional 注 prefix.
    if (!count || count>4) return false;
    for (size_t i=0;i<count;++i) if (p[i]<'0' || p[i]>'9') return false;
    return true;
}

size_t re_legacy_mobi_link_uri(char *uri,uint32_t offset,bool local) {
    return (size_t)snprintf(uri,RE_LEGACY_MOBI_LINK_CAP,local?"#mobi-%u":"mobi-pos:%u",(unsigned)offset);
}

void re_legacy_mobi_image_uri(char *uri,unsigned record) {
    snprintf(uri,RE_LEGACY_RECORD_URI_CAP,"mobi-%u",record);
}

static int scan_pop(const re_legacy_scan_ops_t *ops,re_legacy_scan_link_t *link,size_t depth,size_t *paragraph) {
    void *ctx=ops->context;
    if (link->depth>depth) {
        // 已写的原始字优先；没有标签的旧图标脚注才补角标。/ Keep authored label bytes; synthesize only when a legacy icon has none.
        if (link->icon && ops->position(ctx,false)<=link->from) {
            char marker[6];
            const size_t n=re_legacy_note_label(link->href,link->len,marker);
            for (size_t i=0;i<n;++i) {
                const int err=ops->scalar(ctx,(uint8_t)marker[i]);
                if (err) return err;
                if (!i) link->from=ops->position(ctx,false)-1;
            }
        }
        if (ops->close_link) {
            const int err=ops->close_link(ctx,link->from,ops->position(ctx,false),link->href,link->len,link->icon);
            if (err) return err;
        }
        link->depth=0; link->note=false;
    }
    if (*paragraph>depth) *paragraph=0;
    if (ops->leave) ops->leave(ctx,depth);
    return 0;
}

int re_legacy_scan_push(re_legacy_scan_t *scan,const char *html,size_t len,bool final,const re_legacy_scan_ops_t *ops) {
    void *ctx=ops->context;
    if (scan->malformed) return 0;
    const size_t base=scan->consumed;
    if (!base && !final && len<3) return 0;
    re_legacy_sites_t *sites=ops->sites;
    const size_t bom=!base && len>=3 && (!sites || sites->next==sites->end || sites->next->effective) &&
        !memcmp(html,"\xef\xbb\xbf",3)?3:0;
    re_markup_xhtml_t input={.cursor=html+bom,.end=html+len,.raw=scan->raw,.comment=scan->comment};
    re_legacy_scan_link_t *link=&scan->link;
    size_t depth=scan->depth;
    for (;;) {
        re_markup_token_t token;
        const char *attrs=NULL;
        uint32_t position;
        const re_markup_buffer_result_t type=xhtml_next(&input,&token,&attrs,final,sites,&position,html,base);
        if (type==RE_MARKUP_BUFFER_SITE) {
            const int err=ops->site(ctx,sites->family,position);
            if (err) return err;
            continue;
        }
        if (type==RE_MARKUP_BUFFER_END) break;
        if (type==RE_MARKUP_BUFFER_TRUNCATED) { scan->malformed=final; break; }
        const char *end=token.bytes+token.len;
        if (type==RE_MARKUP_BUFFER_TEXT) {
            for (const char *at=token.bytes;at<end;) {
                uint32_t cp;
                const size_t n=re_legacy_scalar_next(at,(size_t)(end-at),!final && end==input.end,false,&cp);
                if (n==SIZE_MAX) { input.cursor=at; goto save; }
                if (!n) { scan->malformed=true; return 0; }
                const int err=ops->scalar(ctx,cp);
                if (err) return err;
                at+=n;
            }
            continue;
        }
        --end;
        const char *name=token.name;
        re_legacy_tag_event_t tag={.name=name,.attrs=attrs,.end=end,.source=base+(size_t)(token.bytes-html),
            .closed_depth=1,.closing=token.closing,.empty=type==RE_MARKUP_BUFFER_TAG && end>attrs && end[-1]=='/',
            .block=re_legacy_block_tag(name),.line_break=!strcmp(name,"br")};
        if (!tag.closing && scan->paragraph && tag.block && !tag.line_break) {
            depth=scan->paragraph-1;
            const int err=scan_pop(ops,link,depth,&scan->paragraph);
            if (err) return err;
        }
        if (tag.closing) {
            depth=scan_close_depth(ops->frames,depth,name);
            tag.closed_depth=depth+1;
            const int err=scan_pop(ops,link,depth,&scan->paragraph);
            if (err) return err;
        } else if (!tag.empty && !re_legacy_void_tag(name) && strcmp(name,"head") && strcmp(name,"script") && strcmp(name,"style")) {
            tag.depth=++depth;
            if (!strcmp(name,"p")) scan->paragraph=depth;
            if (ops->enter) { const int err=ops->enter(ctx,&tag); if (err) return err; }
            if (ops->frames && depth<=RE_LEGACY_TAG_DEPTH) {
                re_legacy_tag_frame_t *frame=&ops->frames[depth-1];
                memcpy(frame->tag,name,sizeof(frame->tag));
                if (ops->borrow_ancestor_attrs) { frame->attrs=attrs; frame->end=end; }
            }
            size_t n=0;
            const char *href;
            char palm_uri[RE_LEGACY_MOBI_LINK_CAP];
            if (!link->depth && !strcmp(name,"a")) {
                if (type==RE_MARKUP_BUFFER_FILEPOS) {
                    if (token.tag) {
                        n=re_legacy_mobi_link_uri(palm_uri,position,position>=sites->origin && position-sites->origin<sites->extent);
                        href=palm_uri;
                    }
                } else (void)xhtml_attr(attrs,end,"href",&href,&n);
            }
            if (!link->depth && n) {
                link->depth=depth; link->len=n>sizeof(link->href)?sizeof(link->href):n;
                link->from=ops->position(ctx,true); link->note=re_legacy_image_noteref(attrs,end,href,n);
                link->icon=false;
                memcpy(link->href,href,link->len);
                if (ops->open_link) ops->open_link(ctx,depth);
            }
        }
        const bool img=!strcmp(name,"img");
        if (!tag.closing && (img || !strcmp(name,"image") || !strcmp(name,"svg:image") || !strcmp(name,"object"))) {
            char path[RE_LEGACY_IMAGE_PATH_MAX+1];
            const int mapped=img && sites && sites->image?sites->image(sites->art,attrs,end,path):0;
            // 无效记录原来会被换成空格，不是脚注图标。/ An invalid record used to become a blank, not a footnote icon.
            if (mapped<0) {
                const int err=ops->scalar(ctx,' ');
                if (err) return err;
                continue;
            }
            if (link->note && img) { link->icon=true; continue; }
            if (ops->image && (mapped || re_legacy_image_path(attrs,end,!strcmp(name,"object"),path))) {
                // 仅原书显式声明的展示角色视作装饰图。/ Only an explicit presentation role makes the asset decorative.
                const char *role;
                size_t role_len;
                const bool decorative=!mapped && !link->depth && img && xhtml_attr(attrs,end,"role",&role,&role_len) &&
                    ((role_len==12 && !strncasecmp(role,"presentation",role_len)) || (role_len==4 && !strncasecmp(role,"none",role_len)));
                if (sites && sites->icon_note)
                    sites->image_source=mapped && !link->depth ? sites->origin+(uint32_t)tag.source : 0;
                const int err=ops->image(ctx,path,decorative);
                if (err) return err;
            }
            continue;
        }
        tag.depth=depth;
        if (ops->tag) {
            const int err=ops->tag(ctx,&tag);
            if (err) return err;
        }
    }
save:
    scan->consumed=base+(size_t)(input.cursor-html);
    scan->raw=input.raw; scan->comment=input.comment; scan->depth=depth;
    return 0;
}

int re_legacy_scan(const char *html,size_t len,const re_legacy_scan_ops_t *ops,bool *malformed) {
    re_legacy_scan_t scan={0};
    const size_t step=4096u;
    size_t offered=0;
    int err;
    do {
        // 长标签用已有的连续原文一次完成，避免反复扫描不断增长的尾部。
        // Finish a long tag against the contiguous source rather than repeatedly scanning a growing suffix.
        offered=offered-scan.consumed>=step || len-offered<=step?len:offered+step;
        err=re_legacy_scan_push(&scan,html+scan.consumed,offered-scan.consumed,offered==len,ops);
    } while (!err && !scan.malformed && offered<len);
    *malformed=scan.malformed;
    return err;
}

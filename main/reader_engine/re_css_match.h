/*
 * 中文：原生 DOM 与兼容投影共用的选择器链执行器，不拥有节点、选择器或样式。
 * English: Shared selector-chain execution for DOM and compatible projections; never owns nodes, selectors or styles.
 */
#pragma once
#include "re_css_lex.h"
#include "re_legacy_text.h"
#include <stdint.h>

typedef enum {
    RE_CSS_MATCH_END, ///< 最左选择器通过 / Leftmost compound matched
    RE_CSS_MATCH_PARENT, ///< 直接父节点 / Direct parent
    RE_CSS_MATCH_ANCESTOR, ///< 任一祖先，允许回溯 / Any ancestor with backtracking
    RE_CSS_MATCH_ADJACENT, ///< 前一个元素兄弟 / Previous element sibling
} re_css_relation_t;

typedef struct {
    size_t cursor; ///< 下一选择器区间的起点或范围端点 / Start or limit of the next selector segment
    re_css_relation_t relation; ///< 本段之后的关系 / Relation after this compound
} re_css_match_next_t;

typedef struct {
    const void *context; ///< 同步借用的选择器与节点数据 / Selector and nodes borrowed for this synchronous match
    /// 比较一个组合项，按语法配置扣除工作额度。/ Compare one compound and consume the profile's work units.
    bool (*compound)(const void *ctx,uint32_t node,size_t cursor,unsigned *work,re_css_match_next_t *next);
    uint32_t (*parent)(const void *ctx,uint32_t node); ///< 0 表示无父节点 / Zero when the node has no parent
    /// 兼容配置不支持兄弟关系，可传空。/ Optional for profiles without a sibling relation.
    uint32_t (*previous)(const void *ctx,uint32_t node,unsigned *work);
} re_css_match_ops_t;

/// 从最右项开始运行；每条尝试共享同一工作额度，超限不算匹配。/ Start at the rightmost compound; all backtracking shares the same work budget.
bool re_css_match_chain(const re_css_match_ops_t *ops,uint32_t node,size_t cursor,unsigned depth,unsigned work);
/// 只按 CSS 空白分词；兼容旧书可折叠大小写，原生类和属性值精确比较。/ Split on CSS whitespace; legacy books may fold case, native names and values match exactly.
bool re_css_match_word(const char *text,size_t length,re_css_span_t wanted,bool fold);

#define RE_CSS_LEGACY_RULES 64u
#define RE_CSS_LEGACY_DEPTH RE_LEGACY_TAG_DEPTH
typedef re_legacy_tag_frame_t re_css_legacy_node_t;
typedef void (*re_css_legacy_sheet_fn)(void *ctx,const char *begin,const char *end);
/// 保持兼容内容中 `<style` 的原始扫描边界。/ Walk embedded style sheets using historical raw boundaries.
void re_css_legacy_style_sheets(const char *html,size_t len,re_css_legacy_sheet_fn visit,void *ctx);
/// 修剪并核对旧选择器，输出历史优先级与栈需求。/ Trim and verify a historical selector and report specificity and ancestry requirements.
bool re_css_legacy_selector(re_css_span_t *selector,unsigned *priority,bool *with_ancestors);
/// 用兼容比较规则匹配旧词法标签链。/ Match a borrowed tag chain with historical case and relationship rules.
bool re_css_legacy_match(const re_css_legacy_node_t *ancestors,size_t depth,const char *tag,
                         const char *attrs,const char *end,re_css_span_t selector);

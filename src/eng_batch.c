/**
 * src/eng_batch.c — スプライト・図形描画
 */
#include "eng_internal.h"
#include <math.h>
#include <string.h>

/* ── 描画クリア ─────────────────────────────────────────*/
void eng_clear(ENG_Renderer* r, float red, float green, float blue, float alpha) {
    if (!eng_context_active(r)) return;
    eng_batch_flush(r);  /* 残りバッチをフラッシュ */
    if(r->target.id) {red*=alpha;green*=alpha;blue*=alpha;}
    glClearColor(red, green, blue, alpha);
    glClear(GL_COLOR_BUFFER_BIT);
}

/* ── フラッシュ (フレーム末尾) ──────────────────────────*/
void eng_flush(ENG_Renderer* r) {
    if (!eng_context_active(r)) return;
    eng_batch_flush(r);
    if(!r->target.id)SDL_GL_SwapWindow(r->window);
}

/* ── スプライト描画 ─────────────────────────────────────*/
void eng_draw_sprite(ENG_Renderer* r, ENG_TexID id,
                     float x, float y, float w, float h) {
    if (!eng_context_active(r) || !id) return;
    GLuint gl_id = eng_tex_gl_id(r, id);
    if (!gl_id) return;
    bool target=eng_tex_is_target(r,id);
    eng_batch_push_quad(r,
        x, y, w, h,
        0.0f, target?1.0f:0.0f, 1.0f, target?0.0f:1.0f,
        0.0f, 0.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        gl_id, true
    );
}

void eng_draw_sprite_ex(ENG_Renderer* r, ENG_TexID id,
                        float x, float y, float w, float h,
                        float rot, float ox, float oy,
                        float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r) || !id) return;
    GLuint gl_id = eng_tex_gl_id(r, id);
    if (!gl_id) return;
    bool target=eng_tex_is_target(r,id);
    eng_batch_push_quad(r,
        x, y, w, h,
        0.0f, target?1.0f:0.0f, 1.0f, target?0.0f:1.0f,
        rot, ox, oy,
        cr, cg, cb, ca,
        gl_id, true
    );
}

void eng_draw_sprite_uv(ENG_Renderer* r, ENG_TexID id,
                        float x,  float y,  float w,  float h,
                        float u0, float v0, float u1, float v1) {
    if (!eng_context_active(r) || !id) return;
    GLuint gl_id = eng_tex_gl_id(r, id);
    if (!gl_id) return;
    if(eng_tex_is_target(r,id)) {v0=1-v0;v1=1-v1;}
    eng_batch_push_quad(r,
        x, y, w, h,
        u0, v0, u1, v1,
        0.0f, 0.0f, 0.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        gl_id, true
    );
}

void eng_draw_sprite_uv_ex(ENG_Renderer* r, ENG_TexID id,
                           float x,  float y,  float w,  float h,
                           float u0, float v0, float u1, float v1,
                           float rot, float ox, float oy,
                           float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r) || !id) return;
    GLuint gl_id = eng_tex_gl_id(r, id);
    if (!gl_id) return;
    if(eng_tex_is_target(r,id)) {v0=1-v0;v1=1-v1;}
    eng_batch_push_quad(r,
        x, y, w, h,
        u0, v0, u1, v1,
        rot, ox, oy,
        cr, cg, cb, ca,
        gl_id, true
    );
}

/* ── 矩形 ───────────────────────────────────────────────*/
void eng_fill_rect(ENG_Renderer* r,
                   float x, float y, float w, float h,
                   float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r)) return;
    eng_batch_push_quad(r,
        x, y, w, h,
        0.0f, 0.0f, 1.0f, 1.0f,
        0.0f, 0.0f, 0.0f,
        cr, cg, cb, ca,
        0, false
    );
}

void eng_draw_rect(ENG_Renderer* r,
                   float x, float y, float w, float h,
                   float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r)) return;
    float t = 1.0f; /* 線幅 1px */
    eng_fill_rect(r, x,       y,       w, t, cr, cg, cb, ca);  /* 上 */
    eng_fill_rect(r, x,       y+h-t,   w, t, cr, cg, cb, ca);  /* 下 */
    eng_fill_rect(r, x,       y,       t, h, cr, cg, cb, ca);  /* 左 */
    eng_fill_rect(r, x+w-t,   y,       t, h, cr, cg, cb, ca);  /* 右 */
}

/* ── 円 ─────────────────────────────────────────────────*/
/* 円は小さな矩形のセグメントで近似する簡易実装 */
void eng_fill_circle(ENG_Renderer* r,
                     float cx, float cy, float radius,
                     float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r)) return;
    int segs = 32;
    float step = (float)(2.0 * 3.14159265358979323846 / segs);
    for (int i = 0; i < segs; ++i) {
        float a0 = i * step;
        float a1 = a0 + step;
        float x0 = cx + cosf(a0) * radius;
        float y0 = cy + sinf(a0) * radius;
        float x1 = cx;
        float y1 = cy;
        float x2 = cx + cosf(a1) * radius;
        float y2 = cy + sinf(a1) * radius;
        /* 三角形を 縦幅0の四角形で近似（eng_fill_rectで代替） */
        /* 頂点を直接 push */
        ENG_Batch* b = &r->batch;
        if (b->quad_count > 0 && b->use_tex) eng_batch_flush(r);
        if (b->quad_count >= ENG_MAX_BATCH) eng_batch_flush(r);
        b->use_tex = false; b->current_tex = 0;
        int base = b->quad_count * 4;
        /* 縮退した4頂点 (p0, p1, p2, p2) */
        b->verts[base+0] = (ENG_Vertex){x0,y0, 0,0, cr,cg,cb,ca};
        b->verts[base+1] = (ENG_Vertex){x1,y1, 0,0, cr,cg,cb,ca};
        b->verts[base+2] = (ENG_Vertex){x2,y2, 0,0, cr,cg,cb,ca};
        b->verts[base+3] = (ENG_Vertex){x2,y2, 0,0, cr,cg,cb,ca};
        b->quad_count++;
    }
}

void eng_draw_circle(ENG_Renderer* r,
                     float cx, float cy, float radius,
                     float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r)) return;
    int segs = 32;
    float step = (float)(2.0 * 3.14159265358979323846 / segs);
    for (int i = 0; i < segs; ++i) {
        float a0 = i * step;
        float a1 = a0 + step;
        float x0 = cx + cosf(a0) * radius;
        float y0 = cy + sinf(a0) * radius;
        float x1 = cx + cosf(a1) * radius;
        float y1 = cy + sinf(a1) * radius;
        eng_draw_line(r, x0, y0, x1, y1, cr, cg, cb, ca);
    }
}

/* ── 直線 ───────────────────────────────────────────────*/
void eng_draw_line(ENG_Renderer* r,
                   float x1, float y1, float x2, float y2,
                   float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r)) return;
    float dx = x2 - x1, dy = y2 - y1;
    float len = sqrtf(dx*dx + dy*dy);
    if (len < 0.001f) return;
    float nx = -dy / len, ny = dx / len;
    float t = 1.0f; /* 線幅 1px */
    float hx = nx * t * 0.5f, hy = ny * t * 0.5f;
    /* 直線を薄い矩形に変換 */
    ENG_Batch* b = &r->batch;
    if (b->quad_count > 0 && b->use_tex) eng_batch_flush(r);
    if (b->quad_count >= ENG_MAX_BATCH)  eng_batch_flush(r);
    b->use_tex = false; b->current_tex = 0;
    int base = b->quad_count * 4;
    b->verts[base+0] = (ENG_Vertex){x1+hx, y1+hy, 0,0, cr,cg,cb,ca};
    b->verts[base+1] = (ENG_Vertex){x2+hx, y2+hy, 0,0, cr,cg,cb,ca};
    b->verts[base+2] = (ENG_Vertex){x2-hx, y2-hy, 0,0, cr,cg,cb,ca};
    b->verts[base+3] = (ENG_Vertex){x1-hx, y1-hy, 0,0, cr,cg,cb,ca};
    b->quad_count++;
}

/* ── フリップ描画 ───────────────────────────────────────*/
void eng_draw_sprite_flip(ENG_Renderer* r, ENG_TexID id,
                          float x, float y, float w, float h,
                          bool flip_x, bool flip_y,
                          float rot,
                          float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r) || !id) return;
    GLuint gl_id = eng_tex_gl_id(r, id);
    if (!gl_id) return;
    float u0 = flip_x ? 1.0f : 0.0f;
    float u1 = flip_x ? 0.0f : 1.0f;
    float v0 = flip_y ? 1.0f : 0.0f;
    float v1 = flip_y ? 0.0f : 1.0f;
    if(eng_tex_is_target(r,id)) {v0=1-v0;v1=1-v1;}
    eng_batch_push_quad(r,
        x, y, w, h,
        u0, v0, u1, v1,
        rot, 0.5f, 0.5f,
        cr, cg, cb, ca,
        gl_id, true
    );
}

/* ── クリッピング ───────────────────────────────────────*/
static ClipRect clip_current(const ENG_Renderer* r) {
    return (ClipRect){r->clip_active,r->clip_x,r->clip_y,r->clip_w,r->clip_h};
}
static void clip_apply(ENG_Renderer* r,ClipRect c) {
    eng_batch_flush(r);
    r->clip_active=c.active;r->clip_x=c.x;r->clip_y=c.y;r->clip_w=c.w;r->clip_h=c.h;
    if(c.active){glEnable(GL_SCISSOR_TEST);glScissor(c.x,c.y,c.w,c.h);}
    else glDisable(GL_SCISSOR_TEST);
}
static bool clip_convert(ENG_Renderer* r,float x,float y,float w,float h,ClipRect* c) {
    if(!eng_context_active(r)||!isfinite(x)||!isfinite(y)||!isfinite(w)||!isfinite(h)||w<0||h<0)return false;
    int dw=r->target.id?r->target.w:r->drawable_w,dh=r->target.id?r->target.h:r->drawable_h;
    int lw=r->target.id?r->target.w:r->win_w,lh=r->target.id?r->target.h:r->win_h;
    if(dw<=0||dh<=0||lw<=0||lh<=0)return false;
    double sx=(double)dw/lw,sy=(double)dh/lh;
    int a=(int)floor(fmax(0,fmin(dw,x*sx))),b=(int)ceil(fmax(0,fmin(dw,((double)x+w)*sx)));
    int top=(int)floor(fmax(0,fmin(dh,y*sy))),bottom=(int)ceil(fmax(0,fmin(dh,((double)y+h)*sy)));
    if(w==0)b=a;if(h==0)bottom=top;
    *c=(ClipRect){true,a,dh-bottom,b-a,bottom-top};return true;
}
void eng_clip_begin(ENG_Renderer* r,float x,float y,float w,float h) {
    ClipRect c;if(!clip_convert(r,x,y,w,h,&c))return;
    r->clip_depth=0;clip_apply(r,c);
}
void eng_clip_end(ENG_Renderer* r) {
    if(!eng_context_active(r))return;r->clip_depth=0;clip_apply(r,(ClipRect){0});
}
bool eng_clip_push(ENG_Renderer* r,float x,float y,float w,float h) {
    ClipRect c;
    if(!clip_convert(r,x,y,w,h,&c)||r->clip_depth>=32)return false;
    ClipRect previous=clip_current(r);
    if(previous.active) {
        int x0=c.x>previous.x?c.x:previous.x,y0=c.y>previous.y?c.y:previous.y;
        int x1=c.x+c.w<previous.x+previous.w?c.x+c.w:previous.x+previous.w;
        int y1=c.y+c.h<previous.y+previous.h?c.y+c.h:previous.y+previous.h;
        c=(ClipRect){true,x0,y0,x1>x0?x1-x0:0,y1>y0?y1-y0:0};
    }
    r->clip_stack[r->clip_depth++]=previous;clip_apply(r,c);return true;
}
bool eng_clip_pop(ENG_Renderer* r) {
    if(!eng_context_active(r)||!r->clip_depth)return false;
    clip_apply(r,r->clip_stack[--r->clip_depth]);return true;
}

/* ── 三角形 ─────────────────────────────────────────────*/
void eng_fill_tri(ENG_Renderer* r,
                  float x0, float y0, float x1, float y1, float x2, float y2,
                  float cr, float cg, float cb, float ca) {
    if (!eng_context_active(r)) return;
    ENG_Batch* b = &r->batch;
    if (b->quad_count > 0 && b->use_tex) eng_batch_flush(r);
    if (b->quad_count >= ENG_MAX_BATCH)  eng_batch_flush(r);
    b->use_tex = false; b->current_tex = 0;
    /* 三角形を縮退四辺形として送る (v2=v3 で最後の三角形が縮退) */
    int base = b->quad_count * 4;
    b->verts[base+0] = (ENG_Vertex){x0, y0, 0,0, cr,cg,cb,ca};
    b->verts[base+1] = (ENG_Vertex){x1, y1, 0,0, cr,cg,cb,ca};
    b->verts[base+2] = (ENG_Vertex){x2, y2, 0,0, cr,cg,cb,ca};
    b->verts[base+3] = (ENG_Vertex){x2, y2, 0,0, cr,cg,cb,ca};
    b->quad_count++;
}

void eng_draw_tri(ENG_Renderer* r,
                  float x0, float y0, float x1, float y1, float x2, float y2,
                  float cr, float cg, float cb, float ca) {
    eng_draw_line(r, x0, y0, x1, y1, cr, cg, cb, ca);
    eng_draw_line(r, x1, y1, x2, y2, cr, cg, cb, ca);
    eng_draw_line(r, x2, y2, x0, y0, cr, cg, cb, ca);
}

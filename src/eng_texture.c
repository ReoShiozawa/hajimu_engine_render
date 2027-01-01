/**
 * src/eng_texture.c — テクスチャ読み込み (stb_image)
 */
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "eng_internal.h"
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <stdatomic.h>

/* ── OpenGL テクスチャ生成ヘルパー ──────────────────────*/
static GLuint upload_texture(const unsigned char* pixels,
                             int w, int h, int channels) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);

    GLenum fmt = (channels == 4) ? GL_RGBA :
                 (channels == 3) ? GL_RGB  :
                 (channels == 2) ? GL_RG   : GL_RED;

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0,
                 fmt, GL_UNSIGNED_BYTE, pixels);

    /* フィルタリング: ピクセルアート向けはNEAREST、通常はLINEAR */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

/* 同じプロセスの別contextでも同じ資源IDを発行しない。従来のO(1) slot lookupを保つ。 */
static _Atomic unsigned tex_next[ENG_MAX_TEXTURES];
static int free_slot(const ENG_Renderer* r) {
    for (int i=0;i<ENG_MAX_TEXTURES;++i)
        if (!r->textures[i].used &&
            atomic_load_explicit(&tex_next[i],memory_order_relaxed)<=(unsigned)(INT_MAX-1-i)/ENG_MAX_TEXTURES) return i;
    return -1;
}
static ENG_TexID current_id(const ENG_Renderer* r,int slot) {
    return r->tex_generation[slot]*ENG_MAX_TEXTURES+(unsigned)slot+1;
}
static bool assign_generation(ENG_Renderer* r,int slot) {
    unsigned next=atomic_load_explicit(&tex_next[slot],memory_order_relaxed);
    unsigned max=(INT_MAX-1-slot)/ENG_MAX_TEXTURES;
    while(next<=max) {
        if(atomic_compare_exchange_weak_explicit(&tex_next[slot],&next,next+1,memory_order_relaxed,memory_order_relaxed)) {
            r->tex_generation[slot]=next;return true;
        }
    }
    return false;
}
static int live_slot(const ENG_Renderer* r, ENG_TexID id) {
    if (!r || !id || id>(unsigned)INT_MAX) return -1;
    int slot=(int)((id-1)%ENG_MAX_TEXTURES);
    return r->textures[slot].used && current_id(r,slot)==id ? slot:-1;
}

/* ── テクスチャ解放 ─────────────────────────────────────*/
void eng_free_texture(ENG_Renderer* r, ENG_TexID id) {
    int slot=live_slot(r,id);
    if (!eng_context_active(r) || slot<0 || r->target.id==id) return;

    if (r->batch.quad_count && r->batch.use_tex && r->batch.current_tex == r->textures[slot].gl_id)
        eng_batch_flush(r);
    glDeleteTextures(1, &r->textures[slot].gl_id);
    if(r->textures[slot].target_fbo) { glDeleteFramebuffers(1,&r->textures[slot].target_fbo); --r->target_count; }
    if (r->textures[slot].dynamic_rgba || r->textures[slot].target_fbo)
        r->dynamic_texture_bytes-=(size_t)r->textures[slot].w*r->textures[slot].h*4;
    memset(&r->textures[slot], 0, sizeof(r->textures[slot]));
    r->tex_count--;
}

/* ── クエリ ─────────────────────────────────────────────*/
int eng_tex_width(ENG_Renderer* r, ENG_TexID id) {
    int slot=live_slot(r,id);
    return (slot>=0)
           ? r->textures[slot].w : 0;
}

int eng_tex_height(ENG_Renderer* r, ENG_TexID id) {
    int slot=live_slot(r,id);
    return (slot>=0)
           ? r->textures[slot].h : 0;
}

/* ── テクスチャの GL ID を取得 (バッチ内部用) ──────────*/
GLuint eng_tex_gl_id(ENG_Renderer* r, ENG_TexID id) {
    int slot=live_slot(r,id);
    if(r && r->target.id==id)return 0; /* feedback loopを拒否 */
    return (slot>=0 && (!r->textures[slot].target_fbo || r->textures[slot].target_ready))
           ? r->textures[slot].gl_id : 0;
}

/* GPUが入力をどう解釈するかは、呼び出し側のunpack状態に依存させない。
 * PBOが設定されているとポインタをオフセットと解釈するので、転送中だけ外す。 */
typedef struct {
    GLint active, binding, pbo, alignment, row, skip_x, skip_y;
} UnpackScope;
static void begin_unpack(UnpackScope* s) {
    glGetIntegerv(GL_ACTIVE_TEXTURE,&s->active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&s->binding);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&s->pbo);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&s->alignment);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&s->row);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&s->skip_x);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&s->skip_y);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1); glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS,0); glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
}
static void end_unpack(const UnpackScope* s) {
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,(GLuint)s->pbo);
    glPixelStorei(GL_UNPACK_ALIGNMENT,s->alignment); glPixelStorei(GL_UNPACK_ROW_LENGTH,s->row);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS,s->skip_x); glPixelStorei(GL_UNPACK_SKIP_ROWS,s->skip_y);
    glBindTexture(GL_TEXTURE_2D,(GLuint)s->binding);
    glActiveTexture((GLenum)s->active);
}
/* ── テクスチャロード ───────────────────────────────────*/
ENG_TexID eng_load_texture(ENG_Renderer* r, const char* path) {
    if (!eng_context_active(r) || !path) return 0;

    /* 空きスロットを探す */
    int slot=free_slot(r);
    if (slot < 0) {
        fprintf(stderr, "[eng_render] テクスチャスロット不足\n");
        return 0;
    }

    /* stb_image でロード (Y 軸を反転: OpenGL は Y 下→上) */
    stbi_set_flip_vertically_on_load(0); /* スプライトは反転しない */
    int w, h, ch;
    unsigned char* pixels = stbi_load(path, &w, &h, &ch, 4);
    if (!pixels) {
        fprintf(stderr, "[eng_render] テクスチャロード失敗: %s — %s\n",
                path, stbi_failure_reason());
        return 0;
    }

    if(w<=0||h<=0||w>4096||h>4096||glGetError()!=GL_NO_ERROR){stbi_image_free(pixels);return 0;}
    UnpackScope state;begin_unpack(&state);
    GLuint gl_id=upload_texture(pixels,w,h,4);
    GLenum err=glGetError();end_unpack(&state);stbi_image_free(pixels);
    if(!gl_id||err!=GL_NO_ERROR||!assign_generation(r,slot)) {glDeleteTextures(1,&gl_id);return 0;}

    r->textures[slot].gl_id = gl_id;
    r->textures[slot].w     = w;
    r->textures[slot].h     = h;
    r->textures[slot].used  = true;
    r->tex_count++;

    return current_id(r,slot);
}

static bool rgba_size(int w,int h,size_t bytes) {
    return w>0 && h>0 && w<=4096 && h<=4096 && bytes==(size_t)w*(size_t)h*4;
}
ENG_TexID eng_create_rgba(ENG_Renderer* r,int w,int h,const uint8_t* data,size_t bytes) {
    const size_t budget=64u*1024u*1024u;
    if (!eng_context_active(r) || !data || !rgba_size(w,h,bytes) || bytes>budget-r->dynamic_texture_bytes) return 0;
    int slot=free_slot(r);
    if (slot<0 || glGetError()!=GL_NO_ERROR) return 0;
    UnpackScope state; begin_unpack(&state);
    GLuint gl_id=upload_texture(data,w,h,4);
    GLenum err=glGetError();
    end_unpack(&state);
    if (!gl_id || err!=GL_NO_ERROR || !assign_generation(r,slot)) { glDeleteTextures(1,&gl_id); return 0; }
    r->textures[slot]=(ENG_TexEntry){.gl_id=gl_id,.w=w,.h=h,.used=true,.dynamic_rgba=true};
    ++r->tex_count; r->dynamic_texture_bytes+=bytes;
    return current_id(r,slot);
}
bool eng_update_rgba(ENG_Renderer* r,ENG_TexID id,int x,int y,int w,int h,
                     const uint8_t* data,size_t bytes) {
    int slot=live_slot(r,id);
    if (!eng_context_active(r) || slot<0 || !data || !rgba_size(w,h,bytes)) return false;
    ENG_TexEntry* tex=&r->textures[slot];
    if (!tex->dynamic_rgba || x<0 || y<0 || w>tex->w || h>tex->h ||
        x>tex->w-w || y>tex->h-h || glGetError()!=GL_NO_ERROR) return false;
    UnpackScope state; begin_unpack(&state);
    /* 編集前に積まれたスプライトは以前の色で描画してから更新する。 */
    if (r->batch.quad_count && r->batch.use_tex && r->batch.current_tex==tex->gl_id)
        eng_batch_flush(r);
    glBindTexture(GL_TEXTURE_2D,tex->gl_id);
    glTexSubImage2D(GL_TEXTURE_2D,0,x,y,w,h,GL_RGBA,GL_UNSIGNED_BYTE,data);
    GLenum err=glGetError();
    end_unpack(&state);
    return err==GL_NO_ERROR;
}

bool eng_tex_is_target(ENG_Renderer* r,ENG_TexID id) {
    int slot=live_slot(r,id);return slot>=0 && r->textures[slot].target_fbo!=0;
}
bool eng_gl_is_target(ENG_Renderer* r,GLuint gl_id) {
    if(!r||!r->target_count)return false;
    for(int i=0;i<ENG_MAX_TEXTURES;++i)
        if(r->textures[i].target_fbo && r->textures[i].gl_id==gl_id)return true;
    return false;
}
static bool target_context(ENG_Renderer* r) {return eng_context_active(r);}
ENG_TexID eng_target_create(ENG_Renderer* r,int w,int h) {
    if(!target_context(r)||w<=0||h<=0||w>4096||h>4096)return 0;
    size_t bytes=(size_t)w*h*4;const size_t budget=64u*1024u*1024u;
    int slot=free_slot(r);
    if(slot<0||bytes>budget-r->dynamic_texture_bytes||glGetError()!=GL_NO_ERROR)return 0;
    UnpackScope scope;begin_unpack(&scope);
    GLint draw,read;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    GLuint tex=0,fbo=0;
    glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
    bool ok=tex&&fbo&&glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE&&glGetError()==GL_NO_ERROR;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)draw);glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)read);end_unpack(&scope);
    if(!ok||!assign_generation(r,slot)){glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&tex);return 0;}
    r->textures[slot]=(ENG_TexEntry){.gl_id=tex,.target_fbo=fbo,.used=true,.w=w,.h=h};
    r->dynamic_texture_bytes+=bytes;++r->tex_count;++r->target_count;
    return current_id(r,slot);
}
static void restore_cap(GLenum cap,GLboolean enabled) {if(enabled)glEnable(cap);else glDisable(cap);}
static bool target_begin_impl(ENG_Renderer* r,ENG_TexID id,bool partial,
                              int x,int y,int w,int h,float red,float green,float blue,float alpha) {
    int slot=live_slot(r,id);
    if(!target_context(r)||slot<0||r->target.id||!r->textures[slot].target_fbo||
        !(red>=0&&red<=1&&green>=0&&green<=1&&blue>=0&&blue<=1&&alpha>=0&&alpha<=1)||
        glGetError()!=GL_NO_ERROR)return false;
    const ENG_TexEntry* dest=&r->textures[slot];
    if(partial && (!dest->target_ready||x<0||y<0||w<=0||h<=0||w>dest->w||h>dest->h||
                   x>dest->w-w||y>dest->h-h)) return false;
    eng_batch_flush(r); /* 旧描画先へのキューを先に確定 */
    TargetScope* s=&r->target;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&s->draw);glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&s->read);
    glGetIntegerv(GL_VIEWPORT,s->viewport);glGetIntegerv(GL_CURRENT_PROGRAM,&s->prog);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&s->vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&s->array);
    glGetIntegerv(GL_ACTIVE_TEXTURE,&s->active);glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&s->tex0);glGetIntegerv(GL_SCISSOR_BOX,s->scissor);
    glGetFloatv(GL_COLOR_CLEAR_VALUE,s->clear);glGetBooleanv(GL_COLOR_WRITEMASK,s->color_mask);
    glGetIntegerv(GL_BLEND_SRC_RGB,&s->src_rgb);glGetIntegerv(GL_BLEND_DST_RGB,&s->dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA,&s->src_alpha);glGetIntegerv(GL_BLEND_DST_ALPHA,&s->dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB,&s->eq_rgb);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&s->eq_alpha);
    s->old_scissor=glIsEnabled(GL_SCISSOR_TEST);s->old_blend=glIsEnabled(GL_BLEND);
    s->depth=glIsEnabled(GL_DEPTH_TEST);s->stencil=glIsEnabled(GL_STENCIL_TEST);
    s->cull=glIsEnabled(GL_CULL_FACE);s->srgb=glIsEnabled(GL_FRAMEBUFFER_SRGB);
    s->camera[0]=r->cam_x;s->camera[1]=r->cam_y;s->camera[2]=r->cam_zoom;s->camera[3]=r->cam_rot_deg;
    s->previous_clip=(ClipRect){r->clip_active,r->clip_x,r->clip_y,r->clip_w,r->clip_h};
    s->clip_depth=r->clip_depth;memcpy(s->clips,r->clip_stack,sizeof(s->clips));
    r->clip_active=false;r->clip_depth=0;
    s->id=id;s->w=dest->w;s->h=dest->h;
    s->damage_floor=partial?(ClipRect){true,x,s->h-y-h,w,h}:(ClipRect){0};
    r->textures[slot].target_ready=false;
    glBindFramebuffer(GL_FRAMEBUFFER,r->textures[slot].target_fbo);glViewport(0,0,s->w,s->h);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);glDisable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_BLEND);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    r->cam_x=r->cam_y=r->cam_rot_deg=0;r->cam_zoom=1;eng_update_proj(r);
    if(partial) {
        r->clip_active=true; r->clip_x=x; r->clip_y=s->h-y-h; r->clip_w=w; r->clip_h=h;
        glEnable(GL_SCISSOR_TEST); glScissor(r->clip_x,r->clip_y,w,h);
    }
    eng_clear(r,red,green,blue,alpha);
    if(glGetError()!=GL_NO_ERROR){eng_target_end(r);r->textures[slot].target_ready=false;return false;}
    return true;
}
bool eng_target_begin(ENG_Renderer* r,ENG_TexID id,float red,float green,float blue,float alpha) {
    return target_begin_impl(r,id,false,0,0,0,0,red,green,blue,alpha);
}
bool eng_target_begin_region(ENG_Renderer* r,ENG_TexID id,int x,int y,int w,int h,
                             float red,float green,float blue,float alpha) {
    return target_begin_impl(r,id,true,x,y,w,h,red,green,blue,alpha);
}
bool eng_target_end(ENG_Renderer* r) {
    if(!target_context(r)||!r->target.id)return false;
    TargetScope* s=&r->target;int slot=live_slot(r,s->id);
    eng_batch_flush(r);
    bool ok=glGetError()==GL_NO_ERROR;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)s->draw);glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)s->read);
    glViewport(s->viewport[0],s->viewport[1],s->viewport[2],s->viewport[3]);
    glScissor(s->scissor[0],s->scissor[1],s->scissor[2],s->scissor[3]);
    glClearColor(s->clear[0],s->clear[1],s->clear[2],s->clear[3]);
    glColorMask(s->color_mask[0],s->color_mask[1],s->color_mask[2],s->color_mask[3]);
    glBlendFuncSeparate(s->src_rgb,s->dst_rgb,s->src_alpha,s->dst_alpha);
    glBlendEquationSeparate(s->eq_rgb,s->eq_alpha);
    restore_cap(GL_SCISSOR_TEST,s->old_scissor);restore_cap(GL_BLEND,s->old_blend);
    restore_cap(GL_DEPTH_TEST,s->depth);restore_cap(GL_STENCIL_TEST,s->stencil);
    restore_cap(GL_CULL_FACE,s->cull);restore_cap(GL_FRAMEBUFFER_SRGB,s->srgb);
    r->cam_x=s->camera[0];r->cam_y=s->camera[1];r->cam_zoom=s->camera[2];r->cam_rot_deg=s->camera[3];
    r->clip_active=s->previous_clip.active;r->clip_x=s->previous_clip.x;r->clip_y=s->previous_clip.y;
    r->clip_w=s->previous_clip.w;r->clip_h=s->previous_clip.h;r->clip_depth=s->clip_depth;
    memcpy(r->clip_stack,s->clips,sizeof(s->clips));s->id=0;s->damage_floor=(ClipRect){0};eng_update_proj(r);
    glUseProgram((GLuint)s->prog);glBindVertexArray((GLuint)s->vao);glBindBuffer(GL_ARRAY_BUFFER,(GLuint)s->array);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,(GLuint)s->tex0);glActiveTexture((GLenum)s->active);
    if(slot>=0)r->textures[slot].target_ready=ok;
    return ok&&slot>=0;
}
bool eng_target_read(ENG_Renderer* r,ENG_TexID id,int x,int y,int w,int h,uint8_t* out,size_t bytes) {
    int slot=live_slot(r,id);
    if(!target_context(r)||slot<0||!out||r->target.id==id||!r->textures[slot].target_ready||
        !rgba_size(w,h,bytes))return false;
    const ENG_TexEntry* t=&r->textures[slot];
    if(x<0||y<0||w>t->w||h>t->h||x>t->w-w||y>t->h-h||glGetError()!=GL_NO_ERROR)return false;
    GLint read,pack,alignment,row,skip_x,skip_y;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
    glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(GL_PACK_ROW_LENGTH,&row);
    glGetIntegerv(GL_PACK_SKIP_PIXELS,&skip_x);glGetIntegerv(GL_PACK_SKIP_ROWS,&skip_y);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,t->target_fbo);glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindBuffer(GL_PIXEL_PACK_BUFFER,0);glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
    glPixelStorei(GL_PACK_SKIP_PIXELS,0);glPixelStorei(GL_PACK_SKIP_ROWS,0);
    glReadPixels(x,t->h-y-h,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out);
    bool ok=glGetError()==GL_NO_ERROR;
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)read);glBindBuffer(GL_PIXEL_PACK_BUFFER,(GLuint)pack);
    glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(GL_PACK_ROW_LENGTH,row);glPixelStorei(GL_PACK_SKIP_PIXELS,skip_x);glPixelStorei(GL_PACK_SKIP_ROWS,skip_y);
    if(!ok)return false;
    for(int a=0,b=h-1;a<b;++a,--b)for(int k=0;k<w*4;++k) {
        uint8_t v=out[a*w*4+k];out[a*w*4+k]=out[b*w*4+k];out[b*w*4+k]=v;
    }
    /* GPUではpremultiplied alpha。外部へはstraight RGBA8に戻す。 */
    for(size_t i=0;i<bytes;i+=4)for(int k=0;k<3;++k) {
        unsigned a=out[i+3],v=a?((unsigned)out[i+k]*255u+a/2)/a:0;
        out[i+k]=(uint8_t)(v>255?255:v);
    }
    return true;
}

bool eng_target_invalidate(ENG_Renderer* r,ENG_TexID id) {
    int slot=live_slot(r,id);
    if(!target_context(r)||slot<0||!r->textures[slot].target_fbo||r->target.id==id||glGetError()!=GL_NO_ERROR)return false;
    if(r->batch.quad_count&&r->batch.use_tex&&r->batch.current_tex==r->textures[slot].gl_id)eng_batch_flush(r);
    if(glGetError()!=GL_NO_ERROR)return false;
    r->textures[slot].target_ready=false;return true;
}
ENG_TexID eng_target_rebuild(ENG_Renderer* r,ENG_TexID old,int w,int h) {
    int slot=live_slot(r,old);
    if(!target_context(r)||slot<0||!r->textures[slot].target_fbo||r->target.id||glGetError()!=GL_NO_ERROR)return 0;
    if(r->batch.quad_count&&r->batch.use_tex&&r->batch.current_tex==r->textures[slot].gl_id)eng_batch_flush(r);
    if(glGetError()!=GL_NO_ERROR)return 0;
    // 新旧両方が従来のGPU予算に収まる場合だけ先に作る。失敗時は旧画像を保持。
    ENG_TexID next=eng_target_create(r,w,h);if(!next)return 0;
    eng_free_texture(r,old);return next;
}

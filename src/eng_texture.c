/**
 * src/eng_texture.c — テクスチャ読み込み (stb_image)
 */
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "eng_internal.h"
#include <stdio.h>
#include <limits.h>
#include <string.h>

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

/* 世代の上限に達したスロットは再利用しない。IDははじむのint経由でも表現可能。 */
static int free_slot(const ENG_Renderer* r) {
    for (int i=0;i<ENG_MAX_TEXTURES;++i)
        if (!r->textures[i].used && r->tex_generation[i]<=(unsigned)(INT_MAX-1-i)/ENG_MAX_TEXTURES) return i;
    return -1;
}
static ENG_TexID current_id(const ENG_Renderer* r,int slot) {
    return r->tex_generation[slot]*ENG_MAX_TEXTURES+(unsigned)slot+1;
}
static int live_slot(const ENG_Renderer* r, ENG_TexID id) {
    if (!r || !id || id>(unsigned)INT_MAX) return -1;
    int slot=(int)((id-1)%ENG_MAX_TEXTURES);
    return r->textures[slot].used && current_id(r,slot)==id ? slot:-1;
}

/* ── テクスチャロード ───────────────────────────────────*/
ENG_TexID eng_load_texture(ENG_Renderer* r, const char* path) {
    if (!r || !path) return 0;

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

    GLuint gl_id = upload_texture(pixels, w, h, 4);
    stbi_image_free(pixels);

    r->textures[slot].gl_id = gl_id;
    r->textures[slot].w     = w;
    r->textures[slot].h     = h;
    r->textures[slot].used  = true;
    r->tex_count++;

    return current_id(r,slot);
}

/* ── テクスチャ解放 ─────────────────────────────────────*/
void eng_free_texture(ENG_Renderer* r, ENG_TexID id) {
    int slot=live_slot(r,id);
    if (slot<0) return;

    if (r->batch.quad_count && r->batch.use_tex && r->batch.current_tex == r->textures[slot].gl_id)
        eng_batch_flush(r);
    glDeleteTextures(1, &r->textures[slot].gl_id);
    if (r->textures[slot].dynamic_rgba)
        r->dynamic_texture_bytes-=(size_t)r->textures[slot].w*r->textures[slot].h*4;
    ++r->tex_generation[slot];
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
    return (slot>=0)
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
static bool rgba_size(int w,int h,size_t bytes) {
    return w>0 && h>0 && w<=4096 && h<=4096 && bytes==(size_t)w*(size_t)h*4;
}
ENG_TexID eng_create_rgba(ENG_Renderer* r,int w,int h,const uint8_t* data,size_t bytes) {
    const size_t budget=64u*1024u*1024u;
    if (!r || !data || !rgba_size(w,h,bytes) || bytes>budget-r->dynamic_texture_bytes) return 0;
    int slot=free_slot(r);
    if (slot<0 || glGetError()!=GL_NO_ERROR) return 0;
    UnpackScope state; begin_unpack(&state);
    GLuint gl_id=upload_texture(data,w,h,4);
    GLenum err=glGetError();
    end_unpack(&state);
    if (!gl_id || err!=GL_NO_ERROR) { glDeleteTextures(1,&gl_id); return 0; }
    r->textures[slot]=(ENG_TexEntry){.gl_id=gl_id,.w=w,.h=h,.used=true,.dynamic_rgba=true};
    ++r->tex_count; r->dynamic_texture_bytes+=bytes;
    return current_id(r,slot);
}
bool eng_update_rgba(ENG_Renderer* r,ENG_TexID id,int x,int y,int w,int h,
                     const uint8_t* data,size_t bytes) {
    int slot=live_slot(r,id);
    if (slot<0 || !data || !rgba_size(w,h,bytes)) return false;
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

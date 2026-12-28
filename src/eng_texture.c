/**
 * src/eng_texture.c — テクスチャ読み込み (stb_image)
 */
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "eng_internal.h"
#include <stdio.h>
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

/* ── テクスチャロード ───────────────────────────────────*/
static ENG_TexID store_pixels(ENG_Renderer* r, unsigned char* pixels, int w, int h) {
    if (!pixels) return 0;

    /* 空きスロットを探す */
    int slot = -1;
    for (int i = 0; i < ENG_MAX_TEXTURES; ++i) {
        if (!r->textures[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        stbi_image_free(pixels);
        fprintf(stderr, "[eng_render] テクスチャスロット不足\n");
        return 0;
    }

    GLuint gl_id = upload_texture(pixels, w, h, 4);
    stbi_image_free(pixels);

    r->textures[slot].gl_id = gl_id;
    r->textures[slot].w     = w;
    r->textures[slot].h     = h;
    r->textures[slot].used  = true;
    r->tex_count++;

    /* ID は slot + 1 (0 = 無効値 の予約) */
    return (ENG_TexID)(slot + 1);
}

/* ── テクスチャ解放 ─────────────────────────────────────*/
ENG_TexID eng_load_texture(ENG_Renderer* r, const char* path) {
    if (!r || !path) return 0;
    /* 反転は既定のまま。並行展開中にグローバル設定を書き換えない。 */
    int w = 0, h = 0;
    unsigned char* pixels = stbi_load(path, &w, &h, NULL, 4);
    return store_pixels(r, pixels, w, h);
}

/* ワーカーには描画器や言語処理系の値を渡さない。 */
typedef struct ENG_Decode {
    SDL_Thread* thread;
    SDL_atomic_t done;
    char* path;
    unsigned char* pixels;
    int w, h;
} ENG_Decode;

static int SDLCALL decode(void* data) {
    ENG_Decode* d = data;
    FILE* fp = fopen(d->path, "rb");
    if (fp) {
        int w, h;
        if (stbi_info_from_file(fp, &w, &h, NULL) && w > 0 && h > 0 &&
            w <= 16384 && h <= 16384 && w * h <= 48 * 1024 * 1024)
            d->pixels = stbi_load_from_file(fp, &d->w, &d->h, NULL, 4);
        fclose(fp);
    }
    SDL_AtomicSet(&d->done, 1);
    return 0;
}

bool eng_texture_begin(ENG_Renderer* r, const char* path) {
    if (!r || !path || !*path || r->decode) return false;
    ENG_Decode* d = SDL_calloc(1, sizeof(*d));
    if (!d) return false;
    d->path = SDL_strdup(path);
    if (d->path) d->thread = SDL_CreateThread(decode, "texture", d);
    if (!d->thread) {
        SDL_free(d->path);
        SDL_free(d);
        return false;
    }
    r->decode = d;
    return true;
}

void eng_texture_join(ENG_Renderer* r) {
    ENG_Decode* d = r->decode;
    if (!d) return;
    SDL_WaitThread(d->thread, NULL);
    stbi_image_free(d->pixels);
    SDL_free(d->path);
    SDL_free(d);
    r->decode = NULL;
}

int eng_texture_poll(ENG_Renderer* r) {
    if (!r || !r->decode) return -1;
    ENG_Decode* d = r->decode;
    if (!SDL_AtomicGet(&d->done)) return 0;
    ENG_TexID id = store_pixels(r, d->pixels, d->w, d->h);
    d->pixels = NULL;
    eng_texture_join(r);
    return id ? (int)id : -1;
}

void eng_free_texture(ENG_Renderer* r, ENG_TexID id) {
    if (!r || id == 0) return;
    int slot = (int)id - 1;
    if (slot < 0 || slot >= ENG_MAX_TEXTURES) return;
    if (!r->textures[slot].used) return;

    if (r->batch.quad_count && r->batch.use_tex && r->batch.current_tex == r->textures[slot].gl_id)
        eng_batch_flush(r);
    glDeleteTextures(1, &r->textures[slot].gl_id);
    memset(&r->textures[slot], 0, sizeof(r->textures[slot]));
    r->tex_count--;
}

/* ── クエリ ─────────────────────────────────────────────*/
int eng_tex_width(ENG_Renderer* r, ENG_TexID id) {
    if (!r || id == 0) return 0;
    int slot = (int)id - 1;
    return (slot >= 0 && slot < ENG_MAX_TEXTURES && r->textures[slot].used)
           ? r->textures[slot].w : 0;
}

int eng_tex_height(ENG_Renderer* r, ENG_TexID id) {
    if (!r || id == 0) return 0;
    int slot = (int)id - 1;
    return (slot >= 0 && slot < ENG_MAX_TEXTURES && r->textures[slot].used)
           ? r->textures[slot].h : 0;
}

/* ── テクスチャの GL ID を取得 (バッチ内部用) ──────────*/
GLuint eng_tex_gl_id(ENG_Renderer* r, ENG_TexID id) {
    if (!r || id == 0) return 0;
    int slot = (int)id - 1;
    return (slot >= 0 && slot < ENG_MAX_TEXTURES && r->textures[slot].used)
           ? r->textures[slot].gl_id : 0;
}

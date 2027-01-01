/**
 * eng_internal.h — エンジン内部構造体定義
 * src/ からのみインクルードする
 */
#pragma once

#include "eng_render.h"

#ifdef __APPLE__
  #ifndef GL_SILENCE_DEPRECATION
    #define GL_SILENCE_DEPRECATION
  #endif
  #include <OpenGL/gl3.h>
  #include <OpenGL/OpenGL.h>
#elif defined(__linux__)
  #define GL_GLEXT_PROTOTYPES
  #include <GL/gl.h>
  #include <GL/glext.h>
#elif defined(_WIN32)
  #include <SDL2/SDL_opengl.h>
  #include <SDL2/SDL_opengl_glext.h>
  #include "win_gl.h"
#endif

#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

/* ── スプライトバッチ ───────────────────────────────────*/
#define ENG_MAX_BATCH   4096   /* 1バッチ最大スプライト数 */
#define ENG_MAX_TEXTURES 1024
#define ENG_MAX_FONTS      16

typedef struct {
    float x, y;   /* 位置 */
    float u, v;   /* UV */
    float r, g, b, a; /* 色 */
} ENG_Vertex;  /* 32 bytes */

typedef struct {
    GLuint  vao, vbo, ibo, blank_tex;
    ENG_Vertex verts[ENG_MAX_BATCH * 4];
    int     quad_count;
    GLuint  current_tex;  /* 現在バインド中のテクスチャ */
    bool    use_tex;
    GLuint  prog;         /* シェーダープログラム */
    GLint   loc_proj;
    GLint   loc_use_tex;
    GLint   loc_tex,loc_premul;
} ENG_Batch;

/* ── テクスチャエントリ ─────────────────────────────────*/
typedef struct {
    GLuint gl_id, target_fbo;
    bool dynamic_rgba, target_ready;
    int    w, h;
    bool   used;
} ENG_TexEntry;

/* ── フォントエントリ ───────────────────────────────────*/
#define ENG_FONT_ATLAS_W 2048
#define ENG_FONT_ATLAS_H 2048
#define ENG_MAX_FONT_GLYPHS 8192

typedef struct {
    uint32_t codepoint;
    int      x, y, w, h;
    float    xoff, yoff;
    float    advance;
} ENG_FontGlyph;

typedef struct {
    ENG_FontID id;
    GLuint  atlas_tex;
    float   size;
    float   scale;
    float   raster_ratio; /* 字形画像だけを高解像度化し、配置は論理座標を維持する。 */
    bool    used,auto_density;
    ENG_FontID fallback[4];
    uint32_t fallback_count;
    size_t ttf_bytes;
    unsigned char* ttf_data;
    void*   font_info; /* stbtt_fontinfo */
    ENG_FontGlyph* glyphs;
    int     glyph_count;
    int     atlas_x, atlas_y, atlas_row_h;
} ENG_FontEntry;

/* ── メインレンダラー構造体 ────────────────────────────*/
typedef struct { bool active; int x,y,w,h; } ClipRect;
typedef struct {
    ENG_TexID id;
    int w,h;
    GLint draw,read,viewport[4],prog,vao,array,active,tex0,scissor[4],src_rgb,dst_rgb,src_alpha,dst_alpha,eq_rgb,eq_alpha;
    GLfloat clear[4];
    GLboolean old_scissor,old_blend,depth,stencil,cull,srgb,color_mask[4];
    float camera[4];
    ClipRect clips[32],previous_clip,damage_floor;
    unsigned clip_depth;
} TargetScope;
struct ENG_Renderer {
    /* SDL */
    SDL_Window*   window;
    SDL_GLContext gl_ctx;
#ifdef __APPLE__
    CGLContextObj native_context;
#endif
    int           win_w, win_h;       /* SDLの論理座標サイズ */
    int           drawable_w, drawable_h; /* OpenGLの物理解像度 */

    /* タイミング */
    uint64_t start_tick;
    uint64_t prev_tick;
    double   delta;
    double   fps;

    /* 入力 */
    const uint8_t* key_state;     /* SDL_GetKeyboardState */
    uint8_t  key_prev[512];
    float    mouse_x, mouse_y;
    float    mouse_px, mouse_py;  /* 前フレームのマウス座標 (dx/dy 計算用) */
    uint32_t mouse_state;         /* SDL_GetMouseState */
    uint32_t mouse_prev;
    float    mouse_wheel;         /* このフレームのホイール量 */
    bool     quit_requested;

    /* FPS キャップ */
    int      fps_cap;             /* 0=無制限 */
    uint64_t frame_end_tick;      /* 前フレーム終了時刻 */

    /* クリッピング矩形 */
    bool     clip_active;
    int      clip_x, clip_y, clip_w, clip_h;
    ClipRect clip_stack[32];
    unsigned clip_depth;
    TargetScope target;
    int target_count;

    /* カメラ */
    float cam_x, cam_y, cam_zoom, cam_rot_deg;

    /* バッチ */
    ENG_Batch batch;
    ENG_BatchMetrics metrics;

    /* テクスチャプール */
    ENG_TexEntry textures[ENG_MAX_TEXTURES];
    unsigned tex_generation[ENG_MAX_TEXTURES];
    size_t dynamic_texture_bytes;
    int          tex_count;

    /* フォントプール */
    ENG_FontEntry fonts[ENG_MAX_FONTS];
    int           font_count;
    size_t font_bytes;
};

/* ── 内部関数 ───────────────────────────────────────────*/
bool eng_context_active(ENG_Renderer*);
bool eng_shader_init(ENG_Batch* b);
void eng_batch_init(ENG_Batch* b, GLuint prog);
void eng_batch_flush(ENG_Renderer* r);
void eng_batch_push_quad(ENG_Renderer* r,
    float x, float y, float w, float h,
    float u0, float v0, float u1, float v1,
    float rot, float ox, float oy,
    float cr, float cg, float cb, float ca,
    GLuint tex, bool use_tex);
void eng_update_proj(ENG_Renderer* r);
GLuint eng_tex_gl_id(ENG_Renderer* r, ENG_TexID id);
bool eng_tex_is_target(ENG_Renderer*,ENG_TexID);
bool eng_gl_is_target(ENG_Renderer*,GLuint);

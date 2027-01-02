/**
 * eng_render.h — はじむ用 2D レンダリングエンジン 公開 C API
 *
 * スタック: SDL2 (ウィンドウ/入力) + OpenGL 3.3 (描画)
 *           stb_image (テクスチャ) + stb_truetype (フォント)
 *
 * 使い方:
 *   ENG_Renderer* r = eng_create("ゲーム", 1280, 720);
 *   while (eng_update(r)) {
 *       eng_clear(r, 0.1f, 0.1f, 0.2f, 1.0f);
 *       eng_draw_sprite(r, tex, 100, 100, 64, 64);
 *       eng_flush(r);
 *   }
 *   eng_destroy(r);
 *
 * Copyright (c) 2026 Reo Shiozawa — MIT License
 */
#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ── 型定義 ─────────────────────────────────────────────*/
typedef struct ENG_Renderer ENG_Renderer;
typedef uint32_t ENG_TexID;   /* 0 = 無効 */
typedef uint32_t ENG_FontID;  /* 0 = 無効 */

/* ── キーコード (SDL_Scancodeと対応) ────────────────────*/
typedef enum {
    ENG_KEY_UNKNOWN    = 0,
    ENG_KEY_A          = 4,
    ENG_KEY_B          = 5,
    ENG_KEY_C          = 6,
    ENG_KEY_D          = 7,
    ENG_KEY_E          = 8,
    ENG_KEY_F          = 9,
    ENG_KEY_G          = 10,
    ENG_KEY_H          = 11,
    ENG_KEY_I          = 12,
    ENG_KEY_J          = 13,
    ENG_KEY_K          = 14,
    ENG_KEY_L          = 15,
    ENG_KEY_M          = 16,
    ENG_KEY_N          = 17,
    ENG_KEY_O          = 18,
    ENG_KEY_P          = 19,
    ENG_KEY_Q          = 20,
    ENG_KEY_R          = 21,
    ENG_KEY_S          = 22,
    ENG_KEY_T          = 23,
    ENG_KEY_U          = 24,
    ENG_KEY_V          = 25,
    ENG_KEY_W          = 26,
    ENG_KEY_X          = 27,
    ENG_KEY_Y          = 28,
    ENG_KEY_Z          = 29,
    ENG_KEY_1          = 30,
    ENG_KEY_2          = 31,
    ENG_KEY_3          = 32,
    ENG_KEY_4          = 33,
    ENG_KEY_5          = 34,
    ENG_KEY_6          = 35,
    ENG_KEY_7          = 36,
    ENG_KEY_8          = 37,
    ENG_KEY_9          = 38,
    ENG_KEY_0          = 39,
    ENG_KEY_RETURN     = 40,
    ENG_KEY_ESCAPE     = 41,
    ENG_KEY_BACKSPACE  = 42,
    ENG_KEY_TAB        = 43,
    ENG_KEY_SPACE      = 44,
    ENG_KEY_UP         = 82,
    ENG_KEY_DOWN       = 81,
    ENG_KEY_LEFT       = 80,
    ENG_KEY_RIGHT      = 79,
    ENG_KEY_LSHIFT     = 225,
    ENG_KEY_RSHIFT     = 229,
    ENG_KEY_LCTRL      = 224,
    ENG_KEY_RCTRL      = 228,
    ENG_KEY_F1         = 58,
    ENG_KEY_F2         = 59,
    ENG_KEY_F3         = 60,
    ENG_KEY_F4         = 61,
    ENG_KEY_F5         = 62,
    ENG_KEY_F12        = 69,
} ENG_Key;

/* ── マウスボタン ───────────────────────────────────────*/
#define ENG_MOUSE_LEFT   1
#define ENG_MOUSE_MIDDLE 2
#define ENG_MOUSE_RIGHT  3

/* ── ライフサイクル ─────────────────────────────────────*/

/** ウィンドウ + OpenGL コンテキストを作成する */
ENG_Renderer* eng_create(const char* title, int width, int height);
ENG_Renderer* eng_create_hidden(int width,int height);
bool eng_make_current(ENG_Renderer*);
void eng_set_visible(ENG_Renderer*,bool visible);

/** イベントを処理し、ウィンドウが開いている間 true を返す */
bool          eng_update(ENG_Renderer* r);

/** ウィンドウとリソースを全て解放する */
void          eng_destroy(ENG_Renderer* r);

/** ウィンドウ幅を返す */
int           eng_width(ENG_Renderer* r);

/** ウィンドウ高さを返す */
int           eng_height(ENG_Renderer* r);

/** 経過時間 (秒) を返す */
double        eng_time(ENG_Renderer* r);

/** 直前フレームの delta time (秒) */
double        eng_delta(ENG_Renderer* r);

/** FPS */
double        eng_fps(ENG_Renderer* r);

/* ── 入力 ───────────────────────────────────────────────*/

/** キーが押されているか */
bool eng_key_down(ENG_Renderer* r, ENG_Key key);

/** キーがこのフレームで押されたか */
bool eng_key_pressed(ENG_Renderer* r, ENG_Key key);

/** キーがこのフレームで離されたか */
bool eng_key_released(ENG_Renderer* r, ENG_Key key);

/** マウスX座標 */
float eng_mouse_x(ENG_Renderer* r);

/** マウスY座標 */
float eng_mouse_y(ENG_Renderer* r);

/** マウスボタンが押されているか */
bool eng_mouse_down(ENG_Renderer* r, int button);

/** マウスボタンがこのフレームで押されたか */
bool eng_mouse_pressed(ENG_Renderer* r, int button);

/** マウスボタンがこのフレームで離されたか */
bool eng_mouse_released(ENG_Renderer* r, int button);

/** このフレームのマウスホイール量 (上=正, 下=負) */
float eng_mouse_wheel(ENG_Renderer* r);

/* ── FPS キャップ ───────────────────────────────────────*/

/** FPS 上限を設定 (0=無制限, デフォルト=0) */
void eng_set_fps_cap(ENG_Renderer* r, int fps);

/* ── クリッピング ───────────────────────────────────────*/

/** この矩形外への描画をカット (UI ウィンドウなどに使用) */
void eng_clip_begin(ENG_Renderer* r, float x, float y, float w, float h);

/** クリッピング解除 */
void eng_clip_end(ENG_Renderer* r);
/* 論理pxの入れ子クリップ。pushは親との交差、popで親へ戻す。最大32階層。 */
bool eng_clip_push(ENG_Renderer*,float x,float y,float w,float h);
bool eng_clip_pop(ENG_Renderer*);

/* ── 描画 (基本) ────────────────────────────────────────*/

/** 画面をクリア (RGBA 各 0.0〜1.0) */
void eng_clear(ENG_Renderer* r, float red, float green, float blue, float alpha);

/** バッチを GPU に送信してフレームを表示する */
void eng_flush(ENG_Renderer* r);

/* ── テクスチャ ─────────────────────────────────────────*/

/** 画像ファイルをロードして ID を返す (0 = エラー) */
/* 上から下、左から右に並べたRGBA8。bytesは必ず w*h*4（パディングなし）。 */
ENG_TexID eng_create_rgba(ENG_Renderer* r, int w, int h, const uint8_t* rgba, size_t bytes);
bool eng_update_rgba(ENG_Renderer* r, ENG_TexID id, int x, int y, int w, int h,
                     const uint8_t* rgba, size_t bytes);
/* 独立の2D描画先。通常のsprite/図形/文字描画を使った後、endで戻る。 */
ENG_TexID eng_target_create(ENG_Renderer*,int width,int height);
/* 実画像を未完成にする。元IDを維持するが次は全体のbegin/endで再描画。 */
bool eng_target_invalidate(ENG_Renderer*,ENG_TexID);
/* 古いIDを失効し、同時予算内で新しい未描画IDを返す。失敗0なら旧IDを維持。 */
ENG_TexID eng_target_rebuild(ENG_Renderer*,ENG_TexID,int width,int height);
bool eng_target_begin(ENG_Renderer*,ENG_TexID,float r,float g,float b,float a);
/* 完成画像を保持し、左上原点の矩形内のみ消去・再描画する。範囲外は既存RGBAを保つ。 */
bool eng_target_begin_region(ENG_Renderer*,ENG_TexID,int x,int y,int w,int h,float r,float g,float b,float a);
typedef struct { float x,y,w,h,r,g,b,a; } ENG_RectDraw;
typedef struct { uint64_t draw_calls,vertex_upload_bytes; } ENG_BatchMetrics;
/* 順序を保持し、全入力検証後にまとめてキューへ渡す。最大16,384矩形。 */
bool eng_fill_rects(ENG_Renderer*,const ENG_RectDraw*,uint32_t count);
bool eng_batch_metrics(ENG_Renderer*,ENG_BatchMetrics* out,bool reset);
bool eng_target_end(ENG_Renderer*);
bool eng_target_read(ENG_Renderer*,ENG_TexID,int x,int y,int w,int h,uint8_t*,size_t bytes);
ENG_TexID eng_load_texture(ENG_Renderer* r, const char* path);

/** ID を指定してテクスチャを解放する */
void      eng_free_texture(ENG_Renderer* r, ENG_TexID id);

/** テクスチャの幅 (px) */
int       eng_tex_width(ENG_Renderer* r, ENG_TexID id);

/** テクスチャの高さ (px) */
int       eng_tex_height(ENG_Renderer* r, ENG_TexID id);

/* ── スプライト描画 ─────────────────────────────────────*/

/** テクスチャ全体を (x,y) に (w,h) のサイズで描画 */
void eng_draw_sprite(ENG_Renderer* r, ENG_TexID id,
                     float x, float y, float w, float h);

/**
 * 拡張スプライト描画
 *   rot  — 回転角度 (度)
 *   ox,oy — 回転原点 (スプライト内 0.0〜1.0)
 *   cr,cg,cb,ca — 乗算カラー (0.0〜1.0)
 */
void eng_draw_sprite_ex(ENG_Renderer* r, ENG_TexID id,
                        float x, float y, float w, float h,
                        float rot, float ox, float oy,
                        float cr, float cg, float cb, float ca);

/**
 * UV 指定スプライト描画 (スプライトシート / アニメーション用)
 *   u0,v0 — UV 左上 (0.0〜1.0)
 *   u1,v1 — UV 右下 (0.0〜1.0)
 */
void eng_draw_sprite_uv(ENG_Renderer* r, ENG_TexID id,
                        float x,  float y,  float w,  float h,
                        float u0, float v0, float u1, float v1);

/** UV + 拡張描画 (スプライトシート + 回転 + 色) */
void eng_draw_sprite_uv_ex(ENG_Renderer* r, ENG_TexID id,
                           float x,  float y,  float w,  float h,
                           float u0, float v0, float u1, float v1,
                           float rot, float ox, float oy,
                           float cr, float cg, float cb, float ca);

/**
 * フリップ描画 (flip_x=true で水平反転, flip_y=true で垂直反転)
 * rot=回転角(度), cr/cg/cb/ca=乗算カラー
 */
void eng_draw_sprite_flip(ENG_Renderer* r, ENG_TexID id,
                          float x, float y, float w, float h,
                          bool flip_x, bool flip_y,
                          float rot,
                          float cr, float cg, float cb, float ca);

/* ── 図形描画 ───────────────────────────────────────────*/

/** 矩形の輪郭を描画 */
void eng_draw_rect(ENG_Renderer* r,
                   float x, float y, float w, float h,
                   float cr, float cg, float cb, float ca);

/** 矩形を塗りつぶして描画 */
void eng_fill_rect(ENG_Renderer* r,
                   float x, float y, float w, float h,
                   float cr, float cg, float cb, float ca);

/** 円の輪郭を描画 */
void eng_draw_circle(ENG_Renderer* r,
                     float cx, float cy, float radius,
                     float cr, float cg, float cb, float ca);

/** 円を塗りつぶして描画 */
void eng_fill_circle(ENG_Renderer* r,
                     float cx, float cy, float radius,
                     float cr, float cg, float cb, float ca);

/** 直線を描画 */
void eng_draw_line(ENG_Renderer* r,
                   float x1, float y1, float x2, float y2,
                   float cr, float cg, float cb, float ca);

/* スケッチパス。有限の単純閉多角形（穴なし）、直線/3次Bezier。 */
bool eng_fill_polygon(ENG_Renderer*,const float* xy,uint32_t n,float red,float green,float blue,float alpha);
bool eng_stroke_path(ENG_Renderer*,const float* xy,uint32_t n,bool closed,float width_px,
                     float red,float green,float blue,float alpha);
bool eng_stroke_bezier(ENG_Renderer*,const float controls[8],float width_px,float error_px,
                       float red,float green,float blue,float alpha);
/* ── フォント / テキスト ────────────────────────────────*/

/** フォントファイル (.ttf/.otf) をロードして ID を返す */
ENG_FontID eng_load_font(ENG_Renderer* r, const char* path, float size);

/** システムデフォルトフォントをロード */
ENG_FontID eng_load_font_default(ENG_Renderer* r, float size);

/** フォントを解放する */
void       eng_free_font(ENG_Renderer* r, ENG_FontID id);
/* 同サイズの読み込み済みfontを最大4件、優先順位付きで参照。所有権移動なし。 */
bool eng_font_fallback(ENG_Renderer*,ENG_FontID primary,const ENG_FontID*,uint32_t count);
/* codepointの実際の字形提供元。見つからない場合0（代替「?」とは別）。 */
ENG_FontID eng_font_glyph_source(ENG_Renderer*,ENG_FontID primary,uint32_t codepoint);
typedef struct {
    float width,line_height,height;
    uint32_t lines,missing;
} ENG_TextMetrics;
bool eng_text_measure(ENG_Renderer*,ENG_FontID,const char*,ENG_TextMetrics*);
bool eng_font_density(ENG_Renderer*,ENG_FontID,float ratio);
bool eng_font_density_auto(ENG_Renderer*,ENG_FontID);
bool eng_font_invalidate_atlas(ENG_Renderer*,ENG_FontID);

/** テキストを描画 */
void eng_draw_text(ENG_Renderer* r, ENG_FontID fid,
                   const char* text,
                   float x, float y,
                   float cr, float cg, float cb, float ca);

/** テキストの描画幅 (px) を計算 */
float eng_text_width(ENG_Renderer* r, ENG_FontID fid, const char* text);

/** フォントの行高さ (px) を返す (ascent+descent+linegap 相当) */
float eng_text_height(ENG_Renderer* r, ENG_FontID fid);

/** テキストを最大幅 max_w に収まるよう自動折り返して描画する */
void eng_draw_text_wrap(ENG_Renderer* r, ENG_FontID fid, const char* text,
                        float x, float y, float max_w,
                        float cr, float cg, float cb, float ca);

/* ── カメラ ─────────────────────────────────────────────*/

/** カメラ位置を設定 */
void  eng_cam_pos(ENG_Renderer* r, float x, float y);

/** カメラのズーム倍率を設定 (1.0 = 等倍) */
void  eng_cam_zoom(ENG_Renderer* r, float zoom);

/** カメラの回転角を設定 (度) */
void  eng_cam_rot(ENG_Renderer* r, float degrees);

/** カメラをデフォルト (0,0 / zoom=1 / rot=0) にリセット */
/* 空間の点をマウスの真下に保ったまま絶対倍率を変更。座標は左上基準の論理px。 */
bool eng_cam_zoom_at(ENG_Renderer*, float sx, float sy, float zoom);
/* ワールド原点を基準とする格子点へ、指定の論理px半径以内だけ吸着。 */
bool eng_cam_snap_grid(ENG_Renderer*, float sx, float sy, float step, float tolerance,
                       float* world_x, float* world_y);
void  eng_cam_reset(ENG_Renderer* r);

/** カメラのX座標を取得 */
float eng_cam_get_x(ENG_Renderer* r);

/** カメラのY座標を取得 */
float eng_cam_get_y(ENG_Renderer* r);

/** カメラのズームを取得 */
float eng_cam_get_zoom(ENG_Renderer* r);

/** スクリーン座標 → ワールド座標に変換 (カメラ変換の逆) */
void eng_cam_screen_to_world(ENG_Renderer* r, float sx, float sy, float* wx, float* wy);

/** ワールド座標 → スクリーン座標に変換 */
void eng_cam_world_to_screen(ENG_Renderer* r, float wx, float wy, float* sx, float* sy);

/* ── ユーティリティ ─────────────────────────────────────*/

/** フルスクリーン切替。fullscreen=true でボーダレスフルスクリーン。 */
void eng_set_fullscreen(ENG_Renderer* r, bool fullscreen);

/** マウスカーソルの表示/非表示。 */
void eng_set_cursor_visible(ENG_Renderer* r, bool visible);

/** ウィンドウタイトルを設定する */
void eng_set_window_title(ENG_Renderer* r, const char* title);

/** 前フレームからのマウスの水平移動量 (px) */
float eng_mouse_dx(ENG_Renderer* r);

/** 前フレームからのマウスの垂直移動量 (px) */
float eng_mouse_dy(ENG_Renderer* r);

/* ── 図形 (追加) ────────────────────────────────────────*/

/** 塗りつぶし三角形 */
void eng_fill_tri(ENG_Renderer* r,
                  float x0, float y0, float x1, float y1, float x2, float y2,
                  float cr, float cg, float cb, float ca);

/** 三角形の輪郭 */
void eng_draw_tri(ENG_Renderer* r,
                  float x0, float y0, float x1, float y1, float x2, float y2,
                  float cr, float cg, float cb, float ca);

/* ── ユーティリティ ─────────────────────────────────────*/

/** 乱数 (0.0〜1.0) */
float eng_randf(void);

/** 乱数整数 (min〜max) */
int   eng_randi(int min_val, int max_val);

#ifdef __cplusplus
} /* extern "C" */
#endif

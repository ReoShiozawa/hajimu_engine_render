/**
 * src/eng_font.c — UTF-8 フォント描画 (stb_truetype)
 *
 * UTF-8をコードポイント単位で処理し、実際に使われた字形だけを
 * 動的アトラスへ追加する。日本語フォント全体を一括ベイクしないため、
 * 起動時間とメモリ使用量を一定に保てる。
 */
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "eng_internal.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdatomic.h>
#include <limits.h>

static uint32_t eng_utf8_next(const char** cursor) {
    const unsigned char* p = (const unsigned char*)*cursor;
    uint32_t cp;
    int continuation;

    if (p[0] < 0x80) {
        *cursor += 1;
        return p[0];
    }
    if ((p[0] & 0xe0) == 0xc0) {
        cp = p[0] & 0x1f;
        continuation = 1;
        if (cp < 2) goto invalid;
    } else if ((p[0] & 0xf0) == 0xe0) {
        cp = p[0] & 0x0f;
        continuation = 2;
    } else if ((p[0] & 0xf8) == 0xf0) {
        cp = p[0] & 0x07;
        continuation = 3;
    } else {
        goto invalid;
    }

    for (int i = 1; i <= continuation; ++i) {
        if (p[i] == '\0' || (p[i] & 0xc0) != 0x80) goto invalid;
        cp = (cp << 6) | (p[i] & 0x3f);
    }
    if ((continuation == 2 && cp < 0x800) ||
        (continuation == 3 && cp < 0x10000) ||
        (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) {
        goto invalid;
    }

    *cursor += continuation + 1;
    return cp;

invalid:
    *cursor += 1;
    return 0xfffd;
}

/* 各slotの世代をcontextの寿命に閉じ込めない。他のrendererの古いIDも拒否。 */
static _Atomic unsigned font_next[ENG_MAX_FONTS];
static ENG_FontEntry* font_get(ENG_Renderer* r,ENG_FontID id) {
    if(!r||!id||id>(unsigned)INT_MAX)return NULL;
    ENG_FontEntry* f=&r->fonts[(id-1)%ENG_MAX_FONTS];
    return f->used&&f->id==id?f:NULL;
}
static ENG_FontID font_id(int slot) {
    unsigned n=atomic_load_explicit(&font_next[slot],memory_order_relaxed);
    unsigned limit=(INT_MAX-1-slot)/ENG_MAX_FONTS;
    while(n<=limit) {
        if(atomic_compare_exchange_weak_explicit(&font_next[slot],&n,n+1,memory_order_relaxed,memory_order_relaxed))
            return n*ENG_MAX_FONTS+(unsigned)slot+1;
    }
    return 0;
}
typedef struct { GLint active,texture,pbo,alignment,row,x,y; } FontUnpack;
static void font_unpack_begin(FontUnpack* u) {
    glGetIntegerv(GL_ACTIVE_TEXTURE,&u->active);glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&u->texture);glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&u->pbo);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&u->alignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&u->row);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&u->x);glGetIntegerv(GL_UNPACK_SKIP_ROWS,&u->y);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
}
static void font_unpack_end(const FontUnpack* u) {
    glBindTexture(GL_TEXTURE_2D,(GLuint)u->texture);glActiveTexture((GLenum)u->active);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,(GLuint)u->pbo);glPixelStorei(GL_UNPACK_ALIGNMENT,u->alignment);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,u->row);glPixelStorei(GL_UNPACK_SKIP_PIXELS,u->x);glPixelStorei(GL_UNPACK_SKIP_ROWS,u->y);
}
static GLuint new_atlas(void) {
    if(glGetError()!=GL_NO_ERROR)return 0;
    // Paddingもゼロから初期化し、字形の境界で未初期化画素を混ぜない。
    unsigned char* zero=calloc((size_t)ENG_FONT_ATLAS_W*ENG_FONT_ATLAS_H,1);
    if(!zero)return 0;
    FontUnpack s;font_unpack_begin(&s);
    GLuint tex=0;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_R8,ENG_FONT_ATLAS_W,ENG_FONT_ATLAS_H,0,GL_RED,GL_UNSIGNED_BYTE,zero);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    // 被覆率はαだけに適用する。RGBとα両方に掛けて二度暗くしない。
    const GLint swz[]={GL_ONE,GL_ONE,GL_ONE,GL_RED};
    glTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_RGBA,swz);
    bool ok=tex&&glGetError()==GL_NO_ERROR;font_unpack_end(&s);free(zero);
    if(!ok){glDeleteTextures(1,&tex);return 0;}return tex;
}
static float density_ratio(const ENG_Renderer* r) {
    float ratio=r->win_w>0?(float)r->drawable_w/r->win_w:1;
    return fminf(3,fmaxf(1,ratio));
}
static bool replace_atlas(ENG_Renderer* r,ENG_FontEntry* f,float ratio) {
    if(!eng_context_active(r)||!f||!(ratio>=1&&ratio<=3))return false;
    GLuint texture=new_atlas();if(!texture)return false;
    // 古いatlasを参照した待機中の描画を先に実行する。
    if(r->batch.quad_count&&r->batch.use_tex&&r->batch.current_tex==f->atlas_tex)eng_batch_flush(r);
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return false;}
    glDeleteTextures(1,&f->atlas_tex);f->atlas_tex=texture;f->raster_ratio=ratio;
    f->scale=stbtt_ScaleForPixelHeight(f->font_info,f->size*ratio);
    f->glyph_count=0;f->atlas_x=f->atlas_y=1;f->atlas_row_h=0;
    return true;
}
bool eng_font_density(ENG_Renderer* r,ENG_FontID id,float ratio) {
    ENG_FontEntry* f=font_get(r,id);
    if(!eng_context_active(r)||!f||!(ratio>=1&&ratio<=3))return false;
    if(f->raster_ratio!=ratio&&!replace_atlas(r,f,ratio))return false;
    f->auto_density=false;return true;
}
bool eng_font_density_auto(ENG_Renderer* r,ENG_FontID id) {
    ENG_FontEntry* f=font_get(r,id);
    if(!eng_context_active(r)||!f)return false;
    float ratio=density_ratio(r);if(f->raster_ratio!=ratio&&!replace_atlas(r,f,ratio))return false;
    f->auto_density=true;return true;
}
bool eng_font_invalidate_atlas(ENG_Renderer* r,ENG_FontID id) {
    ENG_FontEntry* f=font_get(r,id);
    return f&&replace_atlas(r,f,f->raster_ratio);
}
bool eng_font_fallback(ENG_Renderer* r,ENG_FontID id,const ENG_FontID* choices,uint32_t n) {
    ENG_FontEntry* f=font_get(r,id);
    if(!f||n>4||(n&&!choices))return false;
    for(uint32_t i=0;i<n;++i) {
        ENG_FontEntry* item=font_get(r,choices[i]);
        if(!item||item==f||item->size!=f->size)return false;
        for(uint32_t j=0;j<i;++j)if(choices[j]==choices[i])return false;
    }
    f->fallback_count=n;if(n)memcpy(f->fallback,choices,n*sizeof(*choices));
    return true;
}
static ENG_FontEntry* provider(ENG_Renderer* r,ENG_FontEntry* primary,uint32_t cp) {
    if(stbtt_FindGlyphIndex(primary->font_info,(int)cp)!=0)return primary;
    for(uint32_t i=0;i<primary->fallback_count;++i) {
        ENG_FontEntry* f=font_get(r,primary->fallback[i]);
        if(f&&stbtt_FindGlyphIndex(f->font_info,(int)cp)!=0)return f;
    }
    return NULL;
}
ENG_FontID eng_font_glyph_source(ENG_Renderer* r,ENG_FontID id,uint32_t cp) {
    ENG_FontEntry* primary=font_get(r,id);
    if(!primary||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return 0;
    ENG_FontEntry* f=provider(r,primary,cp);return f?f->id:0;
}
static ENG_FontEntry* choose_glyph(ENG_Renderer* r,ENG_FontEntry* primary,uint32_t* cp) {
    ENG_FontEntry* f=provider(r,primary,*cp);if(f)return f;
    *cp='?';f=provider(r,primary,*cp);return f?f:primary;
}
static float glyph_advance(ENG_FontEntry* f,uint32_t cp) {
    int advance=0,left=0;stbtt_GetCodepointHMetrics(f->font_info,(int)cp,&advance,&left);
    return advance*stbtt_ScaleForPixelHeight(f->font_info,f->size);
}
static ENG_FontGlyph* eng_find_glyph(ENG_FontEntry* fe, uint32_t codepoint) {
    for (int i = 0; i < fe->glyph_count; ++i) {
        if (fe->glyphs[i].codepoint == codepoint) return &fe->glyphs[i];
    }
    return NULL;
}

static ENG_FontGlyph* eng_cache_glyph(ENG_Renderer* r,ENG_FontEntry* fe,uint32_t cp) {
    if(fe->auto_density && density_ratio(r)!=fe->raster_ratio)
        if(!replace_atlas(r,fe,density_ratio(r)))return NULL;
    ENG_FontGlyph* cached=eng_find_glyph(fe,cp);if(cached)return cached;
    stbtt_fontinfo* info=fe->font_info;
    int x0=0,y0=0,x1=0,y1=0;stbtt_GetCodepointBitmapBox(info,(int)cp,fe->scale,fe->scale,&x0,&y0,&x1,&y1);
    int w=x1-x0,h=y1-y0;
    const int padding=1;
    if(w>ENG_FONT_ATLAS_W-2||h>ENG_FONT_ATLAS_H-2)return NULL;
    if(fe->glyph_count==ENG_MAX_FONT_GLYPHS&&!replace_atlas(r,fe,fe->raster_ratio))return NULL;
    int x=fe->atlas_x,y=fe->atlas_y,row=fe->atlas_row_h;
    if(w>0&&h>0) {
        if(x+w+padding>ENG_FONT_ATLAS_W){x=padding;y+=row+padding;row=0;}
        if(y+h+padding>ENG_FONT_ATLAS_H) {
            // 現行の描画を保持して固定サイズatlasを再利用。
            if(!replace_atlas(r,fe,fe->raster_ratio))return NULL;
            x=y=padding;row=0;
        }
        unsigned char* bitmap=stbtt_GetCodepointBitmap(info,fe->scale,fe->scale,(int)cp,&w,&h,NULL,NULL);
        if(!bitmap)return NULL;
        FontUnpack saved;font_unpack_begin(&saved);glBindTexture(GL_TEXTURE_2D,fe->atlas_tex);
        glTexSubImage2D(GL_TEXTURE_2D,0,x,y,w,h,GL_RED,GL_UNSIGNED_BYTE,bitmap);
        bool ok=glGetError()==GL_NO_ERROR;font_unpack_end(&saved);stbtt_FreeBitmap(bitmap,NULL);
        if(!ok)return NULL;
        fe->atlas_x=x+w+padding;fe->atlas_y=y;fe->atlas_row_h=h>row?h:row;
    }
    ENG_FontGlyph* g=&fe->glyphs[fe->glyph_count++];
    *g=(ENG_FontGlyph){.codepoint=cp,.x=x,.y=y,.w=w,.h=h,.xoff=(float)x0/fe->raster_ratio,
                       .yoff=(float)y0/fe->raster_ratio,.advance=glyph_advance(fe,cp)};
    return g;
}
/* ── フォントロード ─────────────────────────────────────*/
ENG_FontID eng_load_font(ENG_Renderer* r, const char* path, float size) {
    if (!eng_context_active(r)||!path||!(size>=1&&size<=256)) return 0;

    int slot = -1;
    for (int i = 0; i < ENG_MAX_FONTS; ++i) {
        if (!r->fonts[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        fprintf(stderr, "[eng_render] フォントスロット不足\n");
        return 0;
    }

    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "[eng_render] フォント読み込み失敗: %s\n", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz < 12 || (unsigned long)fsz>32u*1024u*1024u || (size_t)fsz>256u*1024u*1024u-r->font_bytes) {
        fclose(f);
        return 0;
    }
    unsigned char* ttf_buf = (unsigned char*)malloc((size_t)fsz);
    if (!ttf_buf) { fclose(f); return 0; }
    if (fread(ttf_buf, 1, (size_t)fsz, f) < (size_t)fsz) {
        free(ttf_buf);
        fclose(f);
        return 0;
    }
    fclose(f);

    stbtt_fontinfo* info = (stbtt_fontinfo*)malloc(sizeof(stbtt_fontinfo));
    ENG_FontGlyph* glyphs = (ENG_FontGlyph*)calloc(
        ENG_MAX_FONT_GLYPHS, sizeof(ENG_FontGlyph));
    bool collection=memcmp(ttf_buf,"ttcf",4)==0;
    int font_offset=(collection&&fsz<16)?-1:stbtt_GetFontOffsetForIndex(ttf_buf,0);
    if (!info || !glyphs || font_offset < 0 || font_offset>fsz-12 ||
        !stbtt_InitFont(info, ttf_buf, font_offset)) {
        fprintf(stderr, "[eng_render] フォント解析失敗: %s\n", path);
        free(ttf_buf);
        free(info);
        free(glyphs);
        return 0;
    }

    GLuint tex=new_atlas();ENG_FontID ticket=tex?font_id(slot):0;
    if(!ticket){glDeleteTextures(1,&tex);free(ttf_buf);free(info);free(glyphs);return 0;}
    ENG_FontEntry* fe=&r->fonts[slot];
    fe->id=ticket;fe->atlas_tex=tex;fe->size=size;fe->auto_density=true;
    fe->raster_ratio=density_ratio(r);
    fe->scale=stbtt_ScaleForPixelHeight(info,size*fe->raster_ratio);
    fe->ttf_bytes=(size_t)fsz;r->font_bytes+=(size_t)fsz;
    fe->ttf_data = ttf_buf;
    fe->font_info = info;
    fe->glyphs = glyphs;
    fe->glyph_count = 0;
    fe->atlas_x = 1;
    fe->atlas_y = 1;
    fe->atlas_row_h = 0;
    fe->used = true;
    r->font_count++;

    return ticket;
}

/* ── システムフォント ───────────────────────────────────*/
ENG_FontID eng_load_font_default(ENG_Renderer* r, float size) {
    const char* candidates[] = {
        "/System/Library/Fonts/Supplemental/AppleGothic.ttf",
        "/System/Library/Fonts/AppleSDGothicNeo.ttc",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/opentype/noto/NotoSansCJKjp-Regular.otf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "C:\\Windows\\Fonts\\YuGothM.ttc",
        "C:\\Windows\\Fonts\\meiryo.ttc",
        "C:\\Windows\\Fonts\\arial.ttf",
        NULL
    };
    for (int i = 0; candidates[i]; ++i) {
        FILE* f = fopen(candidates[i], "rb");
        if (f) {
            fclose(f);
            ENG_FontID id = eng_load_font(r, candidates[i], size);
            if (id != 0) return id;
        }
    }
    fprintf(stderr, "[eng_render] デフォルトフォントが見つかりません\n");
    return 0;
}

/* ── フォント解放 ───────────────────────────────────────*/
void eng_free_font(ENG_Renderer* r, ENG_FontID id) {
    ENG_FontEntry* fe=font_get(r,id);
    if(!eng_context_active(r)||!fe)return;
    if (r->batch.quad_count && r->batch.use_tex && r->batch.current_tex == fe->atlas_tex)
        eng_batch_flush(r);
    glDeleteTextures(1, &fe->atlas_tex);
    free(fe->glyphs);
    free(fe->font_info);
    free(fe->ttf_data);
    r->font_bytes-=fe->ttf_bytes;memset(fe,0,sizeof(*fe));
    r->font_count--;
}

/* ── 字形描画 ───────────────────────────────────────────*/
static void eng_draw_glyph(ENG_Renderer* r, ENG_FontEntry* fe,
                           ENG_FontGlyph* glyph, float x, float y,
                           float cr, float cg, float cb, float ca) {
    if (!glyph || glyph->w <= 0 || glyph->h <= 0) return;
    float aw = (float)ENG_FONT_ATLAS_W;
    float ah = (float)ENG_FONT_ATLAS_H;
    eng_batch_push_quad(r,
        x + glyph->xoff, y + glyph->yoff,
        (float)glyph->w / fe->raster_ratio, (float)glyph->h / fe->raster_ratio,
        glyph->x / aw, glyph->y / ah,
        (glyph->x + glyph->w) / aw,
        (glyph->y + glyph->h) / ah,
        0.0f, 0.0f, 0.0f,
        cr, cg, cb, ca,
        fe->atlas_tex, true
    );
}

/* レイアウトは共通で、計測からGLやatlasへの書込みは行わない。 */
static bool layout_text(ENG_Renderer* r,ENG_FontID fid,const char* text,float x,float y,float wrap,
                        bool draw,float cr,float cg,float cb,float ca,ENG_TextMetrics* out) {
    ENG_FontEntry* primary=font_get(r,fid);
    if(!primary||!text||!out||strlen(text)>1048576||
       (draw&&(!eng_context_active(r)||!isfinite(x)||!isfinite(y))))return false;
    ENG_TextMetrics metrics={.line_height=primary->size*1.2f,.lines=1};
    float advance=0;const char* p=text;
    while(*p) {
        uint32_t cp=eng_utf8_next(&p);
        if(cp=='\n') {
            metrics.width=fmaxf(metrics.width,advance);advance=0;++metrics.lines;continue;
        }
        if(!provider(r,primary,cp))++metrics.missing;
        ENG_FontEntry* f=choose_glyph(r,primary,&cp);
        float width=glyph_advance(f,cp);
        if(wrap>0&&advance>0&&advance+width>wrap) {
            metrics.width=fmaxf(metrics.width,advance);advance=0;++metrics.lines;
        }
        if(draw)eng_draw_glyph(r,f,eng_cache_glyph(r,f,cp),x+advance,y+(metrics.lines-1)*metrics.line_height,cr,cg,cb,ca);
        advance+=width;
    }
    metrics.width=fmaxf(metrics.width,advance);metrics.height=primary->size+(metrics.lines-1)*metrics.line_height;
    *out=metrics;return true;
}
bool eng_text_measure(ENG_Renderer* r,ENG_FontID id,const char* text,ENG_TextMetrics* m) {
    return layout_text(r,id,text,0,0,0,false,0,0,0,0,m);
}
void eng_draw_text(ENG_Renderer* r,ENG_FontID id,const char* text,float x,float y,float cr,float cg,float cb,float ca) {
    ENG_TextMetrics result;layout_text(r,id,text,x,y,0,true,cr,cg,cb,ca,&result);
}
float eng_text_width(ENG_Renderer* r,ENG_FontID id,const char* text) {
    ENG_TextMetrics m;return eng_text_measure(r,id,text,&m)?m.width:0;
}
float eng_text_height(ENG_Renderer* r,ENG_FontID id) {
    ENG_FontEntry* f=font_get(r,id);return f?f->size:0;
}
void eng_draw_text_wrap(ENG_Renderer* r,ENG_FontID id,const char* text,float x,float y,float max_w,float cr,float cg,float cb,float ca) {
    ENG_TextMetrics m;if(max_w>0)layout_text(r,id,text,x,y,max_w,true,cr,cg,cb,ca,&m);
}

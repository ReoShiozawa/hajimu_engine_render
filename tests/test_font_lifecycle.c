/* 実GPU hidden context + 利用者が指定するローカルfont。フォント自体は配布しない。 */
#include "eng_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MUST(c) do{if(!(c)){fprintf(stderr,"line %d: %s\n",__LINE__,#c);return 1;}}while(0)
static ENG_FontEntry* fe(ENG_Renderer* r,ENG_FontID id){return &r->fonts[(id-1)%ENG_MAX_FONTS];}
static unsigned char image1[128*64*4],image2[sizeof(image1)],image3[sizeof(image1)];
static int render_mixed(ENG_Renderer* r,ENG_TexID t,ENG_FontID p) {
    if(!eng_target_begin(r,t,0,0,0,0))return 0;
    eng_draw_text(r,p,"A日",8,32,1,1,1,1);
    return eng_target_end(r);
}
int main(int argc,char** argv) {
    /* CMakeの普通のテスト環境ではローカルfontの明示パスが任意。存在しない場合失敗として明示。 */
    const char* latin=argc>2?argv[1]:
#ifdef __APPLE__
       "/System/Library/Fonts/Supplemental/Arial.ttf";
#else
       "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
#endif
    const char* jp=argc>2?argv[2]:
#ifdef __APPLE__
       "/System/Library/Fonts/ヒラギノ角ゴシック W3.ttc";
#else
       "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
#endif
    ENG_Renderer* r=eng_create_hidden(128,64);if(!r)return 2;
    ENG_FontID a=eng_load_font(r,latin,28),b=eng_load_font(r,jp,28);
    if(!a||!b){fprintf(stderr,"Font fixtures required: Latin and Japanese local font\n");eng_destroy(r);return 2;}
    printf("Renderer=%s, drawable=%dx%d\n",glGetString(GL_RENDERER),r->drawable_w,r->drawable_h);
    MUST(eng_font_glyph_source(r,a,'A')==a&&eng_font_glyph_source(r,a,0x65e5)==0&&eng_font_glyph_source(r,b,0x65e5)==b);
    MUST(!eng_font_fallback(r,a,(ENG_FontID[]){b,b},2));
    MUST(eng_font_fallback(r,a,&b,1)&&eng_font_glyph_source(r,a,0x65e5)==b);
    ENG_TextMetrics m1,m2;
    MUST(eng_text_measure(r,a,"A日\nB",&m1)&&m1.lines==2&&m1.missing==0);
    MUST(fe(r,a)->glyph_count==0&&fe(r,b)->glyph_count==0);
    MUST(eng_text_measure(r,a,"\xF4\x8F\xBF\xBF",&m2)&&m2.missing==1);
    float width=eng_text_width(r,a,"A日");
    MUST(eng_font_density(r,a,1)&&eng_font_density(r,b,1)&&fabsf(eng_text_width(r,a,"A日")-width)<1e-5);
    ENG_TexID t=eng_target_create(r,128,64),u=eng_target_create(r,128,64);MUST(t&&u);
    MUST(render_mixed(r,t,a)&&eng_target_read(r,t,0,0,128,64,image1,sizeof(image1)));
    MUST(eng_target_begin(r,u,0,0,0,0));
    eng_draw_text(r,a,"A",8,32,1,1,1,1);eng_draw_text(r,b,"日",8+eng_text_width(r,a,"A"),32,1,1,1,1);
    MUST(eng_target_end(r)&&eng_target_read(r,u,0,0,128,64,image2,sizeof(image2)));
    MUST(memcmp(image1,image2,sizeof(image1))==0);
    unsigned filled=0,partial=0;
    for(unsigned k=0;k<sizeof(image1);k+=4) {
        if(image1[k+3]) {++filled;MUST(image1[k]>=252&&image1[k+1]>=252&&image1[k+2]>=252);}
        if(image1[k+3]>1&&image1[k+3]<254)++partial;
    }
    MUST(filled>100&&partial>20);
    MUST(eng_font_invalidate_atlas(r,a)&&eng_font_invalidate_atlas(r,b));
    MUST(render_mixed(r,t,a)&&eng_target_read(r,t,0,0,128,64,image2,sizeof(image2))&&memcmp(image1,image2,sizeof(image1))==0);
    // DPI変更で論理幅を維持し、実glyphのラスター密度のみ変更。
    int glyph_px=fe(r,b)->glyphs[0].h;
    MUST(eng_font_density(r,a,2)&&eng_font_density(r,b,2)&&fabsf(eng_text_width(r,a,"A日")-width)<1e-5);
    MUST(render_mixed(r,t,a)&&fe(r,b)->glyphs[0].h>=glyph_px*2-2);
    MUST(eng_target_read(r,t,0,0,128,64,image3,sizeof(image3)));
    // 新規字形のGPU更新前後に呼出側PBO/row/skip/active textureを維持。
    MUST(eng_target_begin(r,u,0,0,0,0));
    GLuint pbo=0,tex=0;glGenBuffers(1,&pbo);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);
    glBufferData(GL_PIXEL_UNPACK_BUFFER,16,NULL,GL_STREAM_DRAW);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,11);glPixelStorei(GL_UNPACK_SKIP_PIXELS,2);glPixelStorei(GL_UNPACK_ALIGNMENT,8);
    glGenTextures(1,&tex);glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,tex);
    eng_text_width(r,a,"Z");eng_draw_text(r,a,"Z",16,32,1,1,1,1);
    GLint bound,active,row,skip,align;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&bound);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&row);glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skip);glGetIntegerv(GL_UNPACK_ALIGNMENT,&align);
    MUST((GLuint)bound==pbo&&active==GL_TEXTURE2&&row==11&&skip==2&&align==8&&glGetError()==GL_NO_ERROR);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glDeleteBuffers(1,&pbo);glDeleteTextures(1,&tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    MUST(eng_target_end(r));
    // 破棄・同じslotで再ロードしても、古いfallbackは再利用されない。
    eng_free_font(r,b);ENG_FontID later=eng_load_font(r,jp,28);
    MUST(later&&later!=b&&eng_font_glyph_source(r,a,0x65e5)==0&&!eng_font_density(r,b,2));
    MUST(!eng_font_fallback(r,a,&b,1)&&eng_font_fallback(r,a,&later,1));
    MUST(eng_font_glyph_source(r,a,0x65e5)==later);
    // 実際に多数の高密度字形を送り、固定アトラスが満杯になった場合の再利用を確認。
    ENG_FontID big=eng_load_font(r,jp,160);
    MUST(big&&eng_font_density(r,big,3));
    GLuint old_atlas=fe(r,big)->atlas_tex;unsigned replacements=0,drawn=0;
    MUST(eng_target_begin(r,u,0,0,0,0));
    for(uint32_t cp=0x3041;cp<=0x3096;++cp) {
        if(!eng_font_glyph_source(r,big,cp))continue;
        char text[]={(char)(0xe0|(cp>>12)),(char)(0x80|((cp>>6)&63)),(char)(0x80|(cp&63)),0};
        eng_draw_text(r,big,text,0,50,1,1,1,1);++drawn;
        GLuint now=fe(r,big)->atlas_tex;
        if(now!=old_atlas){old_atlas=now;++replacements;}
    }
    MUST(eng_target_end(r)&&drawn>=60&&replacements>=1&&fe(r,big)->glyph_count<ENG_MAX_FONT_GLYPHS);
    printf("PASS fixed atlas rollover: %u real Hiragana glyphs, %u replacements\n",drawn,replacements);
    eng_free_font(r,big);
    // FBO再構築は旧完成画像を失効し、新規IDを発行する。
    MUST(!eng_target_rebuild(r,t,4097,64)&&eng_target_read(r,t,0,0,128,64,image2,sizeof(image2)));
    ENG_TexID fresh=eng_target_rebuild(r,t,96,48);MUST(fresh&&fresh!=t);
    MUST(!eng_target_read(r,t,0,0,1,1,image2,4)&&!eng_target_read(r,fresh,0,0,1,1,image2,4));
    MUST(eng_target_begin(r,fresh,1,0,0,1)&&eng_target_end(r));
    MUST(eng_target_invalidate(r,fresh)&&!eng_target_read(r,fresh,0,0,1,1,image2,4)&&
         !eng_target_begin_region(r,fresh,0,0,2,2,0,0,0,0));
    MUST(eng_target_begin(r,fresh,0,1,0,1)&&eng_target_end(r)&&eng_target_read(r,fresh,0,0,1,1,image2,4)&&image2[1]==255);
    // 意図的な別hidden context。実際のOS context喪失を装わない。
    ENG_Renderer* r2=eng_create_hidden(64,64);MUST(r2);
    ENG_TexID t2=eng_target_create(r2,96,48);ENG_FontID a2=eng_load_font(r2,latin,28);
    MUST(t2&&a2&&a2!=a&&t2!=fresh&&eng_font_glyph_source(r2,a,'A')==0&&eng_tex_width(r2,fresh)==0);
    MUST(!eng_font_density(r,a,1)&&!eng_target_invalidate(r,fresh));
    MUST(eng_target_begin(r2,t2,0,0,1,1)&&eng_target_end(r2));
    eng_destroy(r);MUST(eng_target_read(r2,t2,0,0,1,1,image2,4)&&image2[2]==255);
    MUST(eng_font_glyph_source(r2,a2,'A')==a2&&glGetError()==GL_NO_ERROR);
    eng_destroy(r2);
    printf("PASS fallback exact %zu RGBA bytes; %u alpha-covered/%u partially covered pixels, 1x/2x logical width %.6f, glyph height %d->%d or greater; context/resource fences\n",
           sizeof(image1),filled,partial,width,glyph_px,glyph_px*2-2);
    return 0;
}

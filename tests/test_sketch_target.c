#include "eng_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);++failures;}}while(0)
static void expect(ENG_Renderer* r,ENG_TexID id,int x,int y,int red,int green,int blue,int alpha,int* failures) {
    uint8_t px[4];
    if(!eng_target_read(r,id,x,y,1,1,px,4)||abs((int)px[0]-red)>3||abs((int)px[1]-green)>3||
        abs((int)px[2]-blue)>3||abs((int)px[3]-alpha)>3) {
        fprintf(stderr,"pixel(%d,%d): %u,%u,%u,%u\n",x,y,px[0],px[1],px[2],px[3]);++*failures;
    }
}
int main(void) {
    int failures=0;
    ENG_Renderer* r=eng_create("Sketch target",128,96);if(!r)return 2;
    printf("Renderer: %s\n",glGetString(GL_RENDERER));
    ENG_TexID target=eng_target_create(r,64,64),second=eng_target_create(r,64,64);
    CHECK(target && second && target!=second);
    uint8_t pixel[4];
    CHECK(!eng_target_read(r,target,0,0,1,1,pixel,4));
    CHECK(!eng_target_create(r,4096,4096)); /* combined budget */
    eng_cam_pos(r,3,4);eng_cam_zoom(r,2);eng_cam_rot(r,15);
    CHECK(eng_clip_push(r,2,4,24,28));
    GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
    glActiveTexture(GL_TEXTURE2);glEnable(GL_STENCIL_TEST);
    CHECK(eng_target_begin(r,target,0,0,0,0));
    CHECK(!eng_target_begin(r,second,0,0,0,1));
    CHECK(!eng_target_read(r,target,0,0,1,1,pixel,4));
    CHECK(eng_cam_get_x(r)==0 && eng_cam_get_zoom(r)==1);
    eng_fill_rect(r,0,0,64,32,1,0,0,.5f);
    eng_fill_rect(r,0,32,64,32,0,0,1,1);
    CHECK(eng_clip_push(r,4,4,20,20));
    CHECK(eng_clip_push(r,8,8,12,12));
    eng_fill_rect(r,0,0,64,64,0,1,0,1);
    CHECK(eng_clip_pop(r));CHECK(eng_clip_pop(r));CHECK(!eng_clip_pop(r));
    eng_draw_sprite(r,target,0,0,64,64); /* feedback is ignored */
    eng_free_texture(r,target); /* active target ownership is retained */
    CHECK(eng_tex_width(r,target)==64 && eng_target_end(r));
    CHECK(eng_cam_get_x(r)==3 && eng_cam_get_y(r)==4 && eng_cam_get_zoom(r)==2);
    GLint restored[4],active;glGetIntegerv(GL_VIEWPORT,restored);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    CHECK(memcmp(viewport,restored,sizeof(viewport))==0&&active==GL_TEXTURE2&&glIsEnabled(GL_STENCIL_TEST));
    CHECK(eng_clip_pop(r));CHECK(!eng_clip_pop(r));
    expect(r,target,3,3,255,0,0,128,&failures);
    expect(r,target,10,10,0,255,0,255,&failures);
    expect(r,target,5,10,255,0,0,128,&failures);
    expect(r,target,3,50,0,0,255,255,&failures);
    CHECK(eng_target_begin(r,second,1,1,1,1));
    eng_draw_sprite(r,target,0,0,64,64);CHECK(eng_target_end(r));
    /* 上下逆転やalpha二重適用を検出する。 */
    expect(r,second,3,3,255,127,127,255,&failures);
    expect(r,second,3,50,0,0,255,255,&failures);
    CHECK(eng_target_begin(r,second,0,0,0,0));
    float poly[]={4,4,40,4,40,16,16,16,16,40,4,40}; /* concave L */
    CHECK(eng_fill_polygon(r,poly,6,1,1,0,1));
    CHECK(!eng_fill_polygon(r,(float[]){20,20,60,60,20,60,60,20},4,1,0,0,1)); /* self crossing */
    CHECK(eng_stroke_path(r,(float[]){20,48.25,60,48.25},2,false,2,1,1,1,1));
    CHECK(eng_stroke_bezier(r,(float[]){24,24,34,24,34,42,53,42},3,.2,1,0,1,1));
    CHECK(!eng_stroke_bezier(r,(float[]){0,0,NAN,2,3,4,5,6},3,.2,1,1,1,1));
    CHECK(eng_target_end(r));
    expect(r,second,10,30,255,255,0,255,&failures);
    expect(r,second,30,30,0,0,0,0,&failures);
    expect(r,second,42,48,255,255,255,255,&failures);
    CHECK(eng_target_read(r,second,42,49,1,1,pixel,4)&&pixel[3]>40&&pixel[3]<90);
    expect(r,second,42,53,0,0,0,0,&failures);
    expect(r,second,52,41,255,0,255,255,&failures);
    eng_free_texture(r,target);eng_free_texture(r,second);
    ENG_TexID third=eng_target_create(r,64,64);
    CHECK(third&&third!=target&&third!=second);
    CHECK(!eng_target_begin(r,target,0,0,0,0));
    eng_free_texture(r,third);CHECK(glGetError()==GL_NO_ERROR);
    eng_destroy(r);return failures!=0;
}

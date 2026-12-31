#include "eng_internal.h"
#include <limits.h>
#include <stdio.h>

#define CHECK(x) do { if(!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); ++failures; } } while(0)
static void expect_pixel(ENG_Renderer* r,int x,int y,int red,int green,int blue,int* failed) {
    unsigned char px[4];
    glReadPixels(x*r->drawable_w/r->win_w,r->drawable_h-1-y*r->drawable_h/r->win_h,
                 1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
    if (abs((int)px[0]-red)>3 || abs((int)px[1]-green)>3 || abs((int)px[2]-blue)>3) {
        fprintf(stderr,"(%d,%d): %u %u %u\n",x,y,px[0],px[1],px[2]); ++*failed;
    }
}
int main(void) {
    int failures=0;
    ENG_Renderer* r=eng_create("RGBA / zoom regression",96,64);
    if(!r) return 1;
    printf("Renderer: %s\n",(const char*)glGetString(GL_RENDERER));
    uint8_t source[]={255,0,0,255, 255,255,255,255, 0,0,255,255, 0,0,0,255};
    const uint8_t green[]={0,255,0,255};
    /* 同じGLコンテキストを使う相手が別のunpack状態/PBOを残していても動作する。 */
    GLuint pbo; glGenBuffers(1,&pbo); glBindBuffer(GL_PIXEL_UNPACK_BUFFER,pbo);
    glBufferData(GL_PIXEL_UNPACK_BUFFER,128,NULL,GL_STATIC_DRAW);
    glPixelStorei(GL_UNPACK_ALIGNMENT,8); glPixelStorei(GL_UNPACK_ROW_LENGTH,7);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS,2); glPixelStorei(GL_UNPACK_SKIP_ROWS,1);
    glActiveTexture(GL_TEXTURE2);
    ENG_TexID id=eng_create_rgba(r,2,2,source,sizeof(source));
    CHECK(id>0); CHECK(!eng_create_rgba(r,2,2,source,sizeof(source)-1));
    CHECK(!eng_create_rgba(r,INT_MAX,INT_MAX,source,sizeof(source)));
    eng_clear(r,0,0,0,1);
    eng_draw_sprite(r,id,0,0,48,64);
    CHECK(!eng_update_rgba(r,id,INT_MAX,1,1,1,green,4));
    CHECK(!eng_update_rgba(r,id,0,0,1,1,green,3));
    CHECK(eng_update_rgba(r,id,0,0,1,1,green,4));
    GLint state;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&state); CHECK(state==GL_TEXTURE2);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&state); CHECK((GLuint)state==pbo);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&state); CHECK(state==8);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH,&state); CHECK(state==7);
    glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&state); CHECK(state==2);
    glGetIntegerv(GL_UNPACK_SKIP_ROWS,&state); CHECK(state==1);
    eng_draw_sprite(r,id,48,0,48,64);
    eng_batch_flush(r);
    expect_pixel(r,10,8,255,0,0,&failures);    /* 更新前にキュー済みの版 */
    expect_pixel(r,58,8,0,255,0,&failures);   /* 新しい左上のみ差分 */
    expect_pixel(r,58,48,0,0,255,&failures);  /* 下の行は変更しない */
    expect_pixel(r,84,8,255,255,255,&failures);
    eng_free_texture(r,id);
    ENG_TexID next=eng_create_rgba(r,1,1,green,4);
    CHECK(next && next!=id);
    CHECK(!eng_update_rgba(r,id,0,0,1,1,source,4));
    eng_free_texture(r,id); CHECK(eng_tex_width(r,next)==1);
    eng_free_texture(r,next); glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0); glDeleteBuffers(1,&pbo);
    eng_cam_pos(r,-3,5); eng_cam_rot(r,32);
    float before_x,before_y,wx,wy,sx,sy;
    eng_cam_screen_to_world(r,30,29,&before_x,&before_y);
    CHECK(eng_cam_zoom_at(r,30,29,3));
    eng_cam_screen_to_world(r,30,29,&wx,&wy);
    CHECK(fabsf(before_x-wx)<1e-4f && fabsf(before_y-wy)<1e-4f);
    CHECK(!eng_cam_zoom_at(r,30,29,NAN) && eng_cam_get_zoom(r)==3);
    eng_cam_world_to_screen(r,-20,10,&sx,&sy);
    CHECK(eng_cam_snap_grid(r,sx+2,sy+2,10,3,&wx,&wy) && wx==-20 && wy==10);
    CHECK(!eng_cam_snap_grid(r,sx+2,sy+2,10,2.5f,&wx,&wy));
    /* Verify drawn marker stays at the anchored pixel, including rotated camera. */
    eng_clear(r,0,0,0,1);
    eng_fill_rect(r,before_x-1,before_y-1,2,2,1,1,1,1);
    eng_batch_flush(r); expect_pixel(r,30,29,255,255,255,&failures);
    CHECK(glGetError()==GL_NO_ERROR);
    eng_destroy(r); return failures!=0;
}

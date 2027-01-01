/* 既存フル描画との実GPU RGBA8照合。前景ウィンドウは使わない。 */
#include "eng_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MUST(cond) do{if(!(cond)){fprintf(stderr,"line %d: %s\n",__LINE__,#cond);return 1;}}while(0)
enum { W=512, H=512, N=4096, TILE=8 };
static ENG_RectDraw cells[N];
static uint8_t before[W*H*4],after[sizeof(before)],expected[sizeof(before)];
static void scene_old(ENG_Renderer* r) {
    for(int i=0;i<N;++i) {
        ENG_RectDraw q=cells[i];eng_fill_rect(r,q.x,q.y,q.w,q.h,q.r,q.g,q.b,q.a);
    }
}
static int cmp_time(const void* a,const void* b) {double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
int main(void) {
    ENG_Renderer* r=eng_create_hidden(64,64); if(!r)return 2;
    printf("Renderer=%s GL=%s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
    ENG_TexID retained=eng_target_create(r,W,H),ref=eng_target_create(r,W,H);
    MUST(retained&&ref&&!eng_target_begin_region(r,retained,0,0,8,8,0,0,0,0));
    for(int i=0;i<N;++i) cells[i]=(ENG_RectDraw){(i%64)*TILE,(i/64)*TILE,TILE,TILE,
                                             ((i*13)%101)/100.f,((i*7)%101)/100.f,((i*9)%101)/100.f,(i&1)?.5f:1};
    MUST(eng_target_begin(r,retained,.2,.3,.4,.7));
    scene_old(r); MUST(eng_target_end(r));
    MUST(eng_target_read(r,retained,0,0,W,H,before,sizeof(before)));
    // 変更範囲は8x8。色の他にα値の変化も検証。
    int index=20*64+34;int x=(index%64)*8,y=(index/64)*8;
    cells[index].r=.8f;cells[index].g=.2f;cells[index].a=.2f;
    MUST(eng_target_begin(r,ref,.2,.3,.4,.7));
    ENG_BatchMetrics full,dirty,drop;
    MUST(eng_batch_metrics(r,&drop,true));
    scene_old(r);MUST(eng_target_end(r));MUST(eng_batch_metrics(r,&full,true));
    MUST(full.draw_calls==1&&full.vertex_upload_bytes==N*4*sizeof(ENG_Vertex));
    MUST(eng_target_read(r,ref,0,0,W,H,expected,sizeof(expected)));
    MUST(!eng_target_begin_region(r,retained,W-4,H-4,8,8,0,0,0,0));
    MUST(eng_target_read(r,retained,0,0,W,H,after,sizeof(after))&&memcmp(before,after,sizeof(before))==0);
    eng_cam_pos(r,4,5);eng_cam_zoom(r,2);MUST(eng_clip_push(r,1,2,10,20));
    GLint old_viewport[4];glGetIntegerv(GL_VIEWPORT,old_viewport);
    MUST(eng_target_begin_region(r,retained,x,y,8,8,.2,.3,.4,.7));
    MUST(!eng_target_read(r,retained,x,y,1,1,after,4));
    // どのクリップ操作も元の8x8を拡張しない。画素を全クリアしても範囲を守る。
    eng_clip_begin(r,0,0,W,H);eng_clip_end(r);
    MUST(eng_clip_push(r,x+1,y+1,2,2));eng_fill_rect(r,0,0,W,H,1,0,0,1);MUST(eng_clip_pop(r));
    eng_clear(r,.2,.3,.4,.7);
    MUST(!eng_clip_pop(r));
    ENG_RectDraw malformed[2]={cells[index],cells[index]}; malformed[1].a=NAN;
    MUST(eng_batch_metrics(r,&drop,true));
    MUST(!eng_fill_rects(r,malformed,2));
    MUST(eng_fill_rects(r,cells,N));
    MUST(eng_target_end(r)&&eng_batch_metrics(r,&dirty,true));
    MUST(dirty.draw_calls==1&&dirty.vertex_upload_bytes==9*4*sizeof(ENG_Vertex));
    MUST(eng_cam_get_x(r)==4&&eng_cam_get_y(r)==5&&eng_cam_get_zoom(r)==2&&eng_clip_pop(r));
    GLint restored[4];glGetIntegerv(GL_VIEWPORT,restored);MUST(memcmp(restored,old_viewport,sizeof(restored))==0);
    MUST(eng_target_read(r,retained,0,0,W,H,after,sizeof(after)));
    MUST(memcmp(after,expected,sizeof(after))==0);
    size_t changes=0; for(int j=0;j<H;++j)for(int i=0;i<W;++i)if(memcmp(after+(j*W+i)*4,before+(j*W+i)*4,4)!=0) {
        MUST(i>=x&&i<x+8&&j>=y&&j<y+8);++changes;
    }
    MUST(changes==64);
    // Repeat actual GPU submission+glFinish with independently compared output after both paths.
    double tf[31],td[31]; uint64_t freq=SDL_GetPerformanceFrequency();
    for(int i=-2;i<31;++i) {
        uint64_t start=SDL_GetPerformanceCounter();
        MUST(eng_target_begin(r,ref,.2,.3,.4,.7));scene_old(r);MUST(eng_target_end(r));glFinish();
        double f=(double)(SDL_GetPerformanceCounter()-start)*1e3/freq;
        start=SDL_GetPerformanceCounter();
        MUST(eng_target_begin_region(r,retained,x,y,8,8,.2,.3,.4,.7));
        MUST(eng_fill_rects(r,cells,N));MUST(eng_target_end(r));glFinish();
        double d=(double)(SDL_GetPerformanceCounter()-start)*1e3/freq;
        if(i>=0){tf[i]=f;td[i]=d;}
    }
    qsort(tf,31,sizeof(*tf),cmp_time);qsort(td,31,sizeof(*td),cmp_time);
    MUST(eng_target_read(r,retained,0,0,W,H,after,sizeof(after))&&memcmp(after,expected,sizeof(after))==0);
    MUST(eng_target_read(r,ref,0,0,W,H,after,sizeof(after))&&memcmp(after,expected,sizeof(after))==0);
    printf("PASS exactly %zu RGBA bytes; changed %zu pixels, vertex upload %llu -> %llu bytes, draw calls %llu -> %llu, p50 %.3f -> %.3f ms, p95 %.3f -> %.3f ms, 31 measured runs\n",
           sizeof(expected),changes,(unsigned long long)full.vertex_upload_bytes,(unsigned long long)dirty.vertex_upload_bytes,
           (unsigned long long)full.draw_calls,(unsigned long long)dirty.draw_calls,tf[15],td[15],tf[29],td[29]);
    eng_free_texture(r,retained);MUST(!eng_target_begin_region(r,retained,x,y,8,8,0,0,0,0));
    eng_free_texture(r,ref);MUST(glGetError()==GL_NO_ERROR);eng_destroy(r);return 0;
}

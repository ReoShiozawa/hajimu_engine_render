/* CPU側の有界テッセレーションと、ズームに応じた1px幅のalphaフェザー。 */
#include "eng_internal.h"
#include <stdlib.h>
#include <string.h>
typedef struct { double x,y; } Pt;
static double orient(Pt a,Pt b,Pt c) { return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x); }
static double length(Pt a,Pt b) { return hypot(a.x-b.x,a.y-b.y); }
static bool coords_ok(const float* xy,uint32_t n) {
    if(!xy)return false;
    for(uint32_t i=0;i<n*2;++i)if(!(xy[i]>=-1e9f&&xy[i]<=1e9f))return false;
    return true;
}
static bool color_ok(float r,float g,float b,float a) {return r>=0&&r<=1&&g>=0&&g<=1&&b>=0&&b<=1&&a>=0&&a<=1;}
static bool between(Pt a,Pt b,Pt p) {
    return p.x>=fmin(a.x,b.x)&&p.x<=fmax(a.x,b.x)&&p.y>=fmin(a.y,b.y)&&p.y<=fmax(a.y,b.y);
}
static bool segment_intersects(Pt a,Pt b,Pt c,Pt d) {
    double p=orient(a,b,c),q=orient(a,b,d),r=orient(c,d,a),s=orient(c,d,b);
    if(((p>0&&q<0)||(p<0&&q>0))&&((r>0&&s<0)||(r<0&&s>0)))return true;
    return (p==0&&between(a,b,c))||(q==0&&between(a,b,d))||(r==0&&between(c,d,a))||(s==0&&between(c,d,b));
}
bool eng_fill_polygon(ENG_Renderer* r,const float* xy,uint32_t n,float red,float green,float blue,float alpha) {
    if(!eng_context_active(r)||n<3||n>1024||!coords_ok(xy,n)||!color_ok(red,green,blue,alpha))return false;
    Pt pts[1024];uint16_t ix[1024],tri[(1024-2)*3];
    for(uint32_t i=0;i<n;++i)pts[i]=(Pt){xy[2*i],xy[2*i+1]};
    for(uint32_t i=0;i<n;++i) {
        if(length(pts[i],pts[(i+1)%n])<1e-12)return false;
        for(uint32_t j=i+1;j<n;++j) {
            if(j==i+1||(i==0&&j==n-1))continue;
            if(segment_intersects(pts[i],pts[(i+1)%n],pts[j],pts[(j+1)%n]))return false;
        }
    }
    uint32_t count=0;double area=0;
    for(uint32_t i=0;i<n;++i) {
        Pt a=pts[(i+n-1)%n],b=pts[i],c=pts[(i+1)%n];
        area+=orient(pts[0],b,c);
        if(orient(a,b,c)==0) {if(!between(a,c,b))return false;continue;}
        ix[count++]=(uint16_t)i;
    }
    if(count<3||area==0)return false;
    if(area<0)for(uint32_t i=0;i<count/2;++i){uint16_t swap=ix[i];ix[i]=ix[count-1-i];ix[count-1-i]=swap;}
    uint32_t ntri=0,work=0;
    while(count>3) {
        bool found=false;
        for(uint32_t i=0;i<count;++i) {
            uint16_t ai=ix[(i+count-1)%count],bi=ix[i],ci=ix[(i+1)%count];
            Pt a=pts[ai],b=pts[bi],c=pts[ci];if(orient(a,b,c)<=0)continue;
            bool empty=true;
            for(uint32_t j=0;j<count;++j) {
                if(++work>8000000)return false; /* pathological polygonでUIを長時間止めない */
                uint16_t vi=ix[j];if(vi==ai||vi==bi||vi==ci)continue;
                Pt v=pts[vi];if(orient(a,b,v)>=0&&orient(b,c,v)>=0&&orient(c,a,v)>=0){empty=false;break;}
            }
            if(!empty)continue;
            tri[ntri++]=ai;tri[ntri++]=bi;tri[ntri++]=ci;
            memmove(ix+i,ix+i+1,(count-i-1)*sizeof(ix[0]));--count;found=true;break;
        }
        if(!found)return false;
    }
    if(orient(pts[ix[0]],pts[ix[1]],pts[ix[2]])<=0)return false;
    tri[ntri++]=ix[0];tri[ntri++]=ix[1];tri[ntri++]=ix[2];
    /* 検証・三角形化を完了してから描画。途中失敗で半分だけ描かない。 */
    for(uint32_t i=0;i<ntri;i+=3) {
        Pt a=pts[tri[i]],b=pts[tri[i+1]],c=pts[tri[i+2]];
        eng_fill_tri(r,(float)a.x,(float)a.y,(float)b.x,(float)b.y,(float)c.x,(float)c.y,red,green,blue,alpha);
    }
    return true;
}

static void gradient_quad(ENG_Renderer* r,const Pt p[4],float red,float green,float blue,
                          const float opacity[4]) {
    ENG_Batch* b=&r->batch;
    if((b->quad_count&&b->use_tex)||b->quad_count>=ENG_MAX_BATCH)eng_batch_flush(r);
    b->use_tex=false;b->current_tex=0;
    ENG_Vertex* v=b->verts+b->quad_count*4;
    for(int k=0;k<4;++k)v[k]=(ENG_Vertex){(float)p[k].x,(float)p[k].y,0,0,red,green,blue,opacity[k]};
    ++b->quad_count;
}
typedef struct { Pt outer_left,inner_left,inner_right,outer_right; } Strip;
bool eng_stroke_path(ENG_Renderer* r,const float* xy,uint32_t n,bool closed,float width_px,
                     float red,float green,float blue,float alpha) {
    if(!eng_context_active(r)||n<2||n>4096||(closed&&n<3)||!coords_ok(xy,n)||!color_ok(red,green,blue,alpha)||
        !(width_px>=.25f&&width_px<=256)||!(r->cam_zoom>.001f))return false;
    Strip* strip=malloc(n*sizeof(*strip));if(!strip)return false;
    double inner=fmax(0,width_px*.5-.5)/r->cam_zoom,outer=(width_px*.5+.5)/r->cam_zoom;
    const float opacity=alpha*fminf(width_px,1);
    for(uint32_t i=0;i<n;++i) {
        uint32_t previous=i?i-1:closed?n-1:0,next=i+1<n?i+1:closed?0:n-1;
        Pt p={xy[i*2],xy[i*2+1]},a={xy[previous*2],xy[previous*2+1]},b={xy[next*2],xy[next*2+1]};
        double l=length(p,a),rr=length(p,b);
        if((previous!=i&&l<1e-12)||(next!=i&&rr<1e-12)){free(strip);return false;}
        Pt na={0,0},nb={0,0};
        if(l>0)na=(Pt){-(p.y-a.y)/l,(p.x-a.x)/l};
        if(rr>0)nb=(Pt){-(b.y-p.y)/rr,(b.x-p.x)/rr};
        if(previous==i)na=nb;if(next==i)nb=na;
        Pt m={na.x+nb.x,na.y+nb.y};double len=hypot(m.x,m.y);
        if(len<1e-8){free(strip);return false;} /* 180°逆行は線の重なりを明示的に分割 */
        m.x/=len;m.y/=len;
        double projection=m.x*na.x+m.y*na.y;
        double scale=fmin(2,1/fmax(projection,1e-8));m.x*=scale;m.y*=scale;
        strip[i]=(Strip){{p.x+m.x*outer,p.y+m.y*outer},{p.x+m.x*inner,p.y+m.y*inner},
                         {p.x-m.x*inner,p.y-m.y*inner},{p.x-m.x*outer,p.y-m.y*outer}};
    }
    uint32_t count=closed?n:n-1;
    for(uint32_t i=0;i<count;++i) {
        Strip a=strip[i],b=strip[(i+1)%n];
        gradient_quad(r,(Pt[]){a.outer_left,b.outer_left,b.inner_left,a.inner_left},red,green,blue,(float[]){0,0,opacity,opacity});
        if(inner>0)gradient_quad(r,(Pt[]){a.inner_left,b.inner_left,b.inner_right,a.inner_right},red,green,blue,(float[]){opacity,opacity,opacity,opacity});
        gradient_quad(r,(Pt[]){a.inner_right,b.inner_right,b.outer_right,a.outer_right},red,green,blue,(float[]){opacity,opacity,0,0});
    }
    free(strip);return true;
}

static Pt middle(Pt a,Pt b){return (Pt){(a.x+b.x)*.5,(a.y+b.y)*.5};}
static double distance_segment(Pt p,Pt a,Pt b) {
    double dx=b.x-a.x,dy=b.y-a.y,sq=dx*dx+dy*dy;
    double t=sq>0?fmax(0,fmin(1,((p.x-a.x)*dx+(p.y-a.y)*dy)/sq)):0;
    return hypot(p.x-a.x-t*dx,p.y-a.y-t*dy);
}
static bool subdivide(Pt a,Pt b,Pt c,Pt d,double threshold,int depth,float* xy,uint32_t* n) {
    if(distance_segment(b,a,d)<=threshold&&distance_segment(c,a,d)<=threshold) {
        if(*n==4096)return false;
        xy[2*(*n)]=(float)d.x;xy[2*(*n)+1]=(float)d.y;++*n;return true;
    }
    if(depth>=16)return false;
    Pt ab=middle(a,b),bc=middle(b,c),cd=middle(c,d),abc=middle(ab,bc),bcd=middle(bc,cd),p=middle(abc,bcd);
    return subdivide(a,ab,abc,p,threshold,depth+1,xy,n)&&subdivide(p,bcd,cd,d,threshold,depth+1,xy,n);
}
bool eng_stroke_bezier(ENG_Renderer* r,const float c[8],float width_px,float error_px,
                       float red,float green,float blue,float alpha) {
    if(!eng_context_active(r)||!coords_ok(c,4)||!(error_px>=.05f&&error_px<=4)||!(r->cam_zoom>.001f))return false;
    Pt p[4];for(int k=0;k<4;++k)p[k]=(Pt){c[k*2],c[k*2+1]};
    float* xy=malloc(4096*2*sizeof(float));if(!xy)return false;
    xy[0]=c[0];xy[1]=c[1];uint32_t n=1;
    bool ok=subdivide(p[0],p[1],p[2],p[3],error_px/r->cam_zoom,0,xy,&n)&&
        eng_stroke_path(r,xy,n,false,width_px,red,green,blue,alpha);
    free(xy);return ok;
}

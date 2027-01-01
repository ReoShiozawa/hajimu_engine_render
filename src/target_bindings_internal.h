#include "system_buffer_loader.h"
static bool target_handle(const Value* value,uint64_t* id) {
    if(value->type!=VALUE_NUMBER||!(value->number>=1&&value->number<=9007199254740991.0)||
        floor(value->number)!=value->number)return false;
    *id=(uint64_t)value->number;return true;
}
static bool target_path(const Value* v) {
    return v->type==VALUE_STRING&&v->string.data&&v->string.byte_length>0&&v->string.byte_length<=4095&&
        strlen(v->string.data)==(size_t)v->string.byte_length;
}
static Value fn_RGBAバッファ画像作成(int argc,Value* a) {
    uint64_t id;SystemLeaseSource source;HajimuSystemBufferView v;
    if(argc!=2||!g_r||!target_path(a)||!target_handle(a+1,&id)||!system_lease_source(a->string.data,&source))return NUM(0);
    ENG_TexID tex=0;
    if(system_get_view(&source,id,&v)) {
        if(system_dense_view(&v,HSB_U8,3,1)&&v.shape[0]<=4096&&v.shape[1]<=4096&&v.shape[2]==4)
            tex=eng_create_rgba(g_r,(int)v.shape[1],(int)v.shape[0],v.data,(size_t)v.elements);
        if(!system_put_view(&source,&v)&&tex){eng_free_texture(g_r,tex);tex=0;}
    }
    system_module_close(source.module);return NUM(tex);
}
static Value fn_RGBAバッファ領域更新(int argc,Value* a) {
    uint64_t handle;int id,x,y;SystemLeaseSource source;HajimuSystemBufferView v;
    if(argc!=5||!g_r||!target_path(a)||!rgba_arg_int(a+1,INT_MAX,&id)||!rgba_arg_int(a+2,4096,&x)||
        !rgba_arg_int(a+3,4096,&y)||!target_handle(a+4,&handle)||!system_lease_source(a->string.data,&source))return BVAL(false);
    bool ok=false;
    if(system_get_view(&source,handle,&v)){
        if(system_dense_view(&v,HSB_U8,3,1)&&v.shape[0]<=4096&&v.shape[1]<=4096&&v.shape[2]==4)
            ok=eng_update_rgba(g_r,(ENG_TexID)id,x,y,(int)v.shape[1],(int)v.shape[0],v.data,(size_t)v.elements);
        ok=system_put_view(&source,&v)&&ok;
    }
    system_module_close(source.module);return BVAL(ok);
}
static Value fn_描画先作成(int argc,Value* a) {
    int w,h;return NUM(argc==2&&rgba_arg_int(a,4096,&w)&&rgba_arg_int(a+1,4096,&h)?eng_target_create(g_r,w,h):0);
}
static Value fn_描画先開始(int argc,Value* a) {
    int id;float c[4];if(argc!=5||!rgba_arg_int(a,INT_MAX,&id))return BVAL(false);
    for(int k=0;k<4;++k)if(!camera_arg_float(a+1+k,c+k))return BVAL(false);
    return BVAL(eng_target_begin(g_r,(ENG_TexID)id,c[0],c[1],c[2],c[3]));
}
static Value fn_描画先部分開始(int argc,Value* a) {
    int id,x,y,w,h; float c[4];
    if(argc!=9||!rgba_arg_int(a,INT_MAX,&id)||!rgba_arg_int(a+1,4096,&x)||!rgba_arg_int(a+2,4096,&y)||
       !rgba_arg_int(a+3,4096,&w)||!rgba_arg_int(a+4,4096,&h)) return BVAL(false);
    for(int k=0;k<4;++k)if(!camera_arg_float(a+5+k,c+k))return BVAL(false);
    return BVAL(eng_target_begin_region(g_r,(ENG_TexID)id,x,y,w,h,c[0],c[1],c[2],c[3]));
}
static Value fn_描画先終了(int argc,Value* a){(void)argc;(void)a;return BVAL(eng_target_end(g_r));}
static Value fn_描画先画素(int argc,Value* a) {
    int id,x,y,w,h;
    if(argc!=5||!rgba_arg_int(a,INT_MAX,&id)||!rgba_arg_int(a+1,4096,&x)||!rgba_arg_int(a+2,4096,&y)||
        !rgba_arg_int(a+3,4096,&w)||!rgba_arg_int(a+4,4096,&h)||!w||!h)return NUL;
    size_t n=(size_t)w*h*4;
    /* 大規模targetは矩形単位で読む。変換中のi32出力を最大64MiBに制限。 */
    if(n>16u*1024u*1024u)return NUL;
    uint8_t* bytes=malloc(n);if(!bytes)return NUL;
    if(!eng_target_read(g_r,(ENG_TexID)id,x,y,w,h,bytes,n)){free(bytes);return NUL;}
    int32_t* data=malloc(n*sizeof(*data));if(!data){free(bytes);return NUL;}
    for(size_t i=0;i<n;++i)data[i]=bytes[i];
    free(bytes);Value val={0};val.type=VALUE_NUMERIC_ARRAY;val.numeric_array.dtype=NUMERIC_DTYPE_I32;
    val.numeric_array.length=val.numeric_array.capacity=(int)n;val.numeric_array.data=data;return val;
}
static Value fn_クリップ積む(int argc,Value* a) {
    float x[4];if(argc!=4)return BVAL(false);
    for(int k=0;k<4;++k)if(!camera_arg_float(a+k,x+k))return BVAL(false);
    return BVAL(eng_clip_push(g_r,x[0],x[1],x[2],x[3]));
}
static Value fn_クリップ戻す(int argc,Value* a){(void)argc;(void)a;return BVAL(eng_clip_pop(g_r));}
static float* path_coordinates(const Value* v,int* count,int max) {
    int len=v->type==VALUE_ARRAY?v->array.length:v->type==VALUE_NUMERIC_ARRAY?v->numeric_array.length:0;
    if(len<4||len>max*2||len%2)return NULL;
    float* points=malloc((size_t)len*sizeof(*points));if(!points)return NULL;
    for(int i=0;i<len;++i) {
        double x;
        if(v->type==VALUE_ARRAY) {
            if(!v->array.elements||v->array.elements[i].type!=VALUE_NUMBER)goto fail;
            x=v->array.elements[i].number;
        } else {
            if(!v->numeric_array.data)goto fail;
            switch(v->numeric_array.dtype) {
                case NUMERIC_DTYPE_F32:x=((float*)v->numeric_array.data)[i];break;
                case NUMERIC_DTYPE_F64:x=((double*)v->numeric_array.data)[i];break;
                case NUMERIC_DTYPE_I32:x=((int32_t*)v->numeric_array.data)[i];break;
                case NUMERIC_DTYPE_I64:x=(double)((int64_t*)v->numeric_array.data)[i];break;
                default:goto fail;
            }
        }
        if(!(x>=-1e9&&x<=1e9))goto fail;points[i]=(float)x;
    }
    *count=len/2;return points;
fail:free(points);return NULL;
}
static bool read_color(const Value* a,float rgba[4]) {
    for(int i=0;i<4;++i)if(!camera_arg_float(a+i,rgba+i))return false;return true;
}
static Value fn_多角形塗り(int argc,Value* a) {
    float rgba[4];int n;if(argc!=5||!read_color(a+1,rgba))return BVAL(false);
    float* p=path_coordinates(a,&n,1024);if(!p)return BVAL(false);
    bool ok=eng_fill_polygon(g_r,p,(uint32_t)n,rgba[0],rgba[1],rgba[2],rgba[3]);free(p);return BVAL(ok);
}
static Value fn_連続線描画(int argc,Value* a) {
    float width,rgba[4];int n;if(argc!=7||a[1].type!=VALUE_BOOL||!camera_arg_float(a+2,&width)||!read_color(a+3,rgba))return BVAL(false);
    float* p=path_coordinates(a,&n,4096);if(!p)return BVAL(false);
    bool ok=eng_stroke_path(g_r,p,(uint32_t)n,a[1].boolean,width,rgba[0],rgba[1],rgba[2],rgba[3]);free(p);return BVAL(ok);
}
static Value fn_ベジェ線描画(int argc,Value* a) {
    float width,error,rgba[4];int n;if(argc!=7||!camera_arg_float(a+1,&width)||!camera_arg_float(a+2,&error)||
        !read_color(a+3,rgba))return BVAL(false);
    float* p=path_coordinates(a,&n,4);if(!p)return BVAL(false);
    bool ok=n==4&&eng_stroke_bezier(g_r,p,width,error,rgba[0],rgba[1],rgba[2],rgba[3]);free(p);return BVAL(ok);
}

static Value fn_矩形群塗潰(int argc,Value* a) {
    if(argc!=1)return BVAL(false);
    int len=a->type==VALUE_ARRAY?a->array.length:a->type==VALUE_NUMERIC_ARRAY?a->numeric_array.length:-1;
    if(len==0)return BVAL(eng_fill_rects(g_r,NULL,0));
    if(len<0||len%8||len>16384*8)return BVAL(false);
    int pairs=0;float* data=path_coordinates(a,&pairs,16384*4);
    if(!data)return BVAL(false);
    uint32_t count=(uint32_t)len/8; ENG_RectDraw* rects=malloc((size_t)count*sizeof(*rects));
    if(!rects){free(data);return BVAL(false);}
    for(uint32_t i=0;i<count;++i) {
        float* q=data+i*8;
        rects[i]=(ENG_RectDraw){q[0],q[1],q[2],q[3],q[4],q[5],q[6],q[7]};
    }
    bool ok=eng_fill_rects(g_r,rects,count); free(rects);free(data);return BVAL(ok);
}
static Value fn_描画転送統計(int argc,Value* a) {
    if(argc!=1||a->type!=VALUE_BOOL)return NUL;
    ENG_BatchMetrics m; if(!eng_batch_metrics(g_r,&m,a->boolean))return NUL;
    Value val={0};val.array.elements=calloc(2,sizeof(Value));
    if(!val.array.elements)return NUL;
    val.type=VALUE_ARRAY;val.array.length=val.array.capacity=2;
    val.array.elements[0]=NUM((double)m.draw_calls);val.array.elements[1]=NUM((double)m.vertex_upload_bytes);
    return val;
}

/* GPUの読取結果→systemへの所有コピー。中間のi32ベクトルは作成しない。 */
#include "hajimu_system_buffer_v2.h"
static Value fn_描画先共有RGBA(int argc,Value* a) {
    int id,x,y,w,h;
    if(argc!=6||!g_r||!target_path(a)||!rgba_arg_int(a+1,INT_MAX,&id)||
       !rgba_arg_int(a+2,4096,&x)||!rgba_arg_int(a+3,4096,&y)||
       !rgba_arg_int(a+4,4096,&w)||!rgba_arg_int(a+5,4096,&h)||!w||!h)return NUL;
    const size_t bytes=(size_t)w*h*4;
    if(bytes>16u*1024u*1024u)return NUL;
    SystemModuleHandle module=system_loaded_module(a->string.data);
    if(!module)return NUL;
    HsbApiV2 api={0};
    int (*query)(uint32_t,size_t,HsbApiV2*)=(int(*)(uint32_t,size_t,HsbApiV2*))
        SYSTEM_SYMBOL(module,"hajimu_system_buffer_api_v2");
    uint64_t output=0;
    if(query&&query(HSB_V2,sizeof(api),&api)==1&&api.abi_version==HSB_V2&&api.struct_size>=sizeof(api)&&
       api.publish_copy&&api.close_handle) {
        uint8_t* data=malloc(bytes);
        if(data&&eng_target_read(g_r,(ENG_TexID)id,x,y,w,h,data,bytes)) {
            HsbLayout layout={.dtype=HSB_U8,.endian=HSB_LITTLE,.rank=3,.shape={(uint64_t)h,(uint64_t)w,4}};
            if(api.publish_copy(&layout,data,bytes,&output)!=HSB_OK)output=0;
            if(output>9007199254740991ULL){api.close_handle(output);output=0;}
        }
        free(data);
    }
    system_module_close(module);return output?NUM((double)output):NUL;
}

static Value fn_描画先無効化(int argc,Value* a) {
    int id;return BVAL(argc==1&&rgba_arg_int(a,INT_MAX,&id)&&eng_target_invalidate(g_r,(ENG_TexID)id));
}
static Value fn_描画先再構築(int argc,Value* a) {
    int id,w,h;if(argc!=3||!rgba_arg_int(a,INT_MAX,&id)||!rgba_arg_int(a+1,4096,&w)||
        !rgba_arg_int(a+2,4096,&h))return NUM(0);
    return NUM(eng_target_rebuild(g_r,(ENG_TexID)id,w,h));
}
static Value fn_フォント代替設定(int argc,Value* a) {
    int id;ENG_FontID choices[4];
    if(argc!=2||!rgba_arg_int(a,INT_MAX,&id)||a[1].type!=VALUE_ARRAY||
       a[1].array.length<0||a[1].array.length>4)return BVAL(false);
    for(int i=0;i<a[1].array.length;++i) {
        int value;if(!rgba_arg_int(a[1].array.elements+i,INT_MAX,&value))return BVAL(false);
        choices[i]=(ENG_FontID)value;
    }
    return BVAL(eng_font_fallback(g_r,(ENG_FontID)id,choices,(uint32_t)a[1].array.length));
}
static Value fn_フォント字形元(int argc,Value* a) {
    int id,cp;if(argc!=2||!rgba_arg_int(a,INT_MAX,&id)||!rgba_arg_int(a+1,0x10ffff,&cp))return NUM(0);
    return NUM(eng_font_glyph_source(g_r,(ENG_FontID)id,(uint32_t)cp));
}
static Value fn_フォント倍率設定(int argc,Value* a) {
    int id;float ratio;
    return BVAL(argc==2&&rgba_arg_int(a,INT_MAX,&id)&&camera_arg_float(a+1,&ratio)&&eng_font_density(g_r,(ENG_FontID)id,ratio));
}
static Value fn_フォント倍率自動(int argc,Value* a) {
    int id;return BVAL(argc==1&&rgba_arg_int(a,INT_MAX,&id)&&eng_font_density_auto(g_r,(ENG_FontID)id));
}
static Value fn_フォントアトラス再構築(int argc,Value* a) {
    int id;return BVAL(argc==1&&rgba_arg_int(a,INT_MAX,&id)&&eng_font_invalidate_atlas(g_r,(ENG_FontID)id));
}
static Value fn_テキスト計測(int argc,Value* a) {
    int id;ENG_TextMetrics m;
    if(argc!=2||!rgba_arg_int(a,INT_MAX,&id)||a[1].type!=VALUE_STRING||!a[1].string.data||
       a[1].string.byte_length<0||strlen(a[1].string.data)!=(size_t)a[1].string.byte_length||
       !eng_text_measure(g_r,(ENG_FontID)id,a[1].string.data,&m))return NUL;
    Value val=hajimu_array();
    hajimu_array_push(&val,NUM(m.width));hajimu_array_push(&val,NUM(m.line_height));hajimu_array_push(&val,NUM(m.height));
    hajimu_array_push(&val,NUM(m.lines));hajimu_array_push(&val,NUM(m.missing));return val;
}

/* はじむ側の型と長さを先に確認する。整数への暗黙変換は座標・色の誤りを隠す。 */
static bool rgba_arg_int(const Value* value,int max,int* out) {
    if (value->type!=VALUE_NUMBER || !(value->number>=0 && value->number<=max) ||
        floor(value->number)!=value->number) return false;
    *out=(int)value->number; return true;
}
static bool camera_arg_float(const Value* value,float* out) {
    if (value->type!=VALUE_NUMBER || !isfinite(value->number) || fabs(value->number)>FLT_MAX) return false;
    *out=(float)value->number; return true;
}
static uint8_t* rgba_array(const Value* v,int w,int h) {
    /* 呼出前にw,hは1..4096に制限済み。予想バイト数と一致しないなら確保しない。 */
    int n=w*h*4;
    bool typed=v->type==VALUE_NUMERIC_ARRAY;
    if (typed) {
        if (v->numeric_array.length!=n || !v->numeric_array.data) return NULL;
    } else if (v->type!=VALUE_ARRAY || v->array.length!=n || !v->array.elements) return NULL;
    uint8_t* bytes=malloc((size_t)n); if (!bytes) return NULL;
    for (int i=0;i<n;++i) {
        double x;
        if (!typed) {
            if (v->array.elements[i].type!=VALUE_NUMBER) goto fail;
            x=v->array.elements[i].number;
        } else {
            const void* data=v->numeric_array.data;
            switch(v->numeric_array.dtype) {
            case NUMERIC_DTYPE_F64: x=((const double*)data)[i]; break;
            case NUMERIC_DTYPE_F32: x=((const float*)data)[i]; break;
            case NUMERIC_DTYPE_I32: x=((const int32_t*)data)[i]; break;
            case NUMERIC_DTYPE_I64: x=(double)((const int64_t*)data)[i]; break;
            default: goto fail;
            }
        }
        if (!(x>=0 && x<=255) || floor(x)!=x) goto fail;
        bytes[i]=(uint8_t)x;
    }
    return bytes;
fail:
    free(bytes); return NULL;
}
static Value fn_RGBA画像作成(int argc,Value* args) {
    int w,h;
    if(!g_r || argc!=3 || !rgba_arg_int(args,4096,&w) || !rgba_arg_int(args+1,4096,&h) || !w || !h)
        return NUM(0);
    uint8_t* bytes=rgba_array(args+2,w,h);
    if(!bytes) return NUM(0);
    ENG_TexID id=eng_create_rgba(g_r,w,h,bytes,(size_t)w*h*4); free(bytes);
    return NUM(id);
}
static Value fn_RGBA領域更新(int argc,Value* args) {
    int id,x,y,w,h;
    if (!g_r || argc!=6 || !rgba_arg_int(args,INT_MAX,&id) || !rgba_arg_int(args+1,4096,&x) ||
        !rgba_arg_int(args+2,4096,&y) || !rgba_arg_int(args+3,4096,&w) ||
        !rgba_arg_int(args+4,4096,&h) || !w || !h ||
        x+w>eng_tex_width(g_r,(ENG_TexID)id) || y+h>eng_tex_height(g_r,(ENG_TexID)id)) return BVAL(false);
    uint8_t* bytes=rgba_array(args+5,w,h);
    if (!bytes) return BVAL(false);
    bool ok=eng_update_rgba(g_r,(ENG_TexID)id,x,y,w,h,bytes,(size_t)w*h*4); free(bytes);
    return BVAL(ok);
}
static Value fn_基準点ズーム(int argc,Value* args) {
    float x,y,z;
    return BVAL(argc==3 && camera_arg_float(args,&x) && camera_arg_float(args+1,&y) &&
                camera_arg_float(args+2,&z) && eng_cam_zoom_at(g_r,x,y,z));
}
static Value coords(float x,float y) {
    Value a=hajimu_array();
    hajimu_array_push(&a,NUM(x)); hajimu_array_push(&a,NUM(y)); return a;
}
static Value fn_格子吸着点(int argc,Value* args) {
    float x,y,step,tol,wx,wy;
    if (argc!=4 || !camera_arg_float(args,&x) || !camera_arg_float(args+1,&y) ||
        !camera_arg_float(args+2,&step) || !camera_arg_float(args+3,&tol) ||
        !eng_cam_snap_grid(g_r,x,y,step,tol,&wx,&wy)) return NUL;
    return coords(wx,wy);
}

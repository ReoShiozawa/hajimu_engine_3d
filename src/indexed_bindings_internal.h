/* 外部APIでは位置・法線・色を別々の平坦な配列にする。
 * 数字以外を0へ暗黙変換しない。不正な更新が以前の表示を壊さないための境界。 */
static bool exact_uint(const Value* v, uint32_t max, uint32_t* out) {
    if (v->type!=VALUE_NUMBER || !(v->number>=0 && v->number<=max) ||
        floor(v->number)!=v->number) return false;
    *out=(uint32_t)v->number;
    return true;
}
static bool finite_component(const Value* v, float* out) {
    if (v->type!=VALUE_NUMBER || !isfinite(v->number) || fabs(v->number)>FLT_MAX) return false;
    *out=(float)v->number; return true;
}
/* 通常配列だけでなく、エクスポータの連続f32/i32等も展開せずに読む。 */
static int numeric_length(const Value* v) {
    if (v->type==VALUE_ARRAY && v->array.elements) return v->array.length;
    if (v->type==VALUE_NUMERIC_ARRAY && v->numeric_array.data &&
        (v->numeric_array.dtype==NUMERIC_DTYPE_F64 || v->numeric_array.dtype==NUMERIC_DTYPE_F32 ||
         v->numeric_array.dtype==NUMERIC_DTYPE_I32 || v->numeric_array.dtype==NUMERIC_DTYPE_I64))
        return v->numeric_array.length;
    return -1;
}
static bool element_number(const Value* v, uint32_t i, double* out) {
    if (v->type==VALUE_ARRAY) {
        const Value* e=&v->array.elements[i];
        if (e->type!=VALUE_NUMBER) return false;
        *out=e->number; return true;
    }
    const void* data=v->numeric_array.data;
    switch (v->numeric_array.dtype) {
    case NUMERIC_DTYPE_F64: *out=((const double*)data)[i]; return true;
    case NUMERIC_DTYPE_F32: *out=((const float*)data)[i]; return true;
    case NUMERIC_DTYPE_I32: *out=((const int32_t*)data)[i]; return true;
    case NUMERIC_DTYPE_I64: *out=(double)((const int64_t*)data)[i]; return true;
    default: return false;
    }
}
static bool element_float(const Value* v, uint32_t i, float* out) {
    double n;
    if (!element_number(v,i,&n) || !isfinite(n) || fabs(n)>FLT_MAX) return false;
    *out=(float)n; return true;
}
static ENG_3D_DisplayVertex* read_display_vertices(const Value* pos, const Value* norm,
                                                    const Value* rgba, uint32_t* count) {
    int len=numeric_length(pos);
    if (len<3 || (uint32_t)len>3*ENG_3D_MAX_DYNAMIC_VERTICES || len%3) return NULL;
    const uint32_t n=(uint32_t)len/3;
    if (numeric_length(norm)!=len || numeric_length(rgba)!=(int)(n*4)) return NULL;
    ENG_3D_DisplayVertex* verts=malloc(n*sizeof(*verts));
    if (!verts) return NULL;
    for (uint32_t i=0;i<n;++i) {
        for (int k=0;k<3;++k) {
            if (!element_float(pos,3*i+k,&verts[i].pos[k]) ||
                !element_float(norm,3*i+k,&verts[i].normal[k])) goto fail;
        }
        for (int k=0;k<4;++k)
            if (!element_float(rgba,4*i+k,&verts[i].rgba[k])) goto fail;
    }
    *count=n; return verts;
fail:
    free(verts); return NULL;
}
static uint32_t* read_indices(const Value* v, uint32_t vertex_count, uint32_t* count) {
    int len=numeric_length(v);
    if (!vertex_count || len<3 || (uint32_t)len>ENG_3D_MAX_DYNAMIC_INDICES || len%3) return NULL;
    uint32_t n=(uint32_t)len, *indexes=malloc(n*sizeof(*indexes));
    if (!indexes) return NULL;
    for (uint32_t i=0;i<n;++i) {
        double x;
        if (!element_number(v,i,&x) || !(x>=0 && x<vertex_count) || x!=floor(x)) {
            free(indexes); return NULL;
        }
        indexes[i]=(uint32_t)x;
    }
    *count=n; return indexes;
}
static Value p_indexed(int argc, Value* args) {
    if (!g_ctx || argc!=4) return vN(0);
    uint32_t nv=0,ni=0;
    ENG_3D_DisplayVertex* v=read_display_vertices(args,args+1,args+2,&nv);
    if (!v) return vN(0);
    uint32_t* ix=read_indices(args+3,nv,&ni);
    int id=ix?eng3d_mesh_indexed(g_ctx,v,nv,ix,ni):0;
    free(ix); free(v); return vN(id);
}
static Value p_update_vertices(int argc, Value* args) {
    uint32_t id,first,n=0;
    if (!g_ctx || argc!=5 || !exact_uint(args,INT_MAX,&id) ||
        !exact_uint(args+1,ENG_3D_MAX_DYNAMIC_VERTICES,&first)) return vB(false);
    ENG_3D_DisplayVertex* v=read_display_vertices(args+2,args+3,args+4,&n);
    bool ok=v && eng3d_mesh_update_vertices(g_ctx,(int)id,first,v,n);
    free(v); return vB(ok);
}
static Value p_update_triangles(int argc, Value* args) {
    uint32_t id,first,n=0;
    if (!g_ctx || argc!=3 || !exact_uint(args,INT_MAX,&id) ||
        !exact_uint(args+1,ENG_3D_MAX_DYNAMIC_INDICES/3,&first)) return vB(false);
    uint32_t* ix=read_indices(args+2,(uint32_t)eng3d_mesh_vertex_count(g_ctx,(int)id),&n);
    bool ok=ix && eng3d_mesh_update_triangles(g_ctx,(int)id,first,ix,n);
    free(ix); return vB(ok);
}
static Value p_local_face(int argc, Value* args) {
    uint32_t id;
    float o[3],d[3];
    if (!g_ctx || argc!=7 || !exact_uint(args,INT_MAX,&id)) return vN(-1);
    for (int k=0;k<3;++k)
        if (!finite_component(args+1+k,&o[k]) || !finite_component(args+4+k,&d[k])) return vN(-1);
    return vN(eng3d_mesh_pick_local(g_ctx,(int)id,o,d,NULL));
}
static Value p_cam_ortho(int argc, Value* args) {
    float h,n,f;
    return vB(g_ctx && argc==3 && finite_component(args,&h) && finite_component(args+1,&n) &&
              finite_component(args+2,&f) && eng3d_cam_ortho(g_ctx,h,n,f));
}

static Value p_transfer_stats(int argc, Value* args) {
    uint32_t id;
    ENG_3D_MeshTransfer stats;
    if (argc!=1 || !exact_uint(args,INT_MAX,&id) ||
        !eng3d_mesh_transfer(g_ctx,(int)id,&stats)) return vNULL();
    Value result={0}; result.array.elements=calloc(4,sizeof(Value));
    if (!result.array.elements) return vNULL();
    result.type=VALUE_ARRAY; result.array.length=result.array.capacity=4;
    result.array.elements[0]=vN(stats.index_bytes);
    result.array.elements[1]=vN((double)stats.resident_bytes);
    result.array.elements[2]=vN((double)stats.uploaded_bytes);
    result.array.elements[3]=vN((double)stats.upload_calls);
    return result;
}

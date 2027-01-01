/* 固定長の平坦な配列/ベクトル。可変辞書の暗黙変換に頼らない。 */
static bool array_uint(const Value* a,uint32_t i,uint32_t max,uint32_t* out) {
    double n;
    if (!element_number(a,i,&n) || !(n>=0 && n<=max) || floor(n)!=n) return false;
    *out=(uint32_t)n; return true;
}
static bool float_fields(const Value* a,uint32_t i,float* out,uint32_t n) {
    for(uint32_t j=0;j<n;++j) if(!element_float(a,i+j,out+j)) return false;
    return true;
}
static Value p_surface(int argc,Value* a) {
    uint32_t id,first;
    int len=argc==3?numeric_length(a+2):-1;
    if (!g_ctx || len<=0 || len%6 || (uint32_t)len>6*ENG_3D_MAX_DYNAMIC_VERTICES ||
        !exact_uint(a,INT_MAX,&id) || !exact_uint(a+1,ENG_3D_MAX_DYNAMIC_VERTICES,&first)) return vB(false);
    uint32_t n=(uint32_t)len/6;
    ENG_3D_SurfaceVertex* verts=malloc(sizeof(*verts)*n); if(!verts) return vB(false);
    bool ok=true;
    for(uint32_t i=0;i<n && ok;++i)
        ok=float_fields(a+2,i*6,verts[i].uv,2)&&float_fields(a+2,i*6+2,verts[i].tangent,4);
    ok=ok && eng3d_mesh_surface(g_ctx,(int)id,first,verts,n); free(verts); return vB(ok);
}
static int view_numeric_length(const Value* a) {
    if ((a->type==VALUE_ARRAY && !a->array.length) ||
        (a->type==VALUE_NUMERIC_ARRAY && !a->numeric_array.length)) return 0;
    return numeric_length(a);
}
static Value p_materials(int argc,Value* a) {
    uint32_t id;
    int len=argc==2?view_numeric_length(a+1):-1;
    if(!g_ctx || len<0 || len%13 || len>1024*13 || !exact_uint(a,INT_MAX,&id)) return vB(false);
    uint32_t n=(uint32_t)len/13;
    if(!n) return vB(eng3d_mesh_materials(g_ctx,(int)id,NULL,0));
    ENG_3D_SurfaceGroup* g=calloc(n,sizeof(*g)); if(!g) return vB(false);
    bool ok=true;
    for(uint32_t i=0;i<n && ok;++i) {
        uint32_t at=i*13,albedo,normal;
        ok=array_uint(a+1,at,ENG_3D_MAX_DYNAMIC_INDICES/3,&g[i].first_triangle) &&
           array_uint(a+1,at+1,ENG_3D_MAX_DYNAMIC_INDICES/3,&g[i].count) &&
           float_fields(a+1,at+2,g[i].rgba,4) && element_float(a+1,at+6,&g[i].metallic) &&
           element_float(a+1,at+7,&g[i].roughness) && float_fields(a+1,at+8,g[i].emissive,3) &&
           array_uint(a+1,at+11,ENG_3D_MAX_TEXTURES,&albedo) &&
           array_uint(a+1,at+12,ENG_3D_MAX_TEXTURES,&normal);
        if(ok) { g[i].albedo=(int)albedo; g[i].normal_map=(int)normal; }
    }
    ok=ok && eng3d_mesh_materials(g_ctx,(int)id,g,n); free(g); return vB(ok);
}
static Value view_numbers(const double* nums,int n) {
    Value val={0}; val.array.elements=calloc((size_t)n,sizeof(Value));
    if(!val.array.elements)return vNULL();
    val.type=VALUE_ARRAY; val.array.length=val.array.capacity=n;
    for(int i=0;i<n;++i) val.array.elements[i]=vN(nums[i]);
    return val;
}
static Value p_view_render(int argc,Value* a) {
    uint32_t w,h,mode;
    if(!g_ctx || argc<5 || argc>7 || !exact_uint(a,4096,&w) || !exact_uint(a+1,4096,&h) ||
        !exact_uint(a+3,4,&mode) || numeric_length(a+4)!=4) return vNULL();
    ENG_3D_ViewOptions opts={.mode=(int)mode,.backface_cull=true};
    if(!float_fields(a+4,0,opts.background,4)) return vNULL();
    if(argc>=6 && a[5].type!=VALUE_NULL) {
        if(numeric_length(a+5)!=4 || !float_fields(a+5,0,opts.clip_plane,4)) return vNULL();
        opts.clip_enabled=true;
    }
    if(argc==7) { if(a[6].type!=VALUE_BOOL)return vNULL(); opts.backface_cull=a[6].boolean; }
    int len=view_numeric_length(a+2);
    if(len<0 || len%22 || len>ENG_3D_VIEW_LIMIT*22)return vNULL();
    uint32_t count=(uint32_t)len/22;
    ENG_3D_ViewInstance* v=calloc(count?count:1,sizeof(*v)); if(!v)return vNULL();
    bool ok=true;
    for(uint32_t i=0;i<count && ok;++i) {
        uint32_t offset=i*22,id;
        ok=array_uint(a+2,offset,16777215,&v[i].object_id) && array_uint(a+2,offset+1,INT_MAX,&id) &&
            float_fields(a+2,offset+2,v[i].model,16) && float_fields(a+2,offset+18,v[i].tint,4);
        if(ok) v[i].mesh_id=(int)id;
    }
    ENG_3D_ViewStats stats;
    ok=ok && eng3d_view_render(g_ctx,(int)w,(int)h,&opts,v,count,&stats); free(v);
    if(!ok)return vNULL();
    return view_numbers((double[]){stats.visible_instances,stats.draw_calls,(double)stats.instance_upload_bytes,
                                  (double)stats.target_bytes},4);
}
static Value p_view_pick(int argc,Value* a) {
    uint32_t x,y; ENG_3D_ViewPick p;
    if(argc!=2 || !exact_uint(a,4095,&x) || !exact_uint(a+1,4095,&y) ||
        !eng3d_view_pick(g_ctx,(int)x,(int)y,&p)) return vNULL();
    return view_numbers((double[]){p.object_id,p.object_id?(double)p.triangle:-1,p.depth},3);
}
static Value p_view_pixels(int argc,Value* a) {
    uint32_t x,y,w,h;
    if(argc!=4 || !exact_uint(a,4095,&x) || !exact_uint(a+1,4095,&y) || !exact_uint(a+2,4096,&w) ||
        !exact_uint(a+3,4096,&h) || !w || !h || (uint64_t)w*h>ENG_3D_VIEW_MAX_PIXELS) return vNULL();
    size_t n=(size_t)w*h*4;
    uint8_t* bytes=malloc(n); if(!bytes)return vNULL();
    if(!eng3d_view_rgba(g_ctx,(int)x,(int)y,(int)w,(int)h,bytes,n)) { free(bytes); return vNULL(); }
    int32_t* numbers=malloc(n*sizeof(*numbers)); if(!numbers){free(bytes);return vNULL();}
    for(size_t i=0;i<n;++i) numbers[i]=bytes[i];
    free(bytes); Value result={0}; result.type=VALUE_NUMERIC_ARRAY;
    result.numeric_array.dtype=NUMERIC_DTYPE_I32; result.numeric_array.length=result.numeric_array.capacity=(int)n;
    result.numeric_array.data=numbers; return result;
}
static Value p_view_png(int argc,Value* a) {
    if(argc!=1 || a->type!=VALUE_STRING || !a->string.data ||
        a->string.byte_length<1 || a->string.byte_length>4096 ||
        strlen(a->string.data)!=(size_t)a->string.byte_length) return vB(false);
    return vB(eng3d_view_save_png(g_ctx,a->string.data));
}
static Value p_view_release(int argc,Value* a) { (void)argc;(void)a; eng3d_view_release(g_ctx); return vNULL(); }
static Value p_view_world(int argc,Value* a) {
    uint32_t x,y;double world[3];
    if(argc!=2||!exact_uint(a,4095,&x)||!exact_uint(a+1,4095,&y)||!eng3d_view_world(g_ctx,(int)x,(int)y,world))
        return vNULL();
    return view_numbers(world,3);
}
static Value p_view_feature(int argc,Value* a) {
    uint32_t x,y;float tolerance;ENG_3D_ViewFeature f;
    if(argc!=3||!exact_uint(a,4095,&x)||!exact_uint(a+1,4095,&y)||!finite_component(a+2,&tolerance)||
        !eng3d_view_feature(g_ctx,(int)x,(int)y,tolerance,&f))return vNULL();
    return view_numbers((double[]){f.object_id,f.triangle,f.kind,f.vertex_a,f.vertex_b,f.pixel_distance,
                                    f.world[0],f.world[1],f.world[2]},9);
}
static Value p_view_objects(int argc,Value* a) {
    uint32_t x,y,w,h,ids[ENG_3D_VIEW_LIMIT];
    if(argc!=4||!exact_uint(a,4095,&x)||!exact_uint(a+1,4095,&y)||!exact_uint(a+2,4096,&w)||
        !exact_uint(a+3,4096,&h))return vNULL();
    int n=eng3d_view_objects(g_ctx,(int)x,(int)y,(int)w,(int)h,ids,ENG_3D_VIEW_LIMIT);
    if(n<0)return vNULL();int32_t* data=malloc((size_t)(n?n:1)*sizeof(*data));if(!data)return vNULL();
    for(int i=0;i<n;++i)data[i]=(int32_t)ids[i];
    Value r={0};r.type=VALUE_NUMERIC_ARRAY;r.numeric_array.dtype=NUMERIC_DTYPE_I32;
    r.numeric_array.length=n;r.numeric_array.capacity=n?n:1;r.numeric_array.data=data;return r;
}
static Value p_cam_orbit(int argc,Value* a) {
    float x,y;return vB(argc==2&&finite_component(a,&x)&&finite_component(a+1,&y)&&eng3d_cam_orbit(g_ctx,x,y));
}
static Value p_cam_pan(int argc,Value* a) {
    uint32_t h;float dx,dy;
    return vB(argc==3&&exact_uint(a,16384,&h)&&finite_component(a+1,&dx)&&finite_component(a+2,&dy)&&
              eng3d_cam_pan_px(g_ctx,(int)h,dx,dy));
}
static Value p_cam_zoom_at(int argc,Value* a) {
    uint32_t w,h;float x,y,z;
    return vB(argc==5&&exact_uint(a,16384,&w)&&exact_uint(a+1,16384,&h)&&finite_component(a+2,&x)&&
              finite_component(a+3,&y)&&finite_component(a+4,&z)&&eng3d_cam_zoom_at(g_ctx,(int)w,(int)h,x,y,z));
}
static Value p_cam_fit(int argc,Value* a) {
    ENG_3D_AABB b;float aspect,margin;
    if(argc!=8)return vB(false);
    for(int k=0;k<3;++k)if(!finite_component(a+k,b.min+k)||!finite_component(a+3+k,b.max+k))return vB(false);
    return vB(finite_component(a+6,&aspect)&&finite_component(a+7,&margin)&&eng3d_cam_fit(g_ctx,b,aspect,margin));
}
static Value p_cam_standard(int argc,Value* a) {
    uint32_t view;return vB(argc==1&&exact_uint(a,6,&view)&&eng3d_cam_standard(g_ctx,(int)view));
}
static Value p_drag_constraint(int argc,Value* a) {
    float p[3],axis[3],o[3],d[3];if(argc!=5 || a->type!=VALUE_BOOL)return vNULL();
    if(numeric_length(a+1)!=3||numeric_length(a+2)!=3||numeric_length(a+3)!=3||numeric_length(a+4)!=3||
        !float_fields(a+1,0,p,3)||!float_fields(a+2,0,axis,3)||!float_fields(a+3,0,o,3)||!float_fields(a+4,0,d,3))return vNULL();
    double result[3];
    if(a->boolean) return eng3d_drag_axis(p,axis,o,d,result)?vN(result[0]):vNULL();
    return eng3d_drag_plane(p,axis,o,d,result)?view_numbers(result,3):vNULL();
}

/* 別々の表示面に同一のメッシュを割り当てる。描画世代は数値で正確に受け渡せる。 */
static Value p_view_create(int argc,Value* a) {
    (void)argc; (void)a; uint32_t id=eng3d_view_create(g_ctx);
    return id?vN(id):vNULL();
}
static Value p_view_select(int argc,Value* a) {
    uint32_t id; return vB(argc==1&&exact_uint(a,UINT32_MAX,&id)&&eng3d_view_select(g_ctx,id));
}
static Value p_view_close(int argc,Value* a) {
    uint32_t id; return vB(argc==1&&exact_uint(a,UINT32_MAX,&id)&&eng3d_view_close(g_ctx,id));
}
static Value p_view_active(int argc,Value* a) {
    (void)argc; (void)a; return g_ctx?vN(eng3d_view_active(g_ctx)):vNULL();
}
static Value p_view_camera(int argc,Value* a) {
    (void)argc; (void)a; ENG_3D_ViewCamera c;
    if(!eng3d_view_camera_get(g_ctx,&c)) return vNULL();
    return view_numbers((double[]){c.eye[0],c.eye[1],c.eye[2],c.target[0],c.target[1],c.target[2],
                                    c.fov,c.near_z,c.far_z,c.ortho_height},10);
}
static Value p_view_camera_restore(int argc,Value* a) {
    ENG_3D_ViewCamera c;
    if(argc!=1||view_numeric_length(a)!=10||!float_fields(a,0,c.eye,3)||!float_fields(a,3,c.target,3)||
       !element_float(a,6,&c.fov)||!element_float(a,7,&c.near_z)||
       !element_float(a,8,&c.far_z)||!element_float(a,9,&c.ortho_height)) return vB(false);
    return vB(eng3d_view_camera_restore(g_ctx,&c));
}
static Value p_view_snapshot(int argc,Value* a) {
    (void)argc; (void)a; uint32_t frame=eng3d_view_snapshot(g_ctx); return frame?vN(frame):vNULL();
}
static Value p_view_pick_frame(int argc,Value* a) {
    uint32_t frame,x,y; ENG_3D_ViewPick p;
    if(argc!=3||!exact_uint(a,UINT32_MAX,&frame)||!exact_uint(a+1,4095,&x)||!exact_uint(a+2,4095,&y)||
       !eng3d_view_pick_frame(g_ctx,frame,(int)x,(int)y,&p)) return vNULL();
    return view_numbers((double[]){p.object_id,p.object_id?(double)p.triangle:-1,p.depth},3);
}

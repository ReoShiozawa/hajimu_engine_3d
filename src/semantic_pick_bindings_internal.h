static uint32_t* read_tags(const Value* v,uint32_t max,uint32_t* n) {
    int len=view_numeric_length(v);if(len<0||(uint32_t)len>max)return NULL;
    *n=(uint32_t)len;uint32_t* tags=malloc((size_t)(len?len:1)*sizeof(*tags));if(!tags)return NULL;
    for(int i=0;i<len;++i)if(!array_uint(v,(uint32_t)i,UINT32_MAX,tags+i)){free(tags);return NULL;}
    return tags;
}
static Value p_semantics(int argc,Value* a){ 
    uint32_t id,nf=0,ne=0,nv=0;
    if(argc!=4||!exact_uint(a,INT_MAX,&id))return vB(false);
    uint32_t* f=read_tags(a+1,ENG_3D_MAX_DYNAMIC_INDICES/3,&nf),
            * e=read_tags(a+2,ENG_3D_MAX_DYNAMIC_INDICES,&ne),
            * v=read_tags(a+3,ENG_3D_MAX_DYNAMIC_VERTICES,&nv);
    bool ok=f&&e&&v&&eng3d_mesh_semantics(g_ctx,(int)id,f,nf,e,ne,v,nv);
    free(f);free(e);free(v);return vB(ok);
}
static Value p_semantic_pick(int argc,Value* a) {
    uint32_t x,y;float tol;ENG_3D_SemanticPick p;
    if(argc!=3||!exact_uint(a,4095,&x)||!exact_uint(a+1,4095,&y)||!finite_component(a+2,&tol)||
        !eng3d_view_semantic_pick(g_ctx,(int)x,(int)y,tol,&p))return vNULL();
    return view_numbers((double[]){p.display.object_id,p.face_id,p.display.kind,p.feature_id,p.display.triangle,
                                    p.display.world[0],p.display.world[1],p.display.world[2],p.display.pixel_distance},9);
}
static Value p_prepare_pick(int argc,Value* a) {
    uint32_t id;return vB(argc==1&&exact_uint(a,INT_MAX,&id)&&eng3d_mesh_prepare_pick(g_ctx,(int)id));
}
static Value p_cycle_pick(int argc,Value* a) {
    uint32_t x,y,cap;
    ENG_3D_CycleHit hit[256];bool overflow=false;
    if(argc!=4||!exact_uint(a,4095,&x)||!exact_uint(a+1,4095,&y)||a[2].type!=VALUE_BOOL||!exact_uint(a+3,256,&cap))
        return vNULL();
    int n=eng3d_view_cycle(g_ctx,(int)x,(int)y,a[2].boolean,hit,cap,&overflow);if(n<0)return vNULL();
    double result[1+7*256];result[0]=overflow?1:0;
    for(int i=0;i<n;++i){
        double* dst=result+1+i*7;dst[0]=hit[i].object_id;dst[1]=hit[i].triangle;dst[2]=hit[i].face_id;
        dst[3]=hit[i].distance;for(int k=0;k<3;++k)dst[4+k]=hit[i].world[k];
    }
    return view_numbers(result,1+7*n);
}

static Value p_semantic_pick_frame(int argc,Value* a) {
    uint32_t frame,x,y; float tol; ENG_3D_SemanticPick p;
    if(argc!=4||!exact_uint(a,UINT32_MAX,&frame)||!exact_uint(a+1,4095,&x)||!exact_uint(a+2,4095,&y)||
       !finite_component(a+3,&tol)||!eng3d_view_semantic_pick_frame(g_ctx,frame,(int)x,(int)y,tol,&p)) return vNULL();
    return view_numbers((double[]){p.display.object_id,p.face_id,p.display.kind,p.feature_id,p.display.triangle,
                 p.display.world[0],p.display.world[1],p.display.world[2],p.display.pixel_distance},9);
}

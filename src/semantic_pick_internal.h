/* 表示三角形に文書側IDを紐付ける。rendererはBRepの意味を推測しない。 */
bool eng3d_mesh_semantics(ENG_3D* ctx,ENG_3D_MeshID id,const uint32_t* face,uint32_t nf,
                           const uint32_t* edge,uint32_t ne,const uint32_t* vertex,uint32_t nv) {
    Mesh3D* m=find_mesh(ctx,id);
    if(!m||!m->display_vertices)return false;
    if(!nf&&!ne&&!nv){mesh_semantics_clear(ctx,m);++ctx->geometry_epoch;return true;}
    if(!face||!edge||!vertex||nf!=(uint32_t)m->index_count/3||ne!=(uint32_t)m->index_count||nv!=(uint32_t)m->vertex_count)return false;
    size_t bytes=(size_t)(nf+ne+nv)*sizeof(uint32_t);
    if(bytes>DISPLAY_MEMORY_LIMIT-ctx->dynamic_bytes+m->semantic_bytes)return false;
    uint32_t* cf=malloc((size_t)nf*4),*ce=malloc((size_t)ne*4),*cv=malloc((size_t)nv*4);
    if(!cf||!ce||!cv){free(cf);free(ce);free(cv);return false;}
    memcpy(cf,face,(size_t)nf*4);memcpy(ce,edge,(size_t)ne*4);memcpy(cv,vertex,(size_t)nv*4);
    mesh_semantics_clear(ctx,m);m->semantic_faces=cf;m->semantic_edges=ce;m->semantic_vertices=cv;
    ctx->dynamic_bytes+=bytes;m->semantic_bytes=bytes;++ctx->geometry_epoch;return true;
}
bool eng3d_view_semantic_pick(ENG_3D* ctx,int x,int y,double tol,ENG_3D_SemanticPick* out) {
    ENG_3D_ViewFeature f;
    if(!out||!view_feature_impl(ctx,x,y,tol,true,&f))return false;
    Mesh3D* m=NULL;ViewportTarget* t=active_target(ctx);
    for(uint32_t i=0;i<t->last_count;++i)if(t->last[i].object_id==f.object_id){m=find_mesh(ctx,t->last[i].mesh_id);break;}
    if(!m||!m->semantic_faces)return false;
    uint32_t face=m->semantic_faces[f.triangle],feature=face;
    if(f.kind==1)feature=m->semantic_edges[f.triangle*3+f.vertex_a];
    if(f.kind==2)feature=m->semantic_vertices[m->display_indices[f.triangle*3+f.vertex_a]];
    *out=(ENG_3D_SemanticPick){f,face,feature};return true;
}

/* Simple bounded BVH. Leaf overflow under the node budget only affects speed,
 * never excludes triangles. Rebuilt lazily after vertex/index edits. */
static float pick_triangle_center(const Mesh3D* m,uint32_t tri,int axis) {
    const uint32_t* i=m->display_indices+tri*3;
    return (float)(((double)m->display_vertices[i[0]].pos[axis]+m->display_vertices[i[1]].pos[axis]+
                    m->display_vertices[i[2]].pos[axis])/3);
}
static uint32_t pick_bvh_node(Mesh3D* m,uint32_t first,uint32_t count,int depth) {
    uint32_t index=m->pick_node_count++;
    PickBVHNode* node=m->pick_nodes+index;node->first=first;node->count=count;
    for(int k=0;k<3;++k){node->min[k]=FLT_MAX;node->max[k]=-FLT_MAX;}
    float lower[3]={FLT_MAX,FLT_MAX,FLT_MAX},upper[3]={-FLT_MAX,-FLT_MAX,-FLT_MAX};
    for(uint32_t i=first;i<first+count;++i){
        uint32_t tri=m->pick_order[i];
        for(int k=0;k<3;++k){
            for(int j=0;j<3;++j) {
                float p=m->display_vertices[m->display_indices[tri*3+j]].pos[k];
                if(p<node->min[k])node->min[k]=p;if(p>node->max[k])node->max[k]=p;
            }
            float center=pick_triangle_center(m,tri,k);
            if(center<lower[k])lower[k]=center;if(center>upper[k])upper[k]=center;
        }
    }
    if(count<=8||depth==30||m->pick_node_count+2>=m->pick_capacity)return index;
    int axis=0;for(int k=1;k<3;++k)if(upper[k]-lower[k]>upper[axis]-lower[axis])axis=k;
    if(upper[axis]==lower[axis])return index;
    float mid=(float)(((double)lower[axis]+upper[axis])*.5);
    uint32_t a=first,b=first+count;
    while(a<b) {
        if(pick_triangle_center(m,m->pick_order[a],axis)<mid)++a;
        else {uint32_t swap=m->pick_order[a];m->pick_order[a]=m->pick_order[--b];m->pick_order[b]=swap;}
    }
    if(a==first||a==first+count)a=first+count/2;
    /* Reserve right sibling before recursion: allocation never runs past capacity. */
    if(m->pick_node_count+2>m->pick_capacity)return index;
    uint32_t saved_capacity=m->pick_capacity;
    --m->pick_capacity;
    node->left=pick_bvh_node(m,first,a-first,depth+1);
    m->pick_capacity=saved_capacity;
    node->right=pick_bvh_node(m,a,first+count-a,depth+1);
    node->count=0;return index;
}
static bool pick_bvh_prepare(ENG_3D* ctx,Mesh3D* m) {
    if(m->pick_nodes)return true;
    uint32_t n=(uint32_t)m->index_count/3;if(!n)return false;
    uint32_t capacity=4*((n+7)/8)+1; /* balanced leaf8の約2倍。過不足はleaf化で調整。 */
    size_t bytes=(size_t)n*sizeof(uint32_t)+(size_t)capacity*sizeof(PickBVHNode);
    if(bytes>DISPLAY_MEMORY_LIMIT-ctx->dynamic_bytes)return false;
    uint32_t* order=malloc((size_t)n*sizeof(*order));PickBVHNode* nodes=calloc(capacity,sizeof(*nodes));
    if(!order||!nodes){free(order);free(nodes);return false;}
    for(uint32_t i=0;i<n;++i)order[i]=i;
    m->pick_order=order;m->pick_nodes=nodes;m->pick_capacity=capacity;m->pick_bytes=bytes;
    ctx->dynamic_bytes+=bytes;pick_bvh_node(m,0,n,0);return true;
}
bool eng3d_mesh_prepare_pick(ENG_3D* ctx,ENG_3D_MeshID id) {
    Mesh3D* m=find_mesh(ctx,id);return m&&m->display_vertices&&pick_bvh_prepare(ctx,m);
}
static bool cycle_ray_box(const double o[3],const double d[3],const float lo[3],const float hi[3],double maximum) {
    double tmin=0,tmax=maximum;
    for(int k=0;k<3;++k) {
        if(fabs(d[k])<1e-20){if(o[k]<lo[k]||o[k]>hi[k])return false;continue;}
        double a=(lo[k]-o[k])/d[k],b=(hi[k]-o[k])/d[k];if(a>b){double temp=a;a=b;b=temp;}
        tmin=fmax(tmin,a);tmax=fmin(tmax,b);if(tmin>tmax)return false;
    }
    return true;
}
static bool cycle_triangle(const Mesh3D* m,uint32_t tri,const double o[3],const double d[3],
                            double maximum,bool backfaces,double* t) {
    const uint32_t* ix=m->display_indices+tri*3;
    const float* a=m->display_vertices[ix[0]].pos,*b=m->display_vertices[ix[1]].pos,*c=m->display_vertices[ix[2]].pos;
    double e1[3],e2[3],s[3],p[3],q[3];
    for(int k=0;k<3;++k){e1[k]=(double)b[k]-a[k];e2[k]=(double)c[k]-a[k];s[k]=o[k]-a[k];}
    display_cross(p,d,e2);double det=display_dot(e1,p);
    double eps=32*DBL_EPSILON*sqrt(display_dot(e1,e1)*display_dot(e2,e2)*display_dot(d,d));
    if(fabs(det)<=eps||(!backfaces&&det<0))return false;
    double u=display_dot(s,p)/det;if(u<0||u>1)return false;
    display_cross(q,s,e1);double v=display_dot(d,q)/det;
    if(v<0||u+v>1)return false;
    double hit=display_dot(e2,q)/det;if(hit<0||hit>maximum||!isfinite(hit))return false;
    *t=hit;return true;
}
static bool cycle_ndc(const ViewportTarget* t,int x,int y,double z,double point[3]) {
    double ndc[4]={2*(x+.5)/t->width-1,1-2*(y+.5)/t->height,z,1},q[4]={0};
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)q[r]+=t->inverse_vp[c*4+r]*ndc[c];
    if(!isfinite(q[3])||fabs(q[3])<1e-20)return false;
    for(int r=0;r<3;++r){point[r]=q[r]/q[3];if(!isfinite(point[r]))return false;}return true;
}
static int cycle_compare(const void* a,const void* b) {
    const ENG_3D_CycleHit* x=a,*y=b;
    if(x->distance<y->distance)return -1;if(x->distance>y->distance)return 1;
    if(x->object_id!=y->object_id)return x->object_id<y->object_id?-1:1;
    return (x->triangle>y->triangle)-(x->triangle<y->triangle);
}
static void cycle_add(ENG_3D_CycleHit* out,uint32_t* n,uint32_t cap,bool* overflow,ENG_3D_CycleHit h) {
    /* 同一BRep面を複数の表示三角形が重ねてヒットした場合も、1候補。0タグはtri単位。 */
    for(uint32_t i=0;i<*n;++i)if(out[i].object_id==h.object_id&&
        ((h.face_id&&out[i].face_id==h.face_id)||(!h.face_id&&out[i].triangle==h.triangle))) {
        if(cycle_compare(&h,out+i)<0)out[i]=h;return;
    }
    if(*n<cap){out[(*n)++]=h;return;}
    *overflow=true;
    uint32_t farthest=0;for(uint32_t i=1;i<*n;++i)if(cycle_compare(out+i,out+farthest)>0)farthest=i;
    if(cycle_compare(&h,out+farthest)<0)out[farthest]=h;
}
int eng3d_view_cycle(ENG_3D* ctx,int x,int y,bool include_backfaces,ENG_3D_CycleHit* out,uint32_t cap,bool* overflow) {
    if(!ctx||!out||!overflow||!cap||cap>256)return -1;
    ViewportTarget* t=active_target(ctx);
    if(!t->valid||t->geometry_epoch!=ctx->geometry_epoch||x<0||y<0||x>=t->width||y>=t->height)return -1;
    double origin[3],farPoint[3],direction[3];if(!cycle_ndc(t,x,y,-1,origin)||!cycle_ndc(t,x,y,1,farPoint))return -1;
    for(int k=0;k<3;++k)direction[k]=farPoint[k]-origin[k];
    double max=sqrt(display_dot(direction,direction));if(!(max>0)||!isfinite(max))return -1;
    for(int k=0;k<3;++k)direction[k]/=max;
    ENG_3D_CycleHit candidates[256];uint32_t n=0;bool truncated=false;uint64_t work=0;
    for(uint32_t i=0;i<t->last_count;++i){
        const ENG_3D_ViewInstance* v=t->last+i;Mesh3D* m=find_mesh(ctx,v->mesh_id);
        if(!m)return -1;
        double inv[16];if(!view_inverse(v->model,inv))return -1;
        double o[3]={0},d[3]={0};
        for(int r=0;r<3;++r){
            o[r]=inv[12+r];
            for(int k=0;k<3;++k){o[r]+=inv[k*4+r]*origin[k];d[r]+=inv[k*4+r]*direction[k];}
        }
        if(!cycle_ray_box(o,d,m->bounds.min,m->bounds.max,max))continue;
        if(!m->display_vertices||!pick_bvh_prepare(ctx,m))return -1; /* 未保持CPU幾何は黙って無視しない */
        uint32_t stack[64]={0},depth=1;
        while(depth){
            if(++work>2000000u)return -1; /* 最悪の重なりでも有限の探索量 */
            PickBVHNode* node=&m->pick_nodes[stack[--depth]];
            if(!cycle_ray_box(o,d,node->min,node->max,max))continue;
            if(!node->count){stack[depth++]=node->right;stack[depth++]=node->left;continue;}
            for(uint32_t j=0;j<node->count;++j) {
                if(++work>2000000u)return -1;
                uint32_t tri=m->pick_order[node->first+j];double distance;
                if(!cycle_triangle(m,tri,o,d,max,include_backfaces,&distance))continue;
                ENG_3D_CycleHit h={.object_id=v->object_id,.triangle=tri,.face_id=m->semantic_faces?m->semantic_faces[tri]:0,.distance=distance};
                for(int k=0;k<3;++k)h.world[k]=origin[k]+distance*direction[k];
                const float* plane=t->options.clip_plane;
                if(t->options.clip_enabled&&plane[0]*h.world[0]+plane[1]*h.world[1]+plane[2]*h.world[2]+plane[3]<0)continue;
                cycle_add(candidates,&n,cap,&truncated,h);
            }
        }
    }
    qsort(candidates,n,sizeof(candidates[0]),cycle_compare);memcpy(out,candidates,n*sizeof(candidates[0]));
    *overflow=truncated;return (int)n;
}

bool eng3d_view_semantic_pick_frame(ENG_3D* ctx,uint32_t frame,int x,int y,double tol,
                                     ENG_3D_SemanticPick* out) {
    return frame && frame==eng3d_view_snapshot(ctx) && eng3d_view_semantic_pick(ctx,x,y,tol,out);
}

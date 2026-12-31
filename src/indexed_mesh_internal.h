/* eng_3d.c の内部モジュール。検証→GPU転送→CPUコピー更新の順序を守る。 */
#define DISPLAY_MEMORY_LIMIT (64u * 1024u * 1024u)  /* CPU側。GPU側にも同量必要 */

static void mesh_pick_clear(ENG_3D* ctx,Mesh3D* m) {
    free(m->pick_nodes);free(m->pick_order);m->pick_nodes=NULL;m->pick_order=NULL;
    ctx->dynamic_bytes-=m->pick_bytes;m->pick_bytes=0;m->pick_node_count=m->pick_capacity=0;
}
static void mesh_semantics_clear(ENG_3D* ctx,Mesh3D* m) {
    free(m->semantic_faces);free(m->semantic_edges);free(m->semantic_vertices);
    m->semantic_faces=m->semantic_edges=m->semantic_vertices=NULL;
    ctx->dynamic_bytes-=m->semantic_bytes;m->semantic_bytes=0;
}
static bool display_vertices_valid(const ENG_3D_DisplayVertex* vertices, uint32_t count) {
    if (!vertices || count == 0 || count > ENG_3D_MAX_DYNAMIC_VERTICES) return false;
    for (uint32_t i=0; i<count; ++i) {
        const ENG_3D_DisplayVertex* v=&vertices[i];
        double n2=0;
        for (int k=0; k<3; ++k) {
            if (!isfinite(v->pos[k]) || fabsf(v->pos[k]) > 1e9f ||
                !isfinite(v->normal[k]) || fabsf(v->normal[k]) > 1e9f) return false;
            n2 += (double)v->normal[k]*v->normal[k];
        }
        if (n2 < 1e-20) return false;
        for (int k=0;k<4;++k)
            if (!(v->rgba[k]>=0 && v->rgba[k]<=1)) return false; /* NaNも拒否 */
    }
    return true;
}

static bool display_indices_valid(const uint32_t* idx, uint32_t count, uint32_t vertices) {
    if (!idx || !count || count%3 || count>ENG_3D_MAX_DYNAMIC_INDICES) return false;
    for (uint32_t i=0;i<count;++i) if (idx[i]>=vertices) return false;
    return true;
}

static void display_bounds(Mesh3D* m) {
    for (int k=0; k<3; ++k)
        m->bounds.min[k]=m->bounds.max[k]=m->display_vertices[0].pos[k];
    for (int i=1;i<m->vertex_count;++i) for (int k=0;k<3;++k) {
        float x=m->display_vertices[i].pos[k];
        if (x<m->bounds.min[k]) m->bounds.min[k]=x;
        if (x>m->bounds.max[k]) m->bounds.max[k]=x;
    }
}

/* small meshは16bit。頂点数で固定し、後の部分更新が幅を変えないようにする。 */
static uint16_t* narrow_indices(const uint32_t* idx, uint32_t n) {
    uint16_t* packed=malloc(n*sizeof(*packed));
    if (packed) for (uint32_t i=0;i<n;++i) packed[i]=(uint16_t)idx[i];
    return packed;
}
bool eng3d_mesh_transfer(ENG_3D* ctx, ENG_3D_MeshID id, ENG_3D_MeshTransfer* out) {
    Mesh3D* m=find_mesh(ctx,id);
    if (!out || !m || !m->display_vertices) return false;
    *out=m->transfer; return true;
}
ENG_3D_MeshID eng3d_mesh_indexed(ENG_3D* ctx, const ENG_3D_DisplayVertex* verts,
                                   uint32_t nv, const uint32_t* idx, uint32_t ni) {
    if (!ctx || !display_vertices_valid(verts,nv) || !display_indices_valid(idx,ni,nv))
        return 0;
    const size_t vb=(size_t)nv*sizeof(*verts), ib=(size_t)ni*sizeof(*idx);
    const int slot=alloc_mesh_slot(ctx);
    if (slot<0 || vb+ib > DISPLAY_MEMORY_LIMIT-ctx->dynamic_bytes || glGetError()!=GL_NO_ERROR) return 0;

    /* 一時所有して、すべての確保・転送が成功した時にだけ公開する。 */
    Mesh3D candidate={0};
    uint16_t* packed=NULL;
    const unsigned width=(nv<=65536u)?2:4;
    if (width==2 && !(packed=narrow_indices(idx,ni))) return 0;
    candidate.display_vertices=malloc(vb);
    candidate.display_indices=malloc(ib);
    if (!candidate.display_vertices || !candidate.display_indices) goto fail;
    memcpy(candidate.display_vertices,verts,vb);
    memcpy(candidate.display_indices,idx,ib);
    glGenVertexArrays(1,&candidate.vao);
    glGenBuffers(1,&candidate.vbo); glGenBuffers(1,&candidate.ebo);
    if (!candidate.vao || !candidate.vbo || !candidate.ebo) goto fail;
    glBindVertexArray(candidate.vao);
    glBindBuffer(GL_ARRAY_BUFFER,candidate.vbo);
    glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)vb,verts,GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,candidate.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(ni*width),packed?(const void*)packed:idx,GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(*verts),(void*)offsetof(ENG_3D_DisplayVertex,pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(*verts),(void*)offsetof(ENG_3D_DisplayVertex,normal));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4,4,GL_FLOAT,GL_FALSE,sizeof(*verts),(void*)offsetof(ENG_3D_DisplayVertex,rgba));
    glBindVertexArray(0);
    if (glGetError()!=GL_NO_ERROR) goto fail;
    free(packed);
    candidate.transfer=(ENG_3D_MeshTransfer){width,vb+ni*width,vb+ni*width,2};
    mesh_default(&candidate);
    candidate.vertex_count=(int)nv;
    candidate.index_count=(int)ni;
    display_bounds(&candidate);
    ctx->meshes[slot]=candidate;
    ctx->dynamic_bytes+=vb+ib;
    return mesh_id_for(ctx,slot);
fail:
    free(packed);
    glDeleteVertexArrays(1,&candidate.vao);
    glDeleteBuffers(1,&candidate.vbo); glDeleteBuffers(1,&candidate.ebo);
    free(candidate.display_vertices); free(candidate.display_indices);
    return 0;
}

bool eng3d_mesh_update_vertices(ENG_3D* ctx, ENG_3D_MeshID id, uint32_t first,
                                const ENG_3D_DisplayVertex* verts, uint32_t n) {
    Mesh3D* m=find_mesh(ctx,id);
    if (!eng3d_context_active(ctx) || !m || !m->display_vertices || first>(uint32_t)m->vertex_count ||
        n>(uint32_t)m->vertex_count-first || !display_vertices_valid(verts,n) ||
        glGetError()!=GL_NO_ERROR) return false;
    const size_t size=(size_t)n*sizeof(*verts);
    glBindBuffer(GL_ARRAY_BUFFER,m->vbo);
    glBufferSubData(GL_ARRAY_BUFFER,(GLintptr)(first*sizeof(*verts)),(GLsizeiptr)size,verts);
    if (glGetError()!=GL_NO_ERROR) return false;
    m->transfer.uploaded_bytes+=size; ++m->transfer.upload_calls;
    /* 色だけの変更や内点移動では全頂点を読まない。境界が縮み得る時だけ再計算。 */
    bool may_shrink=false;
    for (uint32_t i=0;i<n;++i) for (int k=0;k<3;++k) {
        const float old=m->display_vertices[first+i].pos[k], next=verts[i].pos[k];
        if (next==old) continue;
        if ((old==m->bounds.min[k] && next>old) || (old==m->bounds.max[k] && next<old))
            may_shrink=true;
        if (next<m->bounds.min[k]) m->bounds.min[k]=next;
        if (next>m->bounds.max[k]) m->bounds.max[k]=next;
    }
    memcpy(m->display_vertices+first,verts,size); mesh_pick_clear(ctx,m); ++ctx->geometry_epoch;
    if (may_shrink) display_bounds(m);
    return true;
}

bool eng3d_mesh_update_triangles(ENG_3D* ctx, ENG_3D_MeshID id, uint32_t first,
                                 const uint32_t* idx, uint32_t n) {
    Mesh3D* m=find_mesh(ctx,id);
    if (!eng3d_context_active(ctx) || !m || !m->display_vertices || first>=(uint32_t)m->index_count/3 ||
        n>(uint32_t)m->index_count-first*3 || !display_indices_valid(idx,n,(uint32_t)m->vertex_count) ||
        glGetError()!=GL_NO_ERROR) return false;
    size_t offset=first*3, width=m->transfer.index_bytes, bytes=n*width;
    uint16_t* packed=NULL;
    if (width==2 && !(packed=narrow_indices(idx,n))) return false;
    glBindVertexArray(m->vao);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m->ebo);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,(GLintptr)(offset*width),(GLsizeiptr)bytes,
                    packed?(const void*)packed:idx);
    free(packed);
    glBindVertexArray(0);
    if (glGetError()!=GL_NO_ERROR) return false;
    m->transfer.uploaded_bytes+=bytes; ++m->transfer.upload_calls;
    memcpy(m->display_indices+offset,idx,n*sizeof(*idx)); mesh_pick_clear(ctx,m); mesh_semantics_clear(ctx,m); ++ctx->geometry_epoch;
    return true;
}

/* Möller–Trumbore、両面。方向を正規化して距離をモデルの長さ単位で返す。
 * 同じ距離なら先に格納された三角形を残す。退化面・ほぼ平行な交差は選ばない。 */
static void display_cross(double out[3], const double a[3], const double b[3]) {
    out[0]=a[1]*b[2]-a[2]*b[1]; out[1]=a[2]*b[0]-a[0]*b[2]; out[2]=a[0]*b[1]-a[1]*b[0];
}
static double display_dot(const double a[3], const double b[3]) {
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}
int eng3d_mesh_pick_local(ENG_3D* ctx, ENG_3D_MeshID id, const float o[3], const float direction[3],
                          double* distance) {
    Mesh3D* m=find_mesh(ctx,id);
    if (distance) *distance=0;
    if (!m || !m->display_vertices || !o || !direction) return -1;
    double d[3], closest=DBL_MAX;
    for (int k=0;k<3;++k) {
        if (!isfinite(o[k]) || !isfinite(direction[k])) return -1;
        d[k]=direction[k];
    }
    const double norm=sqrt(display_dot(d,d));
    if (!norm) return -1;
    for (int k=0;k<3;++k) d[k]/=norm;
    int hit=-1;
    for (int t=0;t<m->index_count;t+=3) {
        const uint32_t* ix=m->display_indices+t;
        const float* a=m->display_vertices[ix[0]].pos;
        const float* b=m->display_vertices[ix[1]].pos;
        const float* c=m->display_vertices[ix[2]].pos;
        double e1[3],e2[3],s[3],p[3],q[3];
        for (int k=0;k<3;++k) { e1[k]=(double)b[k]-a[k]; e2[k]=(double)c[k]-a[k]; s[k]=(double)o[k]-a[k]; }
        display_cross(p,d,e2);
        double det=display_dot(e1,p);
        if (fabs(det)<=16*DBL_EPSILON*sqrt(display_dot(e1,e1)*display_dot(e2,e2))) continue;
        double u=display_dot(s,p)/det;
        if (u<0 || u>1) continue;
        display_cross(q,s,e1);
        double v=display_dot(d,q)/det, depth=display_dot(e2,q)/det;
        if (v<0 || u+v>1 || depth<0 || depth>=closest) continue;
        closest=depth; hit=t/3;
    }
    if (hit>=0 && distance) *distance=closest;
    return hit;
}

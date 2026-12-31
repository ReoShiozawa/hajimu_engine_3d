/* 描画上の閉凸多面体section cap。CADの曲面やnon-manifold, 穴, 凹は推測で埋めない。 */
#define CAP_MAX_VERTICES 4096u
#define CAP_MAX_TRIANGLES 4096u
#define CAP_MAX_CONVEX_CHECKS 12000000u
typedef struct { double xyz[3]; uint32_t source; } CapVertex;
typedef struct { uint32_t a,b,face; int sign; } CapEdge;
typedef struct { double xyz[3],x,y; } CapPoint;
static int cap_vertex_cmp(const void* a,const void* b) {
    const CapVertex* x=a,*y=b;
    for(int k=0;k<3;++k)if(x->xyz[k]!=y->xyz[k])return x->xyz[k]<y->xyz[k]?-1:1;
    return 0;
}
static int cap_edge_cmp(const void* a,const void* b) {
    const CapEdge* x=a,*y=b;
    if(x->a!=y->a)return x->a<y->a?-1:1;
    return (x->b>y->b)-(x->b<y->b);
}
static int cap_point_cmp(const void* a,const void* b) {
    const CapPoint* x=a,*y=b;
    if(x->x!=y->x)return x->x<y->x?-1:1;
    return (x->y>y->y)-(x->y<y->y);
}
/* 面隣接の連結性を検査するunion-find。頂点だけで接する複数殻を拒否する。 */
static uint32_t cap_root(uint32_t* parent,uint32_t x) {
    while(parent[x]!=x){parent[x]=parent[parent[x]];x=parent[x];}
    return x;
}
static double cap_norm(const double v[3]) {return hypot(hypot(v[0],v[1]),v[2]);}
static double cap_orient(const CapPoint* a,const CapPoint* b,const CapPoint* c) {
    return (b->x-a->x)*(c->y-a->y)-(b->y-a->y)*(c->x-a->x);
}
static void cap_project(CapPoint* p,const double q[3],const double center[3],
                         const double u[3],const double v[3],const double normal[3],double offset) {
    /* 丸め由来の法線方向成分だけ補正して輪郭を正確なplaneへ投影 */
    double dist=display_dot(q,normal)+offset;
    double relative[3];
    for(int k=0;k<3;++k){p->xyz[k]=q[k]-normal[k]*dist;relative[k]=p->xyz[k]-center[k];}
    p->x=display_dot(relative,u);p->y=display_dot(relative,v);
}
ENG_3D_MeshID eng3d_mesh_section_cap(ENG_3D* ctx,ENG_3D_MeshID id,const double plane[4],
                                     const float rgba[4],ENG_3D_SectionStats* stats) {
    Mesh3D* mesh=find_mesh(ctx,id);
    if(!eng3d_context_active(ctx)||!mesh||!mesh->display_vertices||!plane||!rgba||!stats||
        !finite_range(rgba,4,0,1)||mesh->vertex_count<4||mesh->index_count<12||
        (uint32_t)mesh->vertex_count>CAP_MAX_VERTICES||(uint32_t)mesh->index_count/3>CAP_MAX_TRIANGLES)return 0;
    for(int k=0;k<4;++k)if(!isfinite(plane[k])||fabs(plane[k])>1e12)return 0;
    double norm=cap_norm(plane);
    if(!(norm>1e-15)||!isfinite(norm))return 0;
    double n[3]={plane[0]/norm,plane[1]/norm,plane[2]/norm},offset=plane[3]/norm;
    uint32_t nv=(uint32_t)mesh->vertex_count,ni=(uint32_t)mesh->index_count,nt=ni/3;
    /* 連続した完全一致位置のみweld（異なる属性のUV/法線シームに対応）。近似weldはしない。 */
    CapVertex* positions=malloc(nv*sizeof(*positions));
    uint32_t* remap=malloc(nv*sizeof(*remap)),*indices=malloc(ni*sizeof(*indices));
    uint32_t* parent=malloc(nt*sizeof(*parent));
    CapEdge* edges=malloc(ni*sizeof(*edges));
    CapPoint* points=malloc((ni+nv)*sizeof(*points));
    uint32_t* hull=malloc(2*(ni+nv)*sizeof(*hull));
    double* distances=malloc(nv*sizeof(*distances));
    uint8_t* used=calloc(nv,1);
    ENG_3D_DisplayVertex* cap_vertices=NULL;uint32_t* cap_indices=NULL;
    ENG_3D_MeshID result=0;ENG_3D_SectionStats value={0};
    if(!positions||!remap||!indices||!parent||!edges||!points||!hull||!distances||!used)goto done;
    for(uint32_t i=0;i<nv;++i){
        positions[i].source=i;
        for(int k=0;k<3;++k)positions[i].xyz[k]=mesh->display_vertices[i].pos[k];
    }
    qsort(positions,nv,sizeof(*positions),cap_vertex_cmp);
    uint32_t unique=0;
    for(uint32_t i=0;i<nv;++i){
        uint32_t source=positions[i].source;
        if(!unique||cap_vertex_cmp(positions+i,positions+unique-1)!=0)positions[unique++]=positions[i];
        remap[source]=unique-1;
    }
    if(unique<4||(uint64_t)unique*nt>CAP_MAX_CONVEX_CHECKS)goto done;
    double center[3]={0},lower[3]={DBL_MAX,DBL_MAX,DBL_MAX},upper[3]={-DBL_MAX,-DBL_MAX,-DBL_MAX};
    for(uint32_t i=0;i<unique;++i)for(int k=0;k<3;++k){
        double p=positions[i].xyz[k];center[k]+=p/unique;lower[k]=fmin(lower[k],p);upper[k]=fmax(upper[k],p);
    }
    double extent=0,maxabs=0;
    for(int k=0;k<3;++k){extent=fmax(extent,upper[k]-lower[k]);maxabs=fmax(maxabs,fmax(fabs(upper[k]),fabs(lower[k])));}
    if(!(extent>0))goto done;
    double eps=fmax(extent*1e-8,maxabs*1e-12);
    double bias=fmax(extent,maxabs)*8*FLT_EPSILON;
    if(bias>extent*.001)goto done; /* 浮動小数pointで安全な表示蓋を作れない */
    bool positive=false,negative=false;
    for(uint32_t i=0;i<unique;++i){
        distances[i]=display_dot(positions[i].xyz,n)+offset;
        if(distances[i]>eps)positive=true;if(distances[i]<-eps)negative=true;
    }
    if(!positive||!negative)goto done; /* 接するだけの面や外部plane */
    for(uint32_t i=0;i<ni;++i){indices[i]=remap[mesh->display_indices[i]];used[indices[i]]=1;}
    for(uint32_t i=0;i<unique;++i)if(!used[i])goto done;

    /* 各faceの向きは一貫し、全ての頂点がそのfaceの内側（凸）にあることを要求する。 */
    int orientation=0;
    for(uint32_t i=0;i<ni;i+=3){
        uint32_t* tri=indices+i;
        if(tri[0]==tri[1]||tri[1]==tri[2]||tri[2]==tri[0])goto done;
        const double* a=positions[tri[0]].xyz,*b=positions[tri[1]].xyz,*c=positions[tri[2]].xyz;
        double e1[3],e2[3],pc[3],normal[3];
        for(int k=0;k<3;++k){e1[k]=b[k]-a[k];e2[k]=c[k]-a[k];pc[k]=center[k]-a[k];}
        display_cross(normal,e1,e2);double len=cap_norm(normal);
        if(!(len>eps*eps))goto done;
        for(int k=0;k<3;++k)normal[k]/=len;
        double side=display_dot(normal,pc);
        if(fabs(side)<=eps)goto done; /* flat/zero volume */
        int sign=side<0?1:-1;
        if(orientation&&orientation!=sign)goto done;orientation=sign;
        for(uint32_t j=0;j<unique;++j) {
            double delta[3];for(int k=0;k<3;++k)delta[k]=positions[j].xyz[k]-a[k];
            if(sign*display_dot(delta,normal)>eps)goto done;
        }
        for(int k=0;k<3;++k){
            uint32_t x=tri[k],y=tri[(k+1)%3];
            edges[i+k]=(CapEdge){x<y?x:y,x<y?y:x,i/3,x<y?1:-1};
        }
    }
    qsort(edges,ni,sizeof(*edges),cap_edge_cmp);
    /* 閉じた凸殻は球面と同相で、V-E+F=2。稜線で面同士が全連結であることも確認。 */
    if(ni%2||unique+nt!=ni/2+2)goto done;
    for(uint32_t i=0;i<nt;++i)parent[i]=i;
    for(uint32_t i=0;i<ni;i+=2){
        if(cap_edge_cmp(edges+i,edges+i+1)!=0||edges[i].sign==edges[i+1].sign||
            (i+2<ni&&cap_edge_cmp(edges+i,edges+i+2)==0))goto done;
        parent[cap_root(parent,edges[i].face)]=cap_root(parent,edges[i+1].face);
    }
    uint32_t component=cap_root(parent,0);
    for(uint32_t i=1;i<nt;++i)if(cap_root(parent,i)!=component)goto done;

    /* plane上の点と全閉稜線の交点。凸包で三角化に由来する直線上の中間点を除く。
     * u×v=-n とし、CCWの蓋は除去側（外向き）を向く。 */
    double outnormal[3]={-n[0],-n[1],-n[2]},hint[3]={0,1,0},u[3],v[3];
    if(fabs(n[1])>.8){hint[0]=1;hint[1]=0;}
    display_cross(u,hint,outnormal);double un=cap_norm(u);
    for(int k=0;k<3;++k)u[k]/=un;display_cross(v,outnormal,u);
    uint32_t count=0;
    for(uint32_t i=0;i<unique;++i)if(fabs(distances[i])<=eps)cap_project(points+count++,positions[i].xyz,center,u,v,n,offset);
    for(uint32_t i=0;i<ni;i+=2) {
        uint32_t a=edges[i].a,b=edges[i].b;double da=distances[a],db=distances[b];
        if((da>eps&&db<-eps)||(db>eps&&da<-eps)){
            double t=da/(da-db),q[3];for(int k=0;k<3;++k)q[k]=positions[a].xyz[k]+t*(positions[b].xyz[k]-positions[a].xyz[k]);
            cap_project(points+count++,q,center,u,v,n,offset);
        }
    }
    if(count<3)goto done;
    qsort(points,count,sizeof(*points),cap_point_cmp);
    uint32_t k=0;double area_eps=eps*extent;
    for(uint32_t i=0;i<count;++i){
        while(k>=2&&cap_orient(points+hull[k-2],points+hull[k-1],points+i)<=area_eps)--k;
        hull[k++]=i;
    }
    uint32_t lower_count=k;
    for(uint32_t i=count-1;i>0;--i){
        uint32_t j=i-1;
        while(k>lower_count&&cap_orient(points+hull[k-2],points+hull[k-1],points+j)<=area_eps)--k;
        hull[k++]=j;
    }
    --k;
    if(k<3)goto done;
    cap_vertices=malloc(k*sizeof(*cap_vertices));cap_indices=malloc((k-2)*3*sizeof(*cap_indices));
    if(!cap_vertices||!cap_indices)goto done;
    double area=0,perimeter=0;
    for(uint32_t i=0;i<k;++i){
        CapPoint* p=points+hull[i],*q=points+hull[(i+1)%k];
        area+=p->x*q->y-p->y*q->x;perimeter+=hypot(p->x-q->x,p->y-q->y);
        for(int d=0;d<3;++d){cap_vertices[i].pos[d]=(float)(p->xyz[d]+n[d]*bias);cap_vertices[i].normal[d]=(float)outnormal[d];}
        memcpy(cap_vertices[i].rgba,rgba,4*sizeof(float));
    }
    area*=.5;
    if(!(area>area_eps)||!isfinite(perimeter))goto done;
    for(uint32_t i=0;i<k-2;++i){cap_indices[i*3]=0;cap_indices[i*3+1]=i+1;cap_indices[i*3+2]=i+2;}
    result=eng3d_mesh_indexed(ctx,cap_vertices,k,cap_indices,3*(k-2));
    if(result){value=(ENG_3D_SectionStats){k,area,perimeter,bias};*stats=value;}
done:
    free(positions);free(remap);free(indices);free(parent);free(edges);free(points);free(hull);free(distances);free(used);
    free(cap_vertices);free(cap_indices);return result;
}

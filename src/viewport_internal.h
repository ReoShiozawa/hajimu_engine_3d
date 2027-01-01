/* 独立の描画パス。通常の描画ループに副作用を残さず、同じメッシュをインスタンスで描く。 */
static bool view_context(ENG_3D* ctx) {return eng3d_context_active(ctx);}
static bool finite_range(const float* v,size_t n,float lo,float hi) {
    for (size_t i=0;i<n;++i) if (!(v[i]>=lo && v[i]<=hi)) return false;
    return true;
}
static bool texture_ref(ENG_3D* ctx,int id) {
    return id==0 || (id>0 && id<=ENG_3D_MAX_TEXTURES && ctx->tex_used[id-1]);
}
bool eng3d_mesh_surface(ENG_3D* ctx,ENG_3D_MeshID id,uint32_t first,
                        const ENG_3D_SurfaceVertex* v,uint32_t n) {
    Mesh3D* m=find_mesh(ctx,id);
    if (!view_context(ctx) || !m || !m->display_vertices || !v || !n ||
        first>(uint32_t)m->vertex_count || n>(uint32_t)m->vertex_count-first) return false;
    for (uint32_t i=0;i<n;++i) {
        const float* t=v[i].tangent;
        if (!finite_range(v[i].uv,2,-1e6f,1e6f) || !finite_range(t,3,-1e6f,1e6f) ||
            (t[3]!=1 && t[3]!=-1) || v3_dot(t,t)<1e-15f) return false;
        const float* normal=m->display_vertices[first+i].normal;
        float cross[3]; v3_cross(cross,normal,t);
        if (v3_dot(cross,cross)<1e-15f) return false;
    }
    const size_t bytes=(size_t)n*sizeof(*v);
    if ((!m->surface_vbo && (first || n!=(uint32_t)m->vertex_count ||
          bytes>DISPLAY_MEMORY_LIMIT-ctx->dynamic_bytes)) || glGetError()!=GL_NO_ERROR) return false;
    GLint vao,buffer; glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&buffer);
    bool fresh=!m->surface_vbo; GLuint vbo=m->surface_vbo;
    if (fresh) glGenBuffers(1,&vbo);
    glBindVertexArray(m->vao); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    if (fresh) {
        glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)bytes,v,GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(*v),(void*)offsetof(ENG_3D_SurfaceVertex,uv));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3,4,GL_FLOAT,GL_FALSE,sizeof(*v),(void*)offsetof(ENG_3D_SurfaceVertex,tangent));
    } else glBufferSubData(GL_ARRAY_BUFFER,(GLintptr)(first*sizeof(*v)),(GLsizeiptr)bytes,v);
    GLenum err=glGetError();
    glBindVertexArray((GLuint)vao); glBindBuffer(GL_ARRAY_BUFFER,(GLuint)buffer);
    if (!vbo || err!=GL_NO_ERROR) { if (fresh) glDeleteBuffers(1,&vbo); return false; }
    if (fresh) { m->surface_vbo=vbo; ctx->dynamic_bytes+=bytes; m->transfer.resident_bytes+=bytes; }
    m->transfer.uploaded_bytes+=bytes; ++m->transfer.upload_calls;
    return true;
}
bool eng3d_mesh_materials(ENG_3D* ctx,ENG_3D_MeshID id,const ENG_3D_SurfaceGroup* g,uint32_t n) {
    Mesh3D* m=find_mesh(ctx,id);
    if (!m || n>1024 || (n && !g)) return false;
    uint32_t next=0, triangles=(uint32_t)m->index_count/3;
    size_t old=m->group_count*sizeof(*g), bytes=n*sizeof(*g);
    if (bytes>DISPLAY_MEMORY_LIMIT-ctx->dynamic_bytes+old) return false;
    for (uint32_t i=0;i<n;++i) {
        if (g[i].first_triangle!=next || g[i].count==0 || g[i].count>triangles-next ||
            !finite_range(g[i].rgba,4,0,1) || !finite_range(&g[i].metallic,1,0,1) ||
            !finite_range(&g[i].roughness,1,.045f,1) || !finite_range(g[i].emissive,3,0,10) ||
            !texture_ref(ctx,g[i].albedo) || !texture_ref(ctx,g[i].normal_map) ||
            ((g[i].albedo||g[i].normal_map) && m->display_vertices && !m->surface_vbo)) return false;
        next+=g[i].count;
    }
    if (n && next!=triangles) return false;
    ENG_3D_SurfaceGroup* copy=n?malloc(bytes):NULL;
    if (n && !copy) return false;
    if (n) memcpy(copy,g,bytes);
    free(m->groups); m->groups=copy; m->group_count=n;
    ctx->dynamic_bytes=ctx->dynamic_bytes-old+bytes;
    return true;
}

/* 状態を触る範囲を限定し、描画/転送後に元の値へ戻す。 */
static const GLenum view_caps[]={GL_BLEND,GL_DEPTH_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,GL_STENCIL_TEST,
                                GL_DITHER,GL_FRAMEBUFFER_SRGB,GL_RASTERIZER_DISCARD,GL_POLYGON_OFFSET_FILL,
                                GL_POLYGON_OFFSET_LINE,GL_COLOR_LOGIC_OP,GL_DEPTH_CLAMP,GL_PRIMITIVE_RESTART,
                                GL_CLIP_DISTANCE0,GL_CLIP_DISTANCE1,GL_CLIP_DISTANCE2,GL_CLIP_DISTANCE3,
                                GL_CLIP_DISTANCE4,GL_CLIP_DISTANCE5,GL_CLIP_DISTANCE6,GL_CLIP_DISTANCE7};
typedef struct {
    GLint draw_fbo,read_fbo,viewport[4],prog,vao,array,renderbuffer,active,tex[2],sampler[2];
    GLint pack,unpack,pack_align,pack_row,pack_x,pack_y,pack_swap,depth_func,front,cull,polygon[2];
    GLboolean caps[sizeof(view_caps)/sizeof(view_caps[0])],depth_mask,color_mask[2][4],blend[2];
    GLdouble depth_range[2];
    GLfloat line_width;
    GLint blend_src_rgb,blend_dst_rgb,blend_src_alpha,blend_dst_alpha,blend_eq_rgb,blend_eq_alpha;
} ViewGLState;
static void view_save(ViewGLState* s) {
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&s->draw_fbo); glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&s->read_fbo);
    glGetIntegerv(GL_VIEWPORT,s->viewport); glGetIntegerv(GL_CURRENT_PROGRAM,&s->prog);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&s->vao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&s->array);
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&s->renderbuffer); glGetIntegerv(GL_ACTIVE_TEXTURE,&s->active);
    for (int i=0;i<2;++i) { glActiveTexture(GL_TEXTURE0+i); glGetIntegerv(GL_TEXTURE_BINDING_2D,&s->tex[i]); glGetIntegerv(GL_SAMPLER_BINDING,&s->sampler[i]); }
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&s->pack); glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&s->unpack);
    glGetIntegerv(GL_PACK_ALIGNMENT,&s->pack_align); glGetIntegerv(GL_PACK_ROW_LENGTH,&s->pack_row);
    glGetIntegerv(GL_PACK_SKIP_PIXELS,&s->pack_x); glGetIntegerv(GL_PACK_SKIP_ROWS,&s->pack_y); glGetIntegerv(GL_PACK_SWAP_BYTES,&s->pack_swap);
    glGetIntegerv(GL_DEPTH_FUNC,&s->depth_func); glGetIntegerv(GL_FRONT_FACE,&s->front);
    glGetIntegerv(GL_CULL_FACE_MODE,&s->cull); glGetIntegerv(GL_POLYGON_MODE,s->polygon);
    glGetBooleanv(GL_DEPTH_WRITEMASK,&s->depth_mask);
    for(int i=0;i<2;++i) { glGetBooleani_v(GL_COLOR_WRITEMASK,i,s->color_mask[i]); s->blend[i]=glIsEnabledi(GL_BLEND,i); }
    glGetDoublev(GL_DEPTH_RANGE,s->depth_range); glGetFloatv(GL_LINE_WIDTH,&s->line_width);
    glGetIntegerv(GL_BLEND_SRC_RGB,&s->blend_src_rgb); glGetIntegerv(GL_BLEND_DST_RGB,&s->blend_dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA,&s->blend_src_alpha); glGetIntegerv(GL_BLEND_DST_ALPHA,&s->blend_dst_alpha);
    glGetIntegerv(GL_BLEND_EQUATION_RGB,&s->blend_eq_rgb); glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&s->blend_eq_alpha);
    for (size_t i=0;i<sizeof(view_caps)/sizeof(view_caps[0]);++i) s->caps[i]=glIsEnabled(view_caps[i]);
}
static void view_restore(const ViewGLState* s) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)s->draw_fbo); glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)s->read_fbo);
    glViewport(s->viewport[0],s->viewport[1],s->viewport[2],s->viewport[3]); glUseProgram((GLuint)s->prog);
    glBindVertexArray((GLuint)s->vao); glBindBuffer(GL_ARRAY_BUFFER,(GLuint)s->array);
    glBindRenderbuffer(GL_RENDERBUFFER,(GLuint)s->renderbuffer);
    for (int i=0;i<2;++i) { glActiveTexture(GL_TEXTURE0+i); glBindTexture(GL_TEXTURE_2D,(GLuint)s->tex[i]); glBindSampler(i,(GLuint)s->sampler[i]); }
    glActiveTexture((GLenum)s->active);
    glBindBuffer(GL_PIXEL_PACK_BUFFER,(GLuint)s->pack); glBindBuffer(GL_PIXEL_UNPACK_BUFFER,(GLuint)s->unpack);
    glPixelStorei(GL_PACK_ALIGNMENT,s->pack_align); glPixelStorei(GL_PACK_ROW_LENGTH,s->pack_row);
    glPixelStorei(GL_PACK_SKIP_PIXELS,s->pack_x); glPixelStorei(GL_PACK_SKIP_ROWS,s->pack_y); glPixelStorei(GL_PACK_SWAP_BYTES,s->pack_swap);
    glDepthFunc((GLenum)s->depth_func); glFrontFace((GLenum)s->front); glCullFace((GLenum)s->cull);
    glPolygonMode(GL_FRONT_AND_BACK,(GLenum)s->polygon[0]); glDepthMask(s->depth_mask);
    glDepthRange(s->depth_range[0],s->depth_range[1]); glLineWidth(s->line_width);
    for (size_t i=0;i<sizeof(view_caps)/sizeof(view_caps[0]);++i)
        if (view_caps[i]!=GL_BLEND) { if (s->caps[i]) glEnable(view_caps[i]); else glDisable(view_caps[i]); }
    for(int i=0;i<2;++i) {
        glColorMaski(i,s->color_mask[i][0],s->color_mask[i][1],s->color_mask[i][2],s->color_mask[i][3]);
        if(s->blend[i]) glEnablei(GL_BLEND,i); else glDisablei(GL_BLEND,i);
    }
}
static const char* VIEW_VERT=
"#version 330 core\n"
"layout(location=0) in vec3 p; layout(location=1) in vec3 normal;"
"layout(location=2) in vec2 uv; layout(location=3) in vec4 tangent; layout(location=4) in vec4 vertColor;"
"layout(location=5) in mat4 model; layout(location=9) in vec4 tint; layout(location=10) in float objectId;"
"uniform mat4 vp; uniform int vertexColor,hasTangent;"
"out vec3 world,n,t; out vec2 texcoord; out vec4 color; out float signT; flat out uint obj;"
"void main(){vec4 w=model*vec4(p,1); world=w.xyz; gl_Position=vp*w;"
"mat3 m=mat3(model); n=normalize(transpose(inverse(m))*normal);"
"t=hasTangent!=0? normalize(m*tangent.xyz):cross(n,abs(n.y)<.9?vec3(0,1,0):vec3(1,0,0));"
"signT=hasTangent!=0?tangent.w*sign(determinant(m)):1.; texcoord=uv;"
"color=(vertexColor!=0?vertColor:vec4(1))*tint; obj=uint(objectId);}";
static const char* VIEW_FRAG=
"#version 330 core\n"
"in vec3 world,n,t; in vec2 texcoord; in vec4 color; in float signT; flat in uint obj;"
"layout(location=0) out vec4 rgba; layout(location=1) out uvec2 ids;"
"uniform vec4 base,plane; uniform vec3 lightDir,lightColor,ambientColor,eye,emitColor;"
"uniform float roughness,metallic; uniform int clipping,mode,ortho,firstTriangle,triangleCount,albedoOn,normalOn; uniform vec3 eyeDirection;"
"uniform sampler2D albedoTex,normalTex;"
"void main(){ if(clipping!=0 && dot(plane,vec4(world,1))<0) discard;"
"vec4 c=color*base; if(albedoOn!=0){vec4 tex=texture(albedoTex,texcoord); c*=vec4(pow(tex.rgb,vec3(2.2)),tex.a);}"
"if(c.a<.005)discard; vec3 result=c.rgb;"
"if(mode==0){vec3 N=normalize(n); if(!gl_FrontFacing) N=-N;"
"if(normalOn!=0){vec3 tangentPlane=t-dot(N,t)*N; vec3 T=dot(tangentPlane,tangentPlane)>1e-10?normalize(tangentPlane):normalize(cross(N,abs(N.y)<.9?vec3(0,1,0):vec3(1,0,0))); vec3 B=signT*cross(N,T); N=normalize(mat3(T,B,N)*(texture(normalTex,texcoord).xyz*2.-1.));}"
"vec3 L=normalize(-lightDir),V=normalize(ortho!=0?eyeDirection:eye-world); vec3 H=normalize(L+V);"
"float nl=max(dot(N,L),0.),nv=max(dot(N,V),.0001),nh=max(dot(N,H),0.),vh=max(dot(V,H),0.);"
"float a2=pow(roughness,4.); float D=a2/(3.14159265*pow(nh*nh*(a2-1.)+1.,2.));"
"float k=pow(roughness+1.,2.)/8.; float G=(nl/(nl*(1.-k)+k))*(nv/(nv*(1.-k)+k));"
"vec3 F0=mix(vec3(.04),c.rgb,metallic), F=F0+(1.-F0)*pow(1.-vh,5.);"
"vec3 diffuse=(1.-F)*(1.-metallic)*c.rgb/3.14159265, spec=D*G*F/max(4.*nl*nv,.0001);"
"result=c.rgb*ambientColor*(1.-.75*metallic)+nl*lightColor*(diffuse+spec)+emitColor;"
"result=pow(max(result,vec3(0))/(1.+max(result,vec3(0))),vec3(1./2.2));}"
"if(mode==4) result=vec3(.88); if(mode==5) result=vec3(.09);"
"float a=mode==3?c.a*.28:c.a; rgba=mode==3?vec4(result*a,a):vec4(result,a);"
"ids=uvec2(obj,uint(gl_PrimitiveID%triangleCount+firstTriangle+1));}";

static void view_delete_images(ViewportTarget* t) {
    glDeleteFramebuffers(1,&t->fbo); glDeleteTextures(1,&t->color);
    glDeleteTextures(1,&t->ids); glDeleteRenderbuffers(1,&t->depth);
    t->fbo=t->color=t->ids=t->depth=0; t->width=t->height=0; t->valid=false;
}
static void view_free_target(ViewportTarget* t) {
    view_delete_images(t);
    glDeleteProgram(t->program); glDeleteBuffers(1,&t->instances); glDeleteTextures(1,&t->blank);
    free(t->last); memset(t,0,sizeof(*t));
}
void eng3d_view_release(ENG_3D* ctx) {
    if (view_context(ctx)) view_free_target(active_target(ctx));
}
/* ビューIDと描画世代の再使用を防ぐ。32bitなので言語側のdoubleでも正確。 */
static uint32_t view_ticket(void) {
    static _Atomic uint32_t next=1;
    uint32_t n=atomic_load_explicit(&next,memory_order_relaxed);
    while (n!=UINT32_MAX) {
        if (atomic_compare_exchange_weak_explicit(&next,&n,n+1,memory_order_relaxed,memory_order_relaxed))
            return n;
    }
    return 0;
}
static void view_camera_read(ENG_3D* ctx, ENG_3D_ViewCamera* c) {
    memcpy(c->eye,ctx->cam_pos,sizeof(c->eye));
    memcpy(c->target,ctx->cam_target,sizeof(c->target));
    c->fov=ctx->fov; c->near_z=ctx->near_z; c->far_z=ctx->far_z; c->ortho_height=ctx->ortho_height;
}
static void view_camera_write(ENG_3D* ctx, const ENG_3D_ViewCamera* c) {
    memcpy(ctx->cam_pos,c->eye,sizeof(c->eye));
    memcpy(ctx->cam_target,c->target,sizeof(c->target));
    ctx->fov=c->fov; ctx->near_z=c->near_z; ctx->far_z=c->far_z; ctx->ortho_height=c->ortho_height;
}
bool eng3d_view_camera_get(ENG_3D* ctx, ENG_3D_ViewCamera* out) {
    if (!view_context(ctx) || !out) return false;
    view_camera_read(ctx,out); return true;
}
bool eng3d_view_camera_restore(ENG_3D* ctx, const ENG_3D_ViewCamera* c) {
    if (!view_context(ctx) || !c ||
        !finite_range(c->eye,3,-1e9f,1e9f) || !finite_range(c->target,3,-1e9f,1e9f) ||
        !(c->fov>0&&c->fov<179) || !(c->near_z>0&&c->far_z>c->near_z&&c->far_z<=1e12f) ||
        !(c->ortho_height==0 || (c->ortho_height>=1e-8f&&c->ortho_height<=1e9f))) return false;
    double distance=0;
    for (int k=0;k<3;++k) {double d=(double)c->eye[k]-c->target[k];distance+=d*d;}
    if (!(distance>=1e-12)) return false;
    view_camera_write(ctx,c); return true;
}
static int view_slot(ENG_3D* ctx,uint32_t id) {
    if (!id) return 0;
    for (int i=1;i<ENG_3D_VIEW_SLOTS;++i) if (ctx->views[i].id==id) return i;
    return -1;
}
uint32_t eng3d_view_create(ENG_3D* ctx) {
    if (!view_context(ctx)) return 0;
    for (int i=1;i<ENG_3D_VIEW_SLOTS;++i) if (!ctx->views[i].id) {
        uint32_t id=view_ticket(); if (!id) return 0;
        ctx->views[i].id=id;
        view_camera_read(ctx,&ctx->views[i].camera);
        return id;
    }
    return 0;
}
bool eng3d_view_select(ENG_3D* ctx,uint32_t id) {
    if (!view_context(ctx)) return false;
    int slot=view_slot(ctx,id);
    if (slot<0) return false;
    if ((uint32_t)slot!=ctx->active_view) {
        view_camera_read(ctx,&ctx->views[ctx->active_view].camera);
        ctx->active_view=(uint32_t)slot;
        view_camera_write(ctx,&ctx->views[slot].camera);
    }
    return true;
}
uint32_t eng3d_view_active(ENG_3D* ctx) {
    return view_context(ctx)?ctx->views[ctx->active_view].id:0;
}
bool eng3d_view_close(ENG_3D* ctx,uint32_t id) {
    if (!view_context(ctx) || !id) return false;
    int slot=view_slot(ctx,id); if (slot<1) return false;
    if ((uint32_t)slot==ctx->active_view && !eng3d_view_select(ctx,0)) return false;
    view_free_target(&ctx->views[slot].target);
    memset(&ctx->views[slot],0,sizeof(ctx->views[slot]));
    return true;
}
uint32_t eng3d_view_snapshot(ENG_3D* ctx) {
    if (!view_context(ctx)) return 0;
    const ViewportTarget* t=active_target(ctx);
    /* 旧画素の読出しは可能でも、文書の意味IDは新しい幾何と混ぜない。 */
    return t->valid && t->geometry_epoch==ctx->geometry_epoch ? t->frame : 0;
}
bool eng3d_view_pick_frame(ENG_3D* ctx,uint32_t frame,int x,int y,ENG_3D_ViewPick* out) {
    return frame && frame==eng3d_view_snapshot(ctx) && eng3d_view_pick(ctx,x,y,out);
}
static bool view_allocate(ViewportTarget* t,int w,int h) {
    if (!t->program) {
        GLuint p=build_program2(VIEW_VERT,VIEW_FRAG); GLint linked=0;
        glGetProgramiv(p,GL_LINK_STATUS,&linked);
        if (!linked) { glDeleteProgram(p); return false; }
        t->program=p;
    }
    if (!t->instances) {
        ENG_3D_ViewInstance* cache=malloc(sizeof(*cache)*ENG_3D_VIEW_LIMIT);
        if (!cache) return false;
        glGenBuffers(1,&t->instances); glBindBuffer(GL_ARRAY_BUFFER,t->instances);
        glBufferData(GL_ARRAY_BUFFER,sizeof(*cache)*ENG_3D_VIEW_LIMIT,NULL,GL_DYNAMIC_DRAW);
        if (!t->instances || glGetError()!=GL_NO_ERROR) {
            glDeleteBuffers(1,&t->instances); t->instances=0; free(cache); return false;
        }
        t->last=cache;
    }
    if (!t->blank) {
        GLuint blank=0;
        glGenTextures(1,&blank); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,blank);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        if (!blank || glGetError()!=GL_NO_ERROR) { glDeleteTextures(1,&blank); return false; }
        t->blank=blank;
    }
    if (t->fbo && t->width==w && t->height==h) return true;
    ViewportTarget fresh={0};
    glActiveTexture(GL_TEXTURE0); glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
    glGenFramebuffers(1,&fresh.fbo); glBindFramebuffer(GL_FRAMEBUFFER,fresh.fbo);
    glGenTextures(1,&fresh.color); glBindTexture(GL_TEXTURE_2D,fresh.color);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,fresh.color,0);
    glGenTextures(1,&fresh.ids); glBindTexture(GL_TEXTURE_2D,fresh.ids);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RG32UI,w,h,0,GL_RG_INTEGER,GL_UNSIGNED_INT,NULL);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT1,GL_TEXTURE_2D,fresh.ids,0);
    glGenRenderbuffers(1,&fresh.depth); glBindRenderbuffer(GL_RENDERBUFFER,fresh.depth);
    glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,w,h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,fresh.depth);
    GLenum targets[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2,targets);
    if (!fresh.fbo || !fresh.color || !fresh.ids || !fresh.depth ||
        glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE || glGetError()!=GL_NO_ERROR) {
        view_delete_images(&fresh); return false;
    }
    view_delete_images(t);
    t->fbo=fresh.fbo; t->color=fresh.color; t->ids=fresh.ids; t->depth=fresh.depth;
    t->width=w; t->height=h;
    return true;
}
static double view_det(const float* m) {
    return (double)m[0]*((double)m[5]*m[10]-(double)m[6]*m[9])
          +(double)m[1]*((double)m[6]*m[8]-(double)m[4]*m[10])
          +(double)m[2]*((double)m[4]*m[9]-(double)m[5]*m[8]);
}
static bool view_valid_instance(ENG_3D* ctx,const ENG_3D_ViewInstance* v) {
    if (!find_mesh(ctx,v->mesh_id) || !v->object_id || v->object_id>16777215 ||
        !finite_range(v->model,16,-1e9f,1e9f) || !finite_range(v->tint,4,0,1) ||
        v->model[3]!=0 || v->model[7]!=0 || v->model[11]!=0 || v->model[15]!=1) return false;
    double scale=1;
    for(int col=0;col<3;++col) {
        const float* p=v->model+4*col;
        double length=hypot(hypot(p[0],p[1]),p[2]); if (length<1e-6 || length>1e6) return false;
        scale*=length;
    }
    return fabs(view_det(v->model))>1e-6*scale;
}
/* 8頂点の同一クリップ面外を確認した時だけ、保守的に除外する。 */
static bool view_visible(const mat4 vp,const Mesh3D* m,const ENG_3D_ViewInstance* v) {
    if (v->tint[3]<.005f) return false;
    mat4 mvp; m4_mul(mvp,vp,v->model); unsigned outside=63;
    for (int i=0;i<8;++i) {
        double p[4]={i&1?m->bounds.max[0]:m->bounds.min[0],i&2?m->bounds.max[1]:m->bounds.min[1],
                     i&4?m->bounds.max[2]:m->bounds.min[2],1};
        double q[4]={0};
        for (int row=0;row<4;++row) for(int col=0;col<4;++col) q[row]+=mvp[col*4+row]*p[col];
        unsigned flags=0;
        for (int k=0;k<3;++k) {
            if(q[k] < -q[3]) flags|=1u<<(k*2);
            if(q[k] > q[3]) flags|=2u<<(k*2);
        }
        outside &= flags;
    }
    return outside==0;
}
static int id_cmp(const void* a,const void* b) {
    uint32_t x=*(const uint32_t*)a,y=*(const uint32_t*)b;
    return (x>y)-(x<y);
}
static void view_upload_instances(ViewportTarget* t,const ENG_3D_ViewInstance* v,uint32_t n,
                                  ENG_3D_ViewStats* out) {
    glBindBuffer(GL_ARRAY_BUFFER,t->instances);
    /* 同じ順番の配置は更新しない。連続した差分だけglBufferSubDataへ送る。 */
    uint32_t i=0;
    while (i<n) {
        if (i<t->last_count && memcmp(v+i,t->last+i,sizeof(*v))==0) { ++i; continue; }
        uint32_t start=i++;
        while(i<n && (i>=t->last_count || memcmp(v+i,t->last+i,sizeof(*v)))) ++i;
        size_t bytes=(i-start)*sizeof(*v);
        glBufferSubData(GL_ARRAY_BUFFER,(GLintptr)(start*sizeof(*v)),(GLsizeiptr)bytes,v+start);
        out->instance_upload_bytes+=bytes;
    }
}
static void view_instance_attributes(GLuint buffer,uint32_t first) {
    glBindBuffer(GL_ARRAY_BUFFER,buffer);
    uintptr_t offset=(uintptr_t)first*sizeof(ENG_3D_ViewInstance);
    for (int k=0;k<4;++k) {
        glEnableVertexAttribArray(5+k);
        glVertexAttribPointer(5+k,4,GL_FLOAT,GL_FALSE,sizeof(ENG_3D_ViewInstance),
            (void*)(offset+offsetof(ENG_3D_ViewInstance,model)+k*4*sizeof(float)));
        glVertexAttribDivisor(5+k,1);
    }
    glEnableVertexAttribArray(9); glEnableVertexAttribArray(10);
    glVertexAttribPointer(9,4,GL_FLOAT,GL_FALSE,sizeof(ENG_3D_ViewInstance),(void*)(offset+offsetof(ENG_3D_ViewInstance,tint)));
    glVertexAttribPointer(10,1,GL_UNSIGNED_INT,GL_FALSE,sizeof(ENG_3D_ViewInstance),(void*)(offset+offsetof(ENG_3D_ViewInstance,object_id)));
    glVertexAttribDivisor(9,1); glVertexAttribDivisor(10,1);
}
static void view_material(ENG_3D* ctx,GLuint prog,const ENG_3D_SurfaceGroup* g) {
    U4F(prog,"base",g->rgba); U3F(prog,"emitColor",g->emissive);
    U1F(prog,"metallic",g->metallic); U1F(prog,"roughness",g->roughness);
    bool albedo=g->albedo>0 && texture_ref(ctx,g->albedo), normal=g->normal_map>0 && texture_ref(ctx,g->normal_map);
    U1I(prog,"albedoOn",albedo); U1I(prog,"normalOn",normal);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D,albedo?ctx->textures[g->albedo-1]:active_target(ctx)->blank);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D,normal?ctx->textures[g->normal_map-1]:active_target(ctx)->blank);
    U1I(prog,"firstTriangle",(int)g->first_triangle); U1I(prog,"triangleCount",(int)g->count);
}
static void view_draw_batches(ENG_3D* ctx,ViewportTarget* target,GLuint p,
                        const ENG_3D_ViewInstance* visible,uint32_t count,ENG_3D_ViewStats* result) {
    for (uint32_t a=0;a<count;) {
        Mesh3D* m=find_mesh(ctx,visible[a].mesh_id);
        bool mirror=view_det(visible[a].model)<0;
        uint32_t b=a+1;
        while (b<count && visible[b].mesh_id==visible[a].mesh_id && (view_det(visible[b].model)<0)==mirror) ++b;
        glFrontFace(mirror?GL_CW:GL_CCW); glBindVertexArray(m->vao); view_instance_attributes(target->instances,a);
        U1I(p,"vertexColor",m->display_vertices!=NULL); U1I(p,"hasTangent",!m->display_vertices||m->surface_vbo!=0);
        ENG_3D_SurfaceGroup fallback={.count=(uint32_t)m->index_count/3,.roughness=.6f,.albedo=m->tex_id,.normal_map=m->normal_map_id};
        if (m->display_vertices && !m->surface_vbo) fallback.albedo=fallback.normal_map=0;
        memcpy(fallback.rgba,m->color,sizeof(fallback.rgba));
        for(int k=0;k<3;++k) fallback.emissive[k]=m->emissive[k]*m->emissive_int;
        unsigned width=m->transfer.index_bytes==2?2:4;
        for (uint32_t k=0;k<(m->group_count?m->group_count:1);++k) {
            const ENG_3D_SurfaceGroup* g=m->group_count?m->groups+k:&fallback;
            view_material(ctx,p,g);
            glDrawElementsInstanced(GL_TRIANGLES,(GLsizei)g->count*3,width==2?GL_UNSIGNED_SHORT:GL_UNSIGNED_INT,
                (void*)(uintptr_t)(g->first_triangle*3*width),(GLsizei)(b-a));
            ++result->draw_calls;
        }
        glBindBuffer(GL_ARRAY_BUFFER,m->vbo);
        for(int attr=5;attr<=10;++attr) {
            glDisableVertexAttribArray(attr); glVertexAttribDivisor(attr,0);
            /* VAOに古いinstance bufferへの参照を残さない。無効属性は読まれない。 */
            glVertexAttribPointer(attr,1,GL_FLOAT,GL_FALSE,sizeof(float),NULL);
        }
        a=b;
    }
}

static bool view_inverse(const mat4 m,double out[16]) {
    double a[4][8]={0};
    for(int r=0;r<4;++r) { for(int c=0;c<4;++c) a[r][c]=m[c*4+r]; a[r][r+4]=1; }
    for(int c=0;c<4;++c) {
        int pivot=c; for(int r=c+1;r<4;++r) if(fabs(a[r][c])>fabs(a[pivot][c])) pivot=r;
        double divisor=a[pivot][c]; if(!isfinite(divisor)||fabs(divisor)<1e-20)return false;
        for(int k=0;k<8;++k) {double swap=a[c][k]; a[c][k]=a[pivot][k];a[pivot][k]=swap;}
        for(int k=0;k<8;++k) a[c][k]/=divisor;
        for(int r=0;r<4;++r) if(r!=c) {double f=a[r][c];for(int k=0;k<8;++k)a[r][k]-=a[c][k]*f;}
    }
    for(int r=0;r<4;++r) for(int c=0;c<4;++c) out[c*4+r]=a[r][c+4];
    return true;
}
bool eng3d_view_render(ENG_3D* ctx,int w,int h,const ENG_3D_ViewOptions* o,
                       const ENG_3D_ViewInstance* v,uint32_t n,ENG_3D_ViewStats* stats) {
    if (!view_context(ctx) || !o || !stats || n>ENG_3D_VIEW_LIMIT || (n && !v) ||
        w<=0 || h<=0 || w>4096 || h>4096 || (uint64_t)w*h>ENG_3D_VIEW_MAX_PIXELS ||
        !finite_range(o->background,4,0,1) || o->mode<0 || o->mode>4 ||
        (o->clip_enabled && (!finite_range(o->clip_plane,4,-1e9f,1e9f) || v3_dot(o->clip_plane,o->clip_plane)<1e-20f)) ||
        !finite_range(ctx->cam_pos,3,-1e9f,1e9f) || !finite_range(ctx->cam_target,3,-1e9f,1e9f) ||
        !(ctx->near_z>0 && ctx->far_z>ctx->near_z && ctx->far_z<=1e12f)) return false;
    uint64_t pixels=(uint64_t)w*h;
    for (uint32_t i=0;i<ENG_3D_VIEW_SLOTS;++i) if (i!=ctx->active_view) {
        ViewportTarget* t=&ctx->views[i].target;
        if (t->fbo) pixels+=(uint64_t)t->width*t->height;
    }
    if (pixels>ENG_3D_VIEW_MAX_PIXELS) return false;
    float direction[3]; v3_sub(direction,ctx->cam_pos,ctx->cam_target);
    if (v3_dot(direction,direction)<1e-12f || (ctx->ortho_height<=0 && !(ctx->fov>0 && ctx->fov<179))) return false;
    uint32_t ids[ENG_3D_VIEW_LIMIT];
    for (uint32_t i=0;i<n;++i) { if (!view_valid_instance(ctx,v+i)) return false; ids[i]=v[i].object_id; }
    qsort(ids,n,sizeof(ids[0]),id_cmp); for (uint32_t i=1;i<n;++i) if(ids[i]==ids[i-1]) return false;
    if (glGetError()!=GL_NO_ERROR) return false;
    mat4 proj,view,vp;
    float aspect=(float)w/h, up[]={0,1,0};
    if (ctx->ortho_height>0) {
        float y=ctx->ortho_height*.5f;
        m4_ortho(proj,-y*aspect,y*aspect,-y,y,ctx->near_z,ctx->far_z);
    } else m4_perspective(proj,DEG2RAD(ctx->fov),aspect,ctx->near_z,ctx->far_z);
    m4_lookat(view,ctx->cam_pos,ctx->cam_target,up); m4_mul(vp,proj,view);
    double inverse[16]; if(!view_inverse(vp,inverse))return false;
    ENG_3D_ViewInstance* visible=malloc(sizeof(*v)*(n?n:1)); if (!visible) return false;
    uint32_t count=0;
    for (uint32_t i=0;i<n;++i) if(view_visible(vp,find_mesh(ctx,v[i].mesh_id),v+i)) visible[count++]=v[i];

    uint32_t frame=view_ticket(); if(!frame) { free(visible); return false; }
    ViewGLState s; view_save(&s);
    ViewportTarget* target=active_target(ctx);
    if (!view_allocate(target,w,h)) { view_restore(&s); free(visible); return false; }
    target->valid=false;
    ENG_3D_ViewStats result={.visible_instances=count,.target_bytes=(uint64_t)w*h*16};
    view_upload_instances(target,visible,count,&result);
    glBindFramebuffer(GL_FRAMEBUFFER,target->fbo); glViewport(0,0,w,h);
    for(size_t i=0;i<sizeof(view_caps)/sizeof(view_caps[0]);++i) if(view_caps[i]!=GL_BLEND) glDisable(view_caps[i]);
    for(int i=0;i<2;++i) { glDisablei(GL_BLEND,i); glColorMaski(i,GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE); glBindSampler(i,0); }
    glEnable(GL_DEPTH_TEST); if(o->backface_cull) glEnable(GL_CULL_FACE);
    glDepthFunc(GL_LESS); glDepthMask(GL_TRUE); glDepthRange(0,1); glLineWidth(1);
    glCullFace(GL_BACK); glFrontFace(GL_CCW); glPolygonMode(GL_FRONT_AND_BACK,o->mode==2?GL_LINE:GL_FILL);
    const GLuint zero[4]={0}; const float depth=1;
    float clear[4]; memcpy(clear,o->background,sizeof(clear));
    if(o->mode==3) for(int k=0;k<3;++k)clear[k]*=clear[3];
    glClearBufferfv(GL_COLOR,0,clear); glClearBufferuiv(GL_COLOR,1,zero); glClearBufferfv(GL_DEPTH,0,&depth);
    GLuint p=target->program; glUseProgram(p); UM4(p,"vp",vp);
    U1I(p,"mode",o->mode); U1I(p,"clipping",o->clip_enabled); U4F(p,"plane",o->clip_plane);
    U3F(p,"eye",ctx->cam_pos); U1I(p,"ortho",ctx->ortho_height>0); U3F(p,"eyeDirection",direction);
    U3F(p,"ambientColor",ctx->ambient); U3F(p,"lightDir",ctx->dir_dir); U3F(p,"lightColor",ctx->dir_col);
    U1I(p,"albedoTex",0); U1I(p,"normalTex",1);
    if(o->mode==3) {
        /* ID/depthは最前面。色はX線風の透過表示（入力順の近似合成）。 */
        GLenum select_targets[]={GL_NONE,GL_COLOR_ATTACHMENT1}; glDrawBuffers(2,select_targets);
        view_draw_batches(ctx,target,p,visible,count,&result);
        GLenum color_targets[]={GL_COLOR_ATTACHMENT0,GL_NONE}; glDrawBuffers(2,color_targets);
        glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnablei(GL_BLEND,0);
        glBlendFuncSeparate(GL_ONE,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        glBlendEquationSeparate(GL_FUNC_ADD,GL_FUNC_ADD);
        view_draw_batches(ctx,target,p,visible,count,&result);
        glBlendFuncSeparate(s.blend_src_rgb,s.blend_dst_rgb,s.blend_src_alpha,s.blend_dst_alpha);
        glBlendEquationSeparate(s.blend_eq_rgb,s.blend_eq_alpha);
    } else {
        view_draw_batches(ctx,target,p,visible,count,&result);
        if(o->mode==4) {
            GLenum color_targets[]={GL_COLOR_ATTACHMENT0,GL_NONE}; glDrawBuffers(2,color_targets);
            glDepthMask(GL_FALSE);glDepthFunc(GL_LEQUAL);glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
            U1I(p,"mode",5); view_draw_batches(ctx,target,p,visible,count,&result);
        }
    }
    GLenum targets[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1}; glDrawBuffers(2,targets);
    bool ok=glGetError()==GL_NO_ERROR;
    view_restore(&s);
    if (ok) {
        if (count) memcpy(target->last,visible,sizeof(*v)*count);
        target->last_count=count; memcpy(target->inverse_vp,inverse,sizeof(inverse)); memcpy(target->vp,vp,sizeof(vp));
        target->geometry_epoch=ctx->geometry_epoch; target->options=*o; target->frame=frame; target->valid=true; *stats=result;
    } else target->last_count=0; /* 次回はGPU配置データを信用せず全更新 */
    free(visible); return ok;
}
/* 読出しは画面と同様の左上原点。PACK設定/PBOを復元し、境界外は読まない。 */
static void view_begin_read(const ViewportTarget* t) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER,t->fbo); glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
    glPixelStorei(GL_PACK_ALIGNMENT,1); glPixelStorei(GL_PACK_ROW_LENGTH,0);
    glPixelStorei(GL_PACK_SKIP_PIXELS,0); glPixelStorei(GL_PACK_SKIP_ROWS,0); glPixelStorei(GL_PACK_SWAP_BYTES,GL_FALSE);
}
bool eng3d_view_pick(ENG_3D* ctx,int x,int y,ENG_3D_ViewPick* out) {
    if (!view_context(ctx) || !out) return false;
    ViewportTarget* t=active_target(ctx);
    if (!t->valid || x<0 || y<0 || x>=t->width || y>=t->height || glGetError()!=GL_NO_ERROR) return false;
    ViewGLState s; view_save(&s); view_begin_read(t);
    GLuint ids[2]={0}; float depth=1;
    glReadBuffer(GL_COLOR_ATTACHMENT1); glReadPixels(x,t->height-1-y,1,1,GL_RG_INTEGER,GL_UNSIGNED_INT,ids);
    glReadPixels(x,t->height-1-y,1,1,GL_DEPTH_COMPONENT,GL_FLOAT,&depth);
    bool ok=glGetError()==GL_NO_ERROR; view_restore(&s);
    if (ok) *out=(ENG_3D_ViewPick){ids[0],ids[1]?ids[1]-1:0,depth};
    return ok;
}
bool eng3d_view_rgba(ENG_3D* ctx,int x,int y,int w,int h,uint8_t* out,size_t bytes) {
    if (!view_context(ctx) || !out) return false;
    ViewportTarget* t=active_target(ctx);
    if (!t->valid || w<=0 || h<=0 || x<0 || y<0 || w>t->width || h>t->height ||
        x>t->width-w || y>t->height-h || bytes!=(size_t)w*h*4 || glGetError()!=GL_NO_ERROR) return false;
    ViewGLState s; view_save(&s); view_begin_read(t);
    glReadBuffer(GL_COLOR_ATTACHMENT0); glReadPixels(x,t->height-y-h,w,h,GL_RGBA,GL_UNSIGNED_BYTE,out);
    bool ok=glGetError()==GL_NO_ERROR; view_restore(&s);
    if (!ok) return false;
    for(int a=0,b=h-1;a<b;++a,--b) for (int k=0;k<w*4;++k) {
        uint8_t swap=out[a*w*4+k]; out[a*w*4+k]=out[b*w*4+k]; out[b*w*4+k]=swap;
    }
    if(t->options.mode==3) for(size_t i=0;i<bytes;i+=4) {
        unsigned a=out[i+3];
        for(int k=0;k<3;++k)out[i+k]=a?(uint8_t)CLAMP(((unsigned)out[i+k]*255u+a/2)/a,0u,255u):0;
    }
    return true;
}

/* PNGを追加ランタイムに依存せず保存する。8bit RGBA、行フィルタ0、非圧縮DEFLATE。
 * 展開サイズを画面の既定上限で拘束し、ファイル名の競合時は上書きしない。 */
static void png_be32(uint8_t p[4],uint32_t n) {
    p[0]=(uint8_t)(n>>24); p[1]=(uint8_t)(n>>16); p[2]=(uint8_t)(n>>8); p[3]=(uint8_t)n;
}
static uint32_t png_crc(uint32_t crc,const void* data,size_t n) {
    const uint8_t* p=data;
    while(n--) {
        crc^=*p++;
        for(int k=0;k<8;++k) crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));
    }
    return crc;
}
static bool png_chunk(FILE* f,const char type[4],const uint8_t* p,size_t n) {
    uint8_t size[4],crc[4]; png_be32(size,(uint32_t)n);
    uint32_t c=png_crc(0xffffffffu,type,4);
    png_be32(crc,png_crc(c,p,n)^0xffffffffu);
    return fwrite(size,1,4,f)==4 && fwrite(type,1,4,f)==4 &&
           (!n || fwrite(p,1,n,f)==n) && fwrite(crc,1,4,f)==4;
}
bool eng3d_view_save_png(ENG_3D* ctx,const char* path) {
    if (!view_context(ctx) || !path || !*path || !active_target(ctx)->valid) return false;
    int w=active_target(ctx)->width,h=active_target(ctx)->height;
    size_t stride=(size_t)w*4,pixels=stride*h,raw=(stride+1)*h;
    uint8_t* rgba=malloc(pixels);
    size_t capacity=2+raw+5*((raw+65534)/65535)+4;
    uint8_t* data=malloc(capacity);
    if (!rgba || !data || !eng3d_view_rgba(ctx,0,0,w,h,rgba,pixels)) { free(rgba); free(data); return false; }
    size_t at=0,read=0;
    uint32_t adler_a=1,adler_b=0;
    data[at++]=0x78; data[at++]=0x01;
    while(read<raw) {
        size_t left=raw-read; uint16_t block=(uint16_t)(left>65535?65535:left);
        data[at++]=left<=65535?1:0;
        data[at++]=(uint8_t)block; data[at++]=(uint8_t)(block>>8);
        uint16_t inv=(uint16_t)~block; data[at++]=(uint8_t)inv; data[at++]=(uint8_t)(inv>>8);
        for(uint32_t i=0;i<block;++i,++read) {
            size_t col=read%(stride+1), row=read/(stride+1);
            uint8_t v=col?rgba[row*stride+col-1]:0;
            data[at++]=v; adler_a=(adler_a+v)%65521u; adler_b=(adler_b+adler_a)%65521u;
        }
    }
    png_be32(data+at,(adler_b<<16)|adler_a); at+=4; free(rgba);
    uint8_t sig[]={137,80,78,71,13,10,26,10},header[13]={0};
    png_be32(header,(uint32_t)w); png_be32(header+4,(uint32_t)h); header[8]=8; header[9]=6;
    FILE* f=fopen(path,"wbx"); if (!f) { free(data); return false; }
    bool ok=fwrite(sig,1,sizeof(sig),f)==sizeof(sig) && png_chunk(f,"IHDR",header,13) &&
            png_chunk(f,"IDAT",data,at) && png_chunk(f,"IEND",NULL,0);
    if (fclose(f)!=0) ok=false;
    free(data); return ok;
}

bool eng3d_view_world(ENG_3D* ctx,int x,int y,double world[3]) {
    ENG_3D_ViewPick p;
    if(!world || !eng3d_view_pick(ctx,x,y,&p) || !p.object_id) return false;
    ViewportTarget* t=active_target(ctx);
    double ndc[4]={2*(x+.5)/t->width-1,1-2*(y+.5)/t->height,2*(double)p.depth-1,1}, result[4]={0};
    for(int r=0;r<4;++r) for(int c=0;c<4;++c)result[r]+=t->inverse_vp[c*4+r]*ndc[c];
    if(!isfinite(result[3])||fabs(result[3])<1e-20)return false;
    for(int k=0;k<3;++k)world[k]=result[k]/result[3];
    return true;
}
int eng3d_view_objects(ENG_3D* ctx,int x,int y,int w,int h,uint32_t* ids,uint32_t cap) {
    if(!view_context(ctx) || !ids || cap>ENG_3D_VIEW_LIMIT)return -1;
    ViewportTarget* t=active_target(ctx);
    if(!t->valid||w<=0||h<=0||x<0||y<0||w>t->width||h>t->height||x>t->width-w||y>t->height-h ||
        glGetError()!=GL_NO_ERROR)return -1;
    size_t pixels=(size_t)w*h;
    uint32_t* data=malloc(2*pixels*sizeof(*data)); if(!data)return -1;
    ViewGLState s;view_save(&s);view_begin_read(t);glReadBuffer(GL_COLOR_ATTACHMENT1);
    glReadPixels(x,t->height-y-h,w,h,GL_RG_INTEGER,GL_UNSIGNED_INT,data);
    bool ok=glGetError()==GL_NO_ERROR;view_restore(&s);
    uint32_t hash[8192]={0}, result[ENG_3D_VIEW_LIMIT]; uint32_t n=0;
    if(ok)for(size_t i=0;i<pixels;++i) {
        uint32_t id=data[2*i]; if(!id)continue;
        uint32_t k=(id*2654435761u)>>19;
        while(hash[k] && hash[k]!=id)k=(k+1)%8192;
        if(!hash[k]) { if(n==ENG_3D_VIEW_LIMIT){ok=false;break;}hash[k]=id;result[n++]=id; }
    }
    free(data);
    if(!ok||n>cap)return -1;
    qsort(result,n,sizeof(*result),id_cmp); memcpy(ids,result,n*sizeof(*ids));return (int)n;
}
/* 可視三角形の候補から選ぶ。clip/near外・投影不能点を候補にしない。
 * 面の内側にないピクセルからの選択、隠れた頂点の確定は呼出側の幾何参照へ委譲。 */
static bool feature_project(const ViewportTarget* t,const ENG_3D_ViewInstance* v,const float p[3],
                            double world[3],double screen[2]) {
    double position[4]={p[0],p[1],p[2],1},q[4]={0};
    for(int r=0;r<3;++r) {
        world[r]=0;for(int c=0;c<4;++c)world[r]+=v->model[c*4+r]*position[c];
        position[r]=p[r];
    }
    if(t->options.clip_enabled) {
        const float* plane=t->options.clip_plane;
        if(plane[0]*world[0]+plane[1]*world[1]+plane[2]*world[2]+plane[3]<0)return false;
    }
    for(int r=0;r<4;++r)q[r]=t->vp[12+r]+t->vp[r]*world[0]+t->vp[4+r]*world[1]+t->vp[8+r]*world[2];
    if(!(q[3]>0)||q[2]<-q[3]||q[2]>q[3])return false;
    screen[0]=(q[0]/q[3]+1)*t->width*.5;screen[1]=(1-q[1]/q[3])*t->height*.5;
    return isfinite(screen[0])&&isfinite(screen[1]);
}
/* 候補点の投影場所に明らかな手前の面があるなら除外する。ラスタ化された
 * 境界や深度精度のため候補であり、正確なCAD幾何参照を保証しない。 */
static bool feature_visible_at(ENG_3D* ctx,const double world[3],const double screen[2]) {
    ViewportTarget* t=active_target(ctx);
    if(!(screen[0]>=0&&screen[0]<t->width&&screen[1]>=0&&screen[1]<t->height))return false;
    ENG_3D_ViewPick pixel;
    if(!eng3d_view_pick(ctx,(int)screen[0],(int)screen[1],&pixel))return false;
    if(!pixel.object_id)return true;
    double depth=t->vp[2]*world[0]+t->vp[6]*world[1]+t->vp[10]*world[2]+t->vp[14];
    double w=t->vp[3]*world[0]+t->vp[7]*world[1]+t->vp[11]*world[2]+t->vp[15];
    return w>0 && (depth/w+1)*.5<=pixel.depth+.002;
}
static bool view_feature_impl(ENG_3D* ctx,int x,int y,double tol,bool semantic,ENG_3D_ViewFeature* feature) {
    ENG_3D_ViewPick hit;
    if(!feature || !(tol>=0&&tol<=64) || !eng3d_view_pick(ctx,x,y,&hit) || !hit.object_id)return false;
    ViewportTarget* t=active_target(ctx);
    if(t->geometry_epoch!=ctx->geometry_epoch)return false;
    const ENG_3D_ViewInstance* v=NULL;
    for(uint32_t i=0;i<t->last_count;++i)if(t->last[i].object_id==hit.object_id){v=t->last+i;break;}
    Mesh3D* m=v?find_mesh(ctx,v->mesh_id):NULL;
    if(!m||!m->display_vertices||hit.triangle>=(uint32_t)m->index_count/3||
        (semantic&&!m->semantic_faces))return false;
    double w[3][3],s[3][2];bool valid[3];
    for(int k=0;k<3;++k)
        valid[k]=feature_project(t,v,m->display_vertices[m->display_indices[hit.triangle*3+k]].pos,w[k],s[k]);
    ENG_3D_ViewFeature out={.object_id=hit.object_id,.triangle=hit.triangle};
    if(!eng3d_view_world(ctx,x,y,out.world))return false;
    double dist=tol+1;
    /* 頂点優先。可視面上のマウス中心からの画素距離を使う。 */
    for(int k=0;k<3;++k)if(valid[k]&&(!semantic||m->semantic_vertices[m->display_indices[hit.triangle*3+k]])) {
        double d=hypot(s[k][0]-x-.5,s[k][1]-y-.5);
        if(d<=tol&&d<dist&&feature_visible_at(ctx,w[k],s[k])){dist=d;out.kind=2;out.vertex_a=out.vertex_b=(unsigned)k;memcpy(out.world,w[k],sizeof(out.world));}
    }
    if(!out.kind)for(int a=0;a<3;++a) {
        int b=(a+1)%3;if(!valid[a]||!valid[b]||(semantic&&!m->semantic_edges[hit.triangle*3+a]))continue;
        double dx=s[b][0]-s[a][0],dy=s[b][1]-s[a][1],sq=dx*dx+dy*dy;
        if(sq<1e-12)continue;
        double k=CLAMP(((x+.5-s[a][0])*dx+(y+.5-s[a][1])*dy)/sq,0.,1.);
        double d=hypot(s[a][0]+k*dx-x-.5,s[a][1]+k*dy-y-.5);
        if(d<=tol&&d<dist) {
            /* 透視の場合も同じ投影点になる線分パラメータへ戻す。 */
            double aw=t->vp[3]*w[a][0]+t->vp[7]*w[a][1]+t->vp[11]*w[a][2]+t->vp[15];
            double bw=t->vp[3]*w[b][0]+t->vp[7]*w[b][1]+t->vp[11]*w[b][2]+t->vp[15];
            double denom=(1-k)*bw+k*aw; if(!(denom>0))continue;
            double edge=k*aw/denom;
            double candidate[3];for(int c=0;c<3;++c)candidate[c]=w[a][c]+edge*(w[b][c]-w[a][c]);
            if(!feature_visible_at(ctx,candidate,(double[]){s[a][0]+k*dx,s[a][1]+k*dy}))continue;
            memcpy(out.world,candidate,sizeof(candidate));dist=d;out.kind=1;out.vertex_a=(unsigned)a;out.vertex_b=(unsigned)b;
        }
    }
    out.pixel_distance=out.kind?dist:0;*feature=out;return true;
}

bool eng3d_view_feature(ENG_3D* ctx,int x,int y,double tol,ENG_3D_ViewFeature* feature) {
    return view_feature_impl(ctx,x,y,tol,false,feature);
}

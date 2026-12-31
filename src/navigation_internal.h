/* カメラの操作数学。文書・履歴や入力イベントを保持せず純粋な変換を提供する。 */
static bool cam_basis(ENG_3D* ctx,vec3 front,vec3 right,vec3 up,float* distance) {
    if(!ctx || !finite_range(ctx->cam_pos,3,-1e9f,1e9f) || !finite_range(ctx->cam_target,3,-1e9f,1e9f))
        return false;
    const vec3 hint={0,1,0}; v3_sub(front,ctx->cam_target,ctx->cam_pos);
    *distance=v3_len(front); if(!isfinite(*distance)||*distance<1e-6f)return false;
    v3_norm(front); camera_right(right,front,hint); v3_cross(up,right,front); return true;
}
static bool cam_rigid_move(ENG_3D* ctx,const double dp[3],const double dt[3]) {
    float p[3],t[3];
    for(int k=0;k<3;++k) {
        double np=ctx->cam_pos[k]+dp[k], nt=ctx->cam_target[k]+dt[k];
        if(!isfinite(np)||!isfinite(nt)||fabs(np)>1e9||fabs(nt)>1e9)return false;
        p[k]=(float)np;t[k]=(float)nt;
    }
    if(p[0]==t[0] && p[1]==t[1] && p[2]==t[2])return false;
    memcpy(ctx->cam_pos,p,sizeof(p)); memcpy(ctx->cam_target,t,sizeof(t)); return true;
}
bool eng3d_cam_orbit(ENG_3D* ctx,float yaw,float pitch) {
    vec3 f,r,u; float distance;
    if(!cam_basis(ctx,f,r,u,&distance) || !isfinite(yaw) || !isfinite(pitch))return false;
    double polar=atan2(-f[0],-f[2])+DEG2RAD(fmodf(yaw,360));
    double elevation=asin(CLAMP(-f[1],-1,1))+DEG2RAD(fmodf(pitch,360));
    elevation=CLAMP(elevation,-1.5690509975,1.5690509975);
    double p[]={sin(polar)*cos(elevation)*distance, sin(elevation)*distance, cos(polar)*cos(elevation)*distance}, dp[3];
    for(int k=0;k<3;++k)dp[k]=ctx->cam_target[k]+p[k]-ctx->cam_pos[k];
    return cam_rigid_move(ctx,dp,(double[]){0,0,0});
}
static double cam_height(ENG_3D* ctx,float distance) {
    if(ctx->ortho_height>0)return ctx->ortho_height;
    if(!(ctx->fov>0&&ctx->fov<179))return 0;
    return 2*(double)distance*tan(DEG2RAD(ctx->fov)*.5);
}
bool eng3d_cam_pan_px(ENG_3D* ctx,int height,float dx,float dy) {
    vec3 f,r,u; float distance;
    if(height<=0 || !isfinite(dx)||!isfinite(dy)||!cam_basis(ctx,f,r,u,&distance))return false;
    double span=cam_height(ctx,distance); if(!(span>0))return false;
    double move[3];
    for(int k=0;k<3;++k)move[k]=(-dx*(double)r[k]+dy*(double)u[k])*span/height;
    return cam_rigid_move(ctx,move,move);
}
bool eng3d_cam_zoom_at(ENG_3D* ctx,int w,int h,float x,float y,float factor) {
    vec3 f,r,u;float distance;
    if(w<=0||h<=0||!isfinite(x)||!isfinite(y)||!(factor>=.01f&&factor<=100.f)||!cam_basis(ctx,f,r,u,&distance))
        return false;
    double span=cam_height(ctx,distance), next=span/factor;
    double nx=(x-w*.5)/h, ny=(h*.5-y)/h;
    if(!(next>=1e-8 && next<=1e9))return false;
    double pan[3], move[3];
    for(int k=0;k<3;++k) {
        pan[k]=(nx*r[k]+ny*u[k])*(span-next);
        move[k]=pan[k]+(ctx->ortho_height>0?0:f[k]*(distance-distance/factor));
    }
    if(!cam_rigid_move(ctx,move,pan))return false;
    if(ctx->ortho_height>0)ctx->ortho_height=(float)next;
    return true;
}
bool eng3d_cam_fit(ENG_3D* ctx,ENG_3D_AABB b,float aspect,float margin) {
    vec3 f,r,u;float dist;
    if(!cam_basis(ctx,f,r,u,&dist)||!(aspect>=.001f&&aspect<=1000)||!(margin>=1&&margin<=10)||
        !finite_range(b.min,3,-1e9f,1e9f)||!finite_range(b.max,3,-1e9f,1e9f))return false;
    double radius2=0,center[3];
    for(int k=0;k<3;++k) {
        if(b.min[k]>b.max[k])return false;
        center[k]=((double)b.min[k]+b.max[k])*.5;
        radius2+=pow(((double)b.max[k]-b.min[k])*.5,2);
    }
    double radius=fmax(sqrt(radius2)*margin,1e-5), distance=radius*2, span=0;
    if(ctx->ortho_height>0) {
        span=2*radius/fmin(1,aspect); if(span>1e9)return false;
    } else {
        if(!(ctx->fov>0&&ctx->fov<179))return false;
        double half=atan(tan(DEG2RAD(ctx->fov)*.5)*fmin(1,aspect));
        distance=radius/sin(half)+radius*.01;
    }
    double dp[3],dt[3];
    for(int k=0;k<3;++k) {dp[k]=center[k]-distance*f[k]-ctx->cam_pos[k];dt[k]=center[k]-ctx->cam_target[k];}
    if(!cam_rigid_move(ctx,dp,dt))return false;
    if(span>0)ctx->ortho_height=(float)span;
    ctx->near_z=(float)fmax((distance-radius)*.5,1e-7);
    ctx->far_z=(float)(distance+radius*2);
    return true;
}
bool eng3d_cam_standard(ENG_3D* ctx,int view) {
    static const float direction[7][3]={{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{.577350269f,.577350269f,.577350269f}};
    vec3 f,r,u;float distance;
    if(view<0||view>=7||!cam_basis(ctx,f,r,u,&distance))return false;
    double dp[3];
    for(int k=0;k<3;++k)dp[k]=ctx->cam_target[k]+direction[view][k]*distance-ctx->cam_pos[k];
    return cam_rigid_move(ctx,dp,(double[]){0,0,0});
}
static bool drag_vectors(const float p[3],const float a[3],const float o[3],const float d[3],
                         double axis[3],double direction[3],double offset[3]) {
    if(!p||!a||!o||!d||!finite_range(p,3,-1e9f,1e9f)||!finite_range(o,3,-1e9f,1e9f)||
        !finite_range(a,3,-1e9f,1e9f)||!finite_range(d,3,-1e9f,1e9f))return false;
    double na=hypot(hypot(a[0],a[1]),a[2]),nd=hypot(hypot(d[0],d[1]),d[2]);
    if(na<1e-12||nd<1e-12)return false;
    for(int k=0;k<3;++k){axis[k]=a[k]/na;direction[k]=d[k]/nd;offset[k]=(double)o[k]-p[k];}
    return true;
}
bool eng3d_drag_axis(const float p[3],const float a[3],const float o[3],const float d[3],double* parameter) {
    double axis[3],direction[3],offset[3];
    if(!parameter || !drag_vectors(p,a,o,d,axis,direction,offset))return false;
    double c=display_dot(axis,direction),r=display_dot(axis,offset),s=display_dot(direction,offset);
    if(1-c*c<1e-8)return false;
    double t=(c*r-s)/(1-c*c); if(t<0)return false;
    *parameter=r+c*t;return isfinite(*parameter);
}
bool eng3d_drag_plane(const float p[3],const float a[3],const float o[3],const float d[3],double position[3]) {
    double axis[3],direction[3],offset[3];
    if(!position||!drag_vectors(p,a,o,d,axis,direction,offset))return false;
    double dot=display_dot(axis,direction);if(fabs(dot)<1e-8)return false;
    double t=-display_dot(axis,offset)/dot;if(t<0)return false;
    for(int k=0;k<3;++k)position[k]=o[k]+direction[k]*t;
    return true;
}

#include "system_buffer_loader.h"
/* ABIの配置が異なる環境ではコンパイル時に止める。ネイティブf32の連続配列のみ借りる。 */
_Static_assert(sizeof(ENG_3D_DisplayVertex)==10*sizeof(float),"display vertex size");
_Static_assert(sizeof(float)==4 && offsetof(ENG_3D_DisplayVertex,normal)==12 &&
                offsetof(ENG_3D_DisplayVertex,rgba)==24,"display vertex layout");
_Static_assert(sizeof(ENG_3D_SurfaceVertex)==6*sizeof(float) &&
                offsetof(ENG_3D_SurfaceVertex,tangent)==8,"surface vertex layout");
static bool mesh_lease_handle(const Value* v,uint64_t* id) {
    if(v->type!=VALUE_NUMBER||!(v->number>=1&&v->number<=9007199254740991.0)||
        floor(v->number)!=v->number)return false;
    *id=(uint64_t)v->number;return true;
}
static bool mesh_lease_path(const Value* v) {
    return v->type==VALUE_STRING&&v->string.data&&v->string.byte_length>0&&v->string.byte_length<=4095&&
        strlen(v->string.data)==(size_t)v->string.byte_length;
}
static bool mesh_lease_vertex(const HajimuSystemBufferView* v,uint32_t fields) {
    return system_dense_view(v,HSB_F32,2,4)&&v->shape[0]<=ENG_3D_MAX_DYNAMIC_VERTICES&&v->shape[1]==fields;
}
static bool mesh_lease_triangle(const HajimuSystemBufferView* v) {
    return system_dense_view(v,HSB_U32,2,4)&&v->shape[0]<=ENG_3D_MAX_DYNAMIC_INDICES/3&&v->shape[1]==3;
}
static Value p_mesh_buffers(int argc,Value* a) {
    uint64_t vi,ii;SystemLeaseSource source;HajimuSystemBufferView v={0},idx={0};
    if(!g_ctx||argc!=3||!mesh_lease_path(a)||!mesh_lease_handle(a+1,&vi)||!mesh_lease_handle(a+2,&ii)||
        !system_lease_source(a->string.data,&source))return vN(0);
    ENG_3D_MeshID mesh=0;
    bool got_v=system_get_view(&source,vi,&v),got_i=system_get_view(&source,ii,&idx);
    if(got_v&&got_i&&mesh_lease_vertex(&v,10)&&mesh_lease_triangle(&idx)) {
        /* CPU pick用の所有コピーは既存mesh APIが作成。Value配列やファイルへの変換はしない。 */
        mesh=eng3d_mesh_indexed(g_ctx,v.data,(uint32_t)v.shape[0],idx.data,(uint32_t)idx.elements);
    }
    bool ok1=!got_v||system_put_view(&source,&v),ok2=!got_i||system_put_view(&source,&idx);
    if((!ok1||!ok2)&&mesh){eng3d_mesh_destroy(g_ctx,mesh);mesh=0;}
    system_module_close(source.module);return vN(mesh);
}
enum LeaseMeshPart {LEASE_VERTICES,LEASE_TRIANGLES,LEASE_SURFACE};
static Value mesh_buffers_update(int argc,Value* a,enum LeaseMeshPart part) {
    uint32_t mesh,first;uint64_t handle;SystemLeaseSource source;HajimuSystemBufferView v;
    if(!g_ctx||argc!=4||!mesh_lease_path(a)||!exact_uint(a+1,INT_MAX,&mesh)||
        !exact_uint(a+2,ENG_3D_MAX_DYNAMIC_INDICES,&first)||!mesh_lease_handle(a+3,&handle)||
        !system_lease_source(a->string.data,&source))return vB(false);
    bool ok=false;
    if(system_get_view(&source,handle,&v)) {
        if(part==LEASE_VERTICES&&mesh_lease_vertex(&v,10))
            ok=eng3d_mesh_update_vertices(g_ctx,(int)mesh,first,v.data,(uint32_t)v.shape[0]);
        if(part==LEASE_TRIANGLES&&mesh_lease_triangle(&v))
            ok=eng3d_mesh_update_triangles(g_ctx,(int)mesh,first,v.data,(uint32_t)v.elements);
        if(part==LEASE_SURFACE&&mesh_lease_vertex(&v,6))
            ok=eng3d_mesh_surface(g_ctx,(int)mesh,first,v.data,(uint32_t)v.shape[0]);
        ok=system_put_view(&source,&v)&&ok;
    }
    system_module_close(source.module);return vB(ok);
}
static Value p_mesh_buffer_vertices(int argc,Value* a){return mesh_buffers_update(argc,a,LEASE_VERTICES);}
static Value p_mesh_buffer_triangles(int argc,Value* a){return mesh_buffers_update(argc,a,LEASE_TRIANGLES);}
static Value p_mesh_buffer_surface(int argc,Value* a){return mesh_buffers_update(argc,a,LEASE_SURFACE);}

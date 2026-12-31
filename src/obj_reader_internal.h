/* Included only by eng_3d.c. The CPU stream is fully validated before upload. */
#include <ctype.h>
#include <errno.h>
#include <limits.h>

#define OBJ_MAX 131072
#define OBJ_VERTEX_LIMIT (OBJ_MAX * 3)
typedef struct { int p, uv, n; } ObjRef;

static char* obj_word(char** cursor) {
    char *p=*cursor;
    while (*p && isspace((unsigned char)*p)) ++p;
    if (!*p || *p=='#') return NULL;
    char* start=p;
    while (*p && !isspace((unsigned char)*p)) ++p;
    if (*p) *p++='\0';
    *cursor=p;
    return start;
}

static bool obj_floats(char** cursor, float* out, int count) {
    for (int i=0;i<count;i++) {
        char *word=obj_word(cursor), *end;
        if (!word) return false;
        errno=0; out[i]=strtof(word,&end);
        if (errno==ERANGE || end==word || *end || !isfinite(out[i])) return false;
    }
    return true;
}

static bool obj_index(char** cursor, int count, int* index) {
    char *p=*cursor, *end;
    errno=0; long v=strtol(p,&end,10);
    if (end==p || errno==ERANGE || v==0 || v>count || v< -(long)count) return false;
    *index=(int)(v>0 ? v-1 : count+v);
    *cursor=end;
    return true;
}

static bool obj_ref(char* word, int np,int nu,int nn,ObjRef* r) {
    r->uv=r->n=-1;
    if (!obj_index(&word,np,&r->p)) return false;
    if (!*word) return true;
    if (*word++!='/') return false;
    if (*word!='/') {
        if (!obj_index(&word,nu,&r->uv)) return false;
        if (!*word) return true;
    }
    return *word++=='/' && obj_index(&word,nn,&r->n) && !*word;
}

ENG_3D_MeshID eng3d_mesh_load_obj(ENG_3D* ctx,const char* path) {
    if (!ctx || !path || !*path) return 0;
    int slot=alloc_mesh_slot(ctx);
    if (slot<0) return 0;
    FILE* fp=fopen(path,"r");
    if (!fp) return 0;
    float (*pos)[3]=calloc(OBJ_MAX,sizeof(*pos));
    float (*nor)[3]=calloc(OBJ_MAX,sizeof(*nor));
    float (*uv)[2]=calloc(OBJ_MAX,sizeof(*uv));
    Vertex3D* verts=calloc(OBJ_VERTEX_LIMIT,sizeof(*verts));
    uint32_t* idx=malloc(OBJ_VERTEX_LIMIT*sizeof(*idx));
    ENG_3D_MeshID result=0;
    if (!pos || !nor || !uv || !verts || !idx) goto finish;

    int np=0,nn=0,nu=0,vi=0;
    char line[4096];
    while (fgets(line,sizeof(line),fp)) {
        if (!strchr(line,'\n') && !feof(fp)) goto finish;
        char *cursor=line, *kind=obj_word(&cursor);
        if (!kind) continue;
        if (!strcmp(kind,"v")) {
            if (np==OBJ_MAX || !obj_floats(&cursor,pos[np],3)) goto finish;
            ++np;
        } else if (!strcmp(kind,"vn")) {
            if (nn==OBJ_MAX || !obj_floats(&cursor,nor[nn],3)) goto finish;
            ++nn;
        } else if (!strcmp(kind,"vt")) {
            if (nu==OBJ_MAX || !obj_floats(&cursor,uv[nu],2)) goto finish;
            ++nu;
        } else if (!strcmp(kind,"f")) {
            int count=0; ObjRef first={0}, prev={0}; char* word;
            while ((word=obj_word(&cursor))) {
                ObjRef ref;
                if (!obj_ref(word,np,nu,nn,&ref)) goto finish;
                if (count==0) first=ref;
                if (count>=2) {
                    if (vi>OBJ_VERTEX_LIMIT-3) goto finish;
                    ObjRef tri[3]={first,prev,ref};
                    for (int j=0;j<3;j++) {
                        Vertex3D* v=&verts[vi];
                        memcpy(v->p,pos[tri[j].p],sizeof(v->p));
                        if (tri[j].uv>=0) memcpy(v->uv,uv[tri[j].uv],sizeof(v->uv));
                        if (tri[j].n>=0) memcpy(v->n,nor[tri[j].n],sizeof(v->n));
                        idx[vi]=(uint32_t)vi; ++vi;
                    }
                }
                prev=ref; ++count;
            }
            if (count<3) goto finish;
        }
    }
    if (ferror(fp) || vi==0) goto finish;
    Mesh3D* m=&ctx->meshes[slot];
    compute_tangents(verts,(uint32_t)vi,idx,(uint32_t)vi);
    mesh_default(m);
    compute_bounds(m,verts,(uint32_t)vi);
    upload_mesh(m,verts,(uint32_t)vi,idx,(uint32_t)vi);
    result=mesh_id_for(ctx,slot);
finish:
    fclose(fp); free(pos); free(nor); free(uv); free(verts); free(idx);
    return result;
}

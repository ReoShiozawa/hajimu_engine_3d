/**
 * include/eng_3d.h — はじむ用 3D エンジン API  v2.0.0
 *
 * SDL2 + OpenGL 3.3 Core Profile
 * Blinn-Phong + 法線マップ + シャドウマップ(PCF) + スポットライト
 * フォグ, スカイボックス, パーティクル, シーングラフ, アニメーション,
 * レイキャスト, ポストプロセス(ブルーム)
 *
 * Copyright (c) 2026 Reo Shiozawa — MIT License
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ── 不透明構造体 ──────────────────────────────────────*/
typedef struct ENG_3D ENG_3D;

/* ── ID 型 ─────────────────────────────────────────────*/
typedef int ENG_3D_MeshID;     /* opaque; 0=無効。破壊したIDは再使用しない */
typedef int ENG_3D_TexID;      /* 1-origin; 0=なし */
typedef int ENG_3D_EmitterID;  /* 1-origin; 0=無効 */
typedef int ENG_3D_NodeID;     /* 1-origin; 0=無効 */
typedef int ENG_3D_AnimID;     /* 1-origin; 0=無効 */

/* ── 上限 ──────────────────────────────────────────────*/
#define ENG_3D_MAX_MESHES    256
#define ENG_3D_MAX_TEXTURES  128
#define ENG_3D_MAX_LIGHTS      8   /* ポイントライト */
#define ENG_3D_MAX_SPOTS       4   /* スポットライト */
#define ENG_3D_MAX_EMITTERS   16
#define ENG_3D_MAX_NODES     512
#define ENG_3D_MAX_ANIMS      32

/* ── レイキャスト結果 ──────────────────────────────────*/
typedef struct {
    bool  hit;
    float x, y, z;            /* ヒット座標 */
    float nx, ny, nz;         /* 法線 */
    float dist;               /* 距離 */
    ENG_3D_MeshID mesh_id;
} ENG_3D_RayHit;

/* ── AABB ─────────────────────────────────────────────*/
typedef struct {
    float min[3];
    float max[3];
} ENG_3D_AABB;

/* ══════════════════════════════════════════════════════
 * ライフサイクル
 * ══════════════════════════════════════════════════════*/
ENG_3D* eng3d_create(const char* title, int w, int h);
ENG_3D* eng3d_create_hidden(int w,int h);
bool eng3d_make_current(ENG_3D*);
void eng3d_set_visible(ENG_3D*,bool visible);
void    eng3d_destroy(ENG_3D* ctx);
bool    eng3d_update(ENG_3D* ctx);
float   eng3d_delta(ENG_3D* ctx);
int     eng3d_fps(ENG_3D* ctx);
int     eng3d_width(ENG_3D* ctx);
int     eng3d_height(ENG_3D* ctx);

/* ══════════════════════════════════════════════════════
 * カメラ
 * ══════════════════════════════════════════════════════*/
void eng3d_cam_perspective(ENG_3D* ctx, float fov_deg, float near_z, float far_z);
bool eng3d_cam_ortho(ENG_3D* ctx, float height, float near_z, float far_z);
void eng3d_cam_pos(ENG_3D* ctx, float x, float y, float z);
void eng3d_cam_target(ENG_3D* ctx, float tx, float ty, float tz);
void eng3d_cam_lookat(ENG_3D* ctx,
                       float ex, float ey, float ez,
                       float tx, float ty, float tz);
/* カメラの front/right/up ベクトルを取得 */
void eng3d_cam_vectors(ENG_3D* ctx,
                        float* fx, float* fy, float* fz,   /* front  */
                        float* rx, float* ry, float* rz,   /* right  */
                        float* ux, float* uy, float* uz);  /* up     */

/* ══════════════════════════════════════════════════════
 * ライティング
 * ══════════════════════════════════════════════════════*/
void eng3d_ambient(ENG_3D* ctx, float r, float g, float b);
void eng3d_dir_light(ENG_3D* ctx,
                      float dx, float dy, float dz,
                      float r, float g, float b);
/** ポイントライト  slot=0..7  radius=0 で無効 */
void eng3d_point_light(ENG_3D* ctx, int slot,
                        float x, float y, float z,
                        float r, float g, float b,
                        float radius);
/** スポットライト  slot=0..3  cutoff/outer=コーン角(度) */
void eng3d_spot_light(ENG_3D* ctx, int slot,
                       float x, float y, float z,
                       float dx, float dy, float dz,
                       float r, float g, float b,
                       float radius,
                       float cutoff_deg, float outer_deg);
void eng3d_spot_light_off(ENG_3D* ctx, int slot);

/* ══════════════════════════════════════════════════════
 * シャドウマッピング
 * ══════════════════════════════════════════════════════*/
void eng3d_shadow_enable(ENG_3D* ctx, bool on);
void eng3d_shadow_bias(ENG_3D* ctx, float bias);
void eng3d_shadow_size(ENG_3D* ctx, float ortho_size);  /* 平行光源の正射影範囲 */

/* ══════════════════════════════════════════════════════
 * フォグ
 * ══════════════════════════════════════════════════════*/
void eng3d_fog_enable(ENG_3D* ctx, bool on);
/** mode: 0=線形, 1=指数(exp), 2=指数2(exp2) */
void eng3d_fog(ENG_3D* ctx, float r, float g, float b,
                int mode, float start, float end, float density);

/* ══════════════════════════════════════════════════════
 * スカイボックス
 * ══════════════════════════════════════════════════════*/
/** 6 面画像(+X,-X,+Y,-Y,+Z,-Z)をロードしてスカイボックスを設定 */
bool eng3d_skybox_load(ENG_3D* ctx,
                        const char* px, const char* nx,
                        const char* py, const char* ny,
                        const char* pz, const char* nz);
void eng3d_skybox_draw(ENG_3D* ctx);
void eng3d_skybox_unload(ENG_3D* ctx);

/* ══════════════════════════════════════════════════════
 * メッシュ
 * ══════════════════════════════════════════════════════*/
/* ローカル座標の表示三角形。精密なCAD曲面・寸法を表すものではない。 */
typedef struct { float pos[3], normal[3], rgba[4]; } ENG_3D_DisplayVertex;
#define ENG_3D_MAX_DYNAMIC_VERTICES 250000u
#define ENG_3D_MAX_DYNAMIC_INDICES 1500000u
ENG_3D_MeshID eng3d_mesh_indexed(ENG_3D*, const ENG_3D_DisplayVertex*, uint32_t,
                                  const uint32_t*, uint32_t);
bool eng3d_mesh_update_vertices(ENG_3D*, ENG_3D_MeshID, uint32_t first,
                                const ENG_3D_DisplayVertex*, uint32_t count);
bool eng3d_mesh_update_triangles(ENG_3D*, ENG_3D_MeshID, uint32_t first_triangle,
                                 const uint32_t*, uint32_t index_count);
typedef struct {
    uint32_t index_bytes; /* GPU上のindex 1個の大きさ（2または4） */
    uint64_t resident_bytes, uploaded_bytes, upload_calls; /* GPUの頂点/indexデータのみ */
} ENG_3D_MeshTransfer;
bool eng3d_mesh_transfer(ENG_3D*, ENG_3D_MeshID, ENG_3D_MeshTransfer*);
/* 最も近い前方交差の三角形番号 (0起点、ミスは -1)。distance は正規化した距離。 */
int eng3d_mesh_pick_local(ENG_3D*, ENG_3D_MeshID, const float origin[3],
                          const float direction[3], double* distance);
ENG_3D_MeshID eng3d_mesh_cube(ENG_3D* ctx, float w, float h, float d);
ENG_3D_MeshID eng3d_mesh_sphere(ENG_3D* ctx, float r, int slices, int stacks);
ENG_3D_MeshID eng3d_mesh_plane(ENG_3D* ctx, float w, float d);
ENG_3D_MeshID eng3d_mesh_cylinder(ENG_3D* ctx, float r, float h, int segs);
ENG_3D_MeshID eng3d_mesh_capsule(ENG_3D* ctx, float r, float h, int segs);
ENG_3D_MeshID eng3d_mesh_torus(ENG_3D* ctx, float R, float r, int segsR, int segsr);
ENG_3D_MeshID eng3d_mesh_load_obj(ENG_3D* ctx, const char* path);
void           eng3d_mesh_destroy(ENG_3D* ctx, ENG_3D_MeshID id);
int            eng3d_mesh_vertex_count(ENG_3D* ctx, ENG_3D_MeshID id);
ENG_3D_AABB    eng3d_mesh_bounds(ENG_3D* ctx, ENG_3D_MeshID id);

/* 表示用UV・接線と、三角形範囲に対応する材質。範囲は全三角形を順に覆うこと。 */
typedef struct { float uv[2], tangent[4]; } ENG_3D_SurfaceVertex;
typedef struct {
    uint32_t first_triangle, count;
    float rgba[4], metallic, roughness, emissive[3];
    ENG_3D_TexID albedo, normal_map;
} ENG_3D_SurfaceGroup;
/* 初回のUV/接線登録は全頂点を指定。以後、任意の部分範囲のみ更新できる。 */
bool eng3d_mesh_surface(ENG_3D*, ENG_3D_MeshID, uint32_t first,
                        const ENG_3D_SurfaceVertex*, uint32_t count);
bool eng3d_mesh_materials(ENG_3D*, ENG_3D_MeshID, const ENG_3D_SurfaceGroup*, uint32_t count);

/* ══════════════════════════════════════════════════════
 * 独立オフスクリーンビューポート
 * ══════════════════════════════════════════════════════*/
#define ENG_3D_VIEW_LIMIT 4096
#define ENG_3D_VIEW_SLOTS 8 /* defaultを含む。全スロットの画素数合計はMAX_PIXELS以下 */
#define ENG_3D_VIEW_MAX_PIXELS 4194304
typedef struct {
    /* 列優先のアフィン行列。右手系。object_id: 1..16777215、0は背景予約。 */
    float model[16], tint[4];
    uint32_t object_id;
    ENG_3D_MeshID mesh_id;
} ENG_3D_ViewInstance;
typedef struct {
    float background[4], clip_plane[4]; /* world側の dot(plane,(x,y,z,1)) >= 0 を残す */
    bool clip_enabled, backface_cull;
    int mode; /* 0=照明付き、1=平坦色、2=ワイヤーフレーム、3=X線風、4=可視稜線（表示三角形） */
} ENG_3D_ViewOptions;
typedef struct {
    uint32_t object_id, triangle; /* triangleは0始まり。有効なobject_idがなければ0 */
    float depth;                 /* window depth [0,1]、背景1 */
} ENG_3D_ViewPick;
typedef struct {
    uint32_t visible_instances, draw_calls;
    uint64_t instance_upload_bytes; /* 今回フレームの配置buffer転送量 */
    uint64_t target_bytes;          /* RGBA8+RG32UI+depth24/stencil相当の論理サイズ */
} ENG_3D_ViewStats;
bool eng3d_view_render(ENG_3D*, int width, int height, const ENG_3D_ViewOptions*,
                        const ENG_3D_ViewInstance*, uint32_t count, ENG_3D_ViewStats*);
bool eng3d_view_pick(ENG_3D*, int x, int y, ENG_3D_ViewPick*);
bool eng3d_view_rgba(ENG_3D*, int x, int y, int width, int height, uint8_t*, size_t bytes);
bool eng3d_view_save_png(ENG_3D*, const char* path); /* 新規ファイルのみ。背景alphaを維持 */
void eng3d_view_release(ENG_3D*);
/* 同じGL contextのメッシュを共有する独立表示面。0は既定ビュー、作成失敗も0。
 * 取得済みIDは閉じた後に再使用しない。既存のview API/カメラ操作は選択中のビューに作用。 */
uint32_t eng3d_view_create(ENG_3D*);
bool eng3d_view_select(ENG_3D*, uint32_t id);
bool eng3d_view_close(ENG_3D*, uint32_t id);
uint32_t eng3d_view_active(ENG_3D*);
typedef struct { float eye[3], target[3], fov, near_z, far_z, ortho_height; } ENG_3D_ViewCamera;
bool eng3d_view_camera_get(ENG_3D*, ENG_3D_ViewCamera*);
bool eng3d_view_camera_restore(ENG_3D*, const ENG_3D_ViewCamera*);
uint32_t eng3d_view_snapshot(ENG_3D*); /* 0=未描画/幾何変更済み */
bool eng3d_view_pick_frame(ENG_3D*, uint32_t frame, int x, int y, ENG_3D_ViewPick*);
/* 矩形内の表示済み配置IDを昇順で返す。失敗=-1、背景は除外。 */
int eng3d_view_objects(ENG_3D*,int x,int y,int w,int h,uint32_t* ids,uint32_t capacity);
typedef struct {
    uint32_t object_id,triangle;
    unsigned kind,vertex_a,vertex_b; /* kind: 0=face, 1=edge, 2=vertex。vertexは三角形内の番号 */
    double pixel_distance,world[3];
} ENG_3D_ViewFeature;
/* ピクセルの可視三角形から辺/頂点候補を得る。厳密BRepではない。 */
bool eng3d_view_feature(ENG_3D*,int x,int y,double tolerance_px,ENG_3D_ViewFeature*);
/* CAD/文書の外部ID（0=紐付けなし）。面/稜線は表示三角形ごとの対応表。
 * indexを更新した時は全対応を無効化。新しい対応表を再設定する。 */
bool eng3d_mesh_semantics(ENG_3D*,ENG_3D_MeshID,const uint32_t* face_ids,uint32_t faces,
                           const uint32_t* edge_ids,uint32_t edges,const uint32_t* vertex_ids,uint32_t vertices);
typedef struct {
    ENG_3D_ViewFeature display;
    uint32_t face_id,feature_id;
} ENG_3D_SemanticPick;
bool eng3d_view_semantic_pick(ENG_3D*,int x,int y,double tolerance_px,ENG_3D_SemanticPick*);
bool eng3d_view_semantic_pick_frame(ENG_3D*,uint32_t frame,int x,int y,double tolerance_px,ENG_3D_SemanticPick*);
typedef struct {
    uint32_t object_id,triangle,face_id;
    double distance,world[3];
} ENG_3D_CycleHit;
/* 閉じた凸・2manifoldの表示三角形から切断面を構築。戻り0は未対応・交差なし・不正。
 * local_plane: >=0側を保持。area/perimeterは生成前のdouble輪郭、meshは微小inside bias付き。 */
typedef struct { uint32_t polygon_vertices; double area,perimeter,display_bias; } ENG_3D_SectionStats;
ENG_3D_MeshID eng3d_mesh_section_cap(ENG_3D*,ENG_3D_MeshID,const double local_plane[4],
                                     const float rgba[4],ENG_3D_SectionStats*);
bool eng3d_mesh_prepare_pick(ENG_3D*,ENG_3D_MeshID);
/* GPUで描いた配置の動的三角形候補を、レイに沿って深度順に返す。
 * -1=未評価/不正、overflowは出力capを超えたことを明示、最大256候補。 */
int eng3d_view_cycle(ENG_3D*,int x,int y,bool include_backfaces,ENG_3D_CycleHit* hits,uint32_t cap,bool* overflow);
bool eng3d_view_world(ENG_3D*, int x, int y, double world[3]); /* 最後に描いたdepthを逆投影 */
bool eng3d_cam_orbit(ENG_3D*, float yaw_deg, float pitch_deg);
bool eng3d_cam_pan_px(ENG_3D*, int viewport_height, float dx, float dy);
bool eng3d_cam_zoom_at(ENG_3D*, int w, int h, float x, float y, float factor);
bool eng3d_cam_fit(ENG_3D*, ENG_3D_AABB, float aspect, float margin);
bool eng3d_cam_standard(ENG_3D*, int view); /* ±Z,±X,±Y,斜視:0..6 */
/* 軸拘束・面拘束のドラッグ差分（レイはworld座標）。判定・履歴は呼出側が管理。 */
bool eng3d_drag_axis(const float pivot[3], const float axis[3], const float ray_origin[3],
                     const float ray_dir[3], double* parameter);
bool eng3d_drag_plane(const float pivot[3], const float normal[3], const float ray_origin[3],
                      const float ray_dir[3], double position[3]);
/* ══════════════════════════════════════════════════════
 * テクスチャ
 * ══════════════════════════════════════════════════════*/
ENG_3D_TexID eng3d_tex_load(ENG_3D* ctx, const char* path);
void         eng3d_tex_destroy(ENG_3D* ctx, ENG_3D_TexID id);

/* ══════════════════════════════════════════════════════
 * マテリアル
 * ══════════════════════════════════════════════════════*/
void eng3d_mesh_color(ENG_3D* ctx, ENG_3D_MeshID id, float r, float g, float b, float a);
void eng3d_mesh_texture(ENG_3D* ctx, ENG_3D_MeshID id, ENG_3D_TexID tex_id);
void eng3d_mesh_normal_map(ENG_3D* ctx, ENG_3D_MeshID id, ENG_3D_TexID tex_id);
void eng3d_mesh_specular(ENG_3D* ctx, ENG_3D_MeshID id, float intensity, float shininess);
void eng3d_mesh_emissive(ENG_3D* ctx, ENG_3D_MeshID id, float r, float g, float b, float intensity);
void eng3d_mesh_wireframe(ENG_3D* ctx, ENG_3D_MeshID id, bool on);
void eng3d_mesh_cast_shadow(ENG_3D* ctx, ENG_3D_MeshID id, bool on);
void eng3d_mesh_receive_shadow(ENG_3D* ctx, ENG_3D_MeshID id, bool on);
void eng3d_mesh_transparent(ENG_3D* ctx, ENG_3D_MeshID id, bool on);

/* ══════════════════════════════════════════════════════
 * 描画
 * ══════════════════════════════════════════════════════*/
void eng3d_begin(ENG_3D* ctx, float r, float g, float b);
void eng3d_draw(ENG_3D* ctx, ENG_3D_MeshID mesh_id,
                 float px, float py, float pz,
                 float rx, float ry, float rz,
                 float sx, float sy, float sz);
void eng3d_end(ENG_3D* ctx);

/* ══════════════════════════════════════════════════════
 * ポストプロセス — ブルーム
 * ══════════════════════════════════════════════════════*/
void eng3d_bloom_enable(ENG_3D* ctx, bool on);
void eng3d_bloom_threshold(ENG_3D* ctx, float threshold);
void eng3d_bloom_intensity(ENG_3D* ctx, float intensity);

/* ══════════════════════════════════════════════════════
 * パーティクルシステム
 * ══════════════════════════════════════════════════════*/
ENG_3D_EmitterID eng3d_emitter_create(ENG_3D* ctx, int max_particles);
void             eng3d_emitter_destroy(ENG_3D* ctx, ENG_3D_EmitterID id);
void             eng3d_emitter_pos(ENG_3D* ctx, ENG_3D_EmitterID id, float x, float y, float z);
void             eng3d_emitter_rate(ENG_3D* ctx, ENG_3D_EmitterID id, float rate);   /* 個/秒 */
void             eng3d_emitter_life(ENG_3D* ctx, ENG_3D_EmitterID id, float mn, float mx);
void             eng3d_emitter_velocity(ENG_3D* ctx, ENG_3D_EmitterID id,
                                         float vx, float vy, float vz, float spread);
void             eng3d_emitter_gravity(ENG_3D* ctx, ENG_3D_EmitterID id, float gx, float gy, float gz);
void             eng3d_emitter_color(ENG_3D* ctx, ENG_3D_EmitterID id, float r, float g, float b, float a);
void             eng3d_emitter_color_end(ENG_3D* ctx, ENG_3D_EmitterID id, float r, float g, float b, float a);
void             eng3d_emitter_size(ENG_3D* ctx, ENG_3D_EmitterID id, float start, float end);
void             eng3d_emitter_texture(ENG_3D* ctx, ENG_3D_EmitterID id, ENG_3D_TexID tex);
void             eng3d_emitter_active(ENG_3D* ctx, ENG_3D_EmitterID id, bool on);
void             eng3d_emitter_burst(ENG_3D* ctx, ENG_3D_EmitterID id, int count);
void             eng3d_emitter_update_draw(ENG_3D* ctx, ENG_3D_EmitterID id);

/* ══════════════════════════════════════════════════════
 * シーングラフ (ノード)
 * ══════════════════════════════════════════════════════*/
ENG_3D_NodeID eng3d_node_create(ENG_3D* ctx);
void          eng3d_node_destroy(ENG_3D* ctx, ENG_3D_NodeID id);
void          eng3d_node_parent(ENG_3D* ctx, ENG_3D_NodeID child, ENG_3D_NodeID parent);
void          eng3d_node_mesh(ENG_3D* ctx, ENG_3D_NodeID id, ENG_3D_MeshID mesh);
void          eng3d_node_pos(ENG_3D* ctx, ENG_3D_NodeID id, float x, float y, float z);
void          eng3d_node_rot(ENG_3D* ctx, ENG_3D_NodeID id, float x, float y, float z);
void          eng3d_node_scale(ENG_3D* ctx, ENG_3D_NodeID id, float x, float y, float z);
void          eng3d_node_active(ENG_3D* ctx, ENG_3D_NodeID id, bool on);
void          eng3d_node_draw(ENG_3D* ctx, ENG_3D_NodeID id);
void          eng3d_node_world_pos(ENG_3D* ctx, ENG_3D_NodeID id, float* x, float* y, float* z);

/* ══════════════════════════════════════════════════════
 * キーフレームアニメーション
 * ══════════════════════════════════════════════════════*/
ENG_3D_AnimID eng3d_anim_create(ENG_3D* ctx);
void          eng3d_anim_destroy(ENG_3D* ctx, ENG_3D_AnimID id);
void          eng3d_anim_key_pos(ENG_3D* ctx, ENG_3D_AnimID id, float t, float x, float y, float z);
void          eng3d_anim_key_rot(ENG_3D* ctx, ENG_3D_AnimID id, float t, float x, float y, float z);
void          eng3d_anim_key_scale(ENG_3D* ctx, ENG_3D_AnimID id, float t, float x, float y, float z);
void          eng3d_anim_play(ENG_3D* ctx, ENG_3D_AnimID id);
void          eng3d_anim_stop(ENG_3D* ctx, ENG_3D_AnimID id);
void          eng3d_anim_loop(ENG_3D* ctx, ENG_3D_AnimID id, bool on);
void          eng3d_anim_seek(ENG_3D* ctx, ENG_3D_AnimID id, float t);
void          eng3d_anim_update(ENG_3D* ctx, ENG_3D_AnimID id, float delta);
/** 現在時刻の TRS を取得 */
void          eng3d_anim_get_pos  (ENG_3D* ctx, ENG_3D_AnimID id, float* x, float* y, float* z);
void          eng3d_anim_get_rot  (ENG_3D* ctx, ENG_3D_AnimID id, float* x, float* y, float* z);
void          eng3d_anim_get_scale(ENG_3D* ctx, ENG_3D_AnimID id, float* x, float* y, float* z);
bool          eng3d_anim_is_playing(ENG_3D* ctx, ENG_3D_AnimID id);

/* ══════════════════════════════════════════════════════
 * レイキャスト
 * ══════════════════════════════════════════════════════*/
/** スクリーン座標からレイを飛ばして全メッシュの AABB テスト */
ENG_3D_RayHit eng3d_raycast_screen(ENG_3D* ctx, float sx, float sy);
/** ワールド座標 + 方向でレイを飛ばす */
ENG_3D_RayHit eng3d_raycast(ENG_3D* ctx,
                              float ox, float oy, float oz,
                              float dx, float dy, float dz);
bool           eng3d_aabb_overlap(ENG_3D_AABB a, ENG_3D_AABB b);
ENG_3D_AABB    eng3d_aabb_transform(ENG_3D_AABB aabb,
                                     float px, float py, float pz,
                                     float rx, float ry, float rz,
                                     float sx, float sy, float sz);

/* ══════════════════════════════════════════════════════
 * 入力
 * ══════════════════════════════════════════════════════*/
bool  eng3d_key(ENG_3D* ctx, int sdl_scancode);
bool  eng3d_key_down(ENG_3D* ctx, int sdl_scancode);  /* このフレームで押した */
bool  eng3d_key_up(ENG_3D* ctx, int sdl_scancode);    /* このフレームで離した */
float eng3d_mouse_x(ENG_3D* ctx);
float eng3d_mouse_y(ENG_3D* ctx);
float eng3d_mouse_dx(ENG_3D* ctx);
float eng3d_mouse_dy(ENG_3D* ctx);
bool  eng3d_mouse_btn(ENG_3D* ctx, int btn);           /* 1=左 2=中 3=右 */
bool  eng3d_mouse_btn_down(ENG_3D* ctx, int btn);
void  eng3d_mouse_relative(ENG_3D* ctx, bool on);     /* SDL 相対モード */
float eng3d_scroll(ENG_3D* ctx);                       /* マウスホイール */

#ifdef __cplusplus
}
#endif

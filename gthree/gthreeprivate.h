#ifndef __GTHREE_PRIVATE_H__
#define __GTHREE_PRIVATE_H__

#include "config.h"
#include "gthreeprogramprivate.h"
#include "gthreeresourceprivate.h"
#include <gthree/gthreeobject.h>
#include "gthreerawtexture.h"
#include <gthree/gthreelight.h>
#include <gthree/gthreegeometry.h>
#include <gthree/gthreeinterpolant.h>
#include <gthree/gthreekeyframetrack.h>
#include <gthree/gthreeanimationclip.h>
#include <gthree/gthreerendertarget.h>
#include <gthree/gthreemesh.h>
#include <gthree/gthreeinstancedmesh.h>
#include <gthree/gthreeskinnedmesh.h>
#include <gthree/gthreesprite.h>
#include <gthree/gthreelightshadow.h>
#include <gthree/gthreedirectionallightshadow.h>
#include <gthree/gthreespotlightshadow.h>
#include <json-glib/json-glib.h>

#define GTHREE_QUARK(name) gthree_uniform_##name##_quark ()
#define GTHREE_DEFINE_QUARK(name)                                                                  \
  G_GNUC_INTERNAL GQuark gthree_uniform_##name##_quark (void) G_GNUC_CONST;
#include "gthreeuniformquarks.inc"
#undef GTHREE_DEFINE_QUARK

void gthree_shader_update_uniform_locations_for_program (GthreeShader *shader,
                                                         GthreeProgram *program);
GthreeShader *gthree_get_shader_from_library (const char *name);
void gthree_uniforms_add (GthreeUniforms *uniforms, GthreeUniform *uniform);
void gthree_uniforms_add_definitions (GthreeUniforms *uniforms,
                                      GthreeUniformsDefinition *element,
                                      int len);
void gthree_uniforms_load (GthreeUniforms *uniforms, GthreeRenderer *renderer);
void gthree_uniforms_update_texture_transforms (GthreeUniforms *uniforms);
void gthree_uniform_set_location (GthreeUniform *uniform, int location);
void gthree_uniform_load (GthreeUniform *uniform, GthreeRenderer *renderer);
GthreeUniforms *gthree_get_uniforms_from_library (const char *name);

typedef struct {
  GthreeTexture *texture;
  float scale;
} GthreeBumpMap;

typedef struct {
  GthreeTexture *texture;
  graphene_vec2_t scale;
} GthreeNormalMap;

void gthree_bump_map_set_params (const GthreeBumpMap *map,
                                 GthreeMeshMaterial *material,
                                 GthreeProgramParameters *params);
void gthree_bump_map_set_uniforms (const GthreeBumpMap *map,
                                   GthreeRenderer *renderer,
                                   GthreeUniforms *uniforms);
void gthree_normal_map_set_params (const GthreeNormalMap *map,
                                   GthreeNormalMapType type,
                                   GthreeProgramParameters *params);
void gthree_normal_map_set_uniforms (const GthreeNormalMap *map,
                                     GthreeRenderer *renderer,
                                     GthreeUniforms *uniforms,
                                     GQuark texture_name,
                                     GQuark scale_name);

GthreeSide gthree_renderer_get_draw_side (GthreeRenderer *renderer);

void gthree_mesh_get_morphed_vertex (GthreeMesh *mesh,
                                     GthreeAttribute *position,
                                     GPtrArray *morphs,
                                     int index,
                                     graphene_vec3_t *vertex);
void gthree_raycaster_intersect_primitives (GthreeRaycaster *raycaster,
                                            GthreeObject *object,
                                            GthreeGeometry *geometry,
                                            GthreeMaterial *material,
                                            GthreeDrawMode mode,
                                            const GthreeGeometryGroup *group,
                                            GPtrArray *intersections);
float gthree_ray_get_segment_distance (const graphene_ray_t *ray,
                                       const graphene_point3d_t *a,
                                       const graphene_point3d_t *b,
                                       graphene_point3d_t *ray_point,
                                       graphene_point3d_t *segment_point);

#define GTHREE_PARAM_ALIAS ((GParamFlags) (1 << G_PARAM_USER_SHIFT))

GthreeShader *gthree_material_get_shader (GthreeMaterial *material);
gboolean gthree_material_uses_skinning (GthreeMaterial *material);
gboolean gthree_material_uses_morph_targets (GthreeMaterial *material);
void gthree_material_set_params (GthreeMaterial *material, GthreeProgramParameters *params);
void gthree_material_set_uniforms (GthreeMaterial *material,
                                   GthreeUniforms *uniforms,
                                   GthreeCamera *camera,
                                   GthreeRenderer *renderer);
void gthree_material_load_default_attribute (GthreeMaterial *material,
                                             int attribute_location,
                                             GQuark attribute);
gboolean gthree_material_needs_view_matrix (GthreeMaterial *material);
gboolean gthree_material_needs_camera_pos (GthreeMaterial *material);
gboolean gthree_material_needs_lights (GthreeMaterial *material);

/* Each hash maps to a specific program (e.g. one with some set of lights), not a particular set of uniform values (like positions/colors/etc) */
typedef struct {
  guint8 num_directional;
  guint8 num_point;
  guint8 num_spot;
  guint8 num_shadow;
  guint8 num_hemi;
  guint8 num_rect_area;
  guint8 num_dir_shadows;
  guint8 num_spot_shadows;
  guint8 num_point_shadows;
  guint8 obj_receive_shadow;
  guint8 has_light_probe;
  guint16 num_light_probe_grids;
} GthreeLightSetupHash;

void gthree_light_setup_add_shadow (GthreeLight *light,
                                    GthreeLightSetup *setup,
                                    GthreeUniforms *light_uniforms,
                                    GPtrArray *maps,
                                    GArray *matrices,
                                    GPtrArray *shadows);

struct _GthreeLightSetup {
  graphene_vec3_t ambient;
  GArray *light_probe;
  GPtrArray *light_probe_grids;
  GPtrArray *light_probe_grid_maps;
  gboolean light_has_shadow;

  /* Uniforms */
  GPtrArray *directional;
  GPtrArray *directional_shadow_map;
  GArray *directional_shadow_map_matrix;
  GPtrArray *directional_light_shadows;
  GPtrArray *point;
  GPtrArray *point_shadow_map;
  GArray *point_shadow_map_matrix;
  GPtrArray *point_light_shadows;
  GPtrArray *spot;
  GPtrArray *spot_shadow_map;
  GArray *spot_shadow_map_matrix;
  GPtrArray *spot_light_shadows;
  GPtrArray *shadow;
  GPtrArray *hemi;
  GPtrArray *rect_area;

  GthreeLightSetupHash hash;
};

struct _GthreeProgramParameters {
  guint precision : 2;          /* GthreePrecision */
  guint output_color_space : 3; /* GthreeColorSpace */
  guint raw_shader : 1;
  guint map : 1;
  guint matcap : 1;
  guint env_map : 1;
  guint env_map_mode : 3;
  guint light_map : 1;
  guint ao_map : 1;
  guint emissive_map : 1;
  guint bump_map : 1;
  guint normal_map : 1;
  guint normal_map_object_space : 1;
  guint normal_map_tangent_space : 1;
  guint displacement_map : 1;
  guint specular_map : 1;
  guint specular_color_map : 1;
  guint specular_intensity_map : 1;
  guint roughness_map : 1;
  guint metalness_map : 1;
  guint gradient_map : 1;
  guint alpha_map : 1;
  guint alpha_hash : 1;
  guint combine : 2;
  guint vertex_colors : 1;
  guint vertex_alphas : 1;
  guint vertex_tangents : 1;
  guint vertex_uv1s : 1;
  guint vertex_uv2s : 1;
  guint vertex_uv3s : 1;
  guint points_uvs : 1;
  guint mesh_points : 1;
  guint mesh_unlit_primitive : 1;
  guint fog : 1;
  guint use_fog : 1;
  guint fog_exp : 1;
  guint flat_shading : 1;
  guint size_attenuation : 1;
  guint logarithmic_depth_buffer : 1;
  guint skinning : 1;
  guint instancing : 1;
  guint instancing_color : 1;
  guint instancing_morph : 1;
  guint batching : 1;
  guint batching_multi_draw : 1;
  guint morph_targets : 1;
  guint morph_normals : 1;
  guint morph_tangents : 1;
  guint morph_colors : 1;
  guint premultiplied_alpha : 1;
  guint shadow_map_enabled : 1;
  guint shadow_map_type : 2;
  guint tone_mapping : 3;
  guint double_sided : 1;
  guint flip_sided : 1;
  guint depth_packing : 3;
  guint dithering : 1;
  guint alpha_to_coverage : 1;
  guint opaque : 1;

  /* Advanced PBR material features */
  guint diffuse_roughness : 1;
  guint diffuse_roughness_map : 1;
  guint retroreflectivity : 1;
  guint anisotropy : 1;
  guint anisotropy_map : 1;
  guint clearcoat : 1;
  guint clearcoat_map : 1;
  guint clearcoat_roughness_map : 1;
  guint clearcoat_normal_map : 1;
  guint dispersion : 1;
  guint iridescence : 1;
  guint iridescence_map : 1;
  guint iridescence_thickness_map : 1;
  guint sheen : 1;
  guint sheen_color_map : 1;
  guint sheen_roughness_map : 1;
  guint transmission : 1;
  guint transmission_map : 1;
  guint thickness_map : 1;

  guint alpha_test : 1;

  guint8 map_channel;
  guint8 alpha_map_channel;
  guint8 light_map_channel;
  guint8 ao_map_channel;
  guint8 emissive_map_channel;
  guint8 bump_map_channel;
  guint8 normal_map_channel;
  guint8 displacement_map_channel;
  guint8 specular_map_channel;
  guint8 specular_color_map_channel;
  guint8 specular_intensity_map_channel;
  guint8 roughness_map_channel;
  guint8 metalness_map_channel;
  guint8 gradient_map_channel;
  guint8 diffuse_roughness_map_channel;
  guint8 anisotropy_map_channel;
  guint8 clearcoat_map_channel;
  guint8 clearcoat_roughness_map_channel;
  guint8 clearcoat_normal_map_channel;
  guint8 iridescence_map_channel;
  guint8 iridescence_thickness_map_channel;
  guint8 sheen_color_map_channel;
  guint8 sheen_roughness_map_channel;
  guint8 transmission_map_channel;
  guint8 thickness_map_channel;

  float cubeuv_texel_width;
  float cubeuv_texel_height;
  float cubeuv_max_mip;
  float envmap_max_lod;
  guint envmap_pmrem : 1;
  guint light_probe : 1;

  guint16 num_dir_lights;
  guint16 num_point_lights;
  guint16 num_spot_lights;
  guint16 num_hemi_lights;
  guint16 num_rect_area_lights;
  guint16 num_light_probe_grids;

  guint16 num_dir_light_shadows;
  guint16 num_point_light_shadows;
  guint16 num_spot_light_shadows;

  guint16 num_clipping_planes;
  guint16 num_clip_intersection;

  guint16 morph_targets_count;
  guint8 morph_texture_stride;
};

struct _GthreeMaterialProperties {
  GthreeProgram *program;   /* Owned by the renderer's program cache */
  GthreeUniforms *uniforms; /* Borrowed from program_uniforms */
  GHashTable *program_uniforms;
  gboolean use_clipping;
  GthreeShader *source_shader;
  GthreeUniforms *source_uniforms; /* Owned by the material's shader */
  guint64 uniforms_version;
  GthreeFog *fog; /* Not owned, only use while valid for the owning renderer */
  GthreeLightSetupHash light_hash;
  GthreeProgramParameters parameters;
  guint64 material_version;
  guint64 shader_version;
};

guint64 gthree_shader_get_version (GthreeShader *shader);

gboolean gthree_uniform_is_array (GthreeUniform *uniform);
GthreeUniform *gthree_uniform_newq (GQuark name, GthreeUniformType type);

GthreeRenderList *gthree_render_list_new (void);
void gthree_render_list_free (GthreeRenderList *list);
void gthree_render_list_init (GthreeRenderList *list);
void gthree_render_list_push (GthreeRenderList *list,
                              GthreeObject *object,
                              GthreeGeometry *geometry,
                              GthreeMaterial *material,
                              GthreeGeometryGroup *group);
void gthree_render_list_sort (GthreeRenderList *list);

guint32 gthree_renderer_get_resource_id (GthreeRenderer *renderer);
gboolean gthree_renderer_is_active (GthreeRenderer *renderer);
const graphene_rect_t *gthree_renderer_get_current_viewport (GthreeRenderer *renderer);

gboolean gthree_cube_camera_update_checked (GthreeCubeCamera *cube_camera,
                                            GthreeRenderer *renderer,
                                            GthreeScene *scene,
                                            GError **error);
GthreeCubeCamera *gthree_renderer_new_hdr_cube_camera (GthreeRenderer *renderer,
                                                       float near,
                                                       float far,
                                                       int size,
                                                       GError **error);
gboolean gthree_renderer_capture_cube (GthreeRenderer *renderer,
                                       GthreeCubeCamera *camera,
                                       GthreeScene *scene,
                                       GError **error);
GBytes *gthree_cube_texture_get_face_bytes (GthreeCubeTexture *cube,
                                           int face,
                                           gsize *stride,
                                           GthreeMemoryFormat *format);
gboolean gthree_light_probe_project_render_target (GthreeRenderer *renderer,
                                                    GthreeRenderTarget *target,
                                                    graphene_vec3_t *coefficients,
                                                    GError **error);

void gthree_renderer_update_window_framebuffer (GthreeRenderer *renderer);
guint64 gthree_renderer_next_allocation_id (GthreeRenderer *renderer);
guint64 gthree_resource_get_allocation_id (GthreeResource *resource, GthreeRenderer *renderer);
void gthree_resource_update_allocation_id (GthreeResource *resource, GthreeRenderer *renderer);
guint64 gthree_attribute_get_buffer_allocation (GthreeAttribute *attribute,
                                                GthreeRenderer *renderer);
void gthree_resource_unrealize_all (GthreeResource *resource);
guint64 gthree_attribute_get_version (GthreeAttribute *attribute);
void gthree_renderer_mark_realized (GthreeRenderer *renderer, GthreeResource *resource);
void gthree_renderer_mark_unrealized (GthreeRenderer *renderer, GthreeResource *resource);
void gthree_resource_mark_dirty (GthreeResource *resource);
gboolean gthree_resource_get_dirty_for (GthreeResource *resource, GthreeRenderer *renderer);
void gthree_resource_mark_clean_for (GthreeResource *resource, GthreeRenderer *renderer);

guint gthree_renderer_allocate_texture_unit (GthreeRenderer *renderer);
GthreeColorSpace gthree_renderer_get_output_color_space (GthreeRenderer *renderer);

typedef struct {
  guint gl_format;
  guint gl_type;
  guint gl_internal_format;
  guint gl_internal_format_srgb;
} GthreeGLFormatInfo;

void gthree_memory_format_to_gl (GthreeMemoryFormat format, GthreeGLFormatInfo *info);
int gthree_memory_format_bytes_per_pixel (GthreeMemoryFormat format);
gboolean gthree_memory_format_needs_bgra_swizzle (GthreeMemoryFormat format);
void gthree_expand_rgb_to_rgba (guchar *dst,
                                const guchar *src,
                                guint width,
                                guint height,
                                gsize stride,
                                gboolean flip_y);
void gthree_swizzle_bgra_to_rgba (guchar *dst,
                                  const guchar *src,
                                  guint width,
                                  guint height,
                                  gsize stride,
                                  gboolean flip_y);

void gthree_texture_setup_framebuffer (GthreeTexture *texture,
                                       GthreeRenderer *renderer,
                                       int width,
                                       int height,
                                       guint framebuffer,
                                       int attachement,
                                       int texture_target);

void gthree_texture_set_max_mip_level (GthreeTexture *texture, int level);
int gthree_texture_get_max_mip_level (GthreeTexture *texture);
void gthree_texture_set_mip_levels (GthreeTexture *texture, int levels);
int gthree_texture_get_mip_levels (GthreeTexture *texture);
void gthree_texture_set_is_pmrem (GthreeTexture *texture, gboolean is_pmrem);
gboolean gthree_texture_get_is_pmrem (GthreeTexture *texture);
void gthree_texture_set_depth_compare (GthreeTexture *texture, gboolean compare);
gboolean gthree_texture_get_depth_compare (GthreeTexture *texture);
void gthree_texture_load (GthreeTexture *texture, GthreeRenderer *renderer, int slot);
gboolean gthree_texture_get_needs_update (GthreeTexture *texture, GthreeRenderer *renderer);
void gthree_texture_bind (GthreeTexture *texture, GthreeRenderer *renderer, int slot, int target);
void gthree_texture_set_parameters (guint texture_type, GthreeTexture *texture);

guint gthree_render_target_get_gl_framebuffer (GthreeRenderTarget *target,
                                               GthreeRenderer *renderer);
guint gthree_render_target_get_gl_draw_framebuffer (GthreeRenderTarget *target,
                                                    GthreeRenderer *renderer);
void gthree_render_target_mark_changed (GthreeRenderTarget *target, GthreeRenderer *renderer);
void gthree_render_target_update_mipmap_auto (GthreeRenderTarget *target, GthreeRenderer *renderer);
gboolean
gthree_render_target_resolve (GthreeRenderTarget *target, GthreeRenderer *renderer, GError **error);
guint gthree_render_target_get_gl_framebuffer_for_face (GthreeRenderTarget *target,
                                                        GthreeRenderer *renderer,
                                                        int face);
gboolean
gthree_render_target_realize (GthreeRenderTarget *target, GthreeRenderer *renderer, GError **error);
gboolean gthree_render_target_prepare (GthreeRenderTarget *target,
                                       GthreeRenderer *renderer,
                                       int face,
                                       int level,
                                       GError **error);

const graphene_sphere_t *gthree_instanced_mesh_get_bounding_sphere (GthreeInstancedMesh *mesh);

int gthree_geometry_get_max_instance_count (GthreeGeometry *geometry);

void gthree_geometry_ensure_morph_texture (GthreeGeometry *geometry);
GthreeRawTexture *gthree_geometry_get_morph_texture (GthreeGeometry *geometry);
int gthree_geometry_get_morph_texture_width (GthreeGeometry *geometry);
int gthree_geometry_get_morph_texture_height (GthreeGeometry *geometry);
int gthree_geometry_get_morph_target_count (GthreeGeometry *geometry);
int gthree_geometry_get_morph_texture_stride (GthreeGeometry *geometry);

GthreeGeometry *gthree_geometry_parse_json (JsonObject *object, GError **error);
void gthree_geometry_update (GthreeGeometry *geometry, GthreeRenderer *renderer);
GList *gthree_geometry_get_attribute_names (GthreeGeometry *geometry);
void gthree_geometry_fill_render_list (GthreeGeometry *geometry,
                                       GthreeRenderList *list,
                                       GthreeMaterial *material,
                                       GPtrArray *materials,
                                       GthreeObject *object);

gboolean gthree_light_setup_hash_equal (GthreeLightSetupHash *a, GthreeLightSetupHash *b);
void gthree_light_set_shadow (GthreeLight *light, GthreeLightShadow *shadow);

void
gthree_skinned_mesh_transform_vertex (GthreeSkinnedMesh *mesh, int index, graphene_vec3_t *vertex);
void gthree_skeleton_update (GthreeSkeleton *skeleton);
float *gthree_skeleton_get_bone_matrices (GthreeSkeleton *skeleton);
const graphene_matrix_t *gthree_skeleton_get_bone_inverse (GthreeSkeleton *skeleton, int index);
GthreeRawTexture *gthree_skeleton_get_bone_texture (GthreeSkeleton *skeleton);
int gthree_skeleton_get_bone_texture_size (GthreeSkeleton *skeleton);

void gthree_light_setup (GthreeLight *light, GthreeCamera *camera, GthreeLightSetup *setup);

GthreeLightShadow *gthree_light_shadow_new (GthreeCamera *camera);
void gthree_light_shadow_set_map (GthreeLightShadow *shadow, GthreeRenderTarget *map);
GthreeShadowMapType gthree_light_shadow_get_map_type (GthreeLightShadow *shadow);
void gthree_light_shadow_set_map_type (GthreeLightShadow *shadow, GthreeShadowMapType type);
graphene_matrix_t *gthree_light_shadow_get_matrix (GthreeLightShadow *shadow);

GthreeDirectionalLightShadow *gthree_directional_light_shadow_new (void);

GthreeSpotLightShadow *gthree_spot_light_shadow_new (void);
void gthree_spot_light_shadow_update (GthreeSpotLightShadow *shadow,
                                      GthreeSpotLight *light,
                                      int width,
                                      int height);

typedef struct _GthreeMaterialCache GthreeMaterialCache;
GthreeMaterialCache *gthree_material_cache_new (void);
void gthree_material_cache_free (GthreeMaterialCache *cache);
GthreeMaterialProperties *gthree_material_cache_get (GthreeMaterialCache *cache,
                                                     GthreeMaterial *material);
GthreeMaterialProperties *gthree_renderer_get_material_properties (GthreeRenderer *renderer,
                                                                   GthreeMaterial *material);
guint64 gthree_material_get_version (GthreeMaterial *material);
guint64 gthree_uniforms_get_version (GthreeUniforms *uniforms);
GthreeUniforms *gthree_uniforms_new_overlay (GthreeUniforms *source);
void gthree_uniforms_update_locations (GthreeUniforms *uniforms, GthreeProgram *program);

void gthree_perspective_camera_set_projection_offset (GthreePerspectiveCamera *perspective,
                                                      float offset);
graphene_matrix_t *gthree_camera_get_projection_matrix_for_write (GthreeCamera *camera);

void gthree_object_print_tree (GthreeObject *object, int depth);

GthreeAttribute *gthree_attribute_parse_json (JsonObject *root,
                                              const char *name,
                                              int default_item_size,
                                              GError **error);

/* These are valid when realized */
int gthree_attribute_get_gl_buffer (GthreeAttribute *attribute, GthreeRenderer *renderer);
int gthree_attribute_get_gl_type (GthreeAttribute *attribute);
int gthree_attribute_get_gl_bytes_per_element (GthreeAttribute *attribute);

GthreeInterpolant *gthree_interpolant_create (GType type,
                                              GthreeAttributeArray *parameter_positions,
                                              GthreeAttributeArray *sample_values);
GthreeInterpolant *gthree_interpolant_create_strings (GthreeAttributeArray *times,
                                                      GPtrArray *values);
GthreeInterpolant *gthree_cubic_spline_interpolant_new (GthreeAttributeArray *times,
                                                       GthreeAttributeArray *values,
                                                       GthreeAttributeArray *tangents,
                                                       gboolean normalize);

void gthree_interpolant_copy_sample_value (GthreeInterpolant *interpolant, int index);

GthreeKeyframeTrack *gthree_keyframe_track_create (GType type,
                                                   const char *name,
                                                   GthreeAttributeArray *times,
                                                   GthreeAttributeArray *values);
GthreeKeyframeTrack *gthree_keyframe_track_create_strings (const char *name,
                                                           GthreeAttributeArray *times,
                                                           GPtrArray *values);
const char *gthree_keyframe_track_get_string_value (GthreeKeyframeTrack *track, guint index);
gboolean gthree_keyframe_track_validate_discrete_samples (const char *name,
                                                          const float *times,
                                                          guint n_keys);
void gthree_keyframe_track_set_cubic_spline (GthreeKeyframeTrack *track,
                                           GthreeAttributeArray *tangents);
GthreeKeyframeTrack *gthree_keyframe_track_new_additive (GthreeKeyframeTrack *track,
                                                         GthreeKeyframeTrack *reference_track,
                                                         float reference_time,
                                                         GError **error);

typedef struct {
  int cache_index;
  int by_clip_cache_index;
} GthreeAnimationActionMixerData;

void _gthree_keyframe_track_set_property_target (GthreeKeyframeTrack *track,
                                                 GObject *target,
                                                 const char *property_name);
GObject *_gthree_keyframe_track_get_property_target (GthreeKeyframeTrack *track,
                                                     const char **property_name);
void _gthree_keyframe_track_require_named_binding (GthreeKeyframeTrack *track);
gboolean _gthree_keyframe_track_requires_named_binding (GthreeKeyframeTrack *track);

GthreeAnimationAction *_gthree_animation_action_new (GthreeAnimationMixer *mixer,
                                                     GthreeAnimationClip *clip,
                                                     GthreeObject *local_root);
gboolean _gthree_animation_mixer_collects_markers (GthreeAnimationMixer *mixer);
void _gthree_animation_mixer_queue_marker (GthreeAnimationMixer *mixer,
                                           GthreeAnimationAction *action,
                                           const char *name,
                                           float time,
                                           int direction);

void _gthree_animation_action_update (GthreeAnimationAction *action,
                                      float time,
                                      float delta_time,
                                      float time_direction,
                                      int accu_index);
float _gthree_animation_action_update_weight (GthreeAnimationAction *action, float time);
float _gthree_animation_action_update_time_scale (GthreeAnimationAction *action, float time_scale);
float _gthree_animation_action_update_time (GthreeAnimationAction *action, float delta_time);
void _gthree_animation_action_set_endings (GthreeAnimationAction *action,
                                           gboolean at_start,
                                           gboolean at_end,
                                           gboolean ping_pong);
void _gthree_animation_action_schedule_fading (GthreeAnimationAction *action,
                                               float duration,
                                               float weight_now,
                                               float weight_then);
GPtrArray *_gthree_animation_action_get_property_bindings (GthreeAnimationAction *action);
GPtrArray *_gthree_animation_action_get_interpolants (GthreeAnimationAction *action);

GthreeAnimationActionMixerData *
_gthree_animation_action_get_mixer_data (GthreeAnimationAction *action);

void _gthree_animation_mixer_init_action_data (GthreeAnimationActionMixerData *data);

void _gthree_animation_mixer_activate_action (GthreeAnimationMixer *mixer,
                                              GthreeAnimationAction *action);
void _gthree_animation_mixer_deactivate_action (GthreeAnimationMixer *mixer,
                                                GthreeAnimationAction *action);
gboolean _gthree_animation_mixer_is_active_action (GthreeAnimationMixer *mixer,
                                                   GthreeAnimationAction *action);
void _gthree_animation_mixer_take_back_control_interpolant (GthreeAnimationMixer *mixer,
                                                            GthreeInterpolant *interpolant);
GthreeInterpolant *_gthree_animation_mixer_lend_control_interpolant (GthreeAnimationMixer *mixer);
void _gthree_animation_mixer_displatch_finished (GthreeAnimationMixer *mixer,
                                                 GthreeAnimationAction *action,
                                                 int direction);
void _gthree_animation_mixer_displatch_loop (GthreeAnimationMixer *mixer,
                                             GthreeAnimationAction *action,
                                             int loop_delta);

int _gthree_interpolant_get_cache_index (GthreeInterpolant *interpolant);
void _gthree_interpolant_set_cache_index (GthreeInterpolant *interpolant, int cache_index);

char *ghtree_property_sanitize_name (const char *name);

void gthree_mesh_material_set_num_supported_morph_targets (GthreeMeshMaterial *material,
                                                           int num_supported);
void gthree_mesh_material_set_num_supported_morph_normals (GthreeMeshMaterial *material,
                                                           int num_supported);

void gthree_renderer_push_current (GthreeRenderer *renderer);
void gthree_renderer_pop_current (GthreeRenderer *renderer);
GthreeRenderer *gthree_renderer_get_current (void);

typedef enum {
  GTHREE_RESOURCE_KIND_TEXTURE,
  GTHREE_RESOURCE_KIND_BUFFER,
  GTHREE_RESOURCE_KIND_FRAMEBUFFER,
  GTHREE_RESOURCE_KIND_RENDERBUFFER,
  GTHREE_RESOURCE_KIND_VERTEX_ARRAY,
  GTHREE_RESOURCE_KIND_PROGRAM,
} GthreeResourceKind;

void gthree_renderer_lazy_delete (GthreeRenderer *renderer, GthreeResourceKind kind, guint id);

GthreeGeometry *gthree_sprite_get_geometry (GthreeSprite *sprite);

GthreeRawTexture *gthree_instanced_mesh_get_morph_texture (GthreeInstancedMesh *mesh);

void gthree_texture_begin_pmrem_update (GthreeTexture *texture, GthreeRenderer *renderer);
gboolean gthree_texture_get_pmrem_update_in_progress (GthreeTexture *texture,
                                                      GthreeRenderer *renderer);
void gthree_texture_set_needs_pmrem_update (GthreeTexture *texture, GthreeRenderer *renderer);
gboolean gthree_texture_get_pmrem_ready (GthreeTexture *texture, GthreeRenderer *renderer);
guint64 gthree_texture_get_image_version (GthreeTexture *texture, GthreeRenderer *renderer);
guint64 gthree_texture_get_shader_version (GthreeTexture *texture);
gboolean gthree_texture_is_cube_mapping (GthreeTexture *texture);
void gthree_texture_mark_image_changed (GthreeTexture *texture, GthreeRenderer *renderer);
void gthree_texture_mark_uploaded (GthreeTexture *texture, GthreeRenderer *renderer);
void gthree_texture_set_dimensions (GthreeTexture *texture, int width, int height);
void gthree_texture_update_parameters (GthreeTexture *texture,
                                       GthreeRenderer *renderer,
                                       guint target,
                                       gboolean uploaded);

gboolean gthree_renderer_has_render_error (GthreeRenderer *renderer);

#endif /* __GTHREE_PRIVATE_H__ */

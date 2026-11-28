#include <math.h>
#include <epoxy/gl.h>

#include "gthreerenderer.h"
#include "gthreeobjectprivate.h"
#include "gthreemesh.h"
#include "gthreeskinnedmesh.h"
#include "gthreeinstancedmesh.h"
#include "gthreelinesegments.h"
#include "gthreeshader.h"
#include "gthreematerial.h"
#include "gthreeprivate.h"
#include "gthreeobjectprivate.h"
#include "gthreecubetexture.h"
#include "gthreeshadermaterial.h"
#include "gthreemeshdepthmaterial.h"
#include "gthreemeshdistancematerial.h"
#include "gthreemeshmaterial.h"
#include "gthreelinebasicmaterial.h"
#include "gthreeprimitives.h"
#include "gthreegroup.h"
#include "gthreeattribute.h"
#include "gthreesprite.h"
#include "gthreepoints.h"
#include "gthreespotlight.h"
#include "gthreepointlight.h"
#include "gthreefog.h"
#include "gthreescene.h"
#include "gthreemeshstandardmaterial.h"
#include "gthreemeshphysicalmaterial.h"
#include "gthreemeshlambertmaterial.h"
#include "gthreemeshphongmaterial.h"
#include "gthreepmremgeneratorprivate.h"
#include "gthreerendertarget.h"

typedef struct {
  GthreeTexture *pmrem_texture; /* owned */
  guint source_pmrem_version;
} PmremCacheEntry;

static void
pmrem_cache_entry_free (gpointer data)
{
  PmremCacheEntry *entry = data;
  g_object_unref (entry->pmrem_texture);
  g_free (entry);
}

static graphene_vec3_t cube_directions[6];
static graphene_vec3_t cube_ups[6];

/* We keep track of the current renderer, as a proxy for the per-renderer gl context being active */
static GPrivate thread_current_renderer = G_PRIVATE_INIT (NULL);

typedef struct {
  GthreeObject *object;
  GthreeGeometry *geometry;
  GthreeMaterial *material;
  GthreeGeometryGroup *group;
  float z;
  int group_order;
  int render_order;
} GthreeRenderListItem;

#define MAX_VAO_ATTRIBUTES 16

typedef struct {
  GthreeGeometry *geometry; /* non-owning */
  GthreeProgram *program;   /* non-owning */
  GthreeObject *object;     /* non-owning, non-NULL for instanced meshes */
  gboolean wireframe;
} VaoKey;

typedef struct {
  VaoKey key;
  guint vao;
  int n_cached_buffers;
  guint cached_buffers[MAX_VAO_ATTRIBUTES];
  guint cached_index_buffer;
} VaoEntry;

static guint
vao_key_hash (gconstpointer v)
{
  const VaoKey *key = v;
  return g_direct_hash (key->geometry) ^ g_direct_hash (key->program) ^ g_direct_hash (key->object) ^ key->wireframe;
}

static gboolean
vao_key_equal (gconstpointer v1, gconstpointer v2)
{
  const VaoKey *a = v1, *b = v2;
  return a->geometry == b->geometry && a->program == b->program && a->object == b->object && a->wireframe == b->wireframe;
}

struct _GthreeRenderList {
  float current_z;
  int current_group_order;
  gboolean use_background;
  GArray *items;
  GArray *opaque;
  GArray *transmissive;
  GArray *transparent;
  GArray *background;
};

typedef enum {
  RENDERER_ACTIVE,
  RENDERER_UNREALIZING,
  RENDERER_UNREALIZED,
} RendererState;

typedef struct {
  GList *current_stack;
  RendererState state;

  int width;
  int height;
  int pixel_ratio;
  guint window_framebuffer;

  gboolean auto_clear;
  gboolean auto_clear_color;
  gboolean auto_clear_depth;
  gboolean auto_clear_stencil;
  graphene_vec3_t clear_color;
  float clear_alpha;
  gboolean sort_objects;
  GthreeToneMapping tone_mapping;
  float tone_mapping_exposure;
  gboolean shadowmap_enabled;
  gboolean shadowmap_auto_update;
  gboolean shadowmap_needs_update;
  GthreeShadowMapType shadowmap_type;
  GPtrArray *shadowmap_depth_materials;
  GPtrArray *shadowmap_distance_materials;

  gboolean local_clipping_enabled;
  GArray *clipping_planes;

  graphene_rect_t viewport;

  /* Render state */
  GthreeProgramCache *program_cache;

  graphene_frustum_t frustum;
  graphene_matrix_t proj_screen_matrix;
  gboolean clipping_enabled;

  guint used_texture_units;

  GthreeLightSetup light_setup;
  GList *lights;

  GList *shadows;

  gboolean old_flip_sided;
  gboolean old_double_sided;
  gboolean old_depth_test;
  gboolean old_depth_write;
  float old_line_width;
  gboolean old_polygon_offset;
  float old_polygon_offset_factor;
  float old_polygon_offset_units;
  GthreeBlendMode old_blending;
  guint old_blend_equation;
  guint old_blend_src;
  guint old_blend_dst;
  guint old_num_global_clipping_planes;
  graphene_vec4_t old_clear_color;
  GthreeColorSpace old_clear_color_space;
  GthreeRenderTarget *current_render_target;
  int current_active_cube_face;
  int current_active_mipmap_level;
  GthreeProgram *current_program;
  GthreeMaterial *current_material;
  GthreeCamera *current_camera;
  graphene_rect_t current_viewport; // Either ->viewport, or from the render target
  graphene_rect_t current_scissor;
  gboolean current_scissor_test;   // -1 = not yet set
  guint current_framebuffer;
  GArray *clipping_state;
  gboolean clipping_state_is_global;
  GArray *global_clipping_state;
  guint num_clipping_planes;
  guint num_clipping_intersections;
  guint old_local_clipping_enabled;
  gboolean rendering_shadows;

  GthreeRenderList *current_render_list;
  GPtrArray *render_list_pool; /* reusable GthreeRenderList* objects */
  int render_nesting_depth;

  int max_textures;
  int max_vertex_textures;
  int max_texture_size;
  int max_cubemap_size;
  float max_anisotropy;

  gboolean supports_vertex_textures;
  gboolean supports_bone_textures;

  GHashTable *vao_cache; /* VaoKey -> VaoEntry */
  GHashTable *vao_geometries; /* set of GthreeGeometry* with weak refs */
  guint bound_vao;

  GthreeTexture *dfg_lut_texture;

  /* PMREM auto-conversion cache */
  GthreePMREMGenerator *pmrem_generator;
  GHashTable *pmrem_cache; /* GthreeTexture* (cube) -> PmremCacheEntry*, owns values */

  GthreeTexture *scene_environment;
  GthreeTexture *scene_environment_pmrem; /* CubeUV version, if scene_environment is a cube texture */
  float scene_environment_intensity;

  GthreeRenderTarget *transmission_render_target;

  /* Background */
  GthreeMesh *bg_box_mesh;
  GthreeMesh *bg_plane_mesh;
  GthreeTexture *current_bg_texture;

  /* Resources */
  guint32 renderer_id; /* Globally unique id for renderer even after lifetime */
  guint32 resource_id; /* Unique id for alive renderer, as small as possible to use as offset */
  GPtrArray *realized_resources;
  GArray *lazy_deletes;

} GthreeRendererPrivate;

static void gthree_set_default_gl_state (GthreeRenderer *renderer);

static GQuark q_position;
static GQuark q_color;
static GQuark q_uv;
static GQuark q_uv2;
static GQuark q_normal;
static GQuark q_viewMatrix;
static GQuark q_modelMatrix;
static GQuark q_modelViewMatrix;
static GQuark q_normalMatrix;
static GQuark q_projectionMatrix;
static GQuark q_cameraPosition;
static GQuark q_clippingPlanes;
static GQuark q_toneMappingExposure;
static GQuark q_ambientLightColor;
static GQuark q_directionalLights;
static GQuark q_hemisphereLights;
static GQuark q_pointLights;
static GQuark q_spotLights;
static GQuark q_bindMatrix;
static GQuark q_bindMatrixInverse;

static GArray *free_resource_ids;
static guint32 next_unused_resource_id = 0;
static guint32 next_renderer_id = 0;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeRenderer, gthree_renderer, G_TYPE_OBJECT);

static void clear (gboolean color, gboolean depth, gboolean stencil);
static void set_clear_color (GthreeRenderer *renderer,
                             const graphene_vec3_t *color,
                             float alpha);
static void set_depth_write (GthreeRenderer *renderer,
                             gboolean depth_write);
static void set_scissor_rect (GthreeRenderer *renderer,
                               const graphene_rect_t *rect);
static void set_scissor_test (GthreeRenderer *renderer,
                               gboolean scissor_test);

static void render_item (GthreeRenderer *renderer,
                         GthreeCamera *camera,
                         GthreeFog *fog,
                         GthreeMaterial *material,
                         GthreeRenderListItem *item,
                         gboolean use_blending);

static void
push_debug_group (const char   *format, ...)
{
#ifdef DEBUG_GROUPS
  gchar *message;
  va_list args;
  int msg_len;

  va_start (args, format);
  message = g_strdup_vprintf (format, args);
  va_end (args);

  msg_len = strlen (message);
  glPushDebugGroupKHR (GL_DEBUG_SOURCE_APPLICATION, 0, msg_len, message);
  g_free (message);
#endif
}

static void
pop_debug_group (void)
{
#ifdef DEBUG_GROUPS
  glPopDebugGroupKHR ();
#endif
}


/* Call this whenever we're sure that the renderer gl context is
   current, this is used by the resource system to track of whether
   the contex is currently valid or not. */
void
gthree_renderer_push_current (GthreeRenderer *renderer)
{
  GthreeRenderer *current = g_private_get (&thread_current_renderer);
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state == RENDERER_ACTIVE);

  priv->current_stack = g_list_prepend (priv->current_stack, current);

  g_private_replace (&thread_current_renderer, renderer);
}

void
gthree_renderer_pop_current (GthreeRenderer *renderer)
{
  GthreeRenderer *old_current;
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->current_stack != NULL);
  old_current = priv->current_stack->data;
  priv->current_stack = g_list_delete_link (priv->current_stack, priv->current_stack);
  g_private_replace (&thread_current_renderer, old_current);
}

GthreeRenderer *
gthree_renderer_get_current (void)
{
  GthreeRenderer *current;

  current = g_private_get (&thread_current_renderer);

  return current;
}

/**
 * gthree_renderer_new:
 *
 * Creates a renderer for the current GL context and bound default framebuffer.
 * The caller must keep that context current for GL-facing operations and call
 * gthree_renderer_unrealize() before destroying the context.
 *
 * Returns: (transfer full): a new renderer
 */
GthreeRenderer *
gthree_renderer_new ()
{
  return g_object_new (gthree_renderer_get_type (),
                       NULL);
}

static void
gthree_renderer_init (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GLint fbo_id = 0;

  priv->renderer_id = ++next_renderer_id;

  if (free_resource_ids != NULL && free_resource_ids->len > 0)
    {
      priv->resource_id = g_array_index (free_resource_ids, guint32, 0);
      g_array_remove_index (free_resource_ids, 0);
    }
  else
    {
      priv->resource_id = next_unused_resource_id++;
    }

  free_resource_ids = g_array_new (FALSE, FALSE, sizeof (guint32));

  priv->realized_resources = g_ptr_array_new ();

  gthree_renderer_push_current (renderer);

  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo_id);
  priv->window_framebuffer = fbo_id;
#ifdef DEBUG_LABELS
  glObjectLabel (GL_FRAMEBUFFER, priv->window_framebuffer, strlen ("GthreeArea.FB"), "GthreeArea.FB");
#endif

  priv->program_cache = gthree_program_cache_new ();

  priv->auto_clear = TRUE;
  priv->auto_clear_color = TRUE;
  priv->auto_clear_depth = TRUE;
  priv->auto_clear_stencil = TRUE;
  priv->clear_alpha = 1.0;
  priv->sort_objects = TRUE;
  priv->width = 1;
  priv->height = 1;
  priv->pixel_ratio = 1;
  priv->tone_mapping = GTHREE_TONE_MAPPING_NONE;
  priv->tone_mapping_exposure = 1.0;
  priv->shadowmap_type = GTHREE_SHADOW_MAP_TYPE_PCF;
  priv->shadowmap_enabled = FALSE;
  priv->shadowmap_auto_update = TRUE;
  priv->shadowmap_needs_update = FALSE;

  priv->clipping_planes = g_array_new (FALSE, FALSE, sizeof (graphene_plane_t));
  priv->clipping_state = g_array_new (FALSE, FALSE, sizeof (float));
  priv->global_clipping_state = g_array_new (FALSE, FALSE, sizeof (float));

  priv->current_framebuffer = 0;

  priv->light_setup.directional = g_ptr_array_new ();
  priv->light_setup.directional_shadow_map = g_ptr_array_new ();
  priv->light_setup.directional_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  priv->light_setup.directional_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  priv->light_setup.point = g_ptr_array_new ();
  priv->light_setup.point_shadow_map = g_ptr_array_new ();
  priv->light_setup.point_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  priv->light_setup.point_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  priv->light_setup.spot = g_ptr_array_new ();
  priv->light_setup.spot_shadow_map = g_ptr_array_new ();
  priv->light_setup.spot_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  priv->light_setup.spot_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  priv->light_setup.shadow = g_ptr_array_new ();
  priv->light_setup.hemi = g_ptr_array_new ();

  priv->current_render_list = gthree_render_list_new ();
  priv->render_list_pool = g_ptr_array_new ();

  priv->old_blending = -1;
  priv->old_blend_equation = -1;
  priv->old_blend_src = -1;
  priv->old_blend_dst = -1;
  priv->old_depth_write = -1;
  priv->old_depth_test = -1;
  priv->current_scissor_test = -1;

  gthree_set_default_gl_state (renderer);

  priv->vao_cache = g_hash_table_new (vao_key_hash, vao_key_equal);
  priv->vao_geometries = g_hash_table_new (g_direct_hash, g_direct_equal);
  priv->bound_vao = 0;

  priv->pmrem_cache = g_hash_table_new_full (g_direct_hash, g_direct_equal,
                                              NULL, pmrem_cache_entry_free);

  // GPU capabilities
  glGetIntegerv (GL_MAX_TEXTURE_IMAGE_UNITS, &priv->max_textures);
  glGetIntegerv (GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &priv->max_vertex_textures);
  glGetIntegerv (GL_MAX_TEXTURE_SIZE, &priv->max_texture_size);
  glGetIntegerv (GL_MAX_CUBE_MAP_TEXTURE_SIZE, &priv->max_cubemap_size);

  priv->max_anisotropy = 0.0f;
  if (epoxy_has_gl_extension("GL_EXT_texture_filter_anisotropic"))
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &priv->max_anisotropy);

  priv->supports_vertex_textures = priv->max_vertex_textures > 0;
  priv->supports_bone_textures =
    priv->supports_vertex_textures &&
    epoxy_has_gl_extension("GL_ARB_texture_float");

  //priv->compressed_texture_formats = _glExtensionCompressedTextureS3TC ? glGetParameter( _gl.COMPRESSED_TEXTURE_FORMATS ) : [];

  gthree_renderer_pop_current (renderer);
}

static void
release_resource_id (guint32 resource_id)
{
  int i = 0;

  if (free_resource_ids == NULL)
    free_resource_ids = g_array_new (FALSE, FALSE, sizeof (guint32));

  while (i < free_resource_ids->len &&
         resource_id > g_array_index (free_resource_ids, guint32, i))
    i++;

  g_array_insert_val (free_resource_ids, i, resource_id);
}

/* GL_ELEMENT_ARRAY_BUFFER is part of VAO state, so any glBindBuffer
   call for it while a VAO is bound will modify that VAO. This must be
   called before any code path that uploads index buffer data (i.e.
   gthree_geometry_update / gthree_attribute_update with
   GL_ELEMENT_ARRAY_BUFFER) outside of VAO setup. */
static inline void
unbind_vao (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  if (priv->bound_vao != 0)
    {
      glBindVertexArray (0);
      priv->bound_vao = 0;
    }
}

static void
vao_cache_remove_for_object (gpointer data,
                             GObject *where_the_object_was)
{
  GthreeRenderer *renderer = data;
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GHashTableIter iter;
  gpointer value;

  g_hash_table_remove (priv->vao_geometries, where_the_object_was);

  g_hash_table_iter_init (&iter, priv->vao_cache);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    {
      VaoEntry *entry = value;
      if ((gpointer) entry->key.geometry == where_the_object_was ||
          (gpointer) entry->key.object == where_the_object_was)
        {
          gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_VERTEX_ARRAY, entry->vao);
          if (priv->bound_vao == entry->vao)
            priv->bound_vao = 0;
          g_free (entry);
          g_hash_table_iter_remove (&iter);
        }
    }
}

static void
vao_cache_unrealize (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GHashTableIter iter;
  gpointer key, value;

  g_hash_table_iter_init (&iter, priv->vao_cache);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    {
      VaoEntry *entry = value;
      glDeleteVertexArrays (1, &entry->vao);
      g_free (entry);
    }
  g_hash_table_remove_all (priv->vao_cache);

  g_hash_table_iter_init (&iter, priv->vao_geometries);
  while (g_hash_table_iter_next (&iter, &key, NULL))
    g_object_weak_unref (G_OBJECT (key), vao_cache_remove_for_object, renderer);
  g_hash_table_remove_all (priv->vao_geometries);

  priv->bound_vao = 0;
}

static void
gthree_renderer_finalize (GObject *obj)
{
  GthreeRenderer *renderer = GTHREE_RENDERER (obj);
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state == RENDERER_UNREALIZED);
  g_assert (priv->current_stack == NULL);
  g_assert (priv->realized_resources->len == 0);
  g_assert (priv->lazy_deletes == NULL || priv->lazy_deletes->len == 0);
  g_assert (g_hash_table_size (priv->vao_cache) == 0);
  g_assert (g_hash_table_size (priv->vao_geometries) == 0);
  g_assert (g_hash_table_size (priv->pmrem_cache) == 0);

  g_hash_table_unref (priv->vao_cache);
  g_hash_table_unref (priv->vao_geometries);

  g_hash_table_unref (priv->pmrem_cache);
  g_array_free (priv->clipping_planes, TRUE);
  g_array_free (priv->clipping_state, TRUE);
  g_array_free (priv->global_clipping_state, TRUE);

  g_list_free (priv->lights);
  g_ptr_array_free (priv->light_setup.directional, TRUE);
  g_ptr_array_free (priv->light_setup.directional_shadow_map, TRUE);
  g_array_free (priv->light_setup.directional_shadow_map_matrix, TRUE);
  g_ptr_array_free (priv->light_setup.directional_light_shadows, TRUE);
  g_ptr_array_free (priv->light_setup.point, TRUE);
  g_ptr_array_free (priv->light_setup.point_shadow_map, TRUE);
  g_array_free (priv->light_setup.point_shadow_map_matrix, TRUE);
  g_ptr_array_free (priv->light_setup.point_light_shadows, TRUE);
  g_ptr_array_free (priv->light_setup.spot, TRUE);
  g_ptr_array_free (priv->light_setup.spot_shadow_map, TRUE);
  g_array_free (priv->light_setup.spot_shadow_map_matrix, TRUE);
  g_ptr_array_free (priv->light_setup.spot_light_shadows, TRUE);
  g_ptr_array_free (priv->light_setup.shadow, TRUE);
  g_ptr_array_free (priv->light_setup.hemi, TRUE);

  gthree_render_list_free (priv->current_render_list);
  for (guint i = 0; i < priv->render_list_pool->len; i++)
    gthree_render_list_free (g_ptr_array_index (priv->render_list_pool, i));
  g_ptr_array_free (priv->render_list_pool, FALSE);

  if (priv->lazy_deletes)
    g_array_unref (priv->lazy_deletes);

  release_resource_id (priv->resource_id);
  g_ptr_array_unref (priv->realized_resources);

  G_OBJECT_CLASS (gthree_renderer_parent_class)->finalize (obj);
}

static void
gthree_renderer_class_init (GthreeRendererClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_renderer_finalize;

#define INIT_QUARK(name) q_##name = g_quark_from_static_string (#name)
  INIT_QUARK(position);
  INIT_QUARK(color);
  INIT_QUARK(uv);
  INIT_QUARK(uv2);
  INIT_QUARK(normal);
  INIT_QUARK(viewMatrix);
  INIT_QUARK(modelMatrix);
  INIT_QUARK(modelViewMatrix);
  INIT_QUARK(normalMatrix);
  INIT_QUARK(projectionMatrix);
  INIT_QUARK(cameraPosition);
  INIT_QUARK(clippingPlanes);
  INIT_QUARK(toneMappingExposure);
  INIT_QUARK(ambientLightColor);
  INIT_QUARK(directionalLights);
  INIT_QUARK(hemisphereLights);
  INIT_QUARK(pointLights);
  INIT_QUARK(spotLights);
  INIT_QUARK(bindMatrix);
  INIT_QUARK(bindMatrixInverse);

  graphene_vec3_init (&cube_directions[0],  1,  0,  0);
  graphene_vec3_init (&cube_directions[1], -1,  0,  0);
  graphene_vec3_init (&cube_directions[2],  0,  0,  1);
  graphene_vec3_init (&cube_directions[3],  0,  0, -1);
  graphene_vec3_init (&cube_directions[4],  0,  1,  0);
  graphene_vec3_init (&cube_directions[5],  0, -1,  0);

  graphene_vec3_init (&cube_ups[0],  0,  1,  0);
  graphene_vec3_init (&cube_ups[1],  0,  1,  0);
  graphene_vec3_init (&cube_ups[2],  0,  1,  0);
  graphene_vec3_init (&cube_ups[3],  0,  1,  0);
  graphene_vec3_init (&cube_ups[4],  0,  0,  1);
  graphene_vec3_init (&cube_ups[5],  0,  0, -1);

}

guint32
gthree_renderer_get_resource_id (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->resource_id;
}

gboolean
gthree_renderer_is_active (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->state == RENDERER_ACTIVE;
}

void
gthree_renderer_mark_realized (GthreeRenderer *renderer,
                               GthreeResource *resource)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state == RENDERER_ACTIVE);

  /* TEST */ g_assert (!g_ptr_array_find (priv->realized_resources, resource, NULL));

  g_ptr_array_add (priv->realized_resources, resource);
}

void
gthree_renderer_mark_unrealized (GthreeRenderer *renderer,
                               GthreeResource *resource)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (!g_ptr_array_remove_fast (priv->realized_resources, resource))
    g_warning ("Can't unrealize non-realized resource %p", resource);

  /* TEST */ g_assert (!g_ptr_array_find (priv->realized_resources, resource, NULL));

  /* If a cube texture used as PMREM source is being unrealized,
     evict its cached CubeUV texture (which will be unrealized separately) */
  if (GTHREE_IS_TEXTURE (resource))
    g_hash_table_remove (priv->pmrem_cache, resource);
}

static void
do_delete (GthreeResourceKind kind,
           guint id)
{
  switch (kind)
    {
    case GTHREE_RESOURCE_KIND_TEXTURE:
      glDeleteTextures (1, &id);
      break;
    case GTHREE_RESOURCE_KIND_BUFFER:
      glDeleteBuffers (1, &id);
      break;
    case GTHREE_RESOURCE_KIND_FRAMEBUFFER:
      glDeleteFramebuffers (1, &id);
      break;
    case GTHREE_RESOURCE_KIND_RENDERBUFFER:
      glDeleteRenderbuffers (1, &id);
      break;
    case GTHREE_RESOURCE_KIND_VERTEX_ARRAY:
      glDeleteVertexArrays (1, &id);
      break;
    case GTHREE_RESOURCE_KIND_PROGRAM:
      glDeleteProgram (id);
      break;
    }
}

struct LazyDelete {
  GthreeResourceKind kind;
  guint id;
};

void
gthree_renderer_flush_deletes (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GArray *array = priv->lazy_deletes;
  int i;

  g_assert (gthree_renderer_get_current () == renderer);

  if (array == NULL)
    return;

  for (i = 0; i < array->len; i++)
    {
      struct LazyDelete *lazy = &g_array_index (array, struct LazyDelete, i);
      do_delete (lazy->kind, lazy->id);
    }

  g_array_set_size (array, 0);
}

void
gthree_renderer_lazy_delete (GthreeRenderer *renderer,
                             GthreeResourceKind kind,
                             guint             id)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state != RENDERER_UNREALIZED);

  if (gthree_renderer_get_current () == renderer)
    do_delete (kind, id);
  else
    {
      struct LazyDelete lazy = {kind, id};

      if (priv->lazy_deletes == NULL)
        priv->lazy_deletes = g_array_new (FALSE, FALSE, sizeof (struct LazyDelete));

      g_array_append_val (priv->lazy_deletes, lazy);
    }
}

/**
 * gthree_renderer_unrealize:
 *
 * Releases all GL allocations and pending deletions with the renderer's context
 * current. This permanently ends its GL lifetime. Remaining object references
 * can be released without a current context. Repeated calls do nothing.
 */
void
gthree_renderer_unrealize (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->state != RENDERER_ACTIVE)
    return;

  g_return_if_fail (priv->render_nesting_depth == 0);
  g_return_if_fail (priv->current_stack == NULL);

  gthree_renderer_push_current (renderer);
  priv->state = RENDERER_UNREALIZING;

  glUseProgram (0);
  priv->current_program = NULL;
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  priv->current_framebuffer = 0;
  unbind_vao (renderer);
  vao_cache_unrealize (renderer);

  /* Clear PMREM cache before unrealizing resources — the cached CubeUV textures
     are realized resources and will be unrealized+finalized when we drop our ref */
  g_hash_table_remove_all (priv->pmrem_cache);
  if (priv->pmrem_generator)
    gthree_pmrem_generator_unrealize (priv->pmrem_generator);
  g_clear_object (&priv->pmrem_generator);

  g_clear_object (&priv->current_render_target);
  g_clear_object (&priv->transmission_render_target);
  g_clear_object (&priv->bg_box_mesh);
  g_clear_object (&priv->bg_plane_mesh);
  g_clear_object (&priv->current_bg_texture);
  g_clear_object (&priv->dfg_lut_texture);
  g_clear_pointer (&priv->shadowmap_depth_materials, g_ptr_array_unref);
  g_clear_pointer (&priv->shadowmap_distance_materials, g_ptr_array_unref);
  gthree_program_cache_free (priv->program_cache);
  priv->program_cache = NULL;
  priv->current_material = NULL;
  priv->current_camera = NULL;

  while (priv->realized_resources->len > 0)
    {
      GthreeResource *resource = g_ptr_array_index (priv->realized_resources, 0);
      gthree_resource_unrealize (resource, renderer);

      /* TEST */ g_assert (!g_ptr_array_find (priv->realized_resources, resource, NULL));
    }

  gthree_renderer_flush_deletes (renderer);

  gthree_renderer_pop_current (renderer);
  priv->state = RENDERER_UNREALIZED;
}

void
gthree_renderer_mark_resources_unused (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  for (int i = 0; i < priv->realized_resources->len; i++)
    {
      GthreeResource *resource = g_ptr_array_index (priv->realized_resources, i);
      gthree_resource_set_used (resource, FALSE);
    }
}

void
gthree_renderer_unrealize_unused (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_autoptr(GPtrArray) copy = NULL;

  g_return_if_fail (gthree_renderer_is_active (renderer));

  copy = g_ptr_array_new_with_free_func (g_object_unref);
  for (int i = 0; i < priv->realized_resources->len; i++)
    g_ptr_array_add (copy, g_object_ref (g_ptr_array_index (priv->realized_resources, i)));

  gthree_renderer_push_current (renderer);

  for (int i = 0; i < copy->len; i++)
    {
      GthreeResource *resource = g_ptr_array_index (copy, i);

      /* Check is_realized, because a previous unrealize could have made more resources unrealized */
      if (gthree_resource_is_realized_for (resource, renderer) && !gthree_resource_get_used (resource))
        gthree_resource_unrealize (resource, renderer);
    }

  gthree_renderer_flush_deletes (renderer);

  gthree_renderer_pop_current (renderer);
}

void
gthree_renderer_set_viewport (GthreeRenderer *renderer,
                              float           x,
                              float           y,
                              float           width,
                              float           height)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  graphene_rect_init (&priv->viewport, x, y, width, height);
  graphene_rect_init_from_rect (&priv->current_viewport, &priv->viewport);

  glViewport (graphene_rect_get_x (&priv->current_viewport) * priv->pixel_ratio,
              graphene_rect_get_y (&priv->current_viewport) * priv->pixel_ratio,
              graphene_rect_get_width (&priv->current_viewport) * priv->pixel_ratio,
              graphene_rect_get_height (&priv->current_viewport) * priv->pixel_ratio);
}

void
gthree_renderer_set_size (GthreeRenderer *renderer,
                          int             width,
                          int             height)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  priv->width = width;
  priv->height = height;

  gthree_renderer_set_viewport (renderer, 0, 0, width, height);
}

void
gthree_renderer_set_pixel_ratio (GthreeRenderer     *renderer,
                                 int                 pixel_ratio)
{
 GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  priv->pixel_ratio = pixel_ratio;

  gthree_renderer_set_size (renderer, priv->width, priv->height);

}

int
gthree_renderer_get_width (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->width;
}

int
gthree_renderer_get_height (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->height;
}

int
gthree_renderer_get_pixel_ratio (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->pixel_ratio;
}

int
gthree_renderer_get_drawing_buffer_width (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->width * priv->pixel_ratio;
}

int
gthree_renderer_get_drawing_buffer_height (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->height * priv->pixel_ratio;
}

void
gthree_renderer_set_autoclear (GthreeRenderer *renderer,
                               gboolean        auto_clear)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->auto_clear = !!auto_clear;
}

gboolean
gthree_renderer_get_autoclear (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->auto_clear;
}

void
gthree_renderer_set_autoclear_color (GthreeRenderer *renderer,
                                     gboolean        clear_color)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->auto_clear_color = !!clear_color;
}

gboolean
gthree_renderer_get_autoclear_color (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->auto_clear_color;
}

void
gthree_renderer_set_autoclear_depth (GthreeRenderer *renderer,
                                     gboolean        clear_depth)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->auto_clear_depth = !!clear_depth;
}

gboolean
gthree_renderer_get_autoclear_depth (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->auto_clear_depth;
}

void
gthree_renderer_set_autoclear_stencil (GthreeRenderer *renderer,
                                       gboolean        clear_stencil)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->auto_clear_stencil = !!clear_stencil;
}

gboolean
gthree_renderer_get_autoclear_stencil (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->auto_clear_stencil;
}

void
gthree_renderer_set_clear_color (GthreeRenderer *renderer,
                                 const graphene_vec3_t *color)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->clear_color = *color;
}

const graphene_vec3_t *
gthree_renderer_get_clear_color  (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return &priv->clear_color;
}

void
gthree_renderer_set_clear_alpha (GthreeRenderer *renderer,
                                 float alpha)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->clear_alpha = alpha;
}

float
gthree_renderer_get_clear_alpha  (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->clear_alpha;
}

void
gthree_renderer_set_tone_mapping (GthreeRenderer  *renderer,
                                  GthreeToneMapping tone_mapping)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  priv->tone_mapping = tone_mapping;
}

GthreeToneMapping
gthree_renderer_get_tone_mapping (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->tone_mapping;
}

void
gthree_renderer_set_tone_mapping_exposure (GthreeRenderer *renderer,
                                           float           exposure)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  priv->tone_mapping_exposure = exposure;
}

float
gthree_renderer_get_tone_mapping_exposure (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->tone_mapping_exposure;
}

gboolean
gthree_renderer_get_shadow_map_enabled (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadowmap_enabled;
}

void
gthree_renderer_set_shadow_map_enabled (GthreeRenderer     *renderer,
                                        gboolean            enabled)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->shadowmap_enabled = enabled;
}

gboolean
gthree_renderer_get_shadow_map_auto_update (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadowmap_auto_update;
}

void
gthree_renderer_set_shadow_map_auto_update (GthreeRenderer     *renderer,
                                            gboolean            auto_update)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->shadowmap_auto_update = auto_update;
}

gboolean
gthree_renderer_get_shadow_map_needs_update (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadowmap_needs_update;
}

void
gthree_renderer_set_shadow_map_needs_update (GthreeRenderer     *renderer,
                                             gboolean            needs_update)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->shadowmap_needs_update = needs_update;
}

void
gthree_renderer_set_local_clipping_enabled (GthreeRenderer     *renderer,
                                            gboolean            enabled)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->local_clipping_enabled = enabled;
}

gboolean
gthree_renderer_get_local_clipping_enabled (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->local_clipping_enabled;
}

int
gthree_renderer_get_n_clipping_planes (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->clipping_planes->len;
}

/**
 * gthree_renderer_get_clipping_planes:
 *
 * Returns: (transfer none) (element-type graphene_plane_t):
 */
GArray *
gthree_renderer_get_clipping_planes (GthreeRenderer     *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->clipping_planes;
}

/**
 * gthree_renderer_set_clipping_planes:
 * @clipping_planes: (element-type graphene_plane_t):
 */
void
gthree_renderer_set_clipping_planes (GthreeRenderer     *renderer,
                                     GArray             *clipping_planes)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (clipping_planes)
    g_array_ref (clipping_planes);
  else
    clipping_planes = g_array_new (FALSE, FALSE, sizeof (graphene_plane_t));

  g_array_unref (priv->clipping_planes);
  priv->clipping_planes = clipping_planes;
}

const graphene_plane_t *
gthree_renderer_get_clipping_plane (GthreeRenderer     *renderer,
                                    int                 index)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (index < 0 || index >= priv->clipping_planes->len)
    return NULL;

  return &g_array_index (priv->clipping_planes, graphene_plane_t, index);
}

int
gthree_renderer_set_clipping_plane (GthreeRenderer     *renderer,
                                    int                 index,
                                    const graphene_plane_t *plane)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (index < 0 || index >= priv->clipping_planes->len)
    {
      /* Out of bounds => append */
      index = priv->clipping_planes->len;
      if (plane != NULL)
        g_array_append_val (priv->clipping_planes, *plane);
    }
  else if (plane != NULL)
    g_array_index (priv->clipping_planes, graphene_plane_t, index) = *plane;
  else
    g_array_remove_index (priv->clipping_planes, index);

  return index;
}

void
gthree_renderer_remove_clipping_plane (GthreeRenderer *renderer,
                                       int             index)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (index < 0 || index >= priv->clipping_planes->len)
    return;

  g_array_remove_index (priv->clipping_planes, index);
}

void
gthree_renderer_remove_all_clipping_planes (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_array_set_size (priv->clipping_planes, 0);
}

/**
 * gthree_renderer_get_render_target:
 *
 * Returns: (transfer none):
 */
GthreeRenderTarget *
gthree_renderer_get_render_target (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->current_render_target;
}


GthreeColorSpace
gthree_renderer_get_output_color_space (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->current_render_target != NULL)
    return GTHREE_COLOR_SPACE_LINEAR_SRGB;

  return GTHREE_COLOR_SPACE_SRGB;
}

static void
update_multisample_render_target (GthreeRenderer *renderer,
                                  GthreeRenderTarget *render_target)
{
  // TODO
}

void
gthree_renderer_set_render_target (GthreeRenderer *renderer,
                                   GthreeRenderTarget *render_target,
                                   int active_cube_target,
                                   int active_mipmap_level)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  gboolean is_cube;
  int framebuffer;
  int pixel_ratio;

  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  if (render_target)
    g_object_ref (render_target);

  g_clear_object (&priv->current_render_target);
  priv->current_render_target = render_target;
  priv->current_active_cube_face = active_cube_target;
  priv->current_active_mipmap_level = active_mipmap_level;

  if (render_target != NULL)
    gthree_render_target_realize (render_target, renderer);

  framebuffer = priv->window_framebuffer;
  is_cube = FALSE;

  if (render_target)
    {
      if (gthree_render_target_get_is_cube (render_target))
        {
          framebuffer = gthree_render_target_get_gl_framebuffer_for_face (render_target, renderer, active_cube_target);
          is_cube = TRUE;
        }
      else
        {
          framebuffer = gthree_render_target_get_gl_framebuffer (render_target, renderer);
        }

      graphene_rect_init_from_rect (&priv->current_viewport,
                                    gthree_render_target_get_viewport (render_target));

      pixel_ratio = 1;
    }
  else
    {
      graphene_rect_init_from_rect (&priv->current_viewport,
                                    &priv->viewport);
      pixel_ratio = priv->pixel_ratio;
    }

  /* We always set the framebuffer, because something other than the renderer may have changed it
     inbetween. For instance, a gthree_render_target_download() will do so */
  glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
  priv->current_framebuffer = framebuffer;

  glViewport (graphene_rect_get_x (&priv->current_viewport) * pixel_ratio,
              graphene_rect_get_y (&priv->current_viewport) * pixel_ratio,
              graphene_rect_get_width (&priv->current_viewport) * pixel_ratio,
              graphene_rect_get_height (&priv->current_viewport) * pixel_ratio);

  if (render_target)
    {
      const graphene_rect_t *scissor = gthree_render_target_get_scissor (render_target);
      gboolean scissor_test = gthree_render_target_get_scissor_test (render_target);
      if (scissor_test)
        set_scissor_rect (renderer, scissor);
      set_scissor_test (renderer, scissor_test);
    }
  else
    {
      set_scissor_test (renderer, FALSE);
    }

  if (is_cube)
    {
      GthreeTexture *texture = gthree_render_target_get_texture (render_target);
      glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_TEXTURE_CUBE_MAP_POSITIVE_X + active_cube_target,
                              gthree_texture_get_gl_texture (texture, renderer),
                              active_mipmap_level);
    }

  gthree_renderer_pop_current (renderer);
}


static void
gthree_set_default_gl_state (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  glClearColor (0, 0, 0, 1);
  graphene_vec4_init (&priv->old_clear_color, 0, 0, 0, 1);
  glClearDepthf (1);
  glClearStencil (0);

  GLint scissor_box[4];
  glGetIntegerv (GL_SCISSOR_BOX, scissor_box);
  graphene_rect_init (&priv->current_scissor,
                      scissor_box[0], scissor_box[1],
                      scissor_box[2], scissor_box[3]);

  if (epoxy_is_desktop_gl ())
    glEnable (GL_VERTEX_PROGRAM_POINT_SIZE);

  glEnable (GL_DEPTH_TEST);
  glDepthFunc (GL_LEQUAL);

  glFrontFace (GL_CCW);
  glCullFace (GL_BACK);
  glEnable (GL_CULL_FACE);

  glEnable (GL_BLEND);
  glBlendEquation (GL_FUNC_ADD);
  glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  glViewport (graphene_rect_get_x (&priv->current_viewport) * priv->pixel_ratio,
              graphene_rect_get_y (&priv->current_viewport) * priv->pixel_ratio,
              graphene_rect_get_width (&priv->current_viewport) * priv->pixel_ratio,
              graphene_rect_get_height (&priv->current_viewport) * priv->pixel_ratio);
};

void
gthree_renderer_clear (GthreeRenderer *renderer,
                       gboolean color,
                       gboolean depth,
                       gboolean stencil)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  if (color)
    set_clear_color (renderer, &priv->clear_color, priv->clear_alpha);

  if (depth)
    set_depth_write (renderer, TRUE);

  clear (color, depth, stencil);

  gthree_renderer_pop_current (renderer);
}

void
gthree_renderer_clear_depth (GthreeRenderer *renderer)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  set_depth_write (renderer, TRUE);

  clear (FALSE, TRUE, FALSE);

  gthree_renderer_pop_current (renderer);
}

void
gthree_renderer_clear_color (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  set_clear_color (renderer, &priv->clear_color, priv->clear_alpha);

  clear (TRUE, FALSE, FALSE);

  gthree_renderer_pop_current (renderer);
}

static void
set_material_faces (GthreeRenderer *renderer,
                    GthreeMaterial *material)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeSide side = gthree_material_get_side (material);
  gboolean double_sided = side == GTHREE_SIDE_DOUBLE;
  gboolean flip_sided = side == GTHREE_SIDE_BACK;

  if (priv->old_double_sided != double_sided )
    {
      if (double_sided)
        glDisable (GL_CULL_FACE);
      else
        glEnable (GL_CULL_FACE);

      priv->old_double_sided = double_sided;
    }

  if (priv->old_flip_sided != flip_sided ) {
    if (flip_sided)
      glFrontFace (GL_CW);
    else
      glFrontFace (GL_CCW);

    priv->old_flip_sided = flip_sided;
  }
}

static void
set_scissor_rect (GthreeRenderer        *renderer,
                  const graphene_rect_t *rect)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (!graphene_rect_equal (rect, &priv->current_scissor))
    {
      glScissor (graphene_rect_get_x (rect),
                 graphene_rect_get_y (rect),
                 graphene_rect_get_width (rect),
                 graphene_rect_get_height (rect));
      priv->current_scissor = *rect;
    }
}

static void
set_scissor_test (GthreeRenderer *renderer,
                  gboolean        scissor_test)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->current_scissor_test != scissor_test)
    {
      if (scissor_test)
        glEnable (GL_SCISSOR_TEST);
      else
        glDisable (GL_SCISSOR_TEST);

      priv->current_scissor_test = scissor_test;
    }
}

static void
set_depth_test (GthreeRenderer *renderer,
                gboolean depth_test)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->old_depth_test != depth_test)
    {
      if (depth_test)
        glEnable (GL_DEPTH_TEST);
      else
        glDisable (GL_DEPTH_TEST);

      priv->old_depth_test = depth_test;
    }
}

static void
set_depth_write (GthreeRenderer *renderer,
                 gboolean depth_write)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->old_depth_write != depth_write)
    {
      glDepthMask (depth_write);
      priv->old_depth_write = depth_write;
    }
}

static void
set_line_width (GthreeRenderer *renderer,
                float line_width)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->old_line_width != line_width)
    {
      if (epoxy_is_desktop_gl () || line_width == 1.0f)
        glLineWidth (line_width);
      priv->old_line_width = line_width;
    }
}

static void
set_polygon_offset (GthreeRenderer *renderer,
                    gboolean polygon_offset,
                    float factor, float units)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->old_polygon_offset != polygon_offset)
    {
      if (polygon_offset)
        glEnable (GL_POLYGON_OFFSET_FILL);
      else
        glDisable (GL_POLYGON_OFFSET_FILL);

      priv->old_polygon_offset = polygon_offset;
    }

  if (polygon_offset && (priv->old_polygon_offset_factor != factor || priv->old_polygon_offset_units != units ))
    {
      glPolygonOffset (factor, units);
      priv->old_polygon_offset_factor = factor;
      priv->old_polygon_offset_units = units;
    }
}

static float
linear_to_srgb (float c)
{
  if (c <= 0.0031308f)
    return c * 12.92f;
  else
    return 1.055f * powf (c, 1.0f / 2.4f) - 0.055f;
}

static void
linear_to_colorspace (graphene_vec4_t *color, GthreeColorSpace color_space)
{
  if (color_space == GTHREE_COLOR_SPACE_SRGB)
    graphene_vec4_init (color,
                        linear_to_srgb (graphene_vec4_get_x (color)),
                        linear_to_srgb (graphene_vec4_get_y (color)),
                        linear_to_srgb (graphene_vec4_get_z (color)),
                        graphene_vec4_get_w (color));
}

static void
set_clear_color (GthreeRenderer *renderer,
                 const graphene_vec3_t *color,
                 float alpha)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeColorSpace color_space = gthree_renderer_get_output_color_space (renderer);
  graphene_vec4_t c4;

  graphene_vec4_init_from_vec3 (&c4, color, alpha);
  if (!graphene_vec4_equal (&c4, &priv->old_clear_color) ||
      color_space != priv->old_clear_color_space)
    {
      graphene_vec4_t converted = c4;
      linear_to_colorspace (&converted, color_space);
      glClearColor (graphene_vec4_get_x (&converted),
                    graphene_vec4_get_y (&converted),
                    graphene_vec4_get_z (&converted),
                    graphene_vec4_get_w (&converted));
      priv->old_clear_color = c4;
      priv->old_clear_color_space = color_space;
    }
}

static void
set_blending (GthreeRenderer *renderer,
              GthreeBlendMode blending,
              guint blend_equation,
              guint blend_src,
              guint blend_dst)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (blending != priv->old_blending)
    {
      switch (blending)
        {
        default:
        case GTHREE_BLEND_NO:
          glDisable (GL_BLEND);
          break;

        case GTHREE_BLEND_NORMAL:
          glEnable (GL_BLEND);
          glBlendEquationSeparate (GL_FUNC_ADD, GL_FUNC_ADD);
          glBlendFuncSeparate (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
          break;

        case GTHREE_BLEND_ADDITIVE:
          glEnable (GL_BLEND);
          glBlendEquation (GL_FUNC_ADD);
          glBlendFunc (GL_SRC_ALPHA, GL_ONE);
          break;

        case GTHREE_BLEND_SUBTRACTIVE:
          // TODO: Find blendFuncSeparate() combination
          glEnable (GL_BLEND);
          glBlendEquation (GL_FUNC_ADD);
          glBlendFunc (GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
          break;

        case GTHREE_BLEND_MULTIPLY:
          // TODO: Find blendFuncSeparate() combination
          glEnable (GL_BLEND);
          glBlendEquation (GL_FUNC_ADD);
          glBlendFunc (GL_ZERO, GL_SRC_COLOR);
          break;

        case GTHREE_BLEND_CUSTOM:
          glEnable (GL_BLEND);
          break;
        }
      priv->old_blending = blending;
    }

  if (blending == GTHREE_BLEND_CUSTOM)
    {
      if (blend_equation != priv->old_blend_equation)
        {
          glBlendEquation (blend_equation);
          priv->old_blend_equation = blend_equation;
        }

      if (blend_src != priv->old_blend_src || blend_dst != priv->old_blend_dst)
        {
          glBlendFunc (blend_src, blend_dst);

          priv->old_blend_src = blend_src;
          priv->old_blend_dst = blend_dst;
        }
    }
  else
    {
      priv->old_blend_equation = -1;
      priv->old_blend_src = -1;
      priv->old_blend_dst = -1;
    }
}

static void
project_object (GthreeRenderer *renderer,
                GthreeScene    *scene,
                GthreeObject   *object,
                GthreeCamera   *camera,
                int             group_order)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeObject *child;
  GthreeObjectIter iter;
  float z = 0;

  if (!gthree_object_get_visible (object))
    return;

  if (gthree_object_check_layer (object, gthree_object_get_layer_mask (GTHREE_OBJECT (camera))))
    {
      if (GTHREE_IS_GROUP (object))
        {
          group_order = gthree_object_get_render_order (object);
        }
      else if (GTHREE_IS_LIGHT (object))
        {
          priv->lights = g_list_append (priv->lights, object);
          if (gthree_object_get_cast_shadow (object))
            priv->shadows = g_list_append (priv->shadows, object);
        }
      else if (GTHREE_IS_MESH (object) || GTHREE_IS_LINE (object) || GTHREE_IS_SPRITE (object) || GTHREE_IS_POINTS (object))
        {
          if (GTHREE_IS_SKINNED_MESH (object))
            {
              GthreeSkeleton *skeleton = gthree_skinned_mesh_get_skeleton (GTHREE_SKINNED_MESH (object));
              if (skeleton)
                gthree_skeleton_update (skeleton);
            }

          if (!gthree_object_get_is_frustum_culled (object) || gthree_object_is_in_frustum (object, &priv->frustum))
            {
              gthree_object_update (object, renderer);

              if (priv->sort_objects)
                {
                  graphene_vec4_t vector;

                  /* Get position */
                  graphene_matrix_get_row (gthree_object_get_world_matrix (object), 3, &vector);

                  /* project object position to screen */
                  graphene_matrix_transform_vec4 (&priv->proj_screen_matrix, &vector, &vector);

                  z = graphene_vec4_get_z (&vector) / graphene_vec4_get_w (&vector);
                }

              priv->current_render_list->current_z = z;
              priv->current_render_list->current_group_order = group_order;

              gthree_object_fill_render_list (object, priv->current_render_list);
            }
        }
    }

  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    project_object (renderer, scene, child, camera, group_order);
}

static void
material_apply_light_setup (GthreeUniforms *m_uniforms,
                            GthreeLightSetup *light_setup,
                            gboolean update_only)
{
  gthree_uniforms_set_vec3 (m_uniforms, "ambientLightColor", &light_setup->ambient);

  gthree_uniforms_set_uarray (m_uniforms, "directionalLights", light_setup->directional, update_only);
  gthree_uniforms_set_uarray (m_uniforms, "pointLights", light_setup->point, update_only);
  gthree_uniforms_set_uarray (m_uniforms, "spotLights", light_setup->spot, update_only);
  gthree_uniforms_set_uarray (m_uniforms, "hemisphereLights", light_setup->hemi, update_only);

  gthree_uniforms_set_texture_array (m_uniforms, "directionalShadowMap", light_setup->directional_shadow_map);
  gthree_uniforms_set_matrix4_array (m_uniforms, "directionalShadowMatrix", light_setup->directional_shadow_map_matrix);
  gthree_uniforms_set_uarray (m_uniforms, "directionalLightShadows", light_setup->directional_light_shadows, update_only);

  gthree_uniforms_set_texture_array (m_uniforms, "spotShadowMap", light_setup->spot_shadow_map);
  gthree_uniforms_set_matrix4_array (m_uniforms, "spotShadowMatrix", light_setup->spot_shadow_map_matrix);
  gthree_uniforms_set_matrix4_array (m_uniforms, "spotLightMatrix", light_setup->spot_shadow_map_matrix);
  gthree_uniforms_set_uarray (m_uniforms, "spotLightShadows", light_setup->spot_light_shadows, update_only);

  gthree_uniforms_set_texture_array (m_uniforms, "pointShadowMap", light_setup->point_shadow_map);
  gthree_uniforms_set_matrix4_array (m_uniforms, "pointShadowMatrix", light_setup->point_shadow_map_matrix);
  gthree_uniforms_set_uarray (m_uniforms, "pointLightShadows", light_setup->point_light_shadows, update_only);
}

static GthreeTexture *material_get_pmrem_env_map (GthreeMaterial *material);
static gboolean material_uses_env_map (GthreeMaterial *material);
static GthreeTexture *get_scene_environment_pmrem (GthreeRenderer *renderer);
static GthreeTexture *get_or_create_pmrem (GthreeRenderer *renderer, GthreeTexture *cube_tex, gboolean *was_regenerated);

static void
init_material (GthreeRenderer *renderer,
               GthreeMaterial *material,
               GthreeFog *fog,
               GthreeObject *object)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeProgram *program;
  GthreeShader *shader;
  GthreeProgramParameters parameters = {0};
  GthreeUniforms *m_uniforms;
  GthreeMaterialProperties *material_properties = gthree_material_get_properties (material);

  shader = gthree_material_get_shader (material);

  //material.addEventListener( 'dispose', onMaterialDispose );
  //var u, a, identifiers, i, parameters, maxBones, maxShadows, shaderID;


  parameters.precision = GTHREE_PRECISION_HIGH;
  parameters.supports_vertex_textures = priv->supports_vertex_textures;
  parameters.output_color_space = gthree_renderer_get_output_color_space (renderer);

  gthree_material_set_params (material, &parameters);

  parameters.opaque = !gthree_material_get_is_transparent (material) &&
    gthree_material_get_blend_mode (material, NULL, NULL, NULL) == GTHREE_BLEND_NORMAL &&
    !parameters.alpha_to_coverage;

  if (!parameters.env_map && priv->scene_environment &&
      (GTHREE_IS_MESH_STANDARD_MATERIAL (material) ||
       GTHREE_IS_MESH_LAMBERT_MATERIAL (material) ||
       GTHREE_IS_MESH_PHONG_MATERIAL (material)))
    {
      GthreeTexture *effective_env = priv->scene_environment;
      GthreeTexture *scene_env_pmrem = get_scene_environment_pmrem (renderer);
      if (GTHREE_IS_MESH_STANDARD_MATERIAL (material) && scene_env_pmrem)
        effective_env = scene_env_pmrem;

      parameters.env_map = TRUE;
      parameters.env_map_mode = gthree_texture_get_mapping (effective_env);
    }

  /* If the material's env map has a PMREM version in cache, use CUBE_UV mapping.
     For lambert/phong, PMREM is only used for the scene environment (no per-material
     env map), so we check via material_get_pmrem_env_map which returns NULL for those. */
  if (parameters.env_map &&
      parameters.env_map_mode != GTHREE_MAPPING_CUBE_UV_REFLECTION)
    {
      GthreeTexture *env_tex = material_get_pmrem_env_map (material);
      if (env_tex && get_or_create_pmrem (renderer, env_tex, NULL))
        parameters.env_map_mode = GTHREE_MAPPING_CUBE_UV_REFLECTION;
      else if (!env_tex && !material_uses_env_map (material) &&
               get_scene_environment_pmrem (renderer))
        parameters.env_map_mode = GTHREE_MAPPING_CUBE_UV_REFLECTION;
    }

  if (parameters.env_map && parameters.env_map_mode == GTHREE_MAPPING_CUBE_UV_REFLECTION)
    {
      GthreeTexture *env_tex = material_get_pmrem_env_map (material);

      /* If material has a cube env map, look up its PMREM version for meta */
      if (env_tex)
        {
          GthreeTexture *pmrem = get_or_create_pmrem (renderer, env_tex, NULL);
          if (pmrem)
            env_tex = pmrem;
        }
      else
        {
          GthreeTexture *scene_env_pmrem = get_scene_environment_pmrem (renderer);
          if (scene_env_pmrem)
            env_tex = scene_env_pmrem;
          else
            env_tex = priv->scene_environment;
        }
      if (env_tex)
        {
          float *meta = g_object_get_data (G_OBJECT (env_tex), "cubeuv-meta");
          if (meta)
            {
              parameters.cubeuv_texel_width = meta[0];
              parameters.cubeuv_texel_height = meta[1];
              parameters.cubeuv_max_mip = meta[2];
            }
        }
    }

  parameters.num_dir_lights = priv->light_setup.directional->len;
  parameters.num_point_lights = priv->light_setup.point->len;
  parameters.num_spot_lights = priv->light_setup.spot->len;
  parameters.num_hemi_lights = priv->light_setup.hemi->len;
  parameters.num_dir_light_shadows = priv->light_setup.directional_light_shadows->len;
  parameters.num_point_light_shadows = priv->light_setup.point_light_shadows->len;
  parameters.num_spot_light_shadows = priv->light_setup.spot_light_shadows->len;

  parameters.skinning = GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material));
  parameters.instancing = GTHREE_IS_INSTANCED_MESH (object);
  parameters.instancing_color = GTHREE_IS_INSTANCED_MESH (object) &&
    gthree_instanced_mesh_get_instance_color (GTHREE_INSTANCED_MESH (object)) != NULL;
  parameters.instancing_morph = GTHREE_IS_INSTANCED_MESH (object) &&
    gthree_instanced_mesh_get_morph_texture (GTHREE_INSTANCED_MESH (object)) != NULL;

  parameters.morph_targets = GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_morph_targets (GTHREE_MESH_MATERIAL (material));
  parameters.morph_normals = GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_morph_normals (GTHREE_MESH_MATERIAL (material));

  if (parameters.morph_targets)
    {
      GthreeGeometry *geom = NULL;
      if (GTHREE_IS_MESH (object))
        geom = gthree_mesh_get_geometry (GTHREE_MESH (object));

      if (geom)
        {
          GPtrArray *morph_pos = gthree_geometry_get_morph_attributes (geom, "position");
          if (morph_pos && morph_pos->len > 0)
            {
              GPtrArray *morph_norm = gthree_geometry_get_morph_attributes (geom, "normal");
              GPtrArray *morph_col = gthree_geometry_get_morph_attributes (geom, "color");
              int s = 1;
              if (morph_norm && morph_norm->len > 0)
                s = 2;
              if (morph_col && morph_col->len > 0)
                s = 3;
              parameters.morph_targets_count = morph_pos->len;
              parameters.morph_texture_stride = s;
            }
        }
    }

  parameters.num_clipping_planes = priv->num_clipping_planes;
  parameters.num_clip_intersection = priv->num_clipping_intersections;

  parameters.shadow_map_enabled = priv->shadowmap_enabled && gthree_object_get_receive_shadow (object) && priv->shadows != NULL;
  parameters.shadow_map_type = priv->shadowmap_type;
  parameters.tone_mapping = priv->tone_mapping;

  parameters.fog = fog != NULL;
  parameters.use_fog = gthree_material_get_fog (material);
  parameters.fog_exp = fog != NULL && gthree_fog_get_style (fog) == GTHREE_FOG_STYLE_EXP2;

  program = gthree_program_cache_get (priv->program_cache, shader, &parameters, renderer);
  /* This is owned by the cache, so it will live as long as the renderer (as it owns the cache and it never frees) */
  /* This isn't a ref to avoid leaking the program until something else uses the material */
  material_properties->program = program;

  // TODO: thee.js uses the lightstate current_hash and other stuff to avoid some stuff here?
  // I think it caches the material uniforms we calculate here and avoid reloading if switching to a new program?

  m_uniforms = gthree_shader_get_uniforms (shader);

  // store the light setup it was created for
  material_properties->light_hash = priv->light_setup.hash;

  if (!GTHREE_IS_SHADER_MATERIAL (material)
#ifdef TODO
      || material.clipping === true
#endif
      )
    {
      GthreeUniform *uni =  gthree_uniforms_lookup (m_uniforms, q_clippingPlanes);
      if (uni == NULL)
        {
          uni = gthree_uniform_newq (q_clippingPlanes, GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY);
          gthree_uniforms_add (m_uniforms, uni); // takes ownership
        }
      material_properties->num_clipping_planes = priv->num_clipping_planes;
      material_properties->num_intersection = priv->num_clipping_intersections;
    }

  material_properties->fog = fog;
  material_properties->output_color_space = parameters.output_color_space;
  material_properties->tone_mapping = priv->tone_mapping;

  material_apply_light_setup (m_uniforms, &priv->light_setup, FALSE);

  gthree_shader_update_uniform_locations_for_program (shader, program);
}

#if 0
static void
print_matrix4 (float *s)
{
  int i,j;
  for (i = 0; i < 4; i++)
    {
      if (i == 0)
        g_print("[ ");
      else
        g_print("  ");
      for (j = 0; j < 4; j++)
        {
          if (j != 0)
            g_print (", ");
          g_print ("%f", *s++);
        }
      if (i == 3)
        g_print("]\n");
      else
        g_print("\n");
    }
}
#endif

static void
setup_lights (GthreeRenderer *renderer, GthreeCamera *camera)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeLightSetup *setup = &priv->light_setup;
  GList *l;

  graphene_vec3_init (&setup->ambient, 0, 0, 0);

  g_ptr_array_set_size (setup->directional, 0);
  g_ptr_array_set_size (setup->directional_shadow_map, 0);
  g_array_set_size (setup->directional_shadow_map_matrix, 0);
  g_ptr_array_set_size (setup->directional_light_shadows, 0);
  g_ptr_array_set_size (setup->point, 0);
  g_ptr_array_set_size (setup->point_shadow_map, 0);
  g_array_set_size (setup->point_shadow_map_matrix, 0);
  g_ptr_array_set_size (setup->point_light_shadows, 0);
  g_ptr_array_set_size (setup->spot, 0);
  g_ptr_array_set_size (setup->spot_shadow_map, 0);
  g_array_set_size (setup->spot_shadow_map_matrix, 0);
  g_ptr_array_set_size (setup->spot_light_shadows, 0);
  g_ptr_array_set_size (setup->hemi, 0);

  for (l = priv->lights; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      if (gthree_object_get_cast_shadow (GTHREE_OBJECT (light)))
        gthree_light_setup (light, camera, setup);
    }

  for (l = priv->lights; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      if (!gthree_object_get_cast_shadow (GTHREE_OBJECT (light)))
        gthree_light_setup (light, camera, setup);
    }

  setup->hash.num_directional = setup->directional->len;
  setup->hash.num_point = setup->point->len;
  setup->hash.num_spot = setup->spot->len;
  setup->hash.num_hemi = setup->hemi->len;
  setup->hash.num_shadow = setup->shadow->len;
  setup->hash.num_dir_shadows = setup->directional_light_shadows->len;
  setup->hash.num_spot_shadows = setup->spot_light_shadows->len;
  setup->hash.num_point_shadows = setup->point_light_shadows->len;
}

static void *
project_planes (GthreeRenderer *renderer,
                const graphene_plane_t *planes,
                int n_planes,
                GthreeCamera *camera,
                int dst_offset,
                gboolean skip_transform)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  guint flat_size = dst_offset + n_planes * 4;

  g_array_set_size (priv->clipping_state, flat_size);

  if (n_planes != 0)
    {
      graphene_matrix_t viewNormalMatrix;
      float *dst_array;

      dst_array = (float *)priv->clipping_state->data;

      if (!skip_transform)
        {
          const graphene_matrix_t *viewMatrix = gthree_camera_get_world_inverse_matrix (camera);

          /* Get normal matrix */
          graphene_matrix_inverse (viewMatrix, &viewNormalMatrix);
          graphene_matrix_transpose (&viewNormalMatrix, &viewNormalMatrix);

          for (int i = 0, i4 = dst_offset; i != n_planes; i++, i4 += 4)
            {
              graphene_plane_t transformed_plane;
              graphene_vec3_t normal;

              graphene_plane_transform (&planes[i], viewMatrix, &viewNormalMatrix, &transformed_plane);
              graphene_plane_get_normal (&transformed_plane, &normal);

              dst_array[i4+0] = graphene_vec3_get_x (&normal);
              dst_array[i4+1] = graphene_vec3_get_y (&normal);
              dst_array[i4+2] = graphene_vec3_get_z (&normal);
              dst_array[i4+3] = graphene_plane_get_constant (&transformed_plane);
            }
        }
      else
        {
          for (int i = 0, i4 = dst_offset; i != n_planes; i++, i4 += 4)
            {
              graphene_vec3_t normal;
              float constant;

              graphene_plane_get_normal (&planes[i], &normal);
              constant = graphene_plane_get_constant (&planes[i]);

              dst_array[i4+0] = graphene_vec3_get_x (&normal);
              dst_array[i4+1] = graphene_vec3_get_y (&normal);
              dst_array[i4+2] = graphene_vec3_get_z (&normal);
              dst_array[i4+3] = constant;
            }
        }
    }

  priv->num_clipping_planes = n_planes;

  return NULL;
}

static gboolean
clipping_init (GthreeRenderer *renderer,
               GthreeCamera *camera)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  gboolean enabled;

  enabled =
    priv->clipping_planes->len != 0 ||
    priv->local_clipping_enabled ||
    // enable state of previous frame - the clipping code has to
    // run another frame in order to reset the state:
    priv->old_num_global_clipping_planes != 0 ||
    priv->old_local_clipping_enabled;

  project_planes (renderer,
                  (const graphene_plane_t *)priv->clipping_planes->data,
                  priv->clipping_planes->len,
                  camera,
                  0, FALSE);

  priv->old_local_clipping_enabled = priv->local_clipping_enabled;
  priv->old_num_global_clipping_planes = priv->num_clipping_planes;
  priv->clipping_state_is_global = TRUE;

  /* Save global state */
  g_array_set_size (priv->global_clipping_state, priv->clipping_state->len);
  memcpy ((guchar *)priv->global_clipping_state->data, (guchar *)priv->clipping_state->data,
          sizeof (float) * priv->clipping_state->len);

  return enabled;
}

static void
clipping_begin_shadows (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->rendering_shadows = TRUE;
  // TODO
}

static void
clipping_end_shadows (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->rendering_shadows = FALSE;
  // TODO
}

static void
clipping_reset_global_state (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->clipping_state_is_global)
    return;

  priv->clipping_state_is_global = TRUE;

  g_array_set_size (priv->clipping_state, priv->global_clipping_state->len);
  memcpy ((guchar *)priv->clipping_state->data, (guchar *)priv->global_clipping_state->data,
          sizeof (float) * priv->global_clipping_state->len);

  priv->num_clipping_planes = priv->old_num_global_clipping_planes;
  priv->num_clipping_intersections = 0;
}

static void
clipping_set_state (GthreeRenderer *renderer, GthreeCamera *camera, GthreeMaterial *material, gboolean use_cache)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GArray *material_planes = gthree_material_get_clipping_planes (material);
  gboolean clip_shadows = FALSE; // gthree_material_get_clip_shadows (material);
  int i;

  if (!priv->old_local_clipping_enabled ||
      material_planes == NULL || material_planes->len == 0 ||
      (priv->rendering_shadows && !clip_shadows))
    {
      // there's no local clipping
      if (priv->rendering_shadows)
        {
          // there's no global clipping
          //TODO: projectPlanes( null );
        }
      else
        {
          clipping_reset_global_state (renderer);
        }
    }
  else
    {
      int n_global = priv->rendering_shadows ? 0 : priv->old_num_global_clipping_planes;
      int l_global = n_global * 4;

      /* TODO: We're not using the caching of materials clipping planes from three.js */

      project_planes (renderer,
                      (const graphene_plane_t *)material_planes->data,
                      material_planes->len,
                      camera,
                      l_global, FALSE);


      /* Copy in global planes first */
      if (n_global > 0)
        {
          float *src_array = (float *)priv->global_clipping_state->data;
          float *dst_array = (float *)priv->clipping_state->data;

          for (i = 0; i < l_global; i++)
            dst_array[i] = src_array[i];

          priv->num_clipping_planes += n_global;
        }

      priv->num_clipping_intersections = gthree_material_get_clip_intersection (material) ? material_planes->len :  0;
      priv->clipping_state_is_global = FALSE;
    }
}

#define SHADER_MAP_MORPHING_FLAG (1<<0)
#define SHADER_MAP_SKINNING_FLAG (1<<1)

static GthreeMaterial *
getDepthMaterial (GthreeRenderer *renderer,
                  GthreeObject *object,
                  GthreeGeometry *geometry,
                  GthreeMaterial *material,
                  gboolean isPointLight,
                  const graphene_vec3_t *lightPositionWorld,
                  float shadowCameraNear,
                  float shadowCameraFar)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeMaterial *result = NULL;
  GthreeMaterial *customMaterial = NULL;
  GPtrArray *materialVariants = NULL;

  if (priv->shadowmap_depth_materials == NULL)
    {
      priv->shadowmap_depth_materials = g_ptr_array_new_with_free_func (g_object_unref);
      priv->shadowmap_distance_materials = g_ptr_array_new_with_free_func (g_object_unref);

      for (int i = 0; i < 4; i++)
        {
          gboolean useMorphing = (i & SHADER_MAP_MORPHING_FLAG) != 0;
          gboolean useSkinning = (i & SHADER_MAP_SKINNING_FLAG) != 0;

          GthreeMeshDepthMaterial *m = gthree_mesh_depth_material_new ();
          gthree_mesh_depth_material_set_depth_packing_format (m, GTHREE_DEPTH_PACKING_FORMAT_RGBA);

          gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (m), useMorphing);
          gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (m), useSkinning);
          g_ptr_array_add (priv->shadowmap_depth_materials, m);

          GthreeMeshDistanceMaterial *m2 = gthree_mesh_distance_material_new ();
          gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (m2), useMorphing);
          gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (m2), useSkinning);
          g_ptr_array_add (priv->shadowmap_distance_materials, m2);
        }
    }

  materialVariants = priv->shadowmap_depth_materials;
#ifdef TODO
  var customMaterial = object.customDepthMaterial;
#endif

  if (isPointLight)
    {
      materialVariants = priv->shadowmap_distance_materials;
#ifdef TODO
      customMaterial = object.customDistanceMaterial;
#endif
    }

  if (!customMaterial)
    {
      gboolean useMorphing = FALSE;
      gboolean useSkinning = FALSE;
      int variantIndex = 0;

      if (GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_morph_targets (GTHREE_MESH_MATERIAL (material)))
        {
          GPtrArray *morphPosition = gthree_geometry_get_morph_attributes (geometry, "position");
          useMorphing = morphPosition != NULL && morphPosition->len > 0;
        }

      if (GTHREE_IS_SKINNED_MESH (object) &&
          GTHREE_IS_MESH_MATERIAL (material) && !gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material)))
          g_warning ("GThreeSkinnedMesh with material.skinning set to false: %p", object);

      useSkinning =
        GTHREE_IS_SKINNED_MESH (object) &&
        GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material));

      if (useMorphing)
        variantIndex |= SHADER_MAP_MORPHING_FLAG;
      if (useSkinning)
        variantIndex |= SHADER_MAP_SKINNING_FLAG;

      result = g_ptr_array_index (materialVariants, variantIndex);
    }
  else
    {
      result = customMaterial;
    }

#ifdef TODO
  if ( _renderer.localClippingEnabled &&
       material.clipShadows === true &&
       material.clippingPlanes.length !== 0 ) {
    // in this case we need a unique material instance reflecting the
    // appropriate state

    var keyA = result.uuid, keyB = material.uuid;
    var materialsForVariant = _materialCache[ keyA ];

    if ( materialsForVariant === undefined ) {
      materialsForVariant = {};
      _materialCache[ keyA ] = materialsForVariant;
    }

    var cachedMaterial = materialsForVariant[ keyB ];
    if ( cachedMaterial === undefined ) {
      cachedMaterial = result.clone();
      materialsForVariant[ keyB ] = cachedMaterial;
    }

    result = cachedMaterial;
  }
#endif

  gthree_material_set_is_visible (result, gthree_material_get_is_visible (material));
  if (GTHREE_MESH_MATERIAL (material))
    gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (result),
                                           gthree_mesh_material_get_is_wireframe (GTHREE_MESH_MATERIAL (material)));

#ifdef TODO
  result.side = ( material.shadowSide != null ) ? material.shadowSide : shadowSide[ material.side ];
#endif

#ifdef TODO
  result.clipShadows = material.clipShadows;
  result.clippingPlanes = material.clippingPlanes;
  result.clipIntersection = material.clipIntersection;
#endif

#ifdef TODO
  result.wireframeLinewidth = material.wireframeLinewidth;
  result.linewidth = material.linewidth;
#endif

  if (isPointLight && GTHREE_IS_MESH_DISTANCE_MATERIAL (result))
    {
      gthree_mesh_distance_material_set_reference_point (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                         lightPositionWorld);
      gthree_mesh_distance_material_set_near_distance (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                       shadowCameraNear);
      gthree_mesh_distance_material_set_far_distance (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                      shadowCameraFar);
    }

  return result;
}

static void
shadow_map_render_object (GthreeRenderer *renderer,
                          GthreeObject *object,
                          GthreeCamera *camera,
                          graphene_frustum_t *frustum,
                          GthreeCamera *shadow_camera,
                          const graphene_vec3_t *_lightPositionWorld,
                          gboolean is_point_light)
{
  GthreeObject *child;
  GthreeObjectIter iter;

  if (!gthree_object_get_visible (object))
    return;

  if (gthree_object_check_layer (object, gthree_object_get_layer_mask (GTHREE_OBJECT (camera))) &&
      (GTHREE_IS_MESH (object) || GTHREE_IS_LINE (object) || GTHREE_IS_POINTS (object)))
    {
      if (gthree_object_get_cast_shadow (object) &&
          (!gthree_object_get_is_frustum_culled (object) || gthree_object_is_in_frustum (object, frustum)))
        {
          GthreeGeometry *geometry = NULL;
          GthreeMaterial *material = NULL;
          gboolean uses_groups = FALSE;

          gthree_object_update_matrix_view (object, gthree_camera_get_world_inverse_matrix (shadow_camera));
          unbind_vao (renderer);
          gthree_object_update (object, renderer);

          // TODO: Abstract this out into vfuncs
          if (GTHREE_IS_MESH (object))
            {
              // TODO: Handle multi material
              geometry = gthree_mesh_get_geometry (GTHREE_MESH (object));
              uses_groups = gthree_mesh_get_n_materials (GTHREE_MESH (object)) > 1;
              material = gthree_mesh_get_material (GTHREE_MESH (object), 0);
            }
          else
            {
              g_warning ("Unsupported object type for shadows: %s", g_type_name_from_instance ((gpointer)object));
            }

          if (uses_groups)
            {
#ifdef TODO
              var groups = geometry.groups;

              for ( var k = 0, kl = groups.length; k < kl; k ++ )
                {
                  var group = groups[ k ];
                  var groupMaterial = material[ group.materialIndex ];

                  if ( groupMaterial && groupMaterial.visible )
                    {
                      var depthMaterial = getDepthMaterial( object, groupMaterial, is_point_light, _lightPositionWorld, shadow_camera.near, shadow_camera.far );
                      _renderer.renderBufferDirect( shadow_camera, null, geometry, depthMaterial, object, group );
                    }
                }
#endif
            }
          else if (gthree_material_get_is_visible (material))
            {
              GthreeMaterial *depthMaterial = getDepthMaterial (renderer, object, geometry, material, is_point_light, _lightPositionWorld,
                                                                gthree_camera_get_near (shadow_camera), gthree_camera_get_far (shadow_camera));
              GthreeRenderListItem item = { object, geometry, depthMaterial, NULL, 0.0, 0 };
              render_item (renderer, shadow_camera, NULL, depthMaterial, &item, FALSE);
            }
        }
    }

  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    shadow_map_render_object (renderer, child, camera, frustum, shadow_camera, _lightPositionWorld, is_point_light);
}


static void
render_shadow_map (GthreeRenderer *renderer,
                   GthreeScene *scene,
                   GthreeCamera *camera)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_autoptr(GthreeRenderTarget) current_render_target = NULL;
  int current_active_cube_face;
  int current_active_mipmap_level;
  GList *l;
  int faceCount;
  graphene_vec3_t c;

  if (!priv->shadowmap_enabled)
    return;

  if (!priv->shadowmap_auto_update && !priv->shadowmap_needs_update)
    return;

  if (priv->shadows == NULL)
    return;

  push_debug_group ("rendering shadow maps");

  g_set_object (&current_render_target,  priv->current_render_target);
  current_active_cube_face = priv->current_active_cube_face;
  current_active_mipmap_level = priv->current_active_mipmap_level;

  // Set GL state for depth map.
  set_blending (renderer, GTHREE_BLEND_NO, 0, 0, 0);
  set_depth_test (renderer, TRUE);

  set_clear_color (renderer, graphene_vec3_init (&c, 1, 1, 1), 1);

#ifdef TODO
  _state.setScissorTest( false );
#endif

  // render depth map
  for (l = priv->shadows; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      GthreeLightShadow *shadow = gthree_light_get_shadow (light);
      graphene_vec4_t cube2DViewPorts[6];

      if (shadow == NULL)
        {
          g_warning ("light has no shadow.");
          continue;
        }

      GthreeCamera *shadow_camera = gthree_light_shadow_get_camera (shadow);

      int shadow_map_width = MIN (gthree_light_shadow_get_map_width (shadow), priv->max_texture_size);
      int shadow_map_height = MIN (gthree_light_shadow_get_map_height (shadow), priv->max_texture_size);

      push_debug_group ("shadow maps light %p", light);

      if (GTHREE_IS_POINT_LIGHT (light))
        {
          int vpWidth = shadow_map_width;
          int vpHeight = shadow_map_height;

          // These viewports map a cube-map onto a 2D texture with the
          // following orientation:
          //
          //  xzXZ
          //   y Y
          //
          // X - Positive x direction
          // x - Negative x direction
          // Y - Positive y direction
          // y - Negative y direction
          // Z - Positive z direction
          // z - Negative z direction

          // positive X
          graphene_vec4_init (&cube2DViewPorts[0],
                              vpWidth * 2, vpHeight, vpWidth, vpHeight);
          // negative X
          graphene_vec4_init (&cube2DViewPorts[1],
                              0, vpHeight, vpWidth, vpHeight );
          // positive Z
          graphene_vec4_init (&cube2DViewPorts[2],
                              vpWidth * 3, vpHeight, vpWidth, vpHeight );
          // negative Z
          graphene_vec4_init (&cube2DViewPorts[3],
                              vpWidth, vpHeight, vpWidth, vpHeight );
          // positive Y
          graphene_vec4_init (&cube2DViewPorts[4],
                              vpWidth * 3, 0, vpWidth, vpHeight );
          // negative Y
          graphene_vec4_init (&cube2DViewPorts[5],
                              vpWidth, 0, vpWidth, vpHeight );

          shadow_map_width *= 4;
          shadow_map_height *= 2;
        }

      GthreeRenderTarget *shadow_map = gthree_light_shadow_get_map (shadow);

      if (shadow_map == NULL)
        {
          shadow_map = gthree_render_target_new (shadow_map_width, shadow_map_height);

          GthreeTexture *texture = gthree_render_target_get_texture (shadow_map);
          gthree_texture_set_mag_filter (texture, GTHREE_FILTER_NEAREST);
          gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);

          GthreeTexture *depth_tex = gthree_texture_new_empty (0, 0, GTHREE_MEMORY_FORMAT_R8G8B8A8);
          gthree_texture_set_mag_filter (depth_tex, GTHREE_FILTER_LINEAR);
          gthree_texture_set_min_filter (depth_tex, GTHREE_FILTER_LINEAR);
          gthree_render_target_set_depth_texture (shadow_map, depth_tex);
          gthree_render_target_set_stencil_buffer (shadow_map, FALSE);
          g_object_unref (depth_tex);

          gthree_light_shadow_set_map (shadow, shadow_map);

          gthree_camera_update (shadow_camera);
        }

      if (GTHREE_IS_SPOT_LIGHT_SHADOW (shadow))
        gthree_spot_light_shadow_update (GTHREE_SPOT_LIGHT_SHADOW (shadow), GTHREE_SPOT_LIGHT (light));

      graphene_matrix_t *shadowMatrix = gthree_light_shadow_get_matrix (shadow);

      graphene_vec4_t _lightPositionWorld4;
      graphene_matrix_get_row (gthree_object_get_world_matrix (GTHREE_OBJECT (light)),
                               3, &_lightPositionWorld4);
      graphene_vec3_t _lightPositionWorld;
      graphene_vec4_get_xyz (&_lightPositionWorld4, &_lightPositionWorld);

      gthree_object_set_position (GTHREE_OBJECT (shadow_camera), &_lightPositionWorld);

      if (GTHREE_IS_POINT_LIGHT (light))
        {
          faceCount = 6;

          // for point lights we set the shadow matrix to be a translation-only matrix
          // equal to inverse of the light's position
          graphene_point3d_t p;
          graphene_matrix_init_translate (shadowMatrix,
                                          graphene_point3d_init (&p,
                                                                 -graphene_vec3_get_x (&_lightPositionWorld),
                                                                 -graphene_vec3_get_y (&_lightPositionWorld),
                                                                 -graphene_vec3_get_z (&_lightPositionWorld)));
        }
      else
        {
          faceCount = 1;

          g_autoptr(GthreeObject) light_target = NULL;
          g_object_get (light, "target", &light_target, NULL);

          graphene_vec4_t _lookTarget;
          graphene_matrix_get_row (gthree_object_get_world_matrix (light_target),
                                   3, &_lookTarget);

          graphene_point3d_t p;
          gthree_object_look_at_xyz (GTHREE_OBJECT (shadow_camera),
                                     graphene_vec4_get_x (&_lookTarget),
                                     graphene_vec4_get_y (&_lookTarget),
                                     graphene_vec4_get_z (&_lookTarget));
          gthree_object_update_matrix_world (GTHREE_OBJECT (shadow_camera), FALSE);
          gthree_camera_update_matrix (shadow_camera);

          // compute shadow matrix
          graphene_matrix_init_scale (shadowMatrix, 0.5, 0.5, 0.5);
          graphene_matrix_translate (shadowMatrix, graphene_point3d_init (&p, 0.5, 0.5, 0.5));

          graphene_matrix_multiply (gthree_camera_get_projection_matrix (shadow_camera),
                                    shadowMatrix,
                                    shadowMatrix);
          graphene_matrix_multiply (gthree_camera_get_world_inverse_matrix (shadow_camera),
                                    shadowMatrix,
                                    shadowMatrix);
        }

      gthree_renderer_set_render_target (renderer, shadow_map, 0, 0);
      gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);

      // render shadow map for each cube face (if omni-directional) or
      // run a single pass if not
      for (int face = 0; face < faceCount; face++)
        {
          if (GTHREE_IS_POINT_LIGHT (light))
            {
              graphene_vec3_t _lookTarget;
              graphene_vec3_add (gthree_object_get_position (GTHREE_OBJECT (shadow_camera)),
                                 &cube_directions[face], &_lookTarget);

              gthree_object_set_up (GTHREE_OBJECT (shadow_camera), &cube_ups[face]);
              gthree_object_look_at (GTHREE_OBJECT (shadow_camera), &_lookTarget);

              gthree_object_update_matrix_world (GTHREE_OBJECT (shadow_camera), FALSE);
              gthree_camera_update_matrix (shadow_camera);

              graphene_vec4_t *vpDimensions = &cube2DViewPorts[face];

              glViewport (graphene_vec4_get_x (vpDimensions),
                          graphene_vec4_get_y (vpDimensions),
                          graphene_vec4_get_z (vpDimensions),
                          graphene_vec4_get_w (vpDimensions));
            }

          // update camera matrices and frustum
          graphene_matrix_t _projScreenMatrix;
          graphene_frustum_t frustum;

          gthree_camera_get_proj_screen_matrix (shadow_camera, &_projScreenMatrix);
          graphene_frustum_init_from_matrix (&frustum, &_projScreenMatrix);

          // set object matrices & frustum culling
          shadow_map_render_object (renderer, GTHREE_OBJECT (scene), camera, &frustum, shadow_camera,
                                    &_lightPositionWorld,
                                    GTHREE_IS_POINT_LIGHT (light));
        }

      pop_debug_group ();
    }

  priv->shadowmap_needs_update = FALSE;

  gthree_renderer_set_render_target (renderer, current_render_target,
                                     current_active_cube_face,
                                     current_active_mipmap_level);

  pop_debug_group ();
}


// If uniforms are marked as clean, they don't need to be loaded to the GPU.
static void
mark_uniforms_lights_needs_update (GthreeUniforms *uniforms, gboolean needs_update)
{
  GthreeUniform *uni;

  uni = gthree_uniforms_lookup (uniforms, q_ambientLightColor);
  if (uni)
    gthree_uniform_set_needs_update (uni, needs_update);

  uni = gthree_uniforms_lookup (uniforms, q_directionalLights);
  if (uni)
    gthree_uniform_set_needs_update (uni, needs_update);

  uni = gthree_uniforms_lookup (uniforms, q_pointLights);
  if (uni)
    gthree_uniform_set_needs_update (uni, needs_update);

  uni = gthree_uniforms_lookup (uniforms, q_hemisphereLights);
  if (uni)
    gthree_uniform_set_needs_update (uni, needs_update);

  uni = gthree_uniforms_lookup (uniforms, q_spotLights);
  if (uni)
    gthree_uniform_set_needs_update (uni, needs_update);

}

static void
refresh_uniforms_fog (GthreeRenderer *renderer,
                      GthreeUniforms *uniforms,
                      GthreeFog *fog)
{
  GthreeUniform *uni;

  uni = gthree_uniforms_lookup_from_string (uniforms, "fogColor");
  if (uni != NULL)
    {
      const graphene_vec3_t *color = gthree_fog_get_color (fog);
      graphene_vec4_t c4;
      graphene_vec4_init_from_vec3 (&c4, color, 1.0f);
      linear_to_colorspace (&c4, gthree_renderer_get_output_color_space (renderer));
      graphene_vec3_t converted;
      graphene_vec3_init (&converted,
                          graphene_vec4_get_x (&c4),
                          graphene_vec4_get_y (&c4),
                          graphene_vec4_get_z (&c4));
      gthree_uniform_set_vec3 (uni, &converted);
    }

  if (gthree_fog_get_style (fog) == GTHREE_FOG_STYLE_LINEAR)
    {
      uni = gthree_uniforms_lookup_from_string (uniforms, "fogNear");
      if (uni != NULL)
        gthree_uniform_set_float (uni, gthree_fog_get_near (fog));
      uni = gthree_uniforms_lookup_from_string (uniforms, "fogFar");
      if (uni != NULL)
        gthree_uniform_set_float (uni, gthree_fog_get_far (fog));
    }
  else
    {
      uni = gthree_uniforms_lookup_from_string (uniforms, "fogDensity");
      if (uni != NULL)
        gthree_uniform_set_float (uni, gthree_fog_get_density (fog));
    }
}


static const guint16 dfg_lut_data[512] = {
  0x30b5, 0x3ad1, 0x314c, 0x3a4d, 0x33d2, 0x391c, 0x35ef, 0x3828, 0x37f3, 0x36a6, 0x38d1, 0x3539, 0x3979, 0x3410, 0x39f8, 0x3252,
  0x3a53, 0x30f0, 0x3a94, 0x2fc9, 0x3abf, 0x2e35, 0x3ada, 0x2d05, 0x3ae8, 0x2c1f, 0x3aed, 0x2ae0, 0x3aea, 0x29d1, 0x3ae1, 0x28ff,
  0x3638, 0x38e4, 0x364a, 0x38ce, 0x3699, 0x385e, 0x374e, 0x372c, 0x3839, 0x35a4, 0x38dc, 0x3462, 0x396e, 0x32c4, 0x39de, 0x3134,
  0x3a2b, 0x3003, 0x3a59, 0x2e3a, 0x3a6d, 0x2ce1, 0x3a6e, 0x2bba, 0x3a5f, 0x2a33, 0x3a49, 0x290a, 0x3a2d, 0x2826, 0x3a0a, 0x26e8,
  0x3894, 0x36d7, 0x3897, 0x36c9, 0x38a3, 0x3675, 0x38bc, 0x35ac, 0x38ee, 0x349c, 0x393e, 0x3332, 0x3997, 0x3186, 0x39e2, 0x3038,
  0x3a13, 0x2e75, 0x3a29, 0x2cf5, 0x3a2d, 0x2bac, 0x3a21, 0x29ff, 0x3a04, 0x28bc, 0x39dc, 0x2790, 0x39ad, 0x261a, 0x3978, 0x24fa,
  0x39ac, 0x34a8, 0x39ac, 0x34a3, 0x39ae, 0x3480, 0x39ae, 0x3423, 0x39b1, 0x330e, 0x39c2, 0x31a9, 0x39e0, 0x3063, 0x39fc, 0x2eb5,
  0x3a0c, 0x2d1d, 0x3a14, 0x2bcf, 0x3a07, 0x29ff, 0x39e9, 0x28a3, 0x39be, 0x273c, 0x3989, 0x25b3, 0x394a, 0x2488, 0x3907, 0x2345,
  0x3a77, 0x3223, 0x3a76, 0x321f, 0x3a73, 0x3204, 0x3a6a, 0x31b3, 0x3a58, 0x3114, 0x3a45, 0x303b, 0x3a34, 0x2eb6, 0x3a26, 0x2d31,
  0x3a1e, 0x2bef, 0x3a0b, 0x2a0d, 0x39ec, 0x28a1, 0x39c0, 0x271b, 0x3987, 0x2580, 0x3944, 0x2449, 0x38fa, 0x22bd, 0x38ac, 0x2155,
  0x3b07, 0x2fca, 0x3b06, 0x2fca, 0x3b00, 0x2fb8, 0x3af4, 0x2f7c, 0x3adb, 0x2eea, 0x3ab4, 0x2e00, 0x3a85, 0x2cec, 0x3a5e, 0x2bc5,
  0x3a36, 0x2a00, 0x3a0d, 0x2899, 0x39dc, 0x2707, 0x39a0, 0x2562, 0x395a, 0x2424, 0x390b, 0x2268, 0x38b7, 0x20fd, 0x385f, 0x1fd1,
  0x3b69, 0x2cb9, 0x3b68, 0x2cbb, 0x3b62, 0x2cbb, 0x3b56, 0x2cae, 0x3b3b, 0x2c78, 0x3b0d, 0x2c0a, 0x3acf, 0x2ae3, 0x3a92, 0x2998,
  0x3a54, 0x2867, 0x3a17, 0x26d0, 0x39d3, 0x253c, 0x3989, 0x2402, 0x3935, 0x2226, 0x38dc, 0x20bd, 0x387d, 0x1f54, 0x381d, 0x1db3,
  0x3ba9, 0x296b, 0x3ba8, 0x296f, 0x3ba3, 0x297b, 0x3b98, 0x2987, 0x3b7f, 0x2976, 0x3b4e, 0x2927, 0x3b0e, 0x2895, 0x3ac2, 0x27b7,
  0x3a73, 0x263b, 0x3a23, 0x24e7, 0x39d0, 0x239b, 0x3976, 0x21d9, 0x3917, 0x207e, 0x38b2, 0x1ee7, 0x384b, 0x1d53, 0x37c7, 0x1c1e,
  0x3bd2, 0x25cb, 0x3bd1, 0x25d3, 0x3bcd, 0x25f0, 0x3bc2, 0x261f, 0x3bad, 0x2645, 0x3b7d, 0x262d, 0x3b3e, 0x25c4, 0x3aec, 0x250f,
  0x3a93, 0x243a, 0x3a32, 0x22ce, 0x39d0, 0x215b, 0x3969, 0x202a, 0x38fe, 0x1e6e, 0x388f, 0x1cf1, 0x381f, 0x1b9b, 0x3762, 0x19dd,
  0x3be9, 0x21ab, 0x3be9, 0x21b7, 0x3be5, 0x21e5, 0x3bdd, 0x2241, 0x3bc9, 0x22a7, 0x3ba0, 0x22ec, 0x3b62, 0x22cd, 0x3b0f, 0x2247,
  0x3aae, 0x2175, 0x3a44, 0x2088, 0x39d4, 0x1f49, 0x3960, 0x1dbe, 0x38e9, 0x1c77, 0x3870, 0x1ae8, 0x37f1, 0x1953, 0x3708, 0x181b,
  0x3bf6, 0x1cea, 0x3bf6, 0x1cfb, 0x3bf3, 0x1d38, 0x3bec, 0x1dbd, 0x3bda, 0x1e7c, 0x3bb7, 0x1f25, 0x3b7d, 0x1f79, 0x3b2c, 0x1f4c,
  0x3ac6, 0x1ea6, 0x3a55, 0x1dbb, 0x39da, 0x1cbd, 0x395a, 0x1b9d, 0x38d8, 0x1a00, 0x3855, 0x18ac, 0x37ab, 0x173c, 0x36b7, 0x1598,
  0x3bfc, 0x1736, 0x3bfc, 0x1759, 0x3bf9, 0x17e7, 0x3bf4, 0x1896, 0x3be4, 0x1997, 0x3bc6, 0x1aa8, 0x3b91, 0x1b84, 0x3b43, 0x1bd2,
  0x3ade, 0x1b8a, 0x3a65, 0x1acd, 0x39e2, 0x19d3, 0x3957, 0x18cd, 0x38ca, 0x17b3, 0x383e, 0x1613, 0x376d, 0x14bf, 0x366f, 0x135e,
  0x3bff, 0x101b, 0x3bff, 0x1039, 0x3bfc, 0x10c8, 0x3bf9, 0x1226, 0x3bea, 0x1428, 0x3bcf, 0x1584, 0x3b9f, 0x16c5, 0x3b54, 0x179a,
  0x3af0, 0x17ce, 0x3a76, 0x1771, 0x39ea, 0x16a4, 0x3956, 0x15a7, 0x38bf, 0x14a7, 0x3829, 0x1379, 0x3735, 0x11ea, 0x362d, 0x10a1,
  0x3c00, 0x061b, 0x3c00, 0x066a, 0x3bfe, 0x081c, 0x3bfa, 0x0a4c, 0x3bed, 0x0d16, 0x3bd5, 0x0fb3, 0x3ba9, 0x114d, 0x3b63, 0x127c,
  0x3b01, 0x132f, 0x3a85, 0x1344, 0x39f4, 0x12d2, 0x3957, 0x120d, 0x38b5, 0x1122, 0x3817, 0x103c, 0x3703, 0x0ed3, 0x35f0, 0x0d6d,
  0x3c00, 0x007a, 0x3c00, 0x0089, 0x3bfe, 0x011d, 0x3bfb, 0x027c, 0x3bf0, 0x04fa, 0x3bda, 0x0881, 0x3bb1, 0x0acd, 0x3b6f, 0x0c97,
  0x3b10, 0x0d7b, 0x3a93, 0x0df1, 0x39fe, 0x0def, 0x3959, 0x0d8a, 0x38af, 0x0ce9, 0x3808, 0x0c31, 0x36d5, 0x0af0, 0x35b9, 0x09a3,
  0x3c00, 0x0000, 0x3c00, 0x0001, 0x3bff, 0x0015, 0x3bfb, 0x0059, 0x3bf2, 0x00fd, 0x3bdd, 0x01df, 0x3bb7, 0x031c, 0x3b79, 0x047c,
  0x3b1d, 0x05d4, 0x3aa0, 0x06d5, 0x3a08, 0x075a, 0x395d, 0x075e, 0x38aa, 0x06f7, 0x37f4, 0x0648, 0x36ac, 0x0576, 0x3586, 0x049f,
};

static void
ensure_dfg_lut (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->dfg_lut_texture != NULL)
    return;

  priv->dfg_lut_texture = gthree_texture_new_from_memory ((const guchar *)dfg_lut_data,
                                                         16, 16, 16 * 2 * sizeof (guint16),
                                                         GTHREE_MEMORY_FORMAT_R16G16_FLOAT,
                                                         0, NULL, NULL);
  gthree_texture_set_generate_mipmaps (priv->dfg_lut_texture, FALSE);
  gthree_texture_set_min_filter (priv->dfg_lut_texture, GTHREE_FILTER_LINEAR);
  gthree_texture_set_mag_filter (priv->dfg_lut_texture, GTHREE_FILTER_LINEAR);
  gthree_texture_set_wrap_s (priv->dfg_lut_texture, GTHREE_WRAPPING_CLAMP);
  gthree_texture_set_wrap_t (priv->dfg_lut_texture, GTHREE_WRAPPING_CLAMP);
}

static GthreeProgram *
set_program (GthreeRenderer *renderer,
             GthreeCamera *camera,
             GthreeFog *fog,
             GthreeMaterial *material,
             GthreeObject *object)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  gboolean refreshProgram = false;
  gboolean refreshMaterial = false;
  gboolean refreshLights = false;
  GthreeProgram *program;
  GthreeShader *shader;
  GthreeUniforms *m_uniforms;
  GthreeMaterialProperties *material_properties = gthree_material_get_properties (material);

  if (priv->clipping_enabled)
    {
      if (priv->local_clipping_enabled || camera != priv->current_camera)
        {
          gboolean use_cache =
            camera == priv->current_camera && priv->current_material == material;

          clipping_set_state (renderer, camera, material, use_cache);
        }
    }

  priv->used_texture_units = 0;

  /* Maybe the light state (e.g. nr of lights, or if this is a shaded
     object) changed since we last initialized the material, even if
     the material itself didn't change */
  priv->light_setup.hash.obj_receive_shadow = gthree_object_get_receive_shadow (object) && priv->shadowmap_enabled;
  if (!gthree_material_is_valid_for (material, priv->renderer_id) ||
      !gthree_light_setup_hash_equal (&material_properties->light_hash, &priv->light_setup.hash) ||
      (gthree_material_get_fog (material) && material_properties->fog != fog) ||
      material_properties->num_clipping_planes != priv->num_clipping_planes ||
      material_properties->num_intersection != priv->num_clipping_intersections ||
      material_properties->output_color_space != gthree_renderer_get_output_color_space (renderer) ||
      material_properties->tone_mapping != priv->tone_mapping)
    {
      init_material (renderer, material, fog, object);
      gthree_material_mark_valid_for (material, priv->renderer_id);
    }

  program = material_properties->program;
  shader = gthree_material_get_shader (material);
  m_uniforms = gthree_shader_get_uniforms (shader);

  if (program != priv->current_program )
    {
      gthree_program_use (program);
      priv->current_program = program;

      refreshProgram = TRUE;
      refreshMaterial = TRUE;
      refreshLights = TRUE;
    }

  if (material != priv->current_material)
    {
      priv->current_material = material;
      refreshMaterial = TRUE;
    }

  if (refreshProgram || camera != priv->current_camera)
    {
      const graphene_matrix_t *projection_matrix = gthree_camera_get_projection_matrix (camera);
      float projection_matrixv[16];
      gint proction_matrix_location = gthree_program_lookup_uniform_location (program, q_projectionMatrix);

      graphene_matrix_to_float (projection_matrix, projection_matrixv);
      glUniformMatrix4fv (proction_matrix_location, 1, FALSE, projection_matrixv);

#ifdef TODO
      if ( _logarithmicDepthBuffer )
        glUniform1f (uniform_locations.logDepthBufFC, 2.0 / ( Math.log( camera.far + 1.0 ) / Math.LN2 ));

#endif
      if (camera != priv->current_camera)
        {
          priv->current_camera = camera;

          // lighting uniforms depend on the camera so enforce an update
          // now, in case this material supports lights - or later, when
          // the next material that does gets activated:
          refreshMaterial = TRUE;	// set to true on material change
          refreshLights = TRUE;		// remains set until update done
        }

      // load material specific uniforms
      // (shader material also gets them for the sake of genericity)

      if (gthree_material_needs_camera_pos (material)
#if TODO
          || material.envMap
#endif
          )
        {
          gint camera_position_location = gthree_program_lookup_uniform_location (program, q_cameraPosition);
          if (camera_position_location >= 0)
            {
              const graphene_matrix_t *camera_matrix_world = gthree_object_get_world_matrix (GTHREE_OBJECT (camera));
              graphene_vec4_t pos;
              graphene_matrix_get_row (camera_matrix_world, 3, &pos);
              glUniform3f (camera_position_location,
                           graphene_vec4_get_x (&pos), graphene_vec4_get_y (&pos), graphene_vec4_get_z (&pos));
            }
        }

      if (priv->tone_mapping != GTHREE_TONE_MAPPING_NONE)
        {
          gint tone_mapping_exposure_location = gthree_program_lookup_uniform_location (program, q_toneMappingExposure);
          if (tone_mapping_exposure_location >= 0)
            glUniform1f (tone_mapping_exposure_location, priv->tone_mapping_exposure);
        }

      if (gthree_material_needs_view_matrix (material))
        {
          gint view_matrix_location = gthree_program_lookup_uniform_location (program, q_viewMatrix);
          if (view_matrix_location >= 0)
            {
              const graphene_matrix_t *m = gthree_camera_get_world_inverse_matrix (camera);
              float floats[16];
              graphene_matrix_to_float (m, floats);
              glUniformMatrix4fv (view_matrix_location, 1, FALSE, floats);
            }
        }
    }

  // skinning uniforms must be set even if material didn't change
  // auto-setting of texture unit for bone texture must go before other textures
  // not sure why, but otherwise weird things happen

  if (GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material)))
    {
      GthreeSkeleton *skeleton = NULL;
      gint bind_matrix_location = gthree_program_lookup_uniform_location (program, q_bindMatrix);
      gint bind_matrix_inverse_location = gthree_program_lookup_uniform_location (program, q_bindMatrixInverse);

      if (GTHREE_IS_SKINNED_MESH (object))
        {
          const graphene_matrix_t *bind_matrix = gthree_skinned_mesh_get_bind_matrix (GTHREE_SKINNED_MESH (object));
          const graphene_matrix_t *inv_bind_matrix = gthree_skinned_mesh_get_inverse_bind_matrix (GTHREE_SKINNED_MESH (object));
          if (bind_matrix)
            {
              float floats[16];
              graphene_matrix_to_float (bind_matrix, floats);
              glUniformMatrix4fv (bind_matrix_location, 1, FALSE, floats);
            }
          if (inv_bind_matrix)
            {
              float floats[16];
              graphene_matrix_to_float (inv_bind_matrix, floats);
              glUniformMatrix4fv (bind_matrix_inverse_location, 1, FALSE, floats);
            }
          skeleton = gthree_skinned_mesh_get_skeleton (GTHREE_SKINNED_MESH (object));
        }

      if (skeleton)
          {
            GthreeRawTexture *bone_tex = gthree_skeleton_get_bone_texture (skeleton);
            if (bone_tex != NULL)
              {
                guint gl_bone_tex = gthree_raw_texture_realize (bone_tex, renderer);
                gint bone_texture_location = gthree_program_lookup_uniform_location (program,
                                                                                      g_quark_from_static_string ("boneTexture"));
                if (bone_texture_location >= 0)
                  {
                    guint unit = gthree_renderer_allocate_texture_unit (renderer);
                    glActiveTexture (GL_TEXTURE0 + unit);
                    glBindTexture (GL_TEXTURE_2D, gl_bone_tex);
                    glUniform1i (bone_texture_location, unit);
                  }
              }
          }
    }

  if (priv->clipping_enabled)
    {
      // We always update the clipping planes because they changes outside of the material
      GthreeUniform *uni =  gthree_uniforms_lookup (m_uniforms, q_clippingPlanes);
      if (uni)
        {
          gthree_uniform_set_float4_array (uni, priv->clipping_state);
          gthree_uniform_set_needs_update (uni, TRUE);
        }
    }

  if ( refreshMaterial )
    {
      if (gthree_material_needs_lights (material))
        {
          mark_uniforms_lights_needs_update (m_uniforms, refreshLights);
          if (refreshLights)
            {
              /* We marked the uniforms so they are uploaded, but we also need to sync
               * the actual values from the light uniforms into the material uniforms
               * (these are not the same because the location differs for each instance)
               */
              material_apply_light_setup (m_uniforms, &priv->light_setup, TRUE);
            }
        }

      gthree_material_set_uniforms (material, m_uniforms, camera, renderer);

      if ((GTHREE_IS_MESH_STANDARD_MATERIAL (material) ||
           GTHREE_IS_MESH_LAMBERT_MATERIAL (material) ||
           GTHREE_IS_MESH_PHONG_MATERIAL (material)))
        {
          GthreeTexture *mat_env = NULL;
          g_object_get (material, "env-map", &mat_env, NULL);
          if (mat_env == NULL && priv->scene_environment)
            {
              GthreeUniform *uni;

              GthreeTexture *effective_env = priv->scene_environment;
              GthreeTexture *scene_env_pmrem = get_scene_environment_pmrem (renderer);
              if (scene_env_pmrem)
                effective_env = scene_env_pmrem;

              uni = gthree_uniforms_lookup_from_string (m_uniforms, "envMap");
              if (uni != NULL)
                gthree_uniform_set_texture (uni, effective_env);

              uni = gthree_uniforms_lookup_from_string (m_uniforms, "flipEnvMap");
              if (uni != NULL)
                gthree_uniform_set_float (uni,
                  GTHREE_IS_CUBE_TEXTURE (effective_env) ? -1 : 1);

              uni = gthree_uniforms_lookup_from_string (m_uniforms, "envMapIntensity");
              if (uni != NULL)
                gthree_uniform_set_float (uni, priv->scene_environment_intensity);

              uni = gthree_uniforms_lookup_from_string (m_uniforms, "maxMipLevel");
              if (uni != NULL)
                gthree_uniform_set_int (uni,
                  gthree_texture_get_max_mip_level (effective_env));
            }
          else if (mat_env)
            {
              if (GTHREE_IS_MESH_STANDARD_MATERIAL (material))
                {
                  GthreeTexture *pmrem = get_or_create_pmrem (renderer, mat_env, NULL);
                  if (pmrem)
                    {
                      GthreeUniform *uni;
                      uni = gthree_uniforms_lookup_from_string (m_uniforms, "envMap");
                      if (uni != NULL)
                        gthree_uniform_set_texture (uni, pmrem);
                      uni = gthree_uniforms_lookup_from_string (m_uniforms, "flipEnvMap");
                      if (uni != NULL)
                        gthree_uniform_set_float (uni, 1);
                    }
                }
              g_object_unref (mat_env);
            }
        }

      if (GTHREE_IS_MESH_PHYSICAL_MATERIAL (material) && priv->transmission_render_target)
        {
          GthreeUniform *uni;
          GthreeTexture *tx_tex = gthree_render_target_get_texture (priv->transmission_render_target);

          uni = gthree_uniforms_lookup_from_string (m_uniforms, "transmissionSamplerMap");
          if (uni != NULL)
            gthree_uniform_set_texture (uni, tx_tex);

          uni = gthree_uniforms_lookup_from_string (m_uniforms, "transmissionSamplerSize");
          if (uni != NULL)
            {
              graphene_vec2_t size;
              graphene_vec2_init (&size,
                                 gthree_render_target_get_width (priv->transmission_render_target),
                                 gthree_render_target_get_height (priv->transmission_render_target));
              gthree_uniform_set_vec2 (uni, &size);
            }
        }

      // refresh uniforms common to several materials
      if (fog != NULL && gthree_material_get_fog (material))
        refresh_uniforms_fog (renderer, m_uniforms, fog);

      // refresh single material specific uniforms

#if TODO
      if ( material instanceof THREE.LineBasicMaterial )
        {
          refreshUniformsLine( m_uniforms, material );
        }
      else if ( material instanceof THREE.LineDashedMaterial )
        {
          refreshUniformsLine( m_uniforms, material );
          refreshUniformsDash( m_uniforms, material );
        }
      else if ( material instanceof THREE.PointCloudMaterial )
        {
          refreshUniformsParticle( m_uniforms, material );
        }

      if ( object.receiveShadow && ! material._shadowPass )
        {
          refreshUniformsShadow( m_uniforms, lights );
        }
#endif

      // load common uniforms
      gthree_uniforms_load (m_uniforms, renderer);
    }
  else
    {
      // Always reload uniforms (including textures) to keep texture unit
      // bindings consistent, matching three.js behavior
      gthree_uniforms_load (m_uniforms, renderer);
    }

  {
    gint loc = gthree_program_lookup_uniform_location (program,
                                                        g_quark_from_static_string ("receiveShadow"));
    if (loc >= 0)
      glUniform1i (loc, gthree_object_get_receive_shadow (object));
  }

  gthree_object_set_direct_uniforms (object, program, renderer);

  {
    gint dfg_location = gthree_program_lookup_uniform_location (program,
                                                                 g_quark_from_static_string ("dfgLUT"));
    if (dfg_location >= 0)
      {
        ensure_dfg_lut (renderer);
        guint unit = gthree_renderer_allocate_texture_unit (renderer);
        gthree_texture_load (priv->dfg_lut_texture, renderer, unit);
        glUniform1i (dfg_location, unit);
      }
  }

  return program;
}

static void
bind_instance_attribute (GthreeRenderer *renderer,
                         GthreeAttribute *attribute,
                         int location,
                         int item_size,
                         guint *out_buffers,
                         int *n_buffers_p)
{
  int buffer = gthree_attribute_get_gl_buffer (attribute, renderer);
  int type = gthree_attribute_get_gl_type (attribute);
  int bytes_per_element = gthree_attribute_get_gl_bytes_per_element (attribute);
  int n_vecs = (item_size + 3) / 4;

  glBindBuffer (GL_ARRAY_BUFFER, buffer);

  for (int i = 0; i < n_vecs; i++)
    {
      int loc = location + i;
      int vec_size = MIN (4, item_size - i * 4);

      glEnableVertexAttribArray (loc);
      glVertexAttribPointer (loc, vec_size, type, FALSE,
                             item_size * bytes_per_element,
                             GINT_TO_POINTER (i * 4 * bytes_per_element));
      glVertexAttribDivisor (loc, 1);
    }

  if (out_buffers && *n_buffers_p < MAX_VAO_ATTRIBUTES)
    out_buffers[(*n_buffers_p)++] = buffer;
}

static void
bind_vertex_attributes (GthreeRenderer *renderer,
                        GthreeMaterial *material,
                        GthreeProgram *program,
                        GthreeGeometry *geometry,
                        GthreeObject *object,
                        guint *out_buffers,
                        int *out_n_buffers)
{
  GHashTable *program_attributes;
  GHashTableIter iter;
  gpointer key, value;
  int n_buffers = 0;

  program_attributes = gthree_program_get_attribute_locations (program);

  g_hash_table_iter_init (&iter, program_attributes);
  while (g_hash_table_iter_next (&iter, &key, &value))
    {
      GQuark nameq = GPOINTER_TO_INT (key);
      const char *name = g_quark_to_string (nameq);
      int program_attribute = GPOINTER_TO_INT (value);

      if (program_attribute >= 0)
        {
          GthreeAttribute *geometry_attribute = gthree_geometry_get_attribute (geometry, name);
          if (geometry_attribute != NULL)
            {
              gboolean normalized = gthree_attribute_get_normalized (geometry_attribute);
              int size = gthree_attribute_get_item_size (geometry_attribute);
              int offset = gthree_attribute_get_item_offset (geometry_attribute);
              int stride = gthree_attribute_get_stride (geometry_attribute);

              int buffer = gthree_attribute_get_gl_buffer (geometry_attribute, renderer);
              int type = gthree_attribute_get_gl_type (geometry_attribute);
              int bytes_per_element = gthree_attribute_get_gl_bytes_per_element (geometry_attribute);

              glEnableVertexAttribArray (program_attribute);
              glBindBuffer (GL_ARRAY_BUFFER, buffer);
              glVertexAttribPointer (program_attribute, size, type, normalized, stride * bytes_per_element, GINT_TO_POINTER (offset * bytes_per_element));

              if (out_buffers && n_buffers < MAX_VAO_ATTRIBUTES)
                out_buffers[n_buffers++] = buffer;
            }
          else
            {
              gthree_material_load_default_attribute (material, program_attribute, nameq);
            }
        }
    }

  if (GTHREE_IS_INSTANCED_MESH (object))
    {
      GthreeInstancedMesh *instanced = GTHREE_INSTANCED_MESH (object);
      GthreeAttribute *instance_matrix = gthree_instanced_mesh_get_instance_matrix (instanced);
      GthreeAttribute *instance_color = gthree_instanced_mesh_get_instance_color (instanced);
      gpointer loc_ptr;

      if (instance_matrix &&
          g_hash_table_lookup_extended (program_attributes,
                                        GINT_TO_POINTER (g_quark_from_static_string ("instanceMatrix")),
                                        NULL, &loc_ptr))
        {
          int loc = GPOINTER_TO_INT (loc_ptr);
          if (loc >= 0)
            bind_instance_attribute (renderer, instance_matrix, loc, 16, out_buffers, &n_buffers);
        }

      if (instance_color &&
          g_hash_table_lookup_extended (program_attributes,
                                        GINT_TO_POINTER (g_quark_from_static_string ("instanceColor")),
                                        NULL, &loc_ptr))
        {
          int loc = GPOINTER_TO_INT (loc_ptr);
          if (loc >= 0)
            bind_instance_attribute (renderer, instance_color, loc, 3, out_buffers, &n_buffers);
        }
    }

  if (out_n_buffers)
    *out_n_buffers = n_buffers;
}

static gboolean
vao_entry_is_valid (VaoEntry *entry,
                    GthreeRenderer *renderer,
                    GthreeMaterial *material,
                    GthreeProgram *program,
                    GthreeGeometry *geometry,
                    GthreeObject *object,
                    GthreeAttribute *index)
{
  GHashTable *program_attributes;
  GHashTableIter iter;
  gpointer key, value;
  guint index_buffer;
  int n = 0;

  index_buffer = index ? (guint) gthree_attribute_get_gl_buffer (index, renderer) : 0;
  if (index_buffer != entry->cached_index_buffer)
    return FALSE;

  program_attributes = gthree_program_get_attribute_locations (program);
  g_hash_table_iter_init (&iter, program_attributes);
  while (g_hash_table_iter_next (&iter, &key, &value))
    {
      int program_attribute = GPOINTER_TO_INT (value);
      if (program_attribute >= 0)
        {
          const char *name = g_quark_to_string (GPOINTER_TO_INT (key));
          GthreeAttribute *geometry_attribute = gthree_geometry_get_attribute (geometry, name);
          if (geometry_attribute != NULL)
            {
              guint buffer = gthree_attribute_get_gl_buffer (geometry_attribute, renderer);
              if (n >= entry->n_cached_buffers || buffer != entry->cached_buffers[n])
                return FALSE;
              n++;
            }
        }
    }

  if (GTHREE_IS_INSTANCED_MESH (object))
    {
      GthreeInstancedMesh *instanced = GTHREE_INSTANCED_MESH (object);
      GthreeAttribute *instance_matrix = gthree_instanced_mesh_get_instance_matrix (instanced);
      GthreeAttribute *instance_color = gthree_instanced_mesh_get_instance_color (instanced);

      if (instance_matrix)
        {
          guint buffer = gthree_attribute_get_gl_buffer (instance_matrix, renderer);
          if (n >= entry->n_cached_buffers || buffer != entry->cached_buffers[n])
            return FALSE;
          n++;
        }
      if (instance_color)
        {
          guint buffer = gthree_attribute_get_gl_buffer (instance_color, renderer);
          if (n >= entry->n_cached_buffers || buffer != entry->cached_buffers[n])
            return FALSE;
          n++;
        }
    }

  return n == entry->n_cached_buffers;
}

static void
setup_vertex_attributes (GthreeRenderer *renderer,
                         GthreeMaterial *material,
                         GthreeProgram *program,
                         GthreeGeometry *geometry,
                         GthreeObject *object,
                         gboolean wireframe,
                         GthreeAttribute *index)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  gboolean is_instanced = GTHREE_IS_INSTANCED_MESH (object);
  gboolean need_setup = FALSE;
  VaoEntry *entry = NULL;

  {
    VaoKey lookup_key = { geometry, program, is_instanced ? object : NULL, wireframe };

    entry = g_hash_table_lookup (priv->vao_cache, &lookup_key);

    if (entry != NULL)
      {
        if (!vao_entry_is_valid (entry, renderer, material, program, geometry, object, index))
          need_setup = TRUE;
      }
    else
      {
        entry = g_new0 (VaoEntry, 1);
        entry->key = lookup_key;
        glGenVertexArrays (1, &entry->vao);
        g_hash_table_insert (priv->vao_cache, &entry->key, entry);

        if (g_hash_table_add (priv->vao_geometries, geometry))
          g_object_weak_ref (G_OBJECT (geometry), vao_cache_remove_for_object, renderer);

        if (is_instanced && g_hash_table_add (priv->vao_geometries, object))
          g_object_weak_ref (G_OBJECT (object), vao_cache_remove_for_object, renderer);

        need_setup = TRUE;
      }

    if (entry->vao != priv->bound_vao)
      {
        glBindVertexArray (entry->vao);
        priv->bound_vao = entry->vao;
      }
  }

  if (need_setup)
    {
      guint index_buffer = index ? (guint) gthree_attribute_get_gl_buffer (index, renderer) : 0;

      bind_vertex_attributes (renderer, material, program, geometry, object,
                              entry ? entry->cached_buffers : NULL,
                              entry ? &entry->n_cached_buffers : NULL);

      if (entry)
        entry->cached_index_buffer = index_buffer;

      if (index)
        glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, index_buffer);
    }
}

//	var influencesList = {};
//	var morphInfluences = new Float32Array( 8 );

static void
update_morphtargets (GthreeRenderer *renderer,
                     GthreeObject *object,
                     GthreeMesh *mesh,
                     GthreeGeometry *geometry,
                     GthreeMeshMaterial *material,
                     GthreeProgram *program)
{
  GArray *object_influences = gthree_mesh_get_morph_targets (mesh);
  int morph_target_count;
  float base_influence;
  gint loc;

  gthree_geometry_ensure_morph_texture (geometry);

  GthreeRawTexture *morph_raw_tex = gthree_geometry_get_morph_texture (geometry);
  if (morph_raw_tex == NULL)
    return;

  guint morph_tex = gthree_raw_texture_realize (morph_raw_tex, renderer);

  morph_target_count = gthree_geometry_get_morph_target_count (geometry);

  if (GTHREE_IS_INSTANCED_MESH (object))
    {
      GthreeRawTexture *instance_morph_raw = gthree_instanced_mesh_get_morph_texture (GTHREE_INSTANCED_MESH (object));
      if (instance_morph_raw != NULL)
        {
          guint instance_morph_tex = gthree_raw_texture_realize (instance_morph_raw, renderer);
          guint tex_unit = gthree_renderer_allocate_texture_unit (renderer);
          glActiveTexture (GL_TEXTURE0 + tex_unit);
          glBindTexture (GL_TEXTURE_2D, instance_morph_tex);

          loc = gthree_program_lookup_uniform_location_from_string (program, "morphTexture");
          if (loc >= 0)
            glUniform1i (loc, tex_unit);
        }
    }
  else
    {
      float *influences_array = g_new0 (float, morph_target_count);
      base_influence = 1.0f;

      for (int i = 0; i < morph_target_count && i < (int)object_influences->len; i++)
        {
          float v = g_array_index (object_influences, float, i);
          influences_array[i] = v;
          base_influence -= v;
        }
      if (base_influence < 0.0f)
        base_influence = 0.0f;

      loc = gthree_program_lookup_uniform_location_from_string (program, "morphTargetBaseInfluence");
      if (loc >= 0)
        glUniform1f (loc, base_influence);

      loc = gthree_program_lookup_uniform_location_from_string (program, "morphTargetInfluences[0]");
      if (loc >= 0)
        glUniform1fv (loc, morph_target_count, influences_array);

      g_free (influences_array);
    }

  {
    guint tex_unit = gthree_renderer_allocate_texture_unit (renderer);
    glActiveTexture (GL_TEXTURE0 + tex_unit);
    glBindTexture (GL_TEXTURE_2D_ARRAY, morph_tex);

    loc = gthree_program_lookup_uniform_location_from_string (program, "morphTargetsTexture");
    if (loc >= 0)
      glUniform1i (loc, tex_unit);

    loc = gthree_program_lookup_uniform_location_from_string (program, "morphTargetsTextureSize");
    if (loc >= 0)
      glUniform2i (loc,
                   gthree_geometry_get_morph_texture_width (geometry),
                   gthree_geometry_get_morph_texture_height (geometry));
  }
}

static void
render_item (GthreeRenderer *renderer,
             GthreeCamera *camera,
             GthreeFog *fog,
             GthreeMaterial *material,
             GthreeRenderListItem *item,
             gboolean use_blending)
{
  GthreeGeometry *geometry = item->geometry;
  GthreeGeometryGroup *group = item->group;
  GthreeObject *object = item->object;
  GthreeProgram *program;
  GthreeAttribute *position, *index;
  gboolean wireframe = FALSE;
  int data_count;
  int range_factor, range_start, range_count, group_start, group_count, draw_start, draw_end, draw_count;
  int draw_mode = GL_TRIANGLES;

  if (!gthree_material_get_is_visible (material))
    return;

  if (GTHREE_IS_MESH_MATERIAL (material) &&
      gthree_mesh_material_get_is_wireframe (GTHREE_MESH_MATERIAL (material)))
    wireframe = TRUE;

  program = set_program (renderer, camera, fog, material, object);

  /* Apply material GL state AFTER set_program(). This must come after
     set_program because init_material() inside set_program may trigger lazy
     PMREM generation via nested render() calls, which leave the renderer's
     GL state cache in a different state. Matching three.js's renderBufferDirect
     where state.setMaterial() follows setProgram(). */
  if (use_blending)
    {
      guint equation, src_factor, dst_factor;
      GthreeBlendMode mode = gthree_material_get_blend_mode (material, &equation, &src_factor, &dst_factor);
      set_blending (renderer, mode, equation, src_factor, dst_factor);
    }
  set_depth_test (renderer, gthree_material_get_depth_test (material));
  set_depth_write (renderer, gthree_material_get_depth_write (material));
  {
    gboolean polygon_offset;
    float factor, units;
    polygon_offset = gthree_material_get_polygon_offset (material, &factor, &units);
    set_polygon_offset (renderer, polygon_offset, factor, units);
  }
  set_material_faces (renderer, material);

  if (GTHREE_IS_MESH (object) &&
      gthree_mesh_has_morph_targets (GTHREE_MESH (object)) &&
      GTHREE_IS_MESH_MATERIAL (material))
    {
      update_morphtargets (renderer, object, GTHREE_MESH (object), geometry, GTHREE_MESH_MATERIAL (material), program);
    }

  index = gthree_geometry_get_index (geometry);
  position = gthree_geometry_get_position (geometry);
  range_factor = 1;

  if (wireframe)
    {
      index = gthree_geometry_get_wireframe_index (geometry);

      unbind_vao (renderer);
      gthree_attribute_update (index, renderer, GL_ELEMENT_ARRAY_BUFFER);
      range_factor = 2;
    }

  setup_vertex_attributes (renderer, material, program, geometry, object, wireframe, index);

  data_count = -1;

  if (index != NULL)
    data_count = gthree_attribute_get_count (index);
  else if (position != NULL)
    data_count = gthree_attribute_get_count (position);

  range_start = gthree_geometry_get_draw_range_start (geometry) * range_factor;
  range_count = gthree_geometry_get_draw_range_count (geometry) * range_factor;

  group_start = group != NULL ? group->start * range_factor : 0;
  group_count = group != NULL ? group->count * range_factor : -1;

  /* Handle unlimited ranges (-1 * maybe range_factor) */
  if (group_count < 0)
    group_count = data_count;
  if (range_count < 0)
    range_count = data_count;

  draw_start = MAX (range_start, group_start);
  draw_end = MIN (data_count, MIN (range_start + range_count, group_start + group_count)) - 1;
  draw_count = MAX( 0, draw_end - draw_start + 1);

  if ( draw_count == 0 )
    return;

  // render mesh
  if (GTHREE_IS_MESH (object))
    {
      if (wireframe)
        {
          // wireframe
          set_line_width (renderer, gthree_mesh_material_get_wireframe_line_width (GTHREE_MESH_MATERIAL (material)));
          draw_mode = GL_LINES;
        }
      else
        {
          switch (gthree_mesh_get_draw_mode (GTHREE_MESH (object)))
            {
            default:
            case GTHREE_DRAW_MODE_TRIANGLES:
              draw_mode = GL_TRIANGLES;
              break;
            case GTHREE_DRAW_MODE_TRIANGLE_STRIP:
              draw_mode = GL_TRIANGLE_STRIP;
              break;
            case GTHREE_DRAW_MODE_TRIANGLE_FAN:
              draw_mode = GL_TRIANGLE_FAN;
              break;
            }
        }
    }
  else if (GTHREE_IS_LINE (object))
    {
      float width = 1.0;
      if (GTHREE_IS_LINE_BASIC_MATERIAL (material))
        width = gthree_line_basic_material_get_line_width (GTHREE_LINE_BASIC_MATERIAL (material));
      set_line_width (renderer, width);
      if (GTHREE_IS_LINE_SEGMENTS (object))
        draw_mode = GL_LINES;
      else
        draw_mode = GL_LINE_STRIP;
    }
  else if (GTHREE_IS_SPRITE (object))
    {
      draw_mode = GL_TRIANGLES;
    }
  else if (GTHREE_IS_POINTS (object))
    {
      draw_mode = GL_POINTS;
    }

  if (GTHREE_IS_INSTANCED_MESH (object))
    {
      int instance_count = gthree_instanced_mesh_get_count (GTHREE_INSTANCED_MESH (object));

      if (index)
        {
          int index_type = gthree_attribute_get_gl_type (index);
          int index_bytes_per_element = gthree_attribute_get_gl_bytes_per_element (index);
          int index_offset = gthree_attribute_get_item_offset (index);

          glDrawElementsInstanced (draw_mode, draw_count, index_type,
                                   GINT_TO_POINTER ((index_offset + draw_start) * index_bytes_per_element),
                                   instance_count);
        }
      else
        {
          glDrawArraysInstanced (draw_mode, draw_start, draw_count, instance_count);
        }
    }
  else if (index)
    {
      int index_type = gthree_attribute_get_gl_type (index);
      int index_bytes_per_element = gthree_attribute_get_gl_bytes_per_element (index);
      int index_offset = gthree_attribute_get_item_offset (index);

      glDrawElements (draw_mode, draw_count, index_type, GINT_TO_POINTER ((index_offset + draw_start) * index_bytes_per_element));
    }
  else
    {
      glDrawArrays (draw_mode, draw_start, draw_count);
    }
}

static void
render_objects (GthreeRenderer *renderer, GthreeScene *scene,
               GArray *render_list_indexes, GthreeCamera *camera,
               GthreeFog *fog, gboolean use_blending,
               GthreeMaterial *override_material);

static void
render_transmission_pass (GthreeRenderer *renderer,
                          GthreeScene    *scene,
                          GthreeCamera   *camera,
                          GthreeFog      *fog)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  int vp_width = (int)graphene_rect_get_width (&priv->current_viewport);
  int vp_height = (int)graphene_rect_get_height (&priv->current_viewport);

  if (priv->transmission_render_target == NULL ||
      gthree_render_target_get_width (priv->transmission_render_target) != vp_width ||
      gthree_render_target_get_height (priv->transmission_render_target) != vp_height)
    {
      g_clear_object (&priv->transmission_render_target);
      priv->transmission_render_target = gthree_render_target_new (vp_width, vp_height);

      GthreeTexture *tex = gthree_render_target_get_texture (priv->transmission_render_target);
      gthree_texture_set_generate_mipmaps (tex, TRUE);
      gthree_texture_set_min_filter (tex, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
    }

  GthreeRenderTarget *saved_target = priv->current_render_target;
  if (saved_target)
    g_object_ref (saved_target);

  gthree_renderer_set_render_target (renderer, priv->transmission_render_target, 0, 0);
  gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);

  render_objects (renderer, scene, priv->current_render_list->background, camera, fog, FALSE, NULL);
  render_objects (renderer, scene, priv->current_render_list->opaque, camera, fog, FALSE, NULL);

  gthree_render_target_update_mipmap (priv->transmission_render_target, renderer);

  gthree_renderer_set_render_target (renderer, saved_target, 0, 0);
  g_clear_object (&saved_target);

  render_objects (renderer, scene, priv->current_render_list->transmissive, camera, fog, TRUE, NULL);
}

static void
render_objects (GthreeRenderer *renderer,
                GthreeScene    *scene,
                GArray *render_list_indexes,
                GthreeCamera *camera,
                GthreeFog *fog,
                gboolean use_blending,
                GthreeMaterial *override_material)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeMaterial *material;
  int i;

  for (i = 0; i < render_list_indexes->len; i++)
    {
      int render_list_index = g_array_index (render_list_indexes, int, i);
      GthreeRenderListItem *item = &g_array_index (priv->current_render_list->items, GthreeRenderListItem, render_list_index);

      gthree_object_call_before_render_callback (item->object, scene, camera);

      gthree_object_update_matrix_view (item->object, gthree_camera_get_world_inverse_matrix (camera));

      if (override_material)
        material = override_material;
      else
        material = item->material;

      if (material == NULL)
        continue;

      render_item (renderer, camera, fog, material, item, use_blending);
    }
}

static void
clear (gboolean color, gboolean depth, gboolean stencil)
{
  guint bits = 0;
  if (color)
    bits |= GL_COLOR_BUFFER_BIT;
  if (depth)
    bits |= GL_DEPTH_BUFFER_BIT;
  if (stencil)
    bits |= GL_STENCIL_BUFFER_BIT;

  glClear (bits);
}

static void
before_render_bg_cube (GthreeObject                *object,
                       GthreeScene                 *scene,
                       GthreeCamera                *camera)
{
  const graphene_matrix_t *camera_world_matrix;
  graphene_matrix_t m;
  graphene_point3d_t camera_offset;

  camera_world_matrix = gthree_object_get_world_matrix (GTHREE_OBJECT (camera));

  camera_offset.x = graphene_matrix_get_x_translation (camera_world_matrix);
  camera_offset.y = graphene_matrix_get_y_translation (camera_world_matrix);
  camera_offset.z = graphene_matrix_get_z_translation (camera_world_matrix);

  graphene_matrix_init_translate (&m, &camera_offset);

  gthree_object_set_world_matrix (object, &m);
}

static gboolean
texture_is_cube_mapping (GthreeTexture *texture)
{
  GthreeMapping mapping = gthree_texture_get_mapping (texture);
  return mapping == GTHREE_MAPPING_CUBE_REFLECTION ||
         mapping == GTHREE_MAPPING_CUBE_REFRACTION;
}

static void
gthree_renderer_render_background (GthreeRenderer *renderer,
                                   GthreeScene    *scene)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  const graphene_vec3_t *bg_color = gthree_scene_get_background_color (scene);
  GthreeTexture *bg_texture = gthree_scene_get_background_texture (scene);
  gboolean force_clear = FALSE;
  GthreeMesh *bg_mesh = NULL;
  const graphene_vec3_t *clear_color = NULL;
  float clear_alpha;

  if (bg_color == NULL)
    {
      clear_color = &priv->clear_color;
    }
  else
    {
      clear_color = bg_color;
      force_clear = TRUE;
    }

  clear_alpha = gthree_scene_get_background_alpha (scene);
  if (clear_alpha < 0)
    clear_alpha = priv->clear_alpha;

  if (priv->auto_clear || force_clear)
    {
      set_clear_color (renderer, clear_color, clear_alpha);
      if (priv->auto_clear_depth)
        set_depth_write (renderer, TRUE);
      clear (priv->auto_clear_color, priv->auto_clear_depth, priv->auto_clear_stencil);
    }

  if (bg_texture && texture_is_cube_mapping (bg_texture))
    {
      if (priv->bg_box_mesh == NULL)
        {
          GthreeGeometry *geometry;
          GthreeShaderMaterial *shader_material;
          GthreeShader *shader;
          GthreeMesh *box_mesh;

          shader = gthree_clone_shader_from_library ("cube");
          g_assert (shader != NULL);

          shader_material = gthree_shader_material_new (shader);
          gthree_material_set_depth_test (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_depth_write (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_side (GTHREE_MATERIAL (shader_material), GTHREE_SIDE_BACK);
          gthree_material_set_fog (GTHREE_MATERIAL (shader_material), FALSE);

          geometry = gthree_geometry_new_box (10, 10, 10, 1, 1, 1);

          box_mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (shader_material));

          gthree_object_set_matrix_auto_update (GTHREE_OBJECT (box_mesh), FALSE);
          gthree_object_set_before_render_callback (GTHREE_OBJECT (box_mesh), before_render_bg_cube);

          priv->bg_box_mesh = box_mesh;
        }

      if (priv->current_bg_texture != bg_texture)
        {
          GthreeMaterial *material = gthree_mesh_get_material (priv->bg_box_mesh, 0);
          GthreeShader *shader = gthree_material_get_shader (material);
          GthreeUniforms *uniforms = gthree_shader_get_uniforms (shader);
          GthreeUniform *uni = gthree_uniforms_lookup_from_string (uniforms, "tCube");
          g_assert (uni != NULL);

          gthree_uniform_set_texture (uni, bg_texture);
          g_clear_object (&priv->current_bg_texture);
          priv->current_bg_texture = g_object_ref (bg_texture);

          gthree_material_set_needs_update (material);
        }

      bg_mesh = priv->bg_box_mesh;
    }
  else if (bg_texture && GTHREE_IS_TEXTURE (bg_texture))
    {
      if (priv->bg_plane_mesh == NULL)
        {
          GthreeGeometry *geometry;
          GthreeShaderMaterial *shader_material;
          GthreeShader *shader;
          GthreeMesh *plane_mesh;

          shader = gthree_clone_shader_from_library ("background");
          g_assert (shader != NULL);

          shader_material = gthree_shader_material_new (shader);
          gthree_material_set_depth_test (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_depth_write (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_side (GTHREE_MATERIAL (shader_material), GTHREE_SIDE_FRONT);
          gthree_material_set_fog (GTHREE_MATERIAL (shader_material), FALSE);

          geometry = NULL;
          geometry = gthree_geometry_new_plane (2, 2, 1, 1);

          plane_mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (shader_material));

          priv->bg_plane_mesh = plane_mesh;
        }

      if (priv->current_bg_texture != bg_texture)
        {
          GthreeMaterial *material = gthree_mesh_get_material (priv->bg_plane_mesh, 0);
          GthreeShader *shader = gthree_material_get_shader (material);
          GthreeUniforms *uniforms = gthree_shader_get_uniforms (shader);
          GthreeUniform *uni = gthree_uniforms_lookup_from_string (uniforms, "t2D");
          g_assert (uni != NULL);

          gthree_uniform_set_texture (uni, bg_texture);
          g_clear_object (&priv->current_bg_texture);
          priv->current_bg_texture = g_object_ref (bg_texture);

          /* TODO: Handle uvTransform for texture */

          gthree_material_set_needs_update (material);
        }

      bg_mesh = priv->bg_plane_mesh;
    }

  if (bg_mesh != NULL)
    {
      unbind_vao (renderer);
      gthree_object_update (GTHREE_OBJECT (bg_mesh), renderer);

      priv->current_render_list->use_background = TRUE;
      priv->current_render_list->current_z = 0;
      gthree_object_fill_render_list (GTHREE_OBJECT (bg_mesh), priv->current_render_list);
      priv->current_render_list->use_background = FALSE;
    }
}


static int
get_cube_texture_size (GthreeTexture *texture)
{
  if (GTHREE_IS_CUBE_TEXTURE (texture))
    return gthree_cube_texture_get_size (GTHREE_CUBE_TEXTURE (texture));

  /* For render target textures, query GL */
  GLint size = 0;
  glGetTexLevelParameteriv (GL_TEXTURE_CUBE_MAP_POSITIVE_X, 0, GL_TEXTURE_WIDTH, &size);
  return size > 0 ? size : 256;
}

/* Returns the cached PMREM texture if up-to-date, or generates a new one.
   Sets *was_regenerated to TRUE if a new PMREM was generated (caller may
   need to invalidate materials). */
static GthreeTexture *
get_or_create_pmrem (GthreeRenderer *renderer, GthreeTexture *cube_tex,
                     gboolean *was_regenerated)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  guint current_version = gthree_texture_get_pmrem_version (cube_tex);

  PmremCacheEntry *entry = g_hash_table_lookup (priv->pmrem_cache, cube_tex);
  if (entry && entry->source_pmrem_version == current_version)
    {
      if (was_regenerated)
        *was_regenerated = FALSE;
      return entry->pmrem_texture;
    }

  if (!priv->pmrem_generator)
    priv->pmrem_generator = gthree_pmrem_generator_new (renderer);

  /* Bind the source texture so we can query its size for render target textures */
  gthree_texture_realize (cube_tex, renderer);
  gthree_texture_load (cube_tex, renderer, 0);
  gthree_texture_bind (cube_tex, renderer, 0, GL_TEXTURE_CUBE_MAP);
  int cube_size = get_cube_texture_size (cube_tex);

  GthreeTexture *cubeuv = gthree_pmrem_generator_from_cubemap (priv->pmrem_generator,
                                                                cube_tex, cube_size);

  if (entry)
    {
      g_object_unref (entry->pmrem_texture);
      entry->pmrem_texture = cubeuv;
      entry->source_pmrem_version = current_version;
    }
  else
    {
      entry = g_new (PmremCacheEntry, 1);
      entry->pmrem_texture = cubeuv;
      entry->source_pmrem_version = current_version;
      g_hash_table_insert (priv->pmrem_cache, cube_tex, entry);
    }

  if (was_regenerated)
    *was_regenerated = TRUE;

  return cubeuv;
}

static gboolean
should_pmrem_convert (GthreeTexture *texture)
{
  if (!texture_is_cube_mapping (texture))
    return FALSE;

  /* GthreeCubeTexture (file-based) is always eligible */
  if (GTHREE_IS_CUBE_TEXTURE (texture))
    return TRUE;

  /* Render target textures (from CubeCamera) are only eligible after
     the first CubeCamera update has completed (pmrem_version > 0).
     This avoids trying to PMREM-convert during CubeCamera sub-renders. */
  return gthree_texture_get_pmrem_version (texture) > 0;
}

/* Returns the material's env map if it should be PMREM-converted.
   Lambert/phong only get PMREM for the scene environment (IBL irradiance),
   not for per-material env maps (which use direct cube reflection). */
static GthreeTexture *
material_get_pmrem_env_map (GthreeMaterial *material)
{
  if (GTHREE_IS_MESH_STANDARD_MATERIAL (material))
    return gthree_mesh_standard_material_get_env_map (GTHREE_MESH_STANDARD_MATERIAL (material));
  return NULL;
}

static gboolean
material_uses_env_map (GthreeMaterial *material)
{
  if (GTHREE_IS_MESH_STANDARD_MATERIAL (material))
    return gthree_mesh_standard_material_get_env_map (GTHREE_MESH_STANDARD_MATERIAL (material)) != NULL;
  if (GTHREE_IS_MESH_LAMBERT_MATERIAL (material))
    return gthree_mesh_lambert_material_get_env_map (GTHREE_MESH_LAMBERT_MATERIAL (material)) != NULL;
  if (GTHREE_IS_MESH_PHONG_MATERIAL (material))
    return gthree_mesh_phong_material_get_env_map (GTHREE_MESH_PHONG_MATERIAL (material)) != NULL;
  return FALSE;
}

static GthreeTexture *
get_scene_environment_pmrem (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->scene_environment == NULL || !should_pmrem_convert (priv->scene_environment))
    return NULL;

  if (priv->scene_environment_pmrem == NULL)
    priv->scene_environment_pmrem = get_or_create_pmrem (renderer, priv->scene_environment, NULL);

  return priv->scene_environment_pmrem;
}


void
gthree_renderer_render (GthreeRenderer *renderer,
                        GthreeScene    *scene,
                        GthreeCamera   *camera)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeMaterial *override_material;
  GthreeFog *fog;

  g_return_if_fail (gthree_renderer_is_active (renderer));

  /* The GtkGLArea code can change the GL_DEPTH_TEST state, so read current state back here */
  priv->old_depth_test = glIsEnabled (GL_DEPTH_TEST) == GL_TRUE;

  /* GTK4 may use a different FBO each frame, so update the window framebuffer.
     Only do this when not rendering to a render target, otherwise we'd
     overwrite the window FBO with the render target's FBO. */
  if (priv->current_render_target == NULL)
    {
      GLint current_fbo;
      glGetIntegerv (GL_FRAMEBUFFER_BINDING, &current_fbo);
      priv->window_framebuffer = current_fbo;
    }

  priv->render_nesting_depth++;

  gthree_renderer_push_current (renderer);

  push_debug_group ("gthree render to %p", priv->current_render_target);

  /* Save all per-render state onto the C stack. This is gthree's equivalent of
     three.js's renderStateStack: each render() call gets a fresh state and
     restores the caller's state on return, making nested calls from lazy PMREM
     generation fully re-entrant. g_steal_pointer leaves priv->lights/shadows as
     NULL so the nested render starts clean without freeing the caller's list. */
  GList *saved_lights = g_steal_pointer (&priv->lights);
  GList *saved_shadows = g_steal_pointer (&priv->shadows);
  GthreeTexture *saved_scene_env = priv->scene_environment;
  GthreeTexture *saved_scene_env_pmrem = priv->scene_environment_pmrem;
  float saved_scene_env_intensity = priv->scene_environment_intensity;
  gboolean saved_clipping_enabled = priv->clipping_enabled;
  GthreeMaterial *saved_current_material = priv->current_material;
  GthreeCamera *saved_current_camera = priv->current_camera;

  /* Initialise fresh per-render state */
  /* priv->lights/shadows already NULL from g_steal_pointer */
  priv->scene_environment = gthree_scene_get_environment (scene);
  priv->scene_environment_intensity = gthree_scene_get_environment_intensity (scene);
  priv->scene_environment_pmrem = NULL; /* computed lazily during rendering */
  priv->current_material = NULL;
  priv->current_camera = NULL;

  /* update scene graph */

  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), FALSE);

  /* update camera matrices and frustum */

  if (gthree_object_get_parent (GTHREE_OBJECT (camera)) == NULL)
    gthree_object_update_matrix_world (GTHREE_OBJECT (camera), FALSE);

  gthree_camera_update_matrix (camera);

  gthree_camera_get_proj_screen_matrix (camera, &priv->proj_screen_matrix);
  graphene_frustum_init_from_matrix (&priv->frustum, &priv->proj_screen_matrix);

  priv->clipping_enabled = clipping_init (renderer, camera);

  /* Flush lazily deleted resources to avoid leaking until widget unrealize */
  gthree_renderer_flush_deletes (renderer);

  /* Push a fresh render list. Saving the outer pointer on the C stack means
     nested render() calls (e.g. from lazy PMREM generation) get their own
     list without disturbing ours. */
  GthreeRenderList *saved_render_list = priv->current_render_list;
  {
    GthreeRenderList *list;
    if (priv->render_list_pool->len > 0)
      list = g_ptr_array_steal_index (priv->render_list_pool,
                                      priv->render_list_pool->len - 1);
    else
      list = gthree_render_list_new ();
    gthree_render_list_init (list);
    priv->current_render_list = list;
  }

  unbind_vao (renderer);

  project_object (renderer, scene, GTHREE_OBJECT (scene), camera, 0);

  if (priv->sort_objects)
    gthree_render_list_sort (priv->current_render_list);

  /* Shadow maps and light setup only run for the top-level render. Nested
     renders (from lazy PMREM generation) have no lights and would zero out
     the shared light_setup arrays, which are too expensive to deep-copy. */
  if (priv->render_nesting_depth == 1)
    {
      if (priv->clipping_enabled)
        clipping_begin_shadows (renderer);

      render_shadow_map (renderer, scene, camera);

      setup_lights (renderer, camera);

      if (priv->clipping_enabled)
        clipping_end_shadows (renderer);
    }

  gthree_renderer_set_render_target (renderer, priv->current_render_target,
                                     priv->current_active_cube_face,
                                     priv->current_active_mipmap_level);

  gthree_renderer_render_background (renderer, scene);

  /* set matrices for regular objects (frustum culled) */

  fog = gthree_scene_get_fog (scene);
  override_material = gthree_scene_get_override_material (scene);
  if (override_material)
    {
      gboolean polygon_offset;
      float factor, units;
      guint equation, src_factor, dst_factor;
      GthreeBlendMode mode = gthree_material_get_blend_mode (override_material, &equation, &src_factor, &dst_factor);

      set_blending (renderer, mode, equation, src_factor, dst_factor);

      set_depth_test (renderer, gthree_material_get_depth_test (override_material));
      set_depth_write (renderer, gthree_material_get_depth_write (override_material));
      polygon_offset = gthree_material_get_polygon_offset (override_material, &factor, &units);
      set_polygon_offset (renderer, polygon_offset, factor, units);

      render_objects (renderer, scene, priv->current_render_list->background, camera, fog, TRUE, override_material );
      render_objects (renderer, scene, priv->current_render_list->opaque, camera, fog, TRUE, override_material );
      render_objects (renderer, scene, priv->current_render_list->transparent, camera, fog, TRUE, override_material );
    }
  else
    {
      set_blending (renderer, GTHREE_BLEND_NO, 0, 0, 0);

      render_objects (renderer, scene, priv->current_render_list->background, camera, fog, FALSE, NULL);

      // opaque pass (front-to-back order)
      render_objects (renderer, scene, priv->current_render_list->opaque, camera, fog, FALSE, NULL);

      // transmission pass
      if (priv->current_render_list->transmissive->len > 0)
        render_transmission_pass (renderer, scene, camera, fog);

      // transparent pass (back-to-front order)
      render_objects (renderer, scene, priv->current_render_list->transparent, camera, fog, TRUE, NULL);
    }

  if (priv->current_render_target != NULL)
    {
      // Generate mipmap if we're using any kind of mipmap filtering
      gthree_render_target_update_mipmap (priv->current_render_target, renderer);
      // resolve multisample renderbuffers to a single-sample texture if necessary
      update_multisample_render_target (renderer, priv->current_render_target);
    }

  pop_debug_group ();

  /* Pop the render list — return it to the pool for reuse next frame. */
  g_ptr_array_add (priv->render_list_pool, priv->current_render_list);
  priv->current_render_list = saved_render_list;

  /* Restore per-render state saved at the top of this call. */
  g_list_free (priv->lights);
  g_list_free (priv->shadows);
  priv->lights = saved_lights;
  priv->shadows = saved_shadows;
  priv->scene_environment = saved_scene_env;
  priv->scene_environment_pmrem = saved_scene_env_pmrem;
  priv->scene_environment_intensity = saved_scene_env_intensity;
  priv->clipping_enabled = saved_clipping_enabled;
  priv->current_material = saved_current_material;
  priv->current_camera = saved_current_camera;

  priv->render_nesting_depth--;

  gthree_renderer_pop_current (renderer);
}

guint
gthree_renderer_allocate_texture_unit (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  guint texture_unit = priv->used_texture_units;

  if (texture_unit >= priv->max_textures )
    g_warning ("Trying to use %dtexture units while this GPU supports only %d",  texture_unit,priv->max_textures);

  priv->used_texture_units += 1;

  return texture_unit;
}


GthreeRenderList *
gthree_render_list_new ()
{
  GthreeRenderList *list = g_new0 (GthreeRenderList, 1);

  list->items = g_array_new (FALSE, FALSE, sizeof (GthreeRenderListItem));
  list->opaque = g_array_new (FALSE, FALSE, sizeof (int));
  list->transmissive = g_array_new (FALSE, FALSE, sizeof (int));
  list->transparent = g_array_new (FALSE, FALSE, sizeof (int));
  list->background = g_array_new (FALSE, FALSE, sizeof (int));

  return list;
}

void
gthree_render_list_free (GthreeRenderList *list)
{
  g_array_unref (list->items);
  g_array_unref (list->opaque);
  g_array_unref (list->transmissive);
  g_array_unref (list->transparent);
  g_array_unref (list->background);
  g_free (list);
}

void
gthree_render_list_init (GthreeRenderList *list)
{
  list->current_z = 0;
  list->current_group_order = 0;
  list->use_background = FALSE;
  g_array_set_size (list->items, 0);
  g_array_set_size (list->opaque, 0);
  g_array_set_size (list->transmissive, 0);
  g_array_set_size (list->transparent, 0);
  g_array_set_size (list->background, 0);
}

static gint
render_list_painter_sort_stable (gconstpointer _a, gconstpointer _b, gpointer user_data)
{
  GthreeRenderList *list = user_data;
  int ai = *(int *)_a;
  int bi = *(int *)_b;
  GthreeRenderListItem *a = &g_array_index (list->items, GthreeRenderListItem, ai);
  GthreeRenderListItem *b = &g_array_index (list->items, GthreeRenderListItem, bi);

  if (a->group_order != b->group_order)
    return a->group_order - b->group_order;
  else if (a->render_order != b->render_order)
    return a->render_order - b->render_order;
  else if (a->z != b->z)
    {
      if (a->z > b->z)
        return 1;
      else
        return -1;
    }
  else if (a->object != b->object)
    {
      if ((gsize)a->object > (gsize)b->object)
        return 1;
      else
        return -1;
    }

  return 0;
}

static gint
render_list_reverse_painter_sort_stable (gconstpointer _a, gconstpointer _b, gpointer user_data)
{
  GthreeRenderList *list = user_data;
  int ai = *(int *)_a;
  int bi = *(int *)_b;
  GthreeRenderListItem *a = &g_array_index (list->items, GthreeRenderListItem, ai);
  GthreeRenderListItem *b = &g_array_index (list->items, GthreeRenderListItem, bi);

  if (a->group_order != b->group_order)
    return a->group_order - b->group_order;
  else if (a->render_order != b->render_order)
    return a->render_order - b->render_order;
  else if (a->z != b->z)
    {
      if (b->z > a->z)
        return 1;
      else
        return -1;
    }
  else if (a->object != b->object)
    {
      if ((gsize)a->object > (gsize)b->object)
        return 1;
      else
        return -1;
    }

  return 0;
}

void
gthree_render_list_sort (GthreeRenderList *list)
{
  g_array_sort_with_data (list->opaque, render_list_painter_sort_stable, list);
  g_array_sort_with_data (list->transmissive, render_list_painter_sort_stable, list);
  g_array_sort_with_data (list->transparent, render_list_reverse_painter_sort_stable, list);
}

void
gthree_render_list_push (GthreeRenderList *list,
                         GthreeObject *object,
                         GthreeGeometry *geometry,
                         GthreeMaterial *material,
                         GthreeGeometryGroup *group)
{
  GthreeRenderListItem item = { object, geometry, material, group, list->current_z,
                                list->current_group_order,
                                gthree_object_get_render_order (object) };
  int index = list->items->len;

  g_array_append_val (list->items, item);

  if (list->use_background)
    g_array_append_val (list->background, index);
  else if (gthree_material_get_is_transparent (material))
    g_array_append_val (list->transparent, index);
  else if (GTHREE_IS_MESH_PHYSICAL_MATERIAL (material) &&
           gthree_mesh_physical_material_get_transmission (GTHREE_MESH_PHYSICAL_MATERIAL (material)) > 0)
    g_array_append_val (list->transmissive, index);
  else
    g_array_append_val (list->opaque, index);
}

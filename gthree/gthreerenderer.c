#include <math.h>
#include <epoxy/gl.h>
#include <gio/gio.h>

#include "gthreerenderer.h"
#include "gthreeorthographiccamera.h"
#include "gthreearraycamera.h"
#include "gthreelinematerial.h"
#include "gthreeglstateprivate.h"
#include "gthreecapabilitiesprivate.h"
#include "gthreebindingstatesprivate.h"
#include "gthreerenderstateprivate.h"
#include "gthreerenderlistprivate.h"
#include "gthreeobjectprivate.h"
#include "gthreemesh.h"
#include "gthreeskinnedmesh.h"
#include "gthreeinstancedmesh.h"
#include "gthreebatchedmeshprivate.h"
#include "gthreelinesegments.h"
#include "gthreeshader.h"
#include "gthreematerial.h"
#include "gthreeprivate.h"
#include "gthreecubecamera.h"
#include "gthreecubetexture.h"
#include "gthreeshadermaterial.h"
#include "gthreemeshmaterial.h"
#include "gthreelinebasicmaterial.h"
#include "gthreeprimitives.h"
#include "gthreegroup.h"
#include "gthreelod.h"
#include "gthreeattribute.h"
#include "gthreesprite.h"
#include "gthreepoints.h"
#include "gthreepointsmaterial.h"
#include "gthreefog.h"
#include "gthreescene.h"
#include "gthreemeshstandardmaterial.h"
#include "gthreemeshphysicalmaterial.h"
#include "gthreemeshlambertmaterial.h"
#include "gthreemeshphongmaterial.h"
#include "gthreeenvironmentprivate.h"
#include "gthreepmremgeneratorprivate.h"
#include "gthreebackgroundprivate.h"
#include "gthreeshadowmapprivate.h"
#include "gthreedebugprivate.h"
#include "gthreerendertarget.h"
#include "gthreeresourcegroup.h"
#include "gthreetypebuiltins.h"

/**
 * GthreeRenderer:
 *
 * Draws a scene through a camera into an OpenGL framebuffer. #GthreeArea manages the
 * renderer and context for a GTK widget. When driving the renderer directly, make its OpenGL
 * context current before realizing it, drawing, or releasing its OpenGL resources.
 */

/* We keep track of the current renderer, as a proxy for the per-renderer gl context being active */
static GPrivate thread_current_renderer = G_PRIVATE_INIT (NULL);

typedef enum {
  RENDERER_ACTIVE,
  RENDERER_UNREALIZING,
  RENDERER_UNREALIZED,
} RendererState;

typedef struct {
  GList *current_stack;
  RendererState state;
  GthreeGLState gl_state;
  GthreeCapabilities capabilities;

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
  GthreeOutputBufferType output_buffer_type;
  int output_buffer_samples;
  GPtrArray *effects;
  int output_compositing;
  GthreeShadowMap shadow_map;

  gboolean local_clipping_enabled;
  GArray *clipping_planes;

  graphene_rect_t viewport;
  graphene_rect_t scissor;
  gboolean scissor_test;

  GthreeProgramCache *program_cache;
  GthreeResourceGroup *resource_group;
  GthreeMaterialCache *material_cache;

  GthreeRenderTarget *current_render_target;
  int current_active_cube_face;
  int current_active_mipmap_level;

  GthreeRenderState *render_state;
  GPtrArray *render_states;
  int render_nesting_depth;

  GthreeBindingStates *bindings;

  GthreeEnvironment *environment;

  /* Resources */
  guint32 resource_id; /* Unique id for alive renderer, as small as possible to use as offset */
  GPtrArray *realized_resources;
  GArray *lazy_deletes;
  guint64 next_allocation_id;

} GthreeRendererPrivate;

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
static GQuark q_isOrthographic;
static GQuark q_cameraPosition;
static GQuark q_clippingPlanes;
static GQuark q_toneMappingExposure;
static GQuark q_bindMatrix;
static GQuark q_bindMatrixInverse;

static GArray *free_resource_ids;
static guint32 next_unused_resource_id = 0;

enum {
  PROP_0,
  PROP_RESOURCE_GROUP,
  PROP_OUTPUT_BUFFER_TYPE,
  PROP_OUTPUT_BUFFER_SAMPLES,
  PROP_SHADOW_MAP_TYPE,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeRenderer, gthree_renderer, G_TYPE_OBJECT);
G_DEFINE_QUARK (gthree - renderer - error, gthree_renderer_error)
static G_DEFINE_QUARK (morphTargetInfluences[0], morph_target_influences)

static void clear (GthreeGLState *state, gboolean color, gboolean depth, gboolean stencil);
static void set_clear_color (GthreeRenderer *renderer, const graphene_vec3_t *color, float alpha);

static void render_item (GthreeRenderer *renderer,
                         GthreeCamera *camera,
                         GthreeFog *fog,
                         GthreeMaterial *material,
                         GthreeRenderListItem *item);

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
 * @error: return location for a context error
 *
 * Creates a renderer for the current GL context and bound default framebuffer.
 * The context must support OpenGL 3.3 or OpenGL ES 3.0 or newer.
 * The caller must keep that context current for GL-facing operations and call
 * gthree_renderer_unrealize() before destroying the context.
 *
 * Returns: (nullable) (transfer full): a new renderer, or %NULL on failure
 */
GthreeRenderer *
gthree_renderer_new (GError **error)
{
  return gthree_renderer_new_with_resource_group (NULL, error);
}

/**
 * gthree_renderer_new_with_resource_group:
 * @group: (nullable): resources for the current context's GL share group
 * @error: return location for a context error
 *
 * Creates a renderer with the same context requirements as gthree_renderer_new(NULL).
 * A %NULL group creates a private group. The renderer retains @group and holds
 * it realized until gthree_renderer_unrealize(). Linked programs remain private.
 *
 * Returns: (nullable) (transfer full): a new renderer, or %NULL on failure
 */
GthreeRenderer *
gthree_renderer_new_with_resource_group (GthreeResourceGroup *group, GError **error)
{
  g_return_val_if_fail (group == NULL || GTHREE_IS_RESOURCE_GROUP (group), NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);
  if (!gthree_capabilities_check_context ())
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_CONTEXT,
                           GTHREE_GL_REQUIREMENTS);
      return NULL;
    }
  return g_object_new (GTHREE_TYPE_RENDERER, "resource-group", group, NULL);
}

/**
 * gthree_renderer_get_resource_group:
 * @renderer: a renderer
 *
 * Returns: (transfer none): the renderer's shared GL resource group
 */
GthreeResourceGroup *
gthree_renderer_get_resource_group (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->resource_group;
}

static void
gthree_renderer_set_property (GObject *object,
                              guint prop_id,
                              const GValue *value,
                              GParamSpec *pspec)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (GTHREE_RENDERER (object));
  switch (prop_id)
    {
    case PROP_RESOURCE_GROUP:
      g_set_object (&priv->resource_group, g_value_get_object (value));
      break;
    case PROP_OUTPUT_BUFFER_TYPE:
      gthree_renderer_set_output_buffer_type (GTHREE_RENDERER (object), g_value_get_enum (value));
      break;
    case PROP_OUTPUT_BUFFER_SAMPLES:
      gthree_renderer_set_output_buffer_samples (GTHREE_RENDERER (object), g_value_get_int (value));
      break;
    case PROP_SHADOW_MAP_TYPE:
      gthree_renderer_set_shadow_map_type (GTHREE_RENDERER (object), g_value_get_enum (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_renderer_get_property (GObject *object, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (GTHREE_RENDERER (object));
  switch (prop_id)
    {
    case PROP_RESOURCE_GROUP:
      g_value_set_object (value, priv->resource_group);
      break;
    case PROP_OUTPUT_BUFFER_TYPE:
      g_value_set_enum (value, priv->output_buffer_type);
      break;
    case PROP_OUTPUT_BUFFER_SAMPLES:
      g_value_set_int (value, priv->output_buffer_samples);
      break;
    case PROP_SHADOW_MAP_TYPE:
      g_value_set_enum (value, priv->shadow_map.type);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_renderer_constructed (GObject *object)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (GTHREE_RENDERER (object));

  G_OBJECT_CLASS (gthree_renderer_parent_class)->constructed (object);
  if (priv->resource_group == NULL)
    priv->resource_group = gthree_resource_group_new ();
  gthree_resource_group_ref_realized (priv->resource_group);
}

static void
gthree_renderer_init (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (!gthree_capabilities_check_context ())
    g_error (GTHREE_GL_REQUIREMENTS);

  if (free_resource_ids != NULL && free_resource_ids->len > 0)
    {
      priv->resource_id = g_array_index (free_resource_ids, guint32, 0);
      g_array_remove_index (free_resource_ids, 0);
    }
  else
    {
      priv->resource_id = next_unused_resource_id++;
    }

  priv->realized_resources = g_ptr_array_new ();

  gthree_renderer_push_current (renderer);

  gthree_renderer_update_window_framebuffer (renderer);

  priv->program_cache = gthree_program_cache_new ();
  priv->material_cache = gthree_material_cache_new ();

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
  priv->effects = g_ptr_array_new_with_free_func (g_object_unref);

  priv->clipping_planes = g_array_new (FALSE, FALSE, sizeof (graphene_plane_t));

  priv->gl_state.framebuffer = 0;

  gthree_capabilities_init (&priv->capabilities);
  gthree_gl_state_init (&priv->gl_state, priv->capabilities.max_textures);
  gthree_renderer_set_viewport (renderer, 0, 0, 1, 1);
  graphene_rect_init (&priv->scissor, 0, 0, 1, 1);

  priv->bindings = gthree_binding_states_new (renderer, &priv->gl_state);

  priv->render_states = g_ptr_array_new_with_free_func ((GDestroyNotify) gthree_render_state_free);
  priv->render_state = gthree_render_state_new (renderer, priv->bindings);
  g_ptr_array_add (priv->render_states, priv->render_state);

  priv->environment = gthree_environment_new (renderer, &priv->gl_state);

  gthree_shadow_map_init (&priv->shadow_map, renderer, &priv->gl_state, priv->bindings,
                          priv->capabilities.max_texture_size, render_item);

  gthree_renderer_pop_current (renderer);
}

static void
release_resource_id (guint32 resource_id)
{
  int i = 0;

  if (free_resource_ids == NULL)
    free_resource_ids = g_array_new (FALSE, FALSE, sizeof (guint32));

  while (i < free_resource_ids->len && resource_id > g_array_index (free_resource_ids, guint32, i))
    i++;

  g_array_insert_val (free_resource_ids, i, resource_id);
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
  g_assert (priv->bindings == NULL);
  g_assert (priv->environment == NULL);

  g_array_free (priv->clipping_planes, TRUE);
  g_ptr_array_unref (priv->effects);
  if (priv->lazy_deletes)
    g_array_unref (priv->lazy_deletes);

  release_resource_id (priv->resource_id);
  g_ptr_array_unref (priv->realized_resources);
  g_clear_object (&priv->resource_group);

  G_OBJECT_CLASS (gthree_renderer_parent_class)->finalize (obj);
}

static void
gthree_renderer_class_init (GthreeRendererClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_renderer_finalize;
  G_OBJECT_CLASS (klass)->constructed = gthree_renderer_constructed;
  G_OBJECT_CLASS (klass)->set_property = gthree_renderer_set_property;
  G_OBJECT_CLASS (klass)->get_property = gthree_renderer_get_property;

  obj_props[PROP_RESOURCE_GROUP] = g_param_spec_object (
      "resource-group", "Resource group", "Shared resources for compatible GL contexts",
      GTHREE_TYPE_RESOURCE_GROUP,
      G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_OUTPUT_BUFFER_TYPE] = g_param_spec_enum (
      "output-buffer-type", "Output buffer type", "Storage for renderer-managed HDR output",
      GTHREE_TYPE_OUTPUT_BUFFER_TYPE, GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_OUTPUT_BUFFER_SAMPLES] = g_param_spec_int (
      "output-buffer-samples", "Output buffer samples", "MSAA samples for the HDR scene buffer", 0,
      G_MAXINT, 0, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SHADOW_MAP_TYPE] = g_param_spec_enum (
      "shadow-map-type", "Shadow map type", "Filtering algorithm for shadow maps",
      GTHREE_TYPE_SHADOW_MAP_TYPE, GTHREE_SHADOW_MAP_TYPE_PCF,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (G_OBJECT_CLASS (klass), N_PROPS, obj_props);

#define INIT_QUARK(name) q_##name = g_quark_from_static_string (#name)
  INIT_QUARK (position);
  INIT_QUARK (color);
  INIT_QUARK (uv);
  INIT_QUARK (uv2);
  INIT_QUARK (normal);
  INIT_QUARK (viewMatrix);
  INIT_QUARK (modelMatrix);
  INIT_QUARK (modelViewMatrix);
  INIT_QUARK (normalMatrix);
  INIT_QUARK (projectionMatrix);
  INIT_QUARK (isOrthographic);
  INIT_QUARK (cameraPosition);
  INIT_QUARK (clippingPlanes);
  INIT_QUARK (toneMappingExposure);
  INIT_QUARK (bindMatrix);
  INIT_QUARK (bindMatrixInverse);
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

guint64
gthree_renderer_next_allocation_id (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state == RENDERER_ACTIVE);
  return ++priv->next_allocation_id;
}

void
gthree_renderer_mark_realized (GthreeRenderer *renderer, GthreeResource *resource)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state == RENDERER_ACTIVE);

  /* TEST */ g_assert (!g_ptr_array_find (priv->realized_resources, resource, NULL));

  g_ptr_array_add (priv->realized_resources, resource);
}

void
gthree_renderer_mark_unrealized (GthreeRenderer *renderer, GthreeResource *resource)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (!g_ptr_array_remove_fast (priv->realized_resources, resource))
    g_warning ("Can't unrealize non-realized resource %p", resource);

  /* TEST */ g_assert (!g_ptr_array_find (priv->realized_resources, resource, NULL));

  if (priv->environment && GTHREE_IS_TEXTURE (resource))
    gthree_environment_forget_texture (priv->environment, GTHREE_TEXTURE (resource));
}

static void
do_delete (GthreeResourceKind kind, guint id)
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
gthree_renderer_lazy_delete (GthreeRenderer *renderer, GthreeResourceKind kind, guint id)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_assert (priv->state != RENDERER_UNREALIZED);

  if (gthree_renderer_get_current () == renderer)
    do_delete (kind, id);
  else
    {
      struct LazyDelete lazy = { kind, id };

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

  gthree_gl_state_use_program (&priv->gl_state, NULL);
  gthree_gl_state_bind_framebuffer (&priv->gl_state, 0);
  g_clear_pointer (&priv->bindings, gthree_binding_states_free);

  g_clear_pointer (&priv->environment, gthree_environment_free);

  g_clear_object (&priv->current_render_target);
  gthree_shadow_map_clear (&priv->shadow_map);
  g_clear_pointer (&priv->render_states, g_ptr_array_unref);
  priv->render_state = NULL;
  g_clear_pointer (&priv->material_cache, gthree_material_cache_free);
  gthree_program_cache_free (priv->program_cache);
  priv->program_cache = NULL;
  priv->gl_state.material = NULL;
  priv->gl_state.camera = NULL;

  while (priv->realized_resources->len > 0)
    {
      GthreeResource *resource = g_ptr_array_index (priv->realized_resources, 0);
      gthree_resource_unrealize (resource, renderer);

      /* TEST */ g_assert (!g_ptr_array_find (priv->realized_resources, resource, NULL));
    }

  gthree_renderer_flush_deletes (renderer);

  gthree_resource_group_unref_realized (priv->resource_group);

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
      if (gthree_resource_is_realized_for (resource, renderer) &&
          !gthree_resource_get_used (resource))
        gthree_resource_unrealize (resource, renderer);
    }

  gthree_renderer_flush_deletes (renderer);

  gthree_renderer_pop_current (renderer);
}

/**
 * gthree_renderer_get_viewport:
 * @renderer: a renderer
 *
 * Returns: (transfer none): the default-framebuffer viewport in logical pixels
 */
const graphene_rect_t *
gthree_renderer_get_viewport (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return &priv->viewport;
}

const graphene_rect_t *
gthree_renderer_get_current_viewport (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return &priv->gl_state.viewport;
}

/**
 * gthree_renderer_set_viewport:
 * @renderer: an active renderer with its context current
 * @x: left coordinate
 * @y: bottom coordinate
 * @width: viewport width
 * @height: viewport height
 *
 * Uses logical pixels for the window and physical pixels for a render target.
 */
void
gthree_renderer_set_viewport (GthreeRenderer *renderer, float x, float y, float width, float height)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  graphene_rect_init (&priv->viewport, x, y, width, height);
  gthree_gl_state_set_viewport (&priv->gl_state, &priv->viewport,
                                priv->current_render_target ? 1 : priv->pixel_ratio);
}

/**
 * gthree_renderer_get_scissor:
 * @renderer: a renderer
 *
 * Returns: (transfer none): the default-framebuffer scissor in logical pixels
 */
const graphene_rect_t *
gthree_renderer_get_scissor (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return &priv->scissor;
}

void
gthree_renderer_set_scissor (GthreeRenderer *renderer, float x, float y, float width, float height)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  graphene_rect_t physical;
  g_return_if_fail (gthree_renderer_is_active (renderer));
  graphene_rect_init (&priv->scissor, x, y, width, height);
  int pixel_ratio = priv->current_render_target ? 1 : priv->pixel_ratio;
  graphene_rect_scale (&priv->scissor, pixel_ratio, pixel_ratio, &physical);
  gthree_gl_state_set_scissor_rect (&priv->gl_state, &physical);
}

gboolean
gthree_renderer_get_scissor_test (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->scissor_test;
}

void
gthree_renderer_set_scissor_test (GthreeRenderer *renderer, gboolean enabled)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (gthree_renderer_is_active (renderer));
  priv->scissor_test = !!enabled;
  gthree_gl_state_set_scissor_test (&priv->gl_state, priv->scissor_test);
}

/**
 * gthree_renderer_reset_state:
 * @renderer: an active renderer with its context current
 *
 * Resumes Gthree after external GL operations. Re-establishes renderer defaults
 * and its known framebuffer, viewport and scissor. The next draw reapplies
 * material and program state. This does not query or restore arbitrary external
 * GL state. External code must preserve Gthree-owned object contents and finish
 * scoped operations such as transform feedback before returning.
 */
void
gthree_renderer_reset_state (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (gthree_renderer_is_active (renderer));
  graphene_rect_t viewport = priv->gl_state.viewport;
  graphene_rect_t scissor = priv->gl_state.scissor;
  gboolean scissor_test = priv->gl_state.scissor_test;
  gthree_gl_state_init (&priv->gl_state, priv->capabilities.max_textures);
  gthree_renderer_set_render_target (renderer, priv->current_render_target,
                                     priv->current_active_cube_face,
                                     priv->current_active_mipmap_level, NULL);
  gthree_gl_state_set_viewport (&priv->gl_state, &viewport, 1);
  gthree_gl_state_set_scissor_rect (&priv->gl_state, &scissor);
  gthree_gl_state_set_scissor_test (&priv->gl_state, scissor_test);
}

/**
 * gthree_renderer_set_size:
 * @renderer: an active renderer with its context current
 * @width: the logical output width
 * @height: the logical output height
 *
 * Sets the renderer's output size and resets the viewport to cover it. The pixel ratio
 * converts the logical size to framebuffer pixels when drawing to the default framebuffer.
 */
void
gthree_renderer_set_size (GthreeRenderer *renderer, int width, int height)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  priv->width = width;
  priv->height = height;

  gthree_renderer_set_viewport (renderer, 0, 0, width, height);
}

/**
 * gthree_renderer_set_pixel_ratio:
 * @renderer: an active renderer with its context current
 * @pixel_ratio: the number of framebuffer pixels per logical unit
 *
 * Sets the scale used to convert default-output rectangles to framebuffer pixels. Use the
 * widget scale factor when a GTK renderer is managed directly.
 */
void
gthree_renderer_set_pixel_ratio (GthreeRenderer *renderer, int pixel_ratio)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  priv->pixel_ratio = pixel_ratio;

  gthree_renderer_set_size (renderer, priv->width, priv->height);
}

int
gthree_renderer_get_width (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->width;
}

int
gthree_renderer_get_height (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->height;
}

int
gthree_renderer_get_pixel_ratio (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->pixel_ratio;
}

int
gthree_renderer_get_drawing_buffer_width (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->width * priv->pixel_ratio;
}

int
gthree_renderer_get_drawing_buffer_height (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->height * priv->pixel_ratio;
}

void
gthree_renderer_set_autoclear (GthreeRenderer *renderer, gboolean auto_clear)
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
gthree_renderer_set_autoclear_color (GthreeRenderer *renderer, gboolean clear_color)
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
gthree_renderer_set_autoclear_depth (GthreeRenderer *renderer, gboolean clear_depth)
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
gthree_renderer_set_autoclear_stencil (GthreeRenderer *renderer, gboolean clear_stencil)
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
gthree_renderer_set_clear_color (GthreeRenderer *renderer, const graphene_vec3_t *color)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->clear_color = *color;
}

const graphene_vec3_t *
gthree_renderer_get_clear_color (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return &priv->clear_color;
}

void
gthree_renderer_set_clear_alpha (GthreeRenderer *renderer, float alpha)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->clear_alpha = alpha;
}

float
gthree_renderer_get_clear_alpha (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->clear_alpha;
}

void
gthree_renderer_set_tone_mapping (GthreeRenderer *renderer, GthreeToneMapping tone_mapping)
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
gthree_renderer_set_tone_mapping_exposure (GthreeRenderer *renderer, float exposure)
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

/**
 * gthree_renderer_get_output_buffer_type:
 * @renderer: a renderer
 *
 * Returns: the output buffer type, initially %GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE
 */
GthreeOutputBufferType
gthree_renderer_get_output_buffer_type (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->output_buffer_type;
}

/**
 * gthree_renderer_set_output_buffer_type:
 * @renderer: a renderer
 * @type: output storage type
 *
 * Half-float or float output renders the scene and effects in linear HDR, then
 * applies tone mapping and sRGB conversion once when drawing to the window.
 * Buffers resize automatically. With no tone mapping, effects, or output samples,
 * rendering goes directly to the window. Explicit render targets are unaffected.
 * Unsigned-byte output keeps direct rendering and requires an empty effects list.
 * This setting can be changed without a current GL context.
 */
void
gthree_renderer_set_output_buffer_type (GthreeRenderer *renderer, GthreeOutputBufferType type)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (type >= GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE &&
                    type <= GTHREE_OUTPUT_BUFFER_TYPE_FLOAT);
  g_return_if_fail (type != GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE || priv->effects->len == 0);
  if (priv->output_buffer_type == type)
    return;
  priv->output_buffer_type = type;
  g_object_notify_by_pspec (G_OBJECT (renderer), obj_props[PROP_OUTPUT_BUFFER_TYPE]);
}

/**
 * gthree_renderer_get_output_buffer_samples:
 * @renderer: a renderer
 *
 * Returns: the requested HDR scene-buffer sample count, initially zero
 */
int
gthree_renderer_get_output_buffer_samples (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->output_buffer_samples;
}

/**
 * gthree_renderer_set_output_buffer_samples:
 * @renderer: a renderer
 * @samples: requested MSAA samples; zero or one disables MSAA
 *
 * Applies to the scene buffer when using half-float or float output. Effect
 * scratch buffers remain single-sampled. Unsupported counts are reduced as for
 * gthree_render_target_set_samples(). This does not change window antialiasing.
 */
void
gthree_renderer_set_output_buffer_samples (GthreeRenderer *renderer, int samples)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (samples >= 0);
  if (priv->output_buffer_samples == samples)
    return;
  priv->output_buffer_samples = samples;
  g_object_notify_by_pspec (G_OBJECT (renderer), obj_props[PROP_OUTPUT_BUFFER_SAMPLES]);
}

/**
 * gthree_renderer_get_effects:
 * @renderer: a renderer
 *
 * Returns: (transfer none) (element-type GthreePass): the effects in execution
 *   order. Do not modify the array; use gthree_renderer_set_effects() to replace it.
 */
GPtrArray *
gthree_renderer_get_effects (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->effects;
}

/**
 * gthree_renderer_set_effects:
 * @renderer: a renderer using half-float or float output
 * @effects: (nullable) (element-type GthreePass): effects in execution order
 *
 * Copies the array and retains each pass. Passes are sized automatically in
 * physical pixels and receive elapsed time in seconds. Disabled passes are
 * skipped. An enabled render pass at the start replaces the initial scene draw,
 * allowing multiple scenes to be composed. Output passes must not be included:
 * the renderer applies the output transform after all effects.
 *
 * An empty or %NULL array removes all effects. Changes to the list during a
 * render take effect on the next render. Explicit render targets do not run it.
 */
void
gthree_renderer_set_effects (GthreeRenderer *renderer, GPtrArray *effects)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (effects == NULL || effects->len == 0 ||
                    priv->output_buffer_type != GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE);
  for (int i = 0; effects && i < effects->len; i++)
    {
      GthreePass *pass = g_ptr_array_index (effects, i);
      g_return_if_fail (GTHREE_IS_PASS (pass));
      g_return_if_fail (!GTHREE_IS_OUTPUT_PASS (pass));
    }
  GPtrArray *copy = g_ptr_array_new_with_free_func (g_object_unref);
  for (int i = 0; effects && i < effects->len; i++)
    g_ptr_array_add (copy, g_object_ref (g_ptr_array_index (effects, i)));
  g_ptr_array_unref (priv->effects);
  priv->effects = copy;
}

gboolean
gthree_renderer_has_render_error (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->render_state->error != NULL;
}

gboolean
gthree_renderer_get_shadow_map_enabled (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadow_map.enabled;
}

/**
 * gthree_renderer_set_shadow_map_enabled:
 * @renderer: a renderer
 * @enabled: whether to render shadow maps
 *
 * Enables shadow mapping for lights that cast shadows. Select a shadow-casting light, mark
 * occluding objects to cast shadows, and mark the receiving surfaces to receive them.
 */
void
gthree_renderer_set_shadow_map_enabled (GthreeRenderer *renderer, gboolean enabled)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->shadow_map.enabled = enabled;
}

GthreeShadowMapType
gthree_renderer_get_shadow_map_type (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadow_map.type;
}

/**
 * gthree_renderer_set_shadow_map_type:
 * @renderer: a renderer
 * @type: the shadow map filtering algorithm
 *
 * Selects the shadow map type for subsequent renders. The default is
 * %GTHREE_SHADOW_MAP_TYPE_PCF. Variance shadow maps are available for
 * directional and spot lights.
 */
void
gthree_renderer_set_shadow_map_type (GthreeRenderer *renderer, GthreeShadowMapType type)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (type == GTHREE_SHADOW_MAP_TYPE_BASIC || type == GTHREE_SHADOW_MAP_TYPE_PCF ||
                    type == GTHREE_SHADOW_MAP_TYPE_VSM);

  if (priv->shadow_map.type == type)
    return;

  priv->shadow_map.type = type;
  priv->shadow_map.needs_update = TRUE;
  g_object_notify_by_pspec (G_OBJECT (renderer), obj_props[PROP_SHADOW_MAP_TYPE]);
}

gboolean
gthree_renderer_get_shadow_map_auto_update (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadow_map.auto_update;
}

void
gthree_renderer_set_shadow_map_auto_update (GthreeRenderer *renderer, gboolean auto_update)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->shadow_map.auto_update = auto_update;
}

gboolean
gthree_renderer_get_shadow_map_needs_update (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->shadow_map.needs_update;
}

void
gthree_renderer_set_shadow_map_needs_update (GthreeRenderer *renderer, gboolean needs_update)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->shadow_map.needs_update = needs_update;
}

void
gthree_renderer_set_local_clipping_enabled (GthreeRenderer *renderer, gboolean enabled)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  priv->local_clipping_enabled = enabled;
}

gboolean
gthree_renderer_get_local_clipping_enabled (GthreeRenderer *renderer)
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
gthree_renderer_get_clipping_planes (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  return priv->clipping_planes;
}

/**
 * gthree_renderer_set_clipping_planes:
 * @clipping_planes: (element-type graphene_plane_t):
 */
void
gthree_renderer_set_clipping_planes (GthreeRenderer *renderer, GArray *clipping_planes)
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
gthree_renderer_get_clipping_plane (GthreeRenderer *renderer, int index)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (index < 0 || index >= priv->clipping_planes->len)
    return NULL;

  return &g_array_index (priv->clipping_planes, graphene_plane_t, index);
}

int
gthree_renderer_set_clipping_plane (GthreeRenderer *renderer,
                                    int index,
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
gthree_renderer_remove_clipping_plane (GthreeRenderer *renderer, int index)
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

int
gthree_renderer_get_active_cube_face (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->current_active_cube_face;
}

int
gthree_renderer_get_active_mipmap_level (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->current_active_mipmap_level;
}

GthreeColorSpace
gthree_renderer_get_output_color_space (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->current_render_target != NULL)
    return GTHREE_COLOR_SPACE_LINEAR_SRGB;

  return GTHREE_COLOR_SPACE_SRGB;
}

/**
 * gthree_renderer_set_render_target:
 * @renderer: an active renderer with its context current
 * @render_target: (nullable) (transfer none): target, or %NULL for the window
 * @active_cube_target: cube face 0..5, or zero for a 2D target or window
 * @active_mipmap_level: allocated mip level, or zero for the window
 * @error: return location for a framebuffer failure
 *
 * Retains the selected target. Mip levels above zero require allocated mipmaps
 * on every color attachment and cannot use a depth texture. Applies the target's
 * viewport and scissor in physical pixels. Selecting %NULL restores the window
 * viewport and scissor, scaled by the renderer's pixel ratio.
 * On failure restores the preceding target, or the window if that target is no
 * longer usable. Failures during rendering also fail the enclosing render call.
 *
 * Returns: whether the target is complete and was selected
 */
gboolean
gthree_renderer_set_render_target (GthreeRenderer *renderer,
                                   GthreeRenderTarget *render_target,
                                   int active_cube_target,
                                   int active_mipmap_level,
                                   GError **error)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  int framebuffer;
  int pixel_ratio;
  graphene_rect_t viewport;

  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);
  if (!gthree_renderer_is_active (renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE,
                           "The renderer has been unrealized");
      return FALSE;
    }

  gthree_renderer_push_current (renderer);

  g_autoptr(GError) target_error = NULL;
  if (priv->current_render_target &&
      (priv->current_render_target != render_target ||
       priv->current_active_cube_face != active_cube_target ||
       priv->current_active_mipmap_level != active_mipmap_level) &&
      !gthree_render_target_resolve (priv->current_render_target, renderer, &target_error))
    {
      if (priv->render_nesting_depth > 0 && priv->render_state->error == NULL)
        priv->render_state->error = g_error_copy (target_error);
      g_propagate_error (error, g_steal_pointer (&target_error));
      gthree_renderer_pop_current (renderer);
      return FALSE;
    }

  if (render_target)
    g_object_ref (render_target);

  if ((render_target && !gthree_render_target_prepare (render_target, renderer, active_cube_target,
                                                       active_mipmap_level, &target_error)) ||
      (!render_target && (active_cube_target != 0 || active_mipmap_level != 0)))
    {
      if (!target_error)
        target_error =
            g_error_new_literal (GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                                 "The window framebuffer has no cube face or mip selection");
      g_clear_object (&render_target);
      GthreeRenderTarget *restore = priv->current_render_target;
      int face = priv->current_active_cube_face;
      int level = priv->current_active_mipmap_level;
      if (restore && !gthree_resource_is_realized_for (GTHREE_RESOURCE (restore), renderer))
        restore = NULL;
      if (restore && !gthree_render_target_prepare (restore, renderer, face, level, NULL))
        restore = NULL;
      gthree_renderer_set_render_target (renderer, restore, restore ? face : 0, restore ? level : 0,
                                         NULL);
      if (priv->render_nesting_depth > 0 && priv->render_state->error == NULL)
        priv->render_state->error = g_error_copy (target_error);
      g_propagate_error (error, g_steal_pointer (&target_error));
      gthree_renderer_pop_current (renderer);
      return FALSE;
    }

  g_clear_object (&priv->current_render_target);
  priv->current_render_target = render_target;
  priv->current_active_cube_face = active_cube_target;
  priv->current_active_mipmap_level = active_mipmap_level;

  framebuffer = priv->window_framebuffer;

  if (render_target)
    {
      framebuffer = gthree_render_target_get_gl_draw_framebuffer (render_target, renderer);

      graphene_rect_init_from_rect (&viewport, gthree_render_target_get_viewport (render_target));

      pixel_ratio = 1;
    }
  else
    {
      graphene_rect_init_from_rect (&viewport, &priv->viewport);
      pixel_ratio = priv->pixel_ratio;
    }

  /* GTK and render-target realization can change the framebuffer binding. */
  gthree_gl_state_bind_framebuffer (&priv->gl_state, framebuffer);

  gthree_gl_state_set_viewport (&priv->gl_state, &viewport, pixel_ratio);

  if (render_target)
    {
      const graphene_rect_t *scissor = gthree_render_target_get_scissor (render_target);
      gboolean scissor_test = gthree_render_target_get_scissor_test (render_target);
      gthree_gl_state_set_scissor_rect (&priv->gl_state, scissor);
      gthree_gl_state_set_scissor_test (&priv->gl_state, scissor_test);
    }
  else
    {
      graphene_rect_t physical;
      graphene_rect_scale (&priv->scissor, priv->pixel_ratio, priv->pixel_ratio, &physical);
      gthree_gl_state_set_scissor_rect (&priv->gl_state, &physical);
      gthree_gl_state_set_scissor_test (&priv->gl_state, priv->scissor_test);
    }

  gthree_renderer_pop_current (renderer);
  return TRUE;
}

static void
mark_render_target_changed (GthreeRenderer *renderer, gboolean color, gboolean depth)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeRenderTarget *target = priv->current_render_target;

  if (target == NULL)
    return;
  if (color || depth)
    gthree_render_target_mark_changed (target, renderer);
  if (color)
    for (guint i = 0; i < gthree_render_target_get_n_color_attachments (target); i++)
      gthree_texture_mark_image_changed (gthree_render_target_get_color_texture (target, i),
                                         renderer);
  if (depth && gthree_render_target_get_depth_buffer (target))
    {
      GthreeTexture *texture = gthree_render_target_get_depth_texture (target);
      if (texture)
        gthree_texture_mark_image_changed (texture, renderer);
    }
}

void
gthree_renderer_clear (GthreeRenderer *renderer, gboolean color, gboolean depth, gboolean stencil)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  if (color)
    set_clear_color (renderer, &priv->clear_color, priv->clear_alpha);

  clear (&priv->gl_state, color, depth, stencil);
  mark_render_target_changed (renderer, color, depth || stencil);

  gthree_renderer_pop_current (renderer);
}

void
gthree_renderer_clear_depth (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  clear (&priv->gl_state, FALSE, TRUE, FALSE);
  mark_render_target_changed (renderer, FALSE, TRUE);

  gthree_renderer_pop_current (renderer);
}

void
gthree_renderer_clear_color (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  g_return_if_fail (gthree_renderer_is_active (renderer));

  gthree_renderer_push_current (renderer);

  set_clear_color (renderer, &priv->clear_color, priv->clear_alpha);

  clear (&priv->gl_state, TRUE, FALSE, FALSE);
  mark_render_target_changed (renderer, TRUE, FALSE);

  gthree_renderer_pop_current (renderer);
}

/**
 * gthree_renderer_clear_color_attachment:
 * @renderer: an active renderer with a render target selected
 * @attachment: zero-based color attachment index
 * @color: linear RGBA clear value
 *
 * Clears a single color attachment of the selected target, respecting its scissor.
 */
void
gthree_renderer_clear_color_attachment (GthreeRenderer *renderer,
                                        guint attachment,
                                        const graphene_vec4_t *color)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeRenderTarget *target = priv->current_render_target;
  g_return_if_fail (gthree_renderer_is_active (renderer));
  g_return_if_fail (target != NULL);
  g_return_if_fail (color != NULL);

  GthreeTexture *texture = gthree_render_target_get_color_texture (target, attachment);
  g_return_if_fail (texture != NULL);

  float rgba[4];
  graphene_vec4_to_float (color, rgba);
  gthree_renderer_push_current (renderer);
  gthree_gl_state_set_color_write (&priv->gl_state, TRUE);
  glClearBufferfv (GL_COLOR, attachment, rgba);
  gthree_render_target_mark_changed (target, renderer);
  gthree_texture_mark_image_changed (texture, renderer);
  gthree_renderer_pop_current (renderer);
}

static void
set_clear_color (GthreeRenderer *renderer, const graphene_vec3_t *color, float alpha)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  gthree_gl_state_set_clear_color (&priv->gl_state, color, alpha,
                                   gthree_renderer_get_output_color_space (renderer));
}

static void
get_sort_position (GthreeObject *object, graphene_vec4_t *position)
{
  GthreeGeometry *geometry = NULL;
  const graphene_sphere_t *sphere = NULL;

  if (GTHREE_IS_INSTANCED_MESH (object))
    sphere = gthree_instanced_mesh_get_bounding_sphere (GTHREE_INSTANCED_MESH (object));
  else if (GTHREE_IS_BATCHED_MESH (object))
    sphere = gthree_batched_mesh_get_bounding_sphere (GTHREE_BATCHED_MESH (object));
  else if (GTHREE_IS_MESH (object))
    geometry = gthree_mesh_get_geometry (GTHREE_MESH (object));
  else if (GTHREE_IS_LINE (object))
    geometry = gthree_line_get_geometry (GTHREE_LINE (object));
  else if (GTHREE_IS_POINTS (object))
    geometry = gthree_points_get_geometry (GTHREE_POINTS (object));

  if (geometry)
    sphere = gthree_geometry_get_bounding_sphere (geometry);

  const graphene_matrix_t *world = gthree_object_get_world_matrix (object);
  if (sphere)
    {
      graphene_point3d_t center;
      graphene_sphere_get_center (sphere, &center);
      graphene_vec4_init (position, center.x, center.y, center.z, 1);
      graphene_matrix_transform_vec4 (world, position, position);
    }
  else
    graphene_matrix_get_row (world, 3, position);
}

static void
project_object (GthreeRenderer *renderer,
                GthreeScene *scene,
                GthreeObject *object,
                GthreeCamera *camera,
                int group_order)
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
      else if (GTHREE_IS_LOD (object))
        {
          if (gthree_lod_get_auto_update (GTHREE_LOD (object)))
            gthree_lod_update (GTHREE_LOD (object), camera);
        }
      else if (GTHREE_IS_LIGHT (object))
        {
          priv->render_state->lights = g_list_append (priv->render_state->lights, object);
          if (gthree_object_get_cast_shadow (object))
            priv->render_state->shadows = g_list_append (priv->render_state->shadows, object);
        }
      else if (GTHREE_IS_MESH (object) || GTHREE_IS_LINE (object) || GTHREE_IS_SPRITE (object) ||
               GTHREE_IS_POINTS (object))
        {
          if (GTHREE_IS_SKINNED_MESH (object))
            {
              GthreeSkeleton *skeleton =
                  gthree_skinned_mesh_get_skeleton (GTHREE_SKINNED_MESH (object));
              if (skeleton)
                gthree_skeleton_update (skeleton);
            }

          if (!gthree_object_get_is_frustum_culled (object) ||
              gthree_object_is_in_frustum (object, &priv->render_state->frustum))
            {
              gthree_object_update (object, renderer);

              if (priv->sort_objects)
                {
                  graphene_vec4_t vector;

                  get_sort_position (object, &vector);

                  /* project object position to screen */
                  graphene_matrix_transform_vec4 (&priv->render_state->proj_screen_matrix, &vector,
                                                  &vector);

                  z = graphene_vec4_get_z (&vector) / graphene_vec4_get_w (&vector);
                }

              priv->render_state->render_list->current_z = z;
              priv->render_state->render_list->current_group_order = group_order;

              gthree_object_fill_render_list (object, priv->render_state->render_list);
            }
        }
    }

  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    project_object (renderer, scene, child, camera, group_order);
}

static GthreeTexture *
get_scene_environment_pmrem (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  if (priv->render_state->scene_environment == NULL)
    return NULL;

  if (priv->render_state->scene_environment_pmrem == NULL)
    g_set_object (&priv->render_state->scene_environment_pmrem,
                  gthree_environment_get_pmrem (priv->environment,
                                                priv->render_state->scene_environment));

  return priv->render_state->scene_environment_pmrem;
}

typedef struct {
  GthreeTexture *texture;
  gboolean from_scene;
  gboolean pmrem;
} MaterialEnvironment;

static MaterialEnvironment
resolve_environment (GthreeRenderer *renderer, GthreeMaterial *material)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeMaterialClass *klass = GTHREE_MATERIAL_GET_CLASS (material);
  MaterialEnvironment env = { 0 };
  if (!klass->get_env_map)
    return env;

  env.texture = klass->get_env_map (material);
  GthreeTexture *filtered = NULL;
  if (env.texture && klass->prefilter_env_map)
    filtered = gthree_environment_get_pmrem (priv->environment, env.texture);
  else if (!env.texture && klass->use_scene_environment)
    {
      env.from_scene = TRUE;
      env.texture = priv->render_state->scene_environment;
      filtered = get_scene_environment_pmrem (renderer);
    }
  if (filtered)
    {
      env.texture = filtered;
      env.pmrem = gthree_texture_get_is_pmrem (filtered);
    }
  else if (env.texture &&
           gthree_texture_get_mapping (env.texture) == GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION)
    env.texture = NULL;
  return env;
}

GthreeMaterialProperties *
gthree_renderer_get_material_properties (GthreeRenderer *renderer, GthreeMaterial *material)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  g_return_val_if_fail (gthree_renderer_is_active (renderer), NULL);
  return gthree_material_cache_get (priv->material_cache, material);
}

static gboolean
init_material (GthreeRenderer *renderer,
               GthreeMaterial *material,
               GthreeFog *fog,
               GthreeObject *object,
               GthreeGeometry *geometry,
               GthreeMaterialProperties *material_properties,
               const MaterialEnvironment *env)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeProgram *program;
  GthreeShader *shader;
  GthreeProgramParameters parameters = { 0 };
  GthreeUniforms *m_uniforms;

  shader = gthree_material_get_shader (material);
  GthreeUniforms *source_uniforms = gthree_shader_get_uniforms (shader);
  guint64 uniforms_version = source_uniforms ? gthree_uniforms_get_version (source_uniforms) : 0;
  gboolean use_clipping = !GTHREE_IS_SHADER_MATERIAL (material) ||
                          gthree_shader_material_get_clipping (GTHREE_SHADER_MATERIAL (material));
  if (material_properties->use_clipping != use_clipping ||
      material_properties->source_shader != shader || material_properties->uniforms == NULL ||
      material_properties->source_uniforms != source_uniforms ||
      material_properties->uniforms_version != uniforms_version)
    {
      material_properties->use_clipping = use_clipping;
      g_set_object (&material_properties->source_shader, shader);
      g_hash_table_remove_all (material_properties->program_uniforms);
      material_properties->uniforms = NULL;
      material_properties->source_uniforms = source_uniforms;
      material_properties->uniforms_version = uniforms_version;
      material_properties->program = NULL;
    }

  parameters.output_color_space = gthree_renderer_get_output_color_space (renderer);

  gthree_material_set_params (material, &parameters);
  parameters.double_sided = priv->render_state->material_side == GTHREE_SIDE_DOUBLE;
  parameters.flip_sided = priv->render_state->material_side == GTHREE_SIDE_BACK;

  parameters.opaque =
      !gthree_material_get_is_transparent (material) &&
      gthree_material_get_blend_mode (material, NULL, NULL, NULL) == GTHREE_BLEND_NORMAL &&
      !parameters.alpha_to_coverage;

  if (env->texture)
    {
      parameters.env_map = TRUE;
      parameters.env_map_mode = gthree_texture_get_mapping (env->texture);
      if (env->pmrem)
        {
          parameters.envmap_pmrem = TRUE;
          parameters.envmap_max_lod = gthree_texture_get_max_mip_level (env->texture);
          parameters.env_map_mode = GTHREE_MAPPING_CUBE_REFLECTION;
        }
      else if (parameters.env_map_mode == GTHREE_MAPPING_CUBE_UV_REFLECTION)
        {
          float *meta = g_object_get_data (G_OBJECT (env->texture), "cubeuv-meta");
          if (meta)
            {
              parameters.cubeuv_texel_width = meta[0];
              parameters.cubeuv_texel_height = meta[1];
              parameters.cubeuv_max_mip = meta[2];
            }
        }
    }

  parameters.num_dir_lights = priv->render_state->lighting.setup.directional->len;
  parameters.num_point_lights = priv->render_state->lighting.setup.point->len;
  parameters.num_spot_lights = priv->render_state->lighting.setup.spot->len;
  parameters.num_hemi_lights = priv->render_state->lighting.setup.hemi->len;
  parameters.num_rect_area_lights = priv->render_state->lighting.setup.rect_area->len;
  if (gthree_material_needs_lights (material))
    {
      parameters.light_probe = priv->render_state->lighting.setup.hash.has_light_probe;
      parameters.num_light_probe_grids =
          priv->render_state->lighting.setup.hash.num_light_probe_grids;
    }
  parameters.num_dir_light_shadows =
      priv->render_state->lighting.setup.directional_light_shadows->len;
  parameters.num_point_light_shadows = priv->render_state->lighting.setup.point_light_shadows->len;
  parameters.num_spot_light_shadows = priv->render_state->lighting.setup.spot_light_shadows->len;

  parameters.skinning =
      GTHREE_IS_SKINNED_MESH (object) && gthree_material_uses_skinning (material);
  parameters.instancing = GTHREE_IS_INSTANCED_MESH (object);
  parameters.instancing_color =
      GTHREE_IS_INSTANCED_MESH (object) &&
      gthree_instanced_mesh_get_instance_color (GTHREE_INSTANCED_MESH (object)) != NULL;
  parameters.instancing_morph =
      GTHREE_IS_INSTANCED_MESH (object) &&
      gthree_instanced_mesh_get_morph_texture (GTHREE_INSTANCED_MESH (object)) != NULL;
  parameters.batching = GTHREE_IS_BATCHED_MESH (object);
  parameters.batching_multi_draw = parameters.batching && priv->capabilities.batching_multi_draw;

  parameters.morph_targets =
      GTHREE_IS_MESH (object) && gthree_material_uses_morph_targets (material);
  parameters.morph_normals =
      GTHREE_IS_MESH_MATERIAL (material) &&
      gthree_mesh_material_get_morph_normals (GTHREE_MESH_MATERIAL (material));

  GthreeAttribute *color = gthree_geometry_get_attribute (geometry, "color");
  parameters.vertex_alphas =
      parameters.vertex_colors && color && gthree_attribute_get_item_size (color) == 4;
  if (GTHREE_IS_MESH (object))
    {
      GthreeDrawMode mode = gthree_mesh_get_draw_mode (GTHREE_MESH (object));
      parameters.mesh_points = mode == GTHREE_DRAW_MODE_POINTS;
      if (mode >= GTHREE_DRAW_MODE_POINTS)
        {
          parameters.mesh_unlit_primitive = !gthree_geometry_get_normal (geometry);
          if (parameters.mesh_unlit_primitive)
            parameters.transmission = parameters.transmission_map = FALSE;
          if (parameters.mesh_unlit_primitive ||
              !gthree_geometry_has_attribute (geometry, "tangent"))
            {
              parameters.normal_map = parameters.clearcoat_normal_map = FALSE;
              parameters.normal_map_object_space = parameters.normal_map_tangent_space = FALSE;
            }
        }
    }
  if (GTHREE_IS_MESH_MATERIAL (material))
    {
      if (gthree_mesh_material_get_is_wireframe (GTHREE_MESH_MATERIAL (material)))
        parameters.flat_shading = FALSE;
      else if (!parameters.normal_map && !gthree_geometry_get_attribute (geometry, "normal") &&
               (GTHREE_IS_MESH_LAMBERT_MATERIAL (material) ||
                GTHREE_IS_MESH_PHONG_MATERIAL (material) ||
                GTHREE_IS_MESH_STANDARD_MATERIAL (material)))
        parameters.flat_shading = TRUE;
    }
  parameters.vertex_tangents =
      !parameters.flat_shading && gthree_geometry_get_attribute (geometry, "tangent") != NULL &&
      (parameters.normal_map || parameters.clearcoat_normal_map || parameters.anisotropy);
  parameters.points_uvs = parameters.mesh_points && GTHREE_IS_POINTS_MATERIAL (material) &&
                          (parameters.map || parameters.alpha_map);

  GPtrArray *morph_pos = gthree_geometry_get_morph_attributes (geometry, "position");
  GPtrArray *morph_norm = gthree_geometry_get_morph_attributes (geometry, "normal");
  GPtrArray *morph_col = gthree_geometry_get_morph_attributes (geometry, "color");
  GPtrArray *morph_tan = gthree_geometry_get_morph_attributes (geometry, "tangent");
  parameters.morph_targets = parameters.morph_targets && morph_pos && morph_pos->len > 0;
  parameters.morph_normals =
      parameters.morph_targets && parameters.morph_normals && morph_norm && morph_norm->len > 0;
  parameters.morph_colors = parameters.morph_targets && morph_col && morph_col->len > 0;
  parameters.morph_tangents =
      parameters.morph_targets && parameters.vertex_tangents && morph_tan && morph_tan->len > 0;
  parameters.instancing_morph = parameters.instancing_morph && parameters.morph_targets;
  if (parameters.morph_targets)
    {
      parameters.morph_targets_count = morph_pos->len;
      if (morph_tan && morph_tan->len > 0)
        parameters.morph_texture_stride = 4;
      else if (parameters.morph_colors)
        parameters.morph_texture_stride = 3;
      else
        parameters.morph_texture_stride = (morph_norm && morph_norm->len > 0) ? 2 : 1;
    }

  parameters.num_clipping_planes = priv->render_state->clipping.num_planes;
  parameters.num_clip_intersection = priv->render_state->clipping.num_intersections;

  parameters.shadow_map_enabled =
      gthree_object_get_receive_shadow (object) &&
      (parameters.num_dir_light_shadows > 0 || parameters.num_point_light_shadows > 0 ||
       parameters.num_spot_light_shadows > 0);
  parameters.shadow_map_type = priv->render_state->shadow_map_type;
  parameters.tone_mapping =
      priv->current_render_target == NULL && gthree_material_get_tone_mapped (material)
          ? priv->tone_mapping
          : GTHREE_TONE_MAPPING_NONE;

  parameters.fog = fog != NULL;
  parameters.use_fog = gthree_material_get_fog (material);
  parameters.fog_exp = fog != NULL && gthree_fog_get_style (fog) == GTHREE_FOG_STYLE_EXP2;

  if (material_properties->program != NULL &&
      gthree_resource_is_realized_for (GTHREE_RESOURCE (material_properties->program), renderer) &&
      material_properties->material_version == gthree_material_get_version (material) &&
      material_properties->shader_version == gthree_shader_get_version (shader) &&
      material_properties->fog == fog &&
      gthree_light_setup_hash_equal (&material_properties->light_hash,
                                     &priv->render_state->lighting.setup.hash) &&
      memcmp (&material_properties->parameters, &parameters, sizeof parameters) == 0)
    return FALSE;

  material_properties->parameters = parameters;
  material_properties->shader_version = gthree_shader_get_version (shader);
  g_autoptr(GError) compile_error = NULL;
  program =
      gthree_program_cache_get (priv->program_cache, shader, &parameters, renderer, &compile_error);
  material_properties->program = program;
  if (program == NULL)
    {
      material_properties->uniforms = NULL;
      if (priv->render_state->error == NULL)
        priv->render_state->error = g_steal_pointer (&compile_error);
      return FALSE;
    }

  m_uniforms = g_hash_table_lookup (material_properties->program_uniforms, program);
  gboolean new_bindings = m_uniforms == NULL;
  if (new_bindings)
    {
      if (!source_uniforms)
        m_uniforms = gthree_uniforms_new ();
      else if (GTHREE_IS_SHADER_MATERIAL (material))
        m_uniforms = gthree_uniforms_new_overlay (source_uniforms);
      else
        m_uniforms = gthree_uniforms_clone (source_uniforms);
      g_hash_table_insert (material_properties->program_uniforms, g_object_ref (program),
                           m_uniforms);
      GHashTableIter iter;
      gpointer key;
      g_hash_table_iter_init (&iter, material_properties->program_uniforms);
      while (g_hash_table_iter_next (&iter, &key, NULL))
        if (!gthree_resource_is_realized_for (GTHREE_RESOURCE (key), renderer))
          g_hash_table_iter_remove (&iter);
    }
  material_properties->uniforms = m_uniforms;

  // store the light setup it was created for
  material_properties->light_hash = priv->render_state->lighting.setup.hash;

  if (new_bindings && use_clipping)
    {
      GthreeUniform *uni = gthree_uniforms_lookup (m_uniforms, q_clippingPlanes);
      if (uni == NULL)
        {
          uni = gthree_uniform_newq (q_clippingPlanes, GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY);
          gthree_uniforms_add (m_uniforms, uni); // takes ownership
        }
    }

  material_properties->fog = fog;

  gthree_lights_apply_uniforms (&priv->render_state->lighting, m_uniforms, !new_bindings);

  if (new_bindings)
    gthree_uniforms_update_locations (m_uniforms, program);
  material_properties->material_version = gthree_material_get_version (material);
  return TRUE;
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
refresh_uniforms_fog (GthreeRenderer *renderer, GthreeUniforms *uniforms, GthreeFog *fog)
{
  GthreeUniform *uni;

  uni = gthree_uniforms_lookup (uniforms, GTHREE_QUARK (fogColor));
  if (uni != NULL)
    {
      const graphene_vec3_t *color = gthree_fog_get_color (fog);
      graphene_vec4_t c4;
      graphene_vec4_init_from_vec3 (&c4, color, 1.0f);
      gthree_color_to_colorspace (&c4, gthree_renderer_get_output_color_space (renderer));
      graphene_vec3_t converted;
      graphene_vec3_init (&converted, graphene_vec4_get_x (&c4), graphene_vec4_get_y (&c4),
                          graphene_vec4_get_z (&c4));
      gthree_uniform_set_vec3 (uni, &converted);
    }

  if (gthree_fog_get_style (fog) == GTHREE_FOG_STYLE_LINEAR)
    {
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (fogNear), gthree_fog_get_near (fog));
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (fogFar), gthree_fog_get_far (fog));
    }
  else
    {
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (fogDensity),
                                  gthree_fog_get_density (fog));
    }
}

static GthreeProgram *
set_program (GthreeRenderer *renderer,
             GthreeCamera *camera,
             GthreeFog *fog,
             GthreeMaterial *material,
             GthreeObject *object,
             GthreeGeometry *geometry)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  gboolean refreshProgram = false;
  gboolean refreshMaterial = false;
  gboolean refreshLights = false;
  GthreeProgram *program;
  GthreeUniforms *m_uniforms;
  GthreeMaterialProperties *material_properties =
      gthree_renderer_get_material_properties (renderer, material);

  if (priv->render_state->clipping.enabled)
    {
      if (priv->render_state->clipping.local_enabled || camera != priv->gl_state.camera)
        {
          gthree_clipping_set_material (&priv->render_state->clipping, camera, material);
        }
    }

  priv->render_state->used_texture_units = 0;

  priv->render_state->lighting.setup.hash.obj_receive_shadow =
      gthree_object_get_receive_shadow (object) && priv->shadow_map.enabled;
  MaterialEnvironment env = resolve_environment (renderer, material);
  refreshMaterial =
      init_material (renderer, material, fog, object, geometry, material_properties, &env);

  program = material_properties->program;
  if (program == NULL)
    return NULL;
  gthree_resource_set_used (GTHREE_RESOURCE (program), TRUE);
  m_uniforms = material_properties->uniforms;

  if (program != priv->gl_state.program)
    {
      gthree_gl_state_use_program (&priv->gl_state, program);

      refreshProgram = TRUE;
      refreshMaterial = TRUE;
      refreshLights = TRUE;
    }

  if (material != priv->gl_state.material)
    {
      priv->gl_state.material = material;
      refreshMaterial = TRUE;
    }

  if (refreshProgram || camera != priv->gl_state.camera)
    {
      const graphene_matrix_t *projection_matrix = gthree_camera_get_projection_matrix (camera);
      float projection_matrixv[16];
      gint proction_matrix_location =
          gthree_program_lookup_uniform_location (program, q_projectionMatrix);

      graphene_matrix_to_float (projection_matrix, projection_matrixv);
      glUniformMatrix4fv (proction_matrix_location, 1, FALSE, projection_matrixv);
      gint orthographic_location =
          gthree_program_lookup_uniform_location (program, q_isOrthographic);
      if (orthographic_location >= 0)
        glUniform1i (orthographic_location, GTHREE_IS_ORTHOGRAPHIC_CAMERA (camera));

      if (camera != priv->gl_state.camera)
        {
          priv->gl_state.camera = camera;

          // lighting uniforms depend on the camera so enforce an update
          // now, in case this material supports lights - or later, when
          // the next material that does gets activated:
          refreshMaterial = TRUE; // set to true on material change
          refreshLights = TRUE;   // remains set until update done
        }

      // load material specific uniforms
      // (shader material also gets them for the sake of genericity)

      if (gthree_material_needs_camera_pos (material))
        {
          gint camera_position_location =
              gthree_program_lookup_uniform_location (program, q_cameraPosition);
          if (camera_position_location >= 0)
            {
              const graphene_matrix_t *camera_matrix_world =
                  gthree_object_get_world_matrix (GTHREE_OBJECT (camera));
              graphene_vec4_t pos;
              graphene_matrix_get_row (camera_matrix_world, 3, &pos);
              glUniform3f (camera_position_location, graphene_vec4_get_x (&pos),
                           graphene_vec4_get_y (&pos), graphene_vec4_get_z (&pos));
            }
        }

      if (priv->tone_mapping != GTHREE_TONE_MAPPING_NONE)
        {
          gint tone_mapping_exposure_location =
              gthree_program_lookup_uniform_location (program, q_toneMappingExposure);
          if (tone_mapping_exposure_location >= 0)
            glUniform1f (tone_mapping_exposure_location, priv->tone_mapping_exposure);
        }

      if (gthree_material_needs_view_matrix (material) || material_properties->parameters.env_map ||
          material_properties->parameters.light_probe ||
          material_properties->parameters.num_light_probe_grids > 0)
        {
          gint view_matrix_location =
              gthree_program_lookup_uniform_location (program, q_viewMatrix);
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

  if (material_properties->parameters.skinning)
    {
      GthreeSkeleton *skeleton = NULL;
      gint bind_matrix_location = gthree_program_lookup_uniform_location (program, q_bindMatrix);
      gint bind_matrix_inverse_location =
          gthree_program_lookup_uniform_location (program, q_bindMatrixInverse);

      if (GTHREE_IS_SKINNED_MESH (object))
        {
          const graphene_matrix_t *bind_matrix =
              gthree_skinned_mesh_get_bind_matrix (GTHREE_SKINNED_MESH (object));
          const graphene_matrix_t *inv_bind_matrix =
              gthree_skinned_mesh_get_inverse_bind_matrix (GTHREE_SKINNED_MESH (object));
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
              gint bone_texture_location =
                  gthree_program_lookup_uniform_location (program, GTHREE_QUARK (boneTexture));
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

  if (GTHREE_IS_SHADER_MATERIAL (material) && material_properties->source_uniforms)
    {
      refreshMaterial = TRUE;
      refreshLights = TRUE;
    }

  if (priv->render_state->clipping.enabled && material_properties->use_clipping)
    {
      // We always update the clipping planes because they changes outside of the material
      GthreeUniform *uni = gthree_uniforms_lookup (m_uniforms, q_clippingPlanes);
      if (uni)
        {
          gthree_uniform_set_float4_array (uni, priv->render_state->clipping.state);
          gthree_uniform_set_needs_update (uni, TRUE);
        }
    }

  if (GTHREE_IS_LINE_MATERIAL (material))
    refreshMaterial = TRUE;

  if (refreshMaterial)
    {
      refreshLights = TRUE;
      if (gthree_material_needs_lights (material))
        {
          gthree_lights_mark_uniforms (m_uniforms, refreshLights);
          if (refreshLights)
            {
              /* We marked the uniforms so they are uploaded, but we also need to sync
               * the actual values from the light uniforms into the material uniforms
               * (these are not the same because the location differs for each instance)
               */
              gthree_lights_apply_uniforms (&priv->render_state->lighting, m_uniforms, TRUE);
            }
        }

      gthree_material_set_uniforms (material, m_uniforms, camera, renderer);

      if (env.texture)
        {
          const graphene_euler_t *rotation =
              env.from_scene
                  ? &priv->render_state->scene_environment_rotation
                  : gthree_mesh_material_get_env_map_rotation (GTHREE_MESH_MATERIAL (material));
          graphene_matrix_t matrix;
          gthree_environment_rotation_matrix (rotation, env.texture, &matrix);
          gthree_uniforms_setq_matrix3 (m_uniforms, GTHREE_QUARK (envMapRotation), &matrix);
          gthree_uniforms_setq_texture (m_uniforms, GTHREE_QUARK (envMap), env.texture);
          gthree_uniforms_setq_int (m_uniforms, GTHREE_QUARK (maxMipLevel),
                                    gthree_texture_get_max_mip_level (env.texture));
          if (env.from_scene)
            gthree_uniforms_setq_float (m_uniforms, GTHREE_QUARK (envMapIntensity),
                                        priv->render_state->scene_environment_intensity);
        }

      if (GTHREE_IS_MESH_PHYSICAL_MATERIAL (material) &&
          priv->render_state->transmission_render_target)
        {
          GthreeUniform *uni;
          GthreeTexture *tx_tex =
              gthree_render_target_get_texture (priv->render_state->transmission_render_target);

          gthree_uniforms_setq_texture (m_uniforms, GTHREE_QUARK (transmissionSamplerMap), tx_tex);

          uni = gthree_uniforms_lookup (m_uniforms, GTHREE_QUARK (transmissionSamplerSize));
          if (uni != NULL)
            {
              graphene_vec2_t size;
              graphene_vec2_init (
                  &size,
                  gthree_render_target_get_width (priv->render_state->transmission_render_target),
                  gthree_render_target_get_height (priv->render_state->transmission_render_target));
              gthree_uniform_set_vec2 (uni, &size);
            }
        }

      // refresh uniforms common to several materials
      if (fog != NULL && gthree_material_get_fog (material))
        refresh_uniforms_fog (renderer, m_uniforms, fog);
    }

  if (!GTHREE_IS_SHADER_MATERIAL (material))
    gthree_uniforms_update_texture_transforms (m_uniforms);
  gthree_uniforms_load (m_uniforms, renderer);

  {
    gint loc = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (receiveShadow));
    if (loc >= 0)
      glUniform1i (loc, gthree_object_get_receive_shadow (object));
  }

  gthree_object_set_direct_uniforms (object, program, renderer);

  {
    gint dfg_location = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (dfgLUT));
    if (dfg_location >= 0)
      {
        GthreeTexture *dfg_lut = gthree_environment_get_dfg_lut (priv->environment);
        guint unit = gthree_renderer_allocate_texture_unit (renderer);
        gthree_texture_load (dfg_lut, renderer, unit);
        glUniform1i (dfg_location, unit);
      }
  }

  if (priv->render_state->lighting.setup.rect_area->len > 0)
    {
      const GQuark names[] = { GTHREE_QUARK (ltc_1), GTHREE_QUARK (ltc_2) };
      for (guint i = 0; i < G_N_ELEMENTS (names); i++)
        {
          gint location = gthree_program_lookup_uniform_location (program, names[i]);
          if (location >= 0)
            {
              guint unit = gthree_renderer_allocate_texture_unit (renderer);
              gthree_texture_load (gthree_environment_get_ltc (priv->environment, i), renderer,
                                   unit);
              glUniform1i (location, unit);
            }
        }
    }

  return program;
}

static void
update_morphtargets (GthreeRenderer *renderer,
                     GthreeObject *object,
                     GthreeMesh *mesh,
                     GthreeGeometry *geometry,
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
      GthreeRawTexture *instance_morph_raw =
          gthree_instanced_mesh_get_morph_texture (GTHREE_INSTANCED_MESH (object));
      if (instance_morph_raw != NULL)
        {
          guint instance_morph_tex = gthree_raw_texture_realize (instance_morph_raw, renderer);
          guint tex_unit = gthree_renderer_allocate_texture_unit (renderer);
          glActiveTexture (GL_TEXTURE0 + tex_unit);
          glBindTexture (GL_TEXTURE_2D, instance_morph_tex);

          loc = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (morphTexture));
          if (loc >= 0)
            glUniform1i (loc, tex_unit);
        }
    }
  else
    {
      float *influences_array = g_new0 (float, morph_target_count);
      gboolean relative = gthree_geometry_get_morph_targets_relative (geometry);
      base_influence = 1.0f;

      for (int i = 0; i < morph_target_count && i < (int) object_influences->len; i++)
        {
          float v = g_array_index (object_influences, float, i);
          influences_array[i] = v;
          if (!relative)
            base_influence -= v;
        }

      loc =
          gthree_program_lookup_uniform_location (program, GTHREE_QUARK (morphTargetBaseInfluence));
      if (loc >= 0)
        glUniform1f (loc, base_influence);

      loc = gthree_program_lookup_uniform_location (program, morph_target_influences_quark ());
      if (loc >= 0)
        glUniform1fv (loc, morph_target_count, influences_array);

      g_free (influences_array);
    }

  {
    guint tex_unit = gthree_renderer_allocate_texture_unit (renderer);
    glActiveTexture (GL_TEXTURE0 + tex_unit);
    glBindTexture (GL_TEXTURE_2D_ARRAY, morph_tex);

    loc = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (morphTargetsTexture));
    if (loc >= 0)
      glUniform1i (loc, tex_unit);

    loc = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (morphTargetsTextureSize));
    if (loc >= 0)
      glUniform2i (loc, gthree_geometry_get_morph_texture_width (geometry),
                   gthree_geometry_get_morph_texture_height (geometry));
  }
}

GthreeSide
gthree_renderer_get_draw_side (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  return priv->render_state->material_side;
}

static gboolean
world_matrix_is_mirrored (GthreeObject *object)
{
  float m[16];
  gthree_object_get_world_matrix_floats (object, m);
  return gthree_matrix_floats_is_mirrored (m);
}

static void
render_item_side (GthreeRenderer *renderer,
                  GthreeCamera *camera,
                  GthreeFog *fog,
                  GthreeMaterial *material,
                  GthreeRenderListItem *item,
                  GthreeSide side)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeGeometry *geometry = item->geometry;
  GthreeGeometryGroup *group = item->group;
  GthreeObject *object = item->object;
  GthreeProgram *program;
  GthreeAttribute *position, *index;
  gboolean wireframe = FALSE;
  int data_count;
  int range_factor, range_start, range_count, group_start, group_count, draw_start, draw_end,
      draw_count;
  int draw_mode = GL_TRIANGLES;

  if (!gthree_material_get_is_visible (material))
    return;

  GthreeDrawMode mesh_mode = GTHREE_IS_MESH (object)
                                 ? gthree_mesh_get_draw_mode (GTHREE_MESH (object))
                                 : GTHREE_DRAW_MODE_TRIANGLES;
  if (mesh_mode < GTHREE_DRAW_MODE_POINTS && GTHREE_IS_MESH_MATERIAL (material) &&
      gthree_mesh_material_get_is_wireframe (GTHREE_MESH_MATERIAL (material)))
    wireframe = TRUE;

  priv->render_state->material_side = side;
  program = set_program (renderer, camera, fog, material, object, geometry);
  if (program == NULL || priv->render_state->preparing)
    return;

  /* Apply material GL state AFTER set_program(). This must come after
     set_program because init_material() inside set_program may trigger lazy
     PMREM generation via nested render() calls, which leave the renderer's
     GL state cache in a different state. Matching three.js's renderBufferDirect
     where state.setMaterial() follows setProgram(). */
  gthree_gl_state_set_blending (&priv->gl_state, material);
  if (gthree_material_get_alpha_to_coverage (material))
    glEnable (GL_SAMPLE_ALPHA_TO_COVERAGE);
  else
    glDisable (GL_SAMPLE_ALPHA_TO_COVERAGE);
  gthree_gl_state_set_fragment_tests (&priv->gl_state, material);
  gthree_gl_state_set_depth_test (&priv->gl_state, gthree_material_get_depth_test (material));
  gthree_gl_state_set_depth_write (&priv->gl_state, gthree_material_get_depth_write (material));
  {
    gboolean polygon_offset;
    float factor, units;
    polygon_offset = gthree_material_get_polygon_offset (material, &factor, &units);
    gthree_gl_state_set_polygon_offset (&priv->gl_state, polygon_offset, factor, units);
  }
  gboolean mirrored = GTHREE_IS_MESH (object) && world_matrix_is_mirrored (object);
  gthree_gl_state_set_side (&priv->gl_state, side, mirrored);

  if (GTHREE_IS_MESH (object) && gthree_mesh_has_morph_targets (GTHREE_MESH (object)) &&
      gthree_material_uses_morph_targets (material))
    update_morphtargets (renderer, object, GTHREE_MESH (object), geometry, program);

  index = gthree_geometry_get_index (geometry);
  position = gthree_geometry_get_position (geometry);
  range_factor = 1;

  if (wireframe)
    {
      index = gthree_geometry_get_wireframe_index (geometry);

      gthree_binding_states_reset (priv->bindings);
      gthree_attribute_update (index, renderer, GL_ELEMENT_ARRAY_BUFFER);
      range_factor = 2;
    }

  gthree_binding_states_setup (priv->bindings, material, program, geometry, object, wireframe,
                               index);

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
  draw_count = MAX (0, draw_end - draw_start + 1);

  if (draw_count == 0)
    return;

  // render mesh
  if (GTHREE_IS_MESH (object))
    {
      if (wireframe)
        {
          // wireframe
          gthree_gl_state_set_line_width (
              &priv->gl_state,
              gthree_mesh_material_get_wireframe_line_width (GTHREE_MESH_MATERIAL (material)));
          draw_mode = GL_LINES;
        }
      else
        {
          switch (mesh_mode)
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
            case GTHREE_DRAW_MODE_POINTS:
              draw_mode = GL_POINTS;
              break;
            case GTHREE_DRAW_MODE_LINES:
              draw_mode = GL_LINES;
              break;
            case GTHREE_DRAW_MODE_LINE_LOOP:
              draw_mode = GL_LINE_LOOP;
              break;
            case GTHREE_DRAW_MODE_LINE_STRIP:
              draw_mode = GL_LINE_STRIP;
              break;
            }
          if (draw_mode == GL_LINES || draw_mode == GL_LINE_LOOP || draw_mode == GL_LINE_STRIP)
            {
              float width = GTHREE_IS_LINE_BASIC_MATERIAL (material)
                                ? gthree_line_basic_material_get_line_width (
                                      GTHREE_LINE_BASIC_MATERIAL (material))
                                : 1.0f;
              gthree_gl_state_set_line_width (&priv->gl_state, width);
            }
        }
    }
  else if (GTHREE_IS_LINE (object))
    {
      float width = 1.0;
      if (GTHREE_IS_LINE_BASIC_MATERIAL (material))
        width = gthree_line_basic_material_get_line_width (GTHREE_LINE_BASIC_MATERIAL (material));
      else if (GTHREE_IS_SHADER_MATERIAL (material))
        width = gthree_shader_material_get_line_width (GTHREE_SHADER_MATERIAL (material));
      gthree_gl_state_set_line_width (&priv->gl_state, width);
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

  if (GTHREE_IS_BATCHED_MESH (object))
    gthree_batched_mesh_draw (GTHREE_BATCHED_MESH (object), renderer, camera, program,
                              &priv->gl_state, side, mirrored, wireframe,
                              gthree_material_get_is_transparent (material),
                              priv->capabilities.max_texture_size);
  else if (GTHREE_IS_INSTANCED_MESH (object) || gthree_geometry_get_instance_count (geometry) >= 0)
    {
      int instance_count = GTHREE_IS_INSTANCED_MESH (object)
                               ? gthree_instanced_mesh_get_count (GTHREE_INSTANCED_MESH (object))
                               : gthree_geometry_get_instance_count (geometry);
      instance_count = MIN (instance_count, gthree_geometry_get_max_instance_count (geometry));

      if (index)
        {
          int index_type = gthree_attribute_get_gl_type (index);
          int index_bytes_per_element = gthree_attribute_get_gl_bytes_per_element (index);
          int index_offset = gthree_attribute_get_item_offset (index);

          glDrawElementsInstanced (
              draw_mode, draw_count, index_type,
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

      glDrawElements (draw_mode, draw_count, index_type,
                      GINT_TO_POINTER ((index_offset + draw_start) * index_bytes_per_element));
    }
  else
    {
      glDrawArrays (draw_mode, draw_start, draw_count);
    }
}

static void
render_item (GthreeRenderer *renderer,
             GthreeCamera *camera,
             GthreeFog *fog,
             GthreeMaterial *material,
             GthreeRenderListItem *item)
{
  GthreeSide side = gthree_material_get_side (material);
  if (side == GTHREE_SIDE_DOUBLE && gthree_material_get_is_transparent (material) &&
      !gthree_material_get_force_single_pass (material))
    {
      render_item_side (renderer, camera, fog, material, item, GTHREE_SIDE_BACK);
      side = GTHREE_SIDE_FRONT;
    }
  render_item_side (renderer, camera, fog, material, item, side);
}

static void render_objects (GthreeRenderer *renderer,
                            GthreeScene *scene,
                            GArray *render_list_indexes,
                            GthreeCamera *camera,
                            GthreeFog *fog,
                            GthreeMaterial *override_material);

static void
render_transmission_pass (GthreeRenderer *renderer,
                          GthreeScene *scene,
                          GthreeCamera *camera,
                          GthreeFog *fog)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);

  int ratio = priv->current_render_target ? 1 : priv->pixel_ratio;
  int vp_width = (int) graphene_rect_get_width (&priv->gl_state.viewport) / ratio;
  int vp_height = (int) graphene_rect_get_height (&priv->gl_state.viewport) / ratio;

  if (priv->render_state->transmission_render_target == NULL ||
      gthree_render_target_get_width (priv->render_state->transmission_render_target) != vp_width ||
      gthree_render_target_get_height (priv->render_state->transmission_render_target) != vp_height)
    {
      g_clear_object (&priv->render_state->transmission_render_target);
      priv->render_state->transmission_render_target =
          gthree_render_target_new (vp_width, vp_height);

      GthreeTexture *tex =
          gthree_render_target_get_texture (priv->render_state->transmission_render_target);
      gthree_texture_set_generate_mipmaps (tex, TRUE);
      gthree_texture_set_min_filter (tex, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
    }

  graphene_rect_t saved_viewport = priv->gl_state.viewport;
  graphene_rect_t saved_scissor = priv->gl_state.scissor;
  gboolean saved_scissor_test = priv->gl_state.scissor_test;
  GthreeRenderTarget *saved_target = priv->current_render_target;
  int saved_face = priv->current_active_cube_face;
  int saved_mip = priv->current_active_mipmap_level;
  if (saved_target)
    g_object_ref (saved_target);

  if (!gthree_renderer_set_render_target (renderer, priv->render_state->transmission_render_target,
                                          0, 0, NULL))
    {
      g_clear_object (&saved_target);
      return;
    }
  gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);

  render_objects (renderer, scene, priv->render_state->render_list->background, camera, fog, NULL);
  render_objects (renderer, scene, priv->render_state->render_list->opaque, camera, fog, NULL);

  gthree_render_target_update_mipmap (priv->render_state->transmission_render_target, renderer);

  gboolean restored =
      gthree_renderer_set_render_target (renderer, saved_target, saved_face, saved_mip, NULL);
  g_clear_object (&saved_target);
  if (!restored)
    return;

  gthree_gl_state_set_viewport (&priv->gl_state, &saved_viewport, 1);
  gthree_gl_state_set_scissor_rect (&priv->gl_state, &saved_scissor);
  gthree_gl_state_set_scissor_test (&priv->gl_state, saved_scissor_test);
  render_objects (renderer, scene, priv->render_state->render_list->transmissive, camera, fog,
                  NULL);
}

static void
render_objects (GthreeRenderer *renderer,
                GthreeScene *scene,
                GArray *render_list_indexes,
                GthreeCamera *camera,
                GthreeFog *fog,
                GthreeMaterial *override_material)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeMaterial *material;
  int i;

  for (i = 0; i < render_list_indexes->len; i++)
    {
      int render_list_index = g_array_index (render_list_indexes, int, i);
      GthreeRenderListItem *item = &g_array_index (priv->render_state->render_list->items,
                                                   GthreeRenderListItem, render_list_index);

      if (!priv->render_state->preparing)
        gthree_object_call_before_render_callback (item->object, renderer, scene, camera);

      gthree_object_update_matrix_view (item->object,
                                        gthree_camera_get_world_inverse_matrix (camera));

      if (override_material && item->material &&
          gthree_material_get_allow_override (item->material))
        material = override_material;
      else
        material = item->material;

      if (material == NULL)
        continue;

      render_item (renderer, camera, fog, material, item);
    }
}

static void
clear (GthreeGLState *state, gboolean color, gboolean depth, gboolean stencil)
{
  guint bits = 0;
  if (color)
    {
      gthree_gl_state_set_color_write (state, TRUE);
      bits |= GL_COLOR_BUFFER_BIT;
    }
  if (depth)
    {
      gthree_gl_state_set_depth_write (state, TRUE);
      bits |= GL_DEPTH_BUFFER_BIT;
    }
  if (stencil)
    {
      gthree_gl_state_set_stencil_mask (state, G_MAXUINT);
      bits |= GL_STENCIL_BUFFER_BIT;
    }

  glClear (bits);
}

static void
gthree_renderer_render_background (GthreeRenderer *renderer, GthreeScene *scene)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeBackgroundClear background =
      gthree_background_get_clear (scene, &priv->clear_color, priv->clear_alpha);

  if (!priv->render_state->preparing && (priv->auto_clear || background.force_clear))
    {
      set_clear_color (renderer, &background.color, background.alpha);
      clear (&priv->gl_state, priv->auto_clear_color, priv->auto_clear_depth,
             priv->auto_clear_stencil);
    }
  gthree_background_update (priv->render_state->background, scene, priv->render_state->render_list);
}

void
gthree_renderer_update_window_framebuffer (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GLint current_fbo;

  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &current_fbo);
#ifdef DEBUG_LABELS
  if ((GLuint) current_fbo != priv->window_framebuffer)
    gthree_debug_label (GL_FRAMEBUFFER, current_fbo, "GthreeArea.FB");
#endif
  priv->window_framebuffer = current_fbo;
}

typedef struct {
  GthreeCamera *camera;
  graphene_rect_t viewport;
  graphene_rect_t scissor;
} RenderView;

static gboolean
render_scene (GthreeRenderer *renderer,
              GthreeScene *scene,
              GthreeCamera *camera,
              gboolean preparing,
              const RenderView *target_view,
              GError **error)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeMaterial *override_material;
  GthreeFog *fog;
  gboolean managed_output = FALSE;
  g_autoptr(GPtrArray) effects = NULL;
  graphene_rect_t viewport = priv->viewport;
  graphene_rect_t scissor = priv->scissor;
  gboolean scissor_test = priv->scissor_test;

  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);
  if (!gthree_renderer_is_active (renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE,
                           "The renderer has been unrealized");
      return FALSE;
    }

  /* The GtkGLArea code can change the GL_DEPTH_TEST state, so read current state back here */
  priv->gl_state.depth_test = glIsEnabled (GL_DEPTH_TEST) == GL_TRUE;

  /* GTK4 may use a different FBO each frame, so update the window framebuffer.
     Only do this when not rendering to a render target, otherwise we'd
     overwrite the window FBO with the render target's FBO. */
  if (priv->current_render_target == NULL)
    gthree_renderer_update_window_framebuffer (renderer);

  GthreeRenderState *previous_state = priv->render_state;
  if (priv->render_nesting_depth == priv->render_states->len)
    g_ptr_array_add (priv->render_states, gthree_render_state_new (renderer, priv->bindings));
  priv->render_state = g_ptr_array_index (priv->render_states, priv->render_nesting_depth++);
  gthree_render_state_begin (priv->render_state, scene);
  priv->render_state->preparing = preparing;
  priv->render_state->shadow_map_type = priv->shadow_map.type;
  priv->gl_state.material = NULL;
  priv->gl_state.camera = NULL;

  gthree_renderer_push_current (renderer);

  if (priv->current_render_target == NULL && priv->output_compositing == 0 &&
      priv->output_buffer_type != GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE &&
      (priv->tone_mapping != GTHREE_TONE_MAPPING_NONE || priv->effects->len > 0 ||
       priv->output_buffer_samples > 1) &&
      viewport.size.width > 0 && viewport.size.height > 0)
    {
      managed_output = TRUE;
      effects = g_ptr_array_ref (priv->effects);
      if (priv->render_state->output == NULL)
        priv->render_state->output = gthree_output_new ();
      if (!gthree_output_begin (priv->render_state->output, renderer, priv->output_buffer_type,
                                priv->output_buffer_samples,
                                MAX (1, (int) (viewport.size.width * priv->pixel_ratio)),
                                MAX (1, (int) (viewport.size.height * priv->pixel_ratio))))
        goto out;
      if (!preparing && effects->len > 0)
        {
          GthreePass *first = g_ptr_array_index (effects, 0);
          if (first->enabled && GTHREE_IS_RENDER_PASS (first))
            goto effects;
        }
    }

  /* update scene graph */

  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), FALSE);

  /* update camera matrices and frustum */

  if (gthree_object_get_parent (GTHREE_OBJECT (camera)) == NULL)
    gthree_object_update_matrix_world (GTHREE_OBJECT (camera), FALSE);

  gthree_camera_update_matrix (camera);

  gthree_camera_get_proj_screen_matrix (camera, &priv->render_state->proj_screen_matrix);
  graphene_frustum_init_from_matrix (&priv->render_state->frustum,
                                     &priv->render_state->proj_screen_matrix);
  if (gthree_camera_get_far (camera) == INFINITY)
    {
      // The infinite projection has no far plane for Graphene to normalize.
      graphene_plane_t planes[6];
      graphene_frustum_get_planes (&priv->render_state->frustum, planes);
      for (int i = 0; i < G_N_ELEMENTS (planes); i++)
        {
          graphene_vec3_t normal;
          graphene_plane_get_normal (&planes[i], &normal);
          if (!(graphene_vec3_length (&normal) > 0))
            graphene_plane_init (&planes[i], graphene_vec3_zero (), 1);
        }
      graphene_frustum_init (&priv->render_state->frustum, &planes[0], &planes[1], &planes[2],
                             &planes[3], &planes[4], &planes[5]);
    }

  gthree_clipping_begin (&priv->render_state->clipping, priv->clipping_planes,
                         priv->local_clipping_enabled, camera);

  /* Flush lazily deleted resources to avoid leaking until widget unrealize */
  gthree_renderer_flush_deletes (renderer);

  gthree_binding_states_reset (priv->bindings);

  project_object (renderer, scene, GTHREE_OBJECT (scene), camera, 0);

  if (priv->sort_objects)
    gthree_render_list_sort (priv->render_state->render_list);

  if (priv->render_state->clipping.enabled)
    gthree_clipping_set_shadows (&priv->render_state->clipping, TRUE);
  if (!preparing)
    gthree_shadow_map_render (&priv->shadow_map, scene, camera, priv->render_state->shadows,
                              priv->render_state->shadow_map_type, priv->current_render_target,
                              priv->current_active_cube_face, priv->current_active_mipmap_level);
  if (priv->render_state->error)
    goto out;
  gthree_lights_setup (&priv->render_state->lighting, priv->render_state->lights, camera,
                       priv->shadow_map.enabled ? renderer : NULL,
                       priv->render_state->shadow_map_type, preparing);
  if (priv->render_state->clipping.enabled)
    gthree_clipping_set_shadows (&priv->render_state->clipping, FALSE);

  if (!gthree_renderer_set_render_target (renderer, priv->current_render_target,
                                          priv->current_active_cube_face,
                                          priv->current_active_mipmap_level, NULL))
    goto out;

  if (target_view)
    {
      gthree_gl_state_set_viewport (&priv->gl_state, &target_view->viewport, 1);
      gthree_gl_state_set_scissor_rect (&priv->gl_state, &target_view->scissor);
      gthree_gl_state_set_scissor_test (&priv->gl_state, TRUE);
    }

#ifdef DEBUG_GROUPS
  if (preparing)
    gthree_debug_push ("Gthree prepare scene");
  else if (managed_output)
    gthree_debug_push ("Gthree render to HDR scene framebuffer %u", priv->gl_state.framebuffer);
  else if (priv->current_render_target)
    gthree_debug_push ("Gthree render to offscreen framebuffer %u", priv->gl_state.framebuffer);
  else
    gthree_debug_push (priv->output_compositing > 0 ? "Gthree output to window framebuffer %u"
                                                    : "Gthree render to window framebuffer %u",
                       priv->gl_state.framebuffer);
#endif

  gthree_renderer_render_background (renderer, scene);

  /* set matrices for regular objects (frustum culled) */

  fog = gthree_scene_get_fog (scene);
  override_material = gthree_scene_get_override_material (scene);
  GthreeRenderList *list = priv->render_state->render_list;
  render_objects (renderer, scene, list->background, camera, fog, override_material);
  render_objects (renderer, scene, list->opaque, camera, fog, override_material);
  if (!preparing && !override_material && list->transmissive->len > 0)
    render_transmission_pass (renderer, scene, camera, fog);
  else
    render_objects (renderer, scene, list->transmissive, camera, fog, override_material);
  render_objects (renderer, scene, list->transparent, camera, fog, override_material);

  if (!preparing)
    {
      gthree_gl_state_set_depth_test (&priv->gl_state, TRUE);
      gthree_gl_state_set_depth_write (&priv->gl_state, TRUE);
      gthree_gl_state_set_color_write (&priv->gl_state, TRUE);
      gthree_gl_state_set_polygon_offset (&priv->gl_state, FALSE, 0, 0);
    }
  gthree_debug_pop ();

  if (!preparing && priv->current_render_target != NULL)
    {
      mark_render_target_changed (renderer, TRUE, TRUE);
      if (priv->render_state->error)
        goto out;
      if (!gthree_render_target_resolve (priv->current_render_target, renderer,
                                         &priv->render_state->error))
        goto out;
      if (priv->current_active_mipmap_level == 0)
        gthree_render_target_update_mipmap_auto (priv->current_render_target, renderer);
    }

effects:
  if (managed_output && !preparing && !priv->render_state->error)
    {
      priv->output_compositing++;
      gthree_output_render (priv->render_state->output, renderer, effects);
      priv->output_compositing--;
    }

out:
  if (managed_output)
    {
      priv->viewport = viewport;
      priv->scissor = scissor;
      priv->scissor_test = scissor_test;
      gthree_renderer_set_render_target (renderer, NULL, 0, 0, NULL);
    }

  GError *render_error = g_steal_pointer (&priv->render_state->error);
  gthree_render_state_end (priv->render_state);
  priv->render_state = previous_state;
  priv->gl_state.material = NULL;
  priv->gl_state.camera = NULL;
  priv->render_nesting_depth--;

  gthree_renderer_pop_current (renderer);
  if (render_error)
    {
      if (priv->render_nesting_depth > 0 && previous_state->error == NULL)
        previous_state->error = g_error_copy (render_error);
      g_propagate_error (error, render_error);
      return FALSE;
    }
  return TRUE;
}

static void
render_view_clear (gpointer data)
{
  RenderView *view = data;
  g_object_unref (view->camera);
}

static gboolean
render_camera (GthreeRenderer *renderer,
               GthreeScene *scene,
               GthreeCamera *camera,
               gboolean preparing,
               GError **error)
{
  if (!GTHREE_IS_ARRAY_CAMERA (camera) || !gthree_renderer_is_active (renderer))
    return render_scene (renderer, scene, camera, preparing, NULL, error);

  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  GthreeArrayCamera *array = GTHREE_ARRAY_CAMERA (camera);
  gboolean offscreen = priv->current_render_target != NULL;
  graphene_rect_t viewport = priv->viewport;
  graphene_rect_t scissor = priv->scissor;
  gboolean scissor_test = priv->scissor_test;
  graphene_rect_t gl_viewport = priv->gl_state.viewport;
  graphene_rect_t gl_scissor = priv->gl_state.scissor;
  gboolean gl_scissor_test = priv->gl_state.scissor_test;
  guint count = gthree_array_camera_get_n_cameras (array);
  g_autoptr(GArray) views = g_array_sized_new (FALSE, FALSE, sizeof (RenderView), count);
  g_array_set_clear_func (views, render_view_clear);

  /* Snapshot the views before scene callbacks can change the camera array. */
  for (guint i = 0; i < count; i++)
    {
      const graphene_rect_t *rect = gthree_array_camera_get_viewport (array, i);
      RenderView view = { .viewport = *rect, .scissor = *rect };
      if ((offscreen ? gl_scissor_test : scissor_test) &&
          !graphene_rect_intersection (rect, offscreen ? &gl_scissor : &scissor, &view.scissor))
        continue;

      view.camera = g_object_ref (GTHREE_CAMERA (gthree_array_camera_get_camera (array, i)));
      g_array_append_val (views, view);
    }

  gboolean success = TRUE;
  for (guint i = 0; i < views->len && success; i++)
    {
      RenderView *view = &g_array_index (views, RenderView, i);
      if (!offscreen)
        {
          priv->viewport = view->viewport;
          priv->scissor = view->scissor;
          priv->scissor_test = TRUE;
        }
      success =
          render_scene (renderer, scene, view->camera, preparing, offscreen ? view : NULL, error);
    }

  priv->viewport = viewport;
  priv->scissor = scissor;
  priv->scissor_test = scissor_test;
  gthree_gl_state_set_viewport (&priv->gl_state, &gl_viewport, 1);
  gthree_gl_state_set_scissor_rect (&priv->gl_state, &gl_scissor);
  gthree_gl_state_set_scissor_test (&priv->gl_state, gl_scissor_test);
  return success;
}

/**
 * gthree_renderer_render:
 * @renderer: an active renderer with its context current
 * @scene: scene to render
 * @camera: viewing camera
 * @error: return location for the first rendering failure, including nested renders
 *
 * Returns: whether rendering succeeded; failed shader variants are skipped
 */
gboolean
gthree_renderer_render (GthreeRenderer *renderer,
                        GthreeScene *scene,
                        GthreeCamera *camera,
                        GError **error)
{
  return render_camera (renderer, scene, camera, FALSE, error);
}

/**
 * gthree_renderer_compile:
 * @renderer: an active renderer with its context current
 * @scene: scene whose visible shader variants should be prepared
 * @camera: viewing camera
 * @error: return location for a preparation failure
 *
 * Warms the normal program and uniform-binding caches without clearing or
 * drawing the selected framebuffer or invoking application render callbacks.
 * Derived environment images may be generated offscreen. Normal rendering
 * remains responsible for shadow passes and changes made by render callbacks.
 *
 * Returns: whether preparation succeeded
 */
gboolean
gthree_renderer_compile (GthreeRenderer *renderer,
                         GthreeScene *scene,
                         GthreeCamera *camera,
                         GError **error)
{
  return render_camera (renderer, scene, camera, TRUE, error);
}

/**
 * gthree_renderer_generate_pmrem:
 * @renderer: an active renderer with its context current
 * @texture: a cubemap or an equirectangular environment texture
 * @error: return location for a generation failure
 *
 * Prefilters @texture for image-based lighting. Set an equirectangular
 * texture's mapping to %GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION first.
 * If the source was rendered on the GPU, finish writing it before calling.
 *
 * The result can be passed to gthree_scene_set_environment(). Its pixels
 * are stored on the GPU for @renderer and are lost when it is unrealized.
 * Each call reuses the cached result if the source image is unchanged.
 *
 * Returns: (transfer full) (nullable): the PMREM texture, or %NULL on failure
 */
GthreeTexture *
gthree_renderer_generate_pmrem (GthreeRenderer *renderer,
                                GthreeTexture *texture,
                                GError **error)
{
  g_return_val_if_fail (GTHREE_IS_RENDERER (renderer), NULL);
  g_return_val_if_fail (GTHREE_IS_TEXTURE (texture), NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);

  if (!gthree_renderer_is_active (renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE,
                           "The renderer has been unrealized");
      return NULL;
    }

  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  if (priv->current_render_target == NULL)
    gthree_renderer_update_window_framebuffer (renderer);

  gthree_renderer_push_current (renderer);
  GthreeTexture *pmrem = gthree_environment_prepare_pmrem (priv->environment, texture, error);
  gthree_renderer_pop_current (renderer);
  return pmrem ? g_object_ref (pmrem) : NULL;
}

GthreeCubeCamera *
gthree_renderer_new_hdr_cube_camera (GthreeRenderer *renderer,
                                     float near,
                                     float far,
                                     int size,
                                     GError **error)
{
  if (!gthree_renderer_is_active (renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE,
                           "The renderer has been unrealized");
      return NULL;
    }

  if (!(near > 0 && far > near))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "Capture clipping distances must satisfy 0 < near < far");
      return NULL;
    }

  GLint max_cube_size;
  glGetIntegerv (GL_MAX_CUBE_MAP_TEXTURE_SIZE, &max_cube_size);
  if (size <= 0 || size > max_cube_size)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "The capture size is outside the renderer's supported range");
      return NULL;
    }

  g_autoptr(GthreeRenderTarget) capture = gthree_render_target_new_cube (size);
  gthree_render_target_set_texture_format (capture, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  return gthree_cube_camera_new (near, far, capture);
}

gboolean
gthree_renderer_capture_cube (GthreeRenderer *renderer,
                              GthreeCubeCamera *camera,
                              GthreeScene *scene,
                              GError **error)
{
  if (!gthree_renderer_is_active (renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE,
                           "The renderer has been unrealized");
      return FALSE;
    }

  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  if (priv->current_render_target == NULL)
    gthree_renderer_update_window_framebuffer (renderer);

  gboolean auto_clear = priv->auto_clear;
  gboolean clear_color = priv->auto_clear_color;
  gboolean clear_depth = priv->auto_clear_depth;
  gboolean clear_stencil = priv->auto_clear_stencil;
  gboolean shadow_needs_update = priv->shadow_map.needs_update;
  priv->auto_clear = priv->auto_clear_color = priv->auto_clear_depth = priv->auto_clear_stencil = TRUE;

  gboolean captured = gthree_cube_camera_update_checked (camera, renderer, scene, error);
  priv->auto_clear = auto_clear;
  priv->auto_clear_color = clear_color;
  priv->auto_clear_depth = clear_depth;
  priv->auto_clear_stencil = clear_stencil;
  priv->shadow_map.needs_update = shadow_needs_update;
  return captured;
}

/**
 * gthree_renderer_generate_pmrem_from_scene:
 * @renderer: an active renderer with its context current
 * @scene: the scene to capture
 * @position: (nullable): capture position in world space, or %NULL for the origin
 * @near: positive near clipping distance
 * @far: far clipping distance greater than @near, or infinity
 * @size: requested cube face size, or zero for the default of 256
 * @error: return location for a capture or filtering failure
 *
 * Renders @scene into a linear HDR cubemap with six views and prefilters it
 * for image-based lighting. Each face is cleared using the scene background
 * or the renderer's clear color. The face size is rounded down to a power of
 * two with a minimum of 256.
 *
 * The result can be passed to gthree_scene_set_environment(). Its pixels
 * are stored on the GPU for @renderer and are lost when it is unrealized.
 *
 * Returns: (transfer full) (nullable): the PMREM texture, or %NULL on failure
 */
GthreeTexture *
gthree_renderer_generate_pmrem_from_scene (GthreeRenderer *renderer,
                                           GthreeScene *scene,
                                           const graphene_vec3_t *position,
                                           float near,
                                           float far,
                                           int size,
                                           GError **error)
{
  g_return_val_if_fail (GTHREE_IS_RENDERER (renderer), NULL);
  g_return_val_if_fail (GTHREE_IS_SCENE (scene), NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);

  int cube_size = size < 0 ? size : gthree_pmrem_generator_get_cube_size (size);
  g_autoptr(GthreeCubeCamera) camera =
      gthree_renderer_new_hdr_cube_camera (renderer, near, far, cube_size, error);
  if (!camera)
    return NULL;

  if (position)
    gthree_object_set_position (GTHREE_OBJECT (camera), position);
  if (!gthree_renderer_capture_cube (renderer, camera, scene, error))
    return NULL;

  GthreeRenderTarget *capture = gthree_cube_camera_get_render_target (camera);
  return gthree_renderer_generate_pmrem (renderer, gthree_render_target_get_texture (capture),
                                        error);
}

guint
gthree_renderer_allocate_texture_unit (GthreeRenderer *renderer)
{
  GthreeRendererPrivate *priv = gthree_renderer_get_instance_private (renderer);
  guint texture_unit = priv->render_state->used_texture_units;

  if (texture_unit >= priv->capabilities.max_textures)
    g_warning ("Trying to use %dtexture units while this GPU supports only %d", texture_unit,
               priv->capabilities.max_textures);

  priv->render_state->used_texture_units += 1;

  return texture_unit;
}

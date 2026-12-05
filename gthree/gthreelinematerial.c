#include <math.h>
#include <epoxy/gl.h>
#include <graphene-gobject.h>
#include "gthreelinematerial.h"
#include "gthreerenderer.h"
#include "gthreerendertarget.h"
#include "gthreeprivate.h"

typedef struct {
  GthreeShader *shader;
  graphene_vec3_t color;
  graphene_vec2_t resolution;
  float line_width;
  gboolean world_units;
  gboolean dashed;
  float dash_scale;
  float dash_size;
  float gap_size;
  float dash_offset;
} GthreeLineMaterialPrivate;

enum {
  PROP_0,
  PROP_COLOR,
  PROP_RESOLUTION,
  PROP_LINE_WIDTH,
  PROP_WORLD_UNITS,
  PROP_DASHED,
  PROP_DASH_SCALE,
  PROP_DASH_SIZE,
  PROP_GAP_SIZE,
  PROP_DASH_OFFSET,
  N_PROPS
};
static GParamSpec *obj_props[N_PROPS];
G_DEFINE_TYPE_WITH_PRIVATE (GthreeLineMaterial, gthree_line_material, GTHREE_TYPE_MESH_MATERIAL)

static GthreeShader *
get_shader (GthreeMaterial *material)
{
  GthreeLineMaterialPrivate *priv =
      gthree_line_material_get_instance_private (GTHREE_LINE_MATERIAL (material));
  return g_object_ref (priv->shader);
}

static void
set_uniforms (GthreeMaterial *material,
              GthreeUniforms *uniforms,
              GthreeCamera *camera,
              GthreeRenderer *renderer)
{
  GthreeLineMaterialPrivate *priv =
      gthree_line_material_get_instance_private (GTHREE_LINE_MATERIAL (material));
  GTHREE_MATERIAL_CLASS (gthree_line_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  GthreeRenderTarget *target = gthree_renderer_get_render_target (renderer);
  const graphene_rect_t *viewport = gthree_renderer_get_current_viewport (renderer);
  int ratio = target ? 1 : gthree_renderer_get_pixel_ratio (renderer);
  graphene_vec2_t resolution;
  graphene_vec2_init (&resolution, MAX (1, graphene_rect_get_width (viewport) / ratio),
                      MAX (1, graphene_rect_get_height (viewport) / ratio));
  gthree_line_material_set_resolution (GTHREE_LINE_MATERIAL (material), &resolution);
  gthree_uniforms_setq_vec2 (uniforms, GTHREE_QUARK (resolution), &priv->resolution);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (diffuse), &priv->color);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (linewidth), priv->line_width);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (dashScale), priv->dash_scale);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (dashOffset), priv->dash_offset);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (dashSize), priv->dash_size);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (gapSize),
                              MAX (priv->gap_size, 0.000001f - priv->dash_size));
}

static void
load_default_attribute (GthreeMaterial *material, int location, GQuark name)
{
  const char *attribute = g_quark_to_string (name);
  if (g_str_equal (attribute, "instanceColorStart") || g_str_equal (attribute, "instanceColorEnd"))
    glVertexAttrib3f (location, 1, 1, 1);
  else
    GTHREE_MATERIAL_CLASS (gthree_line_material_parent_class)
        ->load_default_attribute (material, location, name);
}

static void
finalize (GObject *object)
{
  GthreeLineMaterialPrivate *priv =
      gthree_line_material_get_instance_private (GTHREE_LINE_MATERIAL (object));
  g_clear_object (&priv->shader);
  G_OBJECT_CLASS (gthree_line_material_parent_class)->finalize (object);
}

static void
set_property (GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeLineMaterial *self = GTHREE_LINE_MATERIAL (object);
  switch (prop_id)
    {
    case PROP_RESOLUTION:
      gthree_line_material_set_resolution (self, g_value_get_boxed (value));
      break;
    case PROP_COLOR:
      gthree_line_material_set_color (self, g_value_get_boxed (value));
      break;
    case PROP_LINE_WIDTH:
      gthree_line_material_set_line_width (self, g_value_get_float (value));
      break;
    case PROP_WORLD_UNITS:
      gthree_line_material_set_world_units (self, g_value_get_boolean (value));
      break;
    case PROP_DASHED:
      gthree_line_material_set_dashed (self, g_value_get_boolean (value));
      break;
    case PROP_DASH_SCALE:
      gthree_line_material_set_dash_scale (self, g_value_get_float (value));
      break;
    case PROP_DASH_SIZE:
      gthree_line_material_set_dash_size (self, g_value_get_float (value));
      break;
    case PROP_GAP_SIZE:
      gthree_line_material_set_gap_size (self, g_value_get_float (value));
      break;
    case PROP_DASH_OFFSET:
      gthree_line_material_set_dash_offset (self, g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
get_property (GObject *object, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeLineMaterialPrivate *priv =
      gthree_line_material_get_instance_private (GTHREE_LINE_MATERIAL (object));
  switch (prop_id)
    {
    case PROP_RESOLUTION:
      g_value_set_boxed (value, &priv->resolution);
      break;
    case PROP_COLOR:
      g_value_set_boxed (value, &priv->color);
      break;
    case PROP_LINE_WIDTH:
      g_value_set_float (value, priv->line_width);
      break;
    case PROP_WORLD_UNITS:
      g_value_set_boolean (value, priv->world_units);
      break;
    case PROP_DASHED:
      g_value_set_boolean (value, priv->dashed);
      break;
    case PROP_DASH_SCALE:
      g_value_set_float (value, priv->dash_scale);
      break;
    case PROP_DASH_SIZE:
      g_value_set_float (value, priv->dash_size);
      break;
    case PROP_GAP_SIZE:
      g_value_set_float (value, priv->gap_size);
      break;
    case PROP_DASH_OFFSET:
      g_value_set_float (value, priv->dash_offset);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_line_material_class_init (GthreeLineMaterialClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);
  object_class->finalize = finalize;
  object_class->set_property = set_property;
  object_class->get_property = get_property;
  material_class->get_shader = get_shader;
  material_class->set_uniforms = set_uniforms;
  material_class->load_default_attribute = load_default_attribute;
  obj_props[PROP_RESOLUTION] =
      g_param_spec_boxed ("resolution", "Resolution", "Viewport dimensions", GRAPHENE_TYPE_VEC2,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_COLOR] =
      g_param_spec_boxed ("color", "Color", "Linear RGB color", GRAPHENE_TYPE_VEC3,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_LINE_WIDTH] =
      g_param_spec_float ("line-width", "line-width", "line-width", 0, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_WORLD_UNITS] =
      g_param_spec_boolean ("world-units", "world-units", "world-units", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DASHED] =
      g_param_spec_boolean ("dashed", "dashed", "dashed", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DASH_SCALE] =
      g_param_spec_float ("dash-scale", "dash-scale", "dash-scale", 0, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DASH_SIZE] =
      g_param_spec_float ("dash-size", "dash-size", "dash-size", 0, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_GAP_SIZE] =
      g_param_spec_float ("gap-size", "gap-size", "gap-size", 0, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DASH_OFFSET] =
      g_param_spec_float ("dash-offset", "dash-offset", "dash-offset", -G_MAXFLOAT, G_MAXFLOAT, 0,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (object_class, N_PROPS, obj_props);
}

static void
gthree_line_material_init (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  gthree_material_set_force_single_pass (GTHREE_MATERIAL (self), TRUE);
  priv->shader = gthree_clone_shader_from_library ("wideline");
  graphene_vec3_init (&priv->color, 1, 1, 1);
  graphene_vec2_init (&priv->resolution, 0, 0);
  priv->line_width = 1;
  priv->dash_scale = 1;
  priv->dash_size = 1;
  priv->gap_size = 1;
  priv->dash_offset = 0;
}

/**
 * gthree_line_material_new:
 *
 * Returns: (transfer full): wide-line material with one-pixel width
 */
GthreeLineMaterial *
gthree_line_material_new (void)
{
  return g_object_new (GTHREE_TYPE_LINE_MATERIAL, NULL);
}

const graphene_vec3_t *
gthree_line_material_get_color (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return &priv->color;
}

void
gthree_line_material_set_color (GthreeLineMaterial *self, const graphene_vec3_t *color)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (color != NULL);
  if (graphene_vec3_equal (&priv->color, color))
    return;
  priv->color = *color;
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_COLOR]);
}

/**
 * gthree_line_material_get_resolution:
 * @self: a wide-line material
 *
 * Returns: (transfer none): viewport dimensions updated by rendering
 */
const graphene_vec2_t *
gthree_line_material_get_resolution (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return &priv->resolution;
}

float
gthree_line_material_get_line_width (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->line_width;
}

void
gthree_line_material_set_line_width (GthreeLineMaterial *self, float value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (isfinite (value) && value >= 0);
  if (priv->line_width == value)
    return;
  priv->line_width = value;
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_LINE_WIDTH]);
}

gboolean
gthree_line_material_get_world_units (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->world_units;
}

void
gthree_line_material_set_world_units (GthreeLineMaterial *self, gboolean value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  value = !!value;
  if (priv->world_units == value)
    return;
  priv->world_units = value;
  if (value)
    gthree_shader_set_define (priv->shader, "WORLD_UNITS", "");
  else
    gthree_shader_remove_define (priv->shader, "WORLD_UNITS");
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_WORLD_UNITS]);
}

gboolean
gthree_line_material_get_dashed (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->dashed;
}

void
gthree_line_material_set_dashed (GthreeLineMaterial *self, gboolean value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  value = !!value;
  if (priv->dashed == value)
    return;
  priv->dashed = value;
  if (value)
    gthree_shader_set_define (priv->shader, "USE_DASH", "");
  else
    gthree_shader_remove_define (priv->shader, "USE_DASH");
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_DASHED]);
}

float
gthree_line_material_get_dash_scale (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->dash_scale;
}

void
gthree_line_material_set_dash_scale (GthreeLineMaterial *self, float value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (isfinite (value) && value >= 0);
  if (priv->dash_scale == value)
    return;
  priv->dash_scale = value;
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_DASH_SCALE]);
}

float
gthree_line_material_get_dash_size (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->dash_size;
}

void
gthree_line_material_set_dash_size (GthreeLineMaterial *self, float value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (isfinite (value) && value >= 0);
  if (priv->dash_size == value)
    return;
  priv->dash_size = value;
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_DASH_SIZE]);
}

float
gthree_line_material_get_gap_size (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->gap_size;
}

void
gthree_line_material_set_gap_size (GthreeLineMaterial *self, float value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (isfinite (value) && value >= 0);
  if (priv->gap_size == value)
    return;
  priv->gap_size = value;
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_GAP_SIZE]);
}

float
gthree_line_material_get_dash_offset (GthreeLineMaterial *self)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  return priv->dash_offset;
}

void
gthree_line_material_set_dash_offset (GthreeLineMaterial *self, float value)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (isfinite (value));
  if (priv->dash_offset == value)
    return;
  priv->dash_offset = value;
  gthree_material_set_needs_update (GTHREE_MATERIAL (self));
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_DASH_OFFSET]);
}

void
gthree_line_material_set_resolution (GthreeLineMaterial *self, const graphene_vec2_t *resolution)
{
  GthreeLineMaterialPrivate *priv = gthree_line_material_get_instance_private (self);
  g_return_if_fail (resolution != NULL);
  if (graphene_vec2_equal (&priv->resolution, resolution))
    return;
  priv->resolution = *resolution;
  g_object_notify_by_pspec (G_OBJECT (self), obj_props[PROP_RESOLUTION]);
}

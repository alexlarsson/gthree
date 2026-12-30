#include <math.h>
#include <graphene-gobject.h>
#include <epoxy/gl.h>

#include "gthreematerial.h"
#include "gthreelinebasicmaterial.h"
#include "gthreemeshmaterial.h"
#include "gthreepointsmaterial.h"
#include "gthreematerialaccessorsprivate.h"
#include "gthreeprivate.h"
#include "gthreetypebuiltins.h"

/**
 * GthreeMaterial:
 *
 * Base class for the properties shared by materials, including blending, depth testing, face
 * selection and clipping. Share a material to apply changes to several objects, or use
 * gthree_material_clone() for an independently configurable instance.
 */

typedef struct {
  gboolean clip_shadows;
  GthreeShadowSide shadow_side;
  gboolean allow_override;
  gboolean force_single_pass;
  float blend_alpha;
  graphene_vec3_t blend_color;
  GthreeBlendFactor blend_dst_alpha;
  GthreeBlendFactor blend_src_alpha;
  GthreeBlendEquation blend_equation_alpha;
  GthreeStencilOp stencil_z_pass;
  GthreeStencilOp stencil_z_fail;
  GthreeStencilOp stencil_fail;
  guint stencil_func_mask;
  int stencil_ref;
  GthreeCompareFunc stencil_func;
  guint stencil_write_mask;
  gboolean stencil_write;
  GthreeCompareFunc depth_func;
  gboolean color_write;
  char *name;

  gboolean transparent;
  float opacity;
  gboolean visible;
  GthreeBlendMode blend_mode;
  guint blend_equation;
  guint blend_src_factor;
  guint blend_dst_factor;
  gboolean polygon_offset;
  float polygon_offset_factor;
  float polygon_offset_units;
  gboolean depth_test;
  gboolean depth_write;
  float alpha_test;
  GthreeSide side;
  gboolean vertex_colors;
  gboolean fog;
  gboolean dithering;
  GthreePrecision precision;
  gboolean premultiplied_alpha;
  gboolean tone_mapped;
  gboolean alpha_hash;
  gboolean alpha_to_coverage;

  GthreeShader *shader;
  guint64 version;

  GArray *clipping_planes;
  gboolean clip_intersection;

} GthreeMaterialPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMaterial, gthree_material, G_TYPE_OBJECT);

enum {
  PROP_0,

  PROP_TRANSPARENT,
  PROP_OPACITY,
  PROP_VERTEX_COLORS,
  PROP_SIDE,
  PROP_ALPHA_TEST,
  PROP_CLIP_INTERSECTION,
  PROP_FOG,
  PROP_ALPHA_HASH,
  PROP_ALPHA_TO_COVERAGE,
  PROP_DITHERING,
  PROP_PRECISION,
  PROP_PREMULTIPLIED_ALPHA,
  PROP_TONE_MAPPED,

  PROP_COLOR_WRITE,
  PROP_DEPTH_FUNC,
  PROP_STENCIL_WRITE,
  PROP_STENCIL_WRITE_MASK,
  PROP_STENCIL_FUNC,
  PROP_STENCIL_REF,
  PROP_STENCIL_FUNC_MASK,
  PROP_STENCIL_FAIL,
  PROP_STENCIL_Z_FAIL,
  PROP_STENCIL_Z_PASS,
  PROP_BLEND_EQUATION_ALPHA,
  PROP_BLEND_SRC_ALPHA,
  PROP_BLEND_DST_ALPHA,
  PROP_BLEND_COLOR,
  PROP_BLEND_ALPHA,
  PROP_FORCE_SINGLE_PASS,
  PROP_ALLOW_OVERRIDE,
  PROP_SHADOW_SIDE,
  PROP_CLIP_SHADOWS,
  PROP_NAME,
  PROP_VISIBLE,
  PROP_DEPTH_TEST,
  PROP_DEPTH_WRITE,
  PROP_BLEND_MODE,
  PROP_BLEND_EQUATION,
  PROP_BLEND_SRC,
  PROP_BLEND_DST,
  PROP_POLYGON_OFFSET,
  PROP_POLYGON_OFFSET_FACTOR,
  PROP_POLYGON_OFFSET_UNITS,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

/**
 * gthree_material_clone:
 * @material: a material
 *
 * Creates a material of the same type and copies its settings and local clipping planes.
 * Resource-valued properties such as textures are shared. A #GthreeShader held in a property
 * is cloned so its uniforms can be edited separately.
 *
 * Returns: (transfer full): an independent material that shares resources with @material
 */
GthreeMaterial *
gthree_material_clone (GthreeMaterial *material)
{
  guint num_properties, n_values = 0;
  g_autofree GParamSpec **props =
      g_object_class_list_properties (G_OBJECT_GET_CLASS (material), &num_properties);
  g_autofree const char **names = g_new (const char *, num_properties);
  g_autofree GValue *values = g_new0 (GValue, num_properties);

  for (guint i = 0; i < num_properties; i++)
    {
      GParamSpec *prop = props[i];
      if ((prop->flags & (G_PARAM_READWRITE | GTHREE_PARAM_ALIAS)) != G_PARAM_READWRITE)
        continue;

      GValue *value = &values[n_values];
      names[n_values++] = g_param_spec_get_name (prop);
      g_value_init (value, G_PARAM_SPEC_VALUE_TYPE (prop));
      g_object_get_property (G_OBJECT (material), g_param_spec_get_name (prop), value);
      if (G_VALUE_HOLDS (value, GTHREE_TYPE_SHADER) && g_value_get_object (value))
        g_value_take_object (value, gthree_shader_clone (g_value_get_object (value)));
    }

  GthreeMaterial *clone = GTHREE_MATERIAL (
      g_object_new_with_properties (G_OBJECT_TYPE (material), n_values, names, values));
  for (guint i = 0; i < n_values; i++)
    g_value_unset (&values[i]);
  GTHREE_MATERIAL_GET_CLASS (material)->copy (clone, material);
  return clone;
}

static void
gthree_material_real_copy (GthreeMaterial *clone, GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  for (guint i = 0; i < priv->clipping_planes->len; i++)
    gthree_material_set_clipping_plane (
        clone, -1, &g_array_index (priv->clipping_planes, graphene_plane_t, i));
}

gboolean
gthree_material_uses_skinning (GthreeMaterial *material)
{
  if (GTHREE_IS_MESH_MATERIAL (material))
    return gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material));
  return GTHREE_IS_LINE_BASIC_MATERIAL (material) || GTHREE_IS_POINTS_MATERIAL (material);
}

gboolean
gthree_material_uses_morph_targets (GthreeMaterial *material)
{
  if (GTHREE_IS_MESH_MATERIAL (material))
    return gthree_mesh_material_get_morph_targets (GTHREE_MESH_MATERIAL (material));
  return GTHREE_IS_LINE_BASIC_MATERIAL (material) || GTHREE_IS_POINTS_MATERIAL (material);
}

static void
gthree_material_init (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  priv->shadow_side = GTHREE_SHADOW_SIDE_AUTO;
  priv->allow_override = TRUE;
  priv->blend_dst_alpha = GTHREE_BLEND_FACTOR_INHERIT;
  priv->blend_src_alpha = GTHREE_BLEND_FACTOR_INHERIT;
  priv->blend_equation_alpha = GTHREE_BLEND_EQUATION_INHERIT;
  priv->stencil_z_pass = GTHREE_STENCIL_KEEP;
  priv->stencil_z_fail = GTHREE_STENCIL_KEEP;
  priv->stencil_fail = GTHREE_STENCIL_KEEP;
  priv->stencil_func_mask = 0xff;
  priv->stencil_func = GTHREE_COMPARE_ALWAYS;
  priv->stencil_write_mask = 0xff;
  priv->depth_func = GTHREE_COMPARE_LEQUAL;
  priv->color_write = TRUE;

  priv->version = 1;
  priv->visible = TRUE;
  priv->transparent = FALSE;
  priv->opacity = 1.0;
  priv->blend_mode = GTHREE_BLEND_NORMAL;
  priv->blend_equation = GL_FUNC_ADD;
  priv->blend_src_factor = GL_SRC_ALPHA;
  priv->blend_dst_factor = GL_ONE_MINUS_SRC_ALPHA;
  priv->depth_test = TRUE;
  priv->depth_write = TRUE;
  priv->vertex_colors = FALSE;
  priv->fog = TRUE;
  priv->precision = GTHREE_PRECISION_HIGH;
  priv->tone_mapped = TRUE;

  priv->polygon_offset = FALSE;
  priv->polygon_offset_factor = 0;
  priv->polygon_offset_units = 0;
  priv->alpha_test = 0;
  priv->side = GTHREE_SIDE_FRONT;
  priv->clip_intersection = FALSE;
  priv->clipping_planes = g_array_new (FALSE, TRUE, sizeof (graphene_plane_t));
}

static void
gthree_material_finalize (GObject *obj)
{
  GthreeMaterial *material = GTHREE_MATERIAL (obj);
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  g_free (priv->name);
  g_clear_object (&priv->shader);
  g_array_free (priv->clipping_planes, TRUE);

  G_OBJECT_CLASS (gthree_material_parent_class)->finalize (obj);
}

static void
gthree_material_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeMaterial *material = GTHREE_MATERIAL (obj);

  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  switch (prop_id)
    {
    case PROP_NAME:
      gthree_material_set_name (material, g_value_get_string (value));
      break;
    case PROP_VISIBLE:
      gthree_material_set_is_visible (material, g_value_get_boolean (value));
      break;
    case PROP_DEPTH_TEST:
      gthree_material_set_depth_test (material, g_value_get_boolean (value));
      break;
    case PROP_DEPTH_WRITE:
      gthree_material_set_depth_write (material, g_value_get_boolean (value));
      break;
    case PROP_BLEND_MODE:
      gthree_material_set_blend_mode (material, g_value_get_enum (value), priv->blend_equation,
                                      priv->blend_src_factor, priv->blend_dst_factor);
      break;
    case PROP_BLEND_EQUATION:
      gthree_material_set_blend_mode (material, priv->blend_mode, g_value_get_uint (value),
                                      priv->blend_src_factor, priv->blend_dst_factor);
      break;
    case PROP_BLEND_SRC:
      gthree_material_set_blend_mode (material, priv->blend_mode, priv->blend_equation,
                                      g_value_get_uint (value), priv->blend_dst_factor);
      break;
    case PROP_BLEND_DST:
      gthree_material_set_blend_mode (material, priv->blend_mode, priv->blend_equation,
                                      priv->blend_src_factor, g_value_get_uint (value));
      break;
    case PROP_POLYGON_OFFSET:
      gthree_material_set_polygon_offset (material, g_value_get_boolean (value),
                                          priv->polygon_offset_factor, priv->polygon_offset_units);
      break;
    case PROP_POLYGON_OFFSET_FACTOR:
      gthree_material_set_polygon_offset (material, priv->polygon_offset, g_value_get_float (value),
                                          priv->polygon_offset_units);
      break;
    case PROP_POLYGON_OFFSET_UNITS:
      gthree_material_set_polygon_offset (material, priv->polygon_offset,
                                          priv->polygon_offset_factor, g_value_get_float (value));
      break;
    case PROP_COLOR_WRITE:
      gthree_material_set_color_write (material, g_value_get_boolean (value));
      break;
    case PROP_DEPTH_FUNC:
      gthree_material_set_depth_func (material, g_value_get_enum (value));
      break;
    case PROP_STENCIL_WRITE:
      gthree_material_set_stencil_write (material, g_value_get_boolean (value));
      break;
    case PROP_STENCIL_WRITE_MASK:
      gthree_material_set_stencil_write_mask (material, g_value_get_uint (value));
      break;
    case PROP_STENCIL_FUNC:
      gthree_material_set_stencil_func (material, g_value_get_enum (value));
      break;
    case PROP_STENCIL_REF:
      gthree_material_set_stencil_ref (material, g_value_get_int (value));
      break;
    case PROP_STENCIL_FUNC_MASK:
      gthree_material_set_stencil_func_mask (material, g_value_get_uint (value));
      break;
    case PROP_STENCIL_FAIL:
      gthree_material_set_stencil_fail (material, g_value_get_enum (value));
      break;
    case PROP_STENCIL_Z_FAIL:
      gthree_material_set_stencil_z_fail (material, g_value_get_enum (value));
      break;
    case PROP_STENCIL_Z_PASS:
      gthree_material_set_stencil_z_pass (material, g_value_get_enum (value));
      break;
    case PROP_BLEND_EQUATION_ALPHA:
      gthree_material_set_blend_equation_alpha (material, g_value_get_enum (value));
      break;
    case PROP_BLEND_SRC_ALPHA:
      gthree_material_set_blend_src_alpha (material, g_value_get_enum (value));
      break;
    case PROP_BLEND_DST_ALPHA:
      gthree_material_set_blend_dst_alpha (material, g_value_get_enum (value));
      break;
    case PROP_BLEND_COLOR:
      gthree_material_set_blend_color (material, g_value_get_boxed (value));
      break;
    case PROP_BLEND_ALPHA:
      gthree_material_set_blend_alpha (material, g_value_get_float (value));
      break;
    case PROP_FORCE_SINGLE_PASS:
      gthree_material_set_force_single_pass (material, g_value_get_boolean (value));
      break;
    case PROP_ALLOW_OVERRIDE:
      gthree_material_set_allow_override (material, g_value_get_boolean (value));
      break;
    case PROP_SHADOW_SIDE:
      gthree_material_set_shadow_side (material, g_value_get_enum (value));
      break;
    case PROP_CLIP_SHADOWS:
      gthree_material_set_clip_shadows (material, g_value_get_boolean (value));
      break;
    case PROP_ALPHA_TEST:
      gthree_material_set_alpha_test (material, g_value_get_float (value));
      break;

    case PROP_SIDE:
      gthree_material_set_side (material, g_value_get_enum (value));
      break;

    case PROP_VERTEX_COLORS:
      gthree_material_set_vertex_colors (material, g_value_get_boolean (value));
      break;

    case PROP_TONE_MAPPED:
      gthree_material_set_tone_mapped (material, g_value_get_boolean (value));
      break;

    case PROP_FOG:
      gthree_material_set_fog (material, g_value_get_boolean (value));
      break;

    case PROP_TRANSPARENT:
      gthree_material_set_is_transparent (material, g_value_get_boolean (value));
      break;

    case PROP_OPACITY:
      gthree_material_set_opacity (material, g_value_get_float (value));
      break;

    case PROP_CLIP_INTERSECTION:
      gthree_material_set_clip_intersection (material, g_value_get_boolean (value));
      break;

    case PROP_ALPHA_TO_COVERAGE:
      gthree_material_set_alpha_to_coverage (material, g_value_get_boolean (value));
      break;

    case PROP_DITHERING:
      gthree_material_set_dithering (material, g_value_get_boolean (value));
      break;
    case PROP_PRECISION:
      gthree_material_set_precision (material, g_value_get_enum (value));
      break;
    case PROP_PREMULTIPLIED_ALPHA:
      gthree_material_set_premultiplied_alpha (material, g_value_get_boolean (value));
      break;
    case PROP_ALPHA_HASH:
      gthree_material_set_alpha_hash (material, g_value_get_boolean (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_material_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeMaterial *material = GTHREE_MATERIAL (obj);
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  switch (prop_id)
    {
    case PROP_NAME:
      g_value_set_string (value, priv->name);
      break;
    case PROP_VISIBLE:
      g_value_set_boolean (value, priv->visible);
      break;
    case PROP_DEPTH_TEST:
      g_value_set_boolean (value, priv->depth_test);
      break;
    case PROP_DEPTH_WRITE:
      g_value_set_boolean (value, priv->depth_write);
      break;
    case PROP_BLEND_MODE:
      g_value_set_enum (value, priv->blend_mode);
      break;
    case PROP_BLEND_EQUATION:
      g_value_set_uint (value, priv->blend_equation);
      break;
    case PROP_BLEND_SRC:
      g_value_set_uint (value, priv->blend_src_factor);
      break;
    case PROP_BLEND_DST:
      g_value_set_uint (value, priv->blend_dst_factor);
      break;
    case PROP_POLYGON_OFFSET:
      g_value_set_boolean (value, priv->polygon_offset);
      break;
    case PROP_POLYGON_OFFSET_FACTOR:
      g_value_set_float (value, priv->polygon_offset_factor);
      break;
    case PROP_POLYGON_OFFSET_UNITS:
      g_value_set_float (value, priv->polygon_offset_units);
      break;
    case PROP_COLOR_WRITE:
      g_value_set_boolean (value, gthree_material_get_color_write (material));
      break;
    case PROP_DEPTH_FUNC:
      g_value_set_enum (value, gthree_material_get_depth_func (material));
      break;
    case PROP_STENCIL_WRITE:
      g_value_set_boolean (value, gthree_material_get_stencil_write (material));
      break;
    case PROP_STENCIL_WRITE_MASK:
      g_value_set_uint (value, gthree_material_get_stencil_write_mask (material));
      break;
    case PROP_STENCIL_FUNC:
      g_value_set_enum (value, gthree_material_get_stencil_func (material));
      break;
    case PROP_STENCIL_REF:
      g_value_set_int (value, gthree_material_get_stencil_ref (material));
      break;
    case PROP_STENCIL_FUNC_MASK:
      g_value_set_uint (value, gthree_material_get_stencil_func_mask (material));
      break;
    case PROP_STENCIL_FAIL:
      g_value_set_enum (value, gthree_material_get_stencil_fail (material));
      break;
    case PROP_STENCIL_Z_FAIL:
      g_value_set_enum (value, gthree_material_get_stencil_z_fail (material));
      break;
    case PROP_STENCIL_Z_PASS:
      g_value_set_enum (value, gthree_material_get_stencil_z_pass (material));
      break;
    case PROP_BLEND_EQUATION_ALPHA:
      g_value_set_enum (value, gthree_material_get_blend_equation_alpha (material));
      break;
    case PROP_BLEND_SRC_ALPHA:
      g_value_set_enum (value, gthree_material_get_blend_src_alpha (material));
      break;
    case PROP_BLEND_DST_ALPHA:
      g_value_set_enum (value, gthree_material_get_blend_dst_alpha (material));
      break;
    case PROP_BLEND_COLOR:
      g_value_set_boxed (value, gthree_material_get_blend_color (material));
      break;
    case PROP_BLEND_ALPHA:
      g_value_set_float (value, gthree_material_get_blend_alpha (material));
      break;
    case PROP_FORCE_SINGLE_PASS:
      g_value_set_boolean (value, gthree_material_get_force_single_pass (material));
      break;
    case PROP_ALLOW_OVERRIDE:
      g_value_set_boolean (value, gthree_material_get_allow_override (material));
      break;
    case PROP_SHADOW_SIDE:
      g_value_set_enum (value, gthree_material_get_shadow_side (material));
      break;
    case PROP_CLIP_SHADOWS:
      g_value_set_boolean (value, gthree_material_get_clip_shadows (material));
      break;
    case PROP_ALPHA_TEST:
      g_value_set_float (value, priv->alpha_test);
      break;

    case PROP_SIDE:
      g_value_set_enum (value, priv->side);
      break;

    case PROP_VERTEX_COLORS:
      g_value_set_boolean (value, priv->vertex_colors);
      break;

    case PROP_TONE_MAPPED:
      g_value_set_boolean (value, priv->tone_mapped);
      break;

    case PROP_FOG:
      g_value_set_boolean (value, priv->fog);
      break;

    case PROP_TRANSPARENT:
      g_value_set_boolean (value, priv->transparent);
      break;

    case PROP_OPACITY:
      g_value_set_float (value, priv->opacity);
      break;

    case PROP_CLIP_INTERSECTION:
      g_value_set_boolean (value, priv->clip_intersection);
      break;

    case PROP_ALPHA_TO_COVERAGE:
      g_value_set_boolean (value, priv->alpha_to_coverage);
      break;

    case PROP_DITHERING:
      g_value_set_boolean (value, priv->dithering);
      break;
    case PROP_PRECISION:
      g_value_set_enum (value, priv->precision);
      break;
    case PROP_PREMULTIPLIED_ALPHA:
      g_value_set_boolean (value, priv->premultiplied_alpha);
      break;
    case PROP_ALPHA_HASH:
      g_value_set_boolean (value, priv->alpha_hash);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

void
gthree_material_set_params (GthreeMaterial *material, GthreeProgramParameters *params)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  return class->set_params (material, params);
}

static void
gthree_material_real_set_params (GthreeMaterial *material, GthreeProgramParameters *params)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  params->alpha_test = priv->alpha_test > 0;
  params->dithering = priv->dithering;
  params->precision = priv->precision;
  params->premultiplied_alpha = priv->premultiplied_alpha;
  params->alpha_hash = priv->alpha_hash;
  params->alpha_to_coverage = priv->alpha_to_coverage;
  params->vertex_colors = priv->vertex_colors;
}

void
gthree_material_set_uniforms (GthreeMaterial *material,
                              GthreeUniforms *uniforms,
                              GthreeCamera *camera,
                              GthreeRenderer *renderer)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  return class->set_uniforms (material, uniforms, camera, renderer);
}

static void
gthree_material_real_set_uniforms (GthreeMaterial *material,
                                   GthreeUniforms *uniforms,
                                   GthreeCamera *camera,
                                   GthreeRenderer *renderer)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  if (class->apply_common_uniforms)
    {
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (opacity), priv->opacity);
      if (priv->alpha_test > 0)
        gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (alphaTest), priv->alpha_test);
    }
}

gboolean
gthree_material_needs_camera_pos (GthreeMaterial *material)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  if (class->needs_camera_pos)
    return class->needs_camera_pos (material);

  return FALSE;
}

gboolean
gthree_material_needs_view_matrix (GthreeMaterial *material)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  if (class->needs_view_matrix)
    return class->needs_view_matrix (material);

  return FALSE;
}

gboolean
gthree_material_needs_lights (GthreeMaterial *material)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  if (class->needs_lights)
    return class->needs_lights (material);

  return FALSE;
}

static void
gthree_material_class_init (GthreeMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

  gobject_class->set_property = gthree_material_set_property;
  gobject_class->get_property = gthree_material_get_property;
  gobject_class->finalize = gthree_material_finalize;

  klass->copy = gthree_material_real_copy;
  klass->apply_common_uniforms = TRUE;
  klass->set_params = gthree_material_real_set_params;
  klass->set_uniforms = gthree_material_real_set_uniforms;

  obj_props[PROP_NAME] =
      g_param_spec_string ("name", NULL, NULL, NULL,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_VISIBLE] =
      g_param_spec_boolean ("visible", NULL, NULL, TRUE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DEPTH_TEST] =
      g_param_spec_boolean ("depth-test", NULL, NULL, TRUE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DEPTH_WRITE] =
      g_param_spec_boolean ("depth-write", NULL, NULL, TRUE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_MODE] =
      g_param_spec_enum ("blend-mode", NULL, NULL, GTHREE_TYPE_BLEND_MODE, GTHREE_BLEND_NORMAL,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_EQUATION] =
      g_param_spec_uint ("blend-equation", NULL, NULL, 0, G_MAXUINT, GL_FUNC_ADD,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_SRC] =
      g_param_spec_uint ("blend-src", NULL, NULL, 0, G_MAXUINT, GL_SRC_ALPHA,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_DST] =
      g_param_spec_uint ("blend-dst", NULL, NULL, 0, G_MAXUINT, GL_ONE_MINUS_SRC_ALPHA,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_POLYGON_OFFSET] =
      g_param_spec_boolean ("polygon-offset", NULL, NULL, FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_POLYGON_OFFSET_FACTOR] =
      g_param_spec_float ("polygon-offset-factor", NULL, NULL, -G_MAXFLOAT, G_MAXFLOAT, 0,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_POLYGON_OFFSET_UNITS] =
      g_param_spec_float ("polygon-offset-units", NULL, NULL, -G_MAXFLOAT, G_MAXFLOAT, 0,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_COLOR_WRITE] =
      g_param_spec_boolean ("color-write", "color-write", "color-write", TRUE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DEPTH_FUNC] = g_param_spec_enum (
      "depth-func", "depth-func", "depth-func", GTHREE_TYPE_COMPARE_FUNC, GTHREE_COMPARE_LEQUAL,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_WRITE] =
      g_param_spec_boolean ("stencil-write", "stencil-write", "stencil-write", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_WRITE_MASK] = g_param_spec_uint (
      "stencil-write-mask", "stencil-write-mask", "stencil-write-mask", 0, G_MAXUINT, 0xff,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_FUNC] = g_param_spec_enum (
      "stencil-func", "stencil-func", "stencil-func", GTHREE_TYPE_COMPARE_FUNC,
      GTHREE_COMPARE_ALWAYS, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_REF] =
      g_param_spec_int ("stencil-ref", "stencil-ref", "stencil-ref", G_MININT, G_MAXINT, 0,
                        G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_FUNC_MASK] = g_param_spec_uint (
      "stencil-func-mask", "stencil-func-mask", "stencil-func-mask", 0, G_MAXUINT, 0xff,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_FAIL] = g_param_spec_enum (
      "stencil-fail", "stencil-fail", "stencil-fail", GTHREE_TYPE_STENCIL_OP, GTHREE_STENCIL_KEEP,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_Z_FAIL] = g_param_spec_enum (
      "stencil-z-fail", "stencil-z-fail", "stencil-z-fail", GTHREE_TYPE_STENCIL_OP,
      GTHREE_STENCIL_KEEP, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_STENCIL_Z_PASS] = g_param_spec_enum (
      "stencil-z-pass", "stencil-z-pass", "stencil-z-pass", GTHREE_TYPE_STENCIL_OP,
      GTHREE_STENCIL_KEEP, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_EQUATION_ALPHA] =
      g_param_spec_enum ("blend-equation-alpha", "blend-equation-alpha", "blend-equation-alpha",
                         GTHREE_TYPE_BLEND_EQUATION, GTHREE_BLEND_EQUATION_INHERIT,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_SRC_ALPHA] =
      g_param_spec_enum ("blend-src-alpha", "blend-src-alpha", "blend-src-alpha",
                         GTHREE_TYPE_BLEND_FACTOR, GTHREE_BLEND_FACTOR_INHERIT,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_DST_ALPHA] =
      g_param_spec_enum ("blend-dst-alpha", "blend-dst-alpha", "blend-dst-alpha",
                         GTHREE_TYPE_BLEND_FACTOR, GTHREE_BLEND_FACTOR_INHERIT,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_COLOR] =
      g_param_spec_boxed ("blend-color", "blend-color", "blend-color", GRAPHENE_TYPE_VEC3,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BLEND_ALPHA] =
      g_param_spec_float ("blend-alpha", "blend-alpha", "blend-alpha", 0, 1, 0,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_FORCE_SINGLE_PASS] =
      g_param_spec_boolean ("force-single-pass", "force-single-pass", "force-single-pass", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALLOW_OVERRIDE] =
      g_param_spec_boolean ("allow-override", "allow-override", "allow-override", TRUE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SHADOW_SIDE] = g_param_spec_enum (
      "shadow-side", "shadow-side", "shadow-side", GTHREE_TYPE_SHADOW_SIDE, GTHREE_SHADOW_SIDE_AUTO,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLIP_SHADOWS] =
      g_param_spec_boolean ("clip-shadows", "clip-shadows", "clip-shadows", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_TRANSPARENT] =
      g_param_spec_boolean ("transparent", "Transparent", "Transparent", FALSE,
                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_OPACITY] = g_param_spec_float ("opacity", "Opacity", "Opacity", 0.f, 1.f, 1.0f,
                                                G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_VERTEX_COLORS] =
      g_param_spec_boolean ("vertex-colors", "Vertex Colors", "Vertex Colors", FALSE,
                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_FOG] = g_param_spec_boolean ("fog", "Affected by fog", "Affected by fog", TRUE,
                                              G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SIDE] =
      g_param_spec_enum ("side", "Side", "Side", GTHREE_TYPE_SIDE, GTHREE_SIDE_FRONT,
                         G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALPHA_TEST] =
      g_param_spec_float ("alpha-test", "Alpha test", "Alpha test", -G_MAXFLOAT, G_MAXFLOAT, 0.0f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLIP_INTERSECTION] =
      g_param_spec_boolean ("clip-intersection", "Clip Intersection", "Clip Intersection", FALSE,
                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DITHERING] =
      g_param_spec_boolean ("dithering", "Dithering", "Dithering", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_PRECISION] = g_param_spec_enum (
      "precision", "Precision", "Precision", GTHREE_TYPE_PRECISION, GTHREE_PRECISION_HIGH,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_PREMULTIPLIED_ALPHA] = g_param_spec_boolean (
      "premultiplied-alpha", "Premultiplied alpha", "Premultiplied alpha", FALSE,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALPHA_HASH] = g_param_spec_boolean (
      "alpha-hash", "Alpha Hash", "Alpha Hash", FALSE, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_TONE_MAPPED] = g_param_spec_boolean (
      "tone-mapped", "Tone Mapped", "Apply renderer tone mapping when rendering to the screen",
      TRUE, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_ALPHA_TO_COVERAGE] = g_param_spec_boolean (
      "alpha-to-coverage", "Alpha to coverage", "Smooth edges using MSAA coverage", FALSE,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

const char *
gthree_material_get_name (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->name;
}

void
gthree_material_set_name (GthreeMaterial *material, const char *name)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (g_strcmp0 (priv->name, name) == 0)
    return;
  g_free (priv->name);
  priv->name = g_strdup (name);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_NAME]);
}

gboolean
gthree_material_get_is_visible (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->visible;
}

void
gthree_material_set_is_visible (GthreeMaterial *material, gboolean visible)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (priv->visible == !!visible)
    return;
  priv->visible = !!visible;
  gthree_material_set_needs_update (material);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_VISIBLE]);
}

float
gthree_material_get_opacity (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->opacity;
}

/**
 * gthree_material_set_opacity:
 * @material: a material
 * @opacity: the overall alpha from zero to one
 *
 * Scales the material's alpha. To blend with objects behind the surface, enable transparency
 * with gthree_material_set_is_transparent(). For cutout textures, set an alpha cutoff with
 * gthree_material_set_alpha_test().
 */
void
gthree_material_set_opacity (GthreeMaterial *material, float opacity)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  priv->opacity = opacity;
  gthree_material_set_needs_update (material);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_OPACITY]);
}

float
gthree_material_get_alpha_test (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->alpha_test;
}

/**
 * gthree_material_set_alpha_test:
 * @material: a material
 * @alpha_test: the alpha cutoff, with values at or below zero disabling the test
 *
 * Enables the alpha cutoff when it is positive. Fragments below the cutoff are discarded,
 * which makes cutout textures such as foliage render with holes. Enable alpha-to-coverage on
 * a multisampled target to smooth these edges.
 */
void
gthree_material_set_alpha_test (GthreeMaterial *material, float alpha_test)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  priv->alpha_test = alpha_test;
  gthree_material_set_needs_update (material);
}

gboolean
gthree_material_get_is_transparent (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->transparent;
}

/**
 * gthree_material_set_is_transparent:
 * @material: a material
 * @is_transparent: whether to draw through the transparent render path
 *
 * Enables transparent sorting and, with the normal blend mode, alpha blending. Use this for
 * translucent surfaces. For sharp holes in an otherwise opaque image, alpha testing can keep
 * the material in the opaque pass.
 */
void
gthree_material_set_is_transparent (GthreeMaterial *material, gboolean transparent)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  priv->transparent = !!transparent;

  gthree_material_set_needs_update (material);
}

GthreeBlendMode
gthree_material_get_blend_mode (GthreeMaterial *material,
                                guint *equation,
                                guint *src_factor,
                                guint *dst_factor)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (equation)
    *equation = priv->blend_equation;
  if (src_factor)
    *src_factor = priv->blend_src_factor;
  if (dst_factor)
    *dst_factor = priv->blend_dst_factor;

  return priv->blend_mode;
}

guint64
gthree_material_get_version (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->version;
}

void
gthree_material_set_needs_update (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  priv->version++;
}

void
gthree_material_set_blend_mode (GthreeMaterial *material,
                                GthreeBlendMode mode,
                                guint equation,
                                guint src_factor,
                                guint dst_factor)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  g_object_freeze_notify (G_OBJECT (material));
  if (priv->blend_mode != mode)
    {
      priv->blend_mode = mode;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_BLEND_MODE]);
    }
  if (priv->blend_equation != equation)
    {
      priv->blend_equation = equation;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_BLEND_EQUATION]);
    }
  if (priv->blend_src_factor != src_factor)
    {
      priv->blend_src_factor = src_factor;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_BLEND_SRC]);
    }
  if (priv->blend_dst_factor != dst_factor)
    {
      priv->blend_dst_factor = dst_factor;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_BLEND_DST]);
    }
  gthree_material_set_needs_update (material);
  g_object_thaw_notify (G_OBJECT (material));
}

gboolean
gthree_material_get_polygon_offset (GthreeMaterial *material, float *factor, float *units)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (factor)
    *factor = priv->polygon_offset_factor;

  if (units)
    *units = priv->polygon_offset_units;

  return priv->polygon_offset;
}

void
gthree_material_set_polygon_offset (GthreeMaterial *material,
                                    gboolean polygon_offset,
                                    float factor,
                                    float units)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  g_object_freeze_notify (G_OBJECT (material));
  if (priv->polygon_offset != !!polygon_offset)
    {
      priv->polygon_offset = !!polygon_offset;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_POLYGON_OFFSET]);
    }
  if (priv->polygon_offset_factor != factor)
    {
      priv->polygon_offset_factor = factor;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_POLYGON_OFFSET_FACTOR]);
    }
  if (priv->polygon_offset_units != units)
    {
      priv->polygon_offset_units = units;
      g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_POLYGON_OFFSET_UNITS]);
    }
  gthree_material_set_needs_update (material);
  g_object_thaw_notify (G_OBJECT (material));
}

gboolean
gthree_material_get_depth_test (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->depth_test;
}

/**
 * gthree_material_set_depth_test:
 * @material: a material
 * @depth_test: whether to compare fragment depth against the depth buffer
 *
 * Controls depth testing. With the test disabled, fragments can draw over nearer geometry
 * and the depth buffer is left alone.
 */
void
gthree_material_set_depth_test (GthreeMaterial *material, gboolean depth_test)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (priv->depth_test == !!depth_test)
    return;
  priv->depth_test = !!depth_test;
  gthree_material_set_needs_update (material);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_DEPTH_TEST]);
}

gboolean
gthree_material_get_depth_write (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->depth_write;
}

/**
 * gthree_material_set_depth_write:
 * @material: a material
 * @depth_write: whether to store the depth of fragments that pass testing
 *
 * Controls depth writes. Disabling writes can be useful for overlays and translucent
 * surfaces that should still be tested against existing depth.
 */
void
gthree_material_set_depth_write (GthreeMaterial *material, gboolean depth_write)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (priv->depth_write == !!depth_write)
    return;
  priv->depth_write = !!depth_write;
  gthree_material_set_needs_update (material);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_DEPTH_WRITE]);
}

GthreeSide
gthree_material_get_side (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->side;
}

/**
 * gthree_material_set_side:
 * @material: a material
 * @side: the orientation of faces to draw
 *
 * Chooses front faces, back faces or both for a surface. This also affects which faces can
 * be hit when raycasting against meshes.
 */
void
gthree_material_set_side (GthreeMaterial *material, GthreeSide side)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  priv->side = side;

  gthree_material_set_needs_update (material);
}

gboolean
gthree_material_get_fog (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->fog;
}

void
gthree_material_set_fog (GthreeMaterial *material, gboolean fog)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  fog = !!fog;
  if (priv->fog == fog)
    return;

  priv->fog = fog;
  gthree_material_set_needs_update (material);
}

void
gthree_material_set_vertex_colors (GthreeMaterial *material, gboolean vertex_colors)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  vertex_colors = !!vertex_colors;
  if (priv->vertex_colors == vertex_colors)
    return;

  priv->vertex_colors = vertex_colors;

  gthree_material_set_needs_update (material);

  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_VERTEX_COLORS]);
}

gboolean
gthree_material_get_vertex_colors (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return priv->vertex_colors;
}

/**
 * gthree_material_get_shader:
 *
 * Returns: (transfer none):
 */
GthreeShader *
gthree_material_get_shader (GthreeMaterial *material)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  if (priv->shader == NULL)
    {
      if (class->get_shader)
        priv->shader = class->get_shader (material);
      else
        priv->shader = gthree_clone_shader_from_library ("basic");
    }

  return priv->shader;
}

void
gthree_material_load_default_attribute (GthreeMaterial *material,
                                        int attribute_location,
                                        GQuark attribute)
{
  GthreeMaterialClass *class = GTHREE_MATERIAL_GET_CLASS (material);

  if (class->load_default_attribute)
    class->load_default_attribute (material, attribute_location, attribute);
}

/**
 * gthree_material_get_clipping_planes:
 *
 * Returns: (transfer none) (element-type graphene_plane_t):
 */
GArray *
gthree_material_get_clipping_planes (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->clipping_planes;
}

int
gthree_material_get_n_clipping_planes (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->clipping_planes->len;
}

const graphene_plane_t *
gthree_material_get_clipping_plane (GthreeMaterial *material, int index)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  return &g_array_index (priv->clipping_planes, graphene_plane_t, index);
}

int
gthree_material_set_clipping_plane (GthreeMaterial *material,
                                    int index,
                                    const graphene_plane_t *plane)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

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

  gthree_material_set_needs_update (material);

  /* Return the index we added/removed */
  return index;
}

gboolean
gthree_material_get_clip_intersection (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->clip_intersection;
}

/**
 * gthree_material_set_clip_intersection:
 * @material: a material
 * @clip_intersection: whether to combine local clipping planes by intersection
 *
 * By default a fragment is clipped when any local plane clips it. With intersection enabled,
 * the local planes clip a fragment only when they all clip it. Renderer-wide clipping planes
 * are handled separately.
 */
void
gthree_material_set_clip_intersection (GthreeMaterial *material, gboolean clip_intersection)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  priv->clip_intersection = clip_intersection;
  gthree_material_set_needs_update (material);
}

gboolean
gthree_material_get_alpha_hash (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->alpha_hash;
}

/**
 * gthree_material_set_alpha_hash:
 * @material: a material
 * @alpha_hash: whether to use hashed alpha testing
 *
 * Uses a varying threshold to discard fragments based on alpha. This approximates
 * transparency without requiring alpha blending or transparent sorting. The pattern can be
 * visible as noise.
 */
void
gthree_material_set_alpha_hash (GthreeMaterial *material, gboolean alpha_hash)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);

  alpha_hash = !!alpha_hash;
  if (priv->alpha_hash == alpha_hash)
    return;

  priv->alpha_hash = alpha_hash;
  gthree_material_set_needs_update (material);
}

/**
 * gthree_material_get_tone_mapped:
 * @material: a material
 *
 * Returns: whether renderer tone mapping is applied to screen rendering
 */
gboolean
gthree_material_get_tone_mapped (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->tone_mapped;
}

/**
 * gthree_material_set_tone_mapped:
 * @material: a material
 * @tone_mapped: whether to apply renderer tone mapping
 *
 * Enabled by default. Ordinary render targets always retain linear HDR values
 * regardless of this setting. Color-space output conversion is independent of
 * tone mapping, so disabling this does not disable screen sRGB encoding.
 */
void
gthree_material_set_tone_mapped (GthreeMaterial *material, gboolean tone_mapped)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  tone_mapped = !!tone_mapped;
  if (priv->tone_mapped == tone_mapped)
    return;
  priv->tone_mapped = tone_mapped;
  gthree_material_set_needs_update (material);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_TONE_MAPPED]);
}

gboolean
gthree_material_get_alpha_to_coverage (GthreeMaterial *material)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  return priv->alpha_to_coverage;
}

/**
 * gthree_material_set_alpha_to_coverage:
 * @material: a material
 * @enabled: whether to use alpha to control sample coverage
 *
 * Enables alpha-to-coverage when drawing to a multisampled framebuffer. Using alpha to
 * determine how many samples are covered smooths the edges of cutout textures.
 */
void
gthree_material_set_alpha_to_coverage (GthreeMaterial *material, gboolean enabled)
{
  GthreeMaterialPrivate *priv = gthree_material_get_instance_private (material);
  enabled = !!enabled;
  if (priv->alpha_to_coverage == enabled)
    return;
  priv->alpha_to_coverage = enabled;
  gthree_material_set_needs_update (material);
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_ALPHA_TO_COVERAGE]);
}

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  dithering,
                                  dithering,
                                  PROP_DITHERING)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreePrecision,
                                  precision,
                                  precision,
                                  PROP_PRECISION)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  premultiplied_alpha,
                                  premultiplied_alpha,
                                  PROP_PREMULTIPLIED_ALPHA)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  color_write,
                                  color_write,
                                  PROP_COLOR_WRITE)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeCompareFunc,
                                  depth_func,
                                  depth_func,
                                  PROP_DEPTH_FUNC)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  stencil_write,
                                  stencil_write,
                                  PROP_STENCIL_WRITE)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  guint,
                                  stencil_write_mask,
                                  stencil_write_mask,
                                  PROP_STENCIL_WRITE_MASK)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeCompareFunc,
                                  stencil_func,
                                  stencil_func,
                                  PROP_STENCIL_FUNC)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  int,
                                  stencil_ref,
                                  stencil_ref,
                                  PROP_STENCIL_REF)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  guint,
                                  stencil_func_mask,
                                  stencil_func_mask,
                                  PROP_STENCIL_FUNC_MASK)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeStencilOp,
                                  stencil_fail,
                                  stencil_fail,
                                  PROP_STENCIL_FAIL)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeStencilOp,
                                  stencil_z_fail,
                                  stencil_z_fail,
                                  PROP_STENCIL_Z_FAIL)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeStencilOp,
                                  stencil_z_pass,
                                  stencil_z_pass,
                                  PROP_STENCIL_Z_PASS)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeBlendEquation,
                                  blend_equation_alpha,
                                  blend_equation_alpha,
                                  PROP_BLEND_EQUATION_ALPHA)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeBlendFactor,
                                  blend_src_alpha,
                                  blend_src_alpha,
                                  PROP_BLEND_SRC_ALPHA)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeBlendFactor,
                                  blend_dst_alpha,
                                  blend_dst_alpha,
                                  PROP_BLEND_DST_ALPHA)

GTHREE_MATERIAL_VECTOR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  vec3,
                                  blend_color,
                                  blend_color,
                                  PROP_BLEND_COLOR)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  float,
                                  blend_alpha,
                                  blend_alpha,
                                  PROP_BLEND_ALPHA)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  force_single_pass,
                                  force_single_pass,
                                  PROP_FORCE_SINGLE_PASS)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  allow_override,
                                  allow_override,
                                  PROP_ALLOW_OVERRIDE)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  GthreeShadowSide,
                                  shadow_side,
                                  shadow_side,
                                  PROP_SHADOW_SIDE)

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMaterial,
                                  gthree_material,
                                  gboolean,
                                  clip_shadows,
                                  clip_shadows,
                                  PROP_CLIP_SHADOWS)

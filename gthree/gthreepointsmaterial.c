#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <graphene-gobject.h>

#include "gthreepointsmaterial.h"
#include "gthreetypebuiltins.h"
#include "gthreecubetexture.h"
#include "gthreerenderer.h"
#include "gthreeprivate.h"

typedef struct {
  graphene_vec3_t color;
  float size;
  GthreeTexture *map;
  gboolean size_attenuation;
  GthreeTexture *alpha_map;
} GthreePointsMaterialPrivate;

enum {
  PROP_0,

  PROP_COLOR,
  PROP_MAP,
  PROP_SIZE,
  PROP_SIZE_ATTENUATION,

  PROP_ALPHA_MAP,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreePointsMaterial, gthree_points_material, GTHREE_TYPE_MATERIAL)

static void
gthree_points_material_finalize (GObject *obj)
{
  GthreePointsMaterial *points_material = GTHREE_POINTS_MATERIAL (obj);
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  g_clear_object (&priv->map);
  g_clear_object (&priv->alpha_map);
  G_OBJECT_CLASS (gthree_points_material_parent_class)->finalize (obj);
}

static void
gthree_points_material_set_property (GObject *obj,
                                     guint prop_id,
                                     const GValue *value,
                                     GParamSpec *pspec)
{
  GthreePointsMaterial *points_material = GTHREE_POINTS_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_COLOR:
      gthree_points_material_set_color (points_material, g_value_get_boxed (value));
      break;

    case PROP_SIZE:
      gthree_points_material_set_size (points_material, g_value_get_float (value));
      break;

    case PROP_MAP:
      gthree_points_material_set_map (points_material, g_value_get_object (value));
      break;

    case PROP_SIZE_ATTENUATION:
      gthree_points_material_set_size_attenuation (points_material, g_value_get_boolean (value));
      break;

    case PROP_ALPHA_MAP:
      gthree_points_material_set_alpha_map (GTHREE_POINTS_MATERIAL (obj),
                                            g_value_get_object (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_points_material_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreePointsMaterial *points_material = GTHREE_POINTS_MATERIAL (obj);
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  switch (prop_id)
    {
    case PROP_COLOR:
      g_value_set_boxed (value, &priv->color);
      break;

    case PROP_SIZE:
      g_value_set_float (value, priv->size);
      break;

    case PROP_MAP:
      g_value_set_object (value, priv->map);
      break;

    case PROP_SIZE_ATTENUATION:
      g_value_set_boolean (value, priv->size_attenuation);
      break;

    case PROP_ALPHA_MAP:
      g_value_set_object (value,
                          gthree_points_material_get_alpha_map (GTHREE_POINTS_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static GthreeShader *
gthree_points_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("points");
}

static void
gthree_points_material_real_set_params (GthreeMaterial *material, GthreeProgramParameters *params)
{
  GthreePointsMaterial *points_material = GTHREE_POINTS_MATERIAL (material);
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  GTHREE_MATERIAL_CLASS (gthree_points_material_parent_class)->set_params (material, params);

  params->map = priv->map != NULL;
  if (params->map)
    params->map_channel = gthree_texture_get_channel (priv->map);

  params->size_attenuation = priv->size_attenuation;
  params->alpha_map = priv->alpha_map != NULL;
  if (params->alpha_map)
    params->alpha_map_channel = gthree_texture_get_channel (priv->alpha_map);
}

static void
gthree_points_material_real_set_uniforms (GthreeMaterial *material,
                                          GthreeUniforms *uniforms,
                                          GthreeCamera *camera,
                                          GthreeRenderer *renderer)
{
  GthreePointsMaterial *points_material = GTHREE_POINTS_MATERIAL (material);
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  int pixel_ratio = gthree_renderer_get_pixel_ratio (renderer);
  int height = gthree_renderer_get_height (renderer);

  GTHREE_MATERIAL_CLASS (gthree_points_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);

  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (diffuse), &priv->color);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (size), priv->size * pixel_ratio);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (scale), 0.5 * height);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->alpha_map);
}

static void
gthree_points_material_class_init (GthreePointsMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);

  gobject_class->set_property = gthree_points_material_set_property;
  gobject_class->get_property = gthree_points_material_get_property;
  gobject_class->finalize = gthree_points_material_finalize;
  material_class->get_shader = gthree_points_material_real_get_shader;
  material_class->set_params = gthree_points_material_real_set_params;
  material_class->set_uniforms = gthree_points_material_real_set_uniforms;

  obj_props[PROP_COLOR] = g_param_spec_boxed ("color", "Color", "Color", GRAPHENE_TYPE_VEC3,
                                              G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MAP] = g_param_spec_object ("map", "Map", "Map", GTHREE_TYPE_TEXTURE,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SIZE] = g_param_spec_float ("size", "Size", "Size", -G_MAXFLOAT, G_MAXFLOAT, 1.0f,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_SIZE_ATTENUATION] =
      g_param_spec_boolean ("size-attenuation", "Size attenuation", "Size attenuation", TRUE,
                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_ALPHA_MAP] =
      g_param_spec_object ("alpha-map", "Alpha map", "Alpha map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

static void
gthree_points_material_init (GthreePointsMaterial *points_material)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  graphene_vec3_init (&priv->color, 1.0, 1.0, 1.0);

  priv->size = 1;
  priv->size_attenuation = TRUE;
}

GthreePointsMaterial *
gthree_points_material_new (void)
{
  return g_object_new (gthree_points_material_get_type (), NULL);
}

const graphene_vec3_t *
gthree_points_material_get_color (GthreePointsMaterial *points_material)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  return &priv->color;
}

void
gthree_points_material_set_color (GthreePointsMaterial *points_material,
                                  const graphene_vec3_t *color)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  if (graphene_vec3_equal (color, &priv->color))
    return;

  priv->color = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (points_material));

  g_object_notify_by_pspec (G_OBJECT (points_material), obj_props[PROP_COLOR]);
}

void
gthree_points_material_set_map (GthreePointsMaterial *points_material, GthreeTexture *texture)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  if (g_set_object (&priv->map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (points_material));

      g_object_notify_by_pspec (G_OBJECT (points_material), obj_props[PROP_MAP]);
    }
}

/**
 * gthree_points_material_get_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_points_material_get_map (GthreePointsMaterial *points_material)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  return priv->map;
}

float
gthree_points_material_get_size (GthreePointsMaterial *points_material)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  return priv->size;
}

void
gthree_points_material_set_size (GthreePointsMaterial *points_material, float size)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  priv->size = size;

  gthree_material_set_needs_update (GTHREE_MATERIAL (points_material));
  g_object_notify_by_pspec (G_OBJECT (points_material), obj_props[PROP_SIZE]);
}

gboolean
gthree_points_material_get_size_attenuation (GthreePointsMaterial *points_material)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  return priv->size_attenuation;
}

void
gthree_points_material_set_size_attenuation (GthreePointsMaterial *points_material,
                                             gboolean size_attenuation)
{
  GthreePointsMaterialPrivate *priv = gthree_points_material_get_instance_private (points_material);

  priv->size_attenuation = size_attenuation;

  gthree_material_set_needs_update (GTHREE_MATERIAL (points_material));
  g_object_notify_by_pspec (G_OBJECT (points_material), obj_props[PROP_SIZE_ATTENUATION]);
}

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreePointsMaterial,
                                   gthree_points_material,
                                   alpha_map,
                                   alpha_map,
                                   PROP_ALPHA_MAP)

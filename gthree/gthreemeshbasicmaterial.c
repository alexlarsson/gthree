#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <graphene-gobject.h>

#include "gthreemeshbasicmaterial.h"
#include "gthreetypebuiltins.h"
#include "gthreeprivate.h"

typedef struct {
  graphene_vec3_t color;

  float reflectivity;
  float refraction_ratio;

  GthreeTexture *map;
  GthreeTexture *env_map;

  GthreeOperation combine;

  gboolean fog;
  GthreeTexture *light_map;
  float light_map_intensity;
  GthreeTexture *ao_map;
  float ao_map_intensity;
  GthreeTexture *specular_map;
  GthreeTexture *alpha_map;
} GthreeMeshBasicMaterialPrivate;

enum {
  PROP_0,

  PROP_COLOR,
  PROP_ENV_MAP,
  PROP_MAP,
  PROP_COMBINE,
  PROP_REFLECTIVITY,
  PROP_REFRACTION_RATIO,

  PROP_LIGHT_MAP,
  PROP_LIGHT_MAP_INTENSITY,
  PROP_AO_MAP,
  PROP_AO_MAP_INTENSITY,
  PROP_SPECULAR_MAP,
  PROP_ALPHA_MAP,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshBasicMaterial,
                            gthree_mesh_basic_material,
                            GTHREE_TYPE_MESH_MATERIAL)

static void
gthree_mesh_basic_material_finalize (GObject *obj)
{
  GthreeMeshBasicMaterial *basic = GTHREE_MESH_BASIC_MATERIAL (obj);
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  g_clear_object (&priv->map);
  g_clear_object (&priv->env_map);

  g_clear_object (&priv->light_map);
  g_clear_object (&priv->ao_map);
  g_clear_object (&priv->specular_map);
  g_clear_object (&priv->alpha_map);
  G_OBJECT_CLASS (gthree_mesh_basic_material_parent_class)->finalize (obj);
}

static GthreeTexture *
gthree_mesh_basic_material_real_get_env_map (GthreeMaterial *material)
{
  return gthree_mesh_basic_material_get_env_map (GTHREE_MESH_BASIC_MATERIAL (material));
}

static void
gthree_mesh_basic_material_real_set_params (GthreeMaterial *material,
                                            GthreeProgramParameters *params)
{
  GthreeMeshBasicMaterial *basic = GTHREE_MESH_BASIC_MATERIAL (material);
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  GTHREE_MATERIAL_CLASS (gthree_mesh_basic_material_parent_class)->set_params (material, params);

  params->combine = priv->combine;
  params->map = priv->map != NULL;
  if (params->map)
    params->map_channel = gthree_texture_get_channel (priv->map);
  params->light_map = priv->light_map != NULL;
  if (params->light_map)
    params->light_map_channel = gthree_texture_get_channel (priv->light_map);
  params->ao_map = priv->ao_map != NULL;
  if (params->ao_map)
    params->ao_map_channel = gthree_texture_get_channel (priv->ao_map);
  params->specular_map = priv->specular_map != NULL;
  if (params->specular_map)
    params->specular_map_channel = gthree_texture_get_channel (priv->specular_map);
  params->alpha_map = priv->alpha_map != NULL;
  if (params->alpha_map)
    params->alpha_map_channel = gthree_texture_get_channel (priv->alpha_map);
}

static void
gthree_mesh_basic_material_real_set_uniforms (GthreeMaterial *material,
                                              GthreeUniforms *uniforms,
                                              GthreeCamera *camera,
                                              GthreeRenderer *renderer)
{
  GthreeMeshBasicMaterial *basic = GTHREE_MESH_BASIC_MATERIAL (material);
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  GTHREE_MATERIAL_CLASS (gthree_mesh_basic_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);

  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (diffuse), &priv->color);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);

  if (priv->env_map)
    {
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (reflectivity), priv->reflectivity);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (refractionRatio), priv->refraction_ratio);
    }
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (lightMap), priv->light_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (lightMapIntensity),
                              priv->light_map_intensity);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (aoMap), priv->ao_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (aoMapIntensity), priv->ao_map_intensity);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (specularMap), priv->specular_map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->alpha_map);
}

static gboolean
gthree_mesh_basic_material_needs_camera_pos (GthreeMaterial *material)
{
  GthreeMeshBasicMaterial *basic = GTHREE_MESH_BASIC_MATERIAL (material);
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return priv->env_map != NULL;
}

static void
gthree_mesh_basic_material_set_property (GObject *obj,
                                         guint prop_id,
                                         const GValue *value,
                                         GParamSpec *pspec)
{
  GthreeMeshBasicMaterial *basic = GTHREE_MESH_BASIC_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_COLOR:
      gthree_mesh_basic_material_set_color (basic, g_value_get_boxed (value));
      break;

    case PROP_REFRACTION_RATIO:
      gthree_mesh_basic_material_set_refraction_ratio (basic, g_value_get_float (value));
      break;

    case PROP_REFLECTIVITY:
      gthree_mesh_basic_material_set_reflectivity (basic, g_value_get_float (value));
      break;

    case PROP_MAP:
      gthree_mesh_basic_material_set_map (basic, g_value_get_object (value));
      break;

    case PROP_ENV_MAP:
      gthree_mesh_basic_material_set_env_map (basic, g_value_get_object (value));
      break;

    case PROP_COMBINE:
      gthree_mesh_basic_material_set_combine (basic, g_value_get_enum (value));
      break;

    case PROP_LIGHT_MAP:
      gthree_mesh_basic_material_set_light_map (GTHREE_MESH_BASIC_MATERIAL (obj),
                                                g_value_get_object (value));
      break;
    case PROP_LIGHT_MAP_INTENSITY:
      gthree_mesh_basic_material_set_light_map_intensity (GTHREE_MESH_BASIC_MATERIAL (obj),
                                                          g_value_get_float (value));
      break;
    case PROP_AO_MAP:
      gthree_mesh_basic_material_set_ao_map (GTHREE_MESH_BASIC_MATERIAL (obj),
                                             g_value_get_object (value));
      break;
    case PROP_AO_MAP_INTENSITY:
      gthree_mesh_basic_material_set_ao_map_intensity (GTHREE_MESH_BASIC_MATERIAL (obj),
                                                       g_value_get_float (value));
      break;
    case PROP_SPECULAR_MAP:
      gthree_mesh_basic_material_set_specular_map (GTHREE_MESH_BASIC_MATERIAL (obj),
                                                   g_value_get_object (value));
      break;
    case PROP_ALPHA_MAP:
      gthree_mesh_basic_material_set_alpha_map (GTHREE_MESH_BASIC_MATERIAL (obj),
                                                g_value_get_object (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_basic_material_get_property (GObject *obj,
                                         guint prop_id,
                                         GValue *value,
                                         GParamSpec *pspec)
{
  GthreeMeshBasicMaterial *basic = GTHREE_MESH_BASIC_MATERIAL (obj);
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  switch (prop_id)
    {
    case PROP_COLOR:
      g_value_set_boxed (value, &priv->color);
      break;

    case PROP_REFRACTION_RATIO:
      g_value_set_float (value, priv->refraction_ratio);
      break;

    case PROP_REFLECTIVITY:
      g_value_set_float (value, priv->reflectivity);
      break;

    case PROP_MAP:
      g_value_set_object (value, priv->map);
      break;

    case PROP_ENV_MAP:
      g_value_set_object (value, priv->env_map);
      break;

    case PROP_COMBINE:
      g_value_set_enum (value, priv->combine);
      break;

    case PROP_LIGHT_MAP:
      g_value_set_object (
          value, gthree_mesh_basic_material_get_light_map (GTHREE_MESH_BASIC_MATERIAL (obj)));
      break;
    case PROP_LIGHT_MAP_INTENSITY:
      g_value_set_float (value, gthree_mesh_basic_material_get_light_map_intensity (
                                    GTHREE_MESH_BASIC_MATERIAL (obj)));
      break;
    case PROP_AO_MAP:
      g_value_set_object (value,
                          gthree_mesh_basic_material_get_ao_map (GTHREE_MESH_BASIC_MATERIAL (obj)));
      break;
    case PROP_AO_MAP_INTENSITY:
      g_value_set_float (value, gthree_mesh_basic_material_get_ao_map_intensity (
                                    GTHREE_MESH_BASIC_MATERIAL (obj)));
      break;
    case PROP_SPECULAR_MAP:
      g_value_set_object (
          value, gthree_mesh_basic_material_get_specular_map (GTHREE_MESH_BASIC_MATERIAL (obj)));
      break;
    case PROP_ALPHA_MAP:
      g_value_set_object (
          value, gthree_mesh_basic_material_get_alpha_map (GTHREE_MESH_BASIC_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_basic_material_class_init (GthreeMeshBasicMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);

  gobject_class->set_property = gthree_mesh_basic_material_set_property;
  gobject_class->get_property = gthree_mesh_basic_material_get_property;
  gobject_class->finalize = gthree_mesh_basic_material_finalize;

  material_class->get_env_map = gthree_mesh_basic_material_real_get_env_map;
  material_class->set_params = gthree_mesh_basic_material_real_set_params;
  material_class->set_uniforms = gthree_mesh_basic_material_real_set_uniforms;
  material_class->needs_camera_pos = gthree_mesh_basic_material_needs_camera_pos;

  obj_props[PROP_COLOR] = g_param_spec_boxed ("color", "Color", "Color", GRAPHENE_TYPE_VEC3,
                                              G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_COMBINE] =
      g_param_spec_enum ("combine", "Combine", "Combine", GTHREE_TYPE_OPERATION,
                         GTHREE_OPERATION_MULTIPLY, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_REFRACTION_RATIO] =
      g_param_spec_float ("refraction-ratio", "Refraction Ratio", "Refraction Ratio", 0.f, 1.f,
                          0.98f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_REFLECTIVITY] =
      g_param_spec_float ("reflectivity", "Reflectivity", "Reflectivity", 0.f, 1.f, 1.0f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MAP] = g_param_spec_object ("map", "Map", "Map", GTHREE_TYPE_TEXTURE,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ENV_MAP] =
      g_param_spec_object ("env-map", "Env Map", "Env Map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_LIGHT_MAP] =
      g_param_spec_object ("light-map", "Light map", "Light map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_LIGHT_MAP_INTENSITY] = g_param_spec_float (
      "light-map-intensity", "Light map intensity", "Light map intensity", -G_MAXFLOAT, G_MAXFLOAT,
      1, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_AO_MAP] =
      g_param_spec_object ("ao-map", "Ao map", "Ao map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_AO_MAP_INTENSITY] = g_param_spec_float (
      "ao-map-intensity", "Ao map intensity", "Ao map intensity", -G_MAXFLOAT, G_MAXFLOAT, 1,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SPECULAR_MAP] =
      g_param_spec_object ("specular-map", "Specular map", "Specular map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALPHA_MAP] =
      g_param_spec_object ("alpha-map", "Alpha map", "Alpha map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

static void
gthree_mesh_basic_material_init (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  graphene_vec3_init (&priv->color, 1.0, 1.0, 1.0);

  priv->combine = GTHREE_OPERATION_MULTIPLY;

  priv->reflectivity = 1;
  priv->refraction_ratio = 0.98;
  priv->light_map_intensity = 1;
  priv->ao_map_intensity = 1;
}

GthreeMeshBasicMaterial *
gthree_mesh_basic_material_new (void)
{
  return g_object_new (gthree_mesh_basic_material_get_type (), NULL);
}

const graphene_vec3_t *
gthree_mesh_basic_material_get_color (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return &priv->color;
}

void
gthree_mesh_basic_material_set_color (GthreeMeshBasicMaterial *basic, const graphene_vec3_t *color)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  if (graphene_vec3_equal (color, &priv->color))
    return;

  priv->color = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (basic));

  g_object_notify_by_pspec (G_OBJECT (basic), obj_props[PROP_COLOR]);
}

float
gthree_mesh_basic_material_get_refraction_ratio (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return priv->refraction_ratio;
}

void
gthree_mesh_basic_material_set_refraction_ratio (GthreeMeshBasicMaterial *basic, float ratio)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  priv->refraction_ratio = ratio;

  gthree_material_set_needs_update (GTHREE_MATERIAL (basic));

  g_object_notify_by_pspec (G_OBJECT (basic), obj_props[PROP_REFRACTION_RATIO]);
}

float
gthree_mesh_basic_material_get_reflectivity (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return priv->reflectivity;
}

void
gthree_mesh_basic_material_set_reflectivity (GthreeMeshBasicMaterial *basic, float reflectivity)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  priv->reflectivity = reflectivity;

  gthree_material_set_needs_update (GTHREE_MATERIAL (basic));

  g_object_notify_by_pspec (G_OBJECT (basic), obj_props[PROP_REFRACTION_RATIO]);
}

void
gthree_mesh_basic_material_set_map (GthreeMeshBasicMaterial *basic, GthreeTexture *texture)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  if (g_set_object (&priv->map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (basic));

      g_object_notify_by_pspec (G_OBJECT (basic), obj_props[PROP_MAP]);
    }
}

/**
 * gthree_mesh_basic_material_get_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_basic_material_get_map (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return priv->map;
}

void
gthree_mesh_basic_material_set_env_map (GthreeMeshBasicMaterial *basic, GthreeTexture *texture)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  if (g_set_object (&priv->env_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (basic));

      g_object_notify_by_pspec (G_OBJECT (basic), obj_props[PROP_ENV_MAP]);
    }
}

/**
 * gthree_mesh_basic_material_get_env_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_basic_material_get_env_map (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return priv->env_map;
}

void
gthree_mesh_basic_material_set_combine (GthreeMeshBasicMaterial *basic, GthreeOperation combine)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  if (priv->combine == combine)
    return;

  priv->combine = combine;

  gthree_material_set_needs_update (GTHREE_MATERIAL (basic));

  g_object_notify_by_pspec (G_OBJECT (basic), obj_props[PROP_COMBINE]);
}

GthreeOperation
gthree_mesh_basic_material_get_combine (GthreeMeshBasicMaterial *basic)
{
  GthreeMeshBasicMaterialPrivate *priv = gthree_mesh_basic_material_get_instance_private (basic);

  return priv->combine;
}

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshBasicMaterial,
                                   gthree_mesh_basic_material,
                                   light_map,
                                   light_map,
                                   PROP_LIGHT_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshBasicMaterial,
                                  gthree_mesh_basic_material,
                                  float,
                                  light_map_intensity,
                                  light_map_intensity,
                                  PROP_LIGHT_MAP_INTENSITY)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshBasicMaterial,
                                   gthree_mesh_basic_material,
                                   ao_map,
                                   ao_map,
                                   PROP_AO_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshBasicMaterial,
                                  gthree_mesh_basic_material,
                                  float,
                                  ao_map_intensity,
                                  ao_map_intensity,
                                  PROP_AO_MAP_INTENSITY)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshBasicMaterial,
                                   gthree_mesh_basic_material,
                                   specular_map,
                                   specular_map,
                                   PROP_SPECULAR_MAP)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshBasicMaterial,
                                   gthree_mesh_basic_material,
                                   alpha_map,
                                   alpha_map,
                                   PROP_ALPHA_MAP)

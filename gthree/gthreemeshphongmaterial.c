#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <epoxy/gl.h>
#include <graphene-gobject.h>

#include "gthreemeshphongmaterial.h"
#include "gthreetypebuiltins.h"
#include "gthreeprivate.h"

typedef struct {
  graphene_vec3_t color;
  graphene_vec3_t emissive;
  graphene_vec3_t specular;
  float shininess;
  float reflectivity;
  float refraction_ratio;
  GthreeOperation combine;
  gboolean flat_shading;

  GthreeTexture *map;
  GthreeTexture *env_map;

  GthreeTexture *specular_map;

  GthreeNormalMap normal;
  GthreeNormalMapType normal_map_type;

  GthreeTexture *light_map;
  float light_map_intensity;
  GthreeTexture *ao_map;
  float ao_map_intensity;
  float emissive_intensity;
  GthreeTexture *emissive_map;
  GthreeBumpMap bump;
  GthreeTexture *displacement_map;
  float displacement_scale;
  float displacement_bias;
  GthreeTexture *alpha_map;
  float env_map_intensity;
} GthreeMeshPhongMaterialPrivate;

enum {
  PROP_0,

  PROP_COLOR,
  PROP_EMISSIVE_COLOR,
  PROP_SPECULAR_COLOR,
  PROP_REFLECTIVITY,
  PROP_REFRACTION_RATIO,
  PROP_MAP,
  PROP_ENV_MAP,
  PROP_SPECULAR_MAP,
  PROP_COMBINE,
  PROP_SHININESS,
  PROP_FLAT_SHADING,
  PROP_NORMAL_MAP,
  PROP_NORMAL_MAP_TYPE,
  PROP_NORMAL_SCALE,

  PROP_LIGHT_MAP,
  PROP_LIGHT_MAP_INTENSITY,
  PROP_AO_MAP,
  PROP_AO_MAP_INTENSITY,
  PROP_EMISSIVE_INTENSITY,
  PROP_EMISSIVE_MAP,
  PROP_BUMP_MAP,
  PROP_BUMP_SCALE,
  PROP_DISPLACEMENT_MAP,
  PROP_DISPLACEMENT_SCALE,
  PROP_DISPLACEMENT_BIAS,
  PROP_ALPHA_MAP,
  PROP_ENV_MAP_INTENSITY,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshPhongMaterial,
                            gthree_mesh_phong_material,
                            GTHREE_TYPE_MESH_MATERIAL);

GthreeMeshPhongMaterial *
gthree_mesh_phong_material_new (void)
{
  GthreeMeshPhongMaterial *material;

  material = g_object_new (gthree_mesh_phong_material_get_type (), NULL);

  return material;
}

static void
gthree_mesh_phong_material_init (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  graphene_vec3_init (&priv->color, 1.0, 1.0, 1.0);
  graphene_vec3_init (&priv->emissive, 0.0, 0.0, 0.0);
  graphene_vec3_init (&priv->specular, 0.00562, 0.00562, 0.00562);

  priv->combine = GTHREE_OPERATION_MULTIPLY;

  priv->flat_shading = FALSE;

  priv->reflectivity = 1;
  priv->refraction_ratio = 0.98;
  priv->shininess = 30;

  priv->normal_map_type = GTHREE_NORMAL_MAP_TYPE_TANGENT_SPACE;
  graphene_vec2_init (&priv->normal.scale, 1.0, 1.0);
  priv->light_map_intensity = 1;
  priv->ao_map_intensity = 1;
  priv->emissive_intensity = 1;
  priv->bump.scale = 1;
  priv->displacement_scale = 1;
  priv->env_map_intensity = 1;
}

static void
gthree_mesh_phong_material_finalize (GObject *obj)
{
  GthreeMeshPhongMaterial *phong = GTHREE_MESH_PHONG_MATERIAL (obj);
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  g_clear_object (&priv->map);
  g_clear_object (&priv->env_map);
  g_clear_object (&priv->specular_map);
  g_clear_object (&priv->normal.texture);

  g_clear_object (&priv->light_map);
  g_clear_object (&priv->ao_map);
  g_clear_object (&priv->emissive_map);
  g_clear_object (&priv->bump.texture);
  g_clear_object (&priv->displacement_map);
  g_clear_object (&priv->alpha_map);
  G_OBJECT_CLASS (gthree_mesh_phong_material_parent_class)->finalize (obj);
}

static GthreeShader *
gthree_mesh_phong_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("phong");
}

static GthreeTexture *
gthree_mesh_phong_material_real_get_env_map (GthreeMaterial *material)
{
  return gthree_mesh_phong_material_get_env_map (GTHREE_MESH_PHONG_MATERIAL (material));
}

static void
gthree_mesh_phong_material_real_set_params (GthreeMaterial *material,
                                            GthreeProgramParameters *params)
{
  GthreeMeshPhongMaterial *phong = GTHREE_MESH_PHONG_MATERIAL (material);
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  params->combine = priv->combine;
  params->map = priv->map != NULL;
  if (params->map)
    params->map_channel = gthree_texture_get_channel (priv->map);

  params->specular_map = priv->specular_map != NULL;
  if (params->specular_map)
    params->specular_map_channel = gthree_texture_get_channel (priv->specular_map);
  gthree_normal_map_set_params (&priv->normal, priv->normal_map_type, params);

  params->flat_shading = priv->flat_shading;

  GTHREE_MATERIAL_CLASS (gthree_mesh_phong_material_parent_class)->set_params (material, params);
  params->light_map = priv->light_map != NULL;
  if (params->light_map)
    params->light_map_channel = gthree_texture_get_channel (priv->light_map);
  params->ao_map = priv->ao_map != NULL;
  if (params->ao_map)
    params->ao_map_channel = gthree_texture_get_channel (priv->ao_map);
  params->emissive_map = priv->emissive_map != NULL;
  if (params->emissive_map)
    params->emissive_map_channel = gthree_texture_get_channel (priv->emissive_map);
  gthree_bump_map_set_params (&priv->bump, GTHREE_MESH_MATERIAL (material), params);
  params->displacement_map = priv->displacement_map != NULL;
  if (params->displacement_map)
    params->displacement_map_channel = gthree_texture_get_channel (priv->displacement_map);
  params->alpha_map = priv->alpha_map != NULL;
  if (params->alpha_map)
    params->alpha_map_channel = gthree_texture_get_channel (priv->alpha_map);
}

static void
gthree_mesh_phong_material_real_set_uniforms (GthreeMaterial *material,
                                              GthreeUniforms *uniforms,
                                              GthreeCamera *camera,
                                              GthreeRenderer *renderer)
{
  GthreeMeshPhongMaterial *phong = GTHREE_MESH_PHONG_MATERIAL (material);
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  GTHREE_MATERIAL_CLASS (gthree_mesh_phong_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);

  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (diffuse), &priv->color);
  graphene_vec3_t emissive;
  graphene_vec3_scale (&priv->emissive, priv->emissive_intensity, &emissive);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (emissive), &emissive);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (specular), &priv->specular);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (shininess),
                              MAX (priv->shininess, 1e-4)); // to prevent pow( 0.0, 0.0 )

  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);

  if (priv->env_map)
    {
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (reflectivity), priv->reflectivity);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (refractionRatio), priv->refraction_ratio);
    }

  if (priv->specular_map)
    gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (specularMap), priv->specular_map);

  gthree_normal_map_set_uniforms (&priv->normal, renderer, uniforms, GTHREE_QUARK (normalMap),
                                  GTHREE_QUARK (normalScale));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (lightMap), priv->light_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (lightMapIntensity),
                              priv->light_map_intensity);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (aoMap), priv->ao_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (aoMapIntensity), priv->ao_map_intensity);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (emissiveMap), priv->emissive_map);
  gthree_bump_map_set_uniforms (&priv->bump, renderer, uniforms);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (displacementMap), priv->displacement_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementScale), priv->displacement_scale);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementBias), priv->displacement_bias);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->alpha_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (envMapIntensity), priv->env_map_intensity);
}

static gboolean
gthree_mesh_phong_material_needs_camera_pos (GthreeMaterial *material)
{
  return TRUE;
}

static gboolean
gthree_mesh_phong_material_needs_view_matrix (GthreeMaterial *material)
{
  return TRUE;
}

static gboolean
gthree_mesh_phong_material_needs_lights (GthreeMaterial *material)
{
  return TRUE;
}

static void
gthree_mesh_phong_material_set_property (GObject *obj,
                                         guint prop_id,
                                         const GValue *value,
                                         GParamSpec *pspec)
{
  GthreeMeshPhongMaterial *phong = GTHREE_MESH_PHONG_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_COLOR:
      gthree_mesh_phong_material_set_color (phong, g_value_get_boxed (value));
      break;

    case PROP_EMISSIVE_COLOR:
      gthree_mesh_phong_material_set_emissive_color (phong, g_value_get_boxed (value));
      break;

    case PROP_SPECULAR_COLOR:
      gthree_mesh_phong_material_set_specular_color (phong, g_value_get_boxed (value));
      break;

    case PROP_REFRACTION_RATIO:
      gthree_mesh_phong_material_set_refraction_ratio (phong, g_value_get_float (value));
      break;

    case PROP_REFLECTIVITY:
      gthree_mesh_phong_material_set_reflectivity (phong, g_value_get_float (value));
      break;

    case PROP_SHININESS:
      gthree_mesh_phong_material_set_shininess (phong, g_value_get_float (value));
      break;

    case PROP_MAP:
      gthree_mesh_phong_material_set_map (phong, g_value_get_object (value));
      break;

    case PROP_ENV_MAP:
      gthree_mesh_phong_material_set_env_map (phong, g_value_get_object (value));
      break;

    case PROP_SPECULAR_MAP:
      gthree_mesh_phong_material_set_specular_map (phong, g_value_get_object (value));
      break;

    case PROP_NORMAL_MAP:
      gthree_mesh_phong_material_set_normal_map (phong, g_value_get_object (value));
      break;

    case PROP_NORMAL_MAP_TYPE:
      gthree_mesh_phong_material_set_normal_map_type (phong, g_value_get_enum (value));
      break;

    case PROP_NORMAL_SCALE:
      gthree_mesh_phong_material_set_normal_map_scale (phong, g_value_get_boxed (value));
      break;

    case PROP_COMBINE:
      gthree_mesh_phong_material_set_combine (phong, g_value_get_enum (value));
      break;

    case PROP_FLAT_SHADING:
      gthree_mesh_phong_material_set_flat_shading (phong, g_value_get_boolean (value));
      break;

    case PROP_LIGHT_MAP:
      gthree_mesh_phong_material_set_light_map (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                g_value_get_object (value));
      break;
    case PROP_LIGHT_MAP_INTENSITY:
      gthree_mesh_phong_material_set_light_map_intensity (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                          g_value_get_float (value));
      break;
    case PROP_AO_MAP:
      gthree_mesh_phong_material_set_ao_map (GTHREE_MESH_PHONG_MATERIAL (obj),
                                             g_value_get_object (value));
      break;
    case PROP_AO_MAP_INTENSITY:
      gthree_mesh_phong_material_set_ao_map_intensity (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                       g_value_get_float (value));
      break;
    case PROP_EMISSIVE_INTENSITY:
      gthree_mesh_phong_material_set_emissive_intensity (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                         g_value_get_float (value));
      break;
    case PROP_EMISSIVE_MAP:
      gthree_mesh_phong_material_set_emissive_map (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                   g_value_get_object (value));
      break;
    case PROP_BUMP_MAP:
      gthree_mesh_phong_material_set_bump_map (GTHREE_MESH_PHONG_MATERIAL (obj),
                                               g_value_get_object (value));
      break;
    case PROP_BUMP_SCALE:
      gthree_mesh_phong_material_set_bump_scale (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                 g_value_get_float (value));
      break;
    case PROP_DISPLACEMENT_MAP:
      gthree_mesh_phong_material_set_displacement_map (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                       g_value_get_object (value));
      break;
    case PROP_DISPLACEMENT_SCALE:
      gthree_mesh_phong_material_set_displacement_scale (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                         g_value_get_float (value));
      break;
    case PROP_DISPLACEMENT_BIAS:
      gthree_mesh_phong_material_set_displacement_bias (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                        g_value_get_float (value));
      break;
    case PROP_ALPHA_MAP:
      gthree_mesh_phong_material_set_alpha_map (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                g_value_get_object (value));
      break;
    case PROP_ENV_MAP_INTENSITY:
      gthree_mesh_phong_material_set_env_map_intensity (GTHREE_MESH_PHONG_MATERIAL (obj),
                                                        g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_phong_material_get_property (GObject *obj,
                                         guint prop_id,
                                         GValue *value,
                                         GParamSpec *pspec)
{
  GthreeMeshPhongMaterial *phong = GTHREE_MESH_PHONG_MATERIAL (obj);
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  switch (prop_id)
    {
    case PROP_COLOR:
      g_value_set_boxed (value, &priv->color);
      break;

    case PROP_EMISSIVE_COLOR:
      g_value_set_boxed (value, &priv->emissive);
      break;

    case PROP_SPECULAR_COLOR:
      g_value_set_boxed (value, &priv->specular);
      break;

    case PROP_REFRACTION_RATIO:
      g_value_set_float (value, priv->refraction_ratio);
      break;

    case PROP_REFLECTIVITY:
      g_value_set_float (value, priv->reflectivity);
      break;

    case PROP_SHININESS:
      g_value_set_float (value, priv->shininess);
      break;

    case PROP_MAP:
      g_value_set_object (value, priv->map);
      break;

    case PROP_ENV_MAP:
      g_value_set_object (value, priv->env_map);
      break;

    case PROP_SPECULAR_MAP:
      g_value_set_object (value, priv->specular_map);
      break;

    case PROP_NORMAL_MAP:
      g_value_set_object (value, priv->normal.texture);
      break;

    case PROP_NORMAL_MAP_TYPE:
      g_value_set_enum (value, priv->normal_map_type);
      break;

    case PROP_NORMAL_SCALE:
      g_value_set_boxed (value, &priv->normal.scale);
      break;

    case PROP_COMBINE:
      g_value_set_enum (value, priv->combine);
      break;

    case PROP_FLAT_SHADING:
      g_value_set_boolean (value, priv->flat_shading);
      break;

    case PROP_LIGHT_MAP:
      g_value_set_object (
          value, gthree_mesh_phong_material_get_light_map (GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_LIGHT_MAP_INTENSITY:
      g_value_set_float (value, gthree_mesh_phong_material_get_light_map_intensity (
                                    GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_AO_MAP:
      g_value_set_object (value,
                          gthree_mesh_phong_material_get_ao_map (GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_AO_MAP_INTENSITY:
      g_value_set_float (value, gthree_mesh_phong_material_get_ao_map_intensity (
                                    GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_EMISSIVE_INTENSITY:
      g_value_set_float (value, gthree_mesh_phong_material_get_emissive_intensity (
                                    GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_EMISSIVE_MAP:
      g_value_set_object (
          value, gthree_mesh_phong_material_get_emissive_map (GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_BUMP_MAP:
      g_value_set_object (
          value, gthree_mesh_phong_material_get_bump_map (GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_BUMP_SCALE:
      g_value_set_float (
          value, gthree_mesh_phong_material_get_bump_scale (GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_MAP:
      g_value_set_object (value, gthree_mesh_phong_material_get_displacement_map (
                                     GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_SCALE:
      g_value_set_float (value, gthree_mesh_phong_material_get_displacement_scale (
                                    GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_BIAS:
      g_value_set_float (value, gthree_mesh_phong_material_get_displacement_bias (
                                    GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_ALPHA_MAP:
      g_value_set_object (
          value, gthree_mesh_phong_material_get_alpha_map (GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    case PROP_ENV_MAP_INTENSITY:
      g_value_set_float (value, gthree_mesh_phong_material_get_env_map_intensity (
                                    GTHREE_MESH_PHONG_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_phong_material_class_init (GthreeMeshPhongMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);

  gobject_class->finalize = gthree_mesh_phong_material_finalize;
  gobject_class->set_property = gthree_mesh_phong_material_set_property;
  gobject_class->get_property = gthree_mesh_phong_material_get_property;

  material_class->get_shader = gthree_mesh_phong_material_real_get_shader;
  material_class->get_env_map = gthree_mesh_phong_material_real_get_env_map;
  material_class->use_scene_environment = TRUE;
  material_class->set_params = gthree_mesh_phong_material_real_set_params;
  material_class->set_uniforms = gthree_mesh_phong_material_real_set_uniforms;
  material_class->needs_camera_pos = gthree_mesh_phong_material_needs_camera_pos;
  material_class->needs_view_matrix = gthree_mesh_phong_material_needs_view_matrix;
  material_class->needs_lights = gthree_mesh_phong_material_needs_lights;

  obj_props[PROP_COLOR] = g_param_spec_boxed ("color", "Color", "Color", GRAPHENE_TYPE_VEC3,
                                              G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_EMISSIVE_COLOR] =
      g_param_spec_boxed ("emissive-color", "Emissive Color", "Emissive", GRAPHENE_TYPE_VEC3,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SPECULAR_COLOR] =
      g_param_spec_boxed ("specular-color", "Specular color", "Specular color", GRAPHENE_TYPE_VEC3,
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
  obj_props[PROP_SHININESS] =
      g_param_spec_float ("shininess", "Shininess", "Shininess", -G_MAXFLOAT, G_MAXFLOAT, 30.0f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MAP] = g_param_spec_object ("map", "Map", "Map", GTHREE_TYPE_TEXTURE,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ENV_MAP] =
      g_param_spec_object ("env-map", "Env Map", "Env Map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SPECULAR_MAP] =
      g_param_spec_object ("specular-map", "Specular Map", "Specular Map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NORMAL_MAP] =
      g_param_spec_object ("normal-map", "Normal map", "Normal map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NORMAL_MAP_TYPE] = g_param_spec_enum (
      "normal-map-type", "Normal map type", "Normal map type", GTHREE_TYPE_NORMAL_MAP_TYPE,
      GTHREE_NORMAL_MAP_TYPE_TANGENT_SPACE, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NORMAL_SCALE] =
      g_param_spec_boxed ("normal-scale", "Normal scale", "Normal scale", GRAPHENE_TYPE_VEC2,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_FLAT_SHADING] =
      g_param_spec_boolean ("flat-shading", "Flat shading", "Flat shading", FALSE,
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
  obj_props[PROP_EMISSIVE_INTENSITY] = g_param_spec_float (
      "emissive-intensity", "Emissive intensity", "Emissive intensity", -G_MAXFLOAT, G_MAXFLOAT, 1,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_EMISSIVE_MAP] =
      g_param_spec_object ("emissive-map", "Emissive map", "Emissive map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BUMP_MAP] =
      g_param_spec_object ("bump-map", "Bump map", "Bump map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BUMP_SCALE] =
      g_param_spec_float ("bump-scale", "Bump scale", "Bump scale", -G_MAXFLOAT, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DISPLACEMENT_MAP] = g_param_spec_object (
      "displacement-map", "Displacement map", "Displacement map", GTHREE_TYPE_TEXTURE,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DISPLACEMENT_SCALE] = g_param_spec_float (
      "displacement-scale", "Displacement scale", "Displacement scale", -G_MAXFLOAT, G_MAXFLOAT, 1,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DISPLACEMENT_BIAS] = g_param_spec_float (
      "displacement-bias", "Displacement bias", "Displacement bias", -G_MAXFLOAT, G_MAXFLOAT, 0,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALPHA_MAP] =
      g_param_spec_object ("alpha-map", "Alpha map", "Alpha map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ENV_MAP_INTENSITY] = g_param_spec_float (
      "env-map-intensity", "Env map intensity", "Env map intensity", -G_MAXFLOAT, G_MAXFLOAT, 1,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

const graphene_vec3_t *
gthree_mesh_phong_material_get_emissive_color (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return &priv->emissive;
}

void
gthree_mesh_phong_material_set_emissive_color (GthreeMeshPhongMaterial *phong,
                                               const graphene_vec3_t *color)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->emissive = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));
}

const graphene_vec3_t *
gthree_mesh_phong_material_get_specular_color (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return &priv->specular;
}

void
gthree_mesh_phong_material_set_specular_color (GthreeMeshPhongMaterial *phong,
                                               const graphene_vec3_t *color)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->specular = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));
}

float
gthree_mesh_phong_material_get_shininess (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->shininess;
}

void
gthree_mesh_phong_material_set_shininess (GthreeMeshPhongMaterial *phong, float shininess)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->shininess = shininess;
  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));
}

gboolean
gthree_mesh_phong_material_get_flat_shading (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->flat_shading;
}

void
gthree_mesh_phong_material_set_flat_shading (GthreeMeshPhongMaterial *phong, gboolean flat_shading)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (priv->flat_shading == flat_shading)
    return;

  priv->flat_shading = flat_shading;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_FLAT_SHADING]);
}

float
gthree_mesh_phong_material_get_refraction_ratio (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->refraction_ratio;
}

void
gthree_mesh_phong_material_set_refraction_ratio (GthreeMeshPhongMaterial *phong, float ratio)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->refraction_ratio = ratio;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_REFRACTION_RATIO]);
}

float
gthree_mesh_phong_material_get_reflectivity (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->reflectivity;
}

void
gthree_mesh_phong_material_set_reflectivity (GthreeMeshPhongMaterial *phong, float reflectivity)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->reflectivity = reflectivity;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_REFRACTION_RATIO]);
}

const graphene_vec3_t *
gthree_mesh_phong_material_get_color (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return &priv->color;
}

void
gthree_mesh_phong_material_set_color (GthreeMeshPhongMaterial *phong, const graphene_vec3_t *color)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (graphene_vec3_equal (color, &priv->color))
    return;

  priv->color = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_COLOR]);
}

void
gthree_mesh_phong_material_set_map (GthreeMeshPhongMaterial *phong, GthreeTexture *texture)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (g_set_object (&priv->map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

      g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_MAP]);
    }
}

/**
 * gthree_mesh_phong_material_get_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_phong_material_get_map (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->map;
}

void
gthree_mesh_phong_material_set_env_map (GthreeMeshPhongMaterial *phong, GthreeTexture *texture)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (g_set_object (&priv->env_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

      g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_ENV_MAP]);
    }
}

/**
 * gthree_mesh_phong_material_get_env_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_phong_material_get_env_map (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->env_map;
}

void
gthree_mesh_phong_material_set_specular_map (GthreeMeshPhongMaterial *phong, GthreeTexture *texture)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (g_set_object (&priv->specular_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

      g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_SPECULAR_MAP]);
    }
}

/**
 * gthree_mesh_phong_material_get_specular_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_phong_material_get_specular_map (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->specular_map;
}

/**
 * gthree_mesh_phong_material_get_normal_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_phong_material_get_normal_map (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->normal.texture;
}

void
gthree_mesh_phong_material_set_normal_map (GthreeMeshPhongMaterial *phong, GthreeTexture *texture)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (g_set_object (&priv->normal.texture, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

      g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_NORMAL_MAP]);
    }
}

GthreeNormalMapType
gthree_mesh_phong_material_get_normal_map_type (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->normal_map_type;
}

void
gthree_mesh_phong_material_set_normal_map_type (GthreeMeshPhongMaterial *phong,
                                                GthreeNormalMapType type)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->normal_map_type = type;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_NORMAL_MAP_TYPE]);
}

const graphene_vec2_t *
gthree_mesh_phong_material_get_normal_map_scale (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return &priv->normal.scale;
}

void
gthree_mesh_phong_material_set_normal_map_scale (GthreeMeshPhongMaterial *phong,
                                                 graphene_vec2_t *scale)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  priv->normal.scale = *scale;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_NORMAL_SCALE]);
}

void
gthree_mesh_phong_material_set_combine (GthreeMeshPhongMaterial *phong, GthreeOperation combine)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  if (priv->combine == combine)
    return;

  priv->combine = combine;

  gthree_material_set_needs_update (GTHREE_MATERIAL (phong));

  g_object_notify_by_pspec (G_OBJECT (phong), obj_props[PROP_COMBINE]);
}

GthreeOperation
gthree_mesh_phong_material_get_combine (GthreeMeshPhongMaterial *phong)
{
  GthreeMeshPhongMaterialPrivate *priv = gthree_mesh_phong_material_get_instance_private (phong);

  return priv->combine;
}

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshPhongMaterial,
                                   gthree_mesh_phong_material,
                                   light_map,
                                   light_map,
                                   PROP_LIGHT_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  light_map_intensity,
                                  light_map_intensity,
                                  PROP_LIGHT_MAP_INTENSITY)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshPhongMaterial,
                                   gthree_mesh_phong_material,
                                   ao_map,
                                   ao_map,
                                   PROP_AO_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  ao_map_intensity,
                                  ao_map_intensity,
                                  PROP_AO_MAP_INTENSITY)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  emissive_intensity,
                                  emissive_intensity,
                                  PROP_EMISSIVE_INTENSITY)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshPhongMaterial,
                                   gthree_mesh_phong_material,
                                   emissive_map,
                                   emissive_map,
                                   PROP_EMISSIVE_MAP)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshPhongMaterial,
                                   gthree_mesh_phong_material,
                                   bump_map,
                                   bump.texture,
                                   PROP_BUMP_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  bump_scale,
                                  bump.scale,
                                  PROP_BUMP_SCALE)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshPhongMaterial,
                                   gthree_mesh_phong_material,
                                   displacement_map,
                                   displacement_map,
                                   PROP_DISPLACEMENT_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  displacement_scale,
                                  displacement_scale,
                                  PROP_DISPLACEMENT_SCALE)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  displacement_bias,
                                  displacement_bias,
                                  PROP_DISPLACEMENT_BIAS)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshPhongMaterial,
                                   gthree_mesh_phong_material,
                                   alpha_map,
                                   alpha_map,
                                   PROP_ALPHA_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshPhongMaterial,
                                  gthree_mesh_phong_material,
                                  float,
                                  env_map_intensity,
                                  env_map_intensity,
                                  PROP_ENV_MAP_INTENSITY)

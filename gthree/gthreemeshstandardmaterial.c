#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <epoxy/gl.h>
#include <graphene-gobject.h>

#include "gthreemeshstandardmaterial.h"
#include "gthreeprivate.h"
#include "gthreetypebuiltins.h"

/**
 * GthreeMeshStandardMaterial:
 *
 * A physically based mesh material using base color, roughness and metalness. It responds to
 * scene lights and can use a scene environment or a material-specific environment map for
 * image-based lighting.
 */

typedef struct {
  graphene_vec3_t color;

  graphene_vec3_t emissive;
  float emissive_intensity;
  GthreeTexture *emissive_map;

  float roughness;
  float metalness;

  GthreeTexture *map;

  GthreeTexture *light_map;
  float light_map_intensity;

  GthreeTexture *ao_map;
  float ao_map_intensity;

  GthreeBumpMap bump;

  GthreeNormalMap normal;
  GthreeNormalMapType normal_map_type;

  GthreeTexture *displacement_map;
  float displacement_scale;
  float displacement_bias;

  GthreeTexture *roughness_map;

  GthreeTexture *metalness_map;

  GthreeTexture *alpha_map;

  GthreeTexture *env_map;
  float env_map_intensity;
  float refraction_ratio;
  gboolean flat_shading;
} GthreeMeshStandardMaterialPrivate;

enum {
  PROP_0,

  PROP_COLOR,
  PROP_EMISSIVE_COLOR,
  PROP_EMISSIVE_INTENSITY,
  PROP_EMISSIVE_MAP,
  PROP_ROUGHNESS,
  PROP_METALNESS,
  PROP_MAP,
  PROP_LIGHT_MAP,
  PROP_LIGHT_MAP_INTENSITY,
  PROP_AO_MAP,
  PROP_AO_MAP_INTENSITY,
  PROP_BUMP_MAP,
  PROP_BUMP_SCALE,
  PROP_NORMAL_MAP,
  PROP_NORMAL_MAP_TYPE,
  PROP_NORMAL_SCALE,
  PROP_DISPLACEMENT_MAP,
  PROP_DISPLACEMENT_SCALE,
  PROP_DISPLACEMENT_BIAS,
  PROP_ROUGHNESS_MAP,
  PROP_METALNESS_MAP,
  PROP_ALPHA_MAP,
  PROP_ENV_MAP,
  PROP_ENV_MAP_INTENSITY,
  PROP_REFRACTION_RATIO,

  PROP_FLAT_SHADING,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshStandardMaterial,
                            gthree_mesh_standard_material,
                            GTHREE_TYPE_MESH_MATERIAL);

/**
 * gthree_mesh_standard_material_new:
 *
 * Creates a material using the metallic-roughness shading model.
 *
 * Returns: (transfer full): a new #GthreeMeshStandardMaterial
 */
GthreeMeshStandardMaterial *
gthree_mesh_standard_material_new (void)
{
  GthreeMeshStandardMaterial *material;

  material = g_object_new (gthree_mesh_standard_material_get_type (), NULL);

  return material;
}

static void
gthree_mesh_standard_material_init (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  graphene_vec3_init (&priv->color, 1.0, 1.0, 1.0);
  graphene_vec3_init (&priv->emissive, 0.0, 0.0, 0.0);

  priv->emissive_intensity = 1;
  priv->roughness = 1.0;
  priv->metalness = 0.0;

  priv->light_map_intensity = 1.0;
  priv->ao_map_intensity = 1.0;
  priv->bump.scale = 1.0;
  priv->normal_map_type = GTHREE_NORMAL_MAP_TYPE_TANGENT_SPACE;
  graphene_vec2_init (&priv->normal.scale, 1.0, 1.0);
  priv->displacement_scale = 1.0;
  priv->displacement_bias = 0;
  priv->env_map_intensity = 1.0;
  priv->refraction_ratio = 0.98;
}

static void
gthree_mesh_standard_material_finalize (GObject *obj)
{
  GthreeMeshStandardMaterial *standard = GTHREE_MESH_STANDARD_MATERIAL (obj);
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  g_clear_object (&priv->map);
  g_clear_object (&priv->env_map);
  g_clear_object (&priv->light_map);
  g_clear_object (&priv->ao_map);
  g_clear_object (&priv->bump.texture);
  g_clear_object (&priv->normal.texture);
  g_clear_object (&priv->displacement_map);
  g_clear_object (&priv->roughness_map);
  g_clear_object (&priv->metalness_map);
  g_clear_object (&priv->alpha_map);
  g_clear_object (&priv->emissive_map);

  G_OBJECT_CLASS (gthree_mesh_standard_material_parent_class)->finalize (obj);
}

static GthreeShader *
gthree_mesh_standard_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("standard");
}

static GthreeTexture *
gthree_mesh_standard_material_real_get_env_map (GthreeMaterial *material)
{
  return gthree_mesh_standard_material_get_env_map (GTHREE_MESH_STANDARD_MATERIAL (material));
}

static void
gthree_mesh_standard_material_real_set_params (GthreeMaterial *material,
                                               GthreeProgramParameters *params)
{
  GthreeMeshStandardMaterial *standard = GTHREE_MESH_STANDARD_MATERIAL (material);
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  params->map = priv->map != NULL;
  if (params->map)
    params->map_channel = gthree_texture_get_channel (priv->map);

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
  gthree_normal_map_set_params (&priv->normal, priv->normal_map_type, params);
  params->displacement_map = priv->displacement_map != NULL;
  if (params->displacement_map)
    params->displacement_map_channel = gthree_texture_get_channel (priv->displacement_map);
  params->roughness_map = priv->roughness_map != NULL;
  if (params->roughness_map)
    params->roughness_map_channel = gthree_texture_get_channel (priv->roughness_map);
  params->metalness_map = priv->metalness_map != NULL;
  if (params->metalness_map)
    params->metalness_map_channel = gthree_texture_get_channel (priv->metalness_map);
  params->alpha_map = priv->alpha_map != NULL;
  if (params->alpha_map)
    params->alpha_map_channel = gthree_texture_get_channel (priv->alpha_map);

  GTHREE_MATERIAL_CLASS (gthree_mesh_standard_material_parent_class)->set_params (material, params);
  params->flat_shading = priv->flat_shading;
}

static void
gthree_mesh_standard_material_real_set_uniforms (GthreeMaterial *material,
                                                 GthreeUniforms *uniforms,
                                                 GthreeCamera *camera,
                                                 GthreeRenderer *renderer)
{
  GthreeMeshStandardMaterial *standard = GTHREE_MESH_STANDARD_MATERIAL (material);
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);
  graphene_vec3_t emissive;

  GTHREE_MATERIAL_CLASS (gthree_mesh_standard_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);

  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (diffuse), &priv->color);

  graphene_vec3_scale (&priv->emissive, priv->emissive_intensity, &emissive);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (emissive), &emissive);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->alpha_map);

  if (priv->env_map)
    {
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (refractionRatio), priv->refraction_ratio);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (envMapIntensity),
                                  priv->env_map_intensity);
    }

  if (priv->light_map)
    {
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (lightMap), priv->light_map);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (lightMapIntensity),
                                  priv->light_map_intensity);
    }

  if (priv->ao_map)
    {
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (aoMap), priv->ao_map);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (aoMapIntensity), priv->ao_map_intensity);
    }

  // TODO: Apply uv scale from first material that has one

  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (roughness), priv->roughness);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (metalness), priv->metalness);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (roughnessMap), priv->roughness_map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (metalnessMap), priv->metalness_map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (emissiveMap), priv->emissive_map);

  gthree_bump_map_set_uniforms (&priv->bump, renderer, uniforms);

  gthree_normal_map_set_uniforms (&priv->normal, renderer, uniforms, GTHREE_QUARK (normalMap),
                                  GTHREE_QUARK (normalScale));

  if (priv->displacement_map)
    {
      gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (displacementMap),
                                    priv->displacement_map);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementScale),
                                  priv->displacement_scale);
      gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementBias),
                                  priv->displacement_bias);
    }
}

static gboolean
gthree_mesh_standard_material_needs_camera_pos (GthreeMaterial *material)
{
  return TRUE;
}

static gboolean
gthree_mesh_standard_material_needs_view_matrix (GthreeMaterial *material)
{
  return TRUE;
}

static gboolean
gthree_mesh_standard_material_needs_lights (GthreeMaterial *material)
{
  return TRUE;
}

static void
gthree_mesh_standard_material_set_property (GObject *obj,
                                            guint prop_id,
                                            const GValue *value,
                                            GParamSpec *pspec)
{
  GthreeMeshStandardMaterial *standard = GTHREE_MESH_STANDARD_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_COLOR:
      gthree_mesh_standard_material_set_color (standard, g_value_get_boxed (value));
      break;

    case PROP_EMISSIVE_COLOR:
      gthree_mesh_standard_material_set_emissive_color (standard, g_value_get_boxed (value));
      break;

    case PROP_EMISSIVE_INTENSITY:
      gthree_mesh_standard_material_set_emissive_intensity (standard, g_value_get_float (value));
      break;

    case PROP_EMISSIVE_MAP:
      gthree_mesh_standard_material_set_emissive_map (standard, g_value_get_object (value));
      break;

    case PROP_ROUGHNESS:
      gthree_mesh_standard_material_set_roughness (standard, g_value_get_float (value));
      break;

    case PROP_METALNESS:
      gthree_mesh_standard_material_set_metalness (standard, g_value_get_float (value));
      break;

    case PROP_MAP:
      gthree_mesh_standard_material_set_map (standard, g_value_get_object (value));
      break;

    case PROP_LIGHT_MAP:
      gthree_mesh_standard_material_set_light_map (standard, g_value_get_object (value));
      break;

    case PROP_LIGHT_MAP_INTENSITY:
      gthree_mesh_standard_material_set_light_map_intensity (standard, g_value_get_float (value));
      break;

    case PROP_AO_MAP:
      gthree_mesh_standard_material_set_ao_map (standard, g_value_get_object (value));
      break;

    case PROP_AO_MAP_INTENSITY:
      gthree_mesh_standard_material_set_ao_map_intensity (standard, g_value_get_float (value));
      break;

    case PROP_BUMP_MAP:
      gthree_mesh_standard_material_set_bump_map (standard, g_value_get_object (value));
      break;

    case PROP_BUMP_SCALE:
      gthree_mesh_standard_material_set_bump_scale (standard, g_value_get_float (value));
      break;

    case PROP_NORMAL_MAP:
      gthree_mesh_standard_material_set_normal_map (standard, g_value_get_object (value));
      break;

    case PROP_NORMAL_MAP_TYPE:
      gthree_mesh_standard_material_set_normal_map_type (standard, g_value_get_enum (value));
      break;

    case PROP_NORMAL_SCALE:
      gthree_mesh_standard_material_set_normal_map_scale (standard, g_value_get_boxed (value));
      break;

    case PROP_DISPLACEMENT_MAP:
      gthree_mesh_standard_material_set_displacement_map (standard, g_value_get_object (value));
      break;

    case PROP_DISPLACEMENT_SCALE:
      gthree_mesh_standard_material_set_displacement_scale (standard, g_value_get_float (value));
      break;

    case PROP_DISPLACEMENT_BIAS:
      gthree_mesh_standard_material_set_displacement_bias (standard, g_value_get_float (value));
      break;

    case PROP_ROUGHNESS_MAP:
      gthree_mesh_standard_material_set_roughness_map (standard, g_value_get_object (value));
      break;

    case PROP_METALNESS_MAP:
      gthree_mesh_standard_material_set_metalness_map (standard, g_value_get_object (value));
      break;

    case PROP_ALPHA_MAP:
      gthree_mesh_standard_material_set_alpha_map (standard, g_value_get_object (value));
      break;

    case PROP_ENV_MAP:
      gthree_mesh_standard_material_set_env_map (standard, g_value_get_object (value));
      break;

    case PROP_ENV_MAP_INTENSITY:
      gthree_mesh_standard_material_set_env_map_intensity (standard, g_value_get_float (value));
      break;

    case PROP_REFRACTION_RATIO:
      gthree_mesh_standard_material_set_refraction_ratio (standard, g_value_get_float (value));
      break;

    case PROP_FLAT_SHADING:
      gthree_mesh_standard_material_set_flat_shading (GTHREE_MESH_STANDARD_MATERIAL (obj),
                                                      g_value_get_boolean (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_standard_material_get_property (GObject *obj,
                                            guint prop_id,
                                            GValue *value,
                                            GParamSpec *pspec)
{
  GthreeMeshStandardMaterial *standard = GTHREE_MESH_STANDARD_MATERIAL (obj);
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  switch (prop_id)
    {
    case PROP_COLOR:
      g_value_set_boxed (value, &priv->color);
      break;

    case PROP_EMISSIVE_COLOR:
      g_value_set_boxed (value, &priv->emissive);
      break;

    case PROP_EMISSIVE_MAP:
      g_value_set_object (value, priv->emissive_map);
      break;

    case PROP_EMISSIVE_INTENSITY:
      g_value_set_float (value, priv->emissive_intensity);
      break;

    case PROP_ROUGHNESS:
      g_value_set_float (value, priv->roughness);
      break;

    case PROP_METALNESS:
      g_value_set_float (value, priv->metalness);
      break;

    case PROP_MAP:
      g_value_set_object (value, priv->map);
      break;

    case PROP_LIGHT_MAP:
      g_value_set_object (value, priv->light_map);
      break;

    case PROP_LIGHT_MAP_INTENSITY:
      g_value_set_float (value, priv->light_map_intensity);
      break;

    case PROP_AO_MAP:
      g_value_set_object (value, priv->ao_map);
      break;

    case PROP_AO_MAP_INTENSITY:
      g_value_set_float (value, priv->ao_map_intensity);
      break;

    case PROP_BUMP_MAP:
      g_value_set_object (value, priv->bump.texture);
      break;

    case PROP_BUMP_SCALE:
      g_value_set_float (value, priv->bump.scale);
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

    case PROP_DISPLACEMENT_MAP:
      g_value_set_object (value, priv->displacement_map);
      break;

    case PROP_DISPLACEMENT_SCALE:
      g_value_set_float (value, priv->displacement_scale);
      break;

    case PROP_DISPLACEMENT_BIAS:
      g_value_set_float (value, priv->displacement_bias);
      break;

    case PROP_ROUGHNESS_MAP:
      g_value_set_object (value, priv->roughness_map);
      break;

    case PROP_METALNESS_MAP:
      g_value_set_object (value, priv->metalness_map);
      break;

    case PROP_ALPHA_MAP:
      g_value_set_object (value, priv->alpha_map);
      break;

    case PROP_ENV_MAP:
      g_value_set_object (value, priv->env_map);
      break;

    case PROP_ENV_MAP_INTENSITY:
      g_value_set_float (value, priv->env_map_intensity);
      break;

    case PROP_REFRACTION_RATIO:
      g_value_set_float (value, priv->refraction_ratio);
      break;

    case PROP_FLAT_SHADING:
      g_value_set_boolean (value, gthree_mesh_standard_material_get_flat_shading (
                                      GTHREE_MESH_STANDARD_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_standard_material_class_init (GthreeMeshStandardMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);

  gobject_class->finalize = gthree_mesh_standard_material_finalize;
  gobject_class->set_property = gthree_mesh_standard_material_set_property;
  gobject_class->get_property = gthree_mesh_standard_material_get_property;

  material_class->get_shader = gthree_mesh_standard_material_real_get_shader;
  material_class->get_env_map = gthree_mesh_standard_material_real_get_env_map;
  material_class->use_scene_environment = TRUE;
  material_class->prefilter_env_map = TRUE;
  material_class->set_params = gthree_mesh_standard_material_real_set_params;
  material_class->set_uniforms = gthree_mesh_standard_material_real_set_uniforms;
  material_class->needs_camera_pos = gthree_mesh_standard_material_needs_camera_pos;
  material_class->needs_view_matrix = gthree_mesh_standard_material_needs_view_matrix;
  material_class->needs_lights = gthree_mesh_standard_material_needs_lights;

  obj_props[PROP_COLOR] = g_param_spec_boxed ("color", "Color", "Color", GRAPHENE_TYPE_VEC3,
                                              G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_EMISSIVE_COLOR] =
      g_param_spec_boxed ("emissive-color", "Emissive Color", "Emissive", GRAPHENE_TYPE_VEC3,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_EMISSIVE_INTENSITY] = g_param_spec_float (
      "emissive-intensity", "Emissive intensity", "Emissive intensity", -G_MAXFLOAT, G_MAXFLOAT,
      1.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_EMISSIVE_MAP] =
      g_param_spec_object ("emissive-map", "Emissive map", "Emissive map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ROUGHNESS] = g_param_spec_float ("roughness", "Roughness", "Roughness", 0.f, 1.f,
                                                  1.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_METALNESS] = g_param_spec_float ("metalness", "Metalness", "Metalness", 0.f, 1.f,
                                                  0.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MAP] = g_param_spec_object ("map", "Map", "Map", GTHREE_TYPE_TEXTURE,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_LIGHT_MAP] =
      g_param_spec_object ("light-map", "Light map", "Light map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_LIGHT_MAP_INTENSITY] = g_param_spec_float (
      "light-map-intensity", "Light map intensity", "Light map intensity", -G_MAXFLOAT, G_MAXFLOAT,
      1.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_AO_MAP] = g_param_spec_object ("ao-map", "Ao map", "Ao map", GTHREE_TYPE_TEXTURE,
                                                G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_AO_MAP_INTENSITY] =
      g_param_spec_float ("ao-map-intensity", "Ao map intensity", "Ao map intensity", -G_MAXFLOAT,
                          G_MAXFLOAT, 1.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BUMP_MAP] =
      g_param_spec_object ("bump-map", "Bump map", "Bump map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BUMP_SCALE] =
      g_param_spec_float ("bump-scale", "Bump scale", "Bump scale", -G_MAXFLOAT, G_MAXFLOAT, 1.0f,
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
  obj_props[PROP_DISPLACEMENT_MAP] =
      g_param_spec_object ("displacement-map", "Displacement map", "Displacement map",
                           GTHREE_TYPE_TEXTURE, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DISPLACEMENT_SCALE] = g_param_spec_float (
      "displacement-scale", "Displacement scale", "Displacement scale", -G_MAXFLOAT, G_MAXFLOAT,
      1.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DISPLACEMENT_BIAS] = g_param_spec_float (
      "displacement-bias", "Displacement bias", "Displacement bias", -G_MAXFLOAT, G_MAXFLOAT, 0.0f,
      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ROUGHNESS_MAP] =
      g_param_spec_object ("roughness-map", "Roughness map", "Roughness map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_METALNESS_MAP] =
      g_param_spec_object ("metalness-map", "Metalness map", "Metalness map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALPHA_MAP] =
      g_param_spec_object ("alpha-map", "Alpha map", "Alpha map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ENV_MAP] =
      g_param_spec_object ("env-map", "Env Map", "Env Map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ENV_MAP_INTENSITY] = g_param_spec_float (
      "env-map-intensity", "Env map intensity", "Env map intensity", -G_MAXFLOAT, G_MAXFLOAT, 1.0f,
      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_REFRACTION_RATIO] =
      g_param_spec_float ("refraction-ratio", "Refraction Ratio", "Refraction Ratio", 0.f, 1.f,
                          0.98f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_FLAT_SHADING] =
      g_param_spec_boolean ("flat-shading", "Flat shading", "Flat shading", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

const graphene_vec3_t *
gthree_mesh_standard_material_get_emissive_color (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return &priv->emissive;
}

void
gthree_mesh_standard_material_set_emissive_color (GthreeMeshStandardMaterial *standard,
                                                  const graphene_vec3_t *color)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->emissive = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_EMISSIVE_COLOR]);
}

/**
 * gthree_mesh_standard_material_get_emissive_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_emissive_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->emissive_map;
}

/**
 * gthree_mesh_standard_material_set_emissive_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the emissive color texture, or `NULL` to remove it
 *
 * Multiplies the material's emissive color and intensity by the sampled color. Use a nonzero
 * emissive color to make the map visible.
 */
void
gthree_mesh_standard_material_set_emissive_map (GthreeMeshStandardMaterial *standard,
                                                GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->emissive_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_EMISSIVE_MAP]);
    }
}

float
gthree_mesh_standard_material_get_emissive_intensity (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->emissive_intensity;
}

/**
 * gthree_mesh_standard_material_set_emissive_intensity:
 * @standard: a standard mesh material
 * @value: the multiplier for the emissive color
 *
 * Scales the light emitted by the surface in its shading, including the emissive map if
 * present. Values above one can be used for high dynamic range emission.
 */
void
gthree_mesh_standard_material_set_emissive_intensity (GthreeMeshStandardMaterial *standard,
                                                      float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->emissive_intensity = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_EMISSIVE_INTENSITY]);
}

float
gthree_mesh_standard_material_get_refraction_ratio (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->refraction_ratio;
}

void
gthree_mesh_standard_material_set_refraction_ratio (GthreeMeshStandardMaterial *standard,
                                                    float ratio)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->refraction_ratio = ratio;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_REFRACTION_RATIO]);
}

const graphene_vec3_t *
gthree_mesh_standard_material_get_color (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return &priv->color;
}

/**
 * gthree_mesh_standard_material_set_color:
 * @standard: a standard mesh material
 * @color: the base color in linear sRGB
 *
 * Sets the base color. When a base color map is present, its sampled color multiplies
 * @color.
 */
void
gthree_mesh_standard_material_set_color (GthreeMeshStandardMaterial *standard,
                                         const graphene_vec3_t *color)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (graphene_vec3_equal (color, &priv->color))
    return;

  priv->color = *color;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_COLOR]);
}

/**
 * gthree_mesh_standard_material_set_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the base color texture, or `NULL` to remove it
 *
 * Sets a texture that modulates the material's color and can supply alpha for blending or
 * cutout rendering. Use the texture's color encoding, usually %GTHREE_ENCODING_FORMAT_SRGB.
 */
void
gthree_mesh_standard_material_set_map (GthreeMeshStandardMaterial *standard, GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_MAP]);
    }
}

/**
 * gthree_mesh_standard_material_get_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->map;
}

/**
 * gthree_mesh_standard_material_set_env_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the material's environment texture, or `NULL` to remove it
 *
 * Sets a material-specific environment for image-based lighting. With no override, the
 * material can use the scene environment. Set the texture mapping to match its projection,
 * such as equirectangular reflection for a panorama.
 */
void
gthree_mesh_standard_material_set_env_map (GthreeMeshStandardMaterial *standard,
                                           GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->env_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_ENV_MAP]);
    }
}

/**
 * gthree_mesh_standard_material_get_env_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_env_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->env_map;
}

float
gthree_mesh_standard_material_get_roughness (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->roughness;
}

/**
 * gthree_mesh_standard_material_set_roughness:
 * @standard: a standard mesh material
 * @ratio: roughness between zero and one
 *
 * Controls how broad specular reflections are. Lower values produce sharper reflections. The
 * roughness map, if set, multiplies this value.
 */
void
gthree_mesh_standard_material_set_roughness (GthreeMeshStandardMaterial *standard, float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->roughness = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_ROUGHNESS]);
}

float
gthree_mesh_standard_material_get_metalness (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->metalness;
}

/**
 * gthree_mesh_standard_material_set_metalness:
 * @standard: a standard mesh material
 * @value: metalness between zero and one
 *
 * Blends between dielectric shading at zero and metallic shading at one. Use intermediate
 * values for mixtures or transitions across a surface.
 */
void
gthree_mesh_standard_material_set_metalness (GthreeMeshStandardMaterial *standard, float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->metalness = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_METALNESS]);
}

/**
 * gthree_mesh_standard_material_get_light_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_light_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->light_map;
}

void
gthree_mesh_standard_material_set_light_map (GthreeMeshStandardMaterial *standard,
                                             GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->light_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_LIGHT_MAP]);
    }
}

float
gthree_mesh_standard_material_get_light_map_intensity (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->light_map_intensity;
}

void
gthree_mesh_standard_material_set_light_map_intensity (GthreeMeshStandardMaterial *standard,
                                                       float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->light_map_intensity = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_LIGHT_MAP_INTENSITY]);
}

/**
 * gthree_mesh_standard_material_get_ao_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_ao_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->ao_map;
}

/**
 * gthree_mesh_standard_material_set_ao_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the ambient occlusion texture, or `NULL` to remove it
 *
 * Uses the red channel to attenuate indirect lighting. Select the UV set used by the baked
 * map with gthree_texture_set_channel().
 */
void
gthree_mesh_standard_material_set_ao_map (GthreeMeshStandardMaterial *standard,
                                          GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->ao_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_AO_MAP]);
    }
}

float
gthree_mesh_standard_material_get_ao_map_intensity (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->ao_map_intensity;
}

void
gthree_mesh_standard_material_set_ao_map_intensity (GthreeMeshStandardMaterial *standard,
                                                    float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->ao_map_intensity = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_AO_MAP_INTENSITY]);
}

/**
 * gthree_mesh_standard_material_get_bump_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_bump_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->bump.texture;
}

/**
 * gthree_mesh_standard_material_set_bump_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the height texture, or `NULL` to remove it
 *
 * Uses differences in the sampled height to perturb the lighting normal. Use
 * gthree_mesh_standard_material_set_bump_scale() to control the effect.
 */
void
gthree_mesh_standard_material_set_bump_map (GthreeMeshStandardMaterial *standard,
                                            GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->bump.texture, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_BUMP_MAP]);
    }
}

float
gthree_mesh_standard_material_get_bump_scale (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->bump.scale;
}

void
gthree_mesh_standard_material_set_bump_scale (GthreeMeshStandardMaterial *standard, float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->bump.scale = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_BUMP_SCALE]);
}

/**
 * gthree_mesh_standard_material_get_normal_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_normal_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->normal.texture;
}

/**
 * gthree_mesh_standard_material_set_normal_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the normal texture, or `NULL` to remove it
 *
 * Perturbs the shading normal using the map's RGB values. Use a linear texture. The normal
 * map type determines whether the vectors are interpreted in tangent or object space.
 */
void
gthree_mesh_standard_material_set_normal_map (GthreeMeshStandardMaterial *standard,
                                              GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->normal.texture, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_NORMAL_MAP]);
    }
}

GthreeNormalMapType
gthree_mesh_standard_material_get_normal_map_type (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->normal_map_type;
}

void
gthree_mesh_standard_material_set_normal_map_type (GthreeMeshStandardMaterial *standard,
                                                   GthreeNormalMapType type)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->normal_map_type = type;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_NORMAL_MAP_TYPE]);
}

const graphene_vec2_t *
gthree_mesh_standard_material_get_normal_map_scale (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return &priv->normal.scale;
}

void
gthree_mesh_standard_material_set_normal_map_scale (GthreeMeshStandardMaterial *standard,
                                                    graphene_vec2_t *scale)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->normal.scale = *scale;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_NORMAL_SCALE]);
}

/**
 * gthree_mesh_standard_material_get_displacement_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_displacement_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->displacement_map;
}

/**
 * gthree_mesh_standard_material_set_displacement_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the displacement texture, or `NULL` to remove it
 *
 * Moves vertices along their normals using the map's red channel, the displacement scale and
 * the displacement bias. The geometry needs enough vertices to represent the variation.
 * Supply bounds that cover the displaced shape if needed for culling.
 */
void
gthree_mesh_standard_material_set_displacement_map (GthreeMeshStandardMaterial *standard,
                                                    GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->displacement_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_DISPLACEMENT_MAP]);
    }
}

float
gthree_mesh_standard_material_get_displacement_scale (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->displacement_scale;
}

void
gthree_mesh_standard_material_set_displacement_scale (GthreeMeshStandardMaterial *standard,
                                                      float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->displacement_scale = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_DISPLACEMENT_SCALE]);
}

float
gthree_mesh_standard_material_get_displacement_bias (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->displacement_bias;
}

void
gthree_mesh_standard_material_set_displacement_bias (GthreeMeshStandardMaterial *standard,
                                                     float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->displacement_bias = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_DISPLACEMENT_BIAS]);
}

/**
 * gthree_mesh_standard_material_get_roughness_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_roughness_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->roughness_map;
}

/**
 * gthree_mesh_standard_material_set_roughness_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the roughness texture, or `NULL` to remove it
 *
 * Multiplies the material roughness by the texture's green channel. Use a linear texture so
 * the channel is read as numeric data.
 */
void
gthree_mesh_standard_material_set_roughness_map (GthreeMeshStandardMaterial *standard,
                                                 GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->roughness_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_ROUGHNESS_MAP]);
    }
}

/**
 * gthree_mesh_standard_material_get_metalness_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_metalness_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->metalness_map;
}

/**
 * gthree_mesh_standard_material_set_metalness_map:
 * @standard: a standard mesh material
 * @texture: (nullable): the metalness texture, or `NULL` to remove it
 *
 * Multiplies the material metalness by the texture's blue channel. A single packed texture
 * can provide both roughness and metalness.
 */
void
gthree_mesh_standard_material_set_metalness_map (GthreeMeshStandardMaterial *standard,
                                                 GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->metalness_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_METALNESS_MAP]);
    }
}

/**
 * gthree_mesh_standard_material_get_alpha_map:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_mesh_standard_material_get_alpha_map (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->alpha_map;
}

void
gthree_mesh_standard_material_set_alpha_map (GthreeMeshStandardMaterial *standard,
                                             GthreeTexture *texture)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  if (g_set_object (&priv->alpha_map, texture))
    {
      gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

      g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_ALPHA_MAP]);
    }
}

float
gthree_mesh_standard_material_get_env_map_intensity (GthreeMeshStandardMaterial *standard)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  return priv->env_map_intensity;
}

/**
 * gthree_mesh_standard_material_set_env_map_intensity:
 * @standard: a standard mesh material
 * @value: the multiplier for the material's environment map
 *
 * Scales light from the material-specific environment. When the material uses the scene
 * environment, gthree_scene_set_environment_intensity() controls its intensity.
 */
void
gthree_mesh_standard_material_set_env_map_intensity (GthreeMeshStandardMaterial *standard,
                                                     float value)
{
  GthreeMeshStandardMaterialPrivate *priv =
      gthree_mesh_standard_material_get_instance_private (standard);

  priv->env_map_intensity = value;

  gthree_material_set_needs_update (GTHREE_MATERIAL (standard));

  g_object_notify_by_pspec (G_OBJECT (standard), obj_props[PROP_ENV_MAP_INTENSITY]);
}

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshStandardMaterial,
                                  gthree_mesh_standard_material,
                                  gboolean,
                                  flat_shading,
                                  flat_shading,
                                  PROP_FLAT_SHADING)

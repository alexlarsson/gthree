#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <epoxy/gl.h>

#include "gthreemeshdistancematerial.h"
#include "gthreecamera.h"
#include "gthreeprivate.h"

typedef struct {
  graphene_vec3_t reference_point;
  float nearDistance;
  float farDistance;

  GthreeTexture *map;
  GthreeTexture *alpha_map;
  GthreeTexture *displacement_map;
  float displacement_scale;
  float displacement_bias;
} GthreeMeshDistanceMaterialPrivate;

enum {
  PROP_0,
  PROP_MAP,
  PROP_ALPHA_MAP,
  PROP_DISPLACEMENT_MAP,
  PROP_DISPLACEMENT_SCALE,
  PROP_DISPLACEMENT_BIAS,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshDistanceMaterial,
                            gthree_mesh_distance_material,
                            GTHREE_TYPE_MESH_MATERIAL);

GthreeMeshDistanceMaterial *
gthree_mesh_distance_material_new (void)
{
  GthreeMeshDistanceMaterial *material;

  material = g_object_new (gthree_mesh_distance_material_get_type (), NULL);

  return material;
}

static void
gthree_mesh_distance_material_init (GthreeMeshDistanceMaterial *distance)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  graphene_vec3_init (&priv->reference_point, 0, 0, 0);
  priv->nearDistance = 1;
  priv->farDistance = 1000;
  gthree_material_set_fog (GTHREE_MATERIAL (distance), FALSE);
  priv->displacement_scale = 1;
}

static void
gthree_mesh_distance_material_finalize (GObject *obj)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (GTHREE_MESH_DISTANCE_MATERIAL (obj));

  g_clear_object (&priv->map);
  g_clear_object (&priv->alpha_map);
  g_clear_object (&priv->displacement_map);
  G_OBJECT_CLASS (gthree_mesh_distance_material_parent_class)->finalize (obj);
}

static GthreeShader *
gthree_mesh_distance_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("distanceRGBA");
}

static void
gthree_mesh_distance_material_real_set_params (GthreeMaterial *material,
                                               GthreeProgramParameters *params)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (GTHREE_MESH_DISTANCE_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_mesh_distance_material_parent_class)->set_params (material, params);
  params->map = priv->map != NULL;
  if (params->map)
    params->map_channel = gthree_texture_get_channel (priv->map);
  params->alpha_map = priv->alpha_map != NULL;
  if (params->alpha_map)
    params->alpha_map_channel = gthree_texture_get_channel (priv->alpha_map);
  params->displacement_map = priv->displacement_map != NULL;
  if (params->displacement_map)
    params->displacement_map_channel = gthree_texture_get_channel (priv->displacement_map);
}

static void
gthree_mesh_distance_material_real_set_uniforms (GthreeMaterial *material,
                                                 GthreeUniforms *uniforms,
                                                 GthreeCamera *camera,
                                                 GthreeRenderer *renderer)
{
  GthreeMeshDistanceMaterial *distance = GTHREE_MESH_DISTANCE_MATERIAL (material);
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (nearDistance), priv->nearDistance);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (farDistance), priv->farDistance);
  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (referencePosition), &priv->reference_point);

  GTHREE_MATERIAL_CLASS (gthree_mesh_distance_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->alpha_map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (displacementMap), priv->displacement_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementScale), priv->displacement_scale);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementBias), priv->displacement_bias);
}

const graphene_vec3_t *
gthree_mesh_distance_material_get_reference_point (GthreeMeshDistanceMaterial *distance)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  return &priv->reference_point;
}

void
gthree_mesh_distance_material_set_reference_point (GthreeMeshDistanceMaterial *distance,
                                                   const graphene_vec3_t *ref_point)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  priv->reference_point = *ref_point;
}

float
gthree_mesh_distance_material_get_near_distance (GthreeMeshDistanceMaterial *distance)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  return priv->nearDistance;
}

void
gthree_mesh_distance_material_set_near_distance (GthreeMeshDistanceMaterial *distance,
                                                 float near_distance)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  priv->nearDistance = near_distance;
}

float
gthree_mesh_distance_material_get_far_distance (GthreeMeshDistanceMaterial *distance)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  return priv->farDistance;
}

void
gthree_mesh_distance_material_set_far_distance (GthreeMeshDistanceMaterial *distance,
                                                float far_distance)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (distance);

  priv->farDistance = far_distance;
}

static void
gthree_mesh_distance_material_copy (GthreeMaterial *material, GthreeMaterial *source)
{
  GthreeMeshDistanceMaterialPrivate *priv =
      gthree_mesh_distance_material_get_instance_private (GTHREE_MESH_DISTANCE_MATERIAL (material));
  GthreeMeshDistanceMaterialPrivate *source_priv =
      gthree_mesh_distance_material_get_instance_private (GTHREE_MESH_DISTANCE_MATERIAL (source));
  GTHREE_MATERIAL_CLASS (gthree_mesh_distance_material_parent_class)->copy (material, source);
  priv->reference_point = source_priv->reference_point;
  priv->nearDistance = source_priv->nearDistance;
  priv->farDistance = source_priv->farDistance;
}

static void
gthree_mesh_distance_material_set_property (GObject *obj,
                                            guint prop_id,
                                            const GValue *value,
                                            GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_MAP:
      gthree_mesh_distance_material_set_map (GTHREE_MESH_DISTANCE_MATERIAL (obj),
                                             g_value_get_object (value));
      break;
    case PROP_ALPHA_MAP:
      gthree_mesh_distance_material_set_alpha_map (GTHREE_MESH_DISTANCE_MATERIAL (obj),
                                                   g_value_get_object (value));
      break;
    case PROP_DISPLACEMENT_MAP:
      gthree_mesh_distance_material_set_displacement_map (GTHREE_MESH_DISTANCE_MATERIAL (obj),
                                                          g_value_get_object (value));
      break;
    case PROP_DISPLACEMENT_SCALE:
      gthree_mesh_distance_material_set_displacement_scale (GTHREE_MESH_DISTANCE_MATERIAL (obj),
                                                            g_value_get_float (value));
      break;
    case PROP_DISPLACEMENT_BIAS:
      gthree_mesh_distance_material_set_displacement_bias (GTHREE_MESH_DISTANCE_MATERIAL (obj),
                                                           g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_distance_material_get_property (GObject *obj,
                                            guint prop_id,
                                            GValue *value,
                                            GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_MAP:
      g_value_set_object (
          value, gthree_mesh_distance_material_get_map (GTHREE_MESH_DISTANCE_MATERIAL (obj)));
      break;
    case PROP_ALPHA_MAP:
      g_value_set_object (
          value, gthree_mesh_distance_material_get_alpha_map (GTHREE_MESH_DISTANCE_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_MAP:
      g_value_set_object (value, gthree_mesh_distance_material_get_displacement_map (
                                     GTHREE_MESH_DISTANCE_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_SCALE:
      g_value_set_float (value, gthree_mesh_distance_material_get_displacement_scale (
                                    GTHREE_MESH_DISTANCE_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_BIAS:
      g_value_set_float (value, gthree_mesh_distance_material_get_displacement_bias (
                                    GTHREE_MESH_DISTANCE_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_distance_material_class_init (GthreeMeshDistanceMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->set_property = gthree_mesh_distance_material_set_property;
  gobject_class->get_property = gthree_mesh_distance_material_get_property;

  G_OBJECT_CLASS (klass)->finalize = gthree_mesh_distance_material_finalize;
  GTHREE_MATERIAL_CLASS (klass)->copy = gthree_mesh_distance_material_copy;
  GTHREE_MATERIAL_CLASS (klass)->get_shader = gthree_mesh_distance_material_real_get_shader;
  GTHREE_MATERIAL_CLASS (klass)->set_params = gthree_mesh_distance_material_real_set_params;
  GTHREE_MATERIAL_CLASS (klass)->set_uniforms = gthree_mesh_distance_material_real_set_uniforms;
  obj_props[PROP_MAP] =
      g_param_spec_object ("map", "Map", "Map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ALPHA_MAP] =
      g_param_spec_object ("alpha-map", "Alpha map", "Alpha map", GTHREE_TYPE_TEXTURE,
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

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshDistanceMaterial,
                                   gthree_mesh_distance_material,
                                   map,
                                   map,
                                   PROP_MAP)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshDistanceMaterial,
                                   gthree_mesh_distance_material,
                                   alpha_map,
                                   alpha_map,
                                   PROP_ALPHA_MAP)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshDistanceMaterial,
                                   gthree_mesh_distance_material,
                                   displacement_map,
                                   displacement_map,
                                   PROP_DISPLACEMENT_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshDistanceMaterial,
                                  gthree_mesh_distance_material,
                                  float,
                                  displacement_scale,
                                  displacement_scale,
                                  PROP_DISPLACEMENT_SCALE)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshDistanceMaterial,
                                  gthree_mesh_distance_material,
                                  float,
                                  displacement_bias,
                                  displacement_bias,
                                  PROP_DISPLACEMENT_BIAS)

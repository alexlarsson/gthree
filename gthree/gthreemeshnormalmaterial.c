#include <graphene-gobject.h>
#include "gthreetypebuiltins.h"
#include "gthreeprivate.h"
#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <epoxy/gl.h>

#include "gthreemeshnormalmaterial.h"

typedef struct {
  GthreeBumpMap bump;
  GthreeNormalMap normal;
  GthreeNormalMapType normal_map_type;
  GthreeTexture *displacement_map;
  float displacement_scale;
  float displacement_bias;
  gboolean flat_shading;
} GthreeMeshNormalMaterialPrivate;

enum {
  PROP_0,
  PROP_BUMP_MAP,
  PROP_BUMP_SCALE,
  PROP_NORMAL_MAP,
  PROP_NORMAL_MAP_TYPE,
  PROP_NORMAL_SCALE,
  PROP_DISPLACEMENT_MAP,
  PROP_DISPLACEMENT_SCALE,
  PROP_DISPLACEMENT_BIAS,
  PROP_FLAT_SHADING,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshNormalMaterial,
                            gthree_mesh_normal_material,
                            GTHREE_TYPE_MESH_MATERIAL);

GthreeMeshNormalMaterial *
gthree_mesh_normal_material_new (void)
{
  GthreeMeshNormalMaterial *material;

  material = g_object_new (gthree_mesh_normal_material_get_type (), NULL);

  return material;
}

static void
gthree_mesh_normal_material_init (GthreeMeshNormalMaterial *normal)
{
  GthreeMeshNormalMaterialPrivate *priv =
      gthree_mesh_normal_material_get_instance_private (GTHREE_MESH_NORMAL_MATERIAL (normal));

  gthree_material_set_fog (GTHREE_MATERIAL (normal), FALSE);
  priv->bump.scale = 1;
  priv->normal_map_type = GTHREE_NORMAL_MAP_TYPE_TANGENT_SPACE;
  graphene_vec2_init (&priv->normal.scale, 1, 1);
  priv->displacement_scale = 1;
}

static void
gthree_mesh_normal_material_finalize (GObject *obj)
{
  GthreeMeshNormalMaterialPrivate *priv =
      gthree_mesh_normal_material_get_instance_private (GTHREE_MESH_NORMAL_MATERIAL (obj));

  g_clear_object (&priv->bump.texture);
  g_clear_object (&priv->normal.texture);
  g_clear_object (&priv->displacement_map);
  G_OBJECT_CLASS (gthree_mesh_normal_material_parent_class)->finalize (obj);
}

static GthreeShader *
gthree_mesh_normal_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("normal");
}

static void
gthree_mesh_normal_material_real_set_params (GthreeMaterial *material,
                                             GthreeProgramParameters *params)
{
  GthreeMeshNormalMaterialPrivate *priv =
      gthree_mesh_normal_material_get_instance_private (GTHREE_MESH_NORMAL_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_mesh_normal_material_parent_class)->set_params (material, params);
  gthree_bump_map_set_params (&priv->bump, GTHREE_MESH_MATERIAL (material), params);
  gthree_normal_map_set_params (&priv->normal, priv->normal_map_type, params);
  params->displacement_map = priv->displacement_map != NULL;
  if (params->displacement_map)
    params->displacement_map_channel = gthree_texture_get_channel (priv->displacement_map);
  params->flat_shading = priv->flat_shading;
}

static void
gthree_mesh_normal_material_real_set_uniforms (GthreeMaterial *material,
                                               GthreeUniforms *uniforms,
                                               GthreeCamera *camera,
                                               GthreeRenderer *renderer)
{
  GthreeMeshNormalMaterialPrivate *priv =
      gthree_mesh_normal_material_get_instance_private (GTHREE_MESH_NORMAL_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_mesh_normal_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  gthree_bump_map_set_uniforms (&priv->bump, material, uniforms);
  gthree_normal_map_set_uniforms (&priv->normal, material, uniforms, GTHREE_QUARK (normalMap),
                                  GTHREE_QUARK (normalScale));
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (displacementMap), priv->displacement_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementScale), priv->displacement_scale);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementBias), priv->displacement_bias);
}

static void
gthree_mesh_normal_material_set_property (GObject *obj,
                                          guint prop_id,
                                          const GValue *value,
                                          GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_BUMP_MAP:
      gthree_mesh_normal_material_set_bump_map (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                g_value_get_object (value));
      break;
    case PROP_BUMP_SCALE:
      gthree_mesh_normal_material_set_bump_scale (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                  g_value_get_float (value));
      break;
    case PROP_NORMAL_MAP:
      gthree_mesh_normal_material_set_normal_map (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                  g_value_get_object (value));
      break;
    case PROP_NORMAL_MAP_TYPE:
      gthree_mesh_normal_material_set_normal_map_type (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                       g_value_get_enum (value));
      break;
    case PROP_NORMAL_SCALE:
      gthree_mesh_normal_material_set_normal_scale (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                    g_value_get_boxed (value));
      break;
    case PROP_DISPLACEMENT_MAP:
      gthree_mesh_normal_material_set_displacement_map (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                        g_value_get_object (value));
      break;
    case PROP_DISPLACEMENT_SCALE:
      gthree_mesh_normal_material_set_displacement_scale (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                          g_value_get_float (value));
      break;
    case PROP_DISPLACEMENT_BIAS:
      gthree_mesh_normal_material_set_displacement_bias (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                         g_value_get_float (value));
      break;
    case PROP_FLAT_SHADING:
      gthree_mesh_normal_material_set_flat_shading (GTHREE_MESH_NORMAL_MATERIAL (obj),
                                                    g_value_get_boolean (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_normal_material_get_property (GObject *obj,
                                          guint prop_id,
                                          GValue *value,
                                          GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_BUMP_MAP:
      g_value_set_object (
          value, gthree_mesh_normal_material_get_bump_map (GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_BUMP_SCALE:
      g_value_set_float (
          value, gthree_mesh_normal_material_get_bump_scale (GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_NORMAL_MAP:
      g_value_set_object (
          value, gthree_mesh_normal_material_get_normal_map (GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_NORMAL_MAP_TYPE:
      g_value_set_enum (value, gthree_mesh_normal_material_get_normal_map_type (
                                   GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_NORMAL_SCALE:
      g_value_set_boxed (
          value, gthree_mesh_normal_material_get_normal_scale (GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_MAP:
      g_value_set_object (value, gthree_mesh_normal_material_get_displacement_map (
                                     GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_SCALE:
      g_value_set_float (value, gthree_mesh_normal_material_get_displacement_scale (
                                    GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_BIAS:
      g_value_set_float (value, gthree_mesh_normal_material_get_displacement_bias (
                                    GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    case PROP_FLAT_SHADING:
      g_value_set_boolean (
          value, gthree_mesh_normal_material_get_flat_shading (GTHREE_MESH_NORMAL_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_normal_material_class_init (GthreeMeshNormalMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->set_property = gthree_mesh_normal_material_set_property;
  gobject_class->get_property = gthree_mesh_normal_material_get_property;

  G_OBJECT_CLASS (klass)->finalize = gthree_mesh_normal_material_finalize;
  GTHREE_MATERIAL_CLASS (klass)->get_shader = gthree_mesh_normal_material_real_get_shader;
  GTHREE_MATERIAL_CLASS (klass)->set_params = gthree_mesh_normal_material_real_set_params;
  GTHREE_MATERIAL_CLASS (klass)->set_uniforms = gthree_mesh_normal_material_real_set_uniforms;
  obj_props[PROP_BUMP_MAP] =
      g_param_spec_object ("bump-map", "Bump map", "Bump map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_BUMP_SCALE] =
      g_param_spec_float ("bump-scale", "Bump scale", "Bump scale", -G_MAXFLOAT, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NORMAL_MAP] =
      g_param_spec_object ("normal-map", "Normal map", "Normal map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NORMAL_MAP_TYPE] =
      g_param_spec_enum ("normal-map-type", "Normal map type", "Normal map type",
                         GTHREE_TYPE_NORMAL_MAP_TYPE, GTHREE_NORMAL_MAP_TYPE_TANGENT_SPACE,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NORMAL_SCALE] =
      g_param_spec_boxed ("normal-scale", "Normal scale", "Normal scale", GRAPHENE_TYPE_VEC2,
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
  obj_props[PROP_FLAT_SHADING] =
      g_param_spec_boolean ("flat-shading", "Flat shading", "Flat shading", FALSE,
                            G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GthreeShadingType
gthree_mesh_normal_material_get_shading_type (GthreeMeshNormalMaterial *normal)
{
  return gthree_mesh_normal_material_get_flat_shading (normal) ? GTHREE_SHADING_FLAT
                                                               : GTHREE_SHADING_SMOOTH;
}

void
gthree_mesh_normal_material_set_shading_type (GthreeMeshNormalMaterial *normal,
                                              GthreeShadingType shading_type)
{
  gthree_mesh_normal_material_set_flat_shading (normal, shading_type == GTHREE_SHADING_FLAT);
}

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshNormalMaterial,
                                   gthree_mesh_normal_material,
                                   bump_map,
                                   bump.texture,
                                   PROP_BUMP_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshNormalMaterial,
                                  gthree_mesh_normal_material,
                                  float,
                                  bump_scale,
                                  bump.scale,
                                  PROP_BUMP_SCALE)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshNormalMaterial,
                                   gthree_mesh_normal_material,
                                   normal_map,
                                   normal.texture,
                                   PROP_NORMAL_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshNormalMaterial,
                                  gthree_mesh_normal_material,
                                  GthreeNormalMapType,
                                  normal_map_type,
                                  normal_map_type,
                                  PROP_NORMAL_MAP_TYPE)
GTHREE_MATERIAL_VECTOR_ACCESSORS (GthreeMeshNormalMaterial,
                                  gthree_mesh_normal_material,
                                  vec2,
                                  normal_scale,
                                  normal.scale,
                                  PROP_NORMAL_SCALE)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshNormalMaterial,
                                   gthree_mesh_normal_material,
                                   displacement_map,
                                   displacement_map,
                                   PROP_DISPLACEMENT_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshNormalMaterial,
                                  gthree_mesh_normal_material,
                                  float,
                                  displacement_scale,
                                  displacement_scale,
                                  PROP_DISPLACEMENT_SCALE)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshNormalMaterial,
                                  gthree_mesh_normal_material,
                                  float,
                                  displacement_bias,
                                  displacement_bias,
                                  PROP_DISPLACEMENT_BIAS)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshNormalMaterial,
                                  gthree_mesh_normal_material,
                                  gboolean,
                                  flat_shading,
                                  flat_shading,
                                  PROP_FLAT_SHADING)

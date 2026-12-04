#include "gthreetypebuiltins.h"
#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <epoxy/gl.h>

#include "gthreemeshdepthmaterial.h"
#include "gthreecamera.h"
#include "gthreeprivate.h"

typedef struct {
  GthreeTexture *map;
  GthreeTexture *alpha_map;
  GthreeTexture *displacement_map;
  float displacement_scale;
  float displacement_bias;
  GthreeDepthPackingFormat depth_packing_format;
} GthreeMeshDepthMaterialPrivate;

enum {
  PROP_0,
  PROP_MAP,
  PROP_ALPHA_MAP,
  PROP_DISPLACEMENT_MAP,
  PROP_DISPLACEMENT_SCALE,
  PROP_DISPLACEMENT_BIAS,
  PROP_DEPTH_PACKING_FORMAT,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshDepthMaterial,
                            gthree_mesh_depth_material,
                            GTHREE_TYPE_MESH_MATERIAL);

GthreeMeshDepthMaterial *
gthree_mesh_depth_material_new (void)
{
  GthreeMeshDepthMaterial *material;

  material = g_object_new (gthree_mesh_depth_material_get_type (), NULL);

  return material;
}

static void
gthree_mesh_depth_material_init (GthreeMeshDepthMaterial *depth)
{
  GthreeMeshDepthMaterialPrivate *priv = gthree_mesh_depth_material_get_instance_private (depth);
  priv->depth_packing_format = GTHREE_DEPTH_PACKING_FORMAT_BASIC;

  gthree_material_set_fog (GTHREE_MATERIAL (depth), FALSE);
  priv->displacement_scale = 1;
}

static void
gthree_mesh_depth_material_finalize (GObject *obj)
{
  GthreeMeshDepthMaterialPrivate *priv =
      gthree_mesh_depth_material_get_instance_private (GTHREE_MESH_DEPTH_MATERIAL (obj));

  g_clear_object (&priv->map);
  g_clear_object (&priv->alpha_map);
  g_clear_object (&priv->displacement_map);
  G_OBJECT_CLASS (gthree_mesh_depth_material_parent_class)->finalize (obj);
}

static GthreeShader *
gthree_mesh_depth_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("depth");
}

static void
gthree_mesh_depth_material_real_set_params (GthreeMaterial *material,
                                            GthreeProgramParameters *params)
{
  GthreeMeshDepthMaterial *depth = GTHREE_MESH_DEPTH_MATERIAL (material);
  GthreeMeshDepthMaterialPrivate *priv = gthree_mesh_depth_material_get_instance_private (depth);

  params->depth_packing = 1 + priv->depth_packing_format;

  GTHREE_MATERIAL_CLASS (gthree_mesh_depth_material_parent_class)->set_params (material, params);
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
gthree_mesh_depth_material_real_set_uniforms (GthreeMaterial *material,
                                              GthreeUniforms *uniforms,
                                              GthreeCamera *camera,
                                              GthreeRenderer *renderer)
{
  GthreeMeshDepthMaterialPrivate *priv =
      gthree_mesh_depth_material_get_instance_private (GTHREE_MESH_DEPTH_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_mesh_depth_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->alpha_map);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (displacementMap), priv->displacement_map);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementScale), priv->displacement_scale);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (displacementBias), priv->displacement_bias);
}

static void
gthree_mesh_depth_material_set_property (GObject *obj,
                                         guint prop_id,
                                         const GValue *value,
                                         GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_MAP:
      gthree_mesh_depth_material_set_map (GTHREE_MESH_DEPTH_MATERIAL (obj),
                                          g_value_get_object (value));
      break;
    case PROP_ALPHA_MAP:
      gthree_mesh_depth_material_set_alpha_map (GTHREE_MESH_DEPTH_MATERIAL (obj),
                                                g_value_get_object (value));
      break;
    case PROP_DISPLACEMENT_MAP:
      gthree_mesh_depth_material_set_displacement_map (GTHREE_MESH_DEPTH_MATERIAL (obj),
                                                       g_value_get_object (value));
      break;
    case PROP_DISPLACEMENT_SCALE:
      gthree_mesh_depth_material_set_displacement_scale (GTHREE_MESH_DEPTH_MATERIAL (obj),
                                                         g_value_get_float (value));
      break;
    case PROP_DISPLACEMENT_BIAS:
      gthree_mesh_depth_material_set_displacement_bias (GTHREE_MESH_DEPTH_MATERIAL (obj),
                                                        g_value_get_float (value));
      break;
    case PROP_DEPTH_PACKING_FORMAT:
      gthree_mesh_depth_material_set_depth_packing_format (GTHREE_MESH_DEPTH_MATERIAL (obj),
                                                           g_value_get_enum (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_depth_material_get_property (GObject *obj,
                                         guint prop_id,
                                         GValue *value,
                                         GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_MAP:
      g_value_set_object (value,
                          gthree_mesh_depth_material_get_map (GTHREE_MESH_DEPTH_MATERIAL (obj)));
      break;
    case PROP_ALPHA_MAP:
      g_value_set_object (
          value, gthree_mesh_depth_material_get_alpha_map (GTHREE_MESH_DEPTH_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_MAP:
      g_value_set_object (value, gthree_mesh_depth_material_get_displacement_map (
                                     GTHREE_MESH_DEPTH_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_SCALE:
      g_value_set_float (value, gthree_mesh_depth_material_get_displacement_scale (
                                    GTHREE_MESH_DEPTH_MATERIAL (obj)));
      break;
    case PROP_DISPLACEMENT_BIAS:
      g_value_set_float (value, gthree_mesh_depth_material_get_displacement_bias (
                                    GTHREE_MESH_DEPTH_MATERIAL (obj)));
      break;
    case PROP_DEPTH_PACKING_FORMAT:
      g_value_set_enum (value, gthree_mesh_depth_material_get_depth_packing_format (
                                   GTHREE_MESH_DEPTH_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_depth_material_class_init (GthreeMeshDepthMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->set_property = gthree_mesh_depth_material_set_property;
  gobject_class->get_property = gthree_mesh_depth_material_get_property;

  G_OBJECT_CLASS (klass)->finalize = gthree_mesh_depth_material_finalize;
  GTHREE_MATERIAL_CLASS (klass)->get_shader = gthree_mesh_depth_material_real_get_shader;
  GTHREE_MATERIAL_CLASS (klass)->set_params = gthree_mesh_depth_material_real_set_params;
  GTHREE_MATERIAL_CLASS (klass)->set_uniforms = gthree_mesh_depth_material_real_set_uniforms;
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
  obj_props[PROP_DEPTH_PACKING_FORMAT] =
      g_param_spec_enum ("depth-packing-format", "Depth packing format", "Depth packing format",
                         GTHREE_TYPE_DEPTH_PACKING_FORMAT, GTHREE_DEPTH_PACKING_FORMAT_BASIC,
                         G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshDepthMaterial,
                                   gthree_mesh_depth_material,
                                   map,
                                   map,
                                   PROP_MAP)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshDepthMaterial,
                                   gthree_mesh_depth_material,
                                   alpha_map,
                                   alpha_map,
                                   PROP_ALPHA_MAP)
GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeMeshDepthMaterial,
                                   gthree_mesh_depth_material,
                                   displacement_map,
                                   displacement_map,
                                   PROP_DISPLACEMENT_MAP)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshDepthMaterial,
                                  gthree_mesh_depth_material,
                                  float,
                                  displacement_scale,
                                  displacement_scale,
                                  PROP_DISPLACEMENT_SCALE)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshDepthMaterial,
                                  gthree_mesh_depth_material,
                                  float,
                                  displacement_bias,
                                  displacement_bias,
                                  PROP_DISPLACEMENT_BIAS)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeMeshDepthMaterial,
                                  gthree_mesh_depth_material,
                                  GthreeDepthPackingFormat,
                                  depth_packing_format,
                                  depth_packing_format,
                                  PROP_DEPTH_PACKING_FORMAT)

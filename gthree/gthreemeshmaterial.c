#include <math.h>
#include <graphene-gobject.h>

#include "gthreemeshmaterial.h"
#include "gthreetypebuiltins.h"
#include "gthreecubetexture.h"
#include "gthreeprivate.h"

typedef struct {
  GthreeTexture *shadow_map;
  GthreeTexture *shadow_alpha_map;
  graphene_euler_t env_map_rotation;
  gboolean wireframe;
  float wireframe_line_width;

  gboolean skinning;
  gboolean morph_targets;
  gboolean morph_normals;
  guint num_supported_morph_targets;
  guint num_supported_morph_normals;
} GthreeMeshMaterialPrivate;

enum {
  PROP_0,
  PROP_WIREFRAME,
  PROP_WIREFRAME_LINE_WIDTH,
  PROP_SKINNING,
  PROP_MORPH_TARGETS,
  PROP_MORPH_NORMALS,
  PROP_ENV_MAP_ROTATION,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMeshMaterial, gthree_mesh_material, GTHREE_TYPE_MATERIAL)

static void
gthree_mesh_material_finalize (GObject *obj)
{
  GthreeMeshMaterialPrivate *priv =
      gthree_mesh_material_get_instance_private (GTHREE_MESH_MATERIAL (obj));
  g_clear_object (&priv->shadow_map);
  g_clear_object (&priv->shadow_alpha_map);
  G_OBJECT_CLASS (gthree_mesh_material_parent_class)->finalize (obj);
}

static void
gthree_mesh_material_set_property (GObject *obj,
                                   guint prop_id,
                                   const GValue *value,
                                   GParamSpec *pspec)
{
  GthreeMeshMaterial *mesh = GTHREE_MESH_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_ENV_MAP_ROTATION:
      gthree_mesh_material_set_env_map_rotation (mesh, g_value_get_boxed (value));
      break;

    case PROP_WIREFRAME:
      gthree_mesh_material_set_is_wireframe (mesh, g_value_get_boolean (value));
      break;

    case PROP_WIREFRAME_LINE_WIDTH:
      gthree_mesh_material_set_wireframe_line_width (mesh, g_value_get_float (value));
      break;

    case PROP_SKINNING:
      gthree_mesh_material_set_skinning (mesh, g_value_get_boolean (value));
      break;

    case PROP_MORPH_TARGETS:
      gthree_mesh_material_set_morph_targets (mesh, g_value_get_boolean (value));
      break;

    case PROP_MORPH_NORMALS:
      gthree_mesh_material_set_morph_normals (mesh, g_value_get_boolean (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_material_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeMeshMaterial *mesh = GTHREE_MESH_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_ENV_MAP_ROTATION:
      g_value_set_boxed (value, gthree_mesh_material_get_env_map_rotation (mesh));
      break;

    case PROP_WIREFRAME:
      g_value_set_boolean (value, gthree_mesh_material_get_is_wireframe (mesh));
      break;

    case PROP_WIREFRAME_LINE_WIDTH:
      g_value_set_float (value, gthree_mesh_material_get_wireframe_line_width (mesh));
      break;

    case PROP_SKINNING:
      g_value_set_boolean (value, gthree_mesh_material_get_skinning (mesh));
      break;

    case PROP_MORPH_TARGETS:
      g_value_set_boolean (value, gthree_mesh_material_get_morph_targets (mesh));
      break;

    case PROP_MORPH_NORMALS:
      g_value_set_boolean (value, gthree_mesh_material_get_morph_normals (mesh));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static gboolean
gthree_mesh_material_needs_view_matrix (GthreeMaterial *material)
{
  GthreeMeshMaterial *mesh_material = GTHREE_MESH_MATERIAL (material);
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (mesh_material);

  if (priv->skinning)
    return TRUE;

  if (GTHREE_MATERIAL_CLASS (gthree_mesh_material_parent_class)->needs_view_matrix)
    return GTHREE_MATERIAL_CLASS (gthree_mesh_material_parent_class)->needs_view_matrix (material);
  else
    return FALSE;
}

void
gthree_bump_map_set_params (const GthreeBumpMap *map,
                            GthreeMeshMaterial *material,
                            GthreeProgramParameters *params)
{
  params->bump_map = map->texture && !gthree_mesh_material_get_is_wireframe (material);
  if (params->bump_map)
    params->bump_map_channel = gthree_texture_get_channel (map->texture);
}

void
gthree_bump_map_set_uniforms (const GthreeBumpMap *map,
                              GthreeMaterial *material,
                              GthreeUniforms *uniforms)
{
  if (!map->texture)
    return;
  float scale = gthree_material_get_side (material) == GTHREE_SIDE_BACK ? -map->scale : map->scale;
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (bumpMap), map->texture);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (bumpScale), scale);
}

void
gthree_normal_map_set_params (const GthreeNormalMap *map,
                              GthreeNormalMapType type,
                              GthreeProgramParameters *params)
{
  params->normal_map = map->texture != NULL;
  if (params->normal_map)
    {
      params->normal_map_object_space = type == GTHREE_NORMAL_MAP_TYPE_OBJECT_SPACE;
      params->normal_map_tangent_space = type == GTHREE_NORMAL_MAP_TYPE_TANGENT_SPACE;
      params->normal_map_channel = gthree_texture_get_channel (map->texture);
    }
}

void
gthree_normal_map_set_uniforms (const GthreeNormalMap *map,
                                GthreeMaterial *material,
                                GthreeUniforms *uniforms,
                                GQuark texture_name,
                                GQuark scale_name)
{
  if (!map->texture)
    return;
  graphene_vec2_t scale = map->scale;
  if (gthree_material_get_side (material) == GTHREE_SIDE_BACK)
    graphene_vec2_negate (&scale, &scale);
  gthree_uniforms_setq_texture (uniforms, texture_name, map->texture);
  gthree_uniforms_setq_vec2 (uniforms, scale_name, &scale);
}

void
gthree_mesh_material_set_shadow_maps (GthreeMeshMaterial *material,
                                      GthreeTexture *map,
                                      GthreeTexture *alpha_map)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);
  gboolean changed = g_set_object (&priv->shadow_map, map);
  if (g_set_object (&priv->shadow_alpha_map, alpha_map) || changed)
    gthree_material_set_needs_update (GTHREE_MATERIAL (material));
}

static void
gthree_mesh_material_set_params (GthreeMaterial *material, GthreeProgramParameters *params)
{
  GthreeMeshMaterialPrivate *priv =
      gthree_mesh_material_get_instance_private (GTHREE_MESH_MATERIAL (material));
  GTHREE_MATERIAL_CLASS (gthree_mesh_material_parent_class)->set_params (material, params);
  if (priv->shadow_map)
    {
      params->map = TRUE;
      params->map_channel = gthree_texture_get_channel (priv->shadow_map);
    }
  if (priv->shadow_alpha_map)
    {
      params->alpha_map = TRUE;
      params->alpha_map_channel = gthree_texture_get_channel (priv->shadow_alpha_map);
    }
}

static void
gthree_mesh_material_set_uniforms (GthreeMaterial *material,
                                   GthreeUniforms *uniforms,
                                   GthreeCamera *camera,
                                   GthreeRenderer *renderer)
{
  GthreeMeshMaterialPrivate *priv =
      gthree_mesh_material_get_instance_private (GTHREE_MESH_MATERIAL (material));
  GTHREE_MATERIAL_CLASS (gthree_mesh_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  if (priv->shadow_map)
    gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->shadow_map);
  if (priv->shadow_alpha_map)
    gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (alphaMap), priv->shadow_alpha_map);
}

static void
gthree_mesh_material_class_init (GthreeMeshMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);

  gobject_class->set_property = gthree_mesh_material_set_property;
  gobject_class->get_property = gthree_mesh_material_get_property;
  gobject_class->finalize = gthree_mesh_material_finalize;

  material_class->set_params = gthree_mesh_material_set_params;
  material_class->set_uniforms = gthree_mesh_material_set_uniforms;
  material_class->needs_view_matrix = gthree_mesh_material_needs_view_matrix;

  obj_props[PROP_WIREFRAME] = g_param_spec_boolean ("wireframe", "Wireframe", "Wireframe", FALSE,
                                                    G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_WIREFRAME_LINE_WIDTH] =
      g_param_spec_float ("wireframe-line-width", "Wireframe line width", "Wireframe line width",
                          0.f, 100.f, 1.0f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SKINNING] = g_param_spec_boolean ("skinning", "Skinning", "Skinning", FALSE,
                                                   G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MORPH_TARGETS] =
      g_param_spec_boolean ("morph-targets", "Morph targets", "Morph targets", FALSE,
                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MORPH_NORMALS] =
      g_param_spec_boolean ("morph-normals", "Morph targets", "Morph targets", FALSE,
                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_ENV_MAP_ROTATION] = g_param_spec_boxed (
      "env-map-rotation", "Environment map rotation", "Explicit material environment map rotation",
      GRAPHENE_TYPE_EULER, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

static void
gthree_mesh_material_init (GthreeMeshMaterial *mesh)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (mesh);

  graphene_euler_init_with_order (&priv->env_map_rotation, 0, 0, 0, GRAPHENE_EULER_ORDER_RXYZ);
  priv->wireframe = FALSE;
  priv->wireframe_line_width = 1;

  priv->skinning = FALSE;
  priv->morph_targets = FALSE;
  priv->morph_normals = FALSE;
}

gboolean
gthree_mesh_material_get_is_wireframe (GthreeMeshMaterial *material)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  return priv->wireframe;
}

void
gthree_mesh_material_set_is_wireframe (GthreeMeshMaterial *material, gboolean wireframe)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  wireframe = !!wireframe;

  if (wireframe != priv->wireframe)
    {
      priv->wireframe = wireframe;
      gthree_material_set_needs_update (GTHREE_MATERIAL (material));
    }
}

float
gthree_mesh_material_get_wireframe_line_width (GthreeMeshMaterial *material)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  return priv->wireframe_line_width;
}

void
gthree_mesh_material_set_wireframe_line_width (GthreeMeshMaterial *material, float line_width)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  priv->wireframe_line_width = line_width;
  gthree_material_set_needs_update (GTHREE_MATERIAL (material));
}

gboolean
gthree_mesh_material_get_skinning (GthreeMeshMaterial *material)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  return priv->skinning;
}

void
gthree_mesh_material_set_skinning (GthreeMeshMaterial *material, gboolean value)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  value = !!value;

  if (value != priv->skinning)
    {
      priv->skinning = value;
      gthree_material_set_needs_update (GTHREE_MATERIAL (material));
    }
}

gboolean
gthree_mesh_material_get_morph_targets (GthreeMeshMaterial *material)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  return priv->morph_targets;
}

void
gthree_mesh_material_set_morph_targets (GthreeMeshMaterial *material, gboolean value)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  value = !!value;

  if (value != priv->morph_targets)
    {
      priv->morph_targets = value;
      gthree_material_set_needs_update (GTHREE_MATERIAL (material));
    }
}

void
gthree_mesh_material_set_num_supported_morph_targets (GthreeMeshMaterial *material,
                                                      int num_supported)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  priv->num_supported_morph_targets = num_supported;
}

gboolean
gthree_mesh_material_get_morph_normals (GthreeMeshMaterial *material)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  return priv->morph_normals;
}

void
gthree_mesh_material_set_morph_normals (GthreeMeshMaterial *material, gboolean value)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  value = !!value;

  if (value != priv->morph_normals)
    {
      priv->morph_normals = value;
      gthree_material_set_needs_update (GTHREE_MATERIAL (material));
    }
}

void
gthree_mesh_material_set_num_supported_morph_normals (GthreeMeshMaterial *material,
                                                      int num_supported)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);

  priv->num_supported_morph_normals = num_supported;
}

/**
 * gthree_mesh_material_get_env_map_rotation:
 * @material: a mesh material
 *
 * Returns: (transfer none): the envmap rotation; do not modify it directly
 */
const graphene_euler_t *
gthree_mesh_material_get_env_map_rotation (GthreeMeshMaterial *material)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);
  return &priv->env_map_rotation;
}

/**
 * gthree_mesh_material_set_env_map_rotation:
 * @material: a mesh material
 * @rotation: rotation with angles in degrees and the specified Euler order
 *
 * Applies to explicit envmaps on Basic, Lambert, Phong, Standard and Physical
 * materials. Materials using the scene environment use the scene's rotation
 * instead. The texture and its PMREM are shared without rebaking them.
 */
void
gthree_mesh_material_set_env_map_rotation (GthreeMeshMaterial *material,
                                           const graphene_euler_t *rotation)
{
  GthreeMeshMaterialPrivate *priv = gthree_mesh_material_get_instance_private (material);
  g_return_if_fail (rotation != NULL);
  if (graphene_euler_equal (&priv->env_map_rotation, rotation))
    return;
  priv->env_map_rotation = *rotation;
  gthree_material_set_needs_update (GTHREE_MATERIAL (material));
  g_object_notify_by_pspec (G_OBJECT (material), obj_props[PROP_ENV_MAP_ROTATION]);
}

/**
 * gthree_mesh_material_set_env_map_rotation_xyz:
 * @material: a mesh material
 * @x: X angle in degrees
 * @y: Y angle in degrees
 * @z: Z angle in degrees
 *
 * Uses intrinsic XYZ order, matching the default Euler order in three.js.
 */
void
gthree_mesh_material_set_env_map_rotation_xyz (GthreeMeshMaterial *material,
                                               float x,
                                               float y,
                                               float z)
{
  graphene_euler_t rotation;
  graphene_euler_init_with_order (&rotation, x, y, z, GRAPHENE_EULER_ORDER_RXYZ);
  gthree_mesh_material_set_env_map_rotation (material, &rotation);
}

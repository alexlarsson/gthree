#include <math.h>
#include <epoxy/gl.h>

#include "gthreeskinnedmesh.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"
#include "gthreetypebuiltins.h"
#include "gthreeattribute.h"

typedef struct {
  GthreeSkeleton *skeleton;
  GthreeBindMode bind_mode;
  graphene_matrix_t bind_matrix;
  graphene_matrix_t bind_matrix_inverse;
} GthreeSkinnedMeshPrivate;

enum {
  PROP_0,

  PROP_BIND_MODE,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeSkinnedMesh, gthree_skinned_mesh, GTHREE_TYPE_MESH)

GthreeSkinnedMesh *
gthree_skinned_mesh_new (GthreeGeometry *geometry, GthreeMaterial *material)
{
  g_autoptr(GPtrArray) materials = g_ptr_array_new_with_free_func (g_object_unref);

  if (material)
    g_ptr_array_add (materials, g_object_ref (material));

  GthreeSkinnedMesh *mesh = g_object_new (gthree_skinned_mesh_get_type (), "geometry", geometry,
                                          "materials", materials, NULL);
  gthree_mesh_update_morph_targets (GTHREE_MESH (mesh));
  return mesh;
}

static void
gthree_skinned_mesh_init (GthreeSkinnedMesh *mesh)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  priv->bind_mode = GTHREE_BIND_MODE_ATTACHED;
  graphene_matrix_init_identity (&priv->bind_matrix);
  graphene_matrix_init_identity (&priv->bind_matrix_inverse);
}

static void
gthree_skinned_mesh_finalize (GObject *obj)
{
  GthreeSkinnedMesh *mesh = GTHREE_SKINNED_MESH (obj);
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  g_clear_object (&priv->skeleton);

  G_OBJECT_CLASS (gthree_skinned_mesh_parent_class)->finalize (obj);
}

static void
gthree_skinned_mesh_update (GthreeObject *object, GthreeRenderer *renderer)
{
  GTHREE_OBJECT_CLASS (gthree_skinned_mesh_parent_class)->update (object, renderer);
}

static void
gthree_skinned_mesh_set_property (GObject *obj,
                                  guint prop_id,
                                  const GValue *value,
                                  GParamSpec *pspec)
{
  GthreeSkinnedMesh *mesh = GTHREE_SKINNED_MESH (obj);

  switch (prop_id)
    {
    case PROP_BIND_MODE:
      gthree_skinned_mesh_set_bind_mode (mesh, g_value_get_enum (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_skinned_mesh_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeSkinnedMesh *mesh = GTHREE_SKINNED_MESH (obj);
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  switch (prop_id)
    {
    case PROP_BIND_MODE:
      g_value_set_enum (value, priv->bind_mode);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

/**
 * gthree_skinned_mesh_get_skeleton:
 *
 * Returns: (transfer none):
 */
GthreeSkeleton *
gthree_skinned_mesh_get_skeleton (GthreeSkinnedMesh *mesh)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  return priv->skeleton;
}

void
gthree_skinned_mesh_bind (GthreeSkinnedMesh *mesh,
                          GthreeSkeleton *skeleton,
                          const graphene_matrix_t *bind_matrix)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  g_object_ref (skeleton);
  g_clear_object (&priv->skeleton);
  priv->skeleton = skeleton;

  if (bind_matrix == NULL)
    {
      gthree_object_update_matrix_world (GTHREE_OBJECT (mesh), TRUE);
      gthree_skeleton_calculate_inverses (priv->skeleton);
      graphene_matrix_init_from_matrix (&priv->bind_matrix,
                                        gthree_object_get_world_matrix (GTHREE_OBJECT (mesh)));
    }
  else
    {
      graphene_matrix_init_from_matrix (&priv->bind_matrix, bind_matrix);
    }

  graphene_matrix_inverse (&priv->bind_matrix, &priv->bind_matrix_inverse);
}

void
gthree_skinned_mesh_pose (GthreeSkinnedMesh *mesh)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  if (priv->skeleton)
    gthree_skeleton_pose (priv->skeleton);
}

const graphene_matrix_t *
gthree_skinned_mesh_get_bind_matrix (GthreeSkinnedMesh *mesh)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  return &priv->bind_matrix;
}

const graphene_matrix_t *
gthree_skinned_mesh_get_inverse_bind_matrix (GthreeSkinnedMesh *mesh)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  return &priv->bind_matrix_inverse;
}

void
gthree_skinned_mesh_set_bind_mode (GthreeSkinnedMesh *mesh, GthreeBindMode bind_mode)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  priv->bind_mode = bind_mode;
}

static float
skin_weight_scale (GthreeAttribute *attribute)
{
  if (gthree_attribute_get_normalized (attribute))
    switch (gthree_attribute_get_attribute_type (attribute))
      {
      case GTHREE_ATTRIBUTE_TYPE_UINT8:
        return G_MAXUINT8;
      case GTHREE_ATTRIBUTE_TYPE_UINT16:
        return G_MAXUINT16;
      case GTHREE_ATTRIBUTE_TYPE_UINT32:
        return G_MAXUINT32;
      case GTHREE_ATTRIBUTE_TYPE_INT8:
        return G_MAXINT8;
      case GTHREE_ATTRIBUTE_TYPE_INT16:
        return G_MAXINT16;
      case GTHREE_ATTRIBUTE_TYPE_INT32:
        return G_MAXINT32;
      default:
        break;
      }
  return 1;
}

void
gthree_skinned_mesh_transform_vertex (GthreeSkinnedMesh *mesh, int index, graphene_vec3_t *vertex)
{
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);
  GthreeGeometry *geometry = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  GthreeAttribute *joints = gthree_geometry_get_attribute (geometry, "skinIndex");
  GthreeAttribute *weights = gthree_geometry_get_attribute (geometry, "skinWeight");
  if (!priv->skeleton || !joints || !weights)
    return;

  float joint[4], weight[4];
  gthree_attribute_array_get_elements_as_float (gthree_attribute_get_array (joints), index,
                                                gthree_attribute_get_item_offset (joints), joint,
                                                4);
  gthree_attribute_array_get_elements_as_float (gthree_attribute_get_array (weights), index,
                                                gthree_attribute_get_item_offset (weights), weight,
                                                4);
  float scale = skin_weight_scale (weights);
  graphene_vec4_t base, result;
  graphene_vec4_init_from_vec3 (&base, vertex, 1);
  graphene_matrix_transform_vec4 (&priv->bind_matrix, &base, &base);
  graphene_vec4_init (&result, 0, 0, 0, 0);
  for (int i = 0; i < 4; i++)
    {
      if (weight[i] == 0 || joint[i] < 0 ||
          joint[i] >= gthree_skeleton_get_n_bones (priv->skeleton))
        continue;

      int j = joint[i];
      GthreeBone *bone = gthree_skeleton_get_bone (priv->skeleton, j);
      graphene_vec4_t point;
      graphene_matrix_transform_vec4 (gthree_skeleton_get_bone_inverse (priv->skeleton, j), &base,
                                      &point);
      graphene_matrix_transform_vec4 (gthree_object_get_world_matrix (GTHREE_OBJECT (bone)), &point,
                                      &point);
      graphene_vec4_scale (&point, weight[i] / scale, &point);
      graphene_vec4_add (&result, &point, &result);
    }
  graphene_matrix_transform_vec4 (&priv->bind_matrix_inverse, &result, &result);
  graphene_vec4_get_xyz (&result, vertex);
}

void
gthree_skinned_mesh_normalize_skin_weights (GthreeSkinnedMesh *mesh)
{
  GthreeAttribute *skin_weight;
  int count, i;

  skin_weight =
      gthree_geometry_get_attribute (gthree_mesh_get_geometry (GTHREE_MESH (mesh)), "skinWeight");
  if (skin_weight == NULL)
    return;

  GthreeAttributeArray *array = gthree_attribute_get_array (skin_weight);
  int offset = gthree_attribute_get_item_offset (skin_weight);
  float scale = skin_weight_scale (skin_weight);
  count = gthree_attribute_get_count (skin_weight);
  for (i = 0; i < count; i++)
    {
      float w[4];
      gthree_attribute_array_get_elements_as_float (array, i, offset, w, 4);
      float sum = fabsf (w[0]) + fabsf (w[1]) + fabsf (w[2]) + fabsf (w[3]);
      if (sum == 0)
        w[0] = scale;
      else
        for (int j = 0; j < 4; j++)
          w[j] = w[j] / sum * scale;
      gthree_attribute_array_set_elements_from_float (array, i, offset, w, 4);
    }
  gthree_attribute_set_needs_update (skin_weight);
}

static gboolean
gthree_skinned_mesh_update_matrix_world (GthreeObject *object, gboolean force)
{
  GthreeSkinnedMesh *mesh = GTHREE_SKINNED_MESH (object);
  GthreeSkinnedMeshPrivate *priv = gthree_skinned_mesh_get_instance_private (mesh);

  force =
      GTHREE_OBJECT_CLASS (gthree_skinned_mesh_parent_class)->update_matrix_world (object, force);

  if (priv->bind_mode == GTHREE_BIND_MODE_ATTACHED)
    graphene_matrix_inverse (gthree_object_get_world_matrix (object), &priv->bind_matrix_inverse);
  else
    graphene_matrix_inverse (&priv->bind_matrix, &priv->bind_matrix_inverse);

  return force;
}

static void
gthree_skinned_mesh_class_init (GthreeSkinnedMeshClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeObjectClass *object_class = GTHREE_OBJECT_CLASS (klass);

  gobject_class->set_property = gthree_skinned_mesh_set_property;
  gobject_class->get_property = gthree_skinned_mesh_get_property;
  gobject_class->finalize = gthree_skinned_mesh_finalize;

  object_class->update = gthree_skinned_mesh_update;
  object_class->update_matrix_world = gthree_skinned_mesh_update_matrix_world;

  obj_props[PROP_BIND_MODE] =
      g_param_spec_enum ("bind-mode", "Bind mode", "Bind mode", GTHREE_TYPE_BIND_MODE,
                         GTHREE_BIND_MODE_ATTACHED, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

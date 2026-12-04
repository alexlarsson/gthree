#include <math.h>

#include "gthreelod.h"
#include "gthreecamera.h"
#include "gthreeraycaster.h"

typedef struct {
  GthreeObject *object;
  float distance;
  float hysteresis;
} Level;

typedef struct {
  GArray *levels;
  guint current_level;
  gboolean auto_update;
} GthreeLODPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeLOD, gthree_lod, GTHREE_TYPE_OBJECT)

enum {
  PROP_0,
  PROP_AUTO_UPDATE,
  N_PROPS
};
static GParamSpec *obj_props[N_PROPS];

static void
clear_level (gpointer data)
{
  Level *level = data;
  g_object_unref (level->object);
}

static void
gthree_lod_init (GthreeLOD *lod)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  priv->levels = g_array_new (FALSE, FALSE, sizeof (Level));
  g_array_set_clear_func (priv->levels, clear_level);
  priv->auto_update = TRUE;
}

static void
gthree_lod_dispose (GObject *object)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (GTHREE_LOD (object));
  g_array_set_size (priv->levels, 0);
  G_OBJECT_CLASS (gthree_lod_parent_class)->dispose (object);
}

static void
gthree_lod_finalize (GObject *object)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (GTHREE_LOD (object));
  g_array_unref (priv->levels);
  G_OBJECT_CLASS (gthree_lod_parent_class)->finalize (object);
}

static void
gthree_lod_set_property (GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  if (prop_id == PROP_AUTO_UPDATE)
    gthree_lod_set_auto_update (GTHREE_LOD (object), g_value_get_boolean (value));
  else
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
}

static void
gthree_lod_get_property (GObject *object, guint prop_id, GValue *value, GParamSpec *pspec)
{
  if (prop_id == PROP_AUTO_UPDATE)
    g_value_set_boolean (value, gthree_lod_get_auto_update (GTHREE_LOD (object)));
  else
    G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
}

static void
world_position (GthreeObject *object, graphene_point3d_t *position)
{
  const graphene_matrix_t *matrix = gthree_object_get_world_matrix (object);
  graphene_point3d_init (position, graphene_matrix_get_x_translation (matrix),
                         graphene_matrix_get_y_translation (matrix),
                         graphene_matrix_get_z_translation (matrix));
}

static void
gthree_lod_raycast (GthreeObject *object, GthreeRaycaster *raycaster, GPtrArray *intersections)
{
  graphene_point3d_t origin, position;
  graphene_ray_get_origin (gthree_raycaster_get_ray (raycaster), &origin);
  world_position (object, &position);
  GthreeObject *level = gthree_lod_get_object_for_distance (
      GTHREE_LOD (object), graphene_point3d_distance (&origin, &position, NULL));
  if (level)
    gthree_object_raycast (level, raycaster, intersections);
}

static void
gthree_lod_class_init (GthreeLODClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  object_class->dispose = gthree_lod_dispose;
  object_class->finalize = gthree_lod_finalize;
  object_class->set_property = gthree_lod_set_property;
  object_class->get_property = gthree_lod_get_property;
  GTHREE_OBJECT_CLASS (klass)->raycast = gthree_lod_raycast;

  obj_props[PROP_AUTO_UPDATE] = g_param_spec_boolean (
      "auto-update", "Auto update", "Select the level for each rendering camera", TRUE,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (object_class, N_PROPS, obj_props);
}

GthreeLOD *
gthree_lod_new (void)
{
  return g_object_new (GTHREE_TYPE_LOD, NULL);
}

/**
 * gthree_lod_add_level:
 * @lod: the level-of-detail object
 * @object: the child to display
 * @distance: minimum viewing distance for this level
 * @hysteresis: fraction of @distance to subtract while this level is visible
 *
 * Inserts the level in ascending order of absolute distance and reparents
 * @object to @lod. The first level also covers distances below its threshold.
 */
void
gthree_lod_add_level (GthreeLOD *lod, GthreeObject *object, float distance, float hysteresis)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  g_return_if_fail (GTHREE_IS_OBJECT (object));
  for (GthreeObject *ancestor = GTHREE_OBJECT (lod); ancestor;
       ancestor = gthree_object_get_parent (ancestor))
    g_return_if_fail (ancestor != object);

  Level level = { g_object_ref (object), fabsf (distance), hysteresis };
  guint index = 0;
  while (index < priv->levels->len &&
         level.distance >= g_array_index (priv->levels, Level, index).distance)
    index++;
  g_array_insert_val (priv->levels, index, level);
  GthreeObject *parent = gthree_object_get_parent (object);
  if (parent != GTHREE_OBJECT (lod))
    {
      g_autoptr(GthreeObject) child = g_object_ref (object);
      if (parent)
        gthree_object_remove_child (parent, child);
      gthree_object_add_child (GTHREE_OBJECT (lod), child);
    }
}

gboolean
gthree_lod_remove_level (GthreeLOD *lod, float distance)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  for (guint i = 0; i < priv->levels->len; i++)
    {
      Level *level = &g_array_index (priv->levels, Level, i);
      if (level->distance == distance)
        {
          g_autoptr(GthreeObject) child = g_object_ref (level->object);
          g_array_remove_index (priv->levels, i);
          if (gthree_object_get_parent (child) == GTHREE_OBJECT (lod))
            gthree_object_remove_child (GTHREE_OBJECT (lod), child);
          return TRUE;
        }
    }
  return FALSE;
}

guint
gthree_lod_get_n_levels (GthreeLOD *lod)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  return priv->levels->len;
}

/**
 * gthree_lod_get_level:
 * @lod: the level-of-detail object
 * @index: an index in ascending distance order
 * @distance: (out) (optional): distance threshold
 * @hysteresis: (out) (optional): hysteresis fraction
 *
 * Returns: (transfer none): the child registered at @index
 */
GthreeObject *
gthree_lod_get_level (GthreeLOD *lod, guint index, float *distance, float *hysteresis)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  g_return_val_if_fail (index < priv->levels->len, NULL);
  Level *level = &g_array_index (priv->levels, Level, index);
  if (distance)
    *distance = level->distance;
  if (hysteresis)
    *hysteresis = level->hysteresis;
  return level->object;
}

guint
gthree_lod_get_current_level (GthreeLOD *lod)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  return priv->current_level;
}

static guint
level_for_distance (GArray *levels, float distance)
{
  guint i;
  for (i = 1; i < levels->len; i++)
    {
      Level *level = &g_array_index (levels, Level, i);
      float threshold = level->distance;
      if (gthree_object_get_visible (level->object))
        threshold -= threshold * level->hysteresis;
      if (distance < threshold)
        break;
    }
  return i - 1;
}

/**
 * gthree_lod_get_object_for_distance:
 * @lod: the level-of-detail object
 * @distance: viewing distance
 *
 * Returns: (nullable) (transfer none): the selected object, or %NULL for an empty LOD
 */
GthreeObject *
gthree_lod_get_object_for_distance (GthreeLOD *lod, float distance)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  if (priv->levels->len == 0)
    return NULL;
  return g_array_index (priv->levels, Level, level_for_distance (priv->levels, distance)).object;
}

gboolean
gthree_lod_get_auto_update (GthreeLOD *lod)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  return priv->auto_update;
}

void
gthree_lod_set_auto_update (GthreeLOD *lod, gboolean enabled)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  if (priv->auto_update == !!enabled)
    return;
  priv->auto_update = !!enabled;
  g_object_notify_by_pspec (G_OBJECT (lod), obj_props[PROP_AUTO_UPDATE]);
}

/**
 * gthree_lod_update:
 * @lod: the level-of-detail object
 * @camera: the viewing camera
 *
 * Selects a level using the world-space distance divided by camera zoom.
 * When updating manually, update both world matrices first.
 */
void
gthree_lod_update (GthreeLOD *lod, GthreeCamera *camera)
{
  GthreeLODPrivate *priv = gthree_lod_get_instance_private (lod);
  if (priv->levels->len < 2)
    return;

  graphene_point3d_t eye, position;
  world_position (GTHREE_OBJECT (camera), &eye);
  world_position (GTHREE_OBJECT (lod), &position);
  float distance =
      graphene_point3d_distance (&eye, &position, NULL) / gthree_camera_get_zoom (camera);
  priv->current_level = level_for_distance (priv->levels, distance);
  for (guint i = 0; i < priv->levels->len; i++)
    gthree_object_set_visible (g_array_index (priv->levels, Level, i).object,
                               i == priv->current_level);
}

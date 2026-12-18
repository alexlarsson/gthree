#include <math.h>

#include "gthreeanimationmixer.h"
#include "gthreeanimationaction.h"
#include "gthreeanimationclip.h"
#include "gthreemesh.h"
#include "gthreepropertymixerprivate.h"
#include "gthreelinearinterpolant.h"
#include "gthreeprivate.h"
#include "gthreemarshalers.h"

/**
 * GthreeAnimationMixer:
 *
 * A mixer evaluates active actions, blends their contributions and writes the result to the
 * animated objects. Call gthree_animation_mixer_update() with the elapsed time in seconds,
 * usually once per frame. Use a separate mixer to give another hierarchy an independent
 * clock.
 */

enum {
  LOOP,
  FINISHED,
  MARKER,

  LAST_SIGNAL
};

static guint signals[LAST_SIGNAL] = {
  0,
};

typedef struct {
  GthreeAnimationAction *action;
  char *name;
  float time;
  int direction;
} MarkerEvent;

static void
marker_event_free (gpointer data)
{
  MarkerEvent *event = data;
  g_object_unref (event->action);
  g_free (event->name);
  g_free (event);
}

typedef struct {
  GPtrArray *known_actions;   // Array< AnimationAction > - used as prototypes
  GHashTable *action_by_root; // AnimationAction - lookup
} ClipInfo;

static ClipInfo *
clip_info_new (void)
{
  ClipInfo *info = g_new0 (ClipInfo, 1);
  info->known_actions = g_ptr_array_new_with_free_func (g_object_unref);
  info->action_by_root =
      g_hash_table_new_full (g_direct_hash, g_direct_equal, g_object_unref, g_object_unref);
  return info;
}

static void
clip_info_free (ClipInfo *info)
{
  g_ptr_array_unref (info->known_actions);
  if (info->action_by_root)
    g_hash_table_unref (info->action_by_root);
  g_free (info);
}

typedef struct {
  GthreeObject *root;
  int accu_index;
  float time;
  float time_scale;
  GPtrArray **marker_events;
  gboolean seeking;

  /* memory manager */
  GPtrArray *actions; // 'n_active_actions' followed by inactive ones
  int n_active_actions;
  GPtrArray *active_actions;
  GHashTable *actions_by_clip; // GthreeAnimationClip -> ClipInfo

  GPtrArray *bindings; // n_active_binding GthreePropertyMixer followed by inactive ones
  int n_active_bindings;
  GHashTable *bindings_by_root_and_name; // root->(string->GthreePropertyMixer)

  GHashTable *registered_properties;
  GHashTable *property_bindings;

  GPtrArray *control_interpolants;
  int n_active_control_interpolants;
} GthreeAnimationMixerPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeAnimationMixer, gthree_animation_mixer, G_TYPE_OBJECT)

void
_gthree_animation_mixer_init_action_data (GthreeAnimationActionMixerData *data)
{
  data->cache_index = -1;
  data->by_clip_cache_index = -1;
}

static void
gthree_animation_mixer_init (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  priv->time_scale = 1.0;
  priv->time = 0;
  priv->accu_index = 0;

  priv->actions = g_ptr_array_new_with_free_func (g_object_unref);
  priv->actions_by_clip = g_hash_table_new_full (g_direct_hash, g_direct_equal, g_object_unref,
                                                 (GDestroyNotify) clip_info_free);

  priv->bindings = g_ptr_array_new_with_free_func (g_object_unref);
  priv->bindings_by_root_and_name = g_hash_table_new_full (
      g_direct_hash, g_direct_equal, g_object_unref, (GDestroyNotify) g_hash_table_unref);

  priv->registered_properties = g_hash_table_new_full (
      g_direct_hash, g_direct_equal, g_object_unref, (GDestroyNotify) g_hash_table_unref);
  priv->property_bindings = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);

  priv->control_interpolants = g_ptr_array_new_with_free_func (g_object_unref);
}

static void
gthree_animation_mixer_finalize (GObject *obj)
{
  GthreeAnimationMixer *mixer = GTHREE_ANIMATION_MIXER (obj);
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  g_clear_object (&priv->root);

  g_clear_pointer (&priv->active_actions, g_ptr_array_unref);
  g_ptr_array_unref (priv->actions);
  g_hash_table_unref (priv->actions_by_clip);

  g_ptr_array_unref (priv->bindings);
  g_hash_table_unref (priv->bindings_by_root_and_name);
  g_hash_table_unref (priv->registered_properties);
  g_hash_table_unref (priv->property_bindings);

  g_ptr_array_unref (priv->control_interpolants);

  G_OBJECT_CLASS (gthree_animation_mixer_parent_class)->finalize (obj);
}

static void
gthree_animation_mixer_class_init (GthreeAnimationMixerClass *klass)
{
  GObjectClass *obj_class = G_OBJECT_CLASS (klass);

  obj_class->finalize = gthree_animation_mixer_finalize;

  signals[FINISHED] = g_signal_new ("finished", G_TYPE_FROM_CLASS (obj_class), G_SIGNAL_RUN_LAST, 0,
                                    NULL, NULL, _gthree_marshal_VOID__POINTER_INT, G_TYPE_NONE, 2,
                                    GTHREE_TYPE_ANIMATION_ACTION, G_TYPE_INT);

  signals[LOOP] = g_signal_new ("loop", G_TYPE_FROM_CLASS (obj_class), G_SIGNAL_RUN_LAST, 0, NULL,
                                NULL, _gthree_marshal_VOID__POINTER_INT, G_TYPE_NONE, 2,
                                GTHREE_TYPE_ANIMATION_ACTION, G_TYPE_INT);

  /**
   * GthreeAnimationMixer::marker:
   * @mixer: the animation mixer
   * @action: the action that crossed the marker
   * @name: the marker name
   * @time: the marker time within the clip in seconds
   * @direction: 1 for forward playback or -1 for reverse playback
   *
   * Emitted after the mixer applies the update. Each action's markers are
   * emitted in playback order, including across repeat loops and ping-pong turns.
   * Seeking and paused playback do not emit markers.
   */
  signals[MARKER] = g_signal_new ("marker", G_TYPE_FROM_CLASS (obj_class), G_SIGNAL_RUN_LAST, 0,
                                  NULL, NULL, NULL, G_TYPE_NONE, 4, GTHREE_TYPE_ANIMATION_ACTION,
                                  G_TYPE_STRING, G_TYPE_FLOAT, G_TYPE_INT);
}

gboolean
_gthree_animation_mixer_collects_markers (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  return priv->marker_events != NULL;
}

void
_gthree_animation_mixer_queue_marker (GthreeAnimationMixer *mixer,
                                      GthreeAnimationAction *action,
                                      const char *name,
                                      float time,
                                      int direction)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  if (!*priv->marker_events)
    *priv->marker_events = g_ptr_array_new_with_free_func (marker_event_free);

  MarkerEvent *event = g_new (MarkerEvent, 1);
  *event = (MarkerEvent){ g_object_ref (action), g_strdup (name), time, direction };
  g_ptr_array_add (*priv->marker_events, event);
}

/**
 * gthree_animation_mixer_new:
 * @root: the default animation target and root of its animated descendants
 *
 * Creates a mixer and retains @root. Tracks resolve their target properties relative to this
 * object unless a different root is supplied when creating an action.
 *
 * Returns: (transfer full): a new #GthreeAnimationMixer
 */
GthreeAnimationMixer *
gthree_animation_mixer_new (GthreeObject *root)
{
  GthreeAnimationMixer *mixer = g_object_new (GTHREE_TYPE_ANIMATION_MIXER, NULL);
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  priv->root = g_object_ref (root);

  return mixer;
}

gboolean
_gthree_animation_mixer_is_active_action (GthreeAnimationMixer *mixer,
                                          GthreeAnimationAction *action)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeAnimationActionMixerData *action_data = _gthree_animation_action_get_mixer_data (action);
  int index = action_data->cache_index;

  return index != -1 && index < priv->n_active_actions;
}

static void
_gthree_animation_mixer_add_inactive_binding (GthreeAnimationMixer *mixer,
                                              GthreePropertyMixer *binding,
                                              GthreeObject *root,
                                              const char *track_name)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GHashTable *bindings_by_name;

  bindings_by_name =
      root ? g_hash_table_lookup (priv->bindings_by_root_and_name, root) : priv->property_bindings;
  if (bindings_by_name == NULL)
    {
      bindings_by_name = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
      g_hash_table_insert (priv->bindings_by_root_and_name, g_object_ref (root), bindings_by_name);
    }

  g_hash_table_insert (bindings_by_name, g_strdup (track_name), g_object_ref (binding));

  binding->cache_index = priv->bindings->len;
  g_ptr_array_add (priv->bindings, g_object_ref (binding));
}

static void
_gthree_animation_mixer_remove_inactive_binding (GthreeAnimationMixer *mixer,
                                                 GthreePropertyMixer *binding)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreePropertyBinding *prop_binding;
  GthreePropertyMixer *last_inactive_binding;
  GthreeObject *root;
  const char *track_name;
  GHashTable *bindings_by_name;
  int cache_index;

  prop_binding = gthree_property_mixer_get_binding (binding);

  root = gthree_property_binding_get_root (prop_binding);
  track_name = gthree_property_binding_get_path (prop_binding);

  bindings_by_name =
      root ? g_hash_table_lookup (priv->bindings_by_root_and_name, root) : priv->property_bindings;

  last_inactive_binding = g_ptr_array_index (priv->bindings, priv->bindings->len - 1);
  cache_index = binding->cache_index;

  last_inactive_binding->cache_index = cache_index;
  binding->cache_index = -1;
  g_ptr_array_remove_index_fast (priv->bindings, cache_index);

  g_hash_table_remove (bindings_by_name, track_name);

  if (root && g_hash_table_size (bindings_by_name) == 0)
    g_hash_table_remove (priv->bindings_by_root_and_name, root);
}

static void
_gthree_animation_mixer_add_inactive_action (GthreeAnimationMixer *mixer,
                                             GthreeAnimationAction *action,
                                             GthreeAnimationClip *clip,
                                             GthreeObject *root)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  ClipInfo *clip_info = g_hash_table_lookup (priv->actions_by_clip, clip);
  GthreeAnimationActionMixerData *action_data = _gthree_animation_action_get_mixer_data (action);

  if (clip_info == NULL)
    {
      clip_info = clip_info_new ();
      g_ptr_array_add (clip_info->known_actions, g_object_ref (action));
      action_data->by_clip_cache_index = 0;
      g_hash_table_insert (priv->actions_by_clip, g_object_ref (clip), clip_info);
    }
  else
    {
      action_data->by_clip_cache_index = clip_info->known_actions->len;
      g_ptr_array_add (clip_info->known_actions, g_object_ref (action));
    }

  action_data->cache_index = priv->actions->len;
  g_ptr_array_add (priv->actions, g_object_ref (action));
  g_hash_table_insert (clip_info->action_by_root, g_object_ref (root), g_object_ref (action));
}

static void
_gthree_animation_mixer_remove_inactive_bindings_for_action (GthreeAnimationMixer *mixer,
                                                             GthreeAnimationAction *action)
{
  GPtrArray *bindings;
  int i;

  bindings = _gthree_animation_action_get_property_bindings (action);

  for (i = 0; i < bindings->len; i++)
    {
      GthreePropertyMixer *binding = g_ptr_array_index (bindings, i);

      if (binding && --binding->reference_count == 0)
        _gthree_animation_mixer_remove_inactive_binding (mixer, binding);
    }
}

static void
_gthree_animation_mixer_remove_inactive_action (GthreeAnimationMixer *mixer,
                                                GthreeAnimationAction *action)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeAnimationActionMixerData *action_data = _gthree_animation_action_get_mixer_data (action);
  GthreeAnimationAction *last_inactive_action;
  GthreeAnimationActionMixerData *last_inactive_action_data;
  GthreeAnimationAction *last_known_action;
  GthreeAnimationActionMixerData *last_known_action_data;
  GthreeAnimationClip *clip;
  ClipInfo *actions_for_clip;
  GPtrArray *known_actions_for_clip;
  int by_clip_cache_index;
  int cache_index;
  GthreeObject *root;

  last_inactive_action = g_ptr_array_index (priv->actions, priv->actions->len - 1);
  last_inactive_action_data = _gthree_animation_action_get_mixer_data (last_inactive_action);

  cache_index = action_data->cache_index;

  last_inactive_action_data->cache_index = cache_index;

  g_ptr_array_remove_index_fast (priv->actions, cache_index);

  action_data->cache_index = -1;

  clip = gthree_animation_action_get_clip (action);

  actions_for_clip = g_hash_table_lookup (priv->actions_by_clip, clip);

  known_actions_for_clip = actions_for_clip->known_actions;
  last_known_action = g_ptr_array_index (known_actions_for_clip, known_actions_for_clip->len - 1);
  last_known_action_data = _gthree_animation_action_get_mixer_data (last_known_action);
  by_clip_cache_index = action_data->by_clip_cache_index;

  last_known_action_data->by_clip_cache_index = by_clip_cache_index;
  g_ptr_array_remove_index_fast (known_actions_for_clip, by_clip_cache_index);
  action_data->by_clip_cache_index = -1;

  root = gthree_animation_action_get_root (action);
  _gthree_animation_mixer_remove_inactive_bindings_for_action (mixer, action);
  g_hash_table_remove (actions_for_clip->action_by_root, root);

  if (known_actions_for_clip->len == 0)
    g_hash_table_remove (priv->actions_by_clip, clip);
}

/**
 * gthree_animation_mixer_bind_property:
 * @mixer: an animation mixer
 * @root: (nullable): an action root, or `NULL` for the default root
 * @track_name: the exact name of the track to bind
 * @target: (nullable): the target object, or `NULL` to remove the binding
 * @property_name: (nullable): the property name, or `NULL` when removing the binding
 * @error: (nullable): return location for an error
 *
 * Registers a named binding and retains @target. The property must be readable and writable
 * and use a float, double, boolean, string, Graphene vector or quaternion. Tracks must match
 * the property width and use its corresponding type for booleans, strings and quaternions.
 * Tracks bound to the same object and property on this mixer share their blended value.
 *
 * Set the binding before creating actions that use it. Uncache those actions before
 * changing or removing the binding.
 *
 * Returns: whether the binding was registered or removed
 */
gboolean
gthree_animation_mixer_bind_property (GthreeAnimationMixer *mixer,
                                      GthreeObject *root,
                                      const char *track_name,
                                      GObject *target,
                                      const char *property_name,
                                      GError **error)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GParamSpec *property =
      target && property_name
          ? g_object_class_find_property (G_OBJECT_GET_CLASS (target), property_name)
          : NULL;

  if (!track_name || !*track_name ||
      (target && !gthree_property_binding_get_property_size (property)))
    {
      g_set_error_literal (
          error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
          "A track name and a supported readable and writable property are required");
      return FALSE;
    }

  root = root ? root : priv->root;
  for (guint i = 0; i < priv->actions->len; i++)
    {
      GthreeAnimationAction *action = g_ptr_array_index (priv->actions, i);
      if (gthree_animation_action_get_root (action) != root)
        continue;

      GthreeAnimationClip *clip = gthree_animation_action_get_clip (action);
      for (int j = 0; j < gthree_animation_clip_get_n_tracks (clip); j++)
        if (strcmp (track_name, gthree_keyframe_track_get_name (
                                    gthree_animation_clip_get_track (clip, j))) == 0)
          {
            g_set_error (error, G_IO_ERROR, G_IO_ERROR_BUSY,
                         "Uncache actions using track %s before changing its binding", track_name);
            return FALSE;
          }
    }

  GHashTable *properties = g_hash_table_lookup (priv->registered_properties, root);
  if (!target)
    {
      if (properties && g_hash_table_remove (properties, track_name) &&
          g_hash_table_size (properties) == 0)
        g_hash_table_remove (priv->registered_properties, root);
      return TRUE;
    }

  if (!properties)
    {
      properties = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
      g_hash_table_insert (priv->registered_properties, g_object_ref (root), properties);
    }
  g_hash_table_replace (properties, g_strdup (track_name),
                        gthree_property_binding_new_for_property (target, property));
  return TRUE;
}

static gboolean
material_uses_resource (GthreeMaterial *material, GObject *target)
{
  if (G_OBJECT (material) == target)
    return TRUE;
  if (!material || !GTHREE_IS_TEXTURE (target))
    return FALSE;

  guint count;
  g_autofree GParamSpec **properties =
      g_object_class_list_properties (G_OBJECT_GET_CLASS (material), &count);
  for (guint i = 0; i < count; i++)
    {
      GParamSpec *property = properties[i];
      if ((property->flags & G_PARAM_READABLE) &&
          g_type_is_a (G_PARAM_SPEC_VALUE_TYPE (property), GTHREE_TYPE_TEXTURE))
        {
          g_auto (GValue) value = G_VALUE_INIT;
          g_value_init (&value, G_PARAM_SPEC_VALUE_TYPE (property));
          g_object_get_property (G_OBJECT (material), property->name, &value);
          if (g_value_get_object (&value) == target)
            return TRUE;
        }
    }
  return FALSE;
}

static gboolean
root_uses_mesh_resource (GthreeObject *root, GObject *target)
{
  if (GTHREE_IS_MESH (root))
    {
      GthreeMesh *mesh = GTHREE_MESH (root);
      for (int i = 0; i < gthree_mesh_get_n_materials (mesh); i++)
        if (material_uses_resource (gthree_mesh_get_material (mesh, i), target))
          return TRUE;
    }

  for (GthreeObject *child = gthree_object_get_first_child (root); child;
       child = gthree_object_get_next_sibling (child))
    if (root_uses_mesh_resource (child, target))
      return TRUE;
  return FALSE;
}

static gboolean
root_contains_target (GthreeObject *root, GObject *target)
{
  if (!GTHREE_IS_OBJECT (target))
    return root_uses_mesh_resource (root, target);

  for (GthreeObject *object = GTHREE_OBJECT (target); object;
       object = gthree_object_get_parent (object))
    if (object == root)
      return TRUE;
  return FALSE;
}

static void
_gthree_animation_mixer_bind_action (GthreeAnimationMixer *mixer, GthreeAnimationAction *action)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeObject *root = gthree_animation_action_get_root (action);
  GthreeAnimationClip *clip = gthree_animation_action_get_clip (action);
  GPtrArray *bindings = _gthree_animation_action_get_property_bindings (action);
  GHashTable *properties = g_hash_table_lookup (priv->registered_properties, root);

  for (int i = 0; i < gthree_animation_clip_get_n_tracks (clip); i++)
    {
      GthreeKeyframeTrack *track = gthree_animation_clip_get_track (clip, i);
      const char *track_name = gthree_keyframe_track_get_name (track);
      g_autoptr(GthreePropertyMixer) old_binding = g_ptr_array_index (bindings, i);
      g_ptr_array_index (bindings, i) = NULL;

      GthreePropertyBinding *property =
          properties ? g_hash_table_lookup (properties, track_name) : NULL;
      if (!property && _gthree_keyframe_track_requires_named_binding (track))
        continue;
      g_autoptr(GthreePropertyBinding) imported_binding = NULL;
      const char *property_name;
      GObject *target = _gthree_keyframe_track_get_property_target (track, &property_name);
      if (!property && target)
        {
          if (!root_contains_target (root, target))
            continue;
          GParamSpec *spec =
              g_object_class_find_property (G_OBJECT_GET_CLASS (target), property_name);
          imported_binding = gthree_property_binding_new_for_property (target, spec);
          property = imported_binding;
        }
      GthreeValueType value_type = gthree_keyframe_track_get_value_type (track);
      if (!property &&
          (value_type == GTHREE_VALUE_TYPE_BOOLEAN || value_type == GTHREE_VALUE_TYPE_STRING))
        {
          imported_binding = gthree_property_binding_new_for_discrete_path (root, track_name);
          if (!imported_binding)
            {
              g_warning ("Track %s could not resolve a boolean or string property", track_name);
              continue;
            }
          property = imported_binding;
        }
      if (property && !gthree_property_binding_matches_track (property, track))
        {
          g_warning ("Track %s does not match the type of its property", track_name);
          continue;
        }

      GthreeObject *binding_root = property ? NULL : root;
      const char *key = property ? gthree_property_binding_get_path (property) : track_name;
      GHashTable *cache = property ? priv->property_bindings
                                   : g_hash_table_lookup (priv->bindings_by_root_and_name, root);
      GthreePropertyMixer *binding = cache ? g_hash_table_lookup (cache, key) : NULL;
      g_autoptr(GthreePropertyMixer) new_mixer = NULL;

      if (!binding)
        {
          g_autoptr(GthreePropertyBinding) new_binding = NULL;
          if (!property)
            {
              new_binding = gthree_property_binding_new (root, track_name);
              property = new_binding;
            }
          new_mixer = gthree_property_mixer_new (property, value_type,
                                                 gthree_keyframe_track_get_value_size (track));
          binding = new_mixer;
          _gthree_animation_mixer_add_inactive_binding (mixer, binding, binding_root, key);
        }

      binding->reference_count++;
      g_ptr_array_index (bindings, i) = g_object_ref (binding);
    }
}

void
_gthree_animation_mixer_lend_binding (GthreeAnimationMixer *mixer, GthreePropertyMixer *binding)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  int prev_index, last_active_index;
  GthreePropertyMixer *first_inactive_binding;

  // Note: this just moves the bindings around, so no ref/unref needed

  prev_index = binding->cache_index;
  last_active_index = priv->n_active_bindings++;

  first_inactive_binding = g_ptr_array_index (priv->bindings, last_active_index);

  binding->cache_index = last_active_index;
  g_ptr_array_index (priv->bindings, last_active_index) = binding;

  first_inactive_binding->cache_index = prev_index;
  g_ptr_array_index (priv->bindings, prev_index) = first_inactive_binding;
}

void
_gthree_animation_mixer_take_back_binding (GthreeAnimationMixer *mixer,
                                           GthreePropertyMixer *binding)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  int prev_index, first_inactive_index;
  GthreePropertyMixer *last_active_binding;

  // Note: this just moves the bindings around, so no ref/unref needed

  prev_index = binding->cache_index;
  first_inactive_index = --priv->n_active_bindings;

  last_active_binding = g_ptr_array_index (priv->bindings, first_inactive_index);

  binding->cache_index = first_inactive_index;
  g_ptr_array_index (priv->bindings, first_inactive_index) = binding;

  last_active_binding->cache_index = prev_index;
  g_ptr_array_index (priv->bindings, prev_index) = last_active_binding;
}

void
_gthree_animation_mixer_lend_action (GthreeAnimationMixer *mixer, GthreeAnimationAction *action)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeAnimationActionMixerData *action_data = _gthree_animation_action_get_mixer_data (action);
  int prev_index, last_active_index;
  GthreeAnimationAction *first_inactive_action;
  GthreeAnimationActionMixerData *first_inactive_action_data;

  // [ active actions |  inactive actions  ]
  // [  active actions >| inactive actions ]
  //                 s        a
  //                  <-swap->
  //                 a        s
  //
  // Note: this just moves the actions around, so no ref/unref needed

  prev_index = action_data->cache_index;
  g_clear_pointer (&priv->active_actions, g_ptr_array_unref);
  last_active_index = priv->n_active_actions++;

  first_inactive_action = g_ptr_array_index (priv->actions, last_active_index);
  first_inactive_action_data = _gthree_animation_action_get_mixer_data (first_inactive_action);

  action_data->cache_index = last_active_index;
  g_ptr_array_index (priv->actions, last_active_index) = action;

  first_inactive_action_data->cache_index = prev_index;
  g_ptr_array_index (priv->actions, prev_index) = first_inactive_action;
}

void
_gthree_animation_mixer_take_back_action (GthreeAnimationMixer *mixer,
                                          GthreeAnimationAction *action)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeAnimationActionMixerData *action_data = _gthree_animation_action_get_mixer_data (action);
  int prev_index, first_inactive_index;
  GthreeAnimationAction *last_active_action;
  GthreeAnimationActionMixerData *last_active_action_data;

  // [  active actions  | inactive actions ]
  // [ active actions |< inactive actions  ]
  //        a        s
  //         <-swap->
  //        s        a
  //
  // Note: this just moves the actions around, so no ref/unref needed

  prev_index = action_data->cache_index;
  g_clear_pointer (&priv->active_actions, g_ptr_array_unref);
  first_inactive_index = --priv->n_active_actions;

  last_active_action = g_ptr_array_index (priv->actions, first_inactive_index);
  last_active_action_data = _gthree_animation_action_get_mixer_data (last_active_action);

  action_data->cache_index = first_inactive_index;
  g_ptr_array_index (priv->actions, first_inactive_index) = action;

  last_active_action_data->cache_index = prev_index;
  g_ptr_array_index (priv->actions, prev_index) = last_active_action;
}

GthreeInterpolant *
_gthree_animation_mixer_lend_control_interpolant (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  int last_active_index = priv->n_active_control_interpolants++;
  GthreeInterpolant *interpolant;

  if (last_active_index < priv->control_interpolants->len)
    {
      interpolant = g_ptr_array_index (priv->control_interpolants, last_active_index);
    }
  else
    {
      g_autoptr(GthreeAttributeArray) times =
                    gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 2, 1);
      g_autoptr(GthreeAttributeArray) values =
                    gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 2, 1);

      interpolant = gthree_linear_interpolant_new (times, values);

      _gthree_interpolant_set_cache_index (interpolant, last_active_index);
      g_ptr_array_add (priv->control_interpolants, interpolant);
    }

  return interpolant;
}

void
_gthree_animation_mixer_take_back_control_interpolant (GthreeAnimationMixer *mixer,
                                                       GthreeInterpolant *interpolant)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  int prev_index, first_inactive_index;
  GthreeInterpolant *last_active_interpolant;

  prev_index = _gthree_interpolant_get_cache_index (interpolant);
  first_inactive_index = --priv->n_active_control_interpolants;
  last_active_interpolant = g_ptr_array_index (priv->control_interpolants, first_inactive_index);

  _gthree_interpolant_set_cache_index (interpolant, first_inactive_index);
  g_ptr_array_index (priv->control_interpolants, first_inactive_index) = interpolant;

  _gthree_interpolant_set_cache_index (last_active_interpolant, prev_index);
  g_ptr_array_index (priv->control_interpolants, prev_index) = last_active_interpolant;
}

void
_gthree_animation_mixer_activate_action (GthreeAnimationMixer *mixer, GthreeAnimationAction *action)
{
  if (!_gthree_animation_mixer_is_active_action (mixer, action))
    {
      GthreeAnimationActionMixerData *action_data =
          _gthree_animation_action_get_mixer_data (action);
      GPtrArray *bindings;
      int i;

      if (action_data->cache_index == -1)
        {
          // this action has been forgotten by the cache, but the user
          // appears to be still using it -> rebind
          GthreeObject *root = gthree_animation_action_get_root (action);
          GthreeAnimationClip *clip = gthree_animation_action_get_clip (action);
          _gthree_animation_mixer_bind_action (mixer, action);
          _gthree_animation_mixer_add_inactive_action (mixer, action, clip, root);
        }

      // increment reference counts / sort out state
      bindings = _gthree_animation_action_get_property_bindings (action);
      for (i = 0; i < bindings->len; i++)
        {
          GthreePropertyMixer *binding = g_ptr_array_index (bindings, i);
          if (binding && binding->use_count++ == 0)
            {
              _gthree_animation_mixer_lend_binding (mixer, binding);
              gthree_property_mixer_save_original_state (binding);
            }
        }
      _gthree_animation_mixer_lend_action (mixer, action);
    }
}

void
_gthree_animation_mixer_deactivate_action (GthreeAnimationMixer *mixer,
                                           GthreeAnimationAction *action)
{
  if (_gthree_animation_mixer_is_active_action (mixer, action))
    {
      GPtrArray *bindings;
      int i;

      // decrement reference counts / sort out state
      bindings = _gthree_animation_action_get_property_bindings (action);
      for (i = 0; i < bindings->len; i++)
        {
          GthreePropertyMixer *binding = g_ptr_array_index (bindings, i);
          if (binding && --binding->use_count == 0)
            {
              gthree_property_mixer_restore_original_state (binding);
              _gthree_animation_mixer_take_back_binding (mixer, binding);
            }
        }

      _gthree_animation_mixer_take_back_action (mixer, action);
    }
}

//TODO:
//_controlInterpolantsResultBuffer: new Float32Array( 1 ),

// return an action for a clip optionally using a custom root target
// object (this method allocates a lot of dynamic memory in case a
// previously unknown clip/root combination is specified)
/**
 * gthree_animation_mixer_clip_action:
 * @mixer: an animation mixer
 * @clip: an animation clip
 * @optional_root: (nullable): the target root, or `NULL` to use the mixer's root
 *
 * Gets the action for this clip and root, creating it on first use. Call
 * gthree_animation_action_play() on the action to activate it.
 *
 * Returns: (transfer none): the action owned by @mixer
 */
GthreeAnimationAction *
gthree_animation_mixer_clip_action (GthreeAnimationMixer *mixer,
                                    GthreeAnimationClip *clip,
                                    GthreeObject *optional_root)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeObject *root;
  ClipInfo *clip_info;
  g_autoptr(GthreeAnimationAction) new_action = NULL;

  root = optional_root ? optional_root : priv->root;
  clip_info = g_hash_table_lookup (priv->actions_by_clip, clip);

  if (clip_info)
    {
      GthreeAnimationAction *existing_action =
          g_hash_table_lookup (clip_info->action_by_root, root);

      if (existing_action)
        return existing_action;

    }

  // allocate all resources required to run it
  new_action = _gthree_animation_action_new (mixer, clip, optional_root);

  _gthree_animation_mixer_bind_action (mixer, new_action);

  // and make the action known to the memory manager
  _gthree_animation_mixer_add_inactive_action (mixer, new_action, clip, root);

  return new_action;
}

// get an existing action
/**
 * gthree_animation_mixer_existing_action:
 * @mixer: an animation mixer
 * @clip: an animation clip
 * @optional_root: (nullable): the target root, or `NULL` to use the mixer's root
 *
 * Looks up an action for this clip and root without creating one.
 *
 * Returns: (transfer none) (nullable): the existing action, or `NULL` if there is none
 */
GthreeAnimationAction *
gthree_animation_mixer_existing_action (GthreeAnimationMixer *mixer,
                                        GthreeAnimationClip *clip,
                                        GthreeObject *optional_root)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  GthreeObject *root;
  ClipInfo *clip_info;
  g_autoptr(GthreeAnimationAction) new_action = NULL;

  root = optional_root ? optional_root : priv->root;
  clip_info = g_hash_table_lookup (priv->actions_by_clip, clip);

  if (clip_info)
    {
      GthreeAnimationAction *existing_action =
          g_hash_table_lookup (clip_info->action_by_root, root);

      if (existing_action)
        return existing_action;
    }

  return NULL;
}

// deactivates all previously scheduled actionsG
/**
 * gthree_animation_mixer_stop_all_action:
 * @mixer: an animation mixer
 *
 * Stops and resets all active actions on this mixer. The actions remain available through
 * gthree_animation_mixer_clip_action().
 */
void
gthree_animation_mixer_stop_all_action (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  while (priv->n_active_actions > 0)
    gthree_animation_action_stop (g_ptr_array_index (priv->actions, priv->n_active_actions - 1));
}

// advance the time and update apply the animation
/**
 * gthree_animation_mixer_update:
 * @mixer: an animation mixer
 * @delta_time: elapsed time in seconds
 *
 * Advances the mixer clock by @delta_time multiplied by the mixer time scale, then evaluates
 * the active actions and applies their results to the target properties.
 */
void
gthree_animation_mixer_update (GthreeAnimationMixer *mixer, float delta_time)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  float time, time_direction;
  int accu_index, i;
  g_autoptr(GPtrArray) marker_events = NULL;
  GPtrArray **previous_events = priv->marker_events;

  priv->marker_events =
      !priv->seeking && g_signal_has_handler_pending (mixer, signals[MARKER], 0, TRUE)
          ? &marker_events
          : NULL;

  delta_time *= priv->time_scale;

  priv->time += delta_time;
  time = priv->time;

  if (delta_time >= 0)
    time_direction = 1;
  else
    time_direction = -1;

  priv->accu_index ^= 1;
  accu_index = priv->accu_index;

  /* A loop or finished handler can stop and uncache actions during update. */
  if (priv->active_actions == NULL)
    {
      priv->active_actions = g_ptr_array_new_with_free_func (g_object_unref);
      for (i = 0; i < priv->n_active_actions; i++)
        g_ptr_array_add (priv->active_actions, g_object_ref (g_ptr_array_index (priv->actions, i)));
    }
  g_autoptr(GPtrArray) actions = g_ptr_array_ref (priv->active_actions);
  for (i = 0; i < actions->len; i++)
    {
      GthreeAnimationAction *action = g_ptr_array_index (actions, i);
      if (_gthree_animation_mixer_is_active_action (mixer, action))
        _gthree_animation_action_update (action, time, delta_time, time_direction, accu_index);
    }

  for (i = 0; i < priv->n_active_bindings; i++)
    {
      GthreePropertyMixer *binding = g_ptr_array_index (priv->bindings, i);

      gthree_property_mixer_apply (binding, accu_index);
    }

  priv->marker_events = previous_events;
  if (marker_events)
    for (guint j = 0; j < marker_events->len; j++)
      {
        MarkerEvent *event = g_ptr_array_index (marker_events, j);
        g_signal_emit (mixer, signals[MARKER], 0, event->action, event->name, event->time,
                       event->direction);
      }
}

// free all resources specific to a particular clip
/**
 * gthree_animation_mixer_uncache_clip:
 * @mixer: an animation mixer
 * @clip: an animation clip
 *
 * Deactivates and removes the cached actions for @clip, across all roots on this mixer.
 * Fetch a new action before playing the clip again.
 */
void
gthree_animation_mixer_uncache_clip (GthreeAnimationMixer *mixer, GthreeAnimationClip *clip)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);
  ClipInfo *info = g_hash_table_lookup (priv->actions_by_clip, clip);

  if (info)
    for (guint i = info->known_actions->len; i > 0; i--)
      {
        GthreeAnimationAction *action = g_ptr_array_index (info->known_actions, i - 1);
        _gthree_animation_mixer_deactivate_action (mixer, action);
        _gthree_animation_mixer_remove_inactive_action (mixer, action);
      }
}

// free all resources specific to a particular root target object
/**
 * gthree_animation_mixer_uncache_root:
 * @mixer: an animation mixer
 * @object: the target root to remove from the cache
 *
 * Deactivates and removes the actions associated with @object and releases its cached
 * bindings.
 */
void
gthree_animation_mixer_uncache_root (GthreeAnimationMixer *mixer, GthreeObject *object)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  for (guint i = priv->actions->len; i > 0; i--)
    {
      GthreeAnimationAction *action = g_ptr_array_index (priv->actions, i - 1);
      if (gthree_animation_action_get_root (action) == object)
        {
          _gthree_animation_mixer_deactivate_action (mixer, action);
          _gthree_animation_mixer_remove_inactive_action (mixer, action);
        }
    }
}

// remove a targeted clip from the cache
/**
 * gthree_animation_mixer_uncache_action:
 * @mixer: an animation mixer
 * @clip: an animation clip
 * @optional_root: (nullable): the target root, or `NULL` to use the mixer's root
 *
 * Deactivates and removes the cached action for this clip and root.
 */
void
gthree_animation_mixer_uncache_action (GthreeAnimationMixer *mixer,
                                       GthreeAnimationClip *clip,
                                       GthreeObject *optional_root)
{
  GthreeAnimationAction *action;

  action = gthree_animation_mixer_existing_action (mixer, clip, optional_root);
  if (action)
    {
      _gthree_animation_mixer_deactivate_action (mixer, action);
      _gthree_animation_mixer_remove_inactive_action (mixer, action);
    }
}

/**
 * gthree_animation_mixer_get_time:
 * @mixer: an animation mixer
 *
 * Returns: the mixer clock in seconds
 */
float
gthree_animation_mixer_get_time (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  return priv->time;
}

/**
 * gthree_animation_mixer_set_time:
 * @mixer: an animation mixer
 * @time: the seek time in seconds, before applying the mixer time scale
 *
 * Resets the clock and the local time of each cached action to zero, then advances the mixer
 * with @time. Use a mixer time scale of 1 to seek to an exact mixer time.
 */
void
gthree_animation_mixer_set_time (GthreeAnimationMixer *mixer, float time)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  priv->time = 0;

  for (int i = 0; i < (int) priv->actions->len; i++)
    {
      GthreeAnimationAction *action = g_ptr_array_index (priv->actions, i);
      gthree_animation_action_set_time (action, 0);
    }

  gboolean was_seeking = priv->seeking;
  priv->seeking = TRUE;
  gthree_animation_mixer_update (mixer, time);
  priv->seeking = was_seeking;
}

float
gthree_animation_mixer_get_time_scale (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  return priv->time_scale;
}

/**
 * gthree_animation_mixer_set_time_scale:
 * @mixer: an animation mixer
 * @time_scale: the multiplier for elapsed time
 *
 * Changes the playback rate for all actions on this mixer. The default is 1. A value of zero
 * freezes the mixer clock. Negative values advance the clock backwards.
 */
void
gthree_animation_mixer_set_time_scale (GthreeAnimationMixer *mixer, float time_scale)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  priv->time_scale = time_scale;
}

// return this mixer's root target object
/**
 * gthree_animation_mixer_get_root:
 * @mixer: an animation mixer
 *
 * Returns: (transfer none): the mixer's default target root
 */
GthreeObject *
gthree_animation_mixer_get_root (GthreeAnimationMixer *mixer)
{
  GthreeAnimationMixerPrivate *priv = gthree_animation_mixer_get_instance_private (mixer);

  return priv->root;
}

void
_gthree_animation_mixer_displatch_finished (GthreeAnimationMixer *mixer,
                                            GthreeAnimationAction *action,
                                            int direction)
{
  g_signal_emit (mixer, signals[FINISHED], 0, action, direction);
}

void
_gthree_animation_mixer_displatch_loop (GthreeAnimationMixer *mixer,
                                        GthreeAnimationAction *action,
                                        int loop_delta)
{
  g_signal_emit (mixer, signals[LOOP], 0, action, loop_delta);
}

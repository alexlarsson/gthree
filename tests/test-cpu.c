#include <gthree/gthree.h>
#include <graphene-gobject.h>
#include <math.h>

typedef struct {
  GObject parent;
  graphene_vec3_t *value;
} TestAnimationTarget;

typedef GObjectClass TestAnimationTargetClass;

G_DEFINE_TYPE (TestAnimationTarget, test_animation_target, G_TYPE_OBJECT)

static void
test_animation_target_get_property (GObject *object, guint id, GValue *value, GParamSpec *spec)
{
  TestAnimationTarget *target = (TestAnimationTarget *) object;
  g_value_set_boxed (value, target->value);
}

static void
test_animation_target_set_property (GObject *object,
                                    guint id,
                                    const GValue *value,
                                    GParamSpec *spec)
{
  TestAnimationTarget *target = (TestAnimationTarget *) object;
  g_clear_pointer (&target->value, graphene_vec3_free);
  target->value = g_value_dup_boxed (value);
}

static void
test_animation_target_finalize (GObject *object)
{
  TestAnimationTarget *target = (TestAnimationTarget *) object;
  g_clear_pointer (&target->value, graphene_vec3_free);
  G_OBJECT_CLASS (test_animation_target_parent_class)->finalize (object);
}

static void
test_animation_target_class_init (TestAnimationTargetClass *klass)
{
  klass->get_property = test_animation_target_get_property;
  klass->set_property = test_animation_target_set_property;
  klass->finalize = test_animation_target_finalize;
  g_object_class_install_property (
      klass, 1, g_param_spec_boxed ("value", NULL, NULL, GRAPHENE_TYPE_VEC3, G_PARAM_READWRITE));
}

static void
test_animation_target_init (TestAnimationTarget *target)
{
}

static void
integer_attribute_reads (void)
{
  g_autoptr(GthreeAttributeArray) array =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_INT16, 2, 5);
  const gint16 data[] = { G_MININT16, 0, 16384, G_MAXINT16 };
  memcpy (gthree_attribute_array_peek_int16_at (array, 1, 1), data, sizeof data);
  g_autoptr(GthreeAttribute) raw =
                gthree_attribute_new_with_array_interleaved ("raw", array, FALSE, 4, 1, 2);
  g_autoptr(GthreeAttribute) normalized =
                gthree_attribute_new_with_array_interleaved ("normalized", array, TRUE, 4, 1, 2);
  graphene_point3d_t point;
  gthree_attribute_get_point3d (raw, 1, &point);
  g_assert_cmpfloat (point.x, ==, G_MININT16);
  g_assert_cmpfloat (point.z, ==, 16384);

  graphene_vec4_t vector;
  gthree_attribute_get_vec4 (normalized, 1, &vector);
  g_assert_cmpfloat (graphene_vec4_get_x (&vector), ==, -1);
  g_assert_cmpfloat (graphene_vec4_get_z (&vector), ==, 16384.f / 32767);
  g_assert_cmpfloat (graphene_vec4_get_w (&vector), ==, 1);
  float x, y, z, w;
  gthree_attribute_get_xyzw (normalized, 1, &x, &y, &z, &w);
  g_assert_cmpfloat (x, ==, -1);
  g_assert_cmpfloat (w, ==, 1);

  g_autoptr(GthreeAttribute) uv =
                gthree_attribute_new ("uv", GTHREE_ATTRIBUTE_TYPE_UINT8, 1, 2, TRUE);
  guint8 *values = gthree_attribute_peek_uint8 (uv);
  values[0] = 128;
  values[1] = 255;
  graphene_vec2_t coords;
  gthree_attribute_get_vec2 (uv, 0, &coords);
  g_assert_cmpfloat (graphene_vec2_get_x (&coords), ==, 128.f / 255);
  g_assert_cmpfloat (graphene_vec2_get_y (&coords), ==, 1);
}

static void
integer_geometry (void)
{
  const gint8 vertices[] = { -128, -127, 0, 0, 127, -127, 0, 0, 127, 127, 0, 0 };
  g_autoptr(GthreeAttributeArray) array =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_INT8, 3, 4);
  memcpy (gthree_attribute_array_peek_int8 (array), vertices, sizeof vertices);
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_with_array_interleaved ("position", array, TRUE, 3, 0, 3);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  gthree_geometry_add_attribute (geometry, "position", position);
  const graphene_box_t *box = gthree_geometry_get_bounding_box (geometry);
  graphene_point3d_t min, max;
  graphene_box_get_min (box, &min);
  graphene_box_get_max (box, &max);
  g_assert_cmpfloat (min.x, ==, -1);
  g_assert_cmpfloat (max.y, ==, 1);
  const graphene_sphere_t *sphere = gthree_geometry_get_bounding_sphere (geometry);
  g_assert_cmpfloat_with_epsilon (graphene_sphere_get_radius (sphere), sqrtf (2), 0.00001);

  g_autoptr(GthreeAttribute) normal =
                gthree_attribute_new ("normal", GTHREE_ATTRIBUTE_TYPE_INT8, 3, 3, TRUE);
  gthree_attribute_peek_int8 (normal)[0] = 63;
  gthree_geometry_add_attribute (geometry, "normal", normal);
  gthree_geometry_normalize_normals (geometry);
  graphene_vec3_t n;
  gthree_attribute_get_vec3 (gthree_geometry_get_normal (geometry), 0, &n);
  g_assert_true (graphene_vec3_equal (&n, graphene_vec3_x_axis ()));

  const guint16 indices[] = { 2, 1, 0 };
  g_autoptr(GthreeAttribute) index = gthree_attribute_new_from_uint16 ("index", indices, 3, 1);
  for (int indexed = 0; indexed <= 1; indexed++)
    {
      gthree_geometry_set_index (geometry, indexed ? index : NULL);
      gthree_geometry_add_attribute (geometry, "normal", normal);
      gthree_geometry_compute_vertex_normals (geometry);
      for (int i = 0; i < 3; i++)
        {
          gthree_attribute_get_vec3 (gthree_geometry_get_normal (geometry), i, &n);
          g_assert_cmpfloat_with_epsilon (graphene_vec3_get_z (&n), indexed ? -1 : 1, 0.00001);
        }
    }
  g_assert_cmpmem (gthree_attribute_peek_int8 (position), sizeof vertices, vertices,
                   sizeof vertices);
}

static void
resized_normals (void)
{
  const float vertices[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0 };
  const int counts[] = { 3, 6, 3 };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();

  for (guint i = 0; i < G_N_ELEMENTS (counts); i++)
    {
      g_autoptr(GthreeAttribute) position =
                    gthree_attribute_new_from_float ("position", vertices, counts[i], 3);
      gthree_geometry_add_attribute (geometry, "position", position);
      gthree_geometry_compute_vertex_normals (geometry);
      GthreeAttribute *normal = gthree_geometry_get_normal (geometry);
      g_assert_cmpint (gthree_attribute_get_count (normal), ==, counts[i]);
      for (int j = 0; j < counts[i]; j++)
        {
          graphene_vec3_t value;
          gthree_attribute_get_vec3 (normal, j, &value);
          g_assert_true (graphene_vec3_equal (&value, graphene_vec3_z_axis ()));
        }
    }
}

static void
reverse_ping_pong (void)
{
  const float t[] = { 0, 1 };
  const float v[] = { 0, 0, 0, 1, 0, 0 };
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_autoptr(GthreeAnimationClip) clip = gthree_animation_clip_new ("reverse", 1);
  g_autoptr(GthreeAttributeArray) times = gthree_attribute_array_new_from_float (t, 2, 1);
  g_autoptr(GthreeAttributeArray) values = gthree_attribute_array_new_from_float (v, 2, 3);
  g_autoptr(GthreeKeyframeTrack) track =
                gthree_vector_keyframe_track_new (".position", times, values);
  gthree_animation_clip_add_track (clip, track);
  GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_set_loop_mode (action, GTHREE_LOOP_MODE_PINGPONG, -1);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 0.25);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (gthree_object_get_position (root)), 0.25,
                                  0.00001);
  gthree_animation_action_set_effective_time_scale (action, -1);
  gthree_animation_mixer_update (mixer, 0.05);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (gthree_object_get_position (root)), 0.2,
                                  0.00001);
  gthree_animation_mixer_update (mixer, 0.3);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (gthree_object_get_position (root)), 0.1,
                                  0.00001);
}

static void
clamp_animation (void)
{
  const float t[] = { 0, 1 };
  const float v[] = { 2, 0, 0, 4, 0, 0 };
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_autoptr(GthreeAnimationClip) clip = gthree_animation_clip_new ("clamp", 1);
  g_autoptr(GthreeAttributeArray) times = gthree_attribute_array_new_from_float (t, 2, 1);
  g_autoptr(GthreeAttributeArray) values = gthree_attribute_array_new_from_float (v, 2, 3);
  g_autoptr(GthreeKeyframeTrack) track =
                gthree_vector_keyframe_track_new (".position", times, values);
  gthree_animation_clip_add_track (clip, track);
  GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_set_loop_mode (action, GTHREE_LOOP_MODE_ONCE, 1);
  g_assert_false (gthree_animation_action_get_clamp_when_finished (action));
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 1);
  g_assert_false (gthree_animation_action_get_enabled (action));
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 0);

  gthree_animation_action_reset (action);
  gthree_animation_action_set_clamp_when_finished (action, TRUE);
  gthree_animation_mixer_update (mixer, 1.25f);
  g_assert_true (gthree_animation_action_get_paused (action));
  g_assert_true (gthree_animation_action_get_enabled (action));
  gthree_animation_mixer_update (mixer, 1);
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 4);
  gthree_animation_action_stop (action);
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 0);

  gthree_animation_action_set_time (action, 1);
  gthree_animation_action_set_effective_time_scale (action, -1);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 1.25f);
  g_assert_true (gthree_animation_action_get_paused (action));
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 2);
  gthree_animation_action_stop (action);

  gthree_animation_action_set_effective_time_scale (action, 1);
  gthree_animation_action_set_loop_mode (action, GTHREE_LOOP_MODE_PINGPONG, 2);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 2.25f);
  g_assert_true (gthree_animation_action_get_paused (action));
  gthree_animation_mixer_update (mixer, 0.25f);
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 2);
}

static void
optimize_animation (gconstpointer data)
{
  GthreeInterpolationMode mode = GPOINTER_TO_INT (data);
  const float repeated[] = { 0, 1, 2, 3, 3, 4, 5, 6 };
  const float distinct[] = { 0, 1, 2, 2.5f, 3, 4, 5, 6 };
  const float *t = mode == GTHREE_INTERPOLATION_MODE_SMOOTH ? distinct : repeated;
  const float v[] = { 0, 0, 0, 0, 2, 2, 2, 2 };
  g_autoptr(GthreeAttributeArray) times = gthree_attribute_array_new_from_float (t, 8, 1);
  g_autoptr(GthreeAttributeArray) values = gthree_attribute_array_new_from_float (v, 8, 1);
  g_autoptr(GthreeKeyframeTrack) track = gthree_number_keyframe_track_new ("weight", times, values);
  gthree_keyframe_track_set_interpolation (track, mode);
  g_autoptr(GthreeInterpolant) before = gthree_keyframe_track_create_interpolant (track);

  g_autoptr(GthreeAnimationClip) clip = gthree_animation_clip_new ("plateaus", 6);
  gthree_animation_clip_add_track (clip, track);
  gthree_animation_clip_optimize (clip);
  GthreeAttributeArray *optimized_times = gthree_keyframe_track_get_times (track);
  g_assert_cmpint (gthree_attribute_array_get_count (optimized_times), ==,
                   mode == GTHREE_INTERPOLATION_MODE_SMOOTH ? 8 : 4);
  g_assert_cmpfloat (gthree_keyframe_track_get_end_time (track), ==, 6);
  g_assert_cmpmem (gthree_attribute_array_peek_float (times), sizeof repeated, t, sizeof repeated);
  g_assert_cmpmem (gthree_attribute_array_peek_float (values), sizeof v, v, sizeof v);

  g_autoptr(GthreeInterpolant) after = gthree_keyframe_track_create_interpolant (track);
  for (int i = 0; i <= 24; i++)
    {
      float sample = i * 0.25f;
      float a =
          gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (before, sample), 0, 0);
      float b =
          gthree_attribute_array_get_float_at (gthree_interpolant_evaluate (after, sample), 0, 0);
      g_assert_cmpfloat_with_epsilon (a, b, 0.00001f);
    }
}

static void
numeric_keyframe_array_types (void)
{
  const guint16 time_data[] = { 0, 2 };
  const double value_data[] = { 1, -3, 5, 3, 1, 9 };
  g_autoptr(GthreeAttributeArray) times =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_UINT16, 2, 1);
  g_autoptr(GthreeAttributeArray) values =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_DOUBLE, 2, 3);
  memcpy (gthree_attribute_array_peek_uint16 (times), time_data, sizeof time_data);
  memcpy (gthree_attribute_array_peek_double (values), value_data, sizeof value_data);

  g_autoptr(GthreeKeyframeTrack) track = gthree_vector_keyframe_track_new (".position", times,
                                                                          values);
  g_assert_cmpfloat (gthree_keyframe_track_get_end_time (track), ==, 2);
  gthree_keyframe_track_scale (track, 2);
  g_assert_cmpuint (gthree_attribute_array_peek_uint16 (times)[1], ==, 2);
  gthree_attribute_array_peek_double (values)[0] = 100;
  g_autoptr(GthreeInterpolant) interpolant = gthree_keyframe_track_create_interpolant (track);
  GthreeAttributeArray *sample = gthree_interpolant_evaluate (interpolant, 2);
  const float expected[] = { 2, -1, 7 };
  g_assert_cmpint (gthree_attribute_array_get_stride (sample), ==, G_N_ELEMENTS (expected));
  g_assert_cmpmem (gthree_attribute_array_peek_float (sample), sizeof expected, expected,
                   sizeof expected);

  GthreeAttributeArray *float_times = gthree_keyframe_track_get_times (track);
  GthreeAttributeArray *float_values = gthree_keyframe_track_get_values (track);
  g_autoptr(GthreeKeyframeTrack) shared =
                gthree_vector_keyframe_track_new (".scale", float_times, float_values);
  g_assert_true (gthree_keyframe_track_get_times (shared) == float_times);
  g_assert_true (gthree_keyframe_track_get_values (shared) == float_values);
}

static void
additive_animation (void)
{
  const float times_data[] = { 0, 1 };
  const float base_data[] = { 4, 0, 0, 4, 0, 0 };
  const float pose_data[] = { 8, 0, 0, 12, 0, 0 };
  const float source_data[] = { 10, 0, 0, 14, 0, 0 };
  const float extra_data[] = { -2, 0, 0, -2, 0, 0 };
  g_autoptr(GthreeAttributeArray) times = gthree_attribute_array_new_from_float (times_data, 2, 1);
  g_autoptr(GthreeAttributeArray) base_values =
                gthree_attribute_array_new_from_float (base_data, 2, 3);
  g_autoptr(GthreeAttributeArray) pose_values =
                gthree_attribute_array_new_from_float (pose_data, 2, 3);
  g_autoptr(GthreeAttributeArray) source_values =
                gthree_attribute_array_new_from_float (source_data, 2, 3);
  g_autoptr(GthreeAttributeArray) extra_values =
                gthree_attribute_array_new_from_float (extra_data, 2, 3);
  g_autoptr(GthreeKeyframeTrack) base_track =
                gthree_vector_keyframe_track_new (".position", times, base_values);
  g_autoptr(GthreeKeyframeTrack) pose_track =
                gthree_vector_keyframe_track_new (".position", times, pose_values);
  g_autoptr(GthreeKeyframeTrack) source_track =
                gthree_vector_keyframe_track_new (".position", times, source_values);
  g_autoptr(GthreeKeyframeTrack) extra_track =
                gthree_vector_keyframe_track_new (".position", times, extra_values);
  g_autoptr(GthreeAnimationClip) base = gthree_animation_clip_new ("base", 1);
  g_autoptr(GthreeAnimationClip) pose = gthree_animation_clip_new ("pose", 1);
  g_autoptr(GthreeAnimationClip) source = gthree_animation_clip_new ("source", 1);
  g_autoptr(GthreeAnimationClip) extra = gthree_animation_clip_new ("extra", 1);
  gthree_animation_clip_add_track (base, base_track);
  gthree_animation_clip_add_track (pose, pose_track);
  gthree_animation_clip_add_track (source, source_track);
  gthree_animation_clip_add_track (extra, extra_track);
  gthree_animation_clip_add_marker (source, "halfway", 0.5f);

  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeAnimationClip) delta =
                gthree_animation_clip_new_additive (source, pose, 0.5f, &error);
  g_assert_no_error (error);
  g_assert_nonnull (delta);
  g_assert_cmpint (gthree_animation_clip_get_blend_mode (delta), ==,
                   GTHREE_ANIMATION_BLEND_MODE_ADDITIVE);
  g_assert_cmpfloat (gthree_animation_clip_get_duration (delta), ==, 1);
  float marker_time;
  g_assert_cmpstr (gthree_animation_clip_get_marker (delta, 0, &marker_time), ==, "halfway");
  g_assert_cmpfloat (marker_time, ==, 0.5f);
  g_assert_cmpmem (gthree_attribute_array_peek_float (source_values), sizeof source_data,
                   source_data, sizeof source_data);
  g_assert_true (gthree_keyframe_track_get_times (gthree_animation_clip_get_track (delta, 0)) !=
                 times);

  g_autoptr(GthreeObject) root = gthree_object_new ();
  gthree_object_set_position_xyz (root, 2, 0, 0);
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  GthreeAnimationAction *base_action = gthree_animation_mixer_clip_action (mixer, base, NULL);
  GthreeAnimationAction *delta_action = gthree_animation_mixer_clip_action (mixer, delta, NULL);
  GthreeAnimationAction *extra_action = gthree_animation_mixer_clip_action (mixer, extra, NULL);
  g_assert_cmpint (gthree_animation_action_get_blend_mode (delta_action), ==,
                   GTHREE_ANIMATION_BLEND_MODE_ADDITIVE);
  gthree_animation_action_set_blend_mode (extra_action, GTHREE_ANIMATION_BLEND_MODE_ADDITIVE);
  gthree_animation_action_set_effective_weight (base_action, 0.5f);
  gthree_animation_action_set_effective_weight (delta_action, 0.5f);
  gthree_animation_action_set_effective_weight (extra_action, 0.25f);
  gthree_animation_action_play (delta_action);
  gthree_animation_action_play (base_action);
  gthree_animation_action_play (extra_action);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 3.5f);
  gthree_animation_action_stop (base_action);
  gthree_animation_action_stop (extra_action);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 3);
  gthree_animation_action_stop (delta_action);
  g_assert_cmpfloat (graphene_vec3_get_x (gthree_object_get_position (root)), ==, 2);
}

static void
discrete_keyframes (void)
{
  const float times[] = { 0, 0.25f, 0.5f, 0.5f, 0.75f, 1, 1.25f };
  g_autofree char *first = g_strdup ("first");
  char *strings[] = { first, "first", "early", "late", "late", NULL, "last" };
  const gboolean booleans[] = { 0, 0, 0, 42, TRUE, FALSE, TRUE };
  g_assert_null (
      gthree_string_keyframe_track_new (".name", times, G_N_ELEMENTS (times), strings, 1));
  g_assert_null (
      gthree_boolean_keyframe_track_new (".visible", times, 1, booleans, G_N_ELEMENTS (booleans)));
  g_autoptr(GthreeKeyframeTrack) string_track = gthree_string_keyframe_track_new (
      ".name", times, G_N_ELEMENTS (times), strings, G_N_ELEMENTS (strings));
  g_autoptr(GthreeKeyframeTrack) bool_track = gthree_boolean_keyframe_track_new (
      ".visible", times, G_N_ELEMENTS (times), booleans, G_N_ELEMENTS (booleans));
  g_assert_nonnull (string_track);
  g_assert_nonnull (bool_track);
  g_clear_pointer (&first, g_free);

  gthree_keyframe_track_set_interpolation (string_track, GTHREE_INTERPOLATION_MODE_LINEAR);
  gthree_keyframe_track_set_interpolation (bool_track, GTHREE_INTERPOLATION_MODE_SMOOTH);
  g_autoptr(GthreeInterpolant) before = gthree_keyframe_track_create_interpolant (string_track);
  gthree_keyframe_track_optimize (string_track);
  gthree_keyframe_track_optimize (bool_track);
  g_assert_cmpint (
      gthree_attribute_array_get_count (gthree_keyframe_track_get_times (string_track)), ==, 5);
  g_assert_cmpint (gthree_attribute_array_get_count (gthree_keyframe_track_get_times (bool_track)),
                   ==, 5);
  g_assert_cmpstr (
      gthree_string_keyframe_track_get_value (GTHREE_STRING_KEYFRAME_TRACK (string_track), 0), ==,
      "first");
  g_assert_true (
      gthree_boolean_keyframe_track_get_value (GTHREE_BOOLEAN_KEYFRAME_TRACK (bool_track), 2));

  g_autoptr(GthreeInterpolant) optimized = gthree_keyframe_track_create_interpolant (string_track);
  g_assert_cmpstr (gthree_interpolant_evaluate_string (optimized, -1), ==, "first");
  g_assert_cmpstr (gthree_interpolant_evaluate_string (optimized, 0.5f), ==, "late");
  g_assert_null (gthree_interpolant_evaluate_string (optimized, 1));
  g_assert_cmpstr (gthree_interpolant_evaluate_string (optimized, 2), ==, "last");
  g_assert_cmpstr (gthree_interpolant_evaluate_string (optimized, 0.49f), ==, "first");
  gthree_keyframe_track_trim (string_track, 0.5f, 1);
  g_autoptr(GthreeInterpolant) trimmed = gthree_keyframe_track_create_interpolant (string_track);
  g_assert_cmpstr (gthree_interpolant_evaluate_string (trimmed, 0), ==, "early");
  g_assert_cmpstr (gthree_interpolant_evaluate_string (trimmed, 0.5f), ==, "late");
  g_assert_null (gthree_interpolant_evaluate_string (trimmed, 2));
  g_assert_cmpstr (gthree_interpolant_evaluate_string (before, 2), ==, "last");

  g_autoptr(GthreeInterpolant) boolean = gthree_keyframe_track_create_interpolant (bool_track);
  GthreeAttributeArray *sample = gthree_interpolant_evaluate (boolean, 0.3f);
  g_assert_cmpuint (gthree_attribute_array_get_uint (sample, 0, 0), ==, 0);
  sample = gthree_interpolant_evaluate (boolean, 0.75f);
  g_assert_cmpuint (gthree_attribute_array_get_uint (sample, 0, 0), ==, 1);
}

static void
discrete_property_blend (void)
{
  const float times[] = { 0, 0.5f };
  const gboolean visible[] = { FALSE, TRUE };
  const gboolean inverted[] = { TRUE, FALSE };
  char *names[] = { "idle", "active" };
  char *overlay_names[] = { "overlay idle", "overlay active" };
  g_autoptr(GthreeKeyframeTrack) a_visible =
                gthree_boolean_keyframe_track_new (".visible", times, 2, visible, 2);
  g_autoptr(GthreeKeyframeTrack) a_name =
                gthree_string_keyframe_track_new (".name", times, 2, names, 2);
  g_autoptr(GthreeKeyframeTrack) b_visible =
                gthree_boolean_keyframe_track_new ("visibility override", times, 2, inverted, 2);
  g_autoptr(GthreeKeyframeTrack) b_name =
                gthree_string_keyframe_track_new ("name override", times, 2, overlay_names, 2);
  g_autoptr(GthreeAnimationClip) base = gthree_animation_clip_new ("base", 1);
  g_autoptr(GthreeAnimationClip) source = gthree_animation_clip_new ("overlay", 1);
  gthree_animation_clip_add_track (base, a_visible);
  gthree_animation_clip_add_track (base, a_name);
  gthree_animation_clip_add_track (source, b_visible);
  gthree_animation_clip_add_track (source, b_name);

  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeAnimationClip) overlay =
                gthree_animation_clip_new_additive (source, NULL, 0, &error);
  g_assert_no_error (error);
  g_assert_nonnull (overlay);

  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_assert_true (gthree_animation_mixer_bind_property (mixer, NULL, "visibility override",
                                                       G_OBJECT (root), "visible", &error));
  g_assert_true (gthree_animation_mixer_bind_property (mixer, NULL, "name override",
                                                       G_OBJECT (root), "name", &error));
  g_assert_no_error (error);
  GthreeAnimationAction *a = gthree_animation_mixer_clip_action (mixer, base, NULL);
  GthreeAnimationAction *b = gthree_animation_mixer_clip_action (mixer, overlay, NULL);
  gthree_animation_action_set_effective_weight (a, 0.75f);
  gthree_animation_action_set_effective_weight (b, 0.25f);
  gthree_animation_action_play (a);
  gthree_animation_action_play (b);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_false (gthree_object_get_visible (root));
  g_assert_cmpstr (gthree_object_get_name (root), ==, "idle");
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_true (gthree_object_get_visible (root));
  g_assert_cmpstr (gthree_object_get_name (root), ==, "active");

  gthree_animation_action_set_effective_weight (a, 0.25f);
  gthree_animation_action_set_effective_weight (b, 0.75f);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_false (gthree_object_get_visible (root));
  g_assert_cmpstr (gthree_object_get_name (root), ==, "overlay active");

  gthree_animation_action_set_effective_weight (b, 0.25f);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_true (gthree_object_get_visible (root));
  g_assert_null (gthree_object_get_name (root));
  gthree_animation_action_set_effective_weight (b, 1);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_false (gthree_object_get_visible (root));
  g_assert_cmpstr (gthree_object_get_name (root), ==, "overlay active");
  gthree_animation_mixer_uncache_clip (mixer, overlay);
  gthree_animation_mixer_uncache_clip (mixer, base);
  g_assert_true (gthree_object_get_visible (root));
  g_assert_null (gthree_object_get_name (root));
}

static void
record_marker (GthreeAnimationMixer *mixer,
               GthreeAnimationAction *action,
               const char *name,
               float time,
               int direction,
               GString *events)
{
  g_assert_true (gthree_animation_mixer_get_root (mixer) ==
                 gthree_animation_action_get_root (action));
  g_assert_cmpfloat (time, >=, 0);
  g_string_append_printf (events, "%s%c", name, direction > 0 ? '+' : '-');
}

static void
animation_markers (void)
{
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_autoptr(GthreeAnimationClip) clip = gthree_animation_clip_new ("markers", 0);
  g_autoptr(GString) events = g_string_new (NULL);
  g_signal_connect (mixer, "marker", G_CALLBACK (record_marker), events);
  gthree_animation_clip_add_marker (clip, "a", 0.25f);
  gthree_animation_clip_add_marker (clip, "end", 1);
  gthree_animation_clip_add_marker (clip, "start", 0);
  gthree_animation_clip_add_marker (clip, "b", 0.75f);
  gthree_animation_clip_reset_duration (clip);
  g_assert_cmpfloat (gthree_animation_clip_get_duration (clip), ==, 1);
  gthree_animation_clip_add_marker (clip, "trimmed", 2);
  gthree_animation_clip_trim (clip);
  g_assert_cmpuint (gthree_animation_clip_get_n_markers (clip), ==, 4);

  GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 2.5f);
  g_assert_cmpstr (events->str, ==, "start+a+b+end+start+a+b+end+start+a+");

  g_string_truncate (events, 0);
  gthree_animation_mixer_set_time (mixer, 0.875f);
  g_assert_cmpstr (events->str, ==, "");
  gthree_animation_action_set_paused (action, TRUE);
  gthree_animation_mixer_update (mixer, 1);
  g_assert_cmpstr (events->str, ==, "");
  gthree_animation_action_set_paused (action, FALSE);
  gthree_animation_action_set_effective_time_scale (action, -1);
  gthree_animation_mixer_update (mixer, 0.75f);
  g_assert_cmpstr (events->str, ==, "b-a-");

  g_string_truncate (events, 0);
  gthree_animation_action_stop (action);
  gthree_animation_action_set_effective_time_scale (action, 1);
  gthree_animation_action_set_loop_mode (action, GTHREE_LOOP_MODE_PINGPONG, 2);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 2.75f);
  g_assert_cmpstr (events->str, ==, "start+a+b+end+b-a-start-");
}

static void
named_property_bindings (void)
{
  const float times_data[] = { 0, 1 };
  const float first_values[] = { 0, 0 };
  const float second_values[] = { 1, 1 };
  g_autoptr(GthreeAttributeArray) times = gthree_attribute_array_new_from_float (times_data, 2, 1);
  g_autoptr(GthreeAttributeArray) a_values =
                gthree_attribute_array_new_from_float (first_values, 2, 1);
  g_autoptr(GthreeAttributeArray) b_values =
                gthree_attribute_array_new_from_float (second_values, 2, 1);
  g_autoptr(GthreeKeyframeTrack) a_track =
                gthree_number_keyframe_track_new ("fade-down", times, a_values);
  g_autoptr(GthreeKeyframeTrack) b_track =
                gthree_number_keyframe_track_new ("fade-up", times, b_values);
  g_autoptr(GthreeAnimationClip) first = gthree_animation_clip_new ("first", 1);
  g_autoptr(GthreeAnimationClip) second = gthree_animation_clip_new ("second", 1);
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeObject) alternate_root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GError) error = NULL;

  gthree_material_set_opacity (GTHREE_MATERIAL (material), 0.25f);
  g_assert_true (gthree_animation_mixer_bind_property (mixer, NULL, "fade-down",
                                                       G_OBJECT (material), "opacity", &error));
  g_assert_true (gthree_animation_mixer_bind_property (mixer, alternate_root, "fade-up",
                                                       G_OBJECT (material), "opacity", &error));
  gthree_animation_clip_add_track (first, a_track);
  gthree_animation_clip_add_track (second, b_track);
  GthreeAnimationAction *a = gthree_animation_mixer_clip_action (mixer, first, NULL);
  GthreeAnimationAction *b = gthree_animation_mixer_clip_action (mixer, second, alternate_root);
  gthree_animation_action_play (a);
  gthree_animation_action_play (b);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_cmpfloat (gthree_material_get_opacity (GTHREE_MATERIAL (material)), ==, 0.5f);
  g_assert_false (
      gthree_animation_mixer_bind_property (mixer, NULL, "fade-down", NULL, NULL, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_BUSY);
  g_clear_error (&error);

  gthree_animation_mixer_uncache_action (mixer, first, NULL);
  gthree_animation_mixer_update (mixer, 0);
  g_assert_cmpfloat (gthree_material_get_opacity (GTHREE_MATERIAL (material)), ==, 1);
  gthree_animation_mixer_uncache_action (mixer, second, alternate_root);
  g_assert_cmpfloat (gthree_material_get_opacity (GTHREE_MATERIAL (material)), ==, 0.25f);
  g_assert_true (
      gthree_animation_mixer_bind_property (mixer, NULL, "fade-down", NULL, NULL, &error));
}

static void
nullable_property_binding (void)
{
  const float times_data[] = { 0, 1 };
  const float values_data[] = { 0, 0, 0, 0, 1, 0 };
  g_autoptr(GthreeAttributeArray) times = gthree_attribute_array_new_from_float (times_data, 2, 1);
  g_autoptr(GthreeAttributeArray) values =
                gthree_attribute_array_new_from_float (values_data, 2, 3);
  g_autoptr(GthreeKeyframeTrack) track = gthree_vector_keyframe_track_new ("custom", times, values);
  g_autoptr(GthreeAnimationClip) clip = gthree_animation_clip_new ("custom", 1);
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_autoptr(GObject) object = g_object_new (test_animation_target_get_type (), NULL);
  TestAnimationTarget *target = (TestAnimationTarget *) object;

  gthree_animation_clip_add_track (clip, track);
  g_assert_true (
      gthree_animation_mixer_bind_property (mixer, NULL, "custom", object, "value", NULL));
  GthreeAnimationAction *action = gthree_animation_mixer_clip_action (mixer, clip, NULL);
  gthree_animation_action_play (action);
  gthree_animation_mixer_update (mixer, 0.5f);
  g_assert_nonnull (target->value);
  g_assert_cmpfloat (graphene_vec3_get_y (target->value), ==, 0.5f);
  gthree_animation_action_stop (action);
  g_assert_null (target->value);
}

static void
cross_fade_time_scale (void)
{
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeAnimationMixer) mixer = gthree_animation_mixer_new (root);
  g_autoptr(GthreeAnimationClip) first = gthree_animation_clip_new ("first", 4);
  g_autoptr(GthreeAnimationClip) second = gthree_animation_clip_new ("second", 2);
  GthreeAnimationAction *a = gthree_animation_mixer_clip_action (mixer, first, NULL);
  GthreeAnimationAction *b = gthree_animation_mixer_clip_action (mixer, second, NULL);
  gthree_animation_action_set_effective_time_scale (a, 0.75);
  gthree_animation_action_set_effective_time_scale (b, 0.5);
  gthree_animation_action_play (a);
  gthree_animation_action_play (b);
  gthree_animation_action_cross_fade_from (b, a, 1, TRUE);
  for (int i = 0; i < 12; i++)
    gthree_animation_mixer_update (mixer, 0.1);
  g_assert_cmpfloat (gthree_animation_action_get_time_scale (a), ==, 0.75);
  g_assert_cmpfloat (gthree_animation_action_get_time_scale (b), ==, 0.5);

  gthree_animation_action_warp (b, 0.5, 0.25, 1);
  gthree_animation_mixer_update (mixer, 1.1);
  g_assert_cmpfloat (gthree_animation_action_get_time_scale (b), ==, 0.25);
  gthree_animation_action_halt (b, 1);
  gthree_animation_mixer_update (mixer, 1.1);
  g_assert_true (gthree_animation_action_get_paused (b));
}

static void
skinned_morph_targets (void)
{
  const float positions[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_from_float ("position", positions, 3, 3);
  g_autoptr(GthreeAttribute) morph = gthree_attribute_new_from_float ("target", positions, 3, 3);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  gthree_geometry_add_attribute (geometry, "position", position);
  gthree_geometry_add_morph_attribute (geometry, "position", morph);
  g_autoptr(GthreeSkinnedMesh) mesh =
                gthree_skinned_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_assert_true (gthree_mesh_has_morph_targets (GTHREE_MESH (mesh)));
  GArray *influences = gthree_mesh_get_morph_targets (GTHREE_MESH (mesh));
  g_assert_cmpuint (influences->len, ==, 1);
  g_assert_cmpfloat (g_array_index (influences, float, 0), ==, 0);
}

static void
instance_colors (void)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeInstancedMesh) mesh =
                gthree_instanced_mesh_new (geometry, GTHREE_MATERIAL (material), 2);
  graphene_vec3_t color, expected;
  graphene_vec3_init (&expected, 1, 1, 1);
  gthree_instanced_mesh_get_color_at (mesh, 0, &color);
  g_assert_true (graphene_vec3_equal (&color, &expected));
  gthree_instanced_mesh_set_color_at (mesh, 1, graphene_vec3_x_axis ());
  gthree_instanced_mesh_get_color_at (mesh, 0, &color);
  g_assert_true (graphene_vec3_equal (&color, &expected));
  gthree_instanced_mesh_get_color_at (mesh, 1, &color);
  g_assert_true (graphene_vec3_equal (&color, graphene_vec3_x_axis ()));
}

static void
color_conversions (void)
{
  const float input[] = { -0.5, 0, 0.003, 0.04045, 0.5, 1, 2, 4 };
  for (int i = 0; i < G_N_ELEMENTS (input); i++)
    {
      graphene_vec3_t srgb, linear, roundtrip;
      graphene_vec3_init (&srgb, input[i], input[i], input[i]);
      gthree_color_srgb_to_linear (&srgb, &linear);
      gthree_color_linear_to_srgb (&linear, &roundtrip);
      g_assert_true (graphene_vec3_near (&srgb, &roundtrip, 0.00001));
      gthree_color_srgb_to_linear (&srgb, &srgb);
      g_assert_true (graphene_vec3_near (&srgb, &linear, 0.000001));
      gthree_color_linear_to_srgb (&srgb, &srgb);
      g_assert_true (graphene_vec3_near (&srgb, &roundtrip, 0.000001));
    }
  graphene_vec3_t value, expected;
  gthree_color_from_srgb (0.5, 0.04045, 0, &value);
  graphene_vec3_init (&expected, 0.21404114, 0.003130805, 0);
  g_assert_true (graphene_vec3_near (&value, &expected, 0.000001));
  gthree_color_from_srgb_hex (0x804020, &value);
  graphene_vec3_init (&expected, 0.2158605, 0.05126946, 0.01444384);
  g_assert_true (graphene_vec3_near (&value, &expected, 0.000001));
}

static void
environment_rotations (void)
{
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_assert_cmpfloat (graphene_euler_get_x (gthree_scene_get_background_rotation (scene)), ==, 0);
  g_assert_cmpfloat (graphene_euler_get_y (gthree_scene_get_environment_rotation (scene)), ==, 0);
  gthree_scene_set_environment_rotation_xyz (scene, 10, 20, 30);
  const graphene_euler_t *env = gthree_scene_get_environment_rotation (scene);
  g_assert_cmpint (graphene_euler_get_order (env), ==, GRAPHENE_EULER_ORDER_RXYZ);
  g_assert_cmpfloat_with_epsilon (graphene_euler_get_y (env), 20, 0.00001);
  g_assert_cmpfloat (graphene_euler_get_y (gthree_scene_get_background_rotation (scene)), ==, 0);
  graphene_euler_t rotation;
  graphene_euler_init_with_order (&rotation, 35, 40, 50, GRAPHENE_EULER_ORDER_RZXY);
  g_object_set (scene, "background-rotation", &rotation, NULL);
  g_assert_true (graphene_euler_equal (gthree_scene_get_background_rotation (scene), &rotation));
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  g_object_set (material, "env-map-rotation", &rotation, NULL);
  g_autoptr(GthreeMaterial) clone = gthree_material_clone (GTHREE_MATERIAL (material));
  g_assert_true (graphene_euler_equal (
      gthree_mesh_material_get_env_map_rotation (GTHREE_MESH_MATERIAL (clone)), &rotation));
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (material), 0, 0, 0);
  g_assert_true (graphene_euler_equal (
      gthree_mesh_material_get_env_map_rotation (GTHREE_MESH_MATERIAL (clone)), &rotation));
}

static void
instance_picking (void)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeInstancedMesh) mesh =
                gthree_instanced_mesh_new (geometry, GTHREE_MATERIAL (material), 2);
  g_autoptr(GthreeObject) parent = gthree_object_new ();
  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  graphene_matrix_t matrix;
  graphene_point3d_t translation, origin;
  graphene_vec3_t direction;
  graphene_ray_t ray;

  gthree_object_set_position_xyz (parent, 3, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), 2, 0, 0);
  gthree_object_add_child (parent, GTHREE_OBJECT (mesh));
  for (int i = 0; i < 2; i++)
    {
      graphene_matrix_init_scale (&matrix, 2, 0.5, 1);
      graphene_matrix_rotate_z (&matrix, 90);
      graphene_matrix_translate (&matrix, graphene_point3d_init (&translation, 10, 0, -2 * i));
      gthree_instanced_mesh_set_matrix_at (mesh, i, &matrix);
    }
  gthree_object_update_matrix_world (parent, TRUE);
  graphene_matrix_t original = *gthree_object_get_world_matrix (GTHREE_OBJECT (mesh));
  graphene_vec3_init (&direction, 0, 0, -1);
  graphene_ray_init (&ray, graphene_point3d_init (&origin, 15, 1, 3), &direction);
  gthree_raycaster_set_ray (raycaster, &ray);
  g_autoptr(GPtrArray) hits =
                gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (mesh), FALSE, NULL);
  g_assert_cmpuint (hits->len, ==, 2);
  for (guint i = 0; i < hits->len; i++)
    {
      GthreeRayIntersection *hit = g_ptr_array_index (hits, i);
      g_assert_true (hit->object == GTHREE_OBJECT (mesh));
      g_assert_cmpint (hit->instance_id, ==, i);
      g_assert_cmpfloat_with_epsilon (hit->distance, 3 + 2 * i, 0.00001);
      g_assert_cmpfloat_with_epsilon (hit->point.x, 15, 0.00001);
      g_assert_cmpfloat_with_epsilon (hit->point.y, 1, 0.00001);
      GthreeRayIntersection *copy = gthree_ray_intersection_copy (hit);
      g_assert_cmpint (copy->instance_id, ==, hit->instance_id);
      gthree_ray_intersection_free (copy);
    }
  g_assert_true (
      graphene_matrix_equal (&original, gthree_object_get_world_matrix (GTHREE_OBJECT (mesh))));
  gthree_raycaster_set_near (raycaster, 4);
  g_ptr_array_set_size (hits, 0);
  g_ptr_array_unref (
      gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (mesh), FALSE, hits));
  g_assert_cmpuint (hits->len, ==, 1);
  g_assert_cmpint (((GthreeRayIntersection *) g_ptr_array_index (hits, 0))->instance_id, ==, 1);
  gthree_instanced_mesh_set_count (mesh, 1);
  g_ptr_array_set_size (hits, 0);
  g_ptr_array_unref (
      gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (mesh), FALSE, hits));
  g_assert_cmpuint (hits->len, ==, 0);
  gthree_raycaster_set_near (raycaster, 0);
  graphene_ray_init (&ray, graphene_point3d_init (&origin, 5, 0, 3), &direction);
  gthree_raycaster_set_ray (raycaster, &ray);
  g_ptr_array_unref (
      gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (mesh), FALSE, hits));
  g_assert_cmpuint (hits->len, ==, 0);
}

static void
points_picking (void)
{
  float vertices[] = { 0, 0, -6, 0.15f, 0, -3, 0.1f, 0, -7 };
  guint16 indices[] = { 0, 2, 1 };
  g_autoptr(GthreeAttributeArray) positions =
                gthree_attribute_array_new_from_float (vertices, 3, 3);
  g_autoptr(GthreeAttributeArray) elements = gthree_attribute_array_new_from_uint16 (indices, 3, 1);
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_with_array ("position", positions, FALSE);
  g_autoptr(GthreeAttribute) index = gthree_attribute_new_with_array ("index", elements, FALSE);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  gthree_geometry_add_attribute (geometry, "position", position);
  gthree_geometry_set_index (geometry, index);
  gthree_geometry_set_draw_range (geometry, 1, -1);

  g_autoptr(GthreePoints) points = gthree_points_new (geometry, NULL);
  g_autoptr(GthreeGroup) parent = gthree_group_new ();
  GthreeObject *root = GTHREE_OBJECT (parent);
  gthree_object_set_scale_xyz (root, 4, 0.5f, 1);
  gthree_object_set_layer (GTHREE_OBJECT (points), 4);
  gthree_object_add_child (root, GTHREE_OBJECT (points));
  gthree_object_update_matrix_world (root, TRUE);

  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  graphene_ray_t ray;
  graphene_vec3_t direction;
  graphene_ray_init (&ray, graphene_point3d_zero (), graphene_vec3_init (&direction, 0, 0, -1));
  gthree_raycaster_set_ray (raycaster, &ray);
  gthree_raycaster_set_points_threshold (raycaster, 0.5f);
  gthree_raycaster_set_layer_mask (raycaster, 1u << 4);
  g_autoptr(GPtrArray) hits = gthree_raycaster_intersect_object (raycaster, root, TRUE, NULL);
  g_assert_cmpuint (hits->len, ==, 1);
  GthreeRayIntersection *hit = g_ptr_array_index (hits, 0);
  g_assert_true (hit->object == GTHREE_OBJECT (points));
  g_assert_cmpint (hit->face_index, ==, 2);
  g_assert_cmpfloat_with_epsilon (hit->distance, 7, 0.00001);
  g_assert_cmpfloat_with_epsilon (hit->point.x, 0, 0.00001);

  gthree_raycaster_set_far (raycaster, 6);
  g_autoptr(GPtrArray) beyond_far = gthree_raycaster_intersect_object (raycaster, root, TRUE, NULL);
  g_assert_cmpuint (beyond_far->len, ==, 0);
  gthree_raycaster_set_far (raycaster, INFINITY);
  gthree_raycaster_set_layer_mask (raycaster, 1);
  g_autoptr(GPtrArray) excluded = gthree_raycaster_intersect_object (raycaster, root, TRUE, NULL);
  g_assert_cmpuint (excluded->len, ==, 0);
  gthree_raycaster_set_layer_mask (raycaster, 1u << 4);
  gthree_object_hide (root);
  g_autoptr(GPtrArray) hidden = gthree_raycaster_intersect_object (raycaster, root, TRUE, NULL);
  g_assert_cmpuint (hidden->len, ==, 0);
}

static void
thin_line_picking (void)
{
  float vertices[] = { -2, -2, -4, -2, 2, -4, 2, 2, -4, 2, -2, -4 };
  g_autoptr(GthreeAttributeArray) array = gthree_attribute_array_new_from_float (vertices, 4, 3);
  g_autoptr(GthreeAttribute) position = gthree_attribute_new_with_array ("position", array, FALSE);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  gthree_geometry_add_attribute (geometry, "position", position);
  g_autoptr(GthreeLineBasicMaterial) material = gthree_line_basic_material_new ();
  g_autoptr(GthreeLine) strip = gthree_line_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeLineSegments) segments =
                gthree_line_segments_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeMeshBasicMaterial) mesh_material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) loop = gthree_mesh_new (geometry, GTHREE_MATERIAL (mesh_material));
  gthree_mesh_set_draw_mode (loop, GTHREE_DRAW_MODE_LINE_LOOP);

  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  gthree_raycaster_set_line_threshold (raycaster, 0.25f);
  graphene_point3d_t origin = { 0, 2.1f, 0 };
  graphene_vec3_t direction;
  graphene_vec3_init (&direction, 0, 0, -1);
  graphene_ray_t ray;
  graphene_ray_init (&ray, &origin, &direction);
  gthree_raycaster_set_ray (raycaster, &ray);

  GthreeObject *objects[] = { GTHREE_OBJECT (strip), GTHREE_OBJECT (segments) };
  g_autoptr(GPtrArray) hits = gthree_raycaster_intersect_objects (
      raycaster, objects, G_N_ELEMENTS (objects), FALSE, NULL);
  g_assert_cmpuint (hits->len, ==, 1);
  GthreeRayIntersection *hit = g_ptr_array_index (hits, 0);
  g_assert_true (hit->object == GTHREE_OBJECT (strip));
  g_assert_cmpint (hit->face_index, ==, 1);
  g_assert_cmpfloat_with_epsilon (hit->distance, 4, 0.00001);
  g_assert_cmpfloat_with_epsilon (hit->point.y, 2, 0.00001);

  origin.y = -2.1f;
  graphene_ray_init (&ray, &origin, &direction);
  gthree_raycaster_set_ray (raycaster, &ray);
  g_autoptr(GPtrArray) closing =
                gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (loop), FALSE, NULL);
  g_assert_cmpuint (closing->len, ==, 1);
  hit = g_ptr_array_index (closing, 0);
  g_assert_cmpint (hit->face_index, ==, 3);
  g_assert_cmpfloat_with_epsilon (hit->point.y, -2, 0.00001);
  gthree_geometry_set_draw_range (geometry, 0, 3);
  g_autoptr(GPtrArray) shortened =
                gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (loop), FALSE, NULL);
  g_assert_cmpuint (shortened->len, ==, 0);
}

static void
sprite_picking (void)
{
  g_autoptr(GthreeSpriteMaterial) material = gthree_sprite_material_new ();
  g_autoptr(GthreeSprite) sprite = gthree_sprite_new (GTHREE_MATERIAL (material));
  GthreeObject *object = GTHREE_OBJECT (sprite);
  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  g_autoptr(GPtrArray) no_camera =
                gthree_raycaster_intersect_object (raycaster, object, FALSE, NULL);
  g_assert_cmpuint (no_camera->len, ==, 0);

  g_autoptr(GthreeOrthographicCamera) ortho =
                gthree_orthographic_camera_new (-2, 2, 2, -2, 0.1, 100);
  gthree_object_set_position_xyz (GTHREE_OBJECT (ortho), 5, 0, 0);
  gthree_object_look_at_xyz (GTHREE_OBJECT (ortho), 0, 0, 0);
  gthree_object_update_matrix_world (GTHREE_OBJECT (ortho), TRUE);
  gthree_object_set_scale_xyz (object, 2, 1, 1);
  gthree_object_update_matrix_world (object, TRUE);
  gthree_sprite_material_set_rotation (material, G_PI_2);
  gthree_sprite_set_center (sprite, graphene_vec2_zero ());
  gthree_raycaster_set_from_camera (raycaster, GTHREE_CAMERA (ortho), -0.25f, 0.75f);

  g_autoptr(GPtrArray) rotated = gthree_raycaster_intersect_object (raycaster, object, FALSE, NULL);
  g_assert_cmpuint (rotated->len, ==, 1);
  GthreeRayIntersection *hit = g_ptr_array_index (rotated, 0);
  g_assert_cmpfloat_with_epsilon (hit->distance, 5, 0.00001);
  g_assert_cmpfloat_with_epsilon (graphene_vec2_get_x (&hit->uv), 0.75f, 0.00001);
  g_assert_cmpfloat_with_epsilon (graphene_vec2_get_y (&hit->uv), 0.5f, 0.00001);

  g_autoptr(GthreePerspectiveCamera) perspective = gthree_perspective_camera_new (90, 1, 0.1, 100);
  gthree_object_set_scale_uniform (object, 1);
  gthree_object_set_position_xyz (object, 0, 0, -5);
  gthree_object_update_matrix_world (object, TRUE);
  graphene_vec2_t center;
  gthree_sprite_set_center (sprite, graphene_vec2_init (&center, 0.5f, 0.5f));
  gthree_sprite_material_set_rotation (material, 0);
  gthree_raycaster_set_from_camera (raycaster, GTHREE_CAMERA (perspective), 0.25f, 0);

  g_autoptr(GPtrArray) attenuated =
                gthree_raycaster_intersect_object (raycaster, object, FALSE, NULL);
  g_assert_cmpuint (attenuated->len, ==, 0);
  gthree_sprite_material_set_size_attenuation (material, FALSE);
  g_autoptr(GPtrArray) constant =
                gthree_raycaster_intersect_object (raycaster, object, FALSE, NULL);
  g_assert_cmpuint (constant->len, ==, 1);
  hit = g_ptr_array_index (constant, 0);
  g_assert_cmpfloat_with_epsilon (graphene_vec2_get_x (&hit->uv), 0.75f, 0.00001);
}

static void
parented_look_at (gconstpointer data)
{
  gboolean camera = GPOINTER_TO_INT (data);
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeObject) parent = gthree_object_new ();
  g_autoptr(GthreeObject) object =
                camera ? GTHREE_OBJECT (gthree_perspective_camera_new (60, 1, 0.1, 100))
                       : gthree_object_new ();
  graphene_euler_t rotation;
  graphene_vec3_t target, forward, expected, position;
  graphene_vec4_t position4;

  gthree_object_add_child (root, parent);
  gthree_object_add_child (parent, object);
  gthree_object_set_position_xyz (root, 4, -2, 1);
  gthree_object_set_rotation (root, graphene_euler_init (&rotation, 15, 25, -10));
  gthree_object_set_position_xyz (parent, 3, 5, -2);
  gthree_object_set_rotation (parent, graphene_euler_init (&rotation, -20, 45, 30));
  gthree_object_set_scale_xyz (parent, 2, 2, 2);
  gthree_object_set_position_xyz (object, 1, 2, 3);

  const float targets[][3] = { { -4, 3, 10 }, { 12, -6, -8 }, { 1, 20, -3 } };
  for (guint i = 0; i < G_N_ELEMENTS (targets); i++)
    {
      graphene_vec3_init_from_float (&target, targets[i]);
      gthree_object_look_at (object, &target);
      gthree_object_update_matrix_world (root, FALSE);
      const graphene_matrix_t *world = gthree_object_get_world_matrix (object);
      graphene_matrix_get_row (world, 3, &position4);
      graphene_vec4_get_xyz (&position4, &position);
      graphene_vec3_subtract (&target, &position, &expected);
      graphene_vec3_normalize (&expected, &expected);
      graphene_matrix_transform_vec3 (world, graphene_vec3_z_axis (), &forward);
      graphene_vec3_normalize (&forward, &forward);
      if (camera)
        graphene_vec3_negate (&forward, &forward);
      g_assert_true (graphene_vec3_near (&forward, &expected, 0.00001));
      gthree_object_set_rotation (parent, graphene_euler_init (&rotation, 30 * i, 70, -15));
    }
}

static void
look_at_with_helpers (void)
{
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeObject) camera = GTHREE_OBJECT (gthree_perspective_camera_new (60, 1, 0.1, 100));
  graphene_plane_t plane;
  graphene_vec3_t white, direction;
  graphene_plane_init (&plane, graphene_vec3_x_axis (), 0.25);
  g_autoptr(GthreePlaneHelper) helper =
                gthree_plane_helper_new (&plane, 2, graphene_vec3_init (&white, 1, 1, 1));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (helper));
  gthree_object_add_child (GTHREE_OBJECT (scene), camera);
  gthree_object_set_position_xyz (camera, 3, 2, 5);
  gthree_object_look_at_xyz (camera, 0, 0, 0);
  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), FALSE);
  graphene_matrix_transform_vec3 (gthree_object_get_world_matrix (GTHREE_OBJECT (helper)),
                                  graphene_vec3_z_axis (), &direction);
  graphene_vec3_normalize (&direction, &direction);
  g_assert_true (graphene_vec3_near (&direction, graphene_vec3_x_axis (), 0.00001));
}

static void
look_at_preserves_pending_updates (void)
{
  g_autoptr(GthreeObject) root = gthree_object_new ();
  g_autoptr(GthreeObject) parent = gthree_object_new ();
  g_autoptr(GthreeObject) object = gthree_object_new ();
  g_autoptr(GthreeObject) sibling = gthree_object_new ();
  graphene_vec4_t position;
  gthree_object_add_child (root, parent);
  gthree_object_add_child (parent, object);
  gthree_object_add_child (parent, sibling);
  gthree_object_set_position_xyz (root, 1, 0, 0);
  gthree_object_set_position_xyz (parent, 2, 0, 0);
  gthree_object_set_position_xyz (sibling, 3, 0, 0);
  gthree_object_update_matrix_world (root, FALSE);
  gthree_object_set_position_xyz (root, 10, 0, 0);
  gthree_object_look_at_xyz (object, 0, 0, 0);
  graphene_matrix_get_row (gthree_object_get_world_matrix (sibling), 3, &position);
  g_assert_cmpfloat (graphene_vec4_get_x (&position), ==, 6);
  gthree_object_update_matrix_world (root, FALSE);
  graphene_matrix_get_row (gthree_object_get_world_matrix (sibling), 3, &position);
  g_assert_cmpfloat (graphene_vec4_get_x (&position), ==, 15);
}

static void
look_at_recovers_invalid_rotation (void)
{
  g_autoptr(GthreeObject) scene = gthree_object_new ();
  g_autoptr(GthreeObject) camera = GTHREE_OBJECT (gthree_perspective_camera_new (60, 1, 0.1, 100));
  graphene_vec3_t forward, expected;
  gthree_object_add_child (scene, camera);
  gthree_object_set_position_xyz (camera, NAN, NAN, NAN);
  gthree_object_look_at_xyz (camera, 0, 0, 0);
  gthree_object_update_matrix_world (scene, FALSE);
  gthree_object_set_position_xyz (camera, 3, 2, 5);
  gthree_object_look_at_xyz (camera, 0, 0, 0);
  gthree_object_update_matrix_world (scene, FALSE);
  graphene_matrix_transform_vec3 (gthree_object_get_world_matrix (camera), graphene_vec3_z_axis (),
                                  &forward);
  graphene_vec3_normalize (&forward, &forward);
  graphene_vec3_init (&expected, 3, 2, 5);
  graphene_vec3_normalize (&expected, &expected);
  g_assert_true (graphene_vec3_near (&forward, &expected, 0.00001));
  graphene_vec4_t position;
  graphene_matrix_get_row (gthree_object_get_world_matrix (camera), 3, &position);
  g_assert_cmpfloat (graphene_vec4_get_x (&position), ==, 3);
  g_assert_cmpfloat (graphene_vec4_get_y (&position), ==, 2);
  g_assert_cmpfloat (graphene_vec4_get_z (&position), ==, 5);
}

static void
material_cloning (void)
{
  g_autoptr(GthreeMeshBasicMaterial) basic = gthree_mesh_basic_material_new ();
  GthreeMaterial *material = GTHREE_MATERIAL (basic);
  graphene_plane_t plane;
  graphene_plane_init (&plane, graphene_vec3_y_axis (), -2);
  gthree_material_set_name (material, "original");
  gthree_material_set_is_visible (material, FALSE);
  gthree_material_set_depth_write (material, FALSE);
  gthree_material_set_depth_test (material, FALSE);
  gthree_material_set_blend_mode (material, GTHREE_BLEND_CUSTOM, 0x8006, 1, 0);
  gthree_material_set_polygon_offset (material, TRUE, 2, 3);
  gthree_material_set_clipping_plane (material, -1, &plane);
  gthree_material_set_clip_intersection (material, TRUE);
  gthree_material_set_opacity (material, 0.25);
  g_object_set (basic, "reflectivity", 0.5f, "refraction-ratio", 0.75f, NULL);
  g_autoptr(GthreeMaterial) clone = gthree_material_clone (material);
  g_assert_true (GTHREE_IS_MESH_BASIC_MATERIAL (clone));
  g_assert_cmpstr (gthree_material_get_name (clone), ==, "original");
  g_assert_false (gthree_material_get_is_visible (clone));
  g_assert_false (gthree_material_get_depth_write (clone));
  g_assert_false (gthree_material_get_depth_test (clone));
  g_assert_cmpfloat (gthree_material_get_opacity (clone), ==, 0.25);
  g_assert_true (gthree_material_get_clip_intersection (clone));
  g_assert_cmpfloat (
      gthree_mesh_basic_material_get_reflectivity (GTHREE_MESH_BASIC_MATERIAL (clone)), ==, 0.5);
  g_assert_cmpfloat (
      gthree_mesh_basic_material_get_refraction_ratio (GTHREE_MESH_BASIC_MATERIAL (clone)), ==,
      0.75);
  guint equation, src, dst;
  g_assert_cmpint (gthree_material_get_blend_mode (clone, &equation, &src, &dst), ==,
                   GTHREE_BLEND_CUSTOM);
  g_assert_cmpuint (equation, ==, 0x8006);
  g_assert_cmpuint (src, ==, 1);
  g_assert_cmpuint (dst, ==, 0);
  float factor, units;
  g_assert_true (gthree_material_get_polygon_offset (clone, &factor, &units));
  g_assert_cmpfloat (factor, ==, 2);
  g_assert_cmpfloat (units, ==, 3);
  g_assert_true (graphene_plane_equal (gthree_material_get_clipping_plane (clone, 0), &plane));
  graphene_plane_init (&plane, graphene_vec3_x_axis (), 4);
  gthree_material_set_clipping_plane (material, 0, &plane);
  gthree_material_set_name (material, "changed");
  g_assert_false (graphene_plane_equal (gthree_material_get_clipping_plane (clone, 0), &plane));
  g_assert_cmpstr (gthree_material_get_name (clone), ==, "original");

  g_autoptr(GthreeMeshDepthMaterial) depth = gthree_mesh_depth_material_new ();
  gthree_mesh_depth_material_set_depth_packing_format (depth, GTHREE_DEPTH_PACKING_FORMAT_RGBA);
  g_autoptr(GthreeMaterial) depth_copy = gthree_material_clone (GTHREE_MATERIAL (depth));
  g_assert_cmpint (
      gthree_mesh_depth_material_get_depth_packing_format (GTHREE_MESH_DEPTH_MATERIAL (depth_copy)),
      ==, GTHREE_DEPTH_PACKING_FORMAT_RGBA);
  g_autoptr(GthreeMeshDistanceMaterial) distance = gthree_mesh_distance_material_new ();
  gthree_mesh_distance_material_set_reference_point (distance, graphene_vec3_x_axis ());
  gthree_mesh_distance_material_set_near_distance (distance, 3);
  gthree_mesh_distance_material_set_far_distance (distance, 50);
  g_autoptr(GthreeMaterial) distance_copy = gthree_material_clone (GTHREE_MATERIAL (distance));
  g_assert_true (graphene_vec3_equal (gthree_mesh_distance_material_get_reference_point (
                                          GTHREE_MESH_DISTANCE_MATERIAL (distance_copy)),
                                      graphene_vec3_x_axis ()));
  g_assert_cmpfloat (gthree_mesh_distance_material_get_near_distance (
                         GTHREE_MESH_DISTANCE_MATERIAL (distance_copy)),
                     ==, 3);
  g_assert_cmpfloat (gthree_mesh_distance_material_get_far_distance (
                         GTHREE_MESH_DISTANCE_MATERIAL (distance_copy)),
                     ==, 50);

  g_autoptr(GthreeShader) shader = gthree_clone_shader_from_library ("basic");
  gthree_shader_set_define (shader, "TEST", "1");
  g_autoptr(GthreeShaderMaterial) custom = gthree_shader_material_new (shader);
  g_autoptr(GthreeMaterial) custom_copy = gthree_material_clone (GTHREE_MATERIAL (custom));
  GthreeShader *copied_shader =
      gthree_shader_material_get_shader (GTHREE_SHADER_MATERIAL (custom_copy));
  g_assert_true (copied_shader != shader);
  g_assert_true (gthree_shader_get_uniforms (copied_shader) != gthree_shader_get_uniforms (shader));
  gthree_shader_set_define (copied_shader, "TEST", "2");
  g_assert_cmpstr (gthree_shader_get_define (shader, "TEST"), ==, "1");
}

static void
material_extended_property_ranges (void)
{
  g_autoptr(GthreeMeshStandardMaterial) standard = gthree_mesh_standard_material_new ();
  g_autoptr(GthreeMeshPhysicalMaterial) physical = gthree_mesh_physical_material_new ();

  gthree_mesh_standard_material_set_env_map_intensity (standard, 16);
  g_object_set (standard, "bump-scale", -2.0, "displacement-scale", -3.0, NULL);
  g_autoptr(GthreeMaterial) standard_copy = gthree_material_clone (GTHREE_MATERIAL (standard));
  float intensity, bump_scale, displacement_scale;
  g_object_get (standard_copy, "env-map-intensity", &intensity, "bump-scale", &bump_scale,
                "displacement-scale", &displacement_scale, NULL);
  g_assert_cmpfloat (intensity, ==, 16);
  g_assert_cmpfloat (bump_scale, ==, -2);
  g_assert_cmpfloat (displacement_scale, ==, -3);

  g_object_set (physical, "ior", 2000.0, "iridescence-ior", 12.0, "iridescence-thickness-max",
                15000.0, NULL);
  g_autoptr(GthreeMaterial) physical_copy = gthree_material_clone (GTHREE_MATERIAL (physical));
  float ior, iridescence_ior, thickness;
  g_object_get (physical_copy, "ior", &ior, "iridescence-ior", &iridescence_ior,
                "iridescence-thickness-max", &thickness, NULL);
  g_assert_cmpfloat (ior, ==, 2000);
  g_assert_cmpfloat (iridescence_ior, ==, 12);
  g_assert_cmpfloat (thickness, ==, 15000);
}

static void
stereo_camera_projection (void)
{
  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (50, 2, 0.1, INFINITY);
  g_autoptr(GthreeGroup) parent = gthree_group_new ();
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (camera));
  gthree_object_set_position_xyz (GTHREE_OBJECT (parent), 2, 4, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 1, 0, 5);
  gthree_camera_set_zoom (GTHREE_CAMERA (camera), 2);

  g_autoptr(GthreeStereoCamera) stereo = gthree_stereo_camera_new ();
  gthree_stereo_camera_set_aspect (stereo, 0.5);
  gthree_stereo_camera_set_eye_separation (stereo, 0.2);
  gthree_stereo_camera_set_focus (stereo, 6);
  gthree_stereo_camera_update (stereo, camera);

  GthreePerspectiveCamera *eyes[] = {
    gthree_stereo_camera_get_left (stereo),
    gthree_stereo_camera_get_right (stereo),
  };
  for (int i = 0; i < 2; i++)
    {
      GthreeCamera *eye = GTHREE_CAMERA (eyes[i]);
      const graphene_matrix_t *world = gthree_object_get_world_matrix (GTHREE_OBJECT (eye));
      g_assert_cmpfloat_with_epsilon (graphene_matrix_get_value (world, 3, 0), i == 0 ? 2.9 : 3.1,
                                      0.00001);
      g_assert_cmpfloat (gthree_perspective_camera_get_aspect (eyes[i]), ==, 1);

      graphene_matrix_t view_projection;
      gthree_camera_get_proj_screen_matrix (eye, &view_projection);
      graphene_vec4_t focus, projected;
      graphene_matrix_transform_vec4 (&view_projection, graphene_vec4_init (&focus, 3, 4, -1, 1),
                                      &projected);
      g_assert_cmpfloat_with_epsilon (graphene_vec4_get_x (&projected), 0, 0.00001);
      g_assert_cmpfloat_with_epsilon (graphene_vec4_get_y (&projected), 0, 0.00001);
    }
}

static void
cone_geometry (void)
{
  g_autoptr(GthreeGeometry) cone = gthree_geometry_new_cone (1, 2);
  GthreeAttribute *normal = gthree_geometry_get_normal (cone);
  graphene_vec3_t n;
  gthree_attribute_get_vec3 (normal, 0, &n);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_length (&n), 1, 0.00001);
  g_assert_cmpfloat (graphene_vec3_get_y (&n), >, 0);
  g_assert_cmpint (gthree_attribute_get_count (gthree_geometry_get_index (cone)), ==, 48);
}

static void
ring_geometry (void)
{
  g_autoptr(GthreeGeometry) ring = gthree_geometry_new_ring_full (0.25, 1, 256, 256, 0, G_PI);
  GthreeAttribute *indices = gthree_geometry_get_index (ring);
  g_assert_cmpint (gthree_attribute_get_attribute_type (indices), ==, GTHREE_ATTRIBUTE_TYPE_UINT32);
  g_assert_cmpuint (gthree_attribute_get_uint (indices, gthree_attribute_get_count (indices) - 2),
                    ==, gthree_geometry_get_position_count (ring) - 1);
}

static void
capsule_geometry (void)
{
  g_autoptr(GthreeGeometry) capsule = gthree_geometry_new_capsule_full (2, 4, 4, 16, 2);
  graphene_point3d_t min, max;
  const graphene_box_t *bounds = gthree_geometry_get_bounding_box (capsule);
  graphene_box_get_min (bounds, &min);
  graphene_box_get_max (bounds, &max);
  g_assert_cmpfloat (min.y, ==, -4);
  g_assert_cmpfloat (max.y, ==, 4);
}

static void
lathe_geometry (void)
{
  graphene_vec3_t n;
  const graphene_point_t profile[] = { { 1, -1 }, { 1, 1 } };
  g_autoptr(GthreeGeometry) lathe = gthree_geometry_new_lathe (profile, 2, 8, 0, 2 * G_PI);
  g_assert_cmpint (gthree_geometry_get_position_count (lathe), ==, 18);
  gthree_attribute_get_vec3 (gthree_geometry_get_normal (lathe), 1, &n);
  g_assert_cmpfloat (graphene_vec3_get_z (&n), ==, 1);
}

static void
polyhedron_geometry (void)
{
  graphene_vec3_t n;
  const float vertices[] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
  const int face[] = { 0, 1, 2 };
  g_autoptr(GthreeGeometry) polyhedron =
                gthree_geometry_new_polyhedron (vertices, G_N_ELEMENTS (vertices), face, 3, 3, 2);
  g_assert_cmpint (gthree_geometry_get_position_count (polyhedron), ==, 27);
  gthree_attribute_get_vec3 (gthree_geometry_get_position (polyhedron), 0, &n);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_length (&n), 3, 0.00001);
}

static void
geometry_outlines (void)
{
  g_autoptr(GthreeGeometry) box = gthree_geometry_new_box (2, 2, 2, 1, 1, 1);
  g_autoptr(GthreeGeometry) edges = gthree_geometry_new_edges (box, 1);
  g_autoptr(GthreeGeometry) wire = gthree_geometry_new_wireframe (box);
  g_assert_cmpint (gthree_geometry_get_position_count (edges), ==, 24);
  g_assert_cmpint (gthree_geometry_get_position_count (wire), ==, 36);

  const float plane[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0 };
  g_autoptr(GthreeGeometry) triangles = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position = gthree_attribute_new_from_float ("position", plane, 6, 3);
  gthree_geometry_add_attribute (triangles, "position", position);
  g_autoptr(GthreeGeometry) perimeter = gthree_geometry_new_edges (triangles, 1);
  g_autoptr(GthreeGeometry) triangulated = gthree_geometry_new_wireframe (triangles);
  g_assert_cmpint (gthree_geometry_get_position_count (perimeter), ==, 8);
  g_assert_cmpint (gthree_geometry_get_position_count (triangulated), ==, 10);
}

static void
closed_tube_seam (void)
{
  const graphene_point3d_t path[] = {
    { 1, 0, 0 }, { 0, 1, 1 }, { -1, 0, 0 }, { 0, -1, 1 }, { 1, 0, 0 },
  };
  g_autoptr(GthreeGeometry) tube =
                gthree_geometry_new_tube (path, G_N_ELEMENTS (path), 0.1, 8, TRUE);
  GthreeAttribute *position = gthree_geometry_get_position (tube);
  GthreeAttribute *normal = gthree_geometry_get_normal (tube);
  GthreeAttribute *uv = gthree_geometry_get_uv (tube);
  g_assert_cmpint (gthree_attribute_get_count (position), ==, 45);
  for (int i = 0; i < 9; i++)
    {
      graphene_vec3_t a, b;
      gthree_attribute_get_vec3 (position, i, &a);
      gthree_attribute_get_vec3 (position, 36 + i, &b);
      g_assert_true (graphene_vec3_equal (&a, &b));
      gthree_attribute_get_vec3 (normal, i, &a);
      gthree_attribute_get_vec3 (normal, 36 + i, &b);
      g_assert_true (graphene_vec3_equal (&a, &b));
      g_assert_cmpfloat_with_epsilon (graphene_vec3_length (&a), 1, 0.00001);
      graphene_vec2_t coord;
      gthree_attribute_get_vec2 (uv, 36 + i, &coord);
      g_assert_cmpfloat (graphene_vec2_get_x (&coord), ==, 1);
    }
}

static GthreeShape *
new_test_shape (void)
{
  const graphene_point_t outer[] = {
    { 0, 0 }, { 8, 0 }, { 8, 6 }, { 5, 6 }, { 5, 3 }, { 3, 3 }, { 3, 6 }, { 0, 6 }, { 0, 0 },
  };
  const graphene_point_t hole1[] = { { 1, 1 }, { 2, 1 }, { 2, 2 }, { 1, 2 } };
  const graphene_point_t hole2[] = { { 5, 1 }, { 7, 1 }, { 7, 2 }, { 5, 2 } };
  GthreeShape *shape = gthree_shape_new (outer, G_N_ELEMENTS (outer));
  g_assert_true (gthree_shape_add_hole (shape, hole1, G_N_ELEMENTS (hole1)));
  g_assert_true (gthree_shape_add_hole (shape, hole2, G_N_ELEMENTS (hole2)));
  return shape;
}

static void
shape_triangulation (void)
{
  g_autoptr(GthreeShape) shape = new_test_shape ();
  g_autoptr(GthreeGeometry) flat = gthree_geometry_new_shape (shape);
  g_assert_nonnull (flat);
  GthreeAttribute *positions = gthree_geometry_get_position (flat);
  GthreeAttribute *indices = gthree_geometry_get_index (flat);
  float area = 0;
  for (int i = 0; i < gthree_attribute_get_count (indices); i += 3)
    {
      graphene_point3d_t a, b, c;
      gthree_attribute_get_point3d (positions, gthree_attribute_get_uint (indices, i), &a);
      gthree_attribute_get_point3d (positions, gthree_attribute_get_uint (indices, i + 1), &b);
      gthree_attribute_get_point3d (positions, gthree_attribute_get_uint (indices, i + 2), &c);
      float triangle = ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
      g_assert_cmpfloat (triangle, >, 0);
      area += triangle;
    }
  g_assert_cmpfloat (area, ==, 39);
}

static void
shape_extrusion (void)
{
  g_autoptr(GthreeShape) shape = new_test_shape ();

  GthreeExtrudeOptions options;
  gthree_extrude_options_init (&options);
  options.depth = 2;
  g_autoptr(GthreeGeometry) solid = gthree_geometry_new_extrude (shape, &options);
  g_assert_nonnull (solid);
  g_assert_cmpint (gthree_geometry_get_n_groups (solid), ==, 2);
  g_assert_cmpint (gthree_geometry_get_group (solid, 0)->material_index, ==, 0);
  g_assert_cmpint (gthree_geometry_get_group (solid, 1)->material_index, ==, 1);
  graphene_point3d_t min, max;
  graphene_box_get_min (gthree_geometry_get_bounding_box (solid), &min);
  graphene_box_get_max (gthree_geometry_get_bounding_box (solid), &max);
  g_assert_cmpfloat_with_epsilon (min.z, -0.2, 0.00001);
  g_assert_cmpfloat_with_epsilon (max.z, 2.2, 0.00001);

  const graphene_point3d_t path[] = { { 0, 0, 0 }, { 0, 0, 3 }, { 0, 0, 5 } };
  g_autoptr(GthreeGeometry) swept = gthree_geometry_new_extrude_path (shape, path, 3);
  g_assert_nonnull (swept);
  graphene_box_get_max (gthree_geometry_get_bounding_box (swept), &max);
  g_assert_cmpfloat (max.z, ==, 5);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/environment/rotation-properties", environment_rotations);
  g_test_add_func ("/color/conversions", color_conversions);
  g_test_add_func ("/attribute/integer-reads", integer_attribute_reads);
  g_test_add_func ("/geometry/integer-attributes", integer_geometry);
  g_test_add_func ("/geometry/resized-normals", resized_normals);
  g_test_add_func ("/camera/stereo-projection", stereo_camera_projection);
  g_test_add_func ("/geometry/cone", cone_geometry);
  g_test_add_func ("/geometry/ring", ring_geometry);
  g_test_add_func ("/geometry/capsule", capsule_geometry);
  g_test_add_func ("/geometry/lathe", lathe_geometry);
  g_test_add_func ("/geometry/polyhedron", polyhedron_geometry);
  g_test_add_func ("/geometry/outlines", geometry_outlines);
  g_test_add_func ("/geometry/closed-tube-seam", closed_tube_seam);
  g_test_add_func ("/geometry/shape-triangulation", shape_triangulation);
  g_test_add_func ("/geometry/shape-extrusion", shape_extrusion);
  g_test_add_func ("/animation/reverse-ping-pong", reverse_ping_pong);
  g_test_add_func ("/animation/clamp-when-finished", clamp_animation);
  g_test_add_data_func ("/animation/optimize/linear",
                        GINT_TO_POINTER (GTHREE_INTERPOLATION_MODE_LINEAR), optimize_animation);
  g_test_add_data_func ("/animation/optimize/discrete",
                        GINT_TO_POINTER (GTHREE_INTERPOLATION_MODE_DISCRETE), optimize_animation);
  g_test_add_data_func ("/animation/optimize/smooth",
                        GINT_TO_POINTER (GTHREE_INTERPOLATION_MODE_SMOOTH), optimize_animation);
  g_test_add_func ("/animation/additive", additive_animation);
  g_test_add_func ("/animation/numeric-keyframe-array-types", numeric_keyframe_array_types);
  g_test_add_func ("/animation/discrete-keyframes", discrete_keyframes);
  g_test_add_func ("/animation/discrete-property-blend", discrete_property_blend);
  g_test_add_func ("/animation/cross-fade-time-scale", cross_fade_time_scale);
  g_test_add_func ("/animation/named-property-bindings", named_property_bindings);
  g_test_add_func ("/animation/nullable-property-binding", nullable_property_binding);
  g_test_add_func ("/animation/markers", animation_markers);
  g_test_add_func ("/mesh/skinned-morph-targets", skinned_morph_targets);
  g_test_add_func ("/mesh/instance-colors", instance_colors);
  g_test_add_func ("/mesh/instance-picking", instance_picking);
  g_test_add_func ("/picking/points", points_picking);
  g_test_add_func ("/picking/thin-lines", thin_line_picking);
  g_test_add_func ("/picking/sprites", sprite_picking);
  g_test_add_data_func ("/object/parented-look-at", GINT_TO_POINTER (FALSE), parented_look_at);
  g_test_add_data_func ("/camera/parented-look-at", GINT_TO_POINTER (TRUE), parented_look_at);
  g_test_add_func ("/object/look-at-with-helpers", look_at_with_helpers);
  g_test_add_func ("/object/look-at-preserves-pending-updates", look_at_preserves_pending_updates);
  g_test_add_func ("/camera/look-at-recovers-invalid-rotation", look_at_recovers_invalid_rotation);
  g_test_add_func ("/material/cloning", material_cloning);
  g_test_add_func ("/material/extended-property-ranges", material_extended_property_ranges);
  return g_test_run ();
}

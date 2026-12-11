#include "marble-replay.h"
#include <gio/gio.h>
#include <math.h>

typedef struct {
  float time;
  graphene_point3d_t pos;
  graphene_quaternion_t rotation;
  gboolean cut;
} Sample;

GArray *
marble_replay_new_run (void)
{
  return g_array_new (FALSE, FALSE, sizeof (Sample));
}

static float
duration (GArray *samples)
{
  return samples && samples->len ? g_array_index (samples, Sample, samples->len - 1).time : 0;
}

float
marble_replay_time (const MarbleReplay *replay)
{
  return duration (replay->samples);
}

void
marble_replay_record (GArray *run,
                      float time,
                      graphene_point3d_t p,
                      const graphene_quaternion_t *rotation,
                      gboolean cut,
                      gboolean force)
{
  if (run->len && (time <= duration (run) || (!force && time - duration (run) < 1.f / 30)))
    return;
  Sample s = { time, p, *rotation, cut };
  g_array_append_val (run, s);
}

static GArray *
decode (const char *bytes, gsize length)
{
  if (length == 0 || length > 256 * 1024)
    return NULL;
  g_autoptr(GVariant) value = g_variant_ref_sink (
      g_variant_new_from_data (G_VARIANT_TYPE ("a(ddddddddb)"), bytes, length, FALSE, NULL, NULL));
  if (!g_variant_is_normal_form (value))
    return NULL;
  GArray *samples = marble_replay_new_run ();
  GVariantIter iter;
  g_variant_iter_init (&iter, value);
  double t, x, y, z, qx, qy, qz, qw;
  gboolean cut;
  while (g_variant_iter_next (&iter, "(ddddddddb)", &t, &x, &y, &z, &qx, &qy, &qz, &qw, &cut))
    {
      if (!isfinite (t) || t < 0 || t > 300 ||
          (samples->len ? (float) t <= duration (samples) : t != 0) ||
          !(fabs (qx * qx + qy * qy + qz * qz + qw * qw - 1) < .01) ||
          !(fabs (x) < 1000 && fabs (y) < 1000 && fabs (z) < 1000))
        break;
      Sample s = { .time = t, .pos = GRAPHENE_POINT3D_INIT (x, y, z), .cut = cut };
      graphene_quaternion_init (&s.rotation, qx, qy, qz, qw);
      g_array_append_val (samples, s);
    }
  if (samples->len >= 2 && samples->len == g_variant_n_children (value))
    return samples;
  g_array_unref (samples);
  return NULL;
}

void
marble_replay_clear (MarbleReplay *replay)
{
  g_clear_pointer (&replay->samples, g_array_unref);
  g_clear_pointer (&replay->path, g_free);
  replay->cursor = 0;
}

void
marble_replay_open (MarbleReplay *replay, const char *course_id)
{
  marble_replay_clear (replay);
  g_autofree char *name = g_strdup_printf ("%s-v1.ghost", course_id);
  replay->path = g_build_filename (g_get_user_data_dir (), "marble", name, NULL);
  g_autofree char *bytes = NULL;
  gsize size;
  if (g_file_get_contents (replay->path, &bytes, &size, NULL))
    replay->samples = decode (bytes, size);
}

gboolean
marble_replay_finish (MarbleReplay *replay, GArray *run)
{
  float best = marble_replay_time (replay);
  if (run->len < 2 || (best && duration (run) >= best))
    return FALSE;
  g_autoptr(GFile) file = g_file_new_for_path (replay->path);
  g_autofree char *dir = g_path_get_dirname (replay->path);
  if (g_mkdir_with_parents (dir, 0700) == 0)
    {
      /* Reserve a new pathname so concurrent first finishes also compare etags. */
      g_autoptr(GFileOutputStream) empty = g_file_create (file, G_FILE_CREATE_PRIVATE, NULL, NULL);
      if (empty)
        g_output_stream_close (G_OUTPUT_STREAM (empty), NULL, NULL);
      for (int attempt = 0; attempt < 3; attempt++)
        {
          g_autofree char *old = NULL, *etag = NULL;
          gsize size;
          if (!g_file_load_contents (file, NULL, &old, &size, &etag, NULL))
            break;
          g_autoptr(GArray) previous = decode (old, size);
          if (previous && duration (previous) <= duration (run))
            {
              g_clear_pointer (&replay->samples, g_array_unref);
              replay->samples = g_steal_pointer (&previous);
              replay->cursor = 0;
              return FALSE;
            }
          GVariantBuilder builder;
          g_variant_builder_init (&builder, G_VARIANT_TYPE ("a(ddddddddb)"));
          for (int i = 0; i < run->len; i++)
            {
              Sample s = g_array_index (run, Sample, i);
              graphene_vec4_t q;
              graphene_quaternion_to_vec4 (&s.rotation, &q);
              g_variant_builder_add (
                  &builder, "(ddddddddb)", (double) s.time, (double) s.pos.x, (double) s.pos.y,
                  (double) s.pos.z, (double) graphene_vec4_get_x (&q),
                  (double) graphene_vec4_get_y (&q), (double) graphene_vec4_get_z (&q),
                  (double) graphene_vec4_get_w (&q), s.cut);
            }
          g_autoptr(GVariant) value = g_variant_ref_sink (g_variant_builder_end (&builder));
          g_autoptr(GError) error = NULL;
          if (g_file_replace_contents (file, g_variant_get_data (value), g_variant_get_size (value),
                                       etag, FALSE, G_FILE_CREATE_PRIVATE, NULL, NULL, &error) ||
              !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_WRONG_ETAG))
            break;
        }
    }
  g_clear_pointer (&replay->samples, g_array_unref);
  replay->samples = g_array_ref (run);
  replay->cursor = 0;
  return TRUE;
}

gboolean
marble_replay_pose (MarbleReplay *replay,
                    float time,
                    graphene_point3d_t *position,
                    graphene_quaternion_t *rotation)
{
  if (!replay->samples || time > marble_replay_time (replay))
    return FALSE;
  Sample *samples = (Sample *) replay->samples->data;
  while (replay->cursor + 1 < replay->samples->len && samples[replay->cursor + 1].time <= time)
    replay->cursor++;
  Sample a = samples[replay->cursor];
  *position = a.pos;
  *rotation = a.rotation;
  if (replay->cursor + 1 < replay->samples->len)
    {
      Sample b = samples[replay->cursor + 1];
      if (!b.cut)
        {
          float factor = (time - a.time) / (b.time - a.time);
          graphene_point3d_interpolate (&a.pos, &b.pos, factor, position);
          graphene_quaternion_slerp (&a.rotation, &b.rotation, factor, rotation);
        }
    }
  return TRUE;
}

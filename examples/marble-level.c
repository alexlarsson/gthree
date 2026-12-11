#include "marble-course.h"
#include <gio/gio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define LEVEL_DIR "/org/gnome/gthree-examples/marble-levels"

MarbleCourse *marble_courses;
int n_marble_courses;

static int
compare_names (const void *a, const void *b)
{
  return g_strcmp0 (*(char *const *) a, *(char *const *) b);
}

static int
numbers (char *text, double *out, int count)
{
  for (int i = 0; i < count; i++)
    {
      while (g_ascii_isspace (*text))
        text++;
      if (!*text)
        return i;
      char *end;
      out[i] = g_ascii_strtod (text, &end);
      if (end == text || !isfinite (out[i]) || fabs (out[i]) > 1000)
        return -1;
      text = end;
    }
  return *g_strstrip (text) ? -1 : count;
}

static void
load_level (MarbleCourse *course, const char *file)
{
  g_autofree char *path = g_strconcat (LEVEL_DIR, "/", file, NULL);
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = g_resources_lookup_data (path, 0, &error);
  if (!bytes)
    g_error ("%s", error->message);
  g_autofree char *text = g_strndup (g_bytes_get_data (bytes, NULL), g_bytes_get_size (bytes));
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  g_autoptr(GString) header = g_string_new (NULL);
  g_autoptr(GArray) rows = g_array_new (FALSE, FALSE, sizeof (MarbleRow));
  course->decks = g_array_new (FALSE, FALSE, sizeof (MarbleDeck));
  int starts = 0, checks = 0, finishes = 0;
  enum {
    HEADER,
    TERRAIN,
    DECKS
  } section = HEADER;
  for (int i = 0; lines[i]; i++)
    {
      char *line = g_strstrip (lines[i]);
      if (!*line || *line == '#')
        continue;
      if (g_str_equal (line, "[terrain]"))
        {
          section = TERRAIN;
          continue;
        }
      if (g_str_equal (line, "[decks]"))
        {
          section = DECKS;
          continue;
        }
      if (section == HEADER)
        {
          g_string_append_printf (header, "%s\n", line);
          continue;
        }
      char *tiles = strchr (line, ':');
      if (!tiles)
        g_error ("%s:%d: expected heights followed by ':' and tiles", file, i + 1);
      *tiles++ = '\0';
      double v[3] = { 0 };
      int fields = numbers (line, v, section == TERRAIN ? 2 : 3);
      if (section == TERRAIN)
        {
          if (fields < 1 || !*tiles || strspn (tiles, " .SCFcf|UvrBOXWHTMl<") != strlen (tiles))
            g_error ("%s:%d: invalid terrain row", file, i + 1);
          MarbleRow row = { v[0], v[1], g_strdup (tiles) };
          g_array_append_val (rows, row);
          course->width = MAX (course->width, (int) strlen (tiles));
          for (const char *c = tiles; *c; c++)
            {
              starts += *c == 'S';
              checks += g_ascii_toupper (*c) == 'C';
              finishes += g_ascii_toupper (*c) == 'F';
            }
        }
      else
        {
          if (fields != 3 || v[0] < 0 || floor (v[0]) != v[0] || v[0] >= rows->len ||
              strspn (tiles, " ^/=") != strlen (tiles))
            g_error ("%s:%d: invalid deck row", file, i + 1);
          for (int x = 0; tiles[x]; x++)
            if (tiles[x] != ' ')
              {
                MarbleDeck deck = { (int) v[0], x, v[1], v[2], tiles[x] };
                g_array_append_val (course->decks, deck);
              }
        }
    }
  g_autoptr(GKeyFile) meta = g_key_file_new ();
  if (!g_key_file_load_from_data (meta, header->str, header->len, G_KEY_FILE_NONE, &error))
    g_error ("%s: %s", file, error->message);
  course->id = g_strndup (file, strlen (file) - strlen (".level"));
  course->name = g_key_file_get_string (meta, "course", "name", NULL);
  course->time_limit = g_key_file_get_integer (meta, "course", "time", NULL);
  course->origin = g_key_file_has_key (meta, "course", "origin", NULL)
                       ? g_key_file_get_double (meta, "course", "origin", NULL)
                       : course->width * .5f;
  course->lower = g_key_file_get_double (meta, "course", "lower", NULL);
  gsize n = 0;
  g_autofree double *color = g_key_file_get_double_list (meta, "course", "color", &n, NULL);
  if (!course->name || !*course->name || course->time_limit <= 0 || n != 3 || starts != 1 ||
      checks != 1 || finishes != 1)
    g_error ("%s: expected name, time, RGB color and one S, C and F tile", file);
  for (int i = 0; i < 3; i++)
    course->color[i] = color[i];
  course->n_rows = rows->len;
  course->rows = (MarbleRow *) g_array_free (g_steal_pointer (&rows), FALSE);
}

void
marble_load_levels (void)
{
  g_autoptr(GError) error = NULL;
  g_auto (GStrv) files = g_resources_enumerate_children (LEVEL_DIR, 0, &error);
  if (!files)
    g_error ("%s", error->message);
  int n = g_strv_length (files);
  qsort (files, n, sizeof (char *), compare_names);
  marble_courses = g_new0 (MarbleCourse, n);
  for (int i = 0; i < n; i++)
    if (g_str_has_suffix (files[i], ".level"))
      load_level (&marble_courses[n_marble_courses++], files[i]);
  if (!n_marble_courses)
    g_error ("No marble levels in " LEVEL_DIR);
}

void
marble_free_levels (void)
{
  for (int i = 0; i < n_marble_courses; i++)
    {
      MarbleCourse *c = &marble_courses[i];
      for (int j = 0; j < c->n_rows; j++)
        g_free (c->rows[j].tiles);
      g_free (c->rows);
      g_free (c->id);
      g_free (c->name);
      g_array_unref (c->decks);
    }
  g_clear_pointer (&marble_courses, g_free);
  n_marble_courses = 0;
}

#include <math.h>
#include <string.h>

#include "gthreecubetexture.h"
#include "gthreepostprocessingprivate.h"
#include "gthreeprivate.h"

struct _GthreeLutPass {
  GthreePass parent;
  GthreePass *shader_pass;
  GthreeUniforms *uniforms;
  float intensity;
};

typedef struct {
  GthreePassClass parent_class;
} GthreeLutPassClass;

G_DEFINE_TYPE (GthreeLutPass, gthree_lut_pass, GTHREE_TYPE_PASS)

static void
lut_render (GthreePass *base,
            GthreeRenderer *renderer,
            GthreeRenderTarget *write,
            GthreeRenderTarget *read,
            float delta,
            gboolean screen,
            gboolean mask)
{
  GthreeLutPass *pass = GTHREE_LUT_PASS (base);
  gthree_pass_set_clear (pass->shader_pass, base->clear);
  gthree_pass_render (pass->shader_pass, renderer, write, read, delta, screen, mask);
}

static void
gthree_lut_pass_init (GthreeLutPass *pass)
{
  GthreeUniformsDefinition definitions[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "tLut", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
    { "lutSize", GTHREE_UNIFORM_TYPE_INT, NULL },
    { "domainMin", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "domainMax", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "intensity", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  g_autoptr(GthreeShader) shader =
      gthree_postprocessing_shader ("lut", "lut_frag.glsl", definitions,
                                    G_N_ELEMENTS (definitions));
  pass->shader_pass = gthree_shader_pass_new (shader, NULL);
  pass->uniforms = gthree_shader_get_uniforms (shader);
}

static void
gthree_lut_pass_finalize (GObject *object)
{
  GthreeLutPass *pass = GTHREE_LUT_PASS (object);
  g_clear_object (&pass->shader_pass);
  G_OBJECT_CLASS (gthree_lut_pass_parent_class)->finalize (object);
}

static void
gthree_lut_pass_class_init (GthreeLutPassClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_lut_pass_finalize;
  GTHREE_PASS_CLASS (klass)->render = lut_render;
}

static GthreePass *
lut_new (GthreeTexture *atlas, int size, float intensity, const float min[3], const float max[3])
{
  GthreeLutPass *pass = g_object_new (GTHREE_TYPE_LUT_PASS, NULL);
  graphene_vec3_t domain;
  gthree_uniforms_set_texture (pass->uniforms, "tLut", atlas);
  gthree_uniforms_set_int (pass->uniforms, "lutSize", size);
  gthree_uniforms_set_vec3 (pass->uniforms, "domainMin",
                           graphene_vec3_init (&domain, min[0], min[1], min[2]));
  gthree_uniforms_set_vec3 (pass->uniforms, "domainMax",
                           graphene_vec3_init (&domain, max[0], max[1], max[2]));
  gthree_lut_pass_set_intensity (pass, intensity);
  return GTHREE_PASS (pass);
}

/**
 * gthree_lut_pass_new:
 * @atlas: a 2D numeric RGB texture containing the LUT
 * @size: the number of entries along each axis of the LUT
 * @intensity: amount of grading, from 0 to 1
 *
 * The atlas is a grid of square tiles @size texels wide, one for each blue slice.
 * Red increases along texture X, green along texture Y, and successive blue
 * slices run along X before wrapping to the next Y row. The texture must be
 * an exact multiple of the tile size on both axes with room for all slices.
 * The LUT maps RGB values in [0, 1] using trilinear interpolation.
 *
 * Add the pass before output for a linear-space LUT, or after the output
 * pass in an effect composer for a display-space LUT.
 *
 * Returns: (transfer full): a 3D LUT grading pass
 */
GthreePass *
gthree_lut_pass_new (GthreeTexture *atlas, int size, float intensity)
{
  g_return_val_if_fail (GTHREE_IS_TEXTURE (atlas) && !GTHREE_IS_CUBE_TEXTURE (atlas), NULL);
  g_return_val_if_fail (size >= 2, NULL);
  int width = gthree_texture_get_width (atlas);
  int height = gthree_texture_get_height (atlas);
  g_return_val_if_fail (width >= size && height >= size &&
                        width % size == 0 && height % size == 0 &&
                        (gint64) (width / size) * (height / size) >= size, NULL);
  const float min[] = { 0, 0, 0 }, max[] = { 1, 1, 1 };
  return lut_new (atlas, size, intensity, min, max);
}

static gboolean
parse_values (const char *line, float *values, int n_values)
{
  for (int i = 0; i < n_values; i++)
    {
      char *end;
      double value = g_ascii_strtod (line, &end);
      if (end == line || (*end && !g_ascii_isspace (*end)) ||
          !isfinite (value) || fabs (value) > G_MAXFLOAT)
        return FALSE;
      values[i] = value;
      line = end;
      while (g_ascii_isspace (*line))
        line++;
    }
  return *line == '\0';
}

/**
 * gthree_lut_pass_new_from_cube:
 * @data: contents of a 3D .cube LUT file
 * @intensity: amount of grading, from 0 to 1
 * @error: return location for a #GError
 *
 * Loads a 3D .cube LUT, including optional DOMAIN_MIN and DOMAIN_MAX or
 * LUT_3D_INPUT_RANGE values. Apply it in the color space it was authored for.
 *
 * Returns: (transfer full) (nullable): a 3D LUT grading pass, or %NULL on error
 */
GthreePass *
gthree_lut_pass_new_from_cube (GBytes *data, float intensity, GError **error)
{
  g_return_val_if_fail (data != NULL, NULL);
  gsize length;
  const char *input = g_bytes_get_data (data, &length);
  if (length == 0 || memchr (input, '\0', length))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Expected a 3D .cube LUT");
      return NULL;
    }
  g_autofree char *text = g_strndup (input, length);
  const char *start = g_str_has_prefix (text, "\357\273\277") ? text + 3 : text;
  g_auto(GStrv) lines = g_strsplit (start, "\n", -1);
  typedef float Entry[4];
  g_autoptr(GArray) entries = g_array_new (FALSE, FALSE, sizeof (Entry));
  float min[] = { 0, 0, 0 }, max[] = { 1, 1, 1 };
  int size = 0;
  gsize count = 0;
  for (guint i = 0; lines[i]; i++)
    {
      char *comment = strchr (lines[i], '#');
      if (comment)
        *comment = '\0';
      char *line = g_strstrip (lines[i]);
      if (*line == '\0')
        continue;
      char *key_end = line + strcspn (line, " \t");
      char separator = *key_end;
      *key_end = '\0';
      const char *value = separator ? g_strstrip (key_end + 1) : key_end;
      if (entries->len == 0 && g_str_equal (line, "TITLE"))
        continue;
      if (size == 0 && g_str_equal (line, "LUT_3D_SIZE"))
        {
          char *end;
          gint64 parsed = g_ascii_strtoll (value, &end, 10);
          gsize area;
          if (end == value || *end || parsed < 2 || parsed > G_MAXINT ||
              !g_size_checked_mul (&area, parsed, parsed) ||
              !g_size_checked_mul (&count, area, parsed) ||
              count > length / 5 || count > G_MAXUINT)
            goto invalid_line;
          size = parsed;
        }
      else if (entries->len == 0 && g_str_equal (line, "DOMAIN_MIN"))
        {
          if (!parse_values (value, min, 3))
            goto invalid_line;
        }
      else if (entries->len == 0 && g_str_equal (line, "DOMAIN_MAX"))
        {
          if (!parse_values (value, max, 3))
            goto invalid_line;
        }
      else if (entries->len == 0 && g_str_equal (line, "LUT_3D_INPUT_RANGE"))
        {
          float range[2];
          if (!parse_values (value, range, 2))
            goto invalid_line;
          for (int c = 0; c < 3; c++)
            {
              min[c] = range[0];
              max[c] = range[1];
            }
        }
      else
        {
          Entry entry = { 0, 0, 0, 1 };
          *key_end = separator ? ' ' : '\0';
          if (entries->len >= count || !parse_values (line, entry, 3))
            goto invalid_line;
          g_array_append_val (entries, entry);
        }
      continue;

    invalid_line:
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid 3D .cube LUT at line %u",
                   i + 1);
      return NULL;
    }

  if (size == 0 || entries->len != count)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                           "Incorrect number of entries in 3D .cube LUT");
      return NULL;
    }
  for (int c = 0; c < 3; c++)
    if (max[c] <= min[c] || !isfinite (max[c] - min[c]))
      {
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                             "Invalid input domain in 3D .cube LUT");
        return NULL;
      }

  int columns = ceil (sqrt (size));
  int width = columns * size;
  int height = ((size + columns - 1) / columns) * size;
  gsize stride = (gsize) width * sizeof (Entry);
  gsize byte_size;
  if (!g_size_checked_mul (&byte_size, stride, height))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "3D .cube LUT is too large");
      return NULL;
    }
  Entry *pixels = g_malloc0 (byte_size);
  for (int b = 0; b < size; b++)
    for (int g = 0; g < size; g++)
      {
        gsize x = (b % columns) * size;
        gsize y = (b / columns) * size + g;
        const Entry *row = &g_array_index (entries, Entry, ((gsize) b * size + g) * size);
        memcpy (pixels + y * width + x, row, (gsize) size * sizeof (Entry));
      }
  g_autoptr(GBytes) bytes = g_bytes_new_take (pixels, byte_size);
  g_autoptr(GthreeTexture) atlas = gthree_texture_new_from_bytes (
      bytes, width, height, stride, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, 0);
  gthree_texture_set_generate_mipmaps (atlas, FALSE);
  gthree_texture_set_min_filter (atlas, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (atlas, GTHREE_FILTER_NEAREST);
  return lut_new (atlas, size, intensity, min, max);
}

float
gthree_lut_pass_get_intensity (GthreeLutPass *pass)
{
  return pass->intensity;
}

void
gthree_lut_pass_set_intensity (GthreeLutPass *pass, float intensity)
{
  pass->intensity = CLAMP (intensity, 0, 1);
  gthree_uniforms_setq_float (pass->uniforms, GTHREE_QUARK (intensity), pass->intensity);
}

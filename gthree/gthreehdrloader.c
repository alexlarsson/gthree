#include <math.h>
#include <string.h>

#include "gthreeloader.h"
#include "gthreetexture.h"

typedef struct {
  const guint8 *data;
  gsize remaining;
} HdrInput;

typedef struct {
  int length;
  gboolean horizontal;
  gboolean reverse;
} HdrAxis;

static gboolean
read_line (HdrInput *input, const guint8 **line, gsize *length)
{
  if (input->remaining == 0)
    return FALSE;
  const guint8 *end = memchr (input->data, '\n', input->remaining);
  if (!end)
    return FALSE;
  *line = input->data;
  *length = end - input->data;
  input->data = end + 1;
  input->remaining -= *length + 1;
  if (*length > 0 && end[-1] == '\r')
    (*length)--;
  return TRUE;
}

static gboolean
line_equals (const guint8 *line, gsize length, const char *value)
{
  return strlen (value) == length && memcmp (line, value, length) == 0;
}

static gboolean
read_axis (const char **resolution, HdrAxis *axis)
{
  const char *p = *resolution;
  while (g_ascii_isspace (*p))
    p++;
  if (*p != '+' && *p != '-')
    return FALSE;
  char sign = *p++;
  if ((*p != 'X' && *p != 'Y') || !g_ascii_isspace (p[1]))
    return FALSE;
  axis->horizontal = *p++ == 'X';
  axis->reverse = sign == '-';
  while (g_ascii_isspace (*p))
    p++;
  if (!g_ascii_isdigit (*p))
    return FALSE;
  char *end;
  guint64 length = g_ascii_strtoull (p, &end, 10);
  if (length == 0 || length > G_MAXINT || (*end != '\0' && !g_ascii_isspace (*end)))
    return FALSE;
  axis->length = length;
  *resolution = end;
  return TRUE;
}

static gboolean
read_header (HdrInput *input, HdrAxis *major, HdrAxis *minor)
{
  const guint8 *line;
  gsize length;
  if (!read_line (input, &line, &length) ||
      (!line_equals (line, length, "#?RADIANCE") && !line_equals (line, length, "#?RGBE")))
    return FALSE;

  gboolean rgbe = FALSE;
  do
    {
      if (!read_line (input, &line, &length))
        return FALSE;
      if (length >= 7 && memcmp (line, "FORMAT=", 7) == 0)
        {
          if (rgbe || !line_equals (line, length, "FORMAT=32-bit_rle_rgbe"))
            return FALSE;
          rgbe = TRUE;
        }
  } while (length != 0);

  if (!rgbe || !read_line (input, &line, &length) || memchr (line, '\0', length))
    return FALSE;
  g_autofree char *resolution = g_strndup ((const char *) line, length);
  const char *p = resolution;
  if (!read_axis (&p, major) || !read_axis (&p, minor) || major->horizontal == minor->horizontal)
    return FALSE;
  while (g_ascii_isspace (*p))
    p++;
  return *p == '\0';
}

static gboolean
read_planar_scanline (HdrInput *input, guint8 *scanline, int length)
{
  for (int channel = 0; channel < 4; channel++)
    {
      guint8 *out = scanline + (gsize) channel * length;
      int left = length;
      while (left > 0)
        {
          if (input->remaining < 2)
            return FALSE;
          guint code = *input->data++;
          input->remaining--;
          gboolean repeat = code > 128;
          int count = repeat ? code - 128 : code;
          gsize consumed = repeat ? 1 : count;
          if (count == 0 || count > left || consumed > input->remaining)
            return FALSE;
          if (repeat)
            memset (out, *input->data, count);
          else
            memcpy (out, input->data, count);
          input->data += consumed;
          input->remaining -= consumed;
          out += count;
          left -= count;
        }
    }
  return TRUE;
}

static gboolean
read_legacy_scanline (HdrInput *input, guint8 *scanline, int length)
{
  guint shift = 0;
  int written = 0;
  while (written < length)
    {
      if (input->remaining < 4)
        return FALSE;
      const guint8 *pixel = input->data;
      input->data += 4;
      input->remaining -= 4;

      if (pixel[0] == 1 && pixel[1] == 1 && pixel[2] == 1)
        {
          if (written == 0 || shift >= 32)
            return FALSE;
          guint32 count = (guint32) pixel[3] << shift;
          if (count > (guint) (length - written))
            return FALSE;
          for (int channel = 0; channel < 4; channel++)
            {
              guint8 *out = scanline + (gsize) channel * length + written;
              memset (out, out[-1], count);
            }
          written += count;
          shift += 8;
        }
      else
        {
          for (int channel = 0; channel < 4; channel++)
            scanline[(gsize) channel * length + written] = pixel[channel];
          written++;
          shift = 0;
        }
    }
  return TRUE;
}

static gboolean
read_scanline (HdrInput *input, guint8 *scanline, int length)
{
  if (input->remaining < 4)
    return FALSE;
  const guint8 *header = input->data;
  if (length < 8 || length > 32767 || header[0] != 2 || header[1] != 2 || header[2] >= 128)
    return read_legacy_scanline (input, scanline, length);
  if ((header[2] << 8 | header[3]) != length)
    return FALSE;
  input->data += 4;
  input->remaining -= 4;
  return read_planar_scanline (input, scanline, length);
}

static guint16
to_half (float value)
{
  if (value >= 65504.f)
    return 0x7bff;
  if (value < 0x1p-14f)
    return lrintf (ldexpf (value, 24));

  int exponent;
  float significand = frexpf (value, &exponent);
  return ((exponent + 14) << 10) + lrintf ((significand - 0.5f) * 2048);
}

/**
 * gthree_loader_parse_hdr:
 * @data: the contents of a Radiance RGBE image
 * @error: return location for a #GError
 *
 * Decodes a Radiance RGBE image into a linear, half-float RGBA texture with
 * opaque alpha. The stored RGB values are decoded without applying header
 * exposure or gamma metadata. Values above 65504 are clamped.
 *
 * The texture uses UV mapping by default. For a panoramic environment map,
 * set its mapping to %GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION before
 * passing it to gthree_scene_set_environment() or
 * gthree_scene_set_background_texture().
 *
 * Returns: (transfer full) (nullable): the decoded texture
 */
GthreeTexture *
gthree_loader_parse_hdr (GBytes *data, GError **error)
{
  g_return_val_if_fail (data != NULL, NULL);
  HdrInput input;
  input.data = g_bytes_get_data (data, &input.remaining);
  HdrAxis major, minor;
  if (!read_header (&input, &major, &minor))
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL,
                           "Invalid or unsupported Radiance RGBE header");
      return NULL;
    }

  int width = major.horizontal ? major.length : minor.length;
  int height = major.horizontal ? minor.length : major.length;
  gsize stride;
  if ((gsize) major.length > input.remaining / 4 ||
      !g_size_checked_mul (&stride, width, 4 * sizeof (guint16)))
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL,
                           "Invalid Radiance RGBE image size");
      return NULL;
    }
  g_autofree guint16 *pixels = g_try_malloc_n (height, stride);
  g_autofree guint8 *scanline = g_try_malloc_n (minor.length, 4);
  if (!pixels || !scanline)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL,
                           "Radiance RGBE image is too large");
      return NULL;
    }

  for (int i = 0; i < major.length; i++)
    {
      if (!read_scanline (&input, scanline, minor.length))
        {
          g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL,
                               "Invalid or truncated Radiance RGBE scanline");
          return NULL;
        }

      /* OpenGL row zero is at the bottom, so both axes increase with positive signs. */
      int major_coord = major.reverse ? major.length - 1 - i : i;
      for (int j = 0; j < minor.length; j++)
        {
          int minor_coord = minor.reverse ? minor.length - 1 - j : j;
          int x = major.horizontal ? major_coord : minor_coord;
          int y = major.horizontal ? minor_coord : major_coord;
          guint16 *pixel = pixels + 4 * ((gsize) y * width + x);
          guint8 exponent = scanline[3 * (gsize) minor.length + j];
          float scale = exponent ? ldexpf (1.f, exponent - 136) : 0.f;
          for (int channel = 0; channel < 3; channel++)
            pixel[channel] =
                to_half ((scanline[(gsize) channel * minor.length + j] + 0.5f) * scale);
          pixel[3] = 0x3c00;
        }
    }

  GthreeTexture *texture =
      gthree_texture_new_from_memory ((const guint8 *) pixels, width, height, stride,
                                      GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT, 0, g_free, pixels);
  g_steal_pointer (&pixels);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR);
  return texture;
}

#include <math.h>
#include <gio/gio.h>

#include "gthreecolor.h"
#include "gthreecubecamera.h"
#include "gthreecubetexture.h"
#include "gthreelightprobe.h"
#include "gthreeprivate.h"

typedef struct {
  double coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS][3];
  double weight;
} ProbeProjection;

static float
half_to_float (const guint8 *data)
{
  guint16 bits;
  memcpy (&bits, data, sizeof bits);
  int exponent = (bits >> 10) & 31;
  int mantissa = bits & 1023;
  float value = exponent == 0    ? ldexpf (mantissa, -24)
                : exponent == 31 ? (mantissa ? NAN : INFINITY)
                                 : ldexpf (1024 + mantissa, exponent - 25);
  return bits & 0x8000 ? -value : value;
}

static void
read_color (const guint8 *data, GthreeMemoryFormat format, gboolean srgb, float rgb[3])
{
  switch (format)
    {
    case GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT:
      memcpy (rgb, data, 3 * sizeof (float));
      break;
    case GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT:
    case GTHREE_MEMORY_FORMAT_R16G16_FLOAT:
      rgb[0] = half_to_float (data);
      rgb[1] = half_to_float (data + 2);
      rgb[2] = format == GTHREE_MEMORY_FORMAT_R16G16_FLOAT ? 0 : half_to_float (data + 4);
      break;
    case GTHREE_MEMORY_FORMAT_B8G8R8A8:
    case GTHREE_MEMORY_FORMAT_B8G8R8A8_PREMULTIPLIED:
    case GTHREE_MEMORY_FORMAT_A8R8G8B8_PREMULTIPLIED:
      rgb[0] = data[2] / 255.f;
      rgb[1] = data[1] / 255.f;
      rgb[2] = data[0] / 255.f;
      break;
    case GTHREE_MEMORY_FORMAT_R8:
      rgb[0] = data[0] / 255.f;
      rgb[1] = rgb[2] = 0;
      break;
    case GTHREE_MEMORY_FORMAT_R8G8:
      rgb[0] = data[0] / 255.f;
      rgb[1] = data[1] / 255.f;
      rgb[2] = 0;
      break;
    default:
      for (int c = 0; c < 3; c++)
        rgb[c] = data[c] / 255.f;
      break;
    }

  if (srgb)
    {
      graphene_vec3_t linear;
      gthree_color_from_srgb (rgb[0], rgb[1], rgb[2], &linear);
      graphene_vec3_to_float (&linear, rgb);
    }
}

static gboolean
project_face (ProbeProjection *projection,
              const guint8 *data,
              int size,
              gsize stride,
              GthreeMemoryFormat format,
              int face,
              gboolean flip_x,
              gboolean srgb,
              GError **error)
{
  int pixel_size = gthree_memory_format_bytes_per_pixel (format);
  for (int row = 0; row < size; row++)
    for (int column = 0; column < size; column++)
      {
        double u = (2 * column + 1.) / size - 1;
        double v = (2 * row + 1.) / size - 1;
        const double directions[6][3] = { { 1, -v, -u }, { -1, -v, u }, { u, 1, v },
                                          { u, -1, -v }, { u, -v, 1 },  { -u, -v, -1 } };
        double length_squared = 1 + u * u + v * v;
        double inv_length = 1 / sqrt (length_squared);
        double weight = inv_length / length_squared;
        double x = directions[face][0] * inv_length * (flip_x ? -1 : 1);
        double y = directions[face][1] * inv_length;
        double z = directions[face][2] * inv_length;
        const double basis[] = {
          0.282095,
          0.488603 * y,
          0.488603 * z,
          0.488603 * x,
          1.092548 * x * y,
          1.092548 * y * z,
          0.315392 * (3 * z * z - 1),
          1.092548 * x * z,
          0.546274 * (x * x - y * y),
        };
        float rgb[3];
        read_color (data + row * stride + (gsize) column * pixel_size, format, srgb, rgb);
        if (!isfinite (rgb[0]) || !isfinite (rgb[1]) || !isfinite (rgb[2]))
          {
            g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                                 "Cubemap radiance contains a nonfinite value");
            return FALSE;
          }

        projection->weight += weight;
        for (int i = 0; i < GTHREE_LIGHT_PROBE_N_COEFFICIENTS; i++)
          for (int c = 0; c < 3; c++)
            projection->coefficients[i][c] += rgb[c] * basis[i] * weight;
      }
  return TRUE;
}

static void
finish_projection (const ProbeProjection *projection, graphene_vec3_t *coefficients)
{
  double normalization = 4 * G_PI / projection->weight;
  for (int i = 0; i < GTHREE_LIGHT_PROBE_N_COEFFICIENTS; i++)
    graphene_vec3_init (&coefficients[i], projection->coefficients[i][0] * normalization,
                        projection->coefficients[i][1] * normalization,
                        projection->coefficients[i][2] * normalization);
}

static GthreeLightProbe *
new_from_coefficients (const graphene_vec3_t *coefficients)
{
  GthreeLightProbe *probe = gthree_light_probe_new ();
  gthree_light_probe_set_coefficients (probe, coefficients);
  return probe;
}

/**
 * gthree_light_probe_new_from_cube_texture:
 * @texture: a CPU-backed cubemap
 * @error: return location for a projection error
 *
 * Projects the cubemap radiance onto the probe basis without an OpenGL context.
 * Linear and sRGB color encodings are supported.
 *
 * Returns: (transfer full) (nullable): the new probe, or %NULL on failure
 */
GthreeLightProbe *
gthree_light_probe_new_from_cube_texture (GthreeCubeTexture *texture, GError **error)
{
  g_return_val_if_fail (GTHREE_IS_CUBE_TEXTURE (texture), NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);

  int size = gthree_cube_texture_get_size (texture);
  GthreeEncodingFormat encoding = gthree_texture_get_encoding (GTHREE_TEXTURE (texture));
  if (size <= 0 ||
      (encoding != GTHREE_ENCODING_FORMAT_LINEAR && encoding != GTHREE_ENCODING_FORMAT_SRGB))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "A probe requires a nonempty linear or sRGB cubemap");
      return NULL;
    }

  ProbeProjection projection = { 0 };
  for (int face = 0; face < 6; face++)
    {
      GthreeMemoryFormat format;
      gsize stride, length, row_bytes;
      GBytes *bytes = gthree_cube_texture_get_face_bytes (texture, face, &stride, &format);
      const guint8 *data = g_bytes_get_data (bytes, &length);
      int pixel_size = gthree_memory_format_bytes_per_pixel (format);
      if (!g_size_checked_mul (&row_bytes, size, pixel_size) || stride < row_bytes ||
          length < row_bytes || (gsize) (size - 1) > (length - row_bytes) / stride)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                               "Cubemap face data is smaller than the declared dimensions");
          return NULL;
        }

      /* Image cubemaps reverse X in the renderer's world-space convention. */
      if (!project_face (&projection, data, size, stride, format, face, TRUE,
                         encoding == GTHREE_ENCODING_FORMAT_SRGB, error))
        return NULL;
    }

  graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS];
  finish_projection (&projection, coefficients);
  return new_from_coefficients (coefficients);
}

gboolean
gthree_light_probe_project_render_target (GthreeRenderer *renderer,
                                          GthreeRenderTarget *target,
                                          graphene_vec3_t *coefficients,
                                          GError **error)
{
  int size = gthree_render_target_get_width (target);
  if (!gthree_render_target_get_is_cube (target) || size <= 0 ||
      size != gthree_render_target_get_height (target))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "A probe requires a nonempty cube render target");
      return FALSE;
    }

  GthreeTexture *texture = gthree_render_target_get_texture (target);
  GthreeMemoryFormat source_format = gthree_texture_get_memory_format (texture);
  gboolean hdr = source_format == GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT ||
                 source_format == GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT ||
                 source_format == GTHREE_MEMORY_FORMAT_R16G16_FLOAT;
  GthreeMemoryFormat format =
      hdr ? GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT : GTHREE_MEMORY_FORMAT_R8G8B8A8;
  gsize stride, length;
  if (!g_size_checked_mul (&stride, size, gthree_memory_format_bytes_per_pixel (format)) ||
      !g_size_checked_mul (&length, stride, size))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "Cubemap readback is too large");
      return FALSE;
    }

  g_autofree guint8 *pixels = g_try_malloc (length);
  if (!pixels)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE,
                           "Unable to allocate cubemap readback");
      return FALSE;
    }

  ProbeProjection projection = { 0 };
  for (int face = 0; face < 6; face++)
    if (!gthree_render_target_read_pixels (target, renderer, face, 0, NULL, format, pixels, length,
                                           stride, FALSE, error) ||
        !project_face (&projection, pixels, size, stride, format, face, FALSE, FALSE, error))
      return FALSE;

  finish_projection (&projection, coefficients);
  return TRUE;
}

/**
 * gthree_light_probe_new_from_render_target:
 * @renderer: an active renderer with its OpenGL context current
 * @target: a cube render target containing linear radiance
 * @error: return location for a readback or projection error
 *
 * Projects level zero of the cube render target into a diffuse light probe.
 *
 * Returns: (transfer full) (nullable): the new probe, or %NULL on failure
 */
GthreeLightProbe *
gthree_light_probe_new_from_render_target (GthreeRenderer *renderer,
                                           GthreeRenderTarget *target,
                                           GError **error)
{
  g_return_val_if_fail (GTHREE_IS_RENDERER (renderer), NULL);
  g_return_val_if_fail (GTHREE_IS_RENDER_TARGET (target), NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);

  graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS];
  if (!gthree_light_probe_project_render_target (renderer, target, coefficients, error))
    return NULL;
  return new_from_coefficients (coefficients);
}

/**
 * gthree_light_probe_new_from_scene:
 * @renderer: an active renderer with its OpenGL context current
 * @scene: the scene to capture
 * @position: (nullable): capture position in world space, or %NULL for the origin
 * @near: positive near clipping distance
 * @far: far clipping distance greater than @near, or infinity
 * @size: cube face size, or zero for 32 pixels
 * @error: return location for a capture, readback or projection error
 *
 * Captures a linear HDR cubemap of @scene and projects it into a diffuse
 * light probe. Capture and readback are synchronous.
 *
 * Returns: (transfer full) (nullable): the new probe, or %NULL on failure
 */
GthreeLightProbe *
gthree_light_probe_new_from_scene (GthreeRenderer *renderer,
                                   GthreeScene *scene,
                                   const graphene_vec3_t *position,
                                   float near,
                                   float far,
                                   int size,
                                   GError **error)
{
  g_return_val_if_fail (GTHREE_IS_RENDERER (renderer), NULL);
  g_return_val_if_fail (GTHREE_IS_SCENE (scene), NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);

  g_autoptr(GthreeCubeCamera) camera = gthree_renderer_new_hdr_cube_camera (
      renderer, near, far, size == 0 ? 32 : size, error);
  if (!camera)
    return NULL;
  if (position)
    gthree_object_set_position (GTHREE_OBJECT (camera), position);
  if (!gthree_renderer_capture_cube (renderer, camera, scene, error))
    return NULL;
  return gthree_light_probe_new_from_render_target (
      renderer, gthree_cube_camera_get_render_target (camera), error);
}

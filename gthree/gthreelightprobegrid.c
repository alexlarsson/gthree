#include <math.h>
#include <gio/gio.h>

#include "gthreecamera.h"
#include "gthreecubecamera.h"
#include "gthreelightprobegrid.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"

/**
 * GthreeLightProbeGrid:
 *
 * A regular volume of diffuse light probes. The grid interpolates the
 * surrounding samples at each shaded position inside its bounds. Bounds
 * follow the object's transform and the coefficients are in world space.
 * Where grids overlap, the highest priority takes precedence. Ties use
 * scene traversal order, with the last matching grid taking precedence.
 */

typedef struct {
  graphene_point3d_t minimum;
  graphene_point3d_t maximum;
  int nx, ny, nz;
  gboolean cell_centered;
  float priority;
  float *pixels;
  GthreeTexture *texture;
  GthreeUniforms *uniforms;
  gboolean has_data;
  gboolean baking;
} GthreeLightProbeGridPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeLightProbeGrid, gthree_light_probe_grid, GTHREE_TYPE_LIGHT)

static void
gthree_light_probe_grid_init (GthreeLightProbeGrid *grid)
{
}

static void
gthree_light_probe_grid_finalize (GObject *object)
{
  GthreeLightProbeGridPrivate *priv =
      gthree_light_probe_grid_get_instance_private (GTHREE_LIGHT_PROBE_GRID (object));
  g_clear_object (&priv->texture);
  g_clear_object (&priv->uniforms);
  G_OBJECT_CLASS (gthree_light_probe_grid_parent_class)->finalize (object);
}

static void
gthree_light_probe_grid_setup (GthreeLight *light, GthreeCamera *camera, GthreeLightSetup *setup)
{
  GthreeLightProbeGridPrivate *priv =
      gthree_light_probe_grid_get_instance_private (GTHREE_LIGHT_PROBE_GRID (light));
  float intensity = gthree_light_get_intensity (light);
  if (!priv->has_data || priv->baking || intensity == 0)
    return;

  graphene_matrix_t inverse, view_to_grid;
  if (!gthree_matrix_inverse_transform (gthree_object_get_world_matrix (GTHREE_OBJECT (light)),
                                        &inverse))
    return;
  graphene_matrix_multiply (gthree_object_get_world_matrix (GTHREE_OBJECT (camera)), &inverse,
                            &view_to_grid);
  gthree_uniforms_setq_matrix4 (priv->uniforms, GTHREE_QUARK (viewToGrid), &view_to_grid);
  gthree_uniforms_setq_float (priv->uniforms, GTHREE_QUARK (intensity), intensity);
  gthree_uniforms_setq_float (priv->uniforms, GTHREE_QUARK (priority), priv->priority);
  g_ptr_array_add (setup->light_probe_grids, priv->uniforms);
  g_ptr_array_add (setup->light_probe_grid_maps, g_object_ref (priv->texture));
}

static void
gthree_light_probe_grid_class_init (GthreeLightProbeGridClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_light_probe_grid_finalize;
  GTHREE_LIGHT_CLASS (klass)->setup = gthree_light_probe_grid_setup;
}

/**
 * gthree_light_probe_grid_new:
 * @bounds: the box in grid coordinates
 * @nx: number of samples along X
 * @ny: number of samples along Y
 * @nz: number of samples along Z
 * @error: return location for a dimension or allocation error
 *
 * Creates a grid with positive dimensions and nonzero extent along every
 * axis. Samples span the box endpoints. An axis with a single sample places
 * it at the center and uses its value along the whole axis.
 *
 * Returns: (transfer full) (nullable): the new grid, or %NULL on failure
 */
GthreeLightProbeGrid *
gthree_light_probe_grid_new (const graphene_box_t *bounds, int nx, int ny, int nz, GError **error)
{
  return gthree_light_probe_grid_new_full (bounds, nx, ny, nz, FALSE, 0, error);
}

/**
 * gthree_light_probe_grid_new_full:
 * @bounds: the box in grid coordinates
 * @nx: number of samples along X
 * @ny: number of samples along Y
 * @nz: number of samples along Z
 * @cell_centered: whether to place the probes at the centers of equal-sized cells
 * @normal_bias: nonnegative lookup offset along the surface normal in units of probe spacing
 * @error: return location for a configuration or allocation error
 *
 * Cell-centered probes sit half a cell in from each edge. At the edges the
 * nearest probe is used. A normal bias moves the lookup away from the surface
 * before checking the grid bounds and interpolating the samples.
 *
 * Returns: (transfer full) (nullable): the new grid, or %NULL on failure
 */
GthreeLightProbeGrid *
gthree_light_probe_grid_new_full (const graphene_box_t *bounds,
                                  int nx,
                                  int ny,
                                  int nz,
                                  gboolean cell_centered,
                                  float normal_bias,
                                  GError **error)
{
  if (!isfinite (normal_bias) || normal_bias < 0)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "A light probe grid requires a finite nonnegative normal bias");
      return NULL;
    }

  graphene_point3d_t minimum, maximum;
  gsize count, cells;
  graphene_box_get_min (bounds, &minimum);
  graphene_box_get_max (bounds, &maximum);
  if (!isfinite (maximum.x - minimum.x) || !isfinite (maximum.y - minimum.y) ||
      !isfinite (maximum.z - minimum.z) ||
      !(minimum.x < maximum.x && minimum.y < maximum.y && minimum.z < maximum.z) || nx <= 0 ||
      ny <= 0 || nz <= 0 || !g_size_checked_mul (&cells, nx, ny) ||
      !g_size_checked_mul (&count, cells, nz) ||
      count > G_MAXINT / (GTHREE_LIGHT_PROBE_N_COEFFICIENTS * 4))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "A light probe grid requires finite bounds and positive dimensions");
      return NULL;
    }

  int columns = ceil (sqrt ((double) count / GTHREE_LIGHT_PROBE_N_COEFFICIENTS));
  int width = columns * GTHREE_LIGHT_PROBE_N_COEFFICIENTS;
  int height = (count - 1) / columns + 1;
  gsize stride = (gsize) width * 4 * sizeof (float);
  float *pixels = g_try_malloc0_n (height, stride);
  if (!pixels)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE,
                           "Unable to allocate the light probe grid");
      return NULL;
    }

  GthreeLightProbeGrid *grid = g_object_new (GTHREE_TYPE_LIGHT_PROBE_GRID, NULL);
  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  priv->minimum = minimum;
  priv->maximum = maximum;
  priv->nx = nx;
  priv->ny = ny;
  priv->nz = nz;
  priv->cell_centered = !!cell_centered;
  priv->pixels = pixels;
  priv->texture = gthree_texture_new_from_memory ((const guint8 *) pixels, width, height, stride,
                                                  GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
                                                  GTHREE_TEXTURE_DATA_KEEP_LIVE, g_free, pixels);
  gthree_texture_set_generate_mipmaps (priv->texture, FALSE);
  gthree_texture_set_min_filter (priv->texture, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (priv->texture, GTHREE_FILTER_NEAREST);

  GthreeUniformsDefinition definitions[] = {
    { "boundsMin", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "boundsMax", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "resolution", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "cellCentered", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "probeNormalBias", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "viewToGrid", GTHREE_UNIFORM_TYPE_MATRIX4, NULL },
    { "intensity", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
    { "priority", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
  };
  priv->uniforms = gthree_uniforms_new_from_definitions (definitions, G_N_ELEMENTS (definitions));
  graphene_vec3_t value;
  graphene_point3d_to_vec3 (&minimum, &value);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (boundsMin), &value);
  graphene_point3d_to_vec3 (&maximum, &value);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (boundsMax), &value);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (resolution),
                             graphene_vec3_init (&value, nx, ny, nz));
  gthree_uniforms_setq_float (priv->uniforms, GTHREE_QUARK (cellCentered), priv->cell_centered);
  gthree_uniforms_setq_float (priv->uniforms, GTHREE_QUARK (probeNormalBias), normal_bias);
  return grid;
}

static gboolean
valid_probe (GthreeLightProbeGridPrivate *priv, int x, int y, int z)
{
  return x >= 0 && x < priv->nx && y >= 0 && y < priv->ny && z >= 0 && z < priv->nz;
}

static gsize
probe_offset (GthreeLightProbeGridPrivate *priv, int x, int y, int z)
{
  return (((gsize) z * priv->ny + y) * priv->nx + x) * GTHREE_LIGHT_PROBE_N_COEFFICIENTS * 4;
}

static void
write_coefficients (float *pixels, const graphene_vec3_t *coefficients)
{
  for (int i = 0; i < GTHREE_LIGHT_PROBE_N_COEFFICIENTS; i++)
    graphene_vec3_to_float (&coefficients[i], pixels + 4 * i);
}

static float
sample_coordinate (float minimum, float maximum, int count, int index, gboolean cell_centered)
{
  float fraction = 0.5f;
  if (cell_centered)
    fraction = (index + 0.5f) / count;
  else if (count > 1)
    fraction = (float) index / (count - 1);
  return minimum + (maximum - minimum) * fraction;
}

/**
 * gthree_light_probe_grid_get_probe_position:
 * @grid: a light probe grid
 * @x: sample index on X
 * @y: sample index on Y
 * @z: sample index on Z
 * @position: (out caller-allocates): the sample position in grid coordinates
 */
void
gthree_light_probe_grid_get_probe_position (GthreeLightProbeGrid *grid,
                                            int x,
                                            int y,
                                            int z,
                                            graphene_point3d_t *position)
{
  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  g_return_if_fail (valid_probe (priv, x, y, z));
  graphene_point3d_init (
      position,
      sample_coordinate (priv->minimum.x, priv->maximum.x, priv->nx, x, priv->cell_centered),
      sample_coordinate (priv->minimum.y, priv->maximum.y, priv->ny, y, priv->cell_centered),
      sample_coordinate (priv->minimum.z, priv->maximum.z, priv->nz, z, priv->cell_centered));
}

/**
 * gthree_light_probe_grid_set_probe:
 * @grid: a light probe grid
 * @x: sample index on X
 * @y: sample index on Y
 * @z: sample index on Z
 * @probe: a probe whose coefficients and intensity are copied into the sample
 */
void
gthree_light_probe_grid_set_probe (GthreeLightProbeGrid *grid,
                                   int x,
                                   int y,
                                   int z,
                                   GthreeLightProbe *probe)
{
  graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS];
  float intensity = gthree_light_get_intensity (GTHREE_LIGHT (probe));
  for (int i = 0; i < GTHREE_LIGHT_PROBE_N_COEFFICIENTS; i++)
    {
      gthree_light_probe_get_coefficient (probe, i, &coefficients[i]);
      graphene_vec3_scale (&coefficients[i], intensity, &coefficients[i]);
    }
  gthree_light_probe_grid_set_probe_coefficients (grid, x, y, z, coefficients);
}

/**
 * gthree_light_probe_grid_set_probe_coefficients:
 * @grid: a light probe grid
 * @x: sample index on X
 * @y: sample index on Y
 * @z: sample index on Z
 * @coefficients: (array fixed-size=9): world-space RGB coefficients
 *
 * Copies the coefficients into one sample. Samples start at zero radiance.
 */
void
gthree_light_probe_grid_set_probe_coefficients (GthreeLightProbeGrid *grid,
                                                int x,
                                                int y,
                                                int z,
                                                const graphene_vec3_t *coefficients)
{
  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  g_return_if_fail (valid_probe (priv, x, y, z));

  write_coefficients (priv->pixels + probe_offset (priv, x, y, z), coefficients);
  priv->has_data = TRUE;
  gthree_texture_set_needs_update (priv->texture);
}

/**
 * gthree_light_probe_grid_get_probe_coefficient:
 * @grid: a light probe grid
 * @x: sample index on X
 * @y: sample index on Y
 * @z: sample index on Z
 * @index: a coefficient index from 0 to 8
 * @coefficient: (out caller-allocates): the RGB coefficient
 */
void
gthree_light_probe_grid_get_probe_coefficient (GthreeLightProbeGrid *grid,
                                               int x,
                                               int y,
                                               int z,
                                               int index,
                                               graphene_vec3_t *coefficient)
{
  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  g_return_if_fail (valid_probe (priv, x, y, z));
  g_return_if_fail (index >= 0 && index < GTHREE_LIGHT_PROBE_N_COEFFICIENTS);
  graphene_vec3_init_from_float (coefficient,
                                 priv->pixels + probe_offset (priv, x, y, z) + 4 * index);
}

void
gthree_light_probe_grid_set_priority (GthreeLightProbeGrid *grid, float priority)
{
  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  g_return_if_fail (isfinite (priority));
  priv->priority = priority;
}

float
gthree_light_probe_grid_get_priority (GthreeLightProbeGrid *grid)
{
  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  return priv->priority;
}

/**
 * gthree_light_probe_grid_bake:
 * @grid: the grid whose samples will be replaced
 * @renderer: an active renderer with its OpenGL context current
 * @scene: the scene to capture
 * @near: positive near clipping distance
 * @far: far clipping distance greater than @near, or infinity
 * @size: cube face size, or zero for 32 pixels
 * @error: return location for a baking failure
 *
 * Captures a linear HDR cubemap at each grid position and synchronously
 * projects it into spherical harmonics. The grid is excluded from its own
 * captures. The previous samples stay available until every capture and
 * projection succeeds.
 *
 * Returns: whether all samples were baked
 */
gboolean
gthree_light_probe_grid_bake (GthreeLightProbeGrid *grid,
                              GthreeRenderer *renderer,
                              GthreeScene *scene,
                              float near,
                              float far,
                              int size,
                              GError **error)
{
  g_return_val_if_fail (GTHREE_IS_LIGHT_PROBE_GRID (grid), FALSE);
  g_return_val_if_fail (GTHREE_IS_RENDERER (renderer), FALSE);
  g_return_val_if_fail (GTHREE_IS_SCENE (scene), FALSE);
  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);

  GthreeLightProbeGridPrivate *priv = gthree_light_probe_grid_get_instance_private (grid);
  if (priv->baking)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_PENDING, "The grid is already baking");
      return FALSE;
    }

  g_autoptr(GthreeCubeCamera) camera = gthree_renderer_new_hdr_cube_camera (
      renderer, near, far, size == 0 ? 32 : size, error);
  if (!camera)
    return FALSE;

  gsize bytes = (gsize) gthree_texture_get_width (priv->texture) *
                gthree_texture_get_height (priv->texture) * 4 * sizeof (float);
  g_autofree float *samples = g_try_malloc0 (bytes);
  if (!samples)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE,
                           "Unable to allocate the baked light probe samples");
      return FALSE;
    }

  GthreeObject *root = GTHREE_OBJECT (grid);
  while (gthree_object_get_parent (root))
    root = gthree_object_get_parent (root);
  gthree_object_update_matrix_world (root, FALSE);
  graphene_matrix_t world = *gthree_object_get_world_matrix (GTHREE_OBJECT (grid));

  GthreeRenderTarget *capture = gthree_cube_camera_get_render_target (camera);
  gboolean baked = FALSE;
  priv->baking = TRUE;
  for (int z = 0; z < priv->nz; z++)
    for (int y = 0; y < priv->ny; y++)
      for (int x = 0; x < priv->nx; x++)
        {
          graphene_point3d_t position;
          graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS];
          gthree_light_probe_grid_get_probe_position (grid, x, y, z, &position);
          graphene_matrix_transform_point3d (&world, &position, &position);
          gthree_object_set_position_point3d (GTHREE_OBJECT (camera), &position);
          if (!gthree_renderer_capture_cube (renderer, camera, scene, error) ||
              !gthree_light_probe_project_render_target (renderer, capture, coefficients, error))
            goto out;
          write_coefficients (samples + probe_offset (priv, x, y, z), coefficients);
        }

  memcpy (priv->pixels, samples, bytes);
  priv->has_data = TRUE;
  gthree_texture_set_needs_update (priv->texture);
  baked = TRUE;

out:
  priv->baking = FALSE;
  return baked;
}

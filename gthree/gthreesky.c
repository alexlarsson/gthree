#include <graphene-gobject.h>
#include <epoxy/gl.h>

#include "gthreesky.h"
#include "gthreeshadermaterial.h"
#include "gthreeprimitives.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"

typedef struct {
  GthreeShader *shader;
  float turbidity;
  float rayleigh;
  float mie_coefficient;
  float mie_directional_g;
  graphene_vec3_t sun_position;
  gboolean show_sun_disc;
  graphene_vec3_t up;
  float cloud_scale;
  float cloud_speed;
  float cloud_coverage;
  float cloud_density;
  float cloud_elevation;
  float time;
} GthreeSkyPrivate;

enum {
  PROP_0,

  PROP_TURBIDITY,
  PROP_RAYLEIGH,
  PROP_MIE_COEFFICIENT,
  PROP_MIE_DIRECTIONAL_G,
  PROP_SUN_POSITION,
  PROP_SHOW_SUN_DISC,
  PROP_CLOUD_SCALE,
  PROP_CLOUD_SPEED,
  PROP_CLOUD_COVERAGE,
  PROP_CLOUD_DENSITY,
  PROP_CLOUD_ELEVATION,
  PROP_TIME,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeSky, gthree_sky, GTHREE_TYPE_MESH)

static void
gthree_sky_init (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->turbidity = 2.0;
  priv->rayleigh = 1.0;
  priv->mie_coefficient = 0.005;
  priv->mie_directional_g = 0.8;
  graphene_vec3_init (&priv->sun_position, 0, 0, 0);
  priv->show_sun_disc = TRUE;
  graphene_vec3_init (&priv->up, 0, 1, 0);
  priv->cloud_scale = 0.0002;
  priv->cloud_speed = 0.0001;
  priv->cloud_coverage = 0.4;
  priv->cloud_density = 0.4;
  priv->cloud_elevation = 0.5;
  priv->time = 0.0;
}

static GObject *
gthree_sky_constructor (GType type,
                        guint n_construct_params,
                        GObjectConstructParam *construct_params)
{
  GObject *obj;
  GthreeSky *sky;
  GthreeSkyPrivate *priv;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeShaderMaterial) material = NULL;
  g_autoptr(GPtrArray) materials = NULL;

  obj = G_OBJECT_CLASS (gthree_sky_parent_class)
            ->constructor (type, n_construct_params, construct_params);
  sky = GTHREE_SKY (obj);
  priv = gthree_sky_get_instance_private (sky);

  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  priv->shader = gthree_clone_shader_from_library ("sky");

  material = gthree_shader_material_new (priv->shader);
  gthree_material_set_side (GTHREE_MATERIAL (material), GTHREE_SIDE_BACK);
  gthree_material_set_depth_write (GTHREE_MATERIAL (material), FALSE);

  materials = g_ptr_array_new_with_free_func (g_object_unref);
  g_ptr_array_add (materials, g_object_ref (material));

  g_object_set (obj, "geometry", geometry, "materials", materials, NULL);

  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (obj), FALSE);

  return obj;
}

static void
gthree_sky_finalize (GObject *obj)
{
  GthreeSky *sky = GTHREE_SKY (obj);
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  g_clear_object (&priv->shader);

  G_OBJECT_CLASS (gthree_sky_parent_class)->finalize (obj);
}

static void
gthree_sky_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeSky *sky = GTHREE_SKY (obj);

  switch (prop_id)
    {
    case PROP_TURBIDITY:
      gthree_sky_set_turbidity (sky, g_value_get_float (value));
      break;
    case PROP_RAYLEIGH:
      gthree_sky_set_rayleigh (sky, g_value_get_float (value));
      break;
    case PROP_MIE_COEFFICIENT:
      gthree_sky_set_mie_coefficient (sky, g_value_get_float (value));
      break;
    case PROP_MIE_DIRECTIONAL_G:
      gthree_sky_set_mie_directional_g (sky, g_value_get_float (value));
      break;
    case PROP_SUN_POSITION:
      gthree_sky_set_sun_position (sky, g_value_get_boxed (value));
      break;
    case PROP_SHOW_SUN_DISC:
      gthree_sky_set_show_sun_disc (sky, g_value_get_boolean (value));
      break;
    case PROP_CLOUD_SCALE:
      gthree_sky_set_cloud_scale (sky, g_value_get_float (value));
      break;
    case PROP_CLOUD_SPEED:
      gthree_sky_set_cloud_speed (sky, g_value_get_float (value));
      break;
    case PROP_CLOUD_COVERAGE:
      gthree_sky_set_cloud_coverage (sky, g_value_get_float (value));
      break;
    case PROP_CLOUD_DENSITY:
      gthree_sky_set_cloud_density (sky, g_value_get_float (value));
      break;
    case PROP_CLOUD_ELEVATION:
      gthree_sky_set_cloud_elevation (sky, g_value_get_float (value));
      break;
    case PROP_TIME:
      gthree_sky_set_time (sky, g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_sky_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeSky *sky = GTHREE_SKY (obj);
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  switch (prop_id)
    {
    case PROP_TURBIDITY:
      g_value_set_float (value, priv->turbidity);
      break;
    case PROP_RAYLEIGH:
      g_value_set_float (value, priv->rayleigh);
      break;
    case PROP_MIE_COEFFICIENT:
      g_value_set_float (value, priv->mie_coefficient);
      break;
    case PROP_MIE_DIRECTIONAL_G:
      g_value_set_float (value, priv->mie_directional_g);
      break;
    case PROP_SUN_POSITION:
      g_value_set_boxed (value, &priv->sun_position);
      break;
    case PROP_SHOW_SUN_DISC:
      g_value_set_boolean (value, priv->show_sun_disc);
      break;
    case PROP_CLOUD_SCALE:
      g_value_set_float (value, priv->cloud_scale);
      break;
    case PROP_CLOUD_SPEED:
      g_value_set_float (value, priv->cloud_speed);
      break;
    case PROP_CLOUD_COVERAGE:
      g_value_set_float (value, priv->cloud_coverage);
      break;
    case PROP_CLOUD_DENSITY:
      g_value_set_float (value, priv->cloud_density);
      break;
    case PROP_CLOUD_ELEVATION:
      g_value_set_float (value, priv->cloud_elevation);
      break;
    case PROP_TIME:
      g_value_set_float (value, priv->time);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_sky_set_direct_uniforms (GthreeObject *object,
                                GthreeProgram *program,
                                GthreeRenderer *renderer)
{
  GthreeSky *sky = GTHREE_SKY (object);
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  const struct {
    GQuark name;
    float value;
  } uniforms[] = { { GTHREE_QUARK (turbidity), priv->turbidity },
                   { GTHREE_QUARK (rayleigh), priv->rayleigh },
                   { GTHREE_QUARK (mieCoefficient), priv->mie_coefficient },
                   { GTHREE_QUARK (mieDirectionalG), priv->mie_directional_g },
                   { GTHREE_QUARK (showSunDisc), priv->show_sun_disc },
                   { GTHREE_QUARK (cloudScale), priv->cloud_scale },
                   { GTHREE_QUARK (cloudSpeed), priv->cloud_speed },
                   { GTHREE_QUARK (cloudCoverage), priv->cloud_coverage },
                   { GTHREE_QUARK (cloudDensity), priv->cloud_density },
                   { GTHREE_QUARK (cloudElevation), priv->cloud_elevation },
                   { GTHREE_QUARK (time), priv->time } };

  for (guint i = 0; i < G_N_ELEMENTS (uniforms); i++)
    glUniform1f (gthree_program_lookup_uniform_location (program, uniforms[i].name),
                 uniforms[i].value);
  glUniform3f (gthree_program_lookup_uniform_location (program, GTHREE_QUARK (sunPosition)),
               graphene_vec3_get_x (&priv->sun_position), graphene_vec3_get_y (&priv->sun_position),
               graphene_vec3_get_z (&priv->sun_position));
  glUniform3f (gthree_program_lookup_uniform_location (program, GTHREE_QUARK (up)),
               graphene_vec3_get_x (&priv->up), graphene_vec3_get_y (&priv->up),
               graphene_vec3_get_z (&priv->up));

  GTHREE_OBJECT_CLASS (gthree_sky_parent_class)->set_direct_uniforms (object, program, renderer);
}

static void
gthree_sky_class_init (GthreeSkyClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeObjectClass *object_class = GTHREE_OBJECT_CLASS (klass);

  gobject_class->constructor = gthree_sky_constructor;
  gobject_class->finalize = gthree_sky_finalize;
  gobject_class->set_property = gthree_sky_set_property;
  gobject_class->get_property = gthree_sky_get_property;
  object_class->set_direct_uniforms = gthree_sky_set_direct_uniforms;

  obj_props[PROP_TURBIDITY] =
      g_param_spec_float ("turbidity", "Turbidity", "Turbidity", 0.f, G_MAXFLOAT, 2.f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_RAYLEIGH] =
      g_param_spec_float ("rayleigh", "Rayleigh", "Rayleigh", 0.f, G_MAXFLOAT, 1.f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MIE_COEFFICIENT] =
      g_param_spec_float ("mie-coefficient", "Mie Coefficient", "Mie Coefficient", 0.f, G_MAXFLOAT,
                          0.005f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MIE_DIRECTIONAL_G] =
      g_param_spec_float ("mie-directional-g", "Mie Directional G", "Mie Directional G", -1.f, 1.f,
                          0.8f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SUN_POSITION] =
      g_param_spec_boxed ("sun-position", "Sun Position", "Sun Position", GRAPHENE_TYPE_VEC3,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_SHOW_SUN_DISC] =
      g_param_spec_boolean ("show-sun-disc", "Show Sun Disc", "Whether to draw the solar disc",
                            TRUE, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLOUD_SCALE] =
      g_param_spec_float ("cloud-scale", "Cloud Scale", "Cloud Scale", -G_MAXFLOAT, G_MAXFLOAT,
                          0.0002f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLOUD_SPEED] =
      g_param_spec_float ("cloud-speed", "Cloud Speed", "Cloud Speed", -G_MAXFLOAT, G_MAXFLOAT,
                          0.0001f, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLOUD_COVERAGE] =
      g_param_spec_float ("cloud-coverage", "Cloud Coverage", "Cloud Coverage", 0.f, 1.f, 0.4f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLOUD_DENSITY] =
      g_param_spec_float ("cloud-density", "Cloud Density", "Cloud Density", 0.f, 1.f, 0.4f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_CLOUD_ELEVATION] =
      g_param_spec_float ("cloud-elevation", "Cloud Elevation", "Cloud Elevation", 0.f, 1.f, 0.5f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_TIME] = g_param_spec_float ("time", "Time", "Time", -G_MAXFLOAT, G_MAXFLOAT, 0.f,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GthreeSky *
gthree_sky_new (void)
{
  return g_object_new (gthree_sky_get_type (), NULL);
}

void
gthree_sky_set_turbidity (GthreeSky *sky, float turbidity)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->turbidity = turbidity;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_TURBIDITY]);
}

float
gthree_sky_get_turbidity (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->turbidity;
}

void
gthree_sky_set_rayleigh (GthreeSky *sky, float rayleigh)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->rayleigh = rayleigh;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_RAYLEIGH]);
}

float
gthree_sky_get_rayleigh (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->rayleigh;
}

void
gthree_sky_set_mie_coefficient (GthreeSky *sky, float mie_coefficient)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->mie_coefficient = mie_coefficient;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_MIE_COEFFICIENT]);
}

float
gthree_sky_get_mie_coefficient (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->mie_coefficient;
}

void
gthree_sky_set_mie_directional_g (GthreeSky *sky, float mie_directional_g)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->mie_directional_g = mie_directional_g;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_MIE_DIRECTIONAL_G]);
}

float
gthree_sky_get_mie_directional_g (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->mie_directional_g;
}

void
gthree_sky_set_sun_position (GthreeSky *sky, const graphene_vec3_t *sun_position)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->sun_position = *sun_position;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_SUN_POSITION]);
}

const graphene_vec3_t *
gthree_sky_get_sun_position (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return &priv->sun_position;
}

/**
 * gthree_sky_set_show_sun_disc:
 * @sky: a sky
 * @show_sun_disc: whether the solar disc is visible, initially %TRUE
 *
 * Controls the bright solar disc independently of the scattered skylight.
 */
void
gthree_sky_set_show_sun_disc (GthreeSky *sky, gboolean show_sun_disc)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  priv->show_sun_disc = !!show_sun_disc;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_SHOW_SUN_DISC]);
}

gboolean
gthree_sky_get_show_sun_disc (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->show_sun_disc;
}

void
gthree_sky_set_up (GthreeSky *sky, const graphene_vec3_t *up)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->up = *up;
}

void
gthree_sky_set_cloud_scale (GthreeSky *sky, float cloud_scale)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->cloud_scale = cloud_scale;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_CLOUD_SCALE]);
}

float
gthree_sky_get_cloud_scale (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->cloud_scale;
}

void
gthree_sky_set_cloud_speed (GthreeSky *sky, float cloud_speed)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->cloud_speed = cloud_speed;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_CLOUD_SPEED]);
}

float
gthree_sky_get_cloud_speed (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->cloud_speed;
}

void
gthree_sky_set_cloud_coverage (GthreeSky *sky, float cloud_coverage)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->cloud_coverage = cloud_coverage;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_CLOUD_COVERAGE]);
}

float
gthree_sky_get_cloud_coverage (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->cloud_coverage;
}

void
gthree_sky_set_cloud_density (GthreeSky *sky, float cloud_density)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->cloud_density = cloud_density;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_CLOUD_DENSITY]);
}

float
gthree_sky_get_cloud_density (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->cloud_density;
}

void
gthree_sky_set_cloud_elevation (GthreeSky *sky, float cloud_elevation)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->cloud_elevation = cloud_elevation;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_CLOUD_ELEVATION]);
}

float
gthree_sky_get_cloud_elevation (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->cloud_elevation;
}

void
gthree_sky_set_time (GthreeSky *sky, float time)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);

  priv->time = time;
  g_object_notify_by_pspec (G_OBJECT (sky), obj_props[PROP_TIME]);
}

float
gthree_sky_get_time (GthreeSky *sky)
{
  GthreeSkyPrivate *priv = gthree_sky_get_instance_private (sky);
  return priv->time;
}

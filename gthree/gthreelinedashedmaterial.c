#include "gthreematerialaccessorsprivate.h"
#include "gthreelinedashedmaterial.h"
#include "gthreeprivate.h"

typedef struct {
  float scale;
  float dash_size;
  float gap_size;
} GthreeLineDashedMaterialPrivate;

enum {
  PROP_0,
  PROP_SCALE,
  PROP_DASH_SIZE,
  PROP_GAP_SIZE,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeLineDashedMaterial,
                            gthree_line_dashed_material,
                            GTHREE_TYPE_LINE_BASIC_MATERIAL)

GthreeLineDashedMaterial *
gthree_line_dashed_material_new (void)
{
  return g_object_new (gthree_line_dashed_material_get_type (), NULL);
}

static void
gthree_line_dashed_material_init (GthreeLineDashedMaterial *self)
{
  GthreeLineDashedMaterialPrivate *priv =
      gthree_line_dashed_material_get_instance_private (GTHREE_LINE_DASHED_MATERIAL (self));
  priv->scale = 1;
  priv->dash_size = 3;
  priv->gap_size = 1;
}

static GthreeShader *
gthree_line_dashed_material_real_get_shader (GthreeMaterial *material)
{
  return gthree_clone_shader_from_library ("dashed");
}

static void
gthree_line_dashed_material_real_set_uniforms (GthreeMaterial *material,
                                               GthreeUniforms *uniforms,
                                               GthreeCamera *camera,
                                               GthreeRenderer *renderer)
{
  GthreeLineDashedMaterialPrivate *priv =
      gthree_line_dashed_material_get_instance_private (GTHREE_LINE_DASHED_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_line_dashed_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (scale), priv->scale);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (dashSize), priv->dash_size);
  gthree_uniforms_setq_float (uniforms, GTHREE_QUARK (totalSize), priv->dash_size + priv->gap_size);
}

static void
gthree_line_dashed_material_set_property (GObject *obj,
                                          guint prop_id,
                                          const GValue *value,
                                          GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_SCALE:
      gthree_line_dashed_material_set_scale (GTHREE_LINE_DASHED_MATERIAL (obj),
                                             g_value_get_float (value));
      break;
    case PROP_DASH_SIZE:
      gthree_line_dashed_material_set_dash_size (GTHREE_LINE_DASHED_MATERIAL (obj),
                                                 g_value_get_float (value));
      break;
    case PROP_GAP_SIZE:
      gthree_line_dashed_material_set_gap_size (GTHREE_LINE_DASHED_MATERIAL (obj),
                                                g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_line_dashed_material_get_property (GObject *obj,
                                          guint prop_id,
                                          GValue *value,
                                          GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_SCALE:
      g_value_set_float (value,
                         gthree_line_dashed_material_get_scale (GTHREE_LINE_DASHED_MATERIAL (obj)));
      break;
    case PROP_DASH_SIZE:
      g_value_set_float (
          value, gthree_line_dashed_material_get_dash_size (GTHREE_LINE_DASHED_MATERIAL (obj)));
      break;
    case PROP_GAP_SIZE:
      g_value_set_float (
          value, gthree_line_dashed_material_get_gap_size (GTHREE_LINE_DASHED_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_line_dashed_material_class_init (GthreeLineDashedMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  gobject_class->set_property = gthree_line_dashed_material_set_property;
  gobject_class->get_property = gthree_line_dashed_material_get_property;

  GTHREE_MATERIAL_CLASS (klass)->get_shader = gthree_line_dashed_material_real_get_shader;
  GTHREE_MATERIAL_CLASS (klass)->set_uniforms = gthree_line_dashed_material_real_set_uniforms;
  obj_props[PROP_SCALE] =
      g_param_spec_float ("scale", "Scale", "Scale", -G_MAXFLOAT, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_DASH_SIZE] =
      g_param_spec_float ("dash-size", "Dash size", "Dash size", 0, G_MAXFLOAT, 3,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_GAP_SIZE] =
      g_param_spec_float ("gap-size", "Gap size", "Gap size", -G_MAXFLOAT, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeLineDashedMaterial,
                                  gthree_line_dashed_material,
                                  float,
                                  scale,
                                  scale,
                                  PROP_SCALE)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeLineDashedMaterial,
                                  gthree_line_dashed_material,
                                  float,
                                  dash_size,
                                  dash_size,
                                  PROP_DASH_SIZE)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeLineDashedMaterial,
                                  gthree_line_dashed_material,
                                  float,
                                  gap_size,
                                  gap_size,
                                  PROP_GAP_SIZE)

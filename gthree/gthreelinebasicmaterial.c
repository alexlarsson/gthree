#include "gthreeprivate.h"
#include "gthreematerialaccessorsprivate.h"
#include <math.h>
#include <graphene-gobject.h>

#include "gthreelinebasicmaterial.h"
#include "gthreetypebuiltins.h"

typedef struct {
  graphene_vec3_t color;
  float line_width;
  GthreeTexture *map;
} GthreeLineBasicMaterialPrivate;

enum {
  PROP_0,

  PROP_LINE_WIDTH,
  PROP_COLOR,

  PROP_MAP,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeLineBasicMaterial,
                            gthree_line_basic_material,
                            GTHREE_TYPE_MATERIAL)

static void
gthree_line_basic_material_finalize (GObject *obj)
{
  GthreeLineBasicMaterialPrivate *priv =
      gthree_line_basic_material_get_instance_private (GTHREE_LINE_BASIC_MATERIAL (obj));

  g_clear_object (&priv->map);
  G_OBJECT_CLASS (gthree_line_basic_material_parent_class)->finalize (obj);
}

static void
gthree_line_basic_material_real_set_params (GthreeMaterial *material,
                                            GthreeProgramParameters *params)
{
  GthreeLineBasicMaterialPrivate *priv =
      gthree_line_basic_material_get_instance_private (GTHREE_LINE_BASIC_MATERIAL (material));

  GTHREE_MATERIAL_CLASS (gthree_line_basic_material_parent_class)->set_params (material, params);
  params->map = priv->map != NULL;
  if (params->map)
    params->map_channel = gthree_texture_get_channel (priv->map);
}

static void
gthree_line_basic_material_real_set_uniforms (GthreeMaterial *material,
                                              GthreeUniforms *uniforms,
                                              GthreeCamera *camera,
                                              GthreeRenderer *renderer)
{
  GthreeLineBasicMaterial *line_basic = GTHREE_LINE_BASIC_MATERIAL (material);
  GthreeLineBasicMaterialPrivate *priv =
      gthree_line_basic_material_get_instance_private (line_basic);

  GTHREE_MATERIAL_CLASS (gthree_line_basic_material_parent_class)
      ->set_uniforms (material, uniforms, camera, renderer);

  gthree_uniforms_setq_vec3 (uniforms, GTHREE_QUARK (diffuse), &priv->color);
  gthree_uniforms_setq_texture (uniforms, GTHREE_QUARK (map), priv->map);
}

static gboolean
gthree_line_basic_material_needs_camera_pos (GthreeMaterial *material)
{
  return FALSE;
}

static void
gthree_line_basic_material_set_property (GObject *obj,
                                         guint prop_id,
                                         const GValue *value,
                                         GParamSpec *pspec)
{
  GthreeLineBasicMaterial *line_basic = GTHREE_LINE_BASIC_MATERIAL (obj);

  switch (prop_id)
    {
    case PROP_COLOR:
      gthree_line_basic_material_set_color (line_basic, g_value_get_boxed (value));
      break;

    case PROP_LINE_WIDTH:
      gthree_line_basic_material_set_line_width (line_basic, g_value_get_float (value));
      break;

    case PROP_MAP:
      gthree_line_basic_material_set_map (GTHREE_LINE_BASIC_MATERIAL (obj),
                                          g_value_get_object (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_line_basic_material_get_property (GObject *obj,
                                         guint prop_id,
                                         GValue *value,
                                         GParamSpec *pspec)
{
  GthreeLineBasicMaterial *line_basic = GTHREE_LINE_BASIC_MATERIAL (obj);
  GthreeLineBasicMaterialPrivate *priv =
      gthree_line_basic_material_get_instance_private (line_basic);

  switch (prop_id)
    {
    case PROP_COLOR:
      g_value_set_boxed (value, &priv->color);
      break;

    case PROP_LINE_WIDTH:
      g_value_set_float (value, priv->line_width);
      break;

    case PROP_MAP:
      g_value_set_object (value,
                          gthree_line_basic_material_get_map (GTHREE_LINE_BASIC_MATERIAL (obj)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_line_basic_material_class_init (GthreeLineBasicMaterialClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeMaterialClass *material_class = GTHREE_MATERIAL_CLASS (klass);

  gobject_class->set_property = gthree_line_basic_material_set_property;
  gobject_class->get_property = gthree_line_basic_material_get_property;
  gobject_class->finalize = gthree_line_basic_material_finalize;

  material_class->set_params = gthree_line_basic_material_real_set_params;
  material_class->set_uniforms = gthree_line_basic_material_real_set_uniforms;
  material_class->needs_camera_pos = gthree_line_basic_material_needs_camera_pos;

  obj_props[PROP_COLOR] = g_param_spec_boxed ("color", "Color", "Color", GRAPHENE_TYPE_VEC3,
                                              G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_LINE_WIDTH] =
      g_param_spec_float ("line-width", "Line width", "Line width", 0.f, G_MAXFLOAT, 1.0f,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_MAP] =
      g_param_spec_object ("map", "Map", "Map", GTHREE_TYPE_TEXTURE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

static void
gthree_line_basic_material_init (GthreeLineBasicMaterial *line_basic)
{
  GthreeLineBasicMaterialPrivate *priv =
      gthree_line_basic_material_get_instance_private (line_basic);

  graphene_vec3_init (&priv->color, 1.0, 1.0, 1.0);

  priv->line_width = 1.0;
}

GthreeLineBasicMaterial *
gthree_line_basic_material_new (void)
{
  return g_object_new (gthree_line_basic_material_get_type (), NULL);
}

GTHREE_MATERIAL_VECTOR_ACCESSORS (GthreeLineBasicMaterial,
                                  gthree_line_basic_material,
                                  vec3,
                                  color,
                                  color,
                                  PROP_COLOR)
GTHREE_MATERIAL_SCALAR_ACCESSORS (GthreeLineBasicMaterial,
                                  gthree_line_basic_material,
                                  float,
                                  line_width,
                                  line_width,
                                  PROP_LINE_WIDTH)

GTHREE_MATERIAL_TEXTURE_ACCESSORS (GthreeLineBasicMaterial,
                                   gthree_line_basic_material,
                                   map,
                                   map,
                                   PROP_MAP)

#include <math.h>
#include <graphene-gobject.h>

#include "gthreepropertybindingprivate.h"
#include "gthreeskinnedmesh.h"

typedef struct {
  char *node_name;
  char *object_name;
  char *object_index;
  char *property_name;
  char *property_index;
} GthreeParsedPath;

static void
gthree_parsed_path_free (GthreeParsedPath *path)
{
  g_free (path->node_name);
  g_free (path->object_name);
  g_free (path->object_index);
  g_free (path->property_name);
  g_free (path->property_index);
  g_free (path);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeParsedPath, gthree_parsed_path_free)

#define RESERVED_CHARS_RE "\\[\\]\\.:\\/"
#define RESERVED_CHARS_NO_DOT_RE "\\[\\]:\\/"
#define WORD_CHAR "[^" RESERVED_CHARS_RE "]"
#define WORD_CHAR_OR_DOT "[^" RESERVED_CHARS_NO_DOT_RE "']"

// Parent directories, delimited by '/' or ':'. Currently unused, but must
// be matched to parse the rest of the track name.
#define DIRECTORY_RE "((?:" WORD_CHAR "+[\\/:])*)"

// Target node. May contain word characters (a-zA-Z0-9_) and '.' or '-'.
#define NODE_RE "(" WORD_CHAR_OR_DOT "+)?"

// Object on target node, and accessor. May not contain reserved
// characters. Accessor may contain any character except closing bracket.
#define OBJECT_RE "(?:\\.(" WORD_CHAR "+)(?:\\[(.+)\\])?)?"

// Property and accessor. May not contain reserved characters. Accessor may
// contain any non-bracket characters.
#define PROPERTY_RE "\\.(" WORD_CHAR "+)(?:\\[(.+)\\])?"

#define PATH_RE "^" DIRECTORY_RE NODE_RE OBJECT_RE PROPERTY_RE "$"

static GthreeParsedPath *
gthree_parsed_path_parse (const char *name)
{
  static GRegex *track_re = NULL;
  const char *supported_object_names[] = { "material", "materials", "bones", NULL };
  g_autoptr(GMatchInfo) match_info = NULL;
  g_autoptr(GthreeParsedPath) path = NULL;
  char *last_dot;

  if (track_re == NULL)
    {
      track_re = g_regex_new (PATH_RE, G_REGEX_OPTIMIZE, 0, NULL);
      g_assert (track_re != NULL);
    }

  if (!g_regex_match (track_re, name, 0, &match_info))
    {
      g_warning ("Can't match property path %s", name);
      return NULL;
    }

  path = g_new0 (GthreeParsedPath, 1);

  // g_match_info_fetch returns an empty string if no match, we then NULL it instead below

  //path->directory_name = g_match_info_fetch (match_info, 1); currently unused
  path->node_name = g_match_info_fetch (match_info, 2);
  if (path->node_name && path->node_name[0] == 0)
    g_clear_pointer (&path->node_name, g_free);
  path->object_name = g_match_info_fetch (match_info, 3);
  if (path->object_name && path->object_name[0] == 0)
    g_clear_pointer (&path->object_name, g_free);
  path->object_index = g_match_info_fetch (match_info, 4);
  if (path->object_index && path->object_index[0] == 0)
    g_clear_pointer (&path->object_index, g_free);
  path->property_name = g_match_info_fetch (match_info, 5); // required
  if (path->property_name && path->property_name[0] == 0)
    g_clear_pointer (&path->property_name, g_free);
  path->property_index = g_match_info_fetch (match_info, 6);
  if (path->property_index && path->property_index[0] == 0)
    g_clear_pointer (&path->property_index, g_free);

  if (path->node_name)
    last_dot = strrchr (path->node_name, '.');
  else
    last_dot = NULL;

  if (last_dot)
    {
      const char *object_name = last_dot + 1;

      // Object names must be checked against a whitelist. Otherwise, there
      // is no way to parse 'foo.bar.baz': 'baz' must be a property, but
      // 'bar' could be the objectName, or part of a nodeName (which can
      // include '.' characters).
      if (g_strv_contains (supported_object_names, object_name))
        {
          g_free (path->object_name);
          path->object_name = g_strdup (object_name);
          *last_dot = 0; // shorten node_name at last_dot
        }
    }

  if (path->property_name == NULL || path->property_name[0] == 0)
    {
      g_warning ("can not parse property name from track name: %s", name);
      return NULL;
    }

  return g_steal_pointer (&path);
}

typedef gpointer (*GthreePropertyGetter) (gpointer object);
typedef void (*GthreePropertyGetValue) (GthreePropertyBinding *binding,
                                        gpointer property,
                                        int property_index,
                                        float *buffer,
                                        int offset);
typedef void (*GthreePropertySetter) (gpointer object, gpointer property);
typedef void (*GthreePropertySetValue) (GthreePropertyBinding *binding, float *buffer, int offset);

typedef struct {
  char *path;
  GthreeParsedPath *parsed_path;
  GthreeObject *node;
  GthreeObject *root;

  gboolean bound;
  gboolean bound_ok;

  int resolved_prop_index;
  GObject *resolved_object;
  GParamSpec *property;
  gboolean original_boxed_value_is_null;
  GthreePropertyGetter get_property;
  GthreePropertyGetValue get_value;
  GthreePropertySetter set_property;
  GthreePropertySetValue set_value;

} GthreePropertyBindingPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreePropertyBinding, gthree_property_binding, G_TYPE_OBJECT)

static void
gthree_property_binding_init (GthreePropertyBinding *binding)
{
  //GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
}

static void
gthree_property_binding_finalize (GObject *obj)
{
  GthreePropertyBinding *binding = GTHREE_PROPERTY_BINDING (obj);
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  g_free (priv->path);
  g_clear_pointer (&priv->parsed_path, gthree_parsed_path_free);

  g_clear_object (&priv->node);
  g_clear_object (&priv->root);

  g_clear_object (&priv->resolved_object);

  G_OBJECT_CLASS (gthree_property_binding_parent_class)->finalize (obj);
}

static void
gthree_property_binding_class_init (GthreePropertyBindingClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_property_binding_finalize;
}

static GthreeObject *
search_node_subtree (GthreeObject *object, const char *node_name)
{
  GthreeObjectIter iter;
  GthreeObject *child, *found;

  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    {
      if (g_strcmp0 (node_name, gthree_object_get_name (child)) == 0 ||
          g_strcmp0 (node_name, gthree_object_get_uuid (child)) == 0)
        return child;

      found = search_node_subtree (child, node_name);
      if (found)
        return found;
    }

  return NULL;
}

static GthreeObject *
ghtree_property_binding_find_node (GthreeObject *root, const char *node_name)
{
  if (node_name == NULL || node_name[0] == 0 || strcmp (node_name, "root") == 0 ||
      strcmp (node_name, ".") == 0 || strcmp (node_name, "-1") == 0 ||
      g_strcmp0 (node_name, gthree_object_get_name (root)) == 0 ||
      g_strcmp0 (node_name, gthree_object_get_uuid (root)) == 0)
    return root;

  // search into skeleton bones.
  if (GTHREE_IS_SKINNED_MESH (root))
    {
      GthreeSkeleton *skeleton = gthree_skinned_mesh_get_skeleton (GTHREE_SKINNED_MESH (root));
      GthreeBone *bone = gthree_skeleton_get_bone_by_name (skeleton, node_name);
      if (bone)
        return GTHREE_OBJECT (bone);
    }

  return search_node_subtree (root, node_name);
}

GthreePropertyBinding *
gthree_property_binding_new (GthreeObject *root, const char *path)
{
  GthreePropertyBinding *binding;
  GthreePropertyBindingPrivate *priv;
  GthreeObject *node;
#ifdef TODO
  if (root != NULL && GTHREE_IS_ANIMATION_OBJECT_GROUP (root))
    {
      //return new PropertyBinding.Composite( root, path, parsedPath );
    }
  else
#endif
    {
      binding = g_object_new (GTHREE_TYPE_PROPERTY_BINDING, NULL);
      priv = gthree_property_binding_get_instance_private (binding);

      priv->path = g_strdup (path);
      priv->parsed_path = gthree_parsed_path_parse (path);

      if (priv->parsed_path)
        {
          node = ghtree_property_binding_find_node (root, priv->parsed_path->node_name);
          if (node)
            priv->node = g_object_ref (node);
        }
      priv->root = g_object_ref (root);
    }

  return binding;
}

int
gthree_property_binding_get_property_size (GParamSpec *property)
{
  if (!property || !(property->flags & G_PARAM_READABLE) || !(property->flags & G_PARAM_WRITABLE) ||
      (property->flags & G_PARAM_CONSTRUCT_ONLY))
    return 0;

  GType type = G_PARAM_SPEC_VALUE_TYPE (property);
  if (type == G_TYPE_FLOAT || type == G_TYPE_DOUBLE || type == G_TYPE_BOOLEAN ||
      type == G_TYPE_STRING)
    return 1;
  if (type == GRAPHENE_TYPE_VEC2)
    return 2;
  if (type == GRAPHENE_TYPE_VEC3)
    return 3;
  if (type == GRAPHENE_TYPE_VEC4 || type == GRAPHENE_TYPE_QUATERNION)
    return 4;
  return 0;
}

GthreePropertyBinding *
gthree_property_binding_new_for_property (GObject *object, GParamSpec *property)
{
  GthreePropertyBinding *binding = g_object_new (GTHREE_TYPE_PROPERTY_BINDING, NULL);
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  priv->path = g_strdup_printf ("%p.%s", (void *) object, property->name);
  priv->resolved_object = g_object_ref (object);
  priv->property = property;
  priv->bound = priv->bound_ok = TRUE;
  return binding;
}

GthreePropertyBinding *
gthree_property_binding_new_for_discrete_path (GthreeObject *root, const char *path)
{
  g_autoptr(GthreeParsedPath) parsed = gthree_parsed_path_parse (path);
  if (!parsed || parsed->object_name || parsed->property_index)
    return NULL;

  GthreeObject *node = ghtree_property_binding_find_node (root, parsed->node_name);
  if (!node)
    return NULL;

  GParamSpec *property =
      g_object_class_find_property (G_OBJECT_GET_CLASS (node), parsed->property_name);
  if (!gthree_property_binding_get_property_size (property))
    return NULL;
  GType type = G_PARAM_SPEC_VALUE_TYPE (property);
  if (type != G_TYPE_BOOLEAN && type != G_TYPE_STRING)
    return NULL;

  return gthree_property_binding_new_for_property (G_OBJECT (node), property);
}

gboolean
gthree_property_binding_matches_track (GthreePropertyBinding *binding, GthreeKeyframeTrack *track)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  GType type = G_PARAM_SPEC_VALUE_TYPE (priv->property);
  GthreeValueType value_type = gthree_keyframe_track_get_value_type (track);

  return gthree_property_binding_get_property_size (priv->property) ==
             gthree_keyframe_track_get_value_size (track) &&
         (type == GRAPHENE_TYPE_QUATERNION) == (value_type == GTHREE_VALUE_TYPE_QUATERNION) &&
         (type == G_TYPE_BOOLEAN) == (value_type == GTHREE_VALUE_TYPE_BOOLEAN) &&
         (type == G_TYPE_STRING) == (value_type == GTHREE_VALUE_TYPE_STRING);
}

static void
get_object_property (GthreePropertyBindingPrivate *priv, float *buffer)
{
  GType type = G_PARAM_SPEC_VALUE_TYPE (priv->property);
  g_auto (GValue) value = G_VALUE_INIT;
  g_value_init (&value, type);
  g_object_get_property (priv->resolved_object, priv->property->name, &value);

  if (type == G_TYPE_FLOAT)
    buffer[0] = g_value_get_float (&value);
  else if (type == G_TYPE_DOUBLE)
    buffer[0] = g_value_get_double (&value);
  else if (type == G_TYPE_BOOLEAN)
    buffer[0] = g_value_get_boolean (&value);
  else
    {
      gconstpointer boxed = g_value_get_boxed (&value);
      priv->original_boxed_value_is_null = boxed == NULL;
      if (boxed == NULL)
        {
          for (int i = 0; i < gthree_property_binding_get_property_size (priv->property); i++)
            buffer[i] = 0;
          if (type == GRAPHENE_TYPE_QUATERNION)
            buffer[3] = 1;
        }
      else if (type == GRAPHENE_TYPE_VEC2)
        graphene_vec2_to_float (boxed, buffer);
      else if (type == GRAPHENE_TYPE_VEC3)
        graphene_vec3_to_float (boxed, buffer);
      else if (type == GRAPHENE_TYPE_VEC4)
        graphene_vec4_to_float (boxed, buffer);
      else
        {
          graphene_vec4_t vec;
          graphene_quaternion_to_vec4 (boxed, &vec);
          graphene_vec4_to_float (&vec, buffer);
        }
    }
}

static void
set_object_property (GthreePropertyBindingPrivate *priv, const float *buffer)
{
  GType type = G_PARAM_SPEC_VALUE_TYPE (priv->property);
  g_auto (GValue) value = G_VALUE_INIT;
  graphene_vec2_t vec2;
  graphene_vec3_t vec3;
  graphene_vec4_t vec4;
  graphene_quaternion_t quaternion;

  g_value_init (&value, type);
  if (type == G_TYPE_FLOAT)
    g_value_set_float (&value, buffer[0]);
  else if (type == G_TYPE_DOUBLE)
    g_value_set_double (&value, buffer[0]);
  else if (type == G_TYPE_BOOLEAN)
    g_value_set_boolean (&value, buffer[0] != 0);
  else if (type == GRAPHENE_TYPE_VEC2)
    g_value_set_static_boxed (&value, graphene_vec2_init_from_float (&vec2, buffer));
  else if (type == GRAPHENE_TYPE_VEC3)
    g_value_set_static_boxed (&value, graphene_vec3_init_from_float (&vec3, buffer));
  else if (type == GRAPHENE_TYPE_VEC4)
    g_value_set_static_boxed (&value, graphene_vec4_init_from_float (&vec4, buffer));
  else
    g_value_set_static_boxed (
        &value, graphene_quaternion_init (&quaternion, buffer[0], buffer[1], buffer[2], buffer[3]));

  g_param_value_validate (priv->property, &value);
  g_object_set_property (priv->resolved_object, priv->property->name, &value);
}

char *
gthree_property_binding_dup_string_value (GthreePropertyBinding *binding)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  char *string;
  g_object_get (priv->resolved_object, priv->property->name, &string, NULL);
  return string;
}

void
gthree_property_binding_set_string_value (GthreePropertyBinding *binding, const char *string)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  g_auto (GValue) value = G_VALUE_INIT;
  g_value_init (&value, G_TYPE_STRING);
  g_value_set_string (&value, string);
  g_param_value_validate (priv->property, &value);
  g_object_set_property (priv->resolved_object, priv->property->name, &value);
}

char *
ghtree_property_sanitize_name (const char *name)
{
  GString *s = g_string_new ("");

  while (*name)
    {
      char c = *name++;
      if (c != '[' && c != ']' && c != '.' && c != ':' && c != '/')
        g_string_append_c (s, c);
    }

  return g_string_free (s, FALSE);
}

GthreeObject *
gthree_property_binding_get_root (GthreePropertyBinding *binding)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  return priv->root;
}

const char *
gthree_property_binding_get_path (GthreePropertyBinding *binding)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  return priv->path;
}

void
ghtree_property_binding_get_value_vec3 (GthreePropertyBinding *binding,
                                        gpointer property,
                                        int property_index,
                                        float *buffer,
                                        int offset)
{
  const graphene_vec3_t *vec = property;

  switch (property_index)
    {
    case -1:
      buffer[offset + 0] = graphene_vec3_get_x (vec);
      buffer[offset + 1] = graphene_vec3_get_y (vec);
      buffer[offset + 2] = graphene_vec3_get_z (vec);
      break;
    case 0:
      buffer[offset] = graphene_vec3_get_x (vec);
      break;
    case 1:
      buffer[offset] = graphene_vec3_get_y (vec);
      break;
    case 2:
      buffer[offset] = graphene_vec3_get_z (vec);
      break;
    }
}

void
ghtree_property_binding_get_value_euler (GthreePropertyBinding *binding,
                                         gpointer property,
                                         int property_index,
                                         float *buffer,
                                         int offset)
{
  const graphene_euler_t *e = property;

  switch (property_index)
    {
    case -1:
      buffer[offset + 0] = graphene_euler_get_x (e);
      buffer[offset + 1] = graphene_euler_get_y (e);
      buffer[offset + 2] = graphene_euler_get_z (e);
      break;
    case 0:
      buffer[offset] = graphene_euler_get_x (e);
      break;
    case 1:
      buffer[offset] = graphene_euler_get_y (e);
      break;
    case 2:
      buffer[offset] = graphene_euler_get_z (e);
      break;
    }
}

void
ghtree_property_binding_get_value_quaternion (GthreePropertyBinding *binding,
                                              gpointer property,
                                              int property_index,
                                              float *buffer,
                                              int offset)
{
  const graphene_quaternion_t *q = property;
  graphene_vec4_t vec;

  graphene_quaternion_to_vec4 (q, &vec);

  switch (property_index)
    {
    case -1:
      buffer[offset + 0] = graphene_vec4_get_x (&vec);
      buffer[offset + 1] = graphene_vec4_get_y (&vec);
      buffer[offset + 2] = graphene_vec4_get_z (&vec);
      buffer[offset + 3] = graphene_vec4_get_w (&vec);
      break;
    case 0:
      buffer[offset] = graphene_vec4_get_x (&vec);
      break;
    case 1:
      buffer[offset] = graphene_vec4_get_y (&vec);
      break;
    case 2:
      buffer[offset] = graphene_vec4_get_z (&vec);
      break;
    case 3:
      buffer[offset] = graphene_vec4_get_w (&vec);
      break;
    }
}

void
ghtree_property_binding_get_value_floatarray (GthreePropertyBinding *binding,
                                              gpointer property,
                                              int property_index,
                                              float *buffer,
                                              int offset)
{
  const GArray *array = property;
  int i;

  if (property_index == -1)
    {
      for (i = 0; i < array->len; i++)
        buffer[offset + i] = g_array_index (array, float, i);
    }
  else
    buffer[offset] = g_array_index (array, float, property_index);
}

static void
ghtree_property_binding_set_value_point3d (GthreePropertyBinding *binding,
                                           float *buffer,
                                           int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  graphene_point3d_t point;

  if (priv->resolved_prop_index != -1)
    {
      float old[3];
      gpointer property = priv->get_property (priv->resolved_object);
      priv->get_value (binding, property, -1, old, 0);
      point.x = old[0];
      point.y = old[1];
      point.z = old[2];
    }

  switch (priv->resolved_prop_index)
    {
    case -1:
      point.x = buffer[offset + 0];
      point.y = buffer[offset + 1];
      point.z = buffer[offset + 2];
      break;
    case 0:
      point.x = buffer[offset + 0];
      break;
    case 1:
      point.y = buffer[offset + 0];
      break;
    case 2:
      point.z = buffer[offset + 0];
      break;
    }

  priv->set_property (priv->resolved_object, &point);
}

static void
ghtree_property_binding_set_value_euler (GthreePropertyBinding *binding, float *buffer, int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  float val[3];
  graphene_euler_t euler;

  if (priv->resolved_prop_index != -1)
    {
      gpointer property = priv->get_property (priv->resolved_object);
      priv->get_value (binding, property, -1, val, 0);
    }

  switch (priv->resolved_prop_index)
    {
    case -1:
      val[0] = buffer[offset + 0];
      val[1] = buffer[offset + 1];
      val[2] = buffer[offset + 2];
      break;
    case 0:
      val[0] = buffer[offset + 0];
      break;
    case 1:
      val[1] = buffer[offset + 0];
      break;
    case 2:
      val[2] = buffer[offset + 0];
      break;
    }

  graphene_euler_init (&euler, val[0], val[1], val[2]);
  priv->set_property (priv->resolved_object, &euler);
}

static void
ghtree_property_binding_set_value_quaternion (GthreePropertyBinding *binding,
                                              float *buffer,
                                              int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  float val[4];
  graphene_quaternion_t quaternion;

  if (priv->resolved_prop_index != -1)
    {
      gpointer property = priv->get_property (priv->resolved_object);
      priv->get_value (binding, property, -1, val, 0);
    }

  switch (priv->resolved_prop_index)
    {
    case -1:
      val[0] = buffer[offset + 0];
      val[1] = buffer[offset + 1];
      val[2] = buffer[offset + 2];
      val[3] = buffer[offset + 3];
      break;
    case 0:
      val[0] = buffer[offset + 0];
      break;
    case 1:
      val[1] = buffer[offset + 0];
      break;
    case 2:
      val[2] = buffer[offset + 0];
      break;
    case 3:
      val[3] = buffer[offset + 0];
      break;
    }

  graphene_quaternion_init (&quaternion, val[0], val[1], val[2], val[3]);
  priv->set_property (priv->resolved_object, &quaternion);
}

static void
ghtree_property_binding_set_value_floatarray (GthreePropertyBinding *binding,
                                              float *buffer,
                                              int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  GArray *array = priv->get_property (priv->resolved_object);
  g_autoptr(GArray) new_array = g_array_new (FALSE, FALSE, sizeof (float));
  int i;

  g_array_set_size (new_array, array->len);

  if (priv->resolved_prop_index != -1)
    {
      for (i = 0; i < array->len; i++)
        g_array_index (new_array, float, i) = g_array_index (array, float, i);

      g_array_index (new_array, float, priv->resolved_prop_index) = buffer[offset + 0];
    }
  else
    {
      for (i = 0; i < new_array->len; i++)
        g_array_index (new_array, float, i) = buffer[offset + i];
    }

  priv->set_property (priv->resolved_object, new_array);
}

static void
ghtree_property_binding_bind (GthreePropertyBinding *binding)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  GthreeObject *target_object = priv->node;
  GthreeParsedPath *parsed_path = priv->parsed_path;
  g_autoptr(GObject) resolved_object = NULL;
  GthreePropertyGetter get_property = NULL;
  GthreePropertyGetValue get_value = NULL;
  GthreePropertySetter set_property = NULL;
  GthreePropertySetValue set_value = NULL;
  int resolved_prop_index = -1;

  priv->bound = TRUE;
  if (!parsed_path)
    return;

  const char *object_name = parsed_path->object_name;
  const char *property_name = parsed_path->property_name;
  const char *property_index = parsed_path->property_index;

  if (target_object == NULL)
    {
      target_object = ghtree_property_binding_find_node (priv->root, priv->parsed_path->node_name);
      if (target_object == NULL)
        {
          if (parsed_path->node_name && g_uuid_string_is_valid (parsed_path->node_name))
            return;
          target_object = priv->root;
        }
      priv->node = g_object_ref (target_object);
    }

  if (target_object == NULL)
    {
      g_warning ("Trying to update node for track: %s but it wasn\'t found.", priv->path);
      return;
    }

  if (object_name)
    {
      // TODO: Animate materials and bones
      g_warning ("Non-supported object_name binding for property %s\n", property_name);
      return;
    }
  else
    {
      int max_index;

      if (strcmp (property_name, "position") == 0)
        {
          resolved_object = (GObject *) g_object_ref (target_object);
          max_index = 2;

          get_property = (GthreePropertyGetter) gthree_object_get_position;
          get_value = ghtree_property_binding_get_value_vec3;
          set_property = (GthreePropertySetter) gthree_object_set_position_point3d;
          set_value = ghtree_property_binding_set_value_point3d;
        }
      else if (strcmp (property_name, "scale") == 0)
        {
          max_index = 2;
          resolved_object = (GObject *) g_object_ref (target_object);

          get_property = (GthreePropertyGetter) gthree_object_get_scale;
          get_value = ghtree_property_binding_get_value_vec3;
          set_property = (GthreePropertySetter) gthree_object_set_scale_point3d;
          set_value = ghtree_property_binding_set_value_point3d;
        }
      else if (strcmp (property_name, "rotation") == 0)
        {
          resolved_object = (GObject *) g_object_ref (target_object);
          max_index = 2;

          get_property = (GthreePropertyGetter) gthree_object_get_rotation;
          get_value = ghtree_property_binding_get_value_euler;
          set_property = (GthreePropertySetter) gthree_object_set_rotation;
          set_value = ghtree_property_binding_set_value_euler;
        }
      else if (strcmp (property_name, "quaternion") == 0)
        {
          resolved_object = (GObject *) g_object_ref (target_object);
          max_index = 3;

          get_property = (GthreePropertyGetter) gthree_object_get_quaternion;
          get_value = ghtree_property_binding_get_value_quaternion;
          set_property = (GthreePropertySetter) gthree_object_set_quaternion;
          set_value = ghtree_property_binding_set_value_quaternion;
        }
      else if (strcmp (property_name, "morphTargetInfluences") == 0)
        {
          GthreeMesh *mesh;
          GArray *morph_targets;

          if (!GTHREE_IS_MESH (target_object))
            {
              g_warning ("morphTargetInfluences binding not supported for non-mesh type %s",
                         g_type_name_from_instance ((GTypeInstance *) target_object));
              return;
            }

          mesh = GTHREE_MESH (target_object);
          morph_targets = gthree_mesh_get_morph_targets (mesh);

          if (morph_targets == NULL)
            {
              g_warning ("morphTargetInfluences binding not supported with no morph targets");
              return;
            }

          resolved_object = (GObject *) g_object_ref (target_object);
          max_index = (int) morph_targets->len - 1;

          get_property = (GthreePropertyGetter) gthree_mesh_get_morph_targets;
          get_value = ghtree_property_binding_get_value_floatarray;
          set_property = (GthreePropertySetter) gthree_mesh_set_morph_targets;
          set_value = ghtree_property_binding_set_value_floatarray;
        }
      else
        {
          g_warning ("Non-supported binding for property %s\n", property_name);
          return;
        }

      if (property_index != NULL)
        {
          int index = atoi (property_index);
          if (index < 0 || index > max_index)
            {
              g_warning ("Non-supported obect_index for property %s\n", property_name);
              return;
            }
          resolved_prop_index = index;
        }
    }

  priv->resolved_object = g_steal_pointer (&resolved_object);
  priv->resolved_prop_index = resolved_prop_index;
  priv->get_property = get_property;
  priv->get_value = get_value;
  priv->set_property = set_property;
  priv->set_value = set_value;
  priv->bound_ok = TRUE;
}

static gboolean
gthree_property_binding_is_bound (GthreePropertyBinding *binding)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  if (!priv->bound)
    ghtree_property_binding_bind (binding);
  return priv->bound_ok;
}

void
ghtree_property_binding_get_value (GthreePropertyBinding *binding, float *buffer, int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);
  gpointer property;

  if (priv->property)
    get_object_property (priv, buffer + offset);
  else if (gthree_property_binding_is_bound (binding))
    {
      property = priv->get_property (priv->resolved_object);
      priv->get_value (binding, property, priv->resolved_prop_index, buffer, offset);
    }
}

void
ghtree_property_binding_set_value (GthreePropertyBinding *binding, float *buffer, int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  if (priv->property)
    set_object_property (priv, buffer + offset);
  else if (gthree_property_binding_is_bound (binding))
    priv->set_value (binding, buffer, offset);
}

void
gthree_property_binding_restore_value (GthreePropertyBinding *binding, float *buffer, int offset)
{
  GthreePropertyBindingPrivate *priv = gthree_property_binding_get_instance_private (binding);

  if (priv->original_boxed_value_is_null)
    {
      g_auto (GValue) value = G_VALUE_INIT;
      g_value_init (&value, G_PARAM_SPEC_VALUE_TYPE (priv->property));
      g_object_set_property (priv->resolved_object, priv->property->name, &value);
    }
  else
    ghtree_property_binding_set_value (binding, buffer, offset);
}

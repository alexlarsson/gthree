#include "resource-test-utils.h"

static void
attribute_detach_reattach (void)
{
  GthreeAttributeArray *array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 6);
  GthreeAttributeArray *replacement = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 5, 6);
  g_autoptr(GthreeAttribute) whole = gthree_attribute_new_with_array ("position", array, FALSE);
  g_autoptr(GthreeAttribute) view = gthree_attribute_new_with_array_interleaved ("normal", array, FALSE, 3, 3, 2);
  g_autoptr(GthreeAttribute) prefix = gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 0, 2);
  GthreeAttribute *attributes[] = { whole, view, prefix };

  for (guint i = 0; i < G_N_ELEMENTS (attributes); i++)
    {
      int count = gthree_attribute_get_count (attributes[i]);
      gthree_attribute_set_array (attributes[i], NULL);
      g_assert_null (gthree_attribute_get_array (attributes[i]));
      g_assert_cmpint (gthree_attribute_get_count (attributes[i]), ==, count);
      gthree_attribute_set_array (attributes[i], replacement);
      g_assert_true (gthree_attribute_get_array (attributes[i]) == replacement);
      g_assert_cmpint (gthree_attribute_get_count (attributes[i]), ==, i == 0 ? 5 : 2);
    }
  gthree_attribute_array_unref (array);
  gthree_attribute_array_unref (replacement);
}

static void
attribute_detach_realized (Fixture *fixture, gconstpointer data)
{
  GthreeAttributeArray *array;
  GthreeAttributeArray *replacement;
  g_autoptr(GthreeAttribute) attribute = NULL;
  g_autoptr(GthreeAttribute) shared = NULL;
  guint old_buffer, new_buffer;
  float actual[9];

  if (!fixture->renderer)
    return;

  array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 2, 3);
  replacement = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3);
  for (int i = 0; i < 9; i++)
    gthree_attribute_array_peek_float (replacement)[i] = i + 1;
  attribute = gthree_attribute_new_with_array ("position", array, FALSE);
  shared = gthree_attribute_new_with_array ("normal", array, FALSE);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_attribute_update (shared, fixture->renderer, GL_ARRAY_BUFFER);
  old_buffer = gthree_attribute_get_gl_buffer (shared, fixture->renderer);
  gthree_attribute_set_array (attribute, NULL);
  g_assert_false (gthree_resource_is_realized_for (GTHREE_RESOURCE (attribute), fixture->renderer));
  g_assert_true (glIsBuffer (old_buffer));
  gthree_attribute_set_array (attribute, replacement);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  new_buffer = gthree_attribute_get_gl_buffer (attribute, fixture->renderer);
  g_assert_cmpuint (new_buffer, !=, old_buffer);
  g_assert_cmpint (gthree_attribute_get_count (attribute), ==, 3);
  glBindBuffer (GL_ARRAY_BUFFER, new_buffer);
  glGetBufferSubData (GL_ARRAY_BUFFER, 0, sizeof actual, actual);
  for (int i = 0; i < 9; i++)
    g_assert_cmpfloat (actual[i], ==, i + 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_attribute_array_unref (array);
  gthree_attribute_array_unref (replacement);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/resource-lifetimes/attributes/detach-reattach", attribute_detach_reattach);
  g_test_add ("/resource-lifetimes/attributes/detach-realized", Fixture, NULL, setup, attribute_detach_realized, teardown);
  return g_test_run ();
}

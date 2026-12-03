#include <gtk/gtk.h>
#include "test-common.h"

int
main (int argc, char *argv[])
{
#ifdef USE_GTK4
  gtk_init ();
#else
  gtk_init (NULL, NULL);
#endif

  return test_main (argc, argv, TRUE);
}

#ifndef __GTHREE_BINDING_STATES_PRIVATE_H__
#define __GTHREE_BINDING_STATES_PRIVATE_H__

#include "gthreeglstateprivate.h"
#include "gthreegeometry.h"

typedef struct _GthreeBindingStates GthreeBindingStates;

GthreeBindingStates *gthree_binding_states_new (GthreeRenderer *renderer, GthreeGLState *state);
void gthree_binding_states_free (GthreeBindingStates *bindings);
void gthree_binding_states_reset (GthreeBindingStates *bindings);
void gthree_binding_states_setup (GthreeBindingStates *bindings,
                                  GthreeMaterial *material,
                                  GthreeProgram *program,
                                  GthreeGeometry *geometry,
                                  GthreeObject *object,
                                  gboolean wireframe,
                                  GthreeAttribute *index);

#endif

# Python / GTK 4 example

`example.py` uses PyGObject to render an animated scene with a vertex-colored
cube, a torus knot, and a sphere. Drag to orbit the camera, scroll to zoom, and
use the GTK controls to pause, toggle wireframe rendering, or change roughness.
All geometry is generated at runtime; no external assets are needed.

You need Python 3 with PyGObject (`import gi`), the GTK 4 and Graphene typelibs,
and Gthree built with shared libraries, GTK 4, and introspection enabled.
Rendering requires OpenGL 3.3 or OpenGL ES 3.0, as with the C examples.

From the repository root, build and run without installing Gthree:

```sh
meson setup build -Dgtk4=true -Dintrospection=true -Dshared_lib=true
meson compile -C build
GI_TYPELIB_PATH="$PWD/build/gthree${GI_TYPELIB_PATH:+:$GI_TYPELIB_PATH}" \
LD_LIBRARY_PATH="$PWD/build/gthree${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
python3 examples/example.py
```

For an existing build directory, use `meson configure build` with the same
options instead of `meson setup`. Adjust the two paths if using another build
directory. With Gthree installed in the system search paths, simply run
`python3 examples/example.py`.

The example imports the core scene API from `Gthree` 1.0 and the GTK 4 rendering
widget from `GthreeGtk4` 1.0. Both use the generated introspection bindings
directly, including Graphene vectors, geometry attributes, lights, materials,
object transforms, and the widget's signals; no custom Python binding is needed.

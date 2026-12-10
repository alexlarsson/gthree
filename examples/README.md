# Examples

Build with `meson compile -C build`, then run an example from the repository
root, such as `./build/examples/materials-gtk4`. Each C example has `-gtk3`
and `-gtk4` executables when those libraries are enabled. These are useful
starting points after the [application guide](https://alexlarsson.github.io/gthree/):

| Task | Source |
| --- | --- |
| Scene hierarchy, shared geometry and materials | [cubes.c](cubes.c) |
| Lit materials and surface properties | [materials.c](materials.c), [physical.c](physical.c) |
| Textures and environment lighting | [envmap.c](envmap.c), [cairo.c](cairo.c) |
| Loading a glTF/GLB file and playing its clips | [model.c](model.c) |
| Procedural tracks, skinning and morph targets | [testanimation.c](testanimation.c), [skinning.c](skinning.c), [morphtargets.c](morphtargets.c) |
| Pointer picking | [interactive.c](interactive.c) |
| Many copies of a mesh | [instancing.c](instancing.c), [instancing-morph.c](instancing-morph.c) |
| Animated dashed box, matcap shading and a shadow receiver | [dashed-lines.c](dashed-lines.c), adapted from [three.js dashed lines](https://threejs.org/examples/webgl_lines_dashed.html) |
| Thick lines, points and sprites | [wide-lines.c](wide-lines.c), [points.c](points.c), [sprites.c](sprites.c) |
| Shadows and clipping | [shadow.c](shadow.c), [clipping.c](clipping.c) |
| Several views or a rendered texture | [multi.c](multi.c), [rendertarget.c](rendertarget.c) |
| Dynamic reflections | [dynamic-cubemap.c](dynamic-cubemap.c) |
| Bloom, ambient occlusion, outlines and tone mapping | [effects.c](effects.c) |
| Custom GLSL and uniforms | [shader.c](shader.c) |

The C examples share window setup, asset loading and camera controls from
[utils.c](utils.c) and [orbitcontrols.c](orbitcontrols.c). Those helpers belong
to the examples, rather than the installed library. To inspect your own model,
pass an absolute path:
`./build/examples/model-gtk4 /home/me/models/model.glb`.

The model viewer's **Venice Sunset (HDR)** environment uses the 1K Radiance
panorama by Greg Zaal, also used in the three.js examples. Gthree includes it
under [CC0](https://polyhaven.com/license). [Source asset](https://polyhaven.com/a/venice_sunset)

## Python / GTK 4

[example.py](example.py) uses PyGObject to render an animated scene with a
vertex-colored cube, a torus knot, and a sphere. Drag to orbit the camera,
scroll to zoom, and use the GTK controls to pause, toggle wireframe rendering,
or change roughness.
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

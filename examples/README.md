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
| Primitive meshes, edge and wireframe lines, shape extrusion and spline tubes | [geometry.c](geometry.c) |
| Thick lines, points and sprites | [wide-lines.c](wide-lines.c), [points.c](points.c), [sprites.c](sprites.c) |
| Shadows and clipping | [shadow.c](shadow.c), [clipping.c](clipping.c) |
| Baked indirect lighting in Sponza | [lightprobes-sponza.c](lightprobes-sponza.c) |
| Several views or a rendered texture | [multi.c](multi.c), [rendertarget.c](rendertarget.c) |
| Dynamic reflections | [dynamic-cubemap.c](dynamic-cubemap.c) |
| Isometric marble racing with Bullet physics, HDR lighting and textured ceramic tiles | [marble.c](marble.c), [marble-course.c](marble-course.c) (GTK 4, requires Bullet) |
| Bloom, ambient occlusion, outlines and tone mapping | [effects.c](effects.c) |
| Custom GLSL and uniforms | [shader.c](shader.c) |

The C examples share window setup, asset loading and camera controls from
[utils.c](utils.c) and [orbitcontrols.c](orbitcontrols.c). Those helpers belong
to the examples, rather than the installed library. To inspect your own model,
pass an absolute path:
`./build/examples/model-gtk4 /home/me/models/model.glb`.

In the demos listed above (except Marble), press **F** to toggle the
frame-rate overlay in the top-right corner of the 3D view. If a control has
keyboard focus, click the 3D view first.

Select **Animated Morph Cube** and play **Square** to see two quantized morph
targets blend. The GLB packages Microsoft's 2017
[glTF-Quantized sample](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/AnimatedMorphCube/glTF-Quantized)
under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).

The model viewer's **Venice Sunset (HDR)** environment uses the 1K Radiance
panorama by Greg Zaal, also used in the three.js examples. Gthree includes it
under [CC0](https://polyhaven.com/license). [Source asset](https://polyhaven.com/a/venice_sunset)

## Sponza light probes

Run `./build/examples/lightprobes-sponza-gtk4 /path/to/Sponza/glTF/Sponza.gltf`
or use the GTK 3 executable. Use a local copy of the
[Khronos Sponza asset](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/Sponza)
with its textures and buffer alongside the glTF file.

Drag to look around, use **WASD** to move and **Q/E** to change height.
Switch **Indirect lighting** off and on to compare the baked light, and use
**Show probes** to see where the scene was sampled. Changes to the sun,
shadows, grid density, or bounce count start a new bake.
The default 10 × 7 × 7 grid places probes at cell centers and offsets lookups
along the surface normal, as in the three.js example.

## Marble

Run `./build/examples/marble-gtk4`. Choose a course with the number keys or **Left/Right**, start with **Space**,
steer with **WASD** or the arrow keys, and brake with **Shift**. On Jade Spillway,
carry speed onto the mint launch ramp for the upper shortcut. The lower lane catches
short jumps. Silver metal carries momentum, dark rubber scrubs speed, and amber
spring bumpers let you bank through turns. Watch the rival at the Foundry bridge.

Finish a course to save its fastest run, including fall penalties. **R** races it
again and **G** toggles the translucent ghost. Replays live under
`$XDG_DATA_HOME/marble` (normally `~/.local/share/marble`). Building with SDL2 enables
synthesized rolling and impact sounds.

### Editing courses

Each file in [marble-levels](marble-levels/) contains a course. Add its path to
[marble-levels.gresource.xml](marble-levels.gresource.xml) and rebuild. The game
lists courses in filename order and uses the filename to identify the ghost.

The `[course]` header gives the display name, timer in seconds and linear RGB
color. Under `[terrain]`, each ASCII row looks like `18:  r.S.r`. Spaces after
the colon are empty cells. The number sets the height at the **start** of the
row, and the surface slopes to the next row’s height. An optional second number
adds height per column, so `18 -0.3:.....` descends to the right. Tiles are
3.2 units wide. The optional `origin` sets the world origin in columns and
defaults to the middle of the map.

| Tiles | Meaning |
| --- | --- |
| `.` `v` `U` `\|` | Ceramic, downhill arrow, banked chute, bridge |
| `S` `C` `F` | Start, checkpoint, finish (one each). Lowercase `c` and `f` face across columns |
| `r` `B` `M` `T` | Edge rail, spring bank, metal, rubber |
| `O` `H` `X` `W` | Patrolling rival, intercepting rival, press, sweeper |
| `l` `<` | Recovery lane at the header’s `lower` height, plain or left arrow |

Optional `[decks]` rows overlay the terrain. Each starts with the zero-based
terrain row, entry height and exit height. Spaces after the colon locate a
banked launch lip (`^`), a landing with an exposed front (`/`), or its continuation
(`=`). See [Jade Spillway](marble-levels/01-jade-spillway.level) for a working jump.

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

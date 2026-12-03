# Gthree

Gthree is a C library for 3D scenes in GTK 3 and GTK 4 applications. It brings
three.js-style geometry, materials, lighting and animation to GObject, with
an OpenGL renderer and a GTK widget. The core library also works without GTK
when the application provides its own GL context.

Build and try an example:

```sh
meson setup build
meson compile -C build
./build/examples/cubes-gtk4
```

The build requires GLib/GObject, Graphene, GdkPixbuf, Cairo, json-glib,
libepoxy and the selected GTK libraries. Both GTK versions are enabled by
default; use `-Dgtk3=false` or `-Dgtk4=false` to disable one. Rendering requires
OpenGL 3.3 or OpenGL ES 3.0 or newer.

Run `meson compile -C build visual-test` to compare all reference scenes. The
reference renderer uses surfaceless EGL and works with both GTK build options
disabled. To capture a single scene, run
`build/tests/gthree-reference-renderer -o /tmp shadow-groups`.

Link GTK applications with `gthree-gtk3-1.0` or `gthree-gtk4-1.0` via pkg-config
and include [gthree/gthreearea.h](gthree/gthreearea.h). The core module is
`gthree-1.0`, with [gthree/gthree.h](gthree/gthree.h) as its public header.

The [application guide and API reference](https://alexlarsson.github.io/gthree/)
starts with a complete GTK application, then covers scenes,
materials and color, model loading and animation, rendering effects and
GL integration. Its source is in [docs/](docs/), starting at
[getting-started.xml](docs/getting-started.xml). Build the HTML manual with
`-Dgtk_doc=true`; open the generated index with:

```sh
xdg-open build/docs/html/index.html
```

See [examples/README.md](examples/README.md) for an example index and a
Python/PyGObject example. Gthree follows a subset of three.js; use this manual
for the supported C API.

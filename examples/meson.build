examples = [
  'cairo',
  'cubes',
  'dynamic-cubemap',
  'effects',
  'wide-lines',
  'dashed-lines',
  'lod',
  'envmap',
  'geometry',
  'gtklogo',
  'interactive',
  'materials',
  'model',
  'morphtargets',
  'multi',
  'normals',
  'performance',
  'points',
  'properties',
  'rendertarget',
  'deferred-lighting',
  'shader',
  'shadow',
  'skinning',
  'sprites',
  'testanimation',
  'clipping',
  'decals',
  'skeleton',
  'toon',
  'physical',
  'tokyo',
  'instancing',
  'instancing-morph',
  'batched-mesh',
  'lightprobes-sponza',
]

bullet_dep = dependency('bullet', required: false)
have_cpp = add_languages('cpp', required: false)

install_subdir('textures',
               install_dir : get_option('datadir') / 'gthree-examples',
               exclude_files: ['snowflake.png'])
install_subdir('models',
               install_dir : get_option('datadir') / 'gthree-examples')

example_resources = gnome.compile_resources('gthree-example-resources',
                                            'examples.gresource.xml',
                                            source_dir: [
                                                # List in order of preference
                                                meson.current_build_dir(),
                                                meson.current_source_dir(),
                                            ],
                                            c_name: 'gthree_example')
model_resources = gnome.compile_resources('gthree-model-resources',
                                         'model.gresource.xml',
                                         c_name: 'gthree_model')

libexample_sources = [
  'prop-editor.c',
  'utils.c',
  'orbitcontrols.c',
] + example_resources

example_c_args = ['-DGTHREE_EXAMPLES_SOURCE_DIR="@0@"'.format(meson.current_source_dir())]

if cc.get_argument_syntax() == 'msvc'
  example_c_args += '-D_USE_MATH_DEFINES'
endif

example_epoxy_dep = dependency('epoxy', required: false)

if get_option('gtk3')
  example_gtk3_c_args = example_c_args + [ '-DUSE_GTK3' ]

  libexample_gtk3 = static_library(
    'libexample-gtk3',
    libexample_sources,
    c_args: example_gtk3_c_args,
    dependencies: [
      libgthree_gtk3_dep, libm ],
    install: false,
  )

  libexample_gk3_dep = declare_dependency(
    link_whole: libexample_gtk3,
    dependencies: [
      libgthree_gtk3_dep, libm ],
  )

  foreach example : examples
    sources = [example + '.c']
    if example == 'model'
      sources += model_resources
    endif
    executable(
      '@0@-gtk3'.format(example),
      sources,
      c_args: example_gtk3_c_args,
      dependencies: [
        libexample_gk3_dep, example_epoxy_dep],
      install: false)
  endforeach
endif

if get_option('gtk4')
  example_gtk4_c_args = example_c_args + [ '-DUSE_GTK4' ]

  libexample_gtk4 = static_library(
    'libexample-gtk4',
    libexample_sources,
    c_args: example_gtk4_c_args,
    dependencies: [
      libgthree_gtk4_dep, libm ],
    install: false,
  )

  libexample_gk4_dep = declare_dependency(
    link_whole: libexample_gtk4,
    dependencies: [
      libgthree_gtk4_dep, libm ],
  )

  foreach example : examples
    sources = [example + '.c']
    if example == 'model'
      sources += model_resources
    endif
    executable(
      '@0@-gtk4'.format(example),
      sources,
      c_args: example_gtk4_c_args,
      dependencies: [
        libexample_gk4_dep, example_epoxy_dep],
      install: false)
  endforeach

  if bullet_dep.found() and have_cpp
    libphysics = static_library(
      'libphysics',
      'physics.cpp',
      dependencies: [bullet_dep],
      install: false,
    )

    marble_resources = gnome.compile_resources('gthree-marble-levels', 'marble-levels.gresource.xml',
                                                c_name: 'gthree_marble_levels')
    marble_audio_dep = dependency('sdl2', required: false)
    executable(
      'marble-gtk4',
      ['marble.c', 'marble-course.c', 'marble-audio.c', 'marble-replay.c', 'marble-level.c'] + model_resources + marble_resources,
      c_args: example_gtk4_c_args + (marble_audio_dep.found() ? ['-DHAVE_SDL2'] : []),
      link_with: libphysics,
      dependencies: [
        libexample_gk4_dep, example_epoxy_dep, bullet_dep, marble_audio_dep],
      install: false)
  endif
endif

subdir('compositor')

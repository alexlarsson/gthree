test_sources = [
  'test-common.c',
  'test-basic.c',
  'test-materials.c',
  'test-lights.c',
  'test-features.c',
  'test-pbr.c',
  'test-advanced.c',
]

test_c_args = ['-DSRCDIR="@0@"'.format(meson.current_source_dir())]

public_api_tests = executable('gthree-public-api-tests',
  'test-public-api.c',
  dependencies: [libgthree_dep],
  install: false,
)
test('public-api', public_api_tests, protocol: 'tap')

cpu_tests = executable('gthree-cpu-tests',
  'test-cpu.c',
  dependencies: [libgthree_dep, libm],
  install: false,
)
test('cpu', cpu_tests, protocol: 'tap')

loader_tests = executable('gthree-loader-tests',
  'test-loader.c',
  dependencies: [libgthree_dep, json_glib_dep],
  c_args: test_c_args,
  install: false,
)
test('loader', loader_tests, protocol: 'tap')

area_light_tests = executable('gthree-area-light-tests',
  'test-area-lights.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('area-lights-' + api, area_light_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

environment_rotation_tests = executable('gthree-environment-rotation-tests',
  'test-environment-rotation.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('environment-rotation-' + api, environment_rotation_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

light_probe_tests = executable('gthree-light-probe-tests',
  'test-light-probes.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('light-probes-' + api, light_probe_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

msaa_tests = executable('gthree-msaa-tests',
  'test-msaa.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('msaa-' + api, msaa_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

postprocessing_tests = executable('gthree-postprocessing-tests',
  'test-postprocessing.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('postprocessing-' + api, postprocessing_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

renderer_output_tests = executable('gthree-renderer-output-tests',
  'test-renderer-output.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('renderer-output-' + api, renderer_output_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

render_regression_tests = executable('gthree-render-regression-tests',
  'test-render-regressions.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('render-regressions-' + api, render_regression_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

context_error_tests = executable('gthree-context-error-tests',
  'test-context-errors.c',
  dependencies: [libgthree_dep, epoxy_dep],
  install: false,
)
test('context-error-gl', context_error_tests, protocol: 'tap', env: [
  'GTHREE_TEST_GL_API=gl', 'MESA_GL_VERSION_OVERRIDE=3.2FC',
])
test('context-error-gles', context_error_tests, protocol: 'tap', env: [
  'GTHREE_TEST_GL_API=gles', 'MESA_GLES_VERSION_OVERRIDE=2.0',
])

resource_tests = executable('gthree-resource-tests',
  'test-resources.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
test('resources', resource_tests, protocol: 'tap')

foreach suite : ['uniforms', 'resource-lifetimes', 'render-services', 'renderer-state', 'binding-states']
  regression_tests = executable('gthree-' + suite + '-tests',
    'test-' + suite + '.c',
    dependencies: [libgthree_dep, epoxy_dep, libm],
    c_args: ['-DGTHREE_COMPILATION'],
    install: false,
  )
  test(suite, regression_tests, protocol: 'tap')
endforeach

gl_api_tests = executable('gthree-gl-api-tests',
  'test-gl-api.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('gl-api-' + api, gl_api_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

test('gl-api-gl33', gl_api_tests, protocol: 'tap', env: [
  'GTHREE_TEST_GL_API=gl',
  'MESA_GL_VERSION_OVERRIDE=3.3FC',
  'MESA_GLSL_VERSION_OVERRIDE=330',
  'MESA_EXTENSION_OVERRIDE=-GL_ARB_ES2_compatibility',
])
test('gl-api-gles30', gl_api_tests, protocol: 'tap', env: [
  'GTHREE_TEST_GL_API=gles',
  'MESA_GLES_VERSION_OVERRIDE=3.0',
])

pmrem_tests = executable('gthree-pmrem-tests',
  'test-pmrem.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('pmrem-' + api, pmrem_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

test('visual-runner', find_program('python3'), args: files('test-visual-runner.py'))

resource_group_tests = executable('gthree-resource-group-tests',
  'test-resource-group.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('resource-group-' + api, resource_group_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

reference_renderer = executable('gthree-reference-renderer',
  test_sources, 'test-reference.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: test_c_args,
  install: false,
)

configure_file(
  input: 'run-tests.sh',
  output: 'run-tests.sh',
  copy: true,
)

run_target('visual-test',
  depends: reference_renderer,
  command: [find_program('bash'), meson.current_build_dir() / 'run-tests.sh',
            '--ref-dir', meson.current_source_dir() / 'reference'],
)

run_target('visual-test-update-ref',
  depends: reference_renderer,
  command: [find_program('bash'), meson.current_build_dir() / 'run-tests.sh', '--update-ref',
            '--ref-dir', meson.current_source_dir() / 'reference'],
)

run_target('visual-test-threejs',
  depends: reference_renderer,
  command: [find_program('bash'), meson.current_build_dir() / 'run-tests.sh',
            '--ref-dir', meson.current_source_dir() / 'reference-three.js'],
)

if get_option('gtk4')
  area_tests_gtk4 = executable('gthree-area-tests-gtk4',
    'test-area.c',
    dependencies: [libgthree_gtk4_dep, epoxy_dep, libm],
    c_args: ['-DGTHREE_COMPILATION', '-DUSE_GTK4'],
    install: false,
  )
  test('area-gtk4', area_tests_gtk4, protocol: 'tap')

  executable('gthree-visual-tests',
    test_sources, 'test-main.c', 'test-gtk.c',
    dependencies: [libgthree_dep, gtk4_dep, epoxy_dep, libm],
    link_with: [libgthree, libgthree_gtk4],
    c_args: test_c_args + ['-DUSE_GTK4'],
    install: false,
  )
endif

if get_option('gtk3')
  area_tests_gtk3 = executable('gthree-area-tests-gtk3',
    'test-area.c',
    dependencies: [libgthree_gtk3_dep, epoxy_dep, libm],
    c_args: ['-DGTHREE_COMPILATION', '-DUSE_GTK3'],
    install: false,
  )
  test('area-gtk3', area_tests_gtk3, protocol: 'tap')

  executable('gthree-visual-tests-gtk3',
    test_sources, 'test-main.c', 'test-gtk.c',
    dependencies: [libgthree_dep, gtk3_dep, epoxy_dep, libm],
    link_with: [libgthree, libgthree_gtk3],
    c_args: test_c_args + ['-DUSE_GTK3'],
    install: false,
  )
endif

run_target('check-installed-api',
  command: [find_program('python3'), files('check-installed-api.py'), meson.project_build_root()],
)

wide_line_tests = executable('gthree-wide-line-tests',
  'test-wide-lines.c',
  dependencies: [libgthree_dep, epoxy_dep, libm],
  c_args: ['-DGTHREE_COMPILATION'],
  install: false,
)
foreach api : ['gl', 'gles']
  test('wide-lines-' + api, wide_line_tests, protocol: 'tap',
    env: ['GTHREE_TEST_GL_API=' + api],
  )
endforeach

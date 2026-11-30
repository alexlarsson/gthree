#!/usr/bin/env python3
"""Compile consumers using a temporary installation, with no source-tree headers."""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def run(args, **kwargs):
    return subprocess.run(args, check=True, text=True, **kwargs)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build_dir', type=Path)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    source = Path(__file__).resolve().parent
    options = {v['name']: v['value'] for v in json.loads(
        run(['meson', 'introspect', '--buildoptions', str(build)], capture_output=True).stdout)}
    with tempfile.TemporaryDirectory(prefix='gthree-installed-api-') as tmp:
        stage = Path(tmp)
        run(['meson', 'install', '-C', str(build), '--no-rebuild', '--destdir', tmp],
            stdout=subprocess.DEVNULL)
        prefix = stage / options['prefix'].lstrip('/')
        def installed(option):
            value = Path(options[option])
            return stage / str(value).lstrip('/') if value.is_absolute() else prefix / value
        include = installed('includedir') / 'gthree-1.0' / 'gthree'
        assert (include / 'gthree.h').is_file()
        assert not list(include.glob('*private.h'))
        assert not (include / 'gthreeprogram.h').exists()
        env = os.environ.copy()
        env['PKG_CONFIG_PATH'] = os.pathsep.join([
            str(installed('libdir') / 'pkgconfig'), str(installed('datadir') / 'pkgconfig'),
            env.get('PKG_CONFIG_PATH', '')])
        flags = shlex.split(run(['pkg-config', '--define-prefix', '--cflags', '--libs', 'gthree-1.0'],
                                env=env, capture_output=True).stdout)
        compiler = shlex.split(env.get('CC', 'cc'))
        run(compiler + ['-Werror=incompatible-pointer-types', '-Werror=discarded-qualifiers', '-o', str(stage / 'public-api'),
                        str(source / 'test-public-api.c')] + flags, cwd=stage, env=env)
        env['LD_LIBRARY_PATH'] = str(installed('libdir')) + os.pathsep + env.get('LD_LIBRARY_PATH', '')
        run([str(stage / 'public-api')], cwd=stage, env=env)
        for version in [3, 4]:
            if options['gtk' + str(version)]:
                widget_source = stage / 'area-consumer.c'
                widget_source.write_text('#include <gthree/gthreearea.h>\n'
                                         'void sample(GthreeArea *area) {\n'
                                         '  const GError *error = gthree_area_get_render_error(area);\n'
                                         '  (void)error;\n}\n')
                widget_flags = shlex.split(run(['pkg-config', '--define-prefix', '--cflags', '--libs',
                    'gthree-gtk' + str(version) + '-1.0'], env=env, capture_output=True).stdout)
                run(compiler + ['-Werror=incompatible-pointer-types', '-Werror=discarded-qualifiers', '-c', str(widget_source)]
                    + widget_flags, cwd=stage, env=env)
        if options['introspection']:
            import xml.etree.ElementTree as ET
            root = ET.parse(installed('datadir') / 'gir-1.0' / 'Gthree-1.0.gir').getroot()
            ns = {'gi': 'http://www.gtk.org/introspection/core/1.0'}
            namespace = root.find('gi:namespace', ns)
            for name in ['Program', 'ProgramCache', 'ProgramParameters', 'ResourceRealizeData']:
                assert not any(v.get('name') == name for v in namespace)
        if options['vapi'] and options['introspection']:
            vapi = installed('datadir') / 'vala' / 'vapi'
            run(['valac', '-C', '--directory', tmp, '--vapidir', str(vapi), '--pkg', 'gthree-1.0',
                 str(source / 'api-consumer.vala')], cwd=stage, env=env)
            run(compiler + ['-Werror=incompatible-pointer-types', '-Werror=discarded-qualifiers', '-c', str(stage / 'api-consumer.c')]
                + flags, cwd=stage, env=env)
            for version in [3, 4]:
                if options['gtk' + str(version)]:
                    package = 'gthree-gtk' + str(version) + '-1.0'
                    run(['valac', '-C', '--directory', tmp, '--vapidir', str(vapi), '--pkg', package,
                         str(source / 'api-area-consumer.vala')], cwd=stage, env=env)
                    widget_flags = shlex.split(run(['pkg-config', '--define-prefix', '--cflags', '--libs',
                        package], env=env, capture_output=True).stdout)
                    run(compiler + ['-Werror=incompatible-pointer-types', '-Werror=discarded-qualifiers', '-c', str(stage / 'api-area-consumer.c')]
                        + widget_flags, cwd=stage, env=env)
    print('Installed C and binding consumers passed')


if __name__ == '__main__':
    main()

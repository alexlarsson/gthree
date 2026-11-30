import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipUnless(shutil.which('compare'), 'ImageMagick compare unavailable')
class VisualRunnerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.refs = self.root / 'refs'
        self.refs.mkdir()
        self.black = b'P6\n16 16\n255\n' + bytes(16 * 16 * 3)
        self.white = b'P6\n16 16\n255\n' + bytes([255]) * (16 * 16 * 3)
        (self.refs / 'one.png').write_bytes(self.black)
        self.source = self.root / 'source.png'
        self.source.write_bytes(self.black)
        self.binary = self.root / 'renderer'
        self.binary.write_text('''#!/usr/bin/env python3
import os, pathlib, shutil, sys
if '--list' in sys.argv:
    print('Available tests:\\n  one')
    sys.exit(0)
mode = os.environ['RUNNER_MODE']
if mode == 'failure': sys.exit(42)
if mode == 'missing': sys.exit(0)
if mode == 'diagnostics': print('Compile failure in fragment shader', file=sys.stderr)
output = pathlib.Path(sys.argv[sys.argv.index('--output-dir') + 1])
shutil.copyfile(os.environ['RUNNER_SOURCE'], output / 'one.png')
''')
        self.binary.chmod(0o755)

    def run_runner(self, mode='success', update=False, env=None, script=None, default_ref=False):
        command = ['bash', str(script or Path(__file__).with_name('run-tests.sh')),
                   '--test-bin', str(self.binary), '--output-dir', str(self.root / 'output')]
        if not default_ref:
            command.extend(['--ref-dir', str(self.refs)])
        if update:
            command.append('--update-ref')
        result = subprocess.run(command, capture_output=True, text=True,
                                env=dict(os.environ, RUNNER_MODE=mode,
                                         RUNNER_SOURCE=str(self.source), **(env or {})))
        return result

    def test_default_reference_paths(self):
        project = self.root / 'project'
        refs = project / 'tests' / 'reference'
        refs.mkdir(parents=True)
        (refs / 'one.png').write_bytes(self.black)
        for directory in [project / 'tests', project / 'build' / 'tests']:
            directory.mkdir(parents=True, exist_ok=True)
            script = directory / 'run-tests.sh'
            shutil.copyfile(Path(__file__).with_name('run-tests.sh'), script)
            self.assertEqual(self.run_runner(script=script, default_ref=True).returncode, 0)

    def test_matching_images(self):
        self.assertEqual(self.run_runner().returncode, 0)

    def test_different_images(self):
        self.source.write_bytes(self.white)
        self.assertNotEqual(self.run_runner().returncode, 0)

    def test_render_failure_cannot_reuse_old_output(self):
        self.assertEqual(self.run_runner().returncode, 0)
        self.assertNotEqual(self.run_runner('failure').returncode, 0)

    def test_missing_output(self):
        self.assertNotEqual(self.run_runner('missing').returncode, 0)

    def test_shader_diagnostics(self):
        self.assertNotEqual(self.run_runner('diagnostics').returncode, 0)

    def test_update_requires_successful_render(self):
        self.assertNotEqual(self.run_runner('failure', update=True).returncode, 0)
        self.assertEqual((self.refs / 'one.png').read_bytes(), self.black)

    def test_update_changed_reference(self):
        self.source.write_bytes(self.white)
        self.assertEqual(self.run_runner(update=True).returncode, 0)
        self.assertEqual((self.refs / 'one.png').read_bytes(), self.white)

    def test_comparison_error_does_not_update_reference(self):
        self.source.write_bytes(b'not an image')
        self.assertNotEqual(self.run_runner(update=True).returncode, 0)
        self.assertEqual((self.refs / 'one.png').read_bytes(), self.black)

    def test_missing_reference_fails_comparison(self):
        (self.refs / 'one.png').unlink()
        self.assertNotEqual(self.run_runner().returncode, 0)


if __name__ == '__main__':
    unittest.main()

#!/usr/bin/env python3
"""Build, test and install the native SDK, then build and test installed consumers."""
import argparse
import json
import os
import platform
import subprocess
import sys
import time
from pathlib import Path
from eco_package import build as package, verify
from eco_host import atomic_replace

ROOT = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('work', type=Path, help='new work directory outside the source tree')
    p.add_argument('--jobs', type=int, default=2)
    p.add_argument('--config', choices=['Release', 'Debug'], default='Release')
    args = p.parse_args()
    work = args.work.resolve()
    if not 1 <= args.jobs <= 64 or work == ROOT or ROOT in work.parents or work in ROOT.parents:
        p.error('invalid job count or work directory')
    work.mkdir(parents=True, exist_ok=False)
    build = work/'build';install = work/'install';consumer = work/'consumer'
    report = {'version': 1, 'platform': platform.platform(), 'architecture': platform.machine(),
              'config': args.config, 'steps': [], 'passed': False}
    def run(name, cmd, env=None):
        start = time.monotonic()
        log = work/(name+'.log')
        with log.open('wb') as out:
            result = subprocess.run([str(x) for x in cmd], cwd=ROOT, env=env, stdout=out, stderr=subprocess.STDOUT)
        report['steps'].append({'name': name, 'exit': result.returncode,
                                'seconds': time.monotonic()-start, 'log': log.name})
        if result.returncode:
            raise RuntimeError(f'{name} failed; see {log}')
    try:
        revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
        if subprocess.check_output(['git', 'status', '--porcelain', '--untracked-files=normal'], cwd=ROOT, text=True).strip():
            raise RuntimeError('a clean checkout is required')
        report['revision'] = revision
        run('configure', ['cmake', '-S', ROOT, '-B', build, '-DCMAKE_BUILD_TYPE='+args.config,
                          '-DBUILD_SHARED_LIBS=OFF', '-DBUILD_TESTING=ON', '-DECO_BUILD_NATIVE=ON',
                          '-DCMAKE_INSTALL_LIBDIR=lib', '-DECO_REQUIRE_PYTHON_TESTS=ON',
                          '-DPython3_EXECUTABLE='+sys.executable])
        run('build', ['cmake', '--build', build, '--config', args.config, '--parallel', args.jobs])
        run('ctest', ['ctest', '--test-dir', build, '-C', args.config, '--output-on-failure', '--timeout', '1200', '--no-tests=error'])
        run('install', ['cmake', '--install', build, '--config', args.config, '--prefix', install])
        run('consumer-configure', ['cmake', '-S', ROOT/'tests'/'installed', '-B', consumer,
                                  '-DCMAKE_BUILD_TYPE='+args.config, '-DCMAKE_PREFIX_PATH='+str(install)])
        run('consumer-build', ['cmake', '--build', consumer, '--config', args.config, '--parallel', args.jobs])
        env = dict(os.environ)
        for key, folder in [('PATH', 'bin'), ('LD_LIBRARY_PATH', 'lib'), ('DYLD_LIBRARY_PATH', 'lib')]:
            env[key] = str(install/folder)+os.pathsep+env.get(key, '')
        run('consumer-test', ['ctest', '--test-dir', consumer, '-C', args.config, '--output-on-failure', '--no-tests=error'], env)
        package(install, work/'Biota-development.zip', revision)
        verify(work/'Biota-development.zip')
        report['passed'] = True
        return 0
    except (RuntimeError, OSError, ValueError, subprocess.CalledProcessError) as exc:
        report['error'] = str(exc)
        print(exc, file=sys.stderr)
        return 1
    finally:
        atomic_replace(work/'report.json', (json.dumps(report, sort_keys=True, indent=2)+'\n').encode())


if __name__ == '__main__':
    sys.exit(main())

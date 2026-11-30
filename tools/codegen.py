"""Generate CoD3's mutually exclusive level overlays with ReXGlue."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tomllib
from script_fiber_codegen import patch_fibers

ROOT = Path(__file__).resolve().parents[1]


def registry(modules):
    lines = ['#include <rex/system/kernel_state.h>',
             'void RegisterRecompiledModules(rex::system::KernelState* kernel_state) {']
    for module in modules:
        guest = module['guest_path']
        name = Path(module['file_path']).stem
        lines.append('  kernel_state->RegisterRecompiledModule(' +
                     ', '.join(json.dumps(s) for s in (Path(guest).name, guest, 'cod3_' + name)) + ');')
    lines.append('}')
    return '\n'.join(lines) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rexglue', default=os.environ.get('REXGLUE', 'rexglue'))
    parser.add_argument('--level', action='append', help='Generate selected level(s); default: all 15')
    args = parser.parse_args()
    manifest = ROOT / 'cod3_manifest.toml'
    modules = tomllib.loads(manifest.read_text(encoding='utf-8'))['modules']
    names = [Path(m['file_path']).stem for m in modules]
    selected = args.level or names
    if set(selected) - set(names):
        parser.error('Unknown level: ' + ', '.join(sorted(set(selected) - set(names))))
    logs = ROOT / 'build' / 'codegen-logs'
    logs.mkdir(parents=True, exist_ok=True)
    # Every level uses 0x89000000. Analyze main + one overlay per invocation;
    # loading every overlay together in the SDK's analysis context overlaps.
    try:
        for level in selected:
            print('Generating default.xex + ' + level, flush=True)
            with (logs / (level + '.log')).open('w', encoding='utf-8') as log:
                subprocess.run([args.rexglue, '-f', 'codegen', str(manifest),
                                '--target', level], cwd=ROOT, stdout=log,
                               stderr=subprocess.STDOUT, check=True)
    finally:
        destination = ROOT / 'generated/default/module_registry.cpp'
        if destination.parent.exists():
            destination.write_text(registry(modules), encoding='utf-8')
    patch_fibers(ROOT / "generated", selected)
    print('Code generation finished. Logs: ' + str(logs), flush=True)


if __name__ == '__main__':
    main()

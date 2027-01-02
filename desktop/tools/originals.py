#!/usr/bin/env python3
"""Writes shared/originals.json: which files of Open Samples the desktop app downloads for the Sampler, so that it can make its recordings by itself.

    python3 desktop/tools/originals.py <clone of https://github.com/pumodi/open-samples>

The files are the same that docs/tools/samples.py makes the recordings of the Chrome version from. Run it again after that script, with the same clone."""
import hashlib, importlib.util, json, os, subprocess, sys

HERE = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
spec = importlib.util.spec_from_file_location('samples', os.path.join(HERE, 'docs', 'tools', 'samples.py'))
samples = importlib.util.module_from_spec(spec); spec.loader.exec_module(samples)

def main(root):
    commit = subprocess.run(['git', '-C', root, 'rev-parse', 'HEAD'], capture_output=True, text=True, check=True).stdout.strip()
    kits = {}
    for name, _, files, *_ in samples.SETS:
        kits[name] = []
        for path, key, layer in sorted(files(root), key=lambda j: j[1:]):
            with open(path, 'rb') as f: data = f.read()
            kits[name].append([key, layer, len(data), hashlib.sha256(data).hexdigest(), os.path.relpath(path, root).replace(os.sep, '/')])
        if not kits[name]: sys.exit(f'No recordings of {name} in {root}')
    with open(os.path.join(HERE, 'shared', 'originals.json'), 'w') as f:
        f.write('{\n  "about": "Made by desktop/tools/originals.py. For each recording of the Sampler its key, layer, size and SHA-256, and where it is in Open Samples.",\n')
        f.write(f'  "from": "https://raw.githubusercontent.com/pumodi/open-samples/{commit}/",\n  "kits": {{\n')
        f.write(',\n'.join(f'    "{k}": [\n      ' + ',\n      '.join(json.dumps(x) for x in v) + '\n    ]' for k, v in kits.items()) + '\n  }\n}\n')
    for k, v in kits.items(): print(f'{k}: {len(v)} files, {sum(x[2] for x in v) / 1e6:.1f} MB')

if __name__ == '__main__':
    if len(sys.argv) != 2: sys.exit(__doc__)
    main(sys.argv[1].rstrip('/'))

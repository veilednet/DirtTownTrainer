"""Makes the release zip, DirtTownTrainer_<version>.zip, on GitHub (.github/workflows/release.yml).

    python tools/release_zip.py --models DIR --out DIR     (run build.bat first)

The models of the shop's cut machines (override/) are the game's own, so they are not in this repo. They are taken,
byte for byte, out of the published release below, and only when that zip has exactly the hash written here.
"""
import argparse, hashlib, pathlib, sys, zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
MODELS_TAG = 'v1.7.3'
MODELS_ZIP = 'DirtTownTrainer_1.7.3.zip'
MODELS_SHA256 = '66a53d810808f96e5bf02e51274233b8d4b45fc28999692230ae97ba3be24b0e'
sys.path.insert(0, str(ROOT))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--models-tag', action='store_true')
    parser.add_argument('--models', type=pathlib.Path)
    parser.add_argument('--out', type=pathlib.Path, default=ROOT / 'dist')
    args = parser.parse_args()
    if args.models_tag: return print(MODELS_TAG)
    if not args.models: parser.error('--models is needed')
    source = args.models / MODELS_ZIP
    if hashlib.sha256(source.read_bytes()).hexdigest() != MODELS_SHA256: sys.exit(f'{source} is not the expected release')

    import package
    package.main()
    mod, prefix = ROOT / 'mod', 'mods/trainer/'
    names = ['dt_trainer.dll', 'README.txt', 'LICENSES.txt', 'mod.toml'] + ['assets/fonts/' + f.name for f in package.FONTS]
    files = {prefix + n: (mod / n).read_bytes() for n in names}
    if f'"{package.VERSION}"'.encode() not in files[prefix + 'mod.toml']: sys.exit('mod.toml has another version')
    if package.VERSION.encode() not in files[prefix + 'dt_trainer.dll']: sys.exit('the DLL has another version: run build.bat')
    if 'TRAINER_VERSION_NUMBERS ' + package.VERSION.replace('.', ',') + ',0' not in (ROOT / 'src/version.h').read_text():
        sys.exit('TRAINER_VERSION_NUMBERS in src/version.h is another version')
    with zipfile.ZipFile(source) as z:
        models = [n for n in z.namelist() if n.startswith(prefix + 'override/') and not n.endswith('/')]
        if not models: sys.exit('no models in ' + MODELS_ZIP)
        files.update((n, z.read(n)) for n in models)

    args.out.mkdir(parents=True, exist_ok=True)
    out = args.out / f'DirtTownTrainer_{package.VERSION}.zip'
    with zipfile.ZipFile(out, 'w') as z:
        for n in sorted(files): z.writestr(zipfile.ZipInfo(n), files[n], zipfile.ZIP_DEFLATED, 9)
    digest = hashlib.sha256(out.read_bytes()).hexdigest()
    (args.out / (out.name + '.sha256')).write_text(f'{digest}  {out.name}\n', newline='\n')
    print(out.name, len(files), 'files', out.stat().st_size, digest)


if __name__ == '__main__':
    main()

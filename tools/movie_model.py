"""Install only the checked Core ML filter. Never import code or game data from the ZIP."""
import hashlib
from pathlib import Path
import shutil
import tempfile
import urllib.request
import zipfile

NAME = 'FMV4x.mlmodelc'
RELEASE = 'https://github.com/DaniPoo999/FF6-Macos/releases/download/v0.6.66/FFVI-Builder-0.6.66-macOS-arm64.zip'
FILES = {
    "analytics/coremldata.bin": "e6b932929e325a1901d2a595f038cb614f4964b690af6457c4f36ca1e88991c4",
    "coremldata.bin": "1bf010614eb8e500c5b492495a4d27823bf922f34bdebbc3c2e41435a8316d07",
    "metadata.json": "dfb4f50aab1fd8d3c41c0a0fd4bd23820f2bbc904de729876cac88115824f332",
    "model.mil": "643c760ffc6e6d6f4df4e65fb7cf88c193790430c001182895998c39f4dfd59a",
    "weights/weight.bin": "f518b04ac26a87de6dc724c6748ebbe6e30b79e53757b7fe73da499b341ec8b5"
}


def verify(model):
    if model.is_symlink() or not model.is_dir():
        raise ValueError('Expected a compiled FMV4x.mlmodelc directory')
    seen = set()
    for path in model.rglob('*'):
        name = path.relative_to(model).as_posix()
        if path.is_symlink():
            raise ValueError('Unexpected link in movie model')
        if path.is_dir() and name in ('analytics', 'weights'):
            continue
        if (name not in FILES or not path.is_file() or path.stat().st_size > 1024 * 1024 or
                hashlib.sha256(path.read_bytes()).hexdigest() != FILES[name]):
            raise ValueError('Unexpected movie model file: ' + name)
        seen.add(name)
    if seen != FILES.keys():
        raise ValueError('Incomplete movie model')


def download(model):
    # Source builds can reuse the filter from a verified Builder instead.
    model.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=model.parent) as tmp:
        archive = Path(tmp) / 'Builder.zip'
        with urllib.request.urlopen(RELEASE, timeout=60) as response, archive.open('wb') as output:
            limit = 32 * 1024 * 1024
            while chunk := response.read(65536):
                limit -= len(chunk)
                if limit < 0:
                    raise ValueError('Oversized Builder archive')
                output.write(chunk)
        staged = Path(tmp) / NAME
        with zipfile.ZipFile(archive) as source:
            for name in FILES:
                item = source.getinfo('FFVI Builder.app/Contents/Resources/' + NAME + '/' + name)
                if item.file_size > 1024 * 1024:
                    raise ValueError('Oversized movie model file')
                dest = staged / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(source.read(item))
        verify(staged)
        staged.rename(model)


def package(model, resources):
    if not model.exists() and not model.is_symlink():
        default = Path(__file__).resolve().parents[1] / '.local' / NAME
        if model != default:
            raise ValueError('Missing FF6_MOVIE_MODEL directory')
        download(model)
    verify(model)
    dest = resources / NAME
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(model, dest)
    verify(dest)

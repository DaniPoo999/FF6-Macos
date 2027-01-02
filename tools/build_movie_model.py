"""Convert the original CT4F checkpoint for macOS. Regular builds reuse the verified filter."""
import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

CHECKPOINT = "5f254e5a17b11bfd557fb775fc8946cf2171c74d6d9681f7e13c2f7fbfcfd134"


def convert(source, output):
    data = source.read_bytes()
    if (struct.unpack_from("<4sIII", data) != (b"CT4F", 96, 7, 48) or
            hashlib.sha256(data).hexdigest() != CHECKPOINT):
        raise ValueError("Expected the pinned 48-channel best.ct4f checkpoint")

    import coremltools as ct
    from coremltools.converters.mil import Builder as mb
    from coremltools.converters.mil.mil import types
    import numpy as np

    # Suite stores each filter as HWIO followed immediately by its bias.
    params = np.frombuffer(data, dtype="<f4", offset=16)
    if not np.isfinite(params).all():
        raise ValueError("Invalid movie model parameters")
    layers = []
    channels = 48
    for features in (96, 96, 96, 96, 96, 96, 24):
        count = 9 * channels * features
        weights = params[:count].reshape(3, 3, channels, features).transpose(3, 2, 0, 1)
        layers.append((weights.copy(), params[count:count + features].copy()))
        params = params[count + features:]
        channels = features
    if params.size:
        raise ValueError("Unused model weights")

    @mb.program(input_specs=[mb.TensorSpec(shape=(1, 240, 320, 48), dtype=types.fp32)],
                opset_version=ct.target.macOS13)
    def graph(x):
        y = mb.transpose(x=x, perm=[0, 3, 1, 2])
        for i, (kernel, bias) in enumerate(layers):
            y = mb.conv(x=y, weight=kernel, bias=bias, pad_type="same")
            if i == 0:
                first = y
            elif i < 5:
                y = mb.relu(x=y)
            elif i == 5:
                y = mb.add(x=y, y=first)
        return mb.transpose(x=y, perm=[0, 2, 3, 1], name="result")

    model = ct.convert(graph, convert_to="mlprogram", minimum_deployment_target=ct.target.macOS13,
                       compute_precision=ct.precision.FLOAT16, skip_model_load=True)
    model.short_description = "Video Enhancement Suite CT4F 4x / " + CHECKPOINT
    output.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        package = Path(tmp) / (output.stem + ".mlpackage")
        model.save(str(package))
        subprocess.run(["xcrun", "coremlcompiler", "compile", package, tmp], check=True)
        compiled = Path(tmp) / output.name
        if not (compiled / "coremldata.bin").is_file():
            raise ValueError("Missing compiled movie model")
        if output.exists():
            shutil.rmtree(output)
        compiled.rename(output)


if __name__ == "__main__":
    convert(Path(sys.argv[1]), Path(sys.argv[2]))

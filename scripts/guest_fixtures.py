"""Prepare pinned multi-language plug-ins for host conformance comparisons."""
import argparse
import gzip
import hashlib
import os
from pathlib import Path
import platform
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile


FLAGS = subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0
ROOT = Path(__file__).resolve().parent.parent

RUST_PLUGINS = {
    "count_vowels.wasm": (
        "https://github.com/extism/plugins/releases/download/v1.1.1/count_vowels.wasm",
        "72dfe2c69d8e5ac50886b7961664af6cccbbdcabeb45ce48270db2242778ce25",
    ),
    "rust_greet.wasm": (
        "https://github.com/extism/plugins/releases/download/v1.1.1/greet.wasm",
        "928db8971e57a617b013d6a5fc8f1928280b35e5aef63308f490aae69d016b7c",
    ),
    "rust_reflect.wasm": (
        "https://github.com/extism/plugins/releases/download/v1.1.1/reflect.wasm",
        "d39f3faa2fd378d1218acf38d22674fe9f78c93fffa8b88a890b695fc515ab7e",
    ),
    "rust_http.wasm": (
        "https://github.com/extism/plugins/releases/download/v1.1.1/http.wasm",
        "430edb43f087fa55b6ae489097a2dac8c332953f3f5116c45307cdcae77e2879",
    ),
    "rust_read_write.wasm": (
        "https://github.com/extism/plugins/releases/download/v1.1.1/read_write.wasm",
        "26db1035e63caf1679aebf5377f38522d283a2c82008530523b178a159ca2757",
    ),
}

C_PDK_HEADER = (
    "https://raw.githubusercontent.com/extism/c-pdk/805e1b086b51657d3b391078ec353498ddd55fa4/extism-pdk.h",
    "8500ecad7a5e1405a8206e4585e42b96e7be80f2113fe73a6299f1008fc44c4a",
)

BINARYEN_VERSION = "version_126"
BINARYEN_ASSETS = {
    ("linux", "x86_64"): (
        f"https://github.com/WebAssembly/binaryen/releases/download/{BINARYEN_VERSION}/binaryen-{BINARYEN_VERSION}-x86_64-linux.tar.gz",
        "e487e0eac1f02a6739816c617270b033e5d3f8ca90439301fd0286460322fd76",
    ),
    ("darwin", "arm64"): (
        f"https://github.com/WebAssembly/binaryen/releases/download/{BINARYEN_VERSION}/binaryen-{BINARYEN_VERSION}-arm64-macos.tar.gz",
        "3f1e1379894944531501a8ccc6b59c57f0c7a00fc136dd933f8a6b0c53515a88",
    ),
    ("windows", "x86_64"): (
        f"https://github.com/WebAssembly/binaryen/releases/download/{BINARYEN_VERSION}/binaryen-{BINARYEN_VERSION}-x86_64-windows.tar.gz",
        "88dd0d0c5904042ae4c6585a5dc05ced908e9a6ecc248d9ff40497f3e6687c65",
    ),
}

EXTISM_JS_VERSION = "v1.7.0"
EXTISM_JS_ASSETS = {
    ("linux", "x86_64"): (
        f"https://github.com/extism/js-pdk/releases/download/{EXTISM_JS_VERSION}/extism-js-x86_64-linux-{EXTISM_JS_VERSION}.gz",
        "63b72da2f5e88655522dc21477de549f238a2f40546a69ce4e0fce7e78654035",
    ),
    ("darwin", "arm64"): (
        f"https://github.com/extism/js-pdk/releases/download/{EXTISM_JS_VERSION}/extism-js-aarch64-macos-{EXTISM_JS_VERSION}.gz",
        "12c01c2bb2240a6a05a4f8babe680c793c397d84e6a1497a7ca1312e78a475c3",
    ),
    ("windows", "x86_64"): (
        f"https://github.com/extism/js-pdk/releases/download/{EXTISM_JS_VERSION}/extism-js-x86_64-windows-{EXTISM_JS_VERSION}.gz",
        "409ac023f88f79d763fbf9dd5bb5d9b2fd595ac452e0822d49bf7d05bf6794be",
    ),
    ("windows", "arm64"): (
        f"https://github.com/extism/js-pdk/releases/download/{EXTISM_JS_VERSION}/extism-js-aarch64-windows-{EXTISM_JS_VERSION}.gz",
        "60ce28cb20d63aa27a4bec555e692891c0353b5db52684383a9891030e19006d",
    ),
}

EXTISM_PY_VERSION = "v0.1.5"
EXTISM_PY_ASSETS = {
    ("linux", "x86_64"): (
        f"https://github.com/extism/python-pdk/releases/download/{EXTISM_PY_VERSION}/extism-py-x86_64-linux-{EXTISM_PY_VERSION}.tar.gz",
        "24fa8a4a2f2fe25e3a95a4dc1dbd10a4c30e97697102fec45c59bfc743b2d9d4",
    ),
    ("darwin", "arm64"): (
        f"https://github.com/extism/python-pdk/releases/download/{EXTISM_PY_VERSION}/extism-py-aarch64-macos-{EXTISM_PY_VERSION}.tar.gz",
        "a05dcd25e9c942644e6bd7c36e5cc8b5808d8c7c8aee98604f29ad56d954a7ad",
    ),
}


def host_platform():
    if os.name == "nt":
        os_name = "windows"
    elif sys.platform == "darwin":
        os_name = "darwin"
    else:
        os_name = "linux"
    machine = platform.machine().lower()
    if machine in ("x86_64", "amd64"):
        arch = "x86_64"
    elif machine in ("arm64", "aarch64"):
        arch = "arm64"
    else:
        arch = machine
    return os_name, arch


def cache_dir():
    configured = os.environ.get("EXTISM_FIXTURE_CACHE")
    if configured:
        path = Path(configured)
    elif os.environ.get("RUNNER_TEMP"):
        path = Path(os.environ["RUNNER_TEMP"]) / "extism-fixture-cache"
    else:
        path = Path(tempfile.gettempdir()) / "extism-blood-sdk-fixtures"
    path.mkdir(parents=True, exist_ok=True)
    return path


def fetch_verified(url, digest, filename):
    cached = cache_dir() / f"{digest[:12]}-{filename}"
    if cached.exists() and hashlib.sha256(cached.read_bytes()).hexdigest() == digest:
        return cached
    data = subprocess.check_output(
        ["curl", "-fsSL", "--retry", "3", "--retry-all-errors", url], creationflags=FLAGS
    )
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f"SHA-256 mismatch for {url}")
    tmp = cached.with_suffix(f".{os.getpid()}.tmp")
    tmp.write_bytes(data)
    os.replace(tmp, cached)
    return cached


def download(path, url, digest):
    cached = fetch_verified(url, digest, path.name)
    shutil.copyfile(cached, path)


def safe_extract(archive_path, dest):
    with tarfile.open(archive_path, "r:gz") as tar:
        if sys.version_info >= (3, 12):
            tar.extractall(dest, filter="data")
        else:
            tar.extractall(dest)


def make_executable(path):
    if os.name != "nt":
        path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


def ensure_binaryen(work):
    os_name, arch = host_platform()
    key = (os_name, "x86_64" if os_name == "windows" else arch)
    asset = BINARYEN_ASSETS.get(key)
    if not asset:
        return None
    url, digest = asset
    archive = fetch_verified(url, digest, f"binaryen-{BINARYEN_VERSION}-{key[1]}-{key[0]}.tar.gz")
    dest = work / "tools" / "binaryen"
    dest.mkdir(parents=True, exist_ok=True)
    safe_extract(archive, dest)
    bin_dir = dest / f"binaryen-{BINARYEN_VERSION}" / "bin"
    if not bin_dir.is_dir():
        raise SystemExit(f"binaryen bin directory not found in {dest}")
    return bin_dir


def compile_c(work, source_name, out_name):
    source = Path(__file__).resolve().with_name(source_name)
    obj = work / f"{out_name}.o"
    subprocess.run(
        [
            os.environ.get("BLOOD_CC", "clang"),
            "--target=wasm32-unknown-unknown",
            "-ffreestanding",
            "-O2",
            "-I",
            str(work),
            "-c",
            str(source),
            "-o",
            str(obj),
        ],
        check=True,
        creationflags=FLAGS,
    )
    subprocess.run(
        [os.environ.get("BLOOD_WASM_LD", "wasm-ld"), "--no-entry", str(obj), "-o", str(work / out_name)],
        check=True,
        creationflags=FLAGS,
    )


def build_go(work):
    go_bin = shutil.which("go")
    if not go_bin:
        if os.environ.get("CI"):
            raise SystemExit("go is missing in CI")
        print("skipped: go guest (go is missing)", file=sys.stderr)
        return
    go_dir = ROOT / "scripts" / "guests" / "go"
    env = os.environ.copy()
    env["GOOS"] = "wasip1"
    env["GOARCH"] = "wasm"
    subprocess.run(
        [go_bin, "build", "-buildmode=c-shared", "-o", str(work / "go_guest.wasm"), "."],
        cwd=go_dir,
        env=env,
        check=True,
        creationflags=FLAGS,
    )
    subprocess.run(
        [go_bin, "build", "-buildmode=c-shared", "-o", str(work / "go_host_guest.wasm"), "./host"],
        cwd=go_dir,
        env=env,
        check=True,
        creationflags=FLAGS,
    )


def build_assemblyscript(work):
    node_bin = shutil.which("node")
    npm_bin = shutil.which("npm")
    if not node_bin or not npm_bin:
        if os.environ.get("CI"):
            raise SystemExit("node or npm is missing in CI")
        print("skipped: AssemblyScript guest (node or npm is missing)", file=sys.stderr)
        return
    src_dir = ROOT / "scripts" / "guests" / "assemblyscript"
    as_dir = work / "as-build"
    as_dir.mkdir(parents=True, exist_ok=True)
    for name in ("package.json", "package-lock.json", "index.ts"):
        shutil.copyfile(src_dir / name, as_dir / name)
    subprocess.run(
        [npm_bin, "ci", "--ignore-scripts", "--no-audit", "--no-fund"],
        cwd=as_dir,
        check=True,
        stdout=subprocess.DEVNULL,
        creationflags=FLAGS,
    )
    asc = as_dir / "node_modules" / "assemblyscript" / "bin" / "asc.js"
    subprocess.run(
        [
            node_bin,
            str(asc),
            "index.ts",
            "--outFile",
            str(work / "as_guest.wasm"),
            "--use",
            "abort=index/myAbort",
            "--optimize",
        ],
        cwd=as_dir,
        check=True,
        creationflags=FLAGS,
    )


def build_js(work, binaryen_bin):
    key = host_platform()
    asset = EXTISM_JS_ASSETS.get(key)
    if not asset or not binaryen_bin:
        if os.environ.get("CI"):
            raise SystemExit(f"extism-js asset not configured for {key}")
        print(f"skipped: JavaScript guest (no pinned extism-js for {key})", file=sys.stderr)
        return
    url, digest = asset
    gz_path = fetch_verified(url, digest, f"extism-js-{key[1]}-{key[0]}-{EXTISM_JS_VERSION}.gz")
    exe_name = "extism-js.exe" if os.name == "nt" else "extism-js"
    extism_js = work / "tools" / exe_name
    extism_js.parent.mkdir(parents=True, exist_ok=True)
    with gzip.open(gz_path, "rb") as src, open(extism_js, "wb") as dst:
        shutil.copyfileobj(src, dst)
    make_executable(extism_js)

    env = os.environ.copy()
    env["PATH"] = str(binaryen_bin) + os.pathsep + env.get("PATH", "")
    js_dir = ROOT / "scripts" / "guests" / "js"
    subprocess.run(
        [str(extism_js), str(js_dir / "plugin.js"), "-i", str(js_dir / "plugin.d.ts"), "-o", str(work / "js_guest.wasm")],
        env=env,
        check=True,
        creationflags=FLAGS,
    )
    subprocess.run(
        [str(extism_js), str(js_dir / "host.js"), "-i", str(js_dir / "host.d.ts"), "-o", str(work / "js_host_guest.wasm")],
        env=env,
        check=True,
        creationflags=FLAGS,
    )


def build_python(work, binaryen_bin):
    key = host_platform()
    asset = EXTISM_PY_ASSETS.get(key)
    if not asset or not binaryen_bin:
        if key[0] == "windows":
            print("skipped: Python guest (extism/python-pdk v0.1.5 ships Linux and macOS compilers only)", file=sys.stderr)
            return
        if os.environ.get("CI"):
            raise SystemExit(f"extism-py asset not configured for {key}")
        print(f"skipped: Python guest (no pinned extism-py for {key})", file=sys.stderr)
        return
    url, digest = asset
    archive = fetch_verified(url, digest, f"extism-py-{key[1]}-{key[0]}-{EXTISM_PY_VERSION}.tar.gz")
    py_tool_dir = work / "tools" / "extism-py"
    py_tool_dir.mkdir(parents=True, exist_ok=True)
    safe_extract(archive, py_tool_dir)
    extism_py = py_tool_dir / "extism-py" / "bin" / "extism-py"
    deps_dir = py_tool_dir / "extism-py" / "share" / "extism-py"
    make_executable(extism_py)

    env = os.environ.copy()
    env["PATH"] = str(binaryen_bin) + os.pathsep + env.get("PATH", "")
    env["EXTISM_PYTHON_WASI_DEPS_DIR"] = str(deps_dir)
    py_src = ROOT / "scripts" / "guests" / "python" / "plugin.py"
    subprocess.run(
        [str(extism_py), str(py_src), "-o", str(work / "py_guest.wasm")],
        env=env,
        check=True,
        creationflags=FLAGS,
    )


def prepare(work, rust_only):
    work.mkdir(parents=True, exist_ok=True)
    url, digest = RUST_PLUGINS["count_vowels.wasm"]
    download(work / "count_vowels.wasm", url, digest)
    if rust_only:
        return

    for name, (plugin_url, plugin_digest) in RUST_PLUGINS.items():
        if name == "count_vowels.wasm":
            continue
        download(work / name, plugin_url, plugin_digest)

    # The C PDK v1.1.0 is a single header. Use the same LLVM tools as Blood.
    download(work / "extism-pdk.h", C_PDK_HEADER[0], C_PDK_HEADER[1])
    compile_c(work, "c_guest.c", "c_guest.wasm")
    compile_c(work, "c_host_guest.c", "c_host_guest.wasm")

    # Haskell reactor initialization fixture (in Wasm text format).
    shutil.copyfile(ROOT / "scripts" / "guests" / "haskell" / "reactor.wat", work / "haskell_reactor.wasm")

    binaryen_bin = ensure_binaryen(work)
    build_go(work)
    build_assemblyscript(work)
    build_js(work, binaryen_bin)
    build_python(work, binaryen_bin)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--rust-only", action="store_true")
    args = parser.parse_args()
    prepare(args.directory, args.rust_only)

"""Prepare a local, installable libpq provider from an official EDB ZIP.

This is a maintainer packaging tool, never an installation hook. It does not
install/start a server. The archive is supplied explicitly and its SHA256 is
recorded along with the upstream HTTPS origin. Unknown sources are not fetched.
"""

import argparse
import hashlib
import json
from pathlib import Path
import zipfile

parser = argparse.ArgumentParser()
parser.add_argument("archive", type=Path)
parser.add_argument("--registry", type=Path, required=True)
parser.add_argument("--server", type=Path, required=True)
parser.add_argument("--source", required=True)
parser.add_argument(
    "--crt-directory",
    type=Path,
    help="Directory with Microsoft's redistributable vcruntime140.dll",
)
args = parser.parse_args()
if not args.source.startswith("https://get.enterprisedb.com/postgresql/"):
    raise SystemExit("Expected official EDB HTTPS archive provenance")
registry = args.registry.resolve()
server = args.server.resolve()
archive = args.archive.resolve()
registry.mkdir(parents=True, exist_ok=True)
(registry / "archives").mkdir(exist_ok=True)
server.mkdir(parents=True, exist_ok=True)
metadata = dict(
    name="postgresql",
    version="1.0.0",
    type="driver",
    integratesWith="database",
    description="PostgreSQL via libpq: parametros, SQL e transacoes reais.",
    author="JLScript; libpq: PostgreSQL Global Development Group",
    license="PostgreSQL",
    jlsVersion=">=3.2.0 <4.0.0",
    platforms=["windows"],
    architectures=["x64"],
    dependencies={},
    provides=[dict(id="database:postgresql", kind="libpq", entry="native/libpq.dll")],
)
target = registry / "archives/postgresql-1.0.0-windows-x64.zip"
client_dlls = {
    "libpq.dll",
    "libintl-9.dll",
    "libiconv-2.dll",
    "libwinpthread-1.dll",
    "libssl-3-x64.dll",
    "libcrypto-3-x64.dll",
}
with zipfile.ZipFile(archive) as upstream, zipfile.ZipFile(
    target, "w", zipfile.ZIP_DEFLATED
) as package:
    selected = 0
    package.writestr("jls-package.json", json.dumps(metadata, ensure_ascii=False))
    for member in upstream.infolist():
        parts = Path(member.filename).parts
        if ".." in parts or member.filename.startswith(("/", "\\")):
            raise SystemExit("Unsafe path in upstream archive")
        if member.is_dir():
            continue
        path = member.filename
        is_dll = path.startswith("pgsql/bin/") and path.lower().endswith(".dll")
        is_tool = path in [
            "pgsql/bin/initdb.exe",
            "pgsql/bin/pg_ctl.exe",
            "pgsql/bin/postgres.exe",
            "pgsql/bin/psql.exe",
        ]
        is_server_file = path.startswith("pgsql/share/") or (
            path.startswith("pgsql/lib/") and path.lower().endswith(".dll")
        )
        if is_dll or is_tool or is_server_file:
            data = upstream.read(member)  # ZIP CRC is checked while reading.
            destination = server / path
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(data)
            selected += 1
            if is_dll and Path(path).name.lower() in client_dlls:
                package.writestr("native/" + Path(path).name, data)
    if not selected or not (server / "pgsql/bin/libpq.dll").exists():
        raise SystemExit("Official archive has no required PostgreSQL files")
    # Upstream license text is required before distribution.
    licenses = [
        m
        for m in upstream.infolist()
        if m.filename.startswith("pgsql/")
        and (m.filename.endswith("/COPYRIGHT") or m.filename.endswith("/LICENSE"))
        and "pgAdmin" not in m.filename
    ]
    for number, member in enumerate(licenses):
        package.writestr(
            f"licenses/{number}-{Path(member.filename).name}", upstream.read(member)
        )
    package.writestr(
        "provenance.json",
        json.dumps(
            dict(
                source=args.source,
                archiveSha256=hashlib.sha256(archive.read_bytes()).hexdigest(),
            )
        ),
    )
    if not args.crt_directory:
        provenance = []
        for name in ["vcruntime140.dll", "vcruntime140_1.dll"]:
            member = "pgsql/pgAdmin 4/python/" + name
            if member in upstream.namelist():
                data = upstream.read(member)
                package.writestr("native/" + name, data)
                (server / "pgsql/bin" / name).write_bytes(data)
                provenance.append(
                    dict(
                        name=name,
                        sha256=hashlib.sha256(data).hexdigest(),
                        source=args.source + "#" + member,
                    )
                )
        package.writestr("crt-provenance.json", json.dumps(provenance))
    if args.crt_directory:
        crt = args.crt_directory.resolve()
        required = crt / "vcruntime140.dll"
        if not required.is_file():
            raise SystemExit("vcruntime140.dll is required in --crt-directory")
        provenance = []
        for name in ["vcruntime140.dll", "vcruntime140_1.dll"]:
            file = crt / name
            if file.is_file():
                data = file.read_bytes()
                package.writestr("native/" + name, data)
                (server / "pgsql/bin" / name).write_bytes(data)
                provenance.append(
                    dict(
                        name=name,
                        sha256=hashlib.sha256(data).hexdigest(),
                        source=str(file),
                    )
                )
        package.writestr("crt-provenance.json", json.dumps(provenance))
dist = dict(
    url="archives/" + target.name,
    sha256=hashlib.sha256(target.read_bytes()).hexdigest(),
    size=target.stat().st_size,
)
index = registry / "index.json"
catalog = (
    json.loads(index.read_text(encoding="utf8"))
    if index.exists()
    else dict(schemaVersion=1, packages=[])
)
catalog["packages"] = [p for p in catalog["packages"] if p["name"] != "postgresql"] + [
    metadata | dict(dist=dist)
]
index.write_text(
    json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf8"
)
print(
    f"Prepared {target}; SHA256 {dist['sha256']}; bytes {dist['size']}; server files {selected}"
)

#!/usr/bin/env python3
"""Package and verify the public device diagnostics app."""

import argparse
import os
import plistlib
import struct
import tempfile
import zipfile
from pathlib import Path

APP = "PES2018-iOS"
BUNDLE = f"{APP}.app"
VERSION = Path(__file__).with_name("VERSION").read_text(encoding="ascii").strip()
IPA = f"{APP}-{VERSION}-unsigned.ipa"
REQUIRED = {APP, "Info.plist", "LICENSE", "triangle.vert.spv", "triangle.frag.spv"}
ALLOWED = REQUIRED | {"PkgInfo"}
MINIMUM_IOS = 16 << 16
DYLIB_COMMANDS = {0xC, 0x20, 0x80000018, 0x8000001F, 0x80000023}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def check_macho(data):
    require(len(data) >= 32, "Cabecera Mach-O truncada")
    magic, cpu, subtype, filetype, count, total, _, _ = struct.unpack_from("<8I", data)
    require(magic == 0xFEEDFACF and cpu == 0x0100000C and subtype & 0xFFFFFF == 0 and filetype == 2,
            "Se esperaba un ejecutable Mach-O arm64")
    limit = 32 + total
    require(limit <= len(data) and count <= total // 8, "Comandos de carga truncados")
    pos = 32
    platforms = []
    for _ in range(count):
        require(pos + 8 <= limit, "Comando de carga truncado")
        command, size = struct.unpack_from("<2I", data, pos)
        require(size >= 8 and size % 8 == 0 and pos + size <= limit, "Tamaño de comando de carga inválido")
        if command == 0x32:  # LC_BUILD_VERSION
            require(size >= 24, "LC_BUILD_VERSION truncado")
            platform, minimum = struct.unpack_from("<2I", data, pos + 8)
            platforms.append((platform, minimum))
        elif command in DYLIB_COMMANDS:
            require(size >= 24, "Dependencia Mach-O truncada")
            offset, = struct.unpack_from("<I", data, pos + 8)
            require(24 <= offset < size, "Ruta de dependencia inválida")
            name, sep, _ = data[pos + offset:pos + size].partition(b"\0")
            require(sep and name.startswith((b"/System/Library/", b"/usr/lib/")),
                    f"Dependencia dinámica externa: {name!r}")
            print(f"  {name.decode('ascii')}")
        pos += size
    require(pos == limit and platforms == [(2, MINIMUM_IOS)], "Deployment target distinto de iPhoneOS 16.0")


def validate(ipa_path):
    with zipfile.ZipFile(ipa_path) as archive:
        require(archive.testzip() is None, "Fallo de CRC en el IPA")
        prefix = f"Payload/{BUNDLE}/"
        names = archive.namelist()
        require(all(name.startswith(prefix) for name in names), "Estructura Payload inesperada")
        files = {name.removeprefix(prefix) for name in names}
        require(len(names) == len(files) and REQUIRED <= files <= ALLOWED, "Contenido inesperado del bundle")
        for name in files:
            with archive.open(prefix + name) as stream:
                require(stream.read(4) != b"\x7fELF", "El IPA contiene ELF")
        plist = plistlib.loads(archive.read(prefix + "Info.plist"))
        require(plist.get("CFBundleExecutable") == APP and plist.get("CFBundlePackageType") == "APPL",
                "Info.plist no describe la app")
        require(plist.get("CFBundleIdentifier") == "io.github.mateo34x.pes2018ios" and
                plist.get("CFBundleShortVersionString") == VERSION.split("-", 1)[0] and
                plist.get("PESPortVersion") == VERSION and
                plist.get("MinimumOSVersion") in {"16.0", "16.0.0"}, "Identidad, versión o versión mínima inesperada")
        require(archive.getinfo(prefix + APP).external_attr >> 16 & 0o111, "El ejecutable no tiene permisos de ejecución")
        for shader in ("triangle.vert.spv", "triangle.frag.spv"):
            require(archive.read(prefix + shader).startswith(b"\x03\x02\x23\x07"), f"SPIR-V inválido: {shader}")
        check_macho(archive.read(prefix + APP))


def package(bundle, output):
    entries = {entry.name: entry for entry in bundle.iterdir()}
    require(REQUIRED <= entries.keys(), "Faltan archivos de la app iPhoneOS")
    require(all(name in ALLOWED for name in entries), "La app contiene recursos no autorizados para el prototipo público")
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as scratch:
        pending = Path(scratch) / IPA
        with zipfile.ZipFile(pending, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for name in sorted(entries):
                source = entries[name]
                require(source.is_file() and not source.is_symlink(), "El bundle contiene un enlace o directorio")
                archive.write(source, f"Payload/{BUNDLE}/{name}")
        validate(pending)
        os.replace(pending, output / IPA)
    print(output / IPA)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bundle", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        package(args.bundle, args.output)
    except (OSError, ValueError, zipfile.BadZipFile, plistlib.InvalidFileException) as error:
        parser.exit(1, f"IPA inválido: {error}\n")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Verify a locally trusted, private SHA-256 manifest without copying any inputs."""

import argparse
import hashlib
import hmac
import json
import os
import re
import stat
from pathlib import Path

CHECKOUT = Path(__file__).resolve().parents[1]


def verify(directory, profile, *, xex_only=False):
    root = directory.resolve(strict=True)
    manifest = profile.resolve(strict=True)
    if not root.is_dir() or root.is_relative_to(CHECKOUT) or manifest.is_relative_to(CHECKOUT):
        raise ValueError("Usa una carpeta y un manifiesto fuera del repositorio.")
    entries = json.loads(manifest.read_text(encoding="utf-8"))
    if not isinstance(entries, dict) or "default.xex" not in entries:
        raise ValueError("El manifiesto debe incluir default.xex.")
    if xex_only and entries.keys() != {"default.xex"}:
        raise ValueError("Con --xex-only, el manifiesto debe contener solo default.xex.")
    if not xex_only and not any(Path(name).suffix.lower() == ".cpk" for name in entries):
        raise ValueError("El manifiesto debe enumerar los CPK de la copia local.")
    for name, expected in entries.items():
        relative = Path(name)
        if (relative.is_absolute() or ".." in relative.parts or
                (name != "default.xex" and relative.suffix.lower() != ".cpk") or
                not isinstance(expected, str) or not re.fullmatch(r"[0-9a-fA-F]{64}", expected)):
            raise ValueError("Entrada de manifiesto inválida.")
        path = root / relative
        if path.resolve(strict=True) != path:
            raise ValueError("El manifiesto no puede seguir enlaces simbólicos.")
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        with os.fdopen(fd, "rb") as stream:
            info = os.fstat(stream.fileno())
            if not stat.S_ISREG(info.st_mode):
                raise ValueError("El manifiesto debe referirse a archivos regulares.")
            if name == "default.xex":
                if info.st_size != 31674368 or stream.read(4) != b"XEX2":
                    raise ValueError("Tamaño o cabecera XEX2 distintos del perfil preliminar.")
            elif stream.read(4) != b"CPK ":
                raise ValueError("Un archivo CPK tiene una cabecera inesperada.")
            stream.seek(0)
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
            after = os.fstat(stream.fileno())
            if (info.st_size, info.st_mtime_ns, info.st_ctime_ns) != (after.st_size, after.st_mtime_ns, after.st_ctime_ns):
                raise ValueError("El archivo cambió mientras se comprobaba su integridad.")
            if not hmac.compare_digest(digest, expected.lower()):
                raise ValueError("La huella SHA-256 de un archivo no coincide con el manifiesto.")
    return len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xex-only", action="store_true", help="Comprueba un manifiesto que contiene solo default.xex.")
    parser.add_argument("directory", type=Path)
    parser.add_argument("manifest", type=Path)
    args = parser.parse_args()
    try:
        count = verify(args.directory, args.manifest, xex_only=args.xex_only)
    except OSError:
        parser.exit(1, "No se pudo acceder al manifiesto o a uno de los archivos privados.\n")
    except ValueError as error:
        parser.exit(1, f"{error}\n")
    print(f"Integridad verificada para {count} archivos frente al manifiesto local.")


if __name__ == "__main__":
    main()

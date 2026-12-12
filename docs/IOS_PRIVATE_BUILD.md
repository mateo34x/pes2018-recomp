# Verificación privada desde iPhone

El workflow público solo construye el diagnóstico con un ELF PowerPC original. Los resultados de identidad del XEX se verifican en privado y sirven para distinguir ediciones antes de cualquier trabajo de compatibilidad.

## Verificar los fragmentos ya alojados en un repositorio privado

1. Desde la terminal de un entorno personal en el iPhone, como Open Minis, autentícate con una cuenta que pueda leer el repositorio privado. En Alpine, instala `git`, `unzip` y `coreutils` si faltan. Mantén el checkout de desarrollo separado.
2. Ejecuta los comandos en un directorio personal sin sincronización de archivos. Sustituye `URL_PRIVADA` por la URL del repositorio que ya contiene los fragmentos.

```sh
umask 077
git clone --depth 1 --branch main URL_PRIVADA archivos-privados
cd archivos-privados
cat PES2018-XEX.part-aa PES2018-XEX.part-ab PES2018-XEX.part-ac > PES2018-XEX.zip
sha256sum -c SHA256SUMS
unzip -t PES2018-XEX.zip
unzip -Z1 PES2018-XEX.zip
```

3. Conserva únicamente la entrada `default.xex` que corresponda para el diagnóstico y comprueba su tamaño y huella. Si la lista muestra `Port/default.xex`, ejecuta:

```sh
mkdir -p auditar
unzip -p PES2018-XEX.zip 'Port/default.xex' > auditar/default.xex
wc -c < auditar/default.xex
sha256sum auditar/default.xex
```

4. Copia la carpeta de verificación a Archivos, abre el IPA de diagnóstico y usa **Examinar carpeta de Archivos**. Puedes introducir la huella de una copia maestra conocida. La app muestra Title ID, Media ID, versión de cabecera y versión base, y calcula el SHA-256 por bloques. Una coincidencia de huella comprueba identidad binaria frente a la referencia. Una diferencia de versión requiere un perfil propio.
5. Elimina las copias temporales al terminar. Evita repositorios públicos, Actions públicos y registros compartidos para cualquier archivo comercial.

En Open Minis con Python 3.11 o posterior también puedes usar el comprobador del checkout público con un manifiesto local que contenga únicamente `{"default.xex": "<SHA-256 de confianza>"}`. Mantén el manifiesto y `auditar` fuera del checkout público.

```sh
python3 /ruta/al/checkout/tools/ios_verify_inputs.py --xex-only \
  /ruta/privada/archivos-privados/auditar /ruta/privada/sha256.json
```

El informe de compatibilidad debe conservar por separado la edición del disco y cada actualización. El archivo de comprobación puede contener solo XEX, registros o cachés. Una instalación necesita un inventario CPK aparte. El diagnóstico no usa esas cachés ni incorpora el ejecutable comercial.

La referencia pública del disco europeo describe una carpeta con `default.xex`, sus 36 archivos `.cpk` y `nxeart`. Conserva sus nombres y estructura. La referencia no enumera los 36 nombres, y el ZIP privado comprobado contiene cero CPK. Los dos registros Android citan 67 nombres CPK, incluidos archivos de parches. El conjunto exacto del disco base requiere un inventario de una extracción íntegra. En iPhone, **Examinar carpeta de Archivos** comprueba cabeceras y guarda el acceso local cuando lo permite el proveedor. Los CPK permanecen en la carpeta elegida. [Distribución de archivos documentada](../README.md#which-copy-of-the-game-you-need)

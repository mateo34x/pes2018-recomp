# Compilación iPhoneOS

## Prototipo público

El proyecto CMake en `ios/` compila una app UIKit con Objective-C++ y C++20 para iPhoneOS ARM64. El deployment target elegido es iOS 16.0. La build de diagnóstico funciona sin JIT, entitlements adicionales, binarios Android ni archivos del juego.

En macOS con Xcode que incluya un SDK iPhoneOS 26 o posterior, CMake 3.28+, Ninja, Git y Python 3.11+:

```bash
xcodebuild -version
xcrun --sdk iphoneos --show-sdk-version
./ios/build.sh
```

El script comprueba el SDK, prepara SDL3, glslang y el release oficial de MoltenVK, compila las pruebas de host y SDL3 estático, y construye el bundle Release. SDL3 se compila como dependencia para el runtime; UIKit y GameController proporcionan la interfaz y la entrada del prototipo. Para usar la compilación oficial desde fuentes:

```bash
PES_IOS_MOLTENVK_MODE=moltenvk-source ./ios/build.sh build-ios/source
```

El exportador solo admite los archivos del bundle de diagnóstico. Prueba el CRC ZIP, Payload, `Info.plist`, las dos cabeceras SPIR-V, los permisos del ejecutable y sus comandos Mach-O. Exige iPhoneOS ARM64 y deployment 16.0. MoltenVK se enlaza de forma estática, por lo que el bundle solo usa dependencias dinámicas del sistema. La ruta de salida prevista es `build-ios/artifacts/PES2018-iOS-0.0.2-alpha-unsigned.ipa`.

El [workflow](../.github/workflows/ios.yml) se dispara al publicar cambios de la rama o mediante **Actions → iOS ARM64 → Run workflow** una vez disponible en la rama predeterminada. También se puede usar `gh workflow run ios.yml --ref ios-development`. En **Artifacts**, descarga el archivo cuyo nombre incluye la versión y el commit, y extrae el IPA. La opción manual `build_moltenvk_from_source` sustituye el paquete oficial por una build de su commit verificado.

GitHub agotó la capacidad de macOS ARM64 en la ejecución #19. El workflow usa el runner estándar `macos-26-intel` por defecto y sigue generando el IPA para `iphoneos/arm64`. Las pruebas de host se ejecutan en la arquitectura del runner. La variable de repositorio `PES_IOS_MACOS_RUNNER` permite seleccionar `macos-26` para volver a usar un host Apple Silicon. [Ejecución #19](https://github.com/mateo34x/pes2018-recomp/actions/runs/49001041010)

## Base de recompilación pública

El IPA de diagnóstico lleva una prueba PowerPC original generada por XenonRecomp. [Build y resultados esperados](IOS_RECOMPILATION.md)

## Herramientas abiertas en el host

Para compilar únicamente el analizador PowerPC y el recompilador vendorizados con Clang:

```bash
cmake -S third_party/XenonRecomp -B build/host-tools -G Ninja \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release
cmake --build build/host-tools --target XenonRecomp XenonAnalyse
```

Este comando se comprobó con Clang 19 en Linux y no lee un XEX. El modo upstream `RECOMPILE_ONLY=1` queda documentado en la auditoría como punto de separación entre generación y build del runtime.

## Insumos locales

[Verificación privada de fragmentos y cabecera desde iPhone](IOS_PRIVATE_BUILD.md).

Selecciona una carpeta local en **Archivos del juego**. Puedes comparar `default.xex` con un SHA-256 obtenido de una fuente local de confianza. El resultado enumera los CPK legibles incluso si falta el XEX. Si el proveedor permite guardar un marcador, la app reabre la misma carpeta al siguiente inicio. Usa **Olvidar carpeta guardada** para retirar esa selección. Cada lectura cierra sus descriptores y libera el acceso al terminar. Se conservan el marcador en los ajustes locales y el resultado en pantalla. El registro exportado omite rutas y huellas.

Para verificar la integridad de la copia antes de usarla con herramientas privadas, conserva los recursos y un manifiesto JSON fuera del checkout. El manifiesto asigna rutas relativas, como `default.xex` y cada ruta CPK, a sus respectivos hashes SHA-256 de 64 dígitos. Debe representar una copia de confianza previamente comprobada. Usa permisos locales restringidos.

```bash
python3 tools/ios_verify_inputs.py /ruta/privada/disco /ruta/privada/sha256.json
```

El verificador abre los archivos en su ubicación original y no crea copias. Los archivos de juego, hashes privados, title updates y resultados derivados quedan fuera del runner público y sus artefactos. No hay un workflow privado de generación de código de juego en esta entrega.

## Instalación del IPA de diagnóstico

En Safari con sesión de GitHub, abre la última ejecución correcta de `ios-development`. Descarga el ZIP de **Artifacts** y tócalo en Archivos para extraer `PES2018-iOS-0.0.2-alpha-unsigned.ipa`. [Compilaciones ARM64](https://github.com/mateo34x/pes2018-recomp/actions/workflows/ios.yml?query=branch%3Aios-development)

- **SideStore.** Guarda el IPA en Archivos. Completa la configuración oficial de SideStore, activa la conexión local que indique esa versión y selecciona el IPA con **My Apps → +**. SideStore lo firma con el certificado personal y gestiona su renovación. [SideStore](https://sidestore.io/)
- **LiveContainer.** Si ya está instalado, pulsa **+** en LiveContainer, selecciona el IPA y abre la app desde la lista. La ruta de firma y las restricciones de lanzamiento dependen de la versión de LiveContainer e iOS. [LiveContainer](https://livecontainer.github.io/docs/installation)

El registro aportado del iPhone 14 corresponde al build #16 e incluye MoltenVK, presentación Xenos, dispatcher y PowerPC recompilado. La verificación de audio PCM y la persistencia de carpetas requieren el IPA posterior a ese build. [Secuencia de comprobación](IOS_TESTING.md)

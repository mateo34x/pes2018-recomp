# Recompilación de la prueba PowerPC original

`tests/ppc_fixture/guest.words` contiene 51 instrucciones PowerPC originales, con sus mnemónicos y límites de función. Los valores se contrastaron con el ensamblador LLVM disponible y las instrucciones VMX128 se verifican también en la salida real del desensamblador Xenon. La imagen se sitúa en `0x81000000`, con tres funciones propias.

El generador encapsula las instrucciones en ELF32 big-endian y genera un TOML con los límites de las tres funciones. XenonAnalyse produce el TOML de tablas de salto. Esta prueba no usa una jump table, así que cualquier tabla detectada se trata como error. XenonRecomp consume los dos TOML y emite el contexto, las funciones C++ y su tabla. Clang compila la misma salida para el host y para iPhoneOS ARM64. El ELF solo entra en las herramientas de host.

En macOS, `./ios/build.sh` construye las herramientas vendorizadas y ejecuta la prueba antes de empaquetar el IPA. En un host con Clang, CMake, Ninja, Python 3 y cabeceras Vulkan:

```sh
xenon="$PWD/third_party/XenonRecomp"
cmake -S "$xenon" -B build/xenon -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build/xenon --target XenonAnalyse XenonRecomp
python3 tests/ppc_fixture/generate.py build/ppc-fixture \
  build/xenon/XenonAnalyse/XenonAnalyse build/xenon/XenonRecomp/XenonRecomp \
  "$xenon/XenonUtils/ppc_context.h"
cmake -S tests -B build-tests -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
  -DPES_GUEST_FIXTURE_DIR="$PWD/build/ppc-fixture/generated" \
  -DVulkan_INCLUDE_DIR=/ruta/a/las/cabeceras/Vulkan
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

El probe llama al entry point generado. El invitado efectúa un `bl` directo y un `bctrl` que llega a otra función generada mediante la tabla real del runtime. Comprueba el resultado de las operaciones C++ emitidas, no una implementación paralela de la prueba. Los resultados esperados incluyen 377 en memoria tras la reserva exitosa, 1187 de ambas llamadas, 1 del acarreo, 3.75 del cálculo en coma flotante y cuatro palabras vectoriales dobladas, leídas también a través de los registros VMX128 v65 y v97. Un `stwcx.` adicional comprueba el rechazo cuando falta una reserva. No cubre todos los casos límite de reserva concurrente ni todas las operaciones VMX128.

En el iPhone, el control **Ejecutar prueba recompilada PowerPC** añade al registro el resultado de esta prueba. **Probar dispatcher Xbox 360** sigue disponible con su propio resultado. Ambas pruebas se serializan porque comparten la reserva de invitado y la tabla de funciones.

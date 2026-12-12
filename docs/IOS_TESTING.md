# Pruebas iOS

## Host

```bash
cmake -S tests -B build-tests -G Ninja -DVulkan_INCLUDE_DIR=/ruta/a/las/cabeceras/Vulkan
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

Las cabeceras verificadas de MoltenVK bastan para las pruebas de host. En Linux x86_64 con GCC 14 y CMake 3.31 se ejecutaron 11/11 pruebas: durable, log, BC, volumen, versión, XMP, caché de texturas, claves omitidas, escala dinámica, alias de memoria y metadatos XEX. La prueba de logs se alineó con el prefijo de fecha que ya escribía upstream. La prueba de XEX incluye offsets corruptos y un vector conocido de SHA-256. Las pruebas añadidas después comprueban el dispatcher, los tamaños de pila solicitados y el mapeo del runtime con un diseño sintético. Con ellas se ejecutaron 14/14 pruebas en Linux.

Se compilaron `XenonRecomp` y `XenonAnalyse` para el host con Clang 19.1.7, y ambos mostraron su ayuda al arrancar sin insumos. GCC 14 rechazó agregados anónimos del código vendorizado.

Se compilaron los dos shaders de diagnóstico con glslang 15.1.0 para Vulkan 1.1. Se comprobó la sintaxis del C++ del triángulo usando las cabeceras verificadas del release, y la del workflow con actionlint 1.7.12. El script privado aceptó archivos sintéticos con el hash esperado y rechazó un cambio; el empaquetador rechazó un ELF sin dejar un IPA.

## Prueba PowerPC original

La prueba `ppc-fixture` ejecuta la salida real de XenonRecomp dos veces y comprueba el resultado de las instrucciones, incluidas las llamadas mediante la tabla, operaciones de reserva y registros vectoriales altos. GitHub Actions ejecuta esta prueba en macOS ARM64 y también compila sus fuentes para iPhoneOS. La prueba de dispositivo se ejecuta con **Ejecutar prueba recompilada PowerPC**. [Detalles y resultados esperados](IOS_RECOMPILATION.md)

## Traductor Xenos y cuadros PCM

`xenos-color-probe` valida la traducción de un fragmento original con un interpolador de entrada y una salida de color. En el iPhone, alterna los dos fragmentos y observa el cambio del triángulo y el registro Vulkan. `pcm-frame` comprueba los 1.536 floats de un cuadro 5.1, incluido el orden de canales y la entrada big-endian sin alinear.

Con la imagen PowerPC original configurada, `ios-input` ejecuta `XamInputGetState`, `XamInputGetCapabilities` y `XamInputSetState` con memoria invitada. Comprueba el paquete big-endian, la fusión de joystick táctil y mando, desconexión, reconexión, entradas fuera de rango y el error de vibración sin soporte. En el iPhone, mantén una dirección del joystick y combina A y RT. El panel debe mostrar el eje y ambos controles activos. Suelta los tres y comprueba que regresan a cero. Repite con un mando externo y alterna segundo plano y primer plano.

## iPhone 14

El build #16, instalado por el usuario mediante SideStore, registró `PASS` del invitado PowerPC original y del dispatcher en iPhone14,7 con iOS 27.2.1. MoltenVK aceptó la presentación del fragmento Xenos. Los dos controles se conservan como regresiones. [Evidencia enlazada al build](https://github.com/mateo34x/pes2018-recomp/actions/runs/48938378418)

Para comprobar los cambios posteriores, selecciona una carpeta local en Archivos que contenga un archivo de prueba con cabecera CPK. Cierra y vuelve a abrir la app. Comprueba el inventario restaurado y después usa **Olvidar carpeta guardada**. Si mueves la carpeta o revocas el acceso y el proveedor deja de resolverla, vuelve a seleccionarla. La prueba de host `read-only-mount` comprueba un archivo disperso con lectura más allá de 3 GiB, lectura parcial, conservación del directorio abierto y rechazo de enlaces y rutas de escape.

Pulsa **Probar salida PCM** con el sonido activado. La señal original debe oírse durante unos 150 ms, y el registro debe indicar `28/28 bloques 5.1 encolados`. Repite al volver del segundo plano. El test `pcm-queue` comprueba mezcla estéreo, saturación, silencio al vaciarse y orden entre el productor y el consumidor. El contador de bloques encolados mide lo que aceptó la salida, sin medir el altavoz.

| Etapa | Procedimiento y criterio |
|---|---|
| A | Ejecutar CI macOS y descargar el IPA verificado. Firmar con SideStore, abrir y comprobar el panel de diagnóstico y el log exportable. Registrar versión del SDK, iOS real y método de instalación. |
| B | Ver el triángulo y las métricas de presentación. Alternar 30/60 FPS, girar la pantalla, suspender y volver a activar. Revisar que MoltenVK enumere un dispositivo, acepte el primer present y no falle al reconstruir el swapchain. Probar dos arranques y revisar el comportamiento de la caché local. |
| C | Reproducir el tono y probar la interrupción de audio, dos toques simultáneos y un mando externo. Confirmar el movimiento del eje y la pulsación de A. Probar memoria y almacenamiento. Seleccionar una carpeta local y otra sin XEX; contrastar el hash esperado y un hash alterado. Exportar el registro y comprobar que no contiene rutas de Archivos, hashes ni identificadores personales. |
| D/E | Compilar y ejecutar en iOS las partes genéricas del runtime con un invitado de prueba libre. Verificar alias, páginas de host, TLS, atomics, sincronización, imports, y escritura/lectura offline. El botón de memoria valida la reserva diagnóstica independiente. |
| F–K | La compatibilidad del título requeriría una integración autorizada y pruebas de dispositivo. Ver pantalla inicial, iniciar y terminar un partido, medir cadencia y huella durante varias sesiones y validar separadamente el TU y sus parches. |

Los FPS mostrados cuentan presentaciones aceptadas por Vulkan, no fotogramas observados en la pantalla. Para rendimiento de partida, registrar tiempos de frame, cambios de estado térmico, memoria y cierres del sistema con herramientas de dispositivo.

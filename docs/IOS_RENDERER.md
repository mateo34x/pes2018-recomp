# Validación del traductor gráfico en iOS

El renderer de diagnóstico conserva el pipeline GLSL de referencia. Un segundo pipeline carga un fragmento generado en el dispositivo por `shader::Translate`, el mismo traductor Xenos que usa el runtime compartido. Es un programa original de una instrucción que multiplica el color interpolado por sí mismo. Usa un interpolador, una salida de color y los push constants definidos en `bindings.h`. Al seleccionar **Cambiar fragmento GLSL / Xenos**, el triángulo debe oscurecerse. El registro distingue la presentación aceptada de un fallo de compilación de módulos o pipelines.

Si MoltenVK rechaza el segundo pipeline, sigue disponible el pipeline GLSL. Al ejecutar la app, el registro indica geometría, BC y ASTC, índices no uniformes y arrays dinámicos de descriptores, compatibilidad D32 con 4x y el límite de muestreadores por etapa. Son capacidades informadas por el dispositivo, no una activación global de esas funciones.

El test `xenos-color-probe` comprueba la interfaz exportada por el traductor. Se puede ejecutar con una ruta de salida para obtener el SPIR-V original y validarlo con `spirv-val --target-env vulkan1.1`. En Linux, una prueba de renderizado Vulkan fuera de pantalla con Mesa llvmpipe leyó RGBA `64, 16, 255, 255` para la entrada `(0.5, 0.25, 1, 1)`. El registro del iPhone14,7 en el build #16 confirma una presentación Xenos aceptada por MoltenVK. [Build #16](https://github.com/mateo34x/pes2018-recomp/actions/runs/48938378418)

## Límites del A15

El dispositivo reportó Vulkan 1.1, driver 10402, sin BC ni geometry shaders, con ASTC, D32, D32 MSAA 4x, muestreo no uniforme y arrays dinámicos. El límite de 16 muestreadores por etapa impide crear el layout fijo de NativeRender, que declara 32 slots para vertex y fragment. `FixedLayoutLimit` verifica el límite antes de crear los layouts y el diagnóstico identifica el requisito que supera el dispositivo. Una adaptación requiere layouts que incluyan solo los slots usados por cada etapa, con el mismo contrato entre traductor, caché de pipelines y escrituras de descriptores.

El renderer compartido ya puede convertir BC1, BC2 y BC3 a ASTC 4x4 cuando el formato y sus usos están disponibles. También tiene decodificación por CPU y caché de conversiones. Sus pruebas de host cubren formatos, colores y alfa. Falta probar una carga de texturas e imágenes en MoltenVK, así como conectar el command processor y el presentador a UIKit. El caché Vulkan de Android queda fuera de esta prueba.

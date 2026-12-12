# Estado de iOS · 0.0.2-alpha

Rama `ios-development` en `mateo34x/pes2018-recomp`, basada en `821bd80db1f0f71ba15857fe23c83c3bbaa6d522`. La base y la licencia upstream se conservan.

| Etapa | Estado |
|---|---|
| A · App ARM64 | IPA Release ARM64, mínimo iOS 16.0. CI de 0.0.2-alpha compila las fuentes PowerPC traducidas y valida el Mach-O. [Compilaciones de la rama](https://github.com/mateo34x/pes2018-recomp/actions/workflows/ios.yml?query=branch%3Aios-development). |
| B · Triángulo | C++ revisado con el header de MoltenVK y GLSL compilado a SPIR-V. MoltenVK enlazado estáticamente en el IPA. Presentación física de diagnóstico a 59.9 FPS en el build #13, según el registro aportado. |
| C · Servicios | UIKit, multitouch y GameController publican el estado de entrada que consume el import XAM para iOS. Se verifican por separado la conversión PCM 5.1, audio de diagnóstico, inspección de archivos, registro y memoria. Los controles y el fragmento Xenos nuevos requieren validación física. |
| D · Runtime | Adaptadas primitivas Darwin, banco de memoria y negociación Vulkan compartida. El subsistema de memoria y el dispatcher se pueden compilar sin cabeceras de código generado. El runtime íntegro sigue pendiente de enlace. La telemetría Darwin obtiene la memoria de Mach y el margen del proceso en iOS. |
| E · Kernel | Las pruebas de host cubren eventos, semáforos, mutex, temporizadores, pilas pthread y el mapeo real de invitado. La protección, los alias y el dispatcher se verificaron físicamente en el build #13, según el registro aportado. El kernel completo sigue pendiente. |
| F · Imagen de invitado | La prueba original ejecuta 51 instrucciones PPC generadas por XenonRecomp. El ejecutable comercial no interviene en la compilación pública. |
| G–K · Juego, rendimiento y TU | Sin validación de juego ni medidas de rendimiento. v1.05 y ELITE 2027 siguen pendientes. |

La validación física aportada corresponde a `98169e4`, [build #13](https://github.com/mateo34x/pes2018-recomp/actions/runs/48928710962). El ejemplo anterior usaba una función nativa escrita a mano. La prueba nueva usa funciones generadas y requiere una ejecución física adicional. [Recompilación](IOS_RECOMPILATION.md) · [Prueba del traductor Xenos](IOS_RENDERER.md) · [Verificación privada](IOS_PRIVATE_BUILD.md)

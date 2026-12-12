# Estado de iOS · 0.0.1-alpha

Rama `ios-development` en `mateo34x/pes2018-recomp`, basada en `821bd80db1f0f71ba15857fe23c83c3bbaa6d522`. La base y la licencia upstream se conservan.

| Etapa | Estado |
|---|---|
| A · App ARM64 | IPA Release construido con Xcode 26.6 y SDK iPhoneOS 26.5, ARM64 y mínimo iOS 16.0. [Artefacto de CI](https://github.com/mateo34x/pes2018-recomp/actions/runs/48918433304/artifacts/16592132911). |
| B · Triángulo | C++ revisado con el header de MoltenVK y GLSL compilado a SPIR-V. MoltenVK enlazado estáticamente en el IPA. Falta probar la presentación en un iPhone. |
| C · Servicios | UIKit, GameController, audio de prueba, lectura de archivos, registro exportable y memoria de diagnóstico implementados en fuente. Validación en iPhone pendiente. |
| D · Runtime | Adaptadas primitivas Darwin, banco de memoria y negociación Vulkan compartida. El subsistema de memoria y el dispatcher se pueden compilar sin cabeceras de código generado. El runtime íntegro sigue pendiente de enlace. |
| E · Kernel | Las pruebas de host cubren eventos, semáforos, mutex, temporizadores, pilas pthread y el mapeo real de invitado. Falta probar la protección de memoria y la ejecución del kernel en iPhone. |
| F · v1.00 | Metadatos preliminares documentados. Falta comprobar la muestra y su SHA-256. No se generaron PPC ni ejecutables derivados del juego. |
| G–K · Juego, rendimiento y TU | Sin validación de juego ni medidas de rendimiento. v1.05 y ELITE 2027 siguen pendientes. |

Próxima evidencia en dispositivo: verificar que el IPA de diagnóstico presenta el triángulo en el iPhone 14 tras suspender y reactivar la escena. La ejecución se sigue en [Actions](https://github.com/mateo34x/pes2018-recomp/actions?query=branch%3Aios-development). Los dos primeros intentos detectaron fallos en el test de alias bajo optimización y en ARC de Objective-C++. Ambos tienen corrección en la rama.

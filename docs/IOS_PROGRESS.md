# Estado de iOS · 0.0.1-alpha

Rama local `ios-development`, basada en `821bd80db1f0f71ba15857fe23c83c3bbaa6d522`. La base y la licencia upstream se conservan.

| Etapa | Estado |
|---|---|
| A · App ARM64 | Proyecto y empaquetador listos para probar. Xcode/iPhoneOS y IPA pendientes. |
| B · Triángulo | C++ revisado con el header de MoltenVK y GLSL compilado a SPIR-V. Enlace y presentación en Metal pendientes. |
| C · Servicios | UIKit, GameController, audio de prueba, lectura de archivos, registro exportable y memoria de diagnóstico implementados en fuente. Validación en iPhone pendiente. |
| D · Runtime | Adaptadas primitivas Darwin, banco de memoria y negociación Vulkan compartida. El runtime íntegro no está enlazado a la aplicación iOS. |
| E · Kernel | Pruebas de host superadas. Faltan pruebas kernel/ARM64 y protección de memoria en iOS. |
| F · v1.00 | Metadatos preliminares documentados. Falta comprobar la muestra y su SHA-256. No se generaron PPC ni ejecutables derivados del juego. |
| G–K · Juego, rendimiento y TU | Sin validación de juego ni medidas de rendimiento. v1.05 y ELITE 2027 siguen pendientes. |

Próxima evidencia: completar **iOS ARM64** en macOS y verificar que el IPA de diagnóstico presenta el triángulo en el iPhone 14 tras suspender y reactivar la escena. La sesión Cloud es Linux. GitHub y el conector devolvieron que el repositorio destino no está disponible para la sesión, por lo que no se ejecutó Actions desde ese destino.

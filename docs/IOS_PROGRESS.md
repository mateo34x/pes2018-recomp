# Estado de iOS · 0.0.2-alpha

Rama `ios-development` en `mateo34x/pes2018-recomp`, basada en `821bd80db1f0f71ba15857fe23c83c3bbaa6d522`. La base y la licencia upstream se conservan.

| Etapa | Estado |
|---|---|
| A · XenonRecomp | El invitado original de 51 instrucciones pasó en host y en el iPhone 14 con el build #16. CI compila las mismas funciones para iPhoneOS ARM64 y verifica el Mach-O, con mínimo iOS 16.0. [Compilaciones](https://github.com/mateo34x/pes2018-recomp/actions/workflows/ios.yml?query=branch%3Aios-development) |
| B · Runtime | UIKit, hilos Darwin y telemetría Mach compilados. Falta el enlace del runtime completo y su ciclo cooperativo de ejecución y parada. |
| C · Memoria y kernel | Los builds #13 y #16 verificaron en iPhone la reserva de 4 GiB, tres alias, protección de páginas y dispatcher. Las pruebas de host cubren eventos, semáforos, mutex, temporizadores y pilas pthread. Falta integrar y probar TLS, APC, asignaciones e imports del kernel completo. |
| D · Archivos | Lectura coordinada y reanudación del acceso de Archivos mediante marcador local. El acceso POSIX de solo lectura admite offsets de 64 bits. Faltan la conexión con las rutas virtuales del invitado, guardados y validación de un conjunto CPK completo. |
| E · NativeRender | El build #16 presentó un fragmento Xenos original en MoltenVK 1.4.2. El A15 expone 16 muestreadores por etapa y el layout global requiere 32. Se comprueba ese límite antes de crear el layout. Falta un layout por shader y conectar el command processor y los destinos del renderer completo. |
| F · Audio | El mezclador APU tiene una salida PCM iOS que convierte 5.1 big-endian a estéreo y alimenta AVAudioEngine. Las pruebas de host cubren orden concurrente, mezcla, límites y silencio. Falta validar la salida nueva en dispositivo, ejecutar callbacks invitados del APU e integrar XMA. |
| G · Controles | Multitouch y GameController publican el estado XInput. Los tres imports XAM se prueban con memoria invitada. Falta probar en dispositivo y ajustar el diseño y la opacidad. |
| H · PES 2018 v1.00 | ZIP privado y cabecera XEX verificados. Versión de cabecera 18 frente a la 16 documentada por upstream. El ZIP no contiene CPK. Sin generación comercial. |
| I/J · Arranque y partido | Sin arranque, menú ni partido verificados. |
| K · Rendimiento | Sin mediciones del juego. |
| L · TU y parches | Compatibilidad de v1.05 y ELITE 2027 pendiente. |

El registro aportado del build #16 corresponde a `5568e7e` en un iPhone14,7 con iOS 27.2.1, páginas de 16 KiB y huella inicial de 9 MiB. La presentación de diagnóstico marcó 57.9 FPS con límite 60. [Build #16](https://github.com/mateo34x/pes2018-recomp/actions/runs/48938378418) · [Recompilación](IOS_RECOMPILATION.md) · [Renderer](IOS_RENDERER.md) · [Verificación privada](IOS_PRIVATE_BUILD.md)

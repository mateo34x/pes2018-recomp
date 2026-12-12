# Estado de iOS · 0.0.2-alpha

Rama `ios-development` en `mateo34x/pes2018-recomp`, basada en `821bd80db1f0f71ba15857fe23c83c3bbaa6d522`. La base y la licencia upstream se conservan.

| Etapa | Estado |
|---|---|
| A · XenonRecomp | El invitado original de 51 instrucciones pasa en host. CI compila las mismas funciones para iPhoneOS ARM64 y verifica el Mach-O, con mínimo iOS 16.0. Falta ejecutar el invitado original en el iPhone. [Compilaciones](https://github.com/mateo34x/pes2018-recomp/actions/workflows/ios.yml?query=branch%3Aios-development) |
| B · Runtime | UIKit, hilos Darwin y telemetría Mach compilados. Falta el enlace del runtime completo y su ciclo cooperativo de ejecución y parada. |
| C · Memoria y kernel | El build #13 verificó en iPhone la reserva de 4 GiB, tres alias, protección de páginas y dispatcher. Las pruebas de host cubren eventos, semáforos, mutex, temporizadores y pilas pthread. Falta integrar y probar TLS, APC, asignaciones e imports del kernel completo. |
| D · Archivos | Lectura coordinada desde Archivos, XEX por bloques e inventario CPK. Faltan montaje de recursos, guardados y validación de un conjunto CPK completo. |
| E · NativeRender | El build #13 presentó el triángulo GLSL a 59.9 FPS de diagnóstico. Un fragmento Xenos original produjo el píxel esperado en Vulkan por software. Falta comprobar su presentación con MoltenVK en iPhone y conectar command processor, texturas y destinos del renderer completo. |
| F · Audio | Conversión compartida de un cuadro PCM 5.1 probada. Falta el transporte del APU a la salida iOS y la integración XMA. |
| G · Controles | Multitouch y GameController publican el estado XInput. Los tres imports XAM se prueban con memoria invitada. Falta probar en dispositivo y ajustar el diseño y la opacidad. |
| H · PES 2018 v1.00 | ZIP privado y cabecera XEX verificados. Versión de cabecera 18 frente a la 16 documentada por upstream. El ZIP no contiene CPK. Sin generación comercial. |
| I/J · Arranque y partido | Sin arranque, menú ni partido verificados. |
| K · Rendimiento | Sin mediciones del juego. |
| L · TU y parches | Compatibilidad de v1.05 y ELITE 2027 pendiente. |

La validación física aportada corresponde a `98169e4`, [build #13](https://github.com/mateo34x/pes2018-recomp/actions/runs/48928710962). El ejemplo anterior usaba una función nativa escrita a mano. La prueba nueva usa funciones generadas y requiere una ejecución física adicional. [Recompilación](IOS_RECOMPILATION.md) · [Prueba del traductor Xenos](IOS_RENDERER.md) · [Verificación privada](IOS_PRIVATE_BUILD.md)

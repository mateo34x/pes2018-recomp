# Changelog

## 0.0.2-alpha

- Prueba PowerPC original compilada mediante XenonAnalyse, XenonRecomp y Clang. Cubre registros, llamadas, tabla de funciones y operaciones de memoria y reserva.
- Ejecución automática de la prueba en el host y control para ejecutarla en iPhoneOS.
- Artefacto de CI identificado por la versión y el commit.
- Pipeline opcional de fragmento Xenos con SPIR-V generado por el traductor compartido.
- Conversión PCM 5.1 compartida, métricas de memoria Darwin y lectura XEX por bloques.
- Controles multitouch y GameController conectados a la interfaz XInput del invitado, con pruebas de los imports XAM y el estado big-endian.
- Salida nativa PCM del APU para iOS con cola acotada, mezcla estéreo y gestión de interrupciones de AVAudioSession.
- Marcador local para reabrir la carpeta de Archivos y lector de solo lectura con offsets de 64 bits.
- Comprobación del máximo de descriptores antes de crear el layout fijo del renderer.

## 0.0.1-alpha

- Prototipo UIKit iPhoneOS ARM64 con prueba de presentación Vulkan/MoltenVK, audio, multitouch, mando y registro exportable.
- Servicios de hilos Darwin, banco de memoria de tres alias y negociación de extensiones Vulkan de portabilidad.
- Examen de XEX/CPK desde Archivos y verificador de huellas privadas.
- Workflow macOS para construir y validar el IPA de diagnóstico sin firma de distribución.
- Dispatcher, reloj y mapeo del invitado con pruebas de host independientes de la imagen comercial.
- Correcciones de ARC y de lectura de alias bajo optimización, detectadas por Xcode y macOS.
- IPA ARM64 construido con Xcode 26.6 y verificado por CI. El registro del iPhone 14 confirma presentación MoltenVK y dispatcher de diagnóstico en el build #13.

# optiun (Bismuth → Android, OpenGL ES 3.1) · kit de port

**Estado: la parte de GPU está portada, rediseñada para Mali y validada. La integración en el C++ de Bismuth, la compilación con el NDK y la prueba en un móvil NO están hechas.**
Todavía no es un `.geode` instalable.

---

## ⚠ Licencia y créditos (léelo antes de usar nada)

El repositorio de Bismuth (IliasHDZ) usa GPLv3 con cláusulas añadidas:

- Si el programa se modifica con IA, **no se puede distribuir un binario** del programa modificado.
- No puede usarse para facilitar la generación o modificación de niveles de Geometry Dash con IA generativa.

Este kit es una modificación hecha con IA. **Cambiarle el nombre a «optiun» no cambia nada de esto**: sigue siendo una obra derivada de Bismuth, hay que conservar el crédito a IliasHDZ y la licencia. Por tanto: **uso personal únicamente**, repositorio **privado**, y no publiques ni compartas el `.geode` resultante (ni releases, ni Discord, ni el índice de Geode).
Si quieres una versión que se pueda compartir, lo correcto es pedirle permiso al autor (su Discord está en el `mod.json`) o que el port lo escriba una persona. (No soy abogado: lee el `LICENSE` del repo.)

---

## Tu móvil: Helio G85 · Mali-G52 MC2

La Mali-G52 MC2 (Bifrost de 2.ª generación, 2 núcleos) soporta OpenGL ES 3.2, así que los compute shaders y los SSBO existen. **El problema es otro:**

- **Las GPUs Mali devuelven 0 en `GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS`**: no permiten leer SSBO en el vertex shader. Arm lo confirma para la G71 y la G78 (tu G52 es de la misma familia de driver, así que casi seguro también). Adreno devuelve 4. En una estadística de ~3 400 dispositivos con ES 3.1+, el 44,8 % reporta 0 y el 39,6 % reporta 4.
- El Bismuth original tiene un vertex shader que lee **5** SSBO (índices, vértices y 3 buffers por sprite). Eso **no enlaza en tu GPU ni en Adreno**.
- **Solución aplicada (verificada):** el compute shader de culling escribe directamente los **vértices finales** de cada triángulo visible, y el vertex shader solo lee atributos normales. El resultado en pantalla es idéntico píxel a píxel al original (ver abajo). El vertex shader pasa de 5 bloques SSBO a **0**, y el compute de 14 a 12.

Lo que todavía **no sé** de tu GPU: los límites exactos que reporta tu driver (necesito `GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS ≥ 12`, `GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS ≥ 16`) y si expone `GL_EXT_multi_draw_indirect`. Se pueden ver con una app de información de OpenGL ES (por ejemplo «OpenGL Extensions Viewer»), y optiun los registrará al arrancar (punto 7 de la integración).

**Rendimiento: no te prometo mejora.** La G52 MC2 es de gama de entrada (unos 32 carriles FP32, estimación). Lo que Bismuth quita de la CPU (visibilidad, transformaciones, colores) podría ayudar en niveles pesados, porque los Cortex-A75/A55 del G85 se saturan pronto, pero el overdraw/fill-rate es de la GPU y Bismuth no lo reduce; el propio autor avisa de que en GPUs flojas puede ir más lento que sin el mod. El ajuste `enabled` permite comparar.

---

## Qué está verificado y qué no

Todo se probó en **Mesa 25.2.8 / llvmpipe** (renderizador por CPU, sin GPU), con un contexto GL 4.3 core (la referencia son los shaders originales) y otro GLES 3.1 (`#version 310 es`). Reproducible con `tests/run_tests.sh` (69 comprobaciones, 0 fallos; informe en `tests/RESULTS.txt`).

| Verificado ✅ | Cómo |
|---|---|
| Los 5 programas de shaders compilan y enlazan en 4 configuraciones: GL 4.3 y GLES 3.1, con vertex pulling (original) y con vértices expandidos | `shader_check` |
| Diseño original (vertex pulling): el compute shader portado da **los mismos bits** que el original, en GL y en ES | 6 escenas × 20 000 sprites × 5 buffers (colores, posiciones, matrices, índices, comandos); incluye pulsos, HSV, mirror/flip, bloques invisibles y jugador muerto |
| Diseño nuevo (vértices expandidos): el flujo de vértices coincide con una reconstrucción numpy independiente hecha con las salidas del original; GL y ES son idénticos bit a bit | UV y color exactos; posiciones ≤ 2 ulp (numpy no tiene FMA); sin escrituras fuera de rango; comandos de dibujo = original |
| **Pipeline completo (compute → barrera → dibujo indirecto → vertex/fragment) pixel-idéntico al original** | 570×320, 46 690 triángulos, 36 % de píxeles cubiertos. 6 variantes: pulling y expandido, escritorio y ES, bucle de `glDrawArraysIndirect` y `GL_EXT_multi_draw_indirect`, con el `IndirectDrawer` del header |
| Android: vertex stage con **0** bloques SSBO, compute con **12** (+1 UBO) | `glGetProgramInterfaceiv` sobre los programas enlazados |
| ES 3.1 **exige** un VAO para dibujo indirecto | test negativo → `GL_INVALID_OPERATION` |
| `BismuthGLES.hpp`: aplanado de includes byte a byte igual que la referencia, límites con GPUs simuladas (incluye estilo Mali y Adreno), heurísticas, contexto ES real, restauración de VAO | 31 comprobaciones |
| La parte C++ de `shared.h` sigue compilando y `OutVertex` mide 32 bytes con offsets 0/8/16 | `static_assert` (con stubs de `common.hpp`) |
| `float result;` sin inicializar en `getRelativeMod()` era comportamiento indefinido | en la escena 3 el original daba valores basura |
| `tools/rename_optiun.py` sobre el `mod.json` y `about.md` reales del autor | idempotente |

| NO verificado ❌ | Por qué |
|---|---|
| Compilación con el NDK + SDK de Geode 6 | mi entorno no tiene NDK ni red |
| Cualquier cambio en el C++ de `src/` | no pude leer `src/` (GitHub bloquea el listado a mis herramientas) |
| Que los hooks de Bismuth tengan dirección en los bindings Android de GD 2.2091 | solo se sabe al compilar |
| Funcionamiento en tu Mali-G52 real | llvmpipe no reproduce bugs ni límites de drivers móviles |
| Rendimiento en móvil | ver «Riesgos» |

---

## El cambio de diseño: vértices expandidos

| | Escritorio (original) | Android (optiun) |
|---|---|---|
| El compute escribe | índices de triángulo (4 B/tri) + 3 buffers por sprite (40 B/sprite) | **vértices finales**: 3 × 32 B = **96 B por triángulo** |
| El vertex shader lee | 5 SSBO (`gl_VertexID` → índices → vértices → datos del sprite) | **atributos normales** (posición @0, UV @8, color @16, stride 32) |
| Bloques SSBO (compute / vértice) | 14 / 5 | **12 / 0** |

- Mismo cálculo que el vertex shader original: `posición + localTransform · offset`; el color y la UV se copian.
- **Coste: memoria.** 96 B por triángulo potencial (el buffer se dimensiona para el peor caso, como antes): un nivel de 500 000 triángulos ≈ 48 MB. El tope es `GL_MAX_SHADER_STORAGE_BLOCK_SIZE` (ES garantiza ≥ 128 MB → 1 398 101 triángulos); `Capabilities::maxTrianglesInOutputBuffer()` lo calcula. Se podría empaquetar a 16 B (UV fp16 + color RGBA8) pero ya no sería idéntico bit a bit.
- Se activa con `BISMUTH_EXPANDED_VERTICES`, definido siempre en el preludio ES. **El camino original de Windows no cambia** (comprobado bit a bit).

## Contenido

```
resources/iliashdz.bismuth/   los 6 shaders/headers modificados (copia cada uno sobre el fichero del mismo nombre del repo, en resources/shaders/ o resources/shaders/headers/)
src/android/BismuthGLES.hpp   helpers C++ sin dependencias: includes, carga GL, límites, IndirectDrawer, heurísticas
tools/rename_optiun.py        mod.json: añade Android y renombra a optiun conservando el crédito
.github/workflows/build-android.yml   CI para compilar Android32/64 con la acción de Geode
SHADER_CHANGES.diff           diff legible de los 6 shaders
tests/                        arnés (run_tests.sh), RESULTS.txt y los shaders originales del autor (solo como referencia)
```

## Qué cambié en los shaders y por qué

| Problema en GLSL ES | Solución |
|---|---|
| `#include` / `GL_ARB_shading_language_include` no existen; el binario de Windows parece compilar con glslang a SPIR-V (aparecen `glSpecializeShader` y glslang en el DLL), que en ES tampoco existe | `flattenIncludes()` resuelve los includes en CPU y se compila el texto GLSL ES directamente |
| `##` (token pasting) es ilegal, **incluso dentro de un `#define` que no se usa** (`SAO_BUFFER`) | declaraciones SSBO explícitas bajo `#ifdef GL_ES` en `shared.h`. ⚠ mantener sincronizadas con `RAW_SPRITE` / `PRE_CULLED_SPRITE` |
| ES no tiene conversiones implícitas `int`↔`uint`↔`float` | casts explícitos y literales `u` (válidos también en escritorio). Las macros compartidas con C++ **no se tocaron** |
| `unpackUnorm4x8` y `unpackHalf2x16` devuelven `mediump` en ES (fp16 en casi todas las GPUs móviles, y todo lo que se calcula a partir de ahí; en llvmpipe ya se veían errores de hasta 6e-4) | `bismuth_unpack*` en `highp` (solo en ES; en escritorio son alias de las nativas) |
| Mali/Adreno no permiten SSBO en el vertex shader | vértices expandidos (arriba) |
| `float result;` sin inicializar en `getRelativeMod()` | `= 0.0` |

## Requisitos de hardware

GLES **≥ 3.1**; compute: **≥ 12** bloques SSBO + 1 UBO; **≥ 16** puntos de enlace SSBO (se usa hasta el binding 15); vertex stage: ninguno. ES 3.1 solo garantiza 4 en compute: en la estadística citada abajo, ~13 % de los dispositivos reportan 8 o 10 en compute, así que el límite de 12 deja fuera a algunos. `queryCapabilities()` lo comprueba y devuelve el motivo para desactivar el mod con un mensaje en vez de crashear.

---

## Lo que falta: integración en el C++ (lista PROVISIONAL)

Basada en los shaders y en las cadenas del DLL de Windows. **Debe confirmarse con el código real de `src/`.**

1. **`CMakeLists.txt`**: en Android no hay glslang ni OpenCL. Sustituye
   `FetchContent_MakeAvailable(glm glslang OpenCL-Headers)` y `target_link_libraries(... glm::glm glslang::glslang OpenCL::Headers)` por:
   ```cmake
   if (ANDROID)
       FetchContent_MakeAvailable(glm)
       target_link_libraries(${PROJECT_NAME} glm::glm GLESv3 EGL)
       target_compile_definitions(${PROJECT_NAME} PRIVATE BISMUTH_GLES=1)
   else()
       FetchContent_MakeAvailable(glm glslang OpenCL-Headers)
       target_link_libraries(${PROJECT_NAME} glm::glm glslang::glslang OpenCL::Headers)
   endif()
   ```
2. **`mod.json`**: `python3 tools/rename_optiun.py mod.json --developer TuNombre --about about.md` (añade `gd.android`, renombra a optiun, conserva el crédito). Tu GD de Android debe ser la 2.2091 y el launcher compatible con Geode 6.
3. **Carga de GL**: sustituir GLEW por `bismuth::gles::loadApi(api, eglGetProcAddress)`; las funciones núcleo de ES 3.1 (`glDispatchCompute`, `glMemoryBarrier`, `glBindBufferBase`…) vienen de `<GLES3/gl31.h>`.
4. **Shaders**: quitar la ruta glslang/SPIR-V y usar `buildShaderSource(Flavor::ES310, texto, lector)` (ya activa los vértices expandidos) → `glShaderSource` → `glCompileShader` → `glLinkProgram`. `glShaderStorageBlockBinding` / `glGetProgramResourceIndex` no hacen falta: los bindings vienen de `layout(binding = N)`.
5. **Buffers (cambian respecto a escritorio)**:
   - Binding 9: reservar `capacidadEnTriángulos × 3 × sizeof(OutVertex)` bytes (`OutVertex` está en `shared.h`, 32 B) en lugar del buffer de índices `uint`. Comprobar `caps.maxTrianglesInOutputBuffer()`.
   - El buffer de vértices estáticos (binding 8) hay que enlazarlo también al **compute** (en escritorio solo se enlaza para dibujar).
   - No crear los buffers `RawSprite` (bindings 12–14) en Android.
6. **Dibujo**: `drawer.setExpandedVertexBuffer(bufferDeVértices)` una vez; tras el dispatch `glMemoryBarrier(bismuth::gles::barrierBeforeDraw)`; `glBindBuffer(GL_DRAW_INDIRECT_BUFFER, comandos)`; `drawer.drawTriangles(nGrupos)` (sustituye a `glMultiDrawArraysIndirect` y gestiona el VAO). `baseInstance` de los comandos debe ser 0. Si el binario usa `glMultiDrawElementsIndirect`, hay que hacer el equivalente con `glDrawElementsIndirect` (el header solo cubre `Arrays`).
7. **Arranque**: `queryCapabilities(api)`; si `!usable`, registrar `problem` y desactivar optiun. Registrar siempre `renderer`, límites y `multiDrawIndirect` (sirve para informes de errores).
8. **Work groups**: sin OpenCL, usar `recommendedWorkGroupCount(caps, ajuste_gpu_core_count)`. Para tu G52 MC2 da 80 grupos.
9. **Teclas F4/F8/F9** (vista de overdraw, activar/desactivar, herramientas de debug): sin teclado no hay forma de usarlas → pasarlas a ajustes del `mod.json` (ya existe `enabled`).
10. Restaurar el estado de GL que toque el mod (programa, blending, texturas) como hace la versión de escritorio; el VAO lo restaura el `IndirectDrawer`.
11. Revisar cualquier llamada que no exista en ES 3.1; por ejemplo `glObjectLabel` aparece en el DLL.

## Renombrar a optiun

```
python3 tools/rename_optiun.py mod.json --developer TuNombre --about about.md
```
Deja `id = tunombre.optiun`, `name = optiun`, `developers = [TuNombre, IliasHDZ]`, añade `gd.android` y un aviso de crédito en `about.md`; no toca ajustes, resources, dependencias, enlaces ni licencia. Opcional: en el código hay dos cadenas de ID de nodos (`iliashdz.bismuth/renderer` y `iliashdz.bismuth/{}-{}`) que no hace falta cambiar para que funcione, y `project(Bismuth …)` en el CMake.

## Cómo compilarlo cuando la integración esté hecha

1. **No uses «Fork»** (los forks de repos públicos son públicos). Clona el repo y súbelo a un repositorio **nuevo y privado**.
2. Copia `resources/`, `src/android/`, `tools/` y `.github/` encima y aplica la lista anterior.
3. En GitHub: *Actions → Build Bismuth (Android) → Run workflow* → descarga el artefacto «Build Output» (el `.geode`).
4. Ábrelo con el Geode Launcher en el móvil. Uso personal; no lo compartas.

## Riesgos conocidos

- **Un comando de dibujo por work group** (≈ 2,5 × carriles de la GPU). Sin `GL_EXT_multi_draw_indirect` eso es una llamada GL por grupo; el header lo limita a 128 en ese caso (cifra heurística, a ajustar en el dispositivo).
- `local_size_x = 1`: cada work group usa una sola invocación; en una GPU con warps de 8 como la G52 aprovecha una fracción de los carriles. Es diseño del autor y no lo cambié para no alterar el funcionamiento; probablemente no sea el cuello de botella en niveles normales (estimación mía, no medida).
- `estimateGpuCoreCount` solo reconoce Mali (`MPn`/`MCn`, con carriles por núcleo según modelo); en el resto usa 256 por defecto. Ajusta «GPU core count».
- 96 B por triángulo en el buffer de salida (ver arriba); los niveles enormes pueden no caber y tendrían que quedarse en vanilla.
- GD en Android puede crear un contexto EGL de versión 2; casi todos los drivers devuelven uno 3.x compatible, pero `queryCapabilities` lo comprobará.
- Los compiladores de Mali pueden tener bugs o límites que llvmpipe no reproduce: la primera prueba en tu móvil puede dar sorpresas.

## Reproducir las pruebas

```
cd tests && ./run_tests.sh      # necesita gcc, g++ (C++20), python3 + numpy, Mesa con EGL/GLES (llvmpipe). Sin GPU.
```

## Fuentes

- Arm Community, Mali-G78 devuelve 0 en `GL_MAX_VERTEX_SHADER_STORAGE_BLOCKS` y explicación de Arm: https://community.arm.com/support-forums/f/graphics-gaming-and-vr-forum/52064/do-you-have-a-plan-to-support-ssbo-at-vertex-shader-on-opengl-es
- Arm Community, Mali-G71: «el límite soportado por Mali es cero»: https://community.arm.com/forums/f/mobile-graphics-and-gaming-forum/13645/can-a-mali-g71-use-a-ssbo-in-a-vertex-shader
- Estadística de límites SSBO en dispositivos ES 3.1+ (gpuinfo.org): https://github.com/gpuweb/gpuweb/issues/4721
- Helio G85 = Mali-G52 MC2: https://handwiki.org/wiki/Mali_(GPU)

## Siguiente paso

Para hacer el parche real del C++ (puntos 3–11) necesito leer `src/`: abre https://github.com/iliasHDZ/Bismuth en el navegador, *Code → Download ZIP* (en el móvil, activa «Sitio para ordenador» si no ves el botón) y súbelo al chat.

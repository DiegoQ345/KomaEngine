# 08-175AM — Corrección de semántica de Socket Offset

## Semántica elegida

`EvaluateSocketGlobalTransform` descompone `boneGlobal` en TRS (`boneT, boneR, boneS`) y compone el socket así:

- **LocalPosition**: desplazamiento en ejes locales del hueso, orientado por la rotación del hueso, **sin** ser escalado por la escala heredada del rig. `worldPos = boneT + boneR * LocalPosition`.
- **LocalRotation**: relativa a la orientación del hueso. `worldRot = normalize(boneR * LocalRotation)`.
- **LocalScale**: compuesta con la escala heredada del hueso (se preserva herencia de escala). `worldScale = boneS * LocalScale`.

Resultado: `T(worldPos) * R(worldRot) * S(worldScale)`. La escala heredada (`boneS`) se conserva en la matriz resultante (no se elimina indiscriminadamente); `RigidAttachment` mantiene su política previa de usar pos+rot para el attachment.

## Causa matemática y corrección

- **Causa (demostrada en 08-175AL):** la implementación previa hacía `socketGlobal = boneGlobal * socket.LocalTransform()` = `Tb*Rb*Sb * Tl*Rl*Sl`. El término `Sb` (escala heredada FBX, ~100 en Yanagi) multiplicaba `Tl` (`LocalPosition`), amplificando y desorientando offsets pequeños (p. ej. hip `(0,-5,-10)` → `(-1000.001,104.649,-501.048)`; back `(0,10,-12)` → `(-1200.001,295.922,986.295)`). `hand.right` no se veía afectado porque su offset era cero.
- **Corrección (mínima):** en `Engine/Rig/SkeletonSocket.hpp`, `EvaluateSocketGlobalTransform` descompone `boneGlobal` (TRS, mismo criterio que `RigidAttachment::Detail::DecomposeTRS`) y aplica la fórmula anterior: rotación sí orienta el offset, escala heredada no lo amplifica, escala heredada sí se conserva en el componente de escala. `LocalTransform()` no se modifica (sigue representando el TRS local del socket).

## Archivos modificados

- `Engine/Rig/SkeletonSocket.hpp` — nueva composición TRS en `EvaluateSocketGlobalTransform` + helper de descomposición local; comentario de semántica.
- `Tests/Pure/Rig/skeleton_socket_test.cpp` — casos 08-175AM añadidos.
- `Engine/Core/Application.cpp` — **sin cambio neto** (instrumentación temporal de validación runtime añadida y eliminada).

No se modificaron: FBX/datos Yanagi, jerarquía/nombres/matrices del rig, importer, pipeline de animación, GPU skinning, shaders, offsets/rotaciones de la demo, ni arquitectura/dependencias.

## Pruebas añadidas y resultados

`Tests/Pure/Rig/skeleton_socket_test.cpp` (`TestScaleInheritanceSemantics_08_175AM`), con tolerancia explícita `eps=1e-3` (pos/escala/rot):

1. Hueso con escala heredada uniforme 100 + offset no nulo (`(0,-5,-10)`): posición no amplificada `(0,91.079,-11.124)`, escala heredada preservada `(100,100,100)`. **OK**.
2. Hueso con escala 1 + mismo offset: mismo offset mundial. **OK**.
3. Offset cero + escala 100 (caso hand.right): posición igual al hueso, escala heredada preservada. **OK**.
4. Rotación del hueso (+90° Z) + escala 100 + offset local: offset sigue orientación local (no escalado por 100). **OK**.
5. `LocalRotation` + `LocalScale` con hueso rotado/escalado: `pos = boneT + boneR*lp`, `rot = normalize(boneR*localR)`, `scale = boneS*localS`. **OK**.
6. Escala no uniforme heredada `(100,50,25)`: offset no amplificado, escala no uniforme preservada. **OK**.

Resultado: `KomaEngineSkeletonSocketTests` **1/1 Passed**.

## Build / CTest / validación runtime

- `cmake --build --preset windows-debug` — **OK**.
- `ctest --test-dir build/debug --output-on-failure` — **100% tests passed, 0/41 failed**.

Validación runtime real (`KOMA_RIGID_ATTACHMENT_DEMO=1`, ejecución de demo, captura de evaluación de sockets con la corrección; instrumentación temporal eliminada):

| Socket | evalT (model space) antes | evalT después (corregido) | lectura |
|---|---|---|---|
| `hand.right` | `(-40.108,102.996,-4.983)` | `(-40.108,102.996,-4.983)` | sin cambio (offset cero) |
| `back` | `(-1200.001,295.922,986.295)` | `(-12.000,124.044,11.331)` | offset pequeño/orientado cerca de Spine2 |
| `hip` | `(-1000.001,104.649,-501.048)` | `(-10.000,96.164,-6.123)` | offset pequeño/orientado cerca de Pelvis |

Comprobado: los offsets ya no producen desplazamientos desproporcionados. No se realizó confirmación visual humana interactiva (teclas 1/2/3) por limitación de automatización GLFW; la evaluación real de los 3 sockets en el runtime de demo sí se ejecutó.

## Limitaciones / no validado

- Sin validación visual interactiva humana en demo (solo evaluación runtime capturada).
- La descomposición TRS asume matriz sin shear (misma suposición que `RigidAttachment` ya usa); shear no validado.
- `RigidAttachment` sigue descartando la escala del socket evaluado por diseño propio (no cambiado).
- No se tocaron offsets/rotaciones de demo ni datos de Yanagi. No se crearon commits.
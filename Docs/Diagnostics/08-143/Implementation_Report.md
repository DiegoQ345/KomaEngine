# 08-143 — Adaptador .bvh

## Estado

**08-143 cumple su criterio de aceptación** dentro del alcance implementado: parser BVH jerárquico/canales/frame time, conversión de canales a rotaciones locales respetando orden declarado, root motion, adaptación a MotionClip con mapeo semántico explícito, y pruebas numéricas Euler XYZ/ZXY. Validado en Debug/Release CTest.

## Arquitectura elegida

- **Representación intermedia BVH (`BvhClip/BvhNode`)** en `Engine/MotionIO/BvhTypes.hpp`: preserva jerarquía completa, nombres, parent/child, offsets, End Sites, canales originales, orden de canales, ChannelOffset, frame count, frame time, frame data plano.
- **Parser (`BvhParser.*`)**: parsea HIERARCHY/MOTION a `BvhClip`. Sin dependencias externas.
- **Conversión (`BvhImport.*`)**: `ImportBvhClip/ImportBvhFile` produce `BvhImportResult` con `BvhClip` fuente, `MotionClip` proyectado, `UnmappedNodes`, `Warnings`.
- **Adapter MotionIO (`BvhMotionSourceAdapter.hpp`)**: implementa `IMotionSourceAdapter`; `ReadDetailed()` expone resultado rico.

### Decisión MotionClip/hierarchy
`MotionClip` identifica joints por `MotionJointId = SemanticRoleKey` y no tiene jerarquía/offsets/canales BVH. No se modificó su contrato. Se usa separación clara:
- BVH intermedio: conserva toda la información BVH.
- MotionClip: proyección parcial con root motion y solo joints mapeados explícitamente por nombre->SemanticRoleKey. Sin inferencia automática. Nodos no mapeados/End Sites se reportan en `UnmappedNodes/Warnings`.

## Parser

- Soporta `HIERARCHY`, `ROOT`, `JOINT`, `End Site`, `OFFSET`, `CHANNELS`, `MOTION`, `Frames:`, `Frame Time:`.
- Valida: token esperado, offset presente, channels presentes, cantidad de canales (1..6), canal conocido, frame count no negativo, Frame Time > 0 finito, valores finitos, frames truncados/incompletos, datos trailing inesperados.
- Errores incluyen contexto (`source:line`) y, cuando aplica, frame/canal/nodo.

## Jerarquía y End Site

- Cada nodo conserva nombre, índice, parent, children, offset local, canales declarados, IsEndSite, ChannelOffset.
- End Site se parsea y conserva como nodo estructural sin canales de animación.

## Canales y Euler

- Se soportan X/Y/Zposition y X/Y/Zrotation.
- Orden de canales se conserva y se respeta exactamente en composición: `M = R1(a1) * R2(a2) * R3(a3)` en el orden declarado.
- Ángulos BVH (grados) convertidos a radianes (`BvhDegreesToRadians`). Rotaciones locales convertidas a `glm::quat` via matriz; normalizadas.
- No se asume XYZ fijo.

## Root motion

- Canales de posición/rotación del ROOT se convierten a `MotionClip.Root` (MotionRootSample). Offset no se trata como animación. No se aplica doble desplazamiento. No se convierte a global automáticamente.

## Tiempo y frames

- `timestamp = frameIndex * FrameTime`. Timestamps estrictamente crecientes (por construcción y validados por MotionValidation). Duración coherente con frames/frameTime. FPS derivable como `1/FrameTime`.

## Capacidades

- `HasTimestamps`, `HasRootPosition/HasRootRotation` según canales reales presentes/importados. `HasJointPositions/HasJointRotations` reflejan lo realmente presente en el MotionClip proyectado (joints mapeados). Sin confianza, sin coordenadas/unidades asumidas. Datos ausentes != cero.

## Mapping semántico y limitaciones

- Solo asociaciones explícitas `JointNameToId`. No auto-mapping. Root BVH no se mapea como SemanticRoleKey; se representa en `MotionClip.Root`.
- Nodos BVH no mapeados se reportan en `UnmappedNodes` y `Warnings`; no se descartan silenciosamente en el intermedio.
- End Sites y jerarquía completa solo en `BvhClip` intermedio.

## Pruebas y resultados

- `Tests/Pure/MotionIO/bvh_motion_io_test.cpp` registrado como `KomaEngineBvhMotionIOTests`.
- **Parser/sintético**: jerarquía padre/hijo, nombres, offsets, orden/tipos de canales, End Sites, frame count, frame time, channel count, frame data, timestamps.
- **Import/conversión**: root pos/rot, rotaciones locales mapeadas, capabilities, unmapped reportado, warnings, adapter Read/ReadDetailed, MotionValidation OK.
- **Euler numérico**: XYZ y ZXY con rotaciones no triviales 3 ejes; equivalencia de pose (q/-q y matriz) con par precomputado `XYZ(30,-20,45)deg == ZXY(42.180779...,8.285726...,-34.676049...)deg`; ortonormalidad, det +1, sin reflexión; conversión deg/rad; orden diferente con mismos valores produce resultado diferente.
- **Negativos**: vacío, inexistente, jerarquía incompleta, canal desconocido, frame truncado/valor faltante, Frame Time inválido, NaN/no finito, frame count incompatible.
- **Debug build**: OK. **Debug CTest**: 10/10 PASS.
- **Release build**: OK. **Release CTest**: 10/10 PASS.

## Dependencias añadidas

- Ninguna dependencia externa nueva. Parser propio en MotionIO.

## Limitaciones restantes

- No retargeting, no IK, no inferencia semántica, no corrección automática de convenciones, no GLB, no editor visual.
- MotionClip no representa jerarquía BVH completa; proyección parcial por diseño.
- La prueba Euler de equivalencia usa par precomputado (válido y exacto dentro de tolerancia); no implementa descomposición Euler general.
- Parser tolera separación whitespace/newlines en datos de motion; la detección de "extra valores por frame en la misma línea" se delega a validación de cuenta total/trailing data.

## Conclusión

**08-143 cumple su criterio de aceptación**: parsea jerarquía/offsets/canales/orden Euler/frame time, convierte rotaciones locales respetando orden declarado, convierte root motion, importa BVH sintético conservando jerarquía y frames (intermedio) y proyecta a MotionClip con mapeo explícito, y demuestra numéricamente equivalencia XYZ/ZXY con tolerancia, ortonormalidad, det +1 y sin reflexión.

# 08-148 — Inspección y corrección manual del movimiento importado

## Estado

**EN PROGRESO (no COMPLETADA).** El modelo de edición no destructiva, operaciones core, tests automatizados, builds/CTest Debug+Release y verificación de integridad hash están implementados y validados. La validación visual manual completa en viewport no pudo ser certificada por este agente (entorno sin inspección visual GUI); se ejecutó App con clip BVH real, cargó el clip y el hash del archivo origen permaneció idéntico.

## 1. Auditoría previa y decisiones

- **Editor/viewport**: no existe módulo `Engine/Editor` ni ImGui. El App usa GLFW + OpenGL + `DebugLineRenderer` en `Application.cpp` monolítico. No se introdujo dependencia nueva ni reorganización general del Editor.
- **Representación esqueleto fuente**: `MotionClip` no contiene jerarquía; se visualizan puntos/articulaciones presentes por frame. Conexiones solo si se proporcionan explícitamente (no inferidas). Para BVH la jerarquía existe en import, pero no se propaga a MotionClip genérico en esta tarea (limitación documentada).
- **No destructivo**: `MotionEditLayer` referencia `shared_ptr<const MotionClip>` + operaciones; `ApplyMotionEditLayer` produce clip derivado en copia. No se modifica fuente.
- **Integridad**: SHA-256 propio (sin deps externas) en `MotionIO/MotionEdit.cpp`, `ComputeSha256File`. Verificación antes/después sobre archivo real.

## 2. Archivos creados/modificados

- **Creados**: `Engine/MotionIO/MotionEdit.hpp`, `Engine/MotionIO/MotionEdit.cpp`, `Engine/Renderer/OpenGL/MotionClipDebugDraw.hpp`, `Tests/Pure/MotionIO/motion_edit_test.cpp`, `Docs/Diagnostics/08-148/Implementation_Report.md`.
- **Modificados**: `Engine/MotionIO/CMakeLists.txt`, `Tests/CMakeLists.txt`, `Engine/Core/Application.cpp` (integración mínima env-driven), `Engine/Platform/Input/Input.hpp`, `Engine/Platform/Input/Input.cpp` (teclas I/P/R/T/Y/U).

## 3. Modelo de edición

- **Source MotionClip**: `shared_ptr<const MotionClip>` inmutable.
- **MotionEditLayer**: `Source`, `SourcePath`, `SourceSha256`, `Trim` (start/end inclusive, enabled), `GlobalTransform` (translation, rotationEulerDegrees, flags), `Mirror` (enabled, plane normal+d, swap pairs explícitos), `IgnoredFrames` (índices fuente), `Notes`.
- **Edited MotionClip**: resultado de `ApplyMotionEditLayer` sobre copia; valida con `ValidateMotionClip`; falla sin mutación parcial.
- **Operaciones explícitas**: `TrimMotionClip`, `ApplyGlobalTransformToMotionClip`, `MirrorMotionClip`, `ApplyMotionEditLayer`. Restauración: reset de capa/reconstrucción desde source.

## 4. Operaciones disponibles

- Recorte por rango de frames (inclusivo), preserva timestamps; opción rebasing documentada (`RebaseTimestampsToZero`).
- Offset traslación XYZ aplicado a posiciones joint/root.
- Rotación global Euler XYZ explícito (orden X,Y,Z => R=Rz*Ry*Rx), internamente quat normalizado; aplicada a posiciones y rotaciones root/joint.
- Espejo izquierda-derecha: plano configurable (`dot(n,p)+d==0`), reflexión Householder `M=I-2nn^T` (det=-1). Posiciones reflejadas; orientaciones `R'=M*R*M` (det +1), normalizadas. Swap L/R solo por mapping explícito; joints sin mapping preservan identidad y se reportan.
- Frames ignorados: índices fuente, excluidos al aplicar; índices inválidos rechazados.

## 5. Visualización del esqueleto fuente

- `MotionClipDebugDraw.hpp`: dibuja markers por joint/root con `DebugLineRenderer`, ejes, conexiones solo si se pasan explícitamente.
- App: modo mínimo activado por `KOMA_MOTION_INSPECT_FILE` (BVH). Teclas: I toggle, P play/pause, Left/Right step, T trim start, Y trim end+apply, U offset +X 0.1, R reset layer. Sin ImGui/paneles completos.
- Limitación: sin jerarquía en MotionClip genérico => solo puntos/ejes/root; sin confidence/outliers overlay visual completo; sin selector de archivos GUI; sin undo stack completo de UI (reset de capa sí).

## 6. Resultado de pruebas

`KomaEngineMotionEditTests` — **36 checks, 0 failed**.

- Inmutabilidad source, apply sobre copia, trim válido/invalid/single/rebase timestamps, offset XYZ, rotación Y90 + quat normalizado, mirror reflejado+swap explícito + unmapped reportado + doble mirror restaura, ignored frames remove/count/invalid, determinismo, no mutación en fallo, SHA-256 hash calculado/longitud/igual tras edición en memoria/archivo diferente distinto.

## 7. Builds y CTest Debug/Release

- **Debug build**: PASS. **Debug CTest**: **15/15 PASS** (incluye `KomaEngineMotionEditTests`).
- **Release build**: PASS. **Release CTest**: **15/15 PASS**.

## 8. Validación visual manual

- Ejecutada App Debug con `KOMA_MOTION_INSPECT_FILE=C:\Users\Diego\AppData\Local\Temp\opencode\koma_08_148_test.bvh` (BVH real 5 frames). Proceso salió con código 0; log contiene carga BVH y hash. **No se pudo certificar visualmente por el agente** (sin inspección GUI). Se requiere validación humana en viewport para completar criterio.
- Evidencia automatizable: App cargó clip, no crash, exit 0.

## 9. SHA-256 antes/después

- Archivo: `C:\Users\Diego\AppData\Local\Temp\opencode\koma_08_148_test.bvh`
- SHA-256 antes: `c341760669a668088d140706ef5b96b1117c0ac6bedce8b220cf357faeb7bbcd`
- SHA-256 después: `c341760669a668088d140706ef5b96b1117c0ac6bedce8b220cf357faeb7bbcd`
- **Iguales = True**. Archivo origen no modificado.

## 10. Limitaciones pendientes

- No hay Editor/ImGui; controles son teclado/env, sin paneles de inspección completos.
- Visualización sin jerarquía para MotionClip genérico (solo puntos); BVH/GLB hierarchy no se renderiza como conexiones en esta ruta mínima.
- No hay overlay completo de confidence/outliers/reconstruidos en viewport (datos existen en MotionClip/08-147, falta UI).
- No hay undo/redo stack UI completo; hay reset de capa.
- No hay export UI ni protección GUI de sobrescritura; la API evita mutar fuente y el hash lo demuestra.
- Validación visual humana pendiente para declarar COMPLETADA.

## 11. Confirmación

- **No se implementó retargeting ni IK.**
- **Sin commits.**

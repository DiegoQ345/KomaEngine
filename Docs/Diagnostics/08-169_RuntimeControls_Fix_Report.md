# 08-169 — Diagnóstico y corrección de controles del modo visual temporal

**Fecha:** 2026-12-07  
**Tipo:** Diagnóstico/corrección mínima (modo temporal `KOMA_YANAGI_DEFORMATION_DEMO`)  
**Ámbito:** `Engine/Core/Application.cpp` únicamente

## 1. Síntoma reportado

Al ejecutar:

```powershell
$env:KOMA_YANAGI_DEFORMATION_DEMO='1'
.\build\debug\App\App.exe
```

La app abría y mostraba Yanagi, pero `1-6` y `R` no producían cambios visibles.

## 2. Auditoría

### Activación (env var)
- Lectura: `std::getenv("KOMA_YANAGI_DEFORMATION_DEMO")` comparada con `"1"` (antes del bucle). Correcta.
- La variable se evalúa al iniciar el proceso (antes de `while (!window.ShouldClose())`).
- Si la variable no llega al proceso, el modo NO se activa (y no hay log `[08-169] Diagnostic mode ACTIVE`).

### Flujo de poses
- 6 poses construidas (Bind/ArmsRaised/LeftElbowFlexion/RightElbowFlexion/KneeFlexion/TorsoBendTwist) — sin cambios en rotaciones ni mapeo.
- `CaptureBindPose` + `ApplySemanticPoseToRig` + `BuildSkinningData` + `ModelRenderer::UpdateSkinningData` ejecutados en init (BindPose) y en cada pulsación.
- `anticipationReady=false` cuando el demo está activo, para evitar que la ruta de anticipación pise la paleta.

### Teclado
- `window.PollEvents()` se ejecuta al inicio de cada iteración del bucle (`while (!window.ShouldClose())`).
- La lectura directa GLFW (`glfwGetKey` sobre `window.GetHandle()`) se ejecuta dentro del bucle, después de `PollEvents()`/`input.Update()`. Ubicación correcta.
- Se usa transición de estado (`just pressed`) con variables `static` para evitar repetición continua.
- No hay conflicto de sobreescritura por frame: no existe `BuildSkinningData/UpdateSkinningData` por frame en el bucle; `rebuildAnticipation()` solo se llama cuando `anticipationStateChanged` y además retorna si `!anticipationReady`.
- `R` también lo lee el bloque de inspección de motion (08-148), pero ese bloque está gated por `motionInspectActive && motionInspectSource`; no sobreescribe skinning.

## 3. Causa raíz (más probable, basada en evidencia de código/entorno)

**No se pudo reproducir un fallo de código en la ruta de teclado/paleta con evidencia directa** (no hay captura de consola fiable en este entorno porque el proceso se terminó forzadamente y el stdout no se flushó). El flujo de código es correcto:

`PollEvents -> (frame) glfwGetKey(just pressed) -> yanagiApplyPose -> ApplySemanticPoseToRig -> BuildSkinningData -> UpdateSkinningData -> (mismo frame) Draw`.

La causa más probable del síntoma observado por el usuario es una de estas, no distinguibles sin el log:
1. **Modo no activado en el proceso realmente ejecutado** (variable no heredada en esa sesión/lanzamiento). Antes no había log explícito de activación visible con prefijo `[08-169]`.
2. **Tecla no detectada por foco/ventana** (menos probable: la app mostraba Yanagi). 
3. **Falta de feedback**: antes no había logs de “key detected / pose applied”, imposibilitando distinguir (1)-(3).

No se encontró un punto en el bucle que sobreescriba la paleta cada frame.

## 4. Corrección aplicada (mínima)

Archivo: `Engine/Core/Application.cpp` (solo bloque TEMP 08-169).

- Instrumentación clara (sin spam por frame):
  - `[08-169] KOMA_YANAGI_DEFORMATION_DEMO=<valor>` cuando la variable existe.
  - `[08-169] Diagnostic mode ACTIVE` al activar.
  - `[08-169] Poses ready: 6 ...` tras construir poses.
  - `[08-169] Key detected: <k>` en transición de tecla.
  - `[08-169] Pose applied: <name> (...)` con métricas (applied/twist/correctives/nanInf/paletteOk/ok).
  - `[08-169] ERROR: ...` en fallo de apply/paleta/ReferencePose.
- Teclado: mantiene lectura directa GLFW, `just pressed`, después de `PollEvents()`, sobre `window.GetHandle()`; añade comprobación de foco (`GLFW_FOCUSED`) antes de leer teclas.
- Sin cambios en poses, rotaciones, mapeo semántico, applier, deformable pose, skinning, renderer, shaders, input system, assets.

## 5. Confirmación de activación / detección

- **Activación:** confirmable por log `[08-169] Diagnostic mode ACTIVE` + `[08-169] Poses ready: 6` + `Pose applied: BindPose (key=init...)`.
- **Detección de tecla:** confirmable por log `[08-169] Key detected: N` seguido de `[08-169] Pose applied: ...`.
- **Ejecución realizada aquí:** App Debug lanzada con `KOMA_YANAGI_DEFORMATION_DEMO=1` (working dir repo) permaneció ~10 s sin crash y fue terminada manualmente. La salida de consola no se pudo capturar por terminación forzada (buffers no flush). **La confirmación visual/log en consola del usuario queda pendiente.**

## 6. Compilación

- `cmake --build --preset windows-debug` — **OK**.
- `cmake --build --preset windows-release` — **OK**.
- Modo aislado por variable de entorno `KOMA_YANAGI_DEFORMATION_DEMO=1` (sin efecto cuando no está definida).

## 7. Cómo probar (manual)

PowerShell (misma sesión):
```powershell
$env:KOMA_YANAGI_DEFORMATION_DEMO='1'
.\build\debug\App\App.exe
```

Verificar en consola:
- aparece `[08-169] Diagnostic mode ACTIVE` y `Pose applied: BindPose (key=init...)`.
- al pulsar `2` aparece `Key detected: 2` y `Pose applied: ArmsRaised ...`.
- `R` restaura BindPose. `ESC` sale.

Si NO aparece `Diagnostic mode ACTIVE`, la variable no llegó al proceso (revisar sesión/comando).

## 8. Pendiente

- Inspección visual humana de las 6 poses (08-169 sigue pendiente).
- Si con los logs se confirma “key detected + pose applied” pero no hay cambio visual, el siguiente punto de auditoría es la ruta de upload/draw del `ModelRenderer` (no se modificó en esta corrección).
- Retirar el bloque TEMP 08-169 cuando el usuario confirme la inspección.

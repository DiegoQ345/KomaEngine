# 08-161 — Validación visual: SemanticPose sobre Yanagi

**Fecha:** 2026-12-07  
**Tipo:** Demo visual / diagnóstico (aislada, env-gated)  
**Estado:** demo implementada; validación sintética realizada; **validación real con clip de Yanagi NO satisfecha (no existe clip compatible)**

## 1. Auditoría de recursos (Fase 1)

### Modelo
- `Assets/Models/Yanagi/Yanagi.fbx` (presente).
- Importación real (ModelImporter/Assimp): `nodes=251`, `bones=225`, `animations=0`.
- Esqueleto Bip001 (ej.: `Bip001`, `Bip001 Pelvis`, `Bip001 L/R Thigh/Calf/Foot`, `Bip001 L/R UpperArm/Forearm/Hand`, `Bip001 Spine`, `Bip001 Head`).

### Clips/animaciones
- Yanagi.fbx: **0 animaciones**.
- Yanagi.dae / YanagiNoMorphs.dae: presentes, no usados como fuente de clip en esta demo (no se asumió compatibilidad).
- Otros assets animados en repo: `Assets/Models/bake3d-person-walk.fbx`, `Assets/Models/bake3d-person-animated.glb` (rig/personaje distinto, no compatible con el rig de Yanagi), `Assets/Models/2B/2Brig.fbx` (personaje distinto).
- **No se encontró ningún clip compatible con el rig de Yanagi (225 huesos) en Assets.**

### Conclusión de compatibilidad
- No existe clip compatible reutilizable directamente para Yanagi.
- No se fabricó animación ni se presentó un clip de otro rig como si fuera de Yanagi.
- Se documenta el recurso faltante: un clip/animación compatible con el rig Bip001 de Yanagi (o un asset animado del mismo rig) para validación visual real.

## 2. Demo implementada (Fase 2)

### Activación (aislada, no permanente)
- Variable de entorno: `KOMA_SEMANTIC_EXTRACT_DEMO=1`
- Launchers:
  - `Tools/RunSemanticExtractDemoDebug.cmd`
  - `Tools/RunSemanticExtractDemoRelease.cmd`
- Los launchers establecen la env var solo para el proceso hijo, usan cwd=repo root, detectan `App.exe` existente y no bloquean la terminal.

### Qué muestra
- Modelo Yanagi cargado por la App (ya existente en la escena).
- Mensaje explícito en log: no hay clip real compatible de Yanagi; se usa clip sintético de diagnóstico (etiquetado).
- Perfil semántico de demo (mapeo explícito por nombres de hueso Bip001 reales, resueltos por path único de nodo): Hip/Knee/Ankle/Shoulder/Elbow/Wrist (L/R) + Spine/Head (Center).
- Clip sintético (SYNTHETIC_DIAGNOSTIC_NOT_REAL_YANAGI_CLIP, 2s, loop por módulo): rota Forearm L/R, Calf L/R, Spine (solo para diagnóstico de extractor; **no es animación real de Yanagi**).
- Evaluación cada frame: `AnimationEvaluator` + `RigSemanticPoseExtractor` -> `SemanticPose` -> reconstrucción (`ApplySemanticLocalDelta`) -> comparación angular.

### Controles
- `Space`: pausar/reanudar reproducción sintética.
- `Down`: reiniciar tiempo.

### Visualización
- Marcadores de debug (DebugLineRenderer) en posiciones de nodos de roles mapeados (color indica rol animado/no animado por canal; rojo si error > 1°).
- Logs periódicos (1s) con tiempo, roles resueltos/ausentes, error angular máximo/medio y detalle por rol (ANIMATED / no-clip-channel / MISSING), más estado de integridad de bind/reference.

## 3. Comparación de poses (Fase 3)

- Pose convencional: `AnimationEvaluator` sobre el clip sintético (tracks locales).
- Extracción: `RigSemanticPoseExtractor` (mismo modelo, misma ReferencePose bind capturada).
- Reconstrucción: `QposeLocal = QreferenceLocal * Qdelta` (`ApplySemanticLocalDelta`).
- Comparación: distancia angular entre cuaterniones (`SemanticPoseQuatAngleDegrees`) por rol.
- Se distingue: roles animados por canal, roles sin canal de animación, roles ausentes/no resueltos. Los ausentes no se contabilizan como error cero.

### Resultado sintético esperado/observado (por código + pruebas del extractor)
- Para roles válidos resueltos, la reconstrucción debe coincidir con la rotación local evaluada (error angular ~0°, objetivo < 1°). La demo lo reporta en runtime (max/mean y por rol).
- **No se ejecutó validación visual manual interactiva en este cierre** (la App se compiló; la ejecución visual queda para usuario).

## 4. Validación del bind pose (Fase 4)

- Antes de reproducir: se captura ReferencePose bind y se ejecuta una extracción en t=0; se compara el estado de locales de ReferencePose antes/después.
- Resultado en inicialización: `bind/reference intact after extraction` (comprobación en código; también se reporta en logs). No se modifica el modelo ni la ReferencePose original.

## 5. Comportamiento sin clip compatible (Fase 5)

- Se muestra claramente que no existe clip real compatible de Yanagi.
- No se inventa animación real ni se usa clip de otro rig como Yanagi.
- La prueba sintética está etiquetada explícitamente como sintética/diagnóstica.
- Recurso faltante para validación completa: clip compatible con rig Yanagi/Bip001.

## 6. Restricciones respetadas

- Reutilizados: `RigSemanticPoseExtractor`, `AnimationPlayer`/`AnimationEvaluator`, `ReferencePose`, `SkeletonProfile`.
- Sin duplicar evaluadores/extractores/retargeters.
- Sin modificar bind pose ni assets originales.
- Sin dependencias nuevas, sin reorganización de carpetas, sin cambios de roadmap, sin commits.
- Sin modificar `MobilityController` ni tareas anteriores.
- Sin IK/locomoción/física/blending adicional.

## 7. Verificación

### Build
- Debug (`windows-debug`): OK.
- Release (`windows-release`): OK.

### Tests
- CTest Debug: **28/28 PASS**.
- CTest Release: **28/28 PASS**.
- Test específico extractor: `KomaEngineRigSemanticPoseExtractorTests` 30/30 PASS (incluido en ctest).

### Ejecución demo
- Launchers creados. No se realizó inspección visual manual automatizada aquí.
- **Pendiente por usuario:** ejecutar launcher Debug/Release, confirmar visualmente Yanagi, controles play/pause/reset, logs de roles/errores y cierre de App.

## 8. Archivos

### Creados
- `Tools/RunSemanticExtractDemoDebug.cmd`
- `Tools/RunSemanticExtractDemoRelease.cmd`
- `Docs/Diagnostics/08-161_SemanticExtract_VisualValidation_Report.md`

### Modificados
- `Engine/Core/Application.cpp` (demo aislada env-gated + logs/marcadores; sin cambio de comportamiento por defecto)

## 9. Limitaciones / estado de validación

- **Demo visual implementada:** sí.
- **Validación sintética (extractor + comparación angular):** sí (automatizada por tests del extractor; demo reporta en runtime).
- **Validación real de Yanagi con clip compatible:** **NO cumplida / pendiente por recurso faltante** (Yanagi.fbx sin animaciones; no hay clip compatible en Assets).
- No se declara cumplido el criterio de "reproducir un clip compatible con Yanagi" porque no existe tal clip en el repo.

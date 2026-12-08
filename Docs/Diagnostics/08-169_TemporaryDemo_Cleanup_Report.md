# 08-169 — Limpieza de integración visual temporal

**Fecha:** 2026-12-07  
**Tipo:** Limpieza (post-inspección visual)

## Contexto

Se retiró el modo temporal de validación visual de Yanagi integrado en `Engine/Core/Application.cpp` para la inspección manual 08-169. La inspección visual fue realizada y confirmada por el usuario.

## Código temporal retirado (Application.cpp)

- Bloque de activación por env var `KOMA_YANAGI_DEFORMATION_DEMO=1` (lectura/log de activación).
- Construcción temporal del perfil semántico de 15 roles (BoneRef jerárquicos) y de las 6 poses de diagnóstico.
- Aplicación inicial de BindPose en modo demo y desactivación temporal de `anticipationReady` dentro del bloque demo.
- Lectura temporal de teclas `1-6` y `R` (GLFW directo, just-pressed, guard de foco) y logs `[08-169]`.
- Includes temporales añadidos para el demo (`DeformableRigPose`, `ReferencePose`, `SemanticPose`, `SemanticPoseApplier`, `SkeletonProfile`, `<cstdlib>`) y comentario TEMP.

## Código permanente conservado (sin cambios)

- `SemanticPoseApplier`, `DeformableRigPose`, `SemanticPose`, `ReferencePose`.
- `BuildSkinningData`, `ModelRenderer`, GPU skinning/shaders.
- `SkeletonProfile`, `TwistDistribution`, `CorrectiveBoneDriver`.
- Sistemas de animación/movilidad, `BoneInspector`, `SkinWeightDiagnostics`, Anticipation permanente.
- Pruebas unitarias existentes.
- Herramienta independiente `Tests/yanagi_visual_deformation_diag.cpp` (conservada).
- Controles normales de cámara/motor de `Application.cpp`.

## Archivos modificados

- `Engine/Core/Application.cpp` — retirada de la integración temporal 08-169; comportamiento normal restaurado.
- `Docs/Diagnostics/08-169_Yanagi_VisualDeformation_Report.md` — añadidos resultados de inspección visual humana y limitaciones vigentes.
- `Docs/Diagnostics/08-169_TemporaryDemo_Cleanup_Report.md` — este informe.

No se modificaron renderer, skinning, shaders, assets, bind pose, ni inverse binds.

## Diagnósticos/capturas conservados

- `Docs/Diagnostics/08-169/01_BindPose.bmp` ... `06_TorsoBendTwist.bmp` (conservados).
- Informes 08-169 previos conservados.

## Builds y pruebas

- `cmake --build --preset windows-debug` — **OK** (relink final de App OK; un intento previo falló por `App.exe` bloqueado por proceso residual del smoke test, no por compilación).
- `cmake --build --preset windows-release` — **OK**.
- `ctest --test-dir build/debug --output-on-failure` — **34/34 PASS**.
- `ctest --test-dir build/release --output-on-failure` — **34/34 PASS**.

## Confirmaciones

- Modo temporal `[08-169]` ya no existe en `Application.cpp` (sin marcadores/env var/handler residual).
- App compila en Debug y Release; pruebas verdes.
- No se modificó renderer ni skinning.
- No se eliminaron diagnósticos ni capturas.
- Sin commits.

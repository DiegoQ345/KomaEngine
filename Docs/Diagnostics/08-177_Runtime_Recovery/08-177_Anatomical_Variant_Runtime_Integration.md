# 08-177 — Integración Runtime de Variantes Anatómicas (Yanaji / Motion → Yanagi)

**Fecha:** 2026-12-11
**Tipo:** Integración en runtime detrás de flag (demo)
**Estado:** IMPLEMENTADO Y VALIDADO (builds Debug/Release, ctest 42/42, ejecución headless sin crash). Validación visual pendiente (requiere sesión interactiva).

---

## 1. Objetivo

Exponer en el ejecutable las tres variantes anatómicas reconstruidas offline (A = referencia,
B = anatómica IK, C = B estabilizada con SLERP r1 α=0.5) como demostración en vivo sobre el
modelo Yanagi, reutilizando el pipeline de retargeting existente. Sin modificar assets, sin
tocar otras demos, sin commits.

## 2. Activación

- Variable de entorno: `KOMA_ANATOMICAL_VARIANT_DEMO=1`
- Default: **OFF**. Sin la variable no se ejecuta ningún código del demo (solo un check de la
  variable al arranque; el resto de caminos quedan intactos). Verificado: ejecución sin la
  variable → 0 ocurrencias de `[08-177]` en el log.
- Interacción con `KOMA_YANAGI_SECONDARY_MOTION_DEMO` (08-173B): no hay exclusión mutua
  automática; si ambos flags están activos, ambos demos escriben skinning por frame y se pisan
  (gana el que escriba último). No se recomienda combinarlos. **Pendiente:** guard explícito.

### Controles (con el flag activo)

| Tecla | Acción |
|---|---|
| `1` | Variante A (Reference) |
| `2` | Variante B (Anatomical / 2-bone IK) |
| `3` | Variante C (Stabilized, SLERP r1) |
| `SPACE` | Pausa / reanuda |
| `R` | Reset a frame 0 |

## 3. Archivos modificados

| Archivo | Cambio |
|---|---|
| `Engine/Core/Application.cpp` | +442 líneas netas. Único archivo de producción modificado. |
| `Docs/Diagnostics/08-177_Runtime_Recovery/08-177_Anatomical_Variant_Runtime_Integration.md` | Este informe (nuevo). |

No se modificaron: shaders, FBX/GLB/NPZ/bin, `ModelRenderer`, tests, CMake, ni ningún otro módulo.
No se añadieron dependencias. No se hicieron commits.

## 4. Qué se añadió (resumen técnico)

Bloque `08-177 Anatomical Variant Runtime Demo` en `Application.cpp`, insertado tras el bloque
`END TEMP 08-173B` y antes del bucle principal:

- `AnatomicalVariantDemo177` (struct local): estado del demo (variante activa, tiempo,
  delta histórico por rol para sign-continuity + SLERP, rutas de nodos, transforms bind).
- Loader de binarios `Docs/Diagnostics/08-177_Anatomical_Reconstruction/variant_{a,b,c}.bin`
  (int32 `frameCount` + 12 arrays × `frameCount`×3 float32; orden L/R × Arm/Leg × anchor/mid/end).
  Resolución de ruta caminando hacia arriba desde el CWD (robusto a `build/release/App` o raíz repo).
  Validación: frameCount > 0, ≤4096, arrays completos, finitos. Los tres frames deben coincidir (194).
- `ReferencePose` capturada una vez (bind pose).
- Tabla de roles (`AnatomicalVariantSlot`): 8 roles semánticos → nodos Yanagi
  (Shoulder→`Bip001 L/R UpperArm`, Elbow→`Bip001 L/R Forearm`, Hip→`Bip001 L/R Thigh`,
  Knee→`Bip001 L/R Calf`), con hijo/secundario para reconstrucción (Elbow→Hand, Knee→Foot,
  Shoulder→secondary Hand, Hip→secondary Foot) para la estimación de twist por plano de flexión.
- Per frame (`avd177ApplyFrame`):
  1. `t += dt * speed`, con wrap al final del clip (duración nominal 6.4398 s ≈ 194 frames @ ~29.97 fps).
  2. Muestreo con interpolación lineal entre frames para los 12 joints de la variante activa.
  3. **Fix H4 (08-177N):** doble pasada. Pasada 0: Shoulder/Hip se resuelven primero; sus deltas
     se usan para componer el GLOBAL animado de esos nodos. Pasada 1: Elbow/Knee se resuelven con
     `ParentPoseGlobalRotation` = global **animado** del padre (nunca bind).
  4. `BuildSemanticPoseFromPositions` por pasada (reutiliza `PositionBasedRetargeter`).
  5. Sign continuity (`dot(prev, cur) < 0 → -cur`) + SLERP conservador (α = 0.5) por rol.
  6. `SemanticPose` final con los 8 deltas → `ApplySemanticPoseToRig` (reutiliza el applier estándar,
     con `ReferencePose` de bind) → `BuildSkinningData` → `ModelRenderer::UpdateSkinningData`.
  7. Log periódico cada ~2 s: variante, tiempo, `applied=N/8`, `diagNonOk=N`.

La convención de `SemanticPose` (QposeLocal = QrefLocal · Qdelta) y la composición TRS son las del
resto del motor; el demo no inventa convenciones nuevas.

## 5. Verificación

### Build
- `cmake --preset windows-debug` → **OK**
- `cmake --preset windows-release` → **OK**

### Tests
- Debug: **100% passed, 42/42**
- Release: **100% passed, 42/42**

### Ejecución real (ventana real, NVIDIA RTX 2060, OpenGL 4.6)
Con `KOMA_ANATOMICAL_VARIANT_DEMO=1` (Release y Debug):

```
[INFO] [08-177] loaded .../variant_a.bin (frames=194)
[INFO] [08-177] loaded .../variant_b.bin (frames=194)
[INFO] [08-177] loaded .../variant_c.bin (frames=194)
[INFO] [08-177] Anatomical variant demo ACTIVE (KOMA_ANATOMICAL_VARIANT_DEMO=1)
[INFO] [08-177] Controls: 1=Variant A, 2=Variant B, 3=Variant C, SPACE=pause/resume, R=reset
[INFO] [08-177] variant=A t=2.015  applied=8/8  diagNonOk=0
[INFO] [08-177] variant=A t=4.015  applied=8/8  diagNonOk=0
[INFO] [08-177] variant=A t=6.015  applied=8/8  diagNonOk=0
[INFO] [08-177] variant=A t=1.576  applied=8/8  diagNonOk=0   <- wrap/loop correcto
```

Sin la variable de entorno: cero líneas `[08-177]`, comportamiento idéntico al previo (run de 10 s,
cierre limpio de ventana, código de salida 0).

Conclusiones de la ejecución:
- Carga de binarios OK (paths resueltos desde CWD y desde raíz del repo).
- Los 8 roles se aplican cada frame (`applied=8/8`).
- `diagNonOk=0` en todas las muestras: ningún fallo de retargeter (sin DegenerateDistance, sin NaN/Inf).
- El bucle temporal envuelve correctamente (6.02 s → 1.58 s).
- Cierre limpio de la ventana en ambos builds.

## 6. Limitaciones / NO validado

1. **Sin validación visual.** El pipeline corre sin NaN y con la pose aplicada, pero no se ha
   verificado visualmente que la malla deforme de forma correcta/natural. Requiere sesión
   interactiva (o capturas automatizadas de frames) — queda **pendiente**.
2. **Teclas no probadas por automatización** (necesitan simular input de ventana). El cableado
   sigue el patrón edge-detection usado por el resto de demos; requiere prueba manual.
3. **Twist:** solo Shoulder/Hip tienen plano de flexión (secundario = mano/pie) → twist estimado.
   Elbow/Knee preservan el twist de referencia (limited, esperado).
4. **Variante C recomendada** para movimiento final (ya estabilizada offline); el smoothing en
   runtime (sign-continuity + α=0.5) es adicional y conservador.
5. **Mutual exclusion** con `KOMA_YANAGI_SECONDARY_MOTION_DEMO=1` no está forzada (ver §2).
6. **Unidades:** posiciones observadas en "mu" (unidades modelo ~cm); el retargeter usa
   direcciones normalizadas, por lo que la escala absoluta no afecta al swing. La orientación
   global (yaw) de la fuente MotionBERT vs. el facing de Yanagi no está validada visualmente.
7. `GlobalPoseRotation` intermedia por rol no se expone; solo se consume internamente para el
   padre animado (fix H4).

## 7. Incidente durante la sesión (transparencia)

`Engine/Core/Application.cpp` quedó en estado corrupto tras ediciones manuales previas
(bloques duplicados). El archivo fue restaurado **byte-idéntico a HEAD** antes de la integración
(verificado con `git diff HEAD` vacío) y la integración se rehízo con ediciones verificadas en
cada paso. No se perdió trabajo previo de usuario: el archivo ya estaba limpio en HEAD al inicio
de la sesión. Los archivos temporales de trabajo viven en `%TEMP%\opencode\`, no en el repo.

## 8. Pendientes

- Validación visual/interactiva (capturas o revisión manual) de variantes A/B/C.
- Decisión de producto: si el flag sigue siendo útil, considerar guard de exclusión mutua con
  `KOMA_YANAGI_SECONDARY_MOTION_DEMO`.
- Considerar promover la integración a una herramienta de QA si el demo resulta útil.

## 9. Referencias

- `Docs/Diagnostics/08-177_Runtime_Recovery/08-177_Runtime_Recovery_Audit.md` (auditoría y diseño previo)
- `Docs/Diagnostics/08-177_Anatomical_Reconstruction/08-177_Anatomical_Reconstruction_Experiment.md` (origen variantes A/B/C)
- `Docs/Diagnostics/08-177L/08-177L_Runtime_Integration_Report.md`, `08-177N/08-177N_Hierarchical_Propagation_Fix_Report.md` (diseño original e H4)

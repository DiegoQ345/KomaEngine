# 08-147 — Limpieza y corrección automática de datos

## Estado

**08-147 cumple su criterio de aceptación.** En el clip sintético de prueba con jitter (ruido aleatorio sobre movimiento sinusoidal 0.5 Hz, 90 frames @30fps), la desviación estándar de la aceleración se reduce **82.57%** (>=50%) sin desplazar el movimiento más del umbral configurable (**maxDisp 0.196 < 0.25**). Validado en Debug y Release.

## 1. Auditoría previa

- `MotionClip` representa posiciones/rotaciones/confidence como `std::optional` por sample; timestamps reales `double TimestampSeconds`; capabilities globales separadas de ausencia por sample/frame. Joints ausentes = no hay `MotionJointSample` con ese `Joint` en el frame o canal opcional vacío.
- 08-146 ya expone `NormalizeMotionUnits`, `NormalizeMotionBodyScale`, `ResampleMotionClip` con políticas deterministas y sin mutación parcial en fallo. 08-147 reutiliza `SlerpSafe`, `ValidateMotionClip`, `IsFinite`, `FindJoint`, `CollectJointPos/Rot` y el mismo patrón `MotionIOResult` copia+validación.
- No se modificaron adaptadores NPZ/BVH/GLB ni se duplicó normalización/resampling/importación.

## 2. Archivos creados/modificados

- **Modificados**: `Engine/MotionIO/MotionNormalization.hpp`, `Engine/MotionIO/MotionNormalization.cpp`, `Tests/CMakeLists.txt`.
- **Creados**: `Tests/Pure/MotionIO/motion_cleanup_test.cpp`, `Docs/Diagnostics/08-147/Implementation_Report.md`.

## 3. API y parámetros

```cpp
MotionIOResult<MotionSmoothResult> SmoothMotionClip(const MotionClip&, const MotionSmoothOptions& = {});
MotionIOResult<MotionGapFillResult> FillLowConfidenceGaps(const MotionClip&, const MotionGapFillOptions& = {});
MotionIOResult<MotionOutlierResult> RejectMotionOutliers(const MotionClip&, const MotionOutlierOptions& = {});
MotionQualityMetrics ComputeMotionQualityMetrics(const MotionClip&, const MotionClip* reference = nullptr);
```

- **SmoothMotionOptions**: `Filter` (OneEuro/ButterworthLowPass2), One Euro `MinCutoff/Beta/DerivativeCutoff/NominalFrequencyHz/MinConfidence`, Butterworth `CutoffHz/SampleRateHz/MaxIrregularDtRatio`, flags por canal/root, `SelectedJoints`.
- **GapFillOptions**: `MinConfidence`, `MaxGapDurationSeconds`, `FillStartGaps/FillEndGaps`, `FillPositions/FillRotations`, `SelectedJoints`.
- **OutlierOptions**: `Policy` (DetectOnly/MarkInvalid/InterpolateIfPossible), `MaxPositionVelocity/Acceleration`, `MaxLocalPositionDistance`, `RobustMadThreshold`, `MaxAngularVelocityRadPerSec`, `LocalWindow`, `SelectedJoints`.
- **Metrics/Results**: conteos de filtrados/reconstruidos/outliers, warnings, jitter/displacement antes-después.

## 4. Algoritmos y política

- **One Euro (principal)**: filtro adaptativo por escalar (x,y,z,w de quat) con `dt` real por timestamp; cutoff `minCutoff + beta*|dx|`. Soporta timestamps irregulares. Quats normalizados, hemisferio corto (`dot<0 => -q`) antes y después. Samples bajo `MinConfidence` no se usan como observación de filtro (se preservan, se reportan).
- **Butterworth 2º orden (opcional, integrado)**: low-pass bilinear + forward-backward (fase cero). Requiere timestamps uniformes dentro de `MaxIrregularDtRatio` o `SampleRateHz` explícito; rechaza irregularidad con `InvalidInput`. No finge uniformidad.
- **Gap filling**: gap = joint ausente o confidence < `MinConfidence`. Se rellena solo si tiene vecinos válidos a ambos lados y `gapDur <= MaxGapDurationSeconds`. Posición LERP, rotación SLERP, confidence interpolada clamp [0,1]. Gaps al inicio/fin no rellenados por defecto. Huecos largos no inventados: `UnfilledGaps`.
- **Outliers**: detección por velocidad/aceleración posicional, distancia local a media de ventana, MAD robusto, velocidad angular. Políticas: detectar, marcar inválido (remueve canal afectado conservadoramente), o interpolar si hay vecinos válidos. No se confunde ausencia con cero.
- **Métrica jitter (08-147)**: desviación estándar de la magnitud de aceleración calculada con timestamps reales (`v = dp/dt`, `a = dv/dt`, `dtm=(dt1+dt2)/2`) sobre tracks válidos joint/root. Desplazamiento: max/RMS contra clip de referencia.

## 5. Casos conservadores

- No mutación parcial: copia de entrada, falla => `MotionIOResult::Failure`.
- No suaviza/inventa donde no hay datos suficientes; Butterworth requiere uniformidad.
- Gaps largos/inicio/fin conservados como no rellenados.
- Outlier sin vecinos válidos no se interpola (MarkInvalid solo si se pide).
- Capabilities/timestamps/metadatos preservados; capabilities recalculadas conservadoramente en gap fill. Rotaciones normalizadas.

## 6. Pruebas

`KomaEngineMotionCleanupTests` — **28 checks, 0 failed**.

- Jitter clip de prueba: reducción **82.57%** (>=50%), max displacement **0.196 < 0.25** (umbral configurable).
- Suavizado conservador en clip limpio: preserva movimiento (maxDisp < 0.15, sin inflación de jitter).
- Butterworth opcional integrado: reduce jitter; rechaza timestamps irregulares.
- Huecos por baja confianza: rellena gaps cortos, reporta reconstruidos; no rellena gaps largos.
- Outliers: detecta, interpola/corrige, detect-only no trata; outlier angular detectado.
- Sin mutación en fallo: inputs vacíos fallan.
- Capabilities preservadas.

## 7. Build y CTest Debug/Release

- **Debug build**: PASS. **Debug CTest**: **14/14 PASS**.
- **Release build**: PASS. **Release CTest**: **14/14 PASS**.

## 8. Limitaciones

- Butterworth opera sobre tracks con muestras presentes contiguas por canal; gaps internos requieren resampling/gap-fill previo si se desea uniformidad estricta.
- Detección de outliers posicionales por joint/root position; rotación cubre velocidad angular (MAD/distancia local no aplicados a quat).
- No hay pipeline combinado automático "cleanup completo"; se exponen APIs composables.
- Métrica de jitter usa aceleración de posición; no incluye jerk ni métrica específica de rotación.
- Umbral de desplazamiento es configurable por el consumidor; la prueba usa 0.25m como límite conservador para el caso sintético.

## 9. Confirmación

- **No se implementó retargeting ni IK.**
- **Sin commits.**

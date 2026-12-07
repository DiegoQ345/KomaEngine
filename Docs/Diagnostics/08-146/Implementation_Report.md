# 08-146 — Normalizar unidades, escala y timestamps

## Estado

**08-146 cumple su criterio de aceptación.** Un clip sintético con timestamps irregulares (duración 1.0s, muestreo irregular tipo 25 fps nominal) se remuestrea a 30 fps conservando duración dentro de ±1 frame (1/30s) y timestamps estrictamente crecientes; la escala corporal se verifica con altura conocida (180cm -> 1.8m tras unidades, 1.8m -> 1.7m por escala). Validado en Debug/Release CTest.

## 1. Auditoría previa

- `Animation::MotionClip` ya contenía `UnitMetadata` (`Unit`, `MetersPerUnit`, procedencia) y capabilities; no había estado explícito de normalización de unidades/body scale ni API de resampling.
- `MotionNormalization` ya normalizaba coordenadas y unidades dentro de `NormalizeMotionClip` (escala posiciones por `srcMPU/tgtMPU`, sin tocar rot/conf/timestamps). No había body scale ni resampling.
- Validación existente: timestamps finitos y estrictamente crecientes, quats válidos, confidencias [0,1], MetersPerUnit > 0 si presente, coherencia capabilities/datos.
- Adaptadores NPZ/BVH/GLB no se modificaron; normalización sigue siendo opt-in/no cambia comportamiento cuando no se solicita.
- No se duplicó normalización de coordenadas. La conversión de unidades 08-146 se implementó como API separada reutilizando la misma lógica de escala de posiciones; `NormalizeMotionClip` conserva comportamiento y ahora marca `NormalizedToMeters` cuando corresponde.

## 2. Archivos creados/modificados

### Modificados
- `Engine/Animation/MotionClip.hpp` — añade `UnitMetadata::NormalizedToMeters`, `UnitMetadata::BodyScaleApplied` (guards explícitos).
- `Engine/MotionIO/MotionNormalization.hpp` — añade APIs/resultados/opciones 08-146: `NormalizeMotionUnits`, `NormalizeMotionBodyScale`, `ResampleMotionClip`, opciones de política/guards/diagnósticos.
- `Engine/MotionIO/MotionNormalization.cpp` — implementa unidades, escala corporal y resampling determinista; mantiene `NormalizeMotionClip` compatible.
- `Tests/CMakeLists.txt` — registra `KomaEngineMotionTemporalScaleTests`.

### Creados
- `Tests/Pure/MotionIO/motion_temporal_scale_test.cpp` — pruebas unidades/escala/tiempo/integración.
- `Docs/Diagnostics/08-146/Implementation_Report.md`.

## 3. API implementada

- `MotionIOResult<MotionUnitNormalizationResult> NormalizeMotionUnits(const MotionClip&, const MotionUnitNormalizationOptions&)`
- `MotionIOResult<MotionBodyScaleResult> NormalizeMotionBodyScale(const MotionClip&, const MotionBodyScaleOptions&)`
- `MotionIOResult<MotionResampleResult> ResampleMotionClip(const MotionClip&, const MotionResampleOptions&)`

Opciones/resultados exponen guards, escala aplicada, warnings, counts de frames, interpolados/faltantes y duración entrada/salida.

## 4. Fórmulas y políticas

### Unidades
- `scale = sourceMetersPerUnit / targetMetersPerUnit`. Target soportado por API: metros (`MetersPerUnit=1.0`).
- Soporta m/cm/mm y también MetersPerUnit explícito coherente. Rechaza unidades desconocidas/invalidas/inconsistentes cuando requerido.
- Aplica a `MotionJointSample.Position` y `MotionRootSample.Position`. No modifica rotaciones, confidence, timestamps.
- Guard: si ya está `NormalizedToMeters` y target metros, no reaplica (reporta `WasAlreadyNormalized`).

### Escala corporal
- `factor = targetHeight/sourceHeight` o `targetLength/sourceLength`.
- Dimensiones deben ser finitas y > 0. Aplica factor solo a posiciones/root translation. No rotaciones/confidence/timestamps.
- No modifica skeleton/bind/inverse bind/pesos. No infiere altura desde landmarks incompletos. Sin referencia fiable => error/diagnóstico.
- Guard: `BodyScaleApplied` evita doble aplicación accidental si `RejectAlreadyApplied`.

### Resampling temporal
- Timestamps en segundos, finitos, estrictamente crecientes. Rechaza duplicados/desordenados. FPS objetivo finito > 0.
- Timeline uniforme: `t_out[0]=t0`, `dt=1/fps`, `N = floor(duration*fps + 1e-9)+1`, se añade frame si el final queda > dt/2 antes de `t1`; se fuerza `t_out[last]=t1`. Sin extrapolación.
- Duración preservada: `|outDur-inDur| <= 1 frame` validado; caso general dentro de tolerancia.
- Interpolación: posiciones/root LERP; rotaciones/root SLERP normalizado (hemisferio corto, clamp t, fallback seguro); confidence LERP clamp [0,1].
- Datos ausentes: política conservadora `PreserveAbsence`. Si un canal está presente en solo un lado del intervalo, no se fabrica; se incrementa `MissingSampleCount`. No se confunde ausencia con cero. No extrapola.
- Capabilities de salida recalculadas según datos realmente presentes. Valida MotionClip final.

## 5. Frames perdidos / datos ausentes

- Ausente en ambos lados: no emite canal.
- Presente en ambos lados: interpola (cuenta interpolado).
- Presente en un solo lado y requiere interpolación: omite canal, cuenta faltante (conservador, sin invención).
- Presente exacto en muestra de borde: copia valor válido.

## 6. Pruebas

`KomaEngineMotionTemporalScaleTests` — **83 checks, 0 failed**.

- Unidades: m->m, cm->m, mm->m, posiciones joint/root, rot/conf sin cambios, unknown rechazado, MetersPerUnit inválido rechazado, doble conversión guardada.
- Escala corporal: altura conocida, longitud de segmento, altura final verificada, proporciones/root escalada, rot/conf sin cambios, source cero/NaN/inválida rechazados, doble aplicación guardada.
- Tiempo: clip irregular 26 muestras duración 1.0s -> 30fps, duración dentro ±1 frame, inicio preservado, monotonicidad estricta, sin extrapolación, interpolación reportada. Casos borde: 1 muestra, duplicado rechazado, desordenado rechazado, FPS inválido/negativo rechazado.
- Ausencia/confidence/SLERP: faltantes reportados, sin fabricar ceros, confidence acotada.
- Integración: cm->m + escala 1.8->1.7 + resample 30fps; altura final 1.7m, duración ±1 frame, flags/metadatos coherentes, sin doble conversión.

## 7. Builds y CTest

- **Debug build**: OK (`cmake --build build/debug`).
- **Debug CTest**: **13/13 PASS** (`ctest --test-dir build/debug --output-on-failure`).
- **Release build**: OK (`cmake --build build/release --config Release`).
- **Release CTest**: **13/13 PASS** (`ctest --test-dir build/release --output-on-failure`).
- Suites existentes MotionIO/Animation/Rig incluidas y pasando.

## 8. Limitaciones

- `NormalizeMotionUnits` API 08-146 expone target metros (criterio de tarea); la infraestructura interna conserva MetersPerUnit.
- Resampling usa política conservadora para canales ausentes: no interpola si falta un lado (evita invención, puede reducir densidad de samples para joints esporádicos).
- No hay remuestreo de curvas/retargeting/IK; solo MotionClip.
- Body scale no calcula altura desde landmarks automáticamente; requiere referencia explícita.
- No se añadió persistencia nueva en JSON de SkeletonProfile; estado queda en MotionClip runtime metadata.

## 9. Confirmación

- **No se implementó retargeting ni IK.**
- **Sin commits.**

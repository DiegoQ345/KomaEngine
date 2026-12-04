# 08-145 — Normalizar coordenadas

## Estado

**08-145 cumple su criterio de aceptación.** Clips sintéticos equivalentes en Y-up RH, Z-up RH y coordenadas de cámara Y-down se normalizan a la misma pose esperada con error máximo de posición `0` / `5.96e-08` (cm->m) y error máximo de cuaternión `5.96e-08` (`1-|dot|`), muy por debajo de `1e-4`. Validado en Debug y Release.

## Auditoría

### Convención real del motor (verificada)
- `Camera::GetForward()` = `rotation * (0,0,-1)`; `GetRight()` = `(1,0,0)`; `GetUp()` = `(0,1,0)`.
- `Renderer` usa `GL_CCW`, `GL_CULL_FACE`, `GL_DEPTH_TEST/GL_LESS`.
- Convención: **right-handed, +Y up, +X right, -Z forward**, coherente con convención OpenGL/glTF de cámara.

### Metadatos existentes
- `Animation::MotionClip` ya tenía `CoordinateMetadata` (Up/Forward/Right AxisDirection, Handedness) y `UnitMetadata` (DistanceUnit, MetersPerUnit) y capabilities `HasCoordinateMetadata/HasUnitMetadata`.
- Faltaban: espacio de coordenadas, procedencia/confianza por campo. Se añadieron `CoordinateSpace`, `MetadataProvenance` y campos de procedencia con defaults (compatibles).

### RigConventions
- `Engine/Animation/RigConventions.hpp` es análisis read-only de bind pose; reporta ejes/units como heurística y handedness como `Ambiguous/Low`. No se usa como certeza. No se modificó ni se hizo depender de MotionIO.

### Adaptadores
- **NPZ**: ejes/handedness desconocidos por schema actual; unidades metros (`MetersPerUnit=1`) ya marcadas. No se asume convención de ejes. Normalización opcional solo si el usuario aporta metadata explícita.
- **BVH**: no lleva metadata de ejes/handedness/unidades; `HasCoordinateMetadata=false`. Normalización opcional, requiere metadata fuente explícita.
- **GLB/glTF**: glTF 2.0 especifica RH, +Y up, +Z? No: glTF es RH, +Y up, +X right, -Z forward, metros. Se marca como `ConfirmedByFormat` por defecto (`SetGltfCoordinateMetadata=true`) con warning explícito de que asume que Assimp preservó convención glTF. No se normalizan datos salvo opción explícita.

## Decisiones matemáticas

### Representación de convención
- Ejes como `AxisDirection` (+/-X/Y/Z), handedness explícita, espacio (`World/Rig/Camera`), procedencia (`Unknown/ConfirmedByFormat/ExplicitUser/EstimatedByRigConventions`).
- Destino explícito único: `EngineMotionCoordinateConvention()` / `EngineMotionUnitConvention()`.

### Conversión de base
- Base local `B = [R, U, F]` columnas en coordenadas canónicas XYZ, donde R/U/F son vectores de Right/Up/Forward de la convención.
- Conversión local fuente->destino: `C = B_t^T * B_s` (ortogonal). Posición: `p_t = C * p_s`.
- Rotación: `R_t = C * R_s * C^T`. Se convierte a `glm::quat` normalizado después. Determinante de rotación resultante validado `+1`.
- Reflexión de handedness permitida en `C` (det puede ser -1 en LH->RH); la rotación resultante permanece propia `det(R_t)=+1` por semejanza.
- No se representa reflexión como cuaternión independiente.

### Consistencia de handedness
- Validación con regla gráfica: RH => `F = -cross(R,U)`; LH => `F = +cross(R,U)`. Inconsistencias se rechazan con error descriptivo.

### Unidades
- `p_t = (MetersPerUnit_s / MetersPerUnit_t) * C * p_s`. Rotaciones no escaladas. Escala inválida/no finita/no positiva rechazada.

### Doble normalización
- Si coordenadas/units ya coinciden con destino y `RejectAlreadyNormalized=true`, no se reaplica; se marca `WasAlreadyNormalized` con warning. Normalización se ejecuta exactamente una vez por llamada.

## Archivos creados/modificados

### Creados
- `Engine/MotionIO/MotionNormalization.hpp` — convención destino, opciones, resultado, `BuildCoordinateConversionMatrix`, `NormalizeMotionClip`.
- `Engine/MotionIO/MotionNormalization.cpp` — validación de bases, C ortogonal, conversión pos/rot/root, unidades, doble-normalización, validación final.
- `Tests/Pure/MotionIO/motion_normalization_test.cpp` — casos A-D, roundtrip, RH-LH-RH, units, unknown, ambiguous, incompatible, invalid scale, non-finite quat, double norm, metadata incomplete, joints/root consistency.
- `Docs/Diagnostics/08-145/Implementation_Report.md`.

### Modificados
- `Engine/Animation/MotionClip.hpp` — añade `CoordinateSpace`, `MetadataProvenance`, procedencia en `CoordinateMetadata`/`UnitMetadata` (defaults compatibles).
- `Engine/MotionIO/CMakeLists.txt` — añade `MotionNormalization.cpp`.
- `Engine/MotionIO/MotionNpzImport.hpp/.cpp` — `std::optional<MotionNormalizationOptions> Normalization`; aplica normalización post-import si se solicita; parámetro `options` nombrado.
- `Engine/MotionIO/BvhImport.hpp/.cpp` — opción de normalización y aplicación post-import.
- `Engine/MotionIO/GlbMotionAdapter.hpp/.cpp` — metadata glTF ConfirmedByFormat por defecto, opción `SetGltfCoordinateMetadata`, opción normalización, aplicación post-import.
- `Tests/CMakeLists.txt` — registra `KomaEngineMotionNormalizationTests`.

## Integración por formato

| Formato | Convención origen | Metadatos | Normalización | Comportamiento default |
|---|---|---|---|---|
| NPZ | Ejes/handedness desconocidos por schema; unidades metros declaradas | Units conocidos, axes desconocidos | Opcional; requiere source coords explícitas si `RequireKnownCoordinates` | Sin cambio de datos; no normaliza |
| BVH | Desconocida (depende del archivo) | Sin metadata de coords/units | Opcional; requiere source coords/units explícitas | Sin cambio de datos; no normaliza |
| GLB/glTF | glTF spec: RH, +Y up, -Z forward, metros (ConfirmedByFormat) | Set por defecto | Opcional; si target=engine es no-op coords/units | Metadata glTF ConfirmedByFormat; datos sin cambio |

## Resultados de error numérico

De `KomaEngineMotionNormalizationTests` (Debug):

| Caso | maxPosErr | maxQuatDotErr (1-|dot|) |
|---|---:|---:|
| Case A Y-up RH | 0 | 5.96e-08 |
| Case B Z-up RH | 0 | 5.96e-08 |
| Case C Camera Y-down | 0 | 5.96e-08 |
| Case D Left-handed | 0 | 5.96e-08 |
| Roundtrip Z-up | 0 | 5.96e-08 |
| RH-LH-RH | 0 | 5.96e-08 |
| Units cm->m | 5.96e-08 | 5.96e-08 |
| Double norm | 0 | 5.96e-08 |

Criterio `< 1e-4`: **cumplido**.

## Pruebas

- `KomaEngineMotionNormalizationTests`: 399 checks, 0 failed. Cubre A/B/C/D, ortonormalidad, det +1, sin reflexión residual en rotaciones, inversa, RH-LH-RH, unidades, unknown, handedness ambiguo, ejes incompatibles, unit scale inválido, cuaternión no finito, doble normalización, metadata incompleta, consistencia joints/root.
- No se modificaron tests existentes; GLB test existente sigue pasando con metadata por defecto.

## Validaciones

- **Debug build**: OK.
- **Debug CTest**: **12/12 PASS** (incluye `KomaEngineMotionNormalizationTests`).
- **Release build**: OK.
- **Release CTest**: **12/12 PASS**.

## Limitaciones

- NPZ/BVH no auto-normalizan sin metadata fuente explícita; esto es intencional para evitar inferencia arbitraria.
- La metadata glTF en GLB asume que Assimp preservó convención glTF; se marca ConfirmedByFormat con warning, pero no se verifica contra evidencia externa.
- No se normalizan escalas por-joint ni binds/skeleton; solo MotionClip positions/rotations/root.
- `CoordinateSpace`/provenance son metadata; la conversión física se basa en ejes/handedness/units.
- No hay remuestreo ni cambio de semántica de joints.
- Conversiones de ejes arbitrarios no cartesianos no soportadas (solo ejes canónicos +/-X/Y/Z ortogonales).

## 08-145.1 — Auditoría de orientación semántica GLB

### Hallazgo
- Había ambigüedad semántica: `ForwardAxis` se documentó inicialmente como camera-forward (-Z), mientras glTF define el frente del asset como +Z. Esto mezclaba "forward de cámara" con "frente de personaje/asset".
- **Definición adoptada**: `CoordinateMetadata::ForwardAxis` = dirección de frente del asset/personaje (semantic forward). `Camera forward` es concepto de vista separado (`Camera::GetForward() = -Z`).

### Convención de destino del motor
- Motor/asset: **RH, +Y up, +Z asset front, +X right, metros** (`EngineMotionCoordinateConvention`).
- Cámara: **RH, +Y up, -Z view forward, +X right** (`EngineCameraCoordinateConvention`), distinto semánticamente.
- No se requiere rotación 180° arbitraria para GLB: glTF asset front (+Z) coincide con convención de asset del motor (+Z).

### GLB
- `GlbMotionAdapter` declara metadata glTF ConfirmedByFormat: RH, +Y up, +Z asset front, metros.
- Normalización GLB->motor asset convention: **no-op** (mismas coordenadas/units). Verificado por test: `GLB_FrontZ_Noop maxPosErr=0 maxQuatDotErr=5.96e-08`.
- No se modifica skeleton/bind pose/animaciones originales.

### Validación de base
- `BuildBasis` acepta `F == cross(R,U)` o `F == -cross(R,U)` como tercer eje ortogonal (ambas formas válidas según convención semántica). Handedness es metadata explícita conocida; no se infiere.

### Pruebas añadidas (08-145.1)
- GLB +Z asset front -> engine asset convention: no-op, error < 1e-4.
- Verifica distinción camera forward (-Z) != asset front (+Z).
- Verifica que declarar explícitamente camera-forward produce conversión real (no confundida con glTF).

## Conclusión

**08-145 cumple su criterio de aceptación tras la auditoría 08-145.1**: la capa común reutilizable normaliza clips sintéticos Y-up RH, Z-up RH y cámara Y-down a la misma pose esperada con error < 1e-4, preservando orientación física y rotaciones propias det +1. GLB se declara correctamente como glTF (RH, +Y up, +Z asset front, metros); la normalización GLB al destino de asset del motor es no-op por coincidir convención, sin rotación 180° arbitraria.

# 08-167 — Corrective bones (drivers)

**Fecha:** 2026-12-07  
**Tipo:** Implementación (header-only, pure) + extensión mínima de perfil  
**Estado:** completada (criterios verificados por pruebas puras)

## 1. Auditoría

- `DeformationChain/AuxiliaryBoneWeight` (08-133): auxiliares Corrective existen en cadenas con `weight` (suma validada). Pero `weight` no es una curva ni una transformación; no se reutilizó con otro significado.
- `SkeletonProfile` no tenía configuración de driver (curva/rol conductor/transformación). `AuxiliaryBoneClassification` solo tenía referencia secundaria/grupo.
- `SemanticPoseApplier` aplicaba deltas semánticos por rol y (08-166) distribuía twist en segundo pase. No había etapa de correctivos.
- `ReferencePose`/TRS: composición `T*R*S`, delta local `Qresult = Qref * Qdelta`.
- No existía infraestructura de curvas en Rig/Animation.

## 2. Extensión mínima de perfil (compatible)

Nuevo: `Engine/Rig/CorrectiveBoneDriver.hpp`
- `CorrectiveDriverCurvePoint { AngleDegrees, Weight[0..1] }`
- `CorrectiveBoneDriverConfig { Id, CorrectiveBone(BoneRef), DriverRole(SemanticRoleKey), MeasurementAxisLocal, Curve, MaxRotationDelta(quat), Enabled }`
- Validación: curva >=2 puntos, orden ascendente estricto, finitos, weight en [0,1]. Sin extrapolación (clamp a extremos).

`SkeletonProfile` (additivo): `std::vector<CorrectiveBoneDriverConfig> CorrectiveBoneDrivers;` (default vacío => perfiles antiguos compatibles).

Serialización (`SkeletonProfileSerializer`): clave `correctiveBoneDrivers` aceptada como conocida y **no requerida** (perfiles antiguos cargan). Se escribe en Serialize. **Lectura/parsing completo de la config no implementada en esta tarea** (si aparece en JSON se acepta y se ignora, quedando vacío) — limitación documentada; el uso en memoria y el applier están completos.

## 3. Driver / evaluación

Nuevo: `Engine/Animation/CorrectiveBoneDriverEvaluator.hpp` (`ApplyCorrectiveBoneDrivers`).

- Mide ángulo firmado (grados) del componente twist del `Qdelta` del rol conductor alrededor de `MeasurementAxisLocal` (eje definido, no ángulo absoluto ambiguo del cuaternión). Espacio local.
- Evalúa curva (interpolación lineal, sin extrapolación).
- Salida: `correctiveDelta = slerp(identity, MaxRotationDelta, weight)`.
- Aplicación: `local = ComposeTRS(Tref, normalize(Qref * correctiveDelta), Sref)` (derivado siempre de ReferencePose; nunca acumulativo). Idempotente ante evaluaciones repetidas.
- Sin driver delta / config inválida / ref no resoluble => diagnostic y fallback seguro (sin mutación incorrecta).

## 4. Integración en pipeline

`SemanticPoseApplier` (`options.EnableCorrectiveBoneDrivers=true` por defecto):
1. aplica deltas semánticos (roles)
2. distribuye twist (08-166)
3. aplica correctivos (08-167) desde ReferencePose + SemanticPose

Orden controlado; no duplica corrección; puede desactivarse por opción.

## 5. Pruebas

`Tests/Pure/Animation/corrective_bone_driver_test.cpp` (`KomaEngineCorrectiveBoneDriverTests`).

- A: pose neutra => correctivo en referencia (identidad, <=1e-5).
- B: curva (rango, puntos, interpolación, límites, sin extrapolación; configs inválidas).
- C: codo activa correctivo; main bone conserva rotación semántica; cadena independiente intacta; T/S preservados.
- D: driver de hombro independiente.
- E: determinismo / no acumulación / volver a neutra restaura referencia.
- F: config inválida => diagnostic + fallback.
- G: no mutación de ReferencePose/Model/SkeletonProfile/SemanticPose.

Resultado: **35/35 PASS** (Debug y Release).

## 6. Validación

- Build Debug/Release: OK.
- Regresión: `SemanticPoseApplierTests` y `TwistDistributionTests` PASS (Debug/Release).
- CTest Debug: **33/33 PASS**.
- CTest Release: **33/33 PASS**.

## 7. Compatibilidad

- Perfiles antiguos: válidos (campo ausente => vacío). Clave no requerida.
- Sin cambios de renderer/GPU skinning/vertices/OpenGL/assets/deps.
- No modifica 08-166 ni el significado de `AuxiliaryBoneWeight`.

## 8. Limitaciones

- Serialización: escritura de `correctiveBoneDrivers` añadida y clave aceptada/no requerida; parse de lectura no implementado (round-trip de drivers por serializer pendiente).
- Medición: componente axial (twist) del delta alrededor de eje configurado (suficiente para codo/hombro típicos); no cubre mediciones complejas multi-eje.
- Salida correctiva: rotación delta máxima escalada por curva (no samples de transform completa por keyframe).
- Sin constraints generales, sin blending de múltiples drivers sobre el mismo hueso con prioridades (último aplicado gana si se configura así).

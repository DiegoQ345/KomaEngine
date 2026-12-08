# 08-168 — Serialización de CorrectiveBoneDrivers

**Fecha:** 2026-12-07  
**Tipo:** Serialización (extensión compatible) + pruebas  
**Estado:** completada

## 1. Auditoría

- `Engine/Rig/CorrectiveBoneDriver.hpp`: config aditiva (`CorrectiveBoneDriverConfig`: Id, CorrectiveBone, DriverRole, MeasurementAxisLocal, Curve[], MaxRotationDelta, Enabled).
- `Engine/Rig/SkeletonProfile.hpp`: `std::vector<CorrectiveBoneDriverConfig> CorrectiveBoneDrivers;` (default vacío).
- `Engine/Rig/Serialization/SkeletonProfileSerializer.cpp/.hpp`: ya escribía `correctiveBoneDrivers` y aceptaba la clave como conocida/no requerida (08-167); faltaba el parse/lectura.
- Pruebas existentes: `Tests/Pure/Rig/skeleton_profile_serialization_test.cpp` (`KomaEngineRigSerializationTests`).
- Convenciones reutilizadas: `SerializeBoneRef/ParseBoneRef`, `SerializeSemanticRoleKey/ParseSemanticRoleKey`, `RequireArray/RequireObject/RejectUnknownKeys/AddErr/HasKey`, errores `MissingRequiredField/InvalidFieldType/InvalidValue`.

## 2. Implementación

Lectura completada en `Deserialize` (opcional, backward compatible):
- Si `correctiveBoneDrivers` no existe: se deja vacío (perfiles antiguos).
- Si existe: debe ser array; cada item es objeto con claves exactas (`id,correctiveBone,driverRole,measurementAxisLocal,curve,maxRotationDelta,enabled`), sin desconocidas.
- Campos: `id` string no vacío; `correctiveBone` BoneRef válido; `driverRole` SemanticRoleKey válido; `measurementAxisLocal` array[3] números finitos (no vector cero); `maxRotationDelta` array[4] [w,x,y,z] números finitos, cuaternión normalizable; `enabled` bool; `curve` array de puntos `{angleDegrees,weight}` números finitos, weight en [0,1], curva válida (>=2 puntos, angleDegrees estrictamente ascendente).
- Config inválida/incompleta => error de deserialización (no se acepta silenciosamente).
- Escritura: mantiene formato existente (array `correctiveBoneDrivers`).

No se modificó evaluador ni `SemanticPoseApplier`.

## 3. Formato JSON (campo)

```json
"correctiveBoneDrivers": [
  {
    "id": "elbow.corrective",
    "correctiveBone": { "path": ["Root","...","ElbowCorrective"], "displayName": "..." },
    "driverRole": { "role": "Elbow", "laterality": "Left", "index": null },
    "measurementAxisLocal": [0.0, 0.0, 1.0],
    "maxRotationDelta": [1.0, 0.0, 0.0, 0.0],
    "enabled": true,
    "curve": [ { "angleDegrees": 0.0, "weight": 0.0 }, { "angleDegrees": 90.0, "weight": 1.0 } ]
  }
]
```

## 4. Pruebas

`Tests/Pure/Rig/skeleton_profile_serialization_test.cpp` ampliado:
- Round-trip completo con 2 drivers distintos (todos los campos, BoneRef/RoleKey, curva, quat, enabled).
- Curva preserva puntos/orden/valores (incluye ángulo negativo).
- Compatibilidad anterior: perfil sin drivers / colección vacía carga como vacía.
- Inválidos rechazados: weight fuera de rango, curva desordenada/duplicada, tipo incorrecto, id vacío, eje cero.
- `ProfilesEquivalentForPersistence` actualizado para comparar `CorrectiveBoneDrivers`.

Resultado: `KomaEngineRigSerializationTests` **224/224 PASS** (Debug y Release). `KomaEngineRigSerProcess` writer/reader PASS.

## 5. Validación

- Build Debug (`windows-debug`): OK.
- Build Release (`windows-release`): OK.
- `KomaEngineRigSerializationTests` Debug/Release: PASS.
- `KomaEngineCorrectiveBoneDriverTests` Debug/Release: PASS.
- CTest Debug: **33/33 PASS**.
- CTest Release: **33/33 PASS**.

## 6. Limitaciones

- La validación de `measurementAxisLocal` rechaza vector cero pero no normaliza el valor almacenado (se conserva tal cual).
- No se valida colisión de IDs duplicados de drivers (consistente con otras colecciones sin esa regla explícita aquí).

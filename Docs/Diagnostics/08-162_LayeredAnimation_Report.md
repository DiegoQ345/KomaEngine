# 08-162 — Animación por capas y máscaras por grupo corporal

**Fecha:** 2026-12-07  
**Tipo:** Implementación (header-only, pure)  
**Estado:** completada (criterios verificados)

## 1. Auditoría inicial

### 07-060 AnimationBlender (`Engine/Animation/AnimationBlender.hpp`)
- API: `SetWeight/Blend/GetResult` sobre `std::vector<EvaluatedAnimationTrack>` (indexados por NodeIndex), no SemanticPose.
- Interpolación: LERP para posición/escala, SLERP (shortest path, nlerp fallback) para rotación.
- Ausentes: si un canal/track falta en un lado, preserva el disponible; unión de tracks por NodeIndex.
- Sin máscaras, sin aditivo, sin capas.

### 08-159 MobilityController (`Engine/Animation/MobilityController.hpp`)
- Registra fuentes `ISemanticMotionSource` por nombre/shared_ptr, con `Weight/Layer/Enabled`.
- Evalúa por tiempo absoluto explícito; blend intra-capa por pesos normalizados (SLERP rot/root, LERP pos/scale). Roles ausentes no se inventan; se blendan solo entre fuentes que los aportan.
- Composición entre capas: ascendente, override determinista (rol/root/scale presente reemplaza). Sin máscaras, sin modo aditivo.

### 08-161 SemanticPose / extractor
- `SemanticPose`: rotaciones por `SemanticRoleKey` como deltas locales (`QposeLocal = QreferenceLocal * Qdelta`), root pos/rot/scale opcionales. `InterpolateSemanticPose`, `MakeSemanticLocalDelta`/`ApplySemanticLocalDelta`, comparación angular.
- `RigSemanticPoseExtractor`: extrae deltas desde clip evaluado + ReferencePose; no afectado.

### 08-129 BodyGroup (`Engine/Rig/BodyGroup.hpp`)
- Grupos por `Id` estable con `BoneRef`s (huesos), no por roles semánticos. Útil como concepto/nomenclatura, pero las máscaras de blending semántico deben operar sobre identificadores semánticos (no índices GPU/BoneRef de malla). Se reutilizó la nomenclatura de grupos; se implementó máscara semántica dedicada.

### Faltaba
- Máscara por grupo corporal sobre roles semánticos.
- Modo Additive.
- Integración de modo/máscara en composición por capas.
- Pruebas de capas+mask+additive.

## 2. Arquitectura implementada

- `Engine/Animation/SemanticBodyMask.hpp` (nuevo): máscara semántica estable por `SemanticRoleKey`/grupo.
- `Engine/Animation/AnimationBlender.hpp` (extendido): utilidades de blending para `SemanticPose` (`BlendSemanticPoseOverride/Additive/BlendSemanticPose`, `SemanticBlendMode`, `SlerpShortest`). **No se eliminó ni duplicó** el blender de tracks existente.
- `Engine/Animation/MobilityController.hpp` (extendido): `Mode` + `Mask` por entrada/capa, composición por capa usando `BlendSemanticPose` (override/additive) respetando máscara. Compatibilidad por defecto: Override + FullBody.

No se creó un sistema paralelo de blending/fuentes.

## 3. APIs públicas

### `SemanticBodyMask`
- `FullBody()`, `Empty()`, `FromGroups(...)`.
- `AddGroup/RemoveGroup/HasGroup`, `SetFullBody`.
- `AllowRole/DenyRole/ClearRoleOverride` (por `SemanticRoleKey`).
- `AllowsRole/RoleWeight`.
- `SetIncludeRootPosition/Rotation/BodyScale`, `IncludesRootPosition/Rotation/BodyScale`.
- Grupos: `RootPelvis, Spine, HeadNeck, LeftArm, RightArm, LeftLeg, RightLeg, FullBody`.

### Blender (SemanticPose)
- `enum class SemanticBlendMode { Override, Additive };`
- `BlendSemanticPoseOverride(base, layer, weight, mask)`
- `BlendSemanticPoseAdditive(base, additiveDelta, weight, mask)`
- `BlendSemanticPose(base, layer, mode, weight, mask)`

### MobilityController (extensión)
- `MobilitySourceEntry`: añade `SemanticBlendMode Mode` (default Override) y `SemanticBodyMask Mask` (default FullBody).
- `SetMode(name, mode)`, `SetMask(name, mask)`, `SetLayerMode(layer, mode)`, `SetLayerMask(layer, mask)`.

## 4. Override y Additive

- **Override:** interpola base->layer por peso (SLERP rot/root, LERP pos/scale). Peso 0 = base, 1 = layer (dentro de máscara). Si rol existe en layer pero no en base y la máscara lo permite, se aplica desde identidad con el peso (sin inventar base).
- **Additive:** aplica delta sobre base solo cuando existe base para ese rol: `out = normalize(baseDelta * slerp(identity, additiveDelta, weight))`. Posición root: offset lineal (`base + delta*weight`). Rotación root: delta multiplicada escalada por peso. Escala: offset respecto a 1.0 escalado por peso. No se aplica doble referencia; no se suman componentes de cuaternión.
- Pesos clamp/validación conservadora (negativo/NaN inválido en controller; blend functions clampean 0..1).

## 5. Máscaras

- Operan sobre `SemanticRoleKey` (rol+laterality+index), no sobre índices de hueso/GPU.
- Grupos mínimos contemplados: Root/Pelvis, Spine, Head/Neck, Left Arm, Right Arm, Left Leg, Right Leg (+ FullBody).
- Regla: rol excluido = no recibe cambios; rol incluido = recibe contribución según peso/modo.
- Roles ausentes no se inventan.
- Máscara vacía no modifica nada. Máscara full body equivale a comportamiento previo.
- No modifica SkeletonProfile ni bind pose.

## 6. Integración

- **AnimationBlender:** extendido en el mismo header con utilidades SemanticPose; blending de tracks 07-060 intacto.
- **MobilityController:** reutiliza blend intra-capa existente y aplica composición por capa con modo/máscara mediante `BlendSemanticPose`. Fuentes (`ISemanticMotionSource`) sin cambios; `Constant/Clip/Manual/Procedural/Imported` siguen compatibles.
- Sin dependencia de MotionIO en Animation.

## 7. Pruebas de aceptación

`Tests/Pure/Animation/layered_animation_test.cpp` (`KomaEngineLayeredAnimationTests`):

- A: Override 50/50 (0°/90° -> 45°).
- B: máscara RightArm (solo brazo derecho afectado; left arm/piernas/pelvis/spine/head intactos).
- C: Additive 50% (30° + 20°*0.5 = 40°).
- D: peso 0/1.
- E: máscara vacía.
- F: roles ausentes no inventados.
- G: determinismo.
- H: no mutación (base/layer intactos).
- I: múltiples capas (orden conocido).
- Aceptación controller: clip base cuerpo completo + capa arm-only (Override 0.5, máscara RightArm) => brazo derecho mezclado, resto intacto.
- Aceptación controller: Additive 30°+20°*0.5=40°.

## 8. Resultados

- `KomaEngineLayeredAnimationTests`: **51/51 PASS** (Debug y Release).
- CTest Debug: **29/29 PASS**.
- CTest Release: **29/29 PASS**.
- No se ejecutó App (no requerido).

## 9. Limitaciones / decisiones técnicas

- Máscara semántica basada en roles (no en BoneRef/BodyGroup de huesos): necesaria porque `SemanticPose` es role-keyed; BodyGroup permanece para rig/bones.
- Mapeo de grupos por nombre de rol + lateralidad (convención estable: Shoulder/Elbow/Wrist/Hand -> brazo; Hip/Knee/Ankle/Foot -> pierna; Spine/Chest/UpperChest; Neck/Head; Pelvis/Root/Hips). Roles custom fuera de convención pueden controlarse con `AllowRole/DenyRole`.
- Additive de root position/scale usa semántica simple (offset); el criterio principal (rotaciones) queda cubierto y determinista.
- Composición de capa: se usa modo/máscara de la capa (primera entrada contribuyente de la capa, determinista); pesos intra-capa siguen normalizándose como antes.
- No se modificaron LegIK, RigSemanticPoseExtractor, AnimationPlayer/Evaluator, MobilityController API existente incompatiblemente, assets, renderer/GPU skinning.

# 08-170 — PosePipeline: orquestación de etapas

**Fecha:** 2026-12-07  
**Tipo:** Implementación + pruebas (pure, sin renderer)  
**Ámbito:** `Engine/Animation/PosePipeline.hpp`, `Engine/Animation/PosePipelineAdapters.hpp`, `Tests/Pure/Animation/pose_pipeline_test.cpp`, `Tests/CMakeLists.txt`

## 1. Auditoría de sistemas existentes

### Sources / Layers
- `MobilityController.hpp` (`08-159/08-162`): mezcla fuentes semánticas (`ISemanticMotionSource`) por capas/pesos/máscaras, produce `MobilityEvaluationResult { SemanticPose Pose, bool Ok, Diagnostics }`. Pure (sin GL/Assets). Contrato compatible (entrada tiempo absoluto, salida SemanticPose).
- `ISemanticMotionSource.hpp` / `ImportedMotionSource.hpp` / `ProceduralMotionSource.hpp` / `ManualMotionSource.hpp` / `ClipSemanticMotionSource.hpp` / `ConstantSemanticMotionSource.hpp`: fuentes semánticas; se consumen vía MobilityController (no duplicadas).
- `SemanticBodyMask.hpp` / `AnimationBlender.hpp`: blending/máscaras semánticas (usadas por MobilityController). No se duplican.
- `CharacterAnimationController.hpp`: control de playback/eventos (clip/state machine/player). No es etapa de pose semántica del pipeline; no se integra como stage de pose.

### Artistic Modifiers
- `AnticipationModifier.hpp` + `AnimationCurve.hpp` + `AnimationArtisticParameters.hpp`: opera sobre `Pose` (bone-indexado, skeleton) + `ReferencePose` + `AnimationCurve` y escribe en `Pose`. Depende de contrato de `Pose`/Skeleton (Assets) y no de `SemanticPose`/`PosePipelineFrame`. **No conectado** (incompatible sin adaptador con conversión no trivial y riesgo de duplicar transformación).

### IK / Constraints
- `SemanticConstraints.hpp` (`08-157`): `ApplySemanticConstraints(const SemanticPose&, const SemanticConstraintSet&) -> ConstraintEvaluationResult` (nuevo SemanticPose, no muta entrada). Pure, compatible. **Conectado** vía adaptador.
- `LegIK.hpp` / `TwoBoneIKSolver.hpp` (`08-156/08-158`): requieren posiciones de articulaciones/contacto en espacio world/rig y (para aplicar a SemanticPose) contexto de rotación explícito. No consumen `PosePipelineFrame` directamente; necesitan datos de contexto externo (globals/ground). **No conectados** (punto de extensión documentado).

### Deformation
- `SemanticPoseApplier.hpp`: `ApplySemanticPoseToRig(profile, referencePose, model, semanticPose, options)` -> `DeformableRigPose` (node locals). Requiere `Model` (Assets/Import/ModelImporter) y `ReferencePose` (Assets). Pureza de pipeline impide dependencia directa. **No conectado como adaptador built-in puro**; conectable externamente mediante `FunctionPosePipelineStage` que capture Model/ReferencePose fuera del header puro.
- `DeformableRigPose.hpp`: representación de pose por nodos (locals + globals por cadena). Usa headers de Assets/ReferencePose para factory; el frame del pipeline transporta los datos equivalentes (arrays de locals/ref/parents/names) sin depender de Assets.
- `TwistDistribution.hpp` / `CorrectiveBoneDriverEvaluator.hpp`: integrados dentro de `SemanticPoseApplier` (opciones). No se duplican.

### Secondary Motion
- No se encontró implementación utilizable de "Secondary Motion" (solo referencias a "secondary position" en retargeting). **No conectado / no existe implementación integrable**.

### Attachments
- No se encontró API de attachments usable en Engine. **No conectado**.

### Final Pose
- Representación final elegida: `PosePipelineFrame` (SemanticPose + nodeLocalTransforms + referenceNodeLocalTransforms + nodeParentIndices + nodeNames + hasNodePose). Consumible por etapas posteriores (los nodeLocalTransforms son el contrato que consume `BuildSkinningData`/skinning) sin depender del renderer.

## 2. Arquitectura y API

Archivos:
- `Engine/Animation/PosePipeline.hpp` (core puro)
- `Engine/Animation/PosePipelineAdapters.hpp` (adaptadores puros)

Tipos:
- `PosePipelineStageId` (7 etapas) + `PosePipelineStageName()` + `PosePipelineFixedOrder()`.
- `PosePipelineFrame` (contrato de datos).
- `PosePipelineStageResult` / `PosePipelineStageDiagnostic` / `PosePipelineResult`.
- `IPosePipelineStage` (interfaz pequeña) + `FunctionPosePipelineStage` (adaptador por callback).
- `PosePipeline` (orquestador).

API principal:
- `SetStage(shared_ptr<IPosePipelineStage>)` (registro por id declarado; orden de registro irrelevante).
- `ClearStage(id)`, `GetStage(id)`.
- `SetStageEnabled(id, bool)`, `IsStageEnabled(id)`.
- `Execute(const PosePipelineFrame& input) -> PosePipelineResult` (copia input; no muta original).

## 3. Orden garantizado

Orden fijo e inmutable:
1. `Sources/Layers`
2. `Artistic Modifiers`
3. `IK/Constraints`
4. `Deformation`
5. `Secondary Motion`
6. `Attachments`
7. `Final Pose`

La ejecución itera `PosePipelineFixedOrder()`; el orden de registro/configuración no afecta.

## 4. Contrato de entrada/salida

- Entrada: `PosePipelineFrame` (copiado al ejecutar). Original no se muta.
- Salida: `PosePipelineResult { Frame, StageDiagnostics, Ok, Completed }`.
- Etapa habilitada + conectada: se ejecuta; éxito => puede actualizar frame; fallo => pipeline para, `Ok=false`, `Completed=false`, diagnósticos incluyen etapa responsable.
- Etapa deshabilitada o sin implementación conectada: pass-through (no muta frame), `Skipped=true`, no error.
- Contrato de etapa: no mutar frame en fallo (responsabilidad de la implementación; documentado). El pipeline copia el input antes de ejecutar.

## 5. Sistemas conectados realmente

- **SemanticConstraints** (`SemanticConstraintsPosePipelineStage`, adaptador puro, etapa `IK/Constraints`): aplica `ApplySemanticConstraints` sobre `frame.semanticPose`; copia no destructiva.
- **MobilityController** (`MobilityControllerPosePipelineStage`, adaptador puro, etapa `Sources/Layers`): evalúa controlador existente y reemplaza `frame.semanticPose` con el resultado; controlador vacío = no-op.
- **FinalPose** (`FinalPosePipelineStage`): pass-through de finalización (sin transformaciones).

No conectados (sin inventar implementación):
- Artistic Modifiers (AnticipationModifier: contrato Pose/Skeleton/Assets distinto).
- LegIK/TwoBoneIK (requiere contexto de posiciones/ground/rotación global).
- Deformation (SemanticPoseApplier requiere Model/Assets; conectable por `FunctionPosePipelineStage` externo).
- Secondary Motion (no hay implementación utilizable).
- Attachments (no hay API).

## 6. Adaptadores

- `FunctionPosePipelineStage`: adaptador genérico por callback (permite conectar sistemas externos sin acoplar el core a Assets).
- `SemanticConstraintsPosePipelineStage`: conversión directa `PosePipelineFrame.semanticPose -> ApplySemanticConstraints -> frame.semanticPose`.
- `MobilityControllerPosePipelineStage`: `MobilityController::Evaluate(absTime)` -> `frame.semanticPose`.
- `FinalPosePipelineStage`: finalización explícita.

## 7. Prevención de transformaciones duplicadas

- Orden fijo único; cada etapa se visita una sola vez por ejecución.
- Sin acumulación interna: `Execute()` parte de una copia del input.
- Etapas son responsables de no mutar en fallo; tests 170-C verifican "una vez" (rotación y traslación) y "no doble aplicación".
- No se llama a SemanticPoseApplier ni a sistemas de deformación desde el core; la prevención de doble-deformación queda garantizada por no ejecutar deformación implícita y por contrato (documentado para adaptadores).

## 8. Pruebas automatizadas (08-170)

`Tests/Pure/Animation/pose_pipeline_test.cpp` (PureTest, sin GL/Yanagi/renderer):

- **170-A Orden obligatorio:** 7 etapas registradas fuera de orden; traza ejecutada = orden oficial.
- **170-B Etapa desactivada:** cada etapa desactivada individualmente; no ejecuta, pass-through, frame sin cambios, diagnóstico skipped.
- **170-C Transformación única:** rotación semántica (+30°Z) aplicada exactamente una vez (no doble); traslación nodo (+X 0.5) aplicada exactamente una vez (no doble).
- **170-D Determinismo:** misma entrada dos veces => mismo resultado; repetición con input fresco no acumula.
- **170-E Integridad de entrada:** input no muta tras ejecutar pipeline con stages que modifican.
- **170-F Errores:** etapa falla; pipeline Ok=false/Completed=false, etapa identificada, etapas posteriores no ejecutan.
- **170-G Pipeline parcial:** solo Sources/IK/Final activos; ejecutan en orden fijo, continuidad de datos verificada, desactivadas skipped.
- **Integración real:** SemanticConstraints adapter clamp real (90° -> 45°); MobilityController adapter vacío no-op.

Resultado: **96 checks PASS (Debug y Release).**

## 9. Builds / regresión

- `cmake --build --preset windows-debug` — OK.
- `cmake --build --preset windows-release` — OK.
- `ctest --test-dir build/debug --output-on-failure` — **35/35 PASS**.
- `ctest --test-dir build/release --output-on-failure` — **35/35 PASS**.
- Pruebas específicas sistemas conectados: cubiertas por `KomaEnginePosePipelineTests` (integra SemanticConstraints/MobilityController) y por suite completa existente.

## 10. Limitaciones / siguientes puntos

- Deformation no conectada por defecto (requiere Model/ReferencePose => dependencia Assets). Conectar con `FunctionPosePipelineStage` en capa que conozca Assets.
- LegIK/TwoBoneIK y SemanticConstraints avanzadas con contexto global requieren adaptador que aporte globals/ground (no disponible en frame puro).
- Secondary Motion y Attachments sin implementación existente: quedan como slots deshabilitados/pass-through.
- ArtisticModifiers (Anticipation) opera sobre `Pose` legacy; requiere adaptador de conversión explícita si se integra.
- `PosePipelineFrame` transporta locals de nodo pero no globals cacheados; stages que necesiten globals deben derivarlos (o extender frame) con cuidado de no duplicar composición.

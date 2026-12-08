# 08-164 — SemanticPose -> deformación de huesos (aplicación a rig)

**Fecha:** 2026-12-07  
**Tipo:** Implementación (header-only, pure)  
**Estado:** completada (criterios verificados por pruebas puras)

## 1. Auditoría inicial

### 08-151 / SemanticPose (`Engine/Animation/SemanticPose.hpp`)
- Pose role-keyed (sin índices de hueso, sin BoneRef, sin orden de esqueleto).
- Rotaciones por rol: **deltas locales** `LocalDelta` (quat normalizado). Convención documentada:
  - `QposeLocal = QreferenceLocal * Qdelta`
  - `Qdelta = inverse(normalize(QreferenceLocal)) * normalize(QposeLocal)`
  - Composición local TRS del motor: `T * R * S`.
- También contiene root position/rotation/bodyScale (controles semánticos de root/body), no deltas por-rol de hueso.
- Helpers existentes reutilizados: `MakeSemanticLocalDelta`, `ApplySemanticLocalDelta`, validación, comparación.

### ReferencePose (`Engine/Animation/ReferencePose.hpp`)
- Snapshot independiente indexado por `Model::NodeTable` (DFS pre-order). Captura bind/clip/current.
- Guarda `NodeLocalTransforms` (estado actual) y `OriginalNodeLocalTransforms` (inmutable de captura).
- `DecomposeLocalTransformTRS` / composición TRS (`T*R*S`) conservadora (rechaza shear/reflection/no-finite). Útil para aplicar delta preservando T/S.
- `IsCompatibleWith(Model)` valida estructura DFS/nombres/NodeTable.
- `SetBoneRotation` muta la pose (no apto para resultado inmutable de aplicación).

### 08-132 / BoneRef + jerarquía (`Engine/Rig/BoneRef.hpp`, `Engine/Assets/Import/ModelImporter.hpp`, `Engine/Assets/Skeleton.hpp`)
- `BoneRef`: identidad por `PathSegments` jerárquicos (root->target). No índice GPU.
- `ModelNode`: `Name`, `LocalTransform`, `Children`, `MeshIndices`. `Model::NodeTable` = DFS pre-order de shared_ptr.
- `Skeleton/Bone`: `modelNodeIndex`, `parentBoneIndex`, `localBindTransform`; binding por mesh con inverse bind. No se usaron índices GPU.

### 08-151 Perfil semántico (`Engine/Rig/SkeletonProfile.hpp`)
- `SemanticBoneAssociation { SemanticRoleKey, BoneRef }`. Resolución por rol/lateralidad/index.
- Consultas por key/bone; sin dependencia de Assets/Model.

### 08-161 RigSemanticPoseExtractor (referencia de resolución)
- Resuelve BoneRef por match exacto de path DFS sobre `Model::RootNode` (ambigüedad => missing).
- Usa ReferencePose local como referencia (no bind cuando difiere). Reutilicé el mismo patrón de resolución.

### Reutilizable / problemas detectados
- Reutilizable: `ReferencePose::DecomposeLocalTransformTRS`, `ApplySemanticLocalDelta/MakeSemanticLocalDelta`, patrón de resolución de BoneRef (extractor), NodeTable DFS.
- Faltaba: representación de pose deformable resultante (independiente) + applier SemanticPose->locals de rig + evaluación global por jerarquía.

## 2. Arquitectura implementada

- `Engine/Animation/DeformableRigPose.hpp` (nuevo): pose deformable independiente.
  - Indexada por índice de nodo de jerarquía NodeTable DFS (no índice GPU).
  - Contiene `NodeNames`, `ParentIndices`, `ReferenceLocalTransforms`, `LocalTransforms`.
  - `BuildFromReferencePose(model, referencePose)` copia estructura/locales de referencia.
  - `TryGetGlobalTransform/GetGlobalTransformOrIdentity` compone global caminando cadena padre (root->nodo).
- `Engine/Animation/SemanticPoseApplier.hpp` (nuevo): conversión SemanticPose -> transforms locales.
  - `ApplySemanticPoseToRig(profile, referencePose, model, semanticPose)`.
  - Resuelve roles del perfil a nodos del modelo; aplica solo deltas presentes y válidos.
  - Devuelve `SemanticPoseApplyResult` (pose, unresolved roles, diagnostics, AppliedRotationCount, Ok).

No se duplicó extractor/blender/player/state machine/controller. No se modificó ReferencePose/SemanticPose.

## 3. Convenciones matemáticas

- Rotación (única convención usada): `Qresult = Qreference * Qdelta` (`ApplySemanticLocalDelta`).
- No se aplica la referencia dos veces; no se suman componentes de cuaternión.
- TRS local: `T * R * S` (misma composición que ReferencePose). Al aplicar delta de rotación se preservan `T` y `S` de referencia.
- Posición/escala por-rol: SemanticPose no define deltas por-rol de posición/escala (solo rotaciones por rol + root/bodyScale semánticos). No se inventa mapeo; se preservan T/S de referencia al aplicar rotación.
- Cuaterniones normalizados; validación de finitud/normalizabilidad.

## 4. Resolución de roles semánticos

- Fuente: `SkeletonProfile::SemanticAssociations` (Role+Laterality+Index -> BoneRef).
- Resolución BoneRef -> nodo: match exacto de `PathSegments` contra DFS de `Model::RootNode` (mismo criterio que extractor). Ambiguo (múltiples matches) o no encontrado => rol no resuelto.
- No usa índices GPU. No hardcodea rutas de Yanagi.
- Rol sin delta en SemanticPose: no se modifica (no es error). Rol con delta pero no resoluble/no descomponible/invalid: diagnostic + sin modificación.

## 5. Aplicación de deltas

- Base: `ReferencePose.GetNodeLocalTransforms()` (referencia activa). Se copia a `DeformableRigPose` (independiente).
- Por cada asociación semántica con delta presente: descomponer TRS de referencia, `resultR = ApplySemanticLocalDelta(refR, delta)`, recomponer `Tref*Rresult*Sref`.
- Si falla validación/descomposición/composición: no modifica ese nodo, reporta.

## 6. Propagación jerárquica

- Se modifica solo el local del nodo resuelto.
- Los descendientes heredan por composición jerárquica al consultar global (`GetGlobalTransform` recorre cadena padre->nodo). No se aplica manualmente el delta a descendientes.
- Locales de cadenas independientes permanecen intactos (ver pruebas).

## 7. Pruebas de aceptación

`Tests/Pure/Animation/semantic_pose_applier_test.cpp` (`KomaEngineSemanticPoseApplierTests`, pure, sin App/GLFW/GL).

- A: Identidad (deltas neutros) = ReferencePose, error <= 1e-5.
- B: Rotación Elbow_R 45°: local codo cambia (Qref*Qdelta), local muñeca sin cambio, global muñeca hereda; hombro/izquierdo/piernas/pelvis intactos.
- C: Rotación Shoulder_R: shoulder local cambia; elbow/wrist locales intactos; globals de elbow/wrist cambian por herencia.
- D: Rol ausente/no resoluble: diagnostic, sin nodo inventado, sin modificaciones incorrectas; rol válido aplicado.
- E: No mutación (SemanticPose, ReferencePose, Model, SkeletonProfile).
- F: Composición/determinismo: Qref*Qdelta (no delta*ref), resultados deterministas.
- G: Posición/escala preservadas al aplicar delta de rotación; identidad preserva TRS; nodo no mapeado intacto.
- H: Independencia de cadenas (brazo + pierna simultáneos).
- I: Determinismo.

Resultado: **59/59 PASS** (Debug y Release).

## 8. Resultados Debug / Release

- Build Debug (`windows-debug`): OK.
- Build Release (`windows-release`): OK.
- `KomaEngineSemanticPoseApplierTests` (Debug): PASS.
- `KomaEngineSemanticPoseApplierTests` (Release): PASS.
- CTest Debug: 30/31 en primera corrida; falló `KomaEngineRigSerializationTests` (flaky preexistente, observado antes). Rerun aislado: **1/1 PASS**. Release completo: **31/31 PASS**.
- No se ejecutó App (pruebas puras suficientes).

## 9. Limitaciones conocidas

- Aplica deltas de rotación por-rol (lo definido por SemanticPose). `Root().Position/Rotation/BodyScale` no se mapean automáticamente a nodos (no hay convención por-rol en SemanticPose); se documenta para evitar inventar semántica.
- Nodos cuya TRS de referencia no sea descomponible (shear/reflection/no-finite) no se modifican y se reportan.
- La evaluación global es por caminata de cadena (suficiente para validación/tamaño actual); no hay cache incremental.
- No hay GPU skinning/deformación de vértices (fuera de alcance).

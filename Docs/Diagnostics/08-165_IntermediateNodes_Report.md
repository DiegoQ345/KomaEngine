# 08-165 — Nodos intermedios y conservación de jerarquía

**Fecha:** 2026-12-07  
**Tipo:** Verificación + ampliación de pruebas (sin cambios de código de runtime)  
**Estado:** completada (criterios verificados por pruebas puras)

## 1. Auditoría inicial

Componentes inspeccionados:
- `Engine/Animation/DeformableRigPose.hpp`
- `Engine/Animation/SemanticPoseApplier.hpp`
- `Engine/Animation/ReferencePose.hpp`
- `Engine/Animation/SemanticPose.hpp`
- `Engine/Rig/SkeletonProfile.hpp` / `Engine/Rig/BoneRef.hpp` (resolución)
- `Engine/Assets/Import/ModelImporter.hpp` (Model/NodeTable DFS)
- `Docs/Diagnostics/08-114_*`, `Docs/Diagnostics/08-164_SemanticPoseApplier_Report.md`, tests 08-164

Hallazgos:
1. **`DeformableRigPose` conserva todos los nodos del NodeTable DFS** (no filtra a huesos). `BuildFromReferencePose` recorre `model.RootNode` DFS completo y pushea nombre+parent por cada nodo; copia `ReferenceLocalTransforms`/`LocalTransforms` completos.
2. **`ParentIndices` correctos**: se asigna el índice DFS del padre (o `kInvalidModelNodeIndex` para root) durante el mismo recorrido DFS.
3. **Nodos intermedios conservan locals de referencia**: `LocalTransforms` se inicializa como copia de `ReferenceLocalTransforms`; solo se sobreescribe el nodo resuelto.
4. **`TryGetGlobalTransform` compone una sola vez por nodo**: camina la cadena padre (`cur = ParentIndices[cur]`) y acumula `g = g * LocalTransforms[chain[i-1]]` en orden root->nodo. Guarda de ciclo incluida. No aplica transform de padre dos veces.
5. **`SemanticPoseApplier` modifica solo el nodo del rol resuelto**: única escritura `result.Pose.LocalTransforms[resolved.NodeIndex] = composed;` (verificado por búsqueda). Lee solo la referencia local de ese nodo.
6. **Pose conserva transforms de nodos no-hueso/no-rol**: al no haber escritura sobre ellos, permanecen iguales a referencia.
7. **Escalas/rotaciones/traslaciones**: se preservan T/S de referencia al aplicar delta de rotación (`T*R*S`, `Qresult=Qref*Qdelta`). No se detectó doble aplicación.

No se identificó carencia concreta en código.

## 2. Cambios realizados

- **Sin cambios de código de runtime** (implementación ya cumplía 08-165).
- **Ampliación de pruebas** en `Tests/Pure/Animation/semantic_pose_applier_test.cpp` con secciones `165-A..165-E`.

## 3. Pruebas añadidas (cobertura 08-165)

- **165-A Pose neutra / globals**: SemanticPose sin deltas; globals de todos los nodos == globals de referencia (<= 1e-5); cuenta de nodos preservada.
- **165-B Nodo intermedio con rotación fija (no rol semántico)**: jerarquía `Root -> Shoulder_R -> TwistIntermediate(rot fija, sin rol) -> Elbow_R -> Wrist_R` (+ rama izquierda independiente). Se aplica rotación al codo:
  - local de `TwistIntermediate` intacta;
  - global de `TwistIntermediate` intacta (sin delta arriba);
  - codo local cambia; codo global = `midGlobal * elbowLocalResult` (composición única, sin doble aplicación);
  - muñeca local intacta; muñeca global hereda por intermedio y cambia;
  - rama izquierda (local/global) intacta.
- **165-C Nodos no-hueso/no-rol**: nodo helper (no en perfil) permanece en pose, local no reemplazada por identidad, global preservada; `NodeCount == NodeTable.size()`.
- **165-D Jerarquía TRS + no duplicación**: cadena profunda con T/R/S (incluye escala en intermedio `B_mid`); rotación semántica en `C_elbow`; `B_mid` local preservado; globales A/B/C/D == composición manual root->...->nodo.
- **165-E No mutación**: ReferencePose y Model intactos.

## 4. Resultados

- `KomaEngineSemanticPoseApplierTests` (Debug): **93/93 PASS**.
- `KomaEngineSemanticPoseApplierTests` (Release): **93/93 PASS**.
- Build completo Debug (`windows-debug`): OK.
- Build completo Release (`windows-release`): OK.
- CTest completo Debug: 30/31 en primera corrida; falló `KomaEngineRigSerializationTests` (flaky preexistente, ya observado en 08-164). Rerun aislado: **1/1 PASS**.
- CTest completo Release: **31/31 PASS**.

## 5. Confirmaciones

- Nodos intermedios (no asociados a rol semántico) conservan su transform local de referencia: **confirmado** (165-B/165-C/165-D).
- Los nodos intermedios siguen participando en la composición global: **confirmado** (165-B/165-D, comparación con composición manual).
- No se duplican transformaciones de padre/intermedio: **confirmado** (165-B `elbow global = midGlobal * elbowLocal`, 165-D composición manual completa).
- No se mutan ReferencePose/Model/SemanticPose/SkeletonProfile: **confirmado** (165-E y pruebas previas).

## 6. Limitaciones / notas

- Sin cambios de renderer/GPU skinning/deformación de vértices (fuera de alcance).
- La validación es por pruebas puras (sin App).
- Fallo flaky preexistente de `KomaEngineRigSerializationTests` en Debug no reproducido en rerun aislado ni en Release; no relacionado con 08-165.

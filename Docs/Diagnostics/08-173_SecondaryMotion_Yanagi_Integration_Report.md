# 08-173 - Secondary Motion: integracion antes de la palette y validacion

**Fecha:** 2026-12-07  
**Tipo:** Integracion real + validacion visual (renderer real) + tests  
**Ambito:** `Engine/Animation/SecondaryMotionSolver.hpp` (08-172, reutilizado), `Engine/Animation/SecondaryMotionPosePipelineAdapter.hpp` (08-172, reutilizado), `Engine/Animation/PosePipeline.hpp` (08-170), `Engine/Renderer/OpenGL/SkinningMatrices.*`, `Engine/Renderer/OpenGL/ModelRenderer.*`, `Tests/Pure/Animation/secondary_motion_integration_test.cpp`

## 1. Auditoria del flujo real

### Flujo real (codigo)
1. Pose primaria (node locals, DFS NodeTable): `ReferencePose::CaptureBindPose` / `SemanticPoseApplier::ApplySemanticPoseToRig` / evaluacion de animacion producen `nodeLocalTransforms` (indexados por NodeTable DFS).
2. Secondary Motion (08-172): `SecondaryMotionSolver::Update(groups, primaryLocals, nodeNames, nodeParents, dt, state)` devuelve copia de primaria con rotacion secundaria aplicada a cadenas configuradas (sin acumular). Adapter real: `SecondaryMotionPosePipelineStage` (slot `SecondaryMotion`, despues de Deformation, antes de Attachments/FinalPose) consume `PosePipelineFrame` node pose.
3. Globals + palette: `BuildSkinningData(model, nodeLocalTransforms)` (`Renderer/OpenGL/SkinningMatrices.cpp`) -> DFS compone `globalNodeMatrices = parentGlobal * local`; mapea huesos por `skeletonBoneIndex -> modelNodeIndex -> globalNodeMatrix`; palette por mesh/binding: `skinMatrix = globalBoneMatrix * inverseBindMatrix` (orden BoneBindings). No bakea rootTransform.
4. Upload GPU: `ModelRenderer::UpdateSkinningData(result)` valida tamanos/NaN y sube SSBOs (`glBufferSubData`), conserva paleta previa si falla.
5. Render real: `ModelRenderer::Draw(rootTransform, renderer)` usa shader skinned y SSBO de paleta (`skinned_basic.vert`).

### Respuestas de auditoria
1. **Pose primaria:** node locals DFS (ReferencePose/SemanticPoseApplier/clip eval) antes de SecondaryMotion.
2. **IK/Constraints:** slot `IK/Constraints` del PosePipeline (o aplicacion equivalente); SecondaryMotion va despues.
3. **Deformacion/DeformableRigPose:** `SemanticPoseApplier` produce locals; `BuildSkinningData` compone globals+palette.
4. **Punto de integracion Secondary Motion:** sobre `nodeLocalTransforms` primarios, antes de `BuildSkinningData`/`UpdateSkinningData` (y en slot PosePipeline entre Deformation y Attachments). Asi llega a globals y palette.
5. **Palette:** combinacion (locals -> globals DFS -> `GB * inverseBindMatrix`).
6. **Huesos secundarios Yanagi en skinning:** si (ver cadena seleccionada).
7. **Huesos sin influencias directas:** no reciben vertices directos, pero su transform global afecta descendientes; en la cadena elegida los huesos tienen influencias directas.
8. **Relacion inverse bind / mesh-owner:** preservada; no se modifican inverse binds ni formula; palette usa `GB * inverseBindMatrix` original.
9. **Demostracion palette final:** test 173-C y diag 08-173 comparan paleta primaria vs secundaria/disabled por matriz de hueso.
10. **Fuente de movimiento reproducible:** movimiento primario semantico determinista (SemanticPoseApplier) rotando `Head` (35deg yaw) y `Spine` (12deg yaw) sobre ReferencePose bind; mueve padre de la cadena, no el hueso secundario directamente. (No clips nativos en FBX Yanagi).

## 2. Cadena real de Yanagi seleccionada

Modelo: `Assets/Models/Yanagi/Yanagi.fbx` (225 bones, 251 nodos, 28 meshes skinned).

Grupo: `yanagi.hair.front` (Hair), Enabled=true, Stiffness=0.25, Damping=0.18, Gravity=(0,-9.8,0), MaxAngleDegrees=35.

Cadena `hair.front.F` (3 huesos, root->tip, rutas reales NodeTable DFS):
- `Ctr_HairF_01` (nodeIndex=213, skelBone=203, influencedVertices=538, totalWeight=200.091)
  Path: `RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis/Bip001 Spine/Bip001 Spine1/Bip001 Spine2/Bip001 Neck/Bip001 Head/Ctr_HairF_01`
- `Ctr_HairF_02` (nodeIndex=214, skelBone=204, influencedVertices=913, totalWeight=339.271)
  Path: `.../Ctr_HairF_01/Ctr_HairF_02`
- `Ctr_HairF_03` (nodeIndex=218, skelBone=208, influencedVertices=699, totalWeight=189.274)
  Path: `.../Ctr_HairF_01/Ctr_HairF_02/Ctr_HairF_03`

Correspondencia: los 3 nodos existen en jerarquia real y tienen influencia directa de skinning (geometria visible). No se modifico FBX.

## 3. Integracion real (orden)

Orden efectivo usado/validado:
1. Fuentes/capas/movimiento primario (SemanticPoseApplier produce locals primarios; en pipeline: Sources/Layers/Artistic/IK/Deformation segun conectividad).
2. Secondary Motion (`SecondaryMotionSolver`/adapter) sobre node locals primarios.
3. `BuildSkinningData(model, localsFinales)`.
4. `ModelRenderer::UpdateSkinningData`.
5. `ModelRenderer::Draw` (renderer real).

Garantias:
- Solver reutilizado (08-172), config reutilizada (08-171). Estado dinamico fuera de `SkeletonProfile`.
- Una actualizacion por frame (una llamada Update por captura/frame simulado).
- `deltaTime` real pasado al solver; fixed timestep interno preservado.
- Sin doble aplicacion (resultado = primaria + dinamica, no acumulado).
- Grupo desactivado => primaria exacta.
- Reset explicito disponible/usado (`ResetAll`).
- 225 bones, inverse binds, bindings, formula y SSBO format intactos.

## 4. Evidencia de propagacion (local -> global/palette)

Ejecucion real `Tests/yanagi_secondary_motion_diag.cpp` (herramienta temporal aislada, ejecutada y luego eliminada; capturas conservadas):

- `CAPTURE 01_InitialReference.bmp` (bind)
- `CAPTURE 02_PrimaryMotion_NoSecondary.bmp` (primaria head+spine yaw)
- `CAPTURE 03_PrimaryMotion_WithSecondary_Lag.bmp` (lag, 6 frames) / `04_..._Mid.bmp` (26 frames)
- `CAPTURE 05_MovementStopped_Settling.bmp` (4 frames tras volver primaria) / `05b_..._Settled.bmp` (184 frames)
- `CAPTURE 06_SecondaryDisabled_PrimaryPose.bmp` (disabled)

Numeros (hair chain):
- lag: `maxAbsDiff(lagVsPrimary)=0.00908105` (>0, no sigue instantaneo) ; `lagVsRef=0.00908105`
- mid: `maxAbsDiff(midVsPrimary)=0.0780186`
- settling (4 frames tras parar): `maxAbsDiff(settlingVsRefPrimary)=0.0848697` (residual >0)
- settled (184 frames): `maxAbsDiff(settledVsRefPrimary)=0.0544188` (estabiliza; residual no-cero esperado por gravedad configurada del grupo, no por drift)
- disabled: `maxAbsDiff(disabledVsPrimary)=0` (vuelve exacto a primaria)

Palette (Ctr_HairF_01):
- `paletteDiff(ref, lagWithSecondary)=101.443`
- `paletteDiff(ref, primaryNoSecondary)=101.41`
- `paletteDiff(disabledWithSecondary, primaryNoSecondary)=0` (palette final coincide con primaria al desactivar)

Integridad: boneCount=225, meshCount=28, nodeCount=251, totalMatrices=6300, nanInf=0.

## 5. Capturas (evidencia visual renderer real)

En `Docs/Diagnostics/08-173/`:
- `01_InitialReference.bmp`
- `02_PrimaryMotion_NoSecondary.bmp`
- `03_PrimaryMotion_WithSecondary_Lag.bmp`
- `04_PrimaryMotion_WithSecondary_Mid.bmp`
- `05_MovementStopped_Settling.bmp`
- `05b_MovementStopped_Settled.bmp`
- `06_SecondaryDisabled_PrimaryPose.bmp`

Capturas generadas por `ModelRenderer` real + `UpdateSkinningData` + shader skinned (GL 4.6). Requieren inspeccion visual humana para confirmar magnitud visual del lag/artefactos.

## 6. Fuente de movimiento

- Primaria: `SemanticPoseApplier` (SemanticPose role-only) sobre `Head_C` (+35deg Y) y `Spine_C` (+12deg Y), determinista, repetible desde ReferencePose bind.
- No mueve huesos secundarios directamente; mueve padres de la cadena.
- Sin clips FBX nativos de Yanagi; sin dependencia externa.

## 7. Tests 173-A..173-H

`Tests/Pure/Animation/secondary_motion_integration_test.cpp` (21 checks) — PASS.
- 173-A: rotacion secundaria llega a local del nodo.
- 173-B: globals de descendientes heredan; local del descendiente no muta.
- 173-C: matriz de palette cambia vs primaria y coincide con `global*inverseBind`.
- 173-D: desactivado => palette igual a primaria.
- 173-E: sin doble aplicacion/acumulacion (converge y no deriva).
- 173-F: integridad skinning (conteos, inverse bind, sin NaN/Inf).
- 173-G: reset => palette vuelve a nueva primaria.
- 173-H: orden `IK/Constraints -> Deformation -> Secondary Motion -> Attachments` y palette construida desde salida con secondary.

## 8. Builds / CTest

- `cmake --build --preset windows-debug` — OK.
- `cmake --build --preset windows-release` — OK.
- `KomaEngineSecondaryMotionIntegrationTests` (Debug): 21 PASS / 0 FAIL.
- `KomaEngineSecondaryMotionIntegrationTests` (Release): 21 PASS / 0 FAIL.
- `KomaEngineSecondaryMotionSolverTests` (Release): 47 PASS / 0 FAIL.
- `ctest --test-dir build/debug --output-on-failure`: **37/37 PASS**.
- `ctest --test-dir build/release --output-on-failure`: **37/37 PASS**.

## 9. Limpieza

- Demo/diag temporal `Tests/yanagi_secondary_motion_diag.cpp` eliminado.
- Target CMake temporal eliminado.
- Sin cambios en `Application.cpp`. Sin logs por frame permanentes. Sin env vars temporales.
- Capturas y reporte conservados.

## 10. Limitaciones

- La validacion visual es por capturas renderer real + evidencia numerica; la apreciacion cualitativa final del lag/artefacto visual requiere inspeccion humana de BMPs.
- El grupo configurado tiene gravedad (-9.8Y, influencia 0.25) => al asentar con secundaria habilitada queda un sag residual respecto a la primaria de referencia (comportamiento esperado por config); al desactivar vuelve exacto a primaria.
- No se conecto un control runtime en Application.cpp (no requerido; demo temporal eliminada). Integracion demostrada por adapter + pipeline + BuildSkinningData/ModelRenderer real.
- No cloth/colisiones/rigid body.

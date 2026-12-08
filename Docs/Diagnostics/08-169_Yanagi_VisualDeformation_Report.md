# 08-169 — Validación visual de la deformación en Yanagi

**Fecha:** 2026-12-07  
**Tipo:** Diagnóstico visual/automatizado (aislado)  
**Modelo:** `Assets/Models/Yanagi/Yanagi.fbx` (225 huesos, 251 nodos, 28 meshes skinned, 0 clips)

## 1. Auditoría

### Sistemas inspeccionados
- `Engine/Rig/SkeletonProfile.hpp` (SemanticRoleKey/BoneRef/SemanticAssociations)
- `Engine/Animation/ReferencePose.hpp` / `DeformableRigPose.hpp`
- `Engine/Animation/SemanticPose.hpp` / `SemanticPoseApplier.hpp`
- `Engine/Animation/TwistDistribution.hpp` / `CorrectiveBoneDriverEvaluator.hpp`
- `Engine/Renderer/OpenGL/SkinningMatrices.cpp` / `ModelRenderer.*` / `skinned_basic.vert`
- Pruebas existentes: SemanticPose, SemanticPoseApplier, TwistDistribution, CorrectiveBoneDriver, BindPoseVerification
- Informes 08-166/08-167/08-168/BindPose correction

### Roles semánticos (Yanagi, mapeo de diagnóstico)
Mapeo construido en la herramienta de diagnóstico (`Tests/yanagi_visual_deformation_diag.cpp`) usando `SkeletonProfile` + `BoneRef` jerárquicos reales (descubiertos por inspección de la jerarquía importada). **No se usaron índices de huesos/nodos en las poses.**

Roles mapeados (15): `Hip_L/R`, `Knee_L/R`, `Ankle_L/R`, `Shoulder_L/R` (UpperArm), `Elbow_L/R` (Forearm), `Wrist_L/R` (Hand), `Spine_C` (Spine1), `Head_C`, `RootPelvis_C` (Pelvis).

### Roles/limitaciones
- No se mapearon clavículas como rol separado, dedos, twist bones, ni corrective bones (no inventar mappings). 
- `Shoulder` se mapeó a `Bip001 * UpperArm` (convención Bip001 común; no clavícula). Clavícula no expuesta como rol.
- No hay `Spine2/Spine3` separado (solo `Spine1` como `Spine_C`); la pose de torso usa `Spine_C` + `RootPelvis_C`.
- Rodilla: se usó `Hip_L` + `Knee_L` (roles disponibles). Sin rol de tobillo/pie en la pose.
- Twist distribution/corrective drivers: **no configurados** en el perfil de diagnóstico (requieren DeformationChains/twist aux + CorrectiveBoneDriver configs). No se inventaron configuraciones.

## 2. Poses construidas (semánticas, role-only)

| # | Pose | Roles (SemanticRoleKey) | Rotaciones (delta local) |
|---|---|---|---|
| 1 | BindPose | (ninguno) | neutral |
| 2 | ArmsRaised | Shoulder_L, Shoulder_R | L -75° Z; R +75° Z |
| 3 | LeftElbowFlexion | Shoulder_L, Elbow_L | L Shoulder -35° Z; L Elbow -70° Y |
| 4 | RightElbowFlexion | Shoulder_R, Elbow_R | R Shoulder +35° Z; R Elbow +70° Y |
| 5 | KneeFlexion | Hip_L, Knee_L | L Hip -30° X; L Knee +60° X |
| 6 | TorsoBendTwist | Spine_C, RootPelvis_C | Spine combined (bend +20° X then twist +25° Y); RootPelvis -8° X |

Todas las poses construidas con `SemanticPose::SetRotation(SemanticRoleKey, quat)` únicamente.

## 3. Ejecución / integración visual real

Herramienta aislada: `Tests/yanagi_visual_deformation_diag.cpp` (exe `yanagi_visual_deformation_diag`, no registrada en CTest). 
- Carga Yanagi por `ModelImporter` (pipeline real).
- Captura `ReferencePose` bind.
- Aplica cada `SemanticPose` con `SemanticPoseApplier` (existente) -> `DeformableRigPose`.
- Genera paleta con `BuildSkinningData(model, nodeLocalTransforms)`.
- Sube paleta con `ModelRenderer::UpdateSkinningData`.
- Renderiza geometría skinned real con `ModelRenderer::Draw` + `skinned_basic.vert` (GL 4.6, ventana 1280x720).
- Captura framebuffer (`glReadPixels`) a BMP.

Capturas (reales, generadas por la herramienta): `Docs/Diagnostics/08-169/01_BindPose.bmp` ... `06_TorsoBendTwist.bmp` (6 archivos). Nota: formato BMP (sin dependencia de encoder PNG); contenido es render real.

## 4. Resultados por pose (matemático/log)

| Pose | appliedRoles | twistDistributed | correctives | diagnostics | diffNodes vs Ref | maxAbsDiff | palette matrices | meshes | nanInf | invalidBones | captura |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| 01_BindPose | 0 | 0 | 0 | 0 | 0 | 0 | 6300 | 28 | 0 | 0 | saved |
| 02_ArmsRaised | 2 | 0 | 0 | 0 | 2 | 1.07357 | 6300 | 28 | 0 | 0 | saved |
| 03_LeftElbowFlexion | 2 | 0 | 0 | 0 | 2 | 0.939693 | 6300 | 28 | 0 | 0 | saved |
| 04_RightElbowFlexion | 2 | 0 | 0 | 0 | 2 | 0.939693 | 6300 | 28 | 0 | 0 | saved |
| 05_KneeFlexion | 2 | 0 | 0 | 0 | 2 | 0.866025 | 6300 | 28 | 0 | 0 | saved |
| 06_TorsoBendTwist | 2 | 0 | 0 | 0 | 2 | 0.422618 | 6300 | 28 | 0 | 0 | saved |

Restauración: neutral determinista (maxDiff=0), neutral vs ReferencePose maxDiff=0.

## 5. Estado de twist / correctives

- **TwistDistribution:** no activada en la práctica (twistDistributed=0). Motivo: el perfil de diagnóstico no define `DeformationChain`/twist auxiliaries (no inventar). El sistema 08-166 está implementado y probado unitariamente.
- **CorrectiveBoneDriver:** no activado (correctives=0). Motivo: sin `CorrectiveBoneDriver` configs en perfil. Sistema 08-167 probado unitariamente.

## 6. Comparación con ReferencePose / artefactos

- **Matemática:** BindPose idéntica a ReferencePose (diff 0). Poses extremas cambian solo los nodos esperados (2 nodos por pose) y no acumulan (neutral restaura). Paletas sin NaN/Inf.
- **Visual:** las capturas BMP fueron generadas desde render real. **Inspección visual humana pendiente** (el agente no puede evaluar artefactos visuales de las imágenes). No se declaran "sin colapsos" visuales sin revisión humana.

### Artefactos observados (automático)
- Crítico: ninguno detectado por métricas automáticas (sin NaN/Inf, sin fallos de apply/palette).
- Moderado/Menor: **no evaluable automáticamente**; requiere revisión visual de las 6 capturas.

## 7. Limitaciones

- Capturas en BMP (no PNG). Herramienta abre ventana GL (requiere entorno con display/GL).
- No se configuraron twist chains ni corrective drivers para Yanagi (sin mapeo inventado) => la validación visual de 08-166/08-167 sobre Yanagi real queda **parcial/no ejercitada** en este diag.
- Selección de ejes de rotación (X/Y/Z) es aproximada para diagnóstico; puede no coincidir con eje anatómico local óptimo del rig (las rotaciones son conservadoras).
- No se realizó inspección visual humana automatizada.
- No se modificó `Application.cpp`; diag aislado.

## 8. Validación (build/tests)

- Build Debug: OK. Build Release: OK. (incluye `yanagi_visual_deformation_diag`)
- Tests dirigidos (Debug/Release): SemanticPose, SemanticPoseApplier, TwistDistribution, CorrectiveBoneDriver, BindPoseVerification — PASS.
- CTest completo Debug: **34/34 PASS**.
- CTest completo Release: **34/34 PASS**.

## 9. Sistemas validados realmente

- **Validado por ejecución real (este diag):** carga Yanagi, ReferencePose, SemanticPose (role-only), SemanticPoseApplier -> DeformableRigPose, BuildSkinningData, ModelRenderer::UpdateSkinningData, render skinned real, restauración neutral, determinismo.
- **Validado por pruebas unitarias (previas):** TwistDistribution (08-166), CorrectiveBoneDrivers (08-167), BindPose/SkinningSpace (08-168), serializer (08-168 serialización).
- **No validado visualmente por humano en esta ejecución:** ausencia de artefactos visuales (colapso/pinching/volumen) en las 6 capturas.

## 10. Inspección visual humana (Debug, App) — confirmada por usuario

Validación realizada en `App.exe` (Debug) con el modo temporal 08-169 (ya retirado tras la inspección). Observaciones reportadas por el usuario:

- **BindPose:** restaura correctamente la referencia.
- **ArmsRaised:** movimiento asimétrico de brazos; dirección pendiente de revisar.
- **LeftElbowFlexion:** movimiento concentrado en antebrazo y mano.
- **RightElbowFlexion:** brazo hacia atrás y antebrazo inclinado.
- **KneeFlexion:** rodilla visible y rotación leve de pierna.
- **TorsoBendTwist:** torso y componentes acompañan el movimiento hacia la derecha.
- **Alternancia/restauración:** alternar poses y restaurar BindPose no acumula deformaciones.

Notas:
- No se inventan observaciones adicionales ni se afirma ausencia de artefactos no confirmados por el usuario.
- La inspección confirma respuesta visual del pipeline (pose semántica -> paleta -> skinning GPU) sobre Yanagi; no sustituye una validación artística fina de ejes/direcciones.
- El modo temporal fue retirado de `Application.cpp` después de esta inspección.

## 11. Limitaciones (vigentes)

- Perfil diagnóstico sin twist chains ni corrective drivers configurados (twist/correctives no ejercitados visualmente en Yanagi en esta pasada).
- Esta validación no demuestra animación nativa de Yanagi; su FBX no contiene clips.
- Ejes/direcciones de algunas poses son conservadores/aproximados y requieren revisión (p. ej. asimetría de ArmsRaised).
- Capturas diagnósticas previas en BMP (no PNG).

## 12. Problemas / tareas futuras

- Revisar dirección/ejes de ArmsRaised (asimetría observada) y ajustar convención de eje por rol si corresponde.
- Configurar (con datos reales del perfil, no inventados) twist chains y corrective drivers de Yanagi para validar 08-166/08-167 visualmente sobre el modelo real.
- Confirmar ejes anatómicos por rol/convención del rig.
- Validar con clip real cuando exista fuente con animación.

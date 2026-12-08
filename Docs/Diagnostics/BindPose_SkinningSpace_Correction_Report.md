# Bind Pose / Skinning Space — Correction Report (08-168 follow-up)

**Fecha:** 2026-12-07  
**Tipo:** Corrección de convención/diagnóstico + validación (sin cambio de fórmula de engine)  
**Referencia:** `Docs/Diagnostics/08-168_BindPoseInverseBind_Report.md`  
**Prueba:** `Tests/bind_pose_verification_test.cpp` (`KomaEngineBindPoseVerificationTests`)

## 1. Causa raíz confirmada

La auditoría 08-168 comparó `GlobalBind * InverseBind` contra **Identity** y falló (100.000237). La causa real **no** fue una matriz incorrecta ni un bug de skinning en el engine, sino una **expectativa de espacio de referencia incorrecta** en el diagnóstico:

- En Yanagi, los 28 meshes skinned están attached a nodos de malla (`Yanagi_Body_1`, `Yanagi_Body_2`, ... y variantes UV) cuya global bind contiene Scale(100)*RotX(-90°) (conversión FBX). Los huesos están en otra rama (`Avatar_Female_Size03_Yanagi`).
- Assimp `mOffsetMatrix` codifica: `InvBind = inverse(G_bone_bind) * G_meshOwnerNode_bind` (espacio mesh-local -> espacio hueso en bind).
- Por tanto `G_bone_bind * InvBind = G_meshOwnerNode_bind` (global bind del nodo dueño del mesh), **no Identity**. Esto es correcto cuando el mesh node transform no es identidad / no está en la cadena ósea.
- El renderer confirma esta convención: para meshes skinned usa `u_Model = rootTransform` únicamente (no aplica la jerarquía de nodos del mesh) y el shader hace `world = u_Model * Mskin * v`. Para meshes estáticos usa `u_Model = rootTransform * nodeWorld`. Por lo tanto la paleta de skin debe producir `Mskin_bind * v == meshOwnerNodeGlobalBind * v`. El engine ya lo hace.

La pista `inv(Node1Global) * (GB*InvBind) ~ I` (3.21e-5) fue consistente con esto, pero Node1 no es el owner de todos los meshes; la forma general es por mesh owner.

## 2. Convención espacial anterior (diagnóstico 08-168)

- Expectativa incorrecta: `G_bone_bind * InvBind == Identity` para todos los bindings.
- Válida solo en el caso especial donde el mesh owner node global bind es Identity (raíz compartida / sin transform de nodo de malla).

## 3. Convención espacial corregida (general)

- Vértices skinned: en espacio local del mesh (bind).
- `InvBind` (Assimp `mOffsetMatrix`, convertido con `ToGLM`): `inv(G_bone_bind) * G_meshOwnerNode_bind`.
- Global de hueso: composición jerárquica DFS `parent * local` desde la raíz del modelo.
- Global del nodo dueño del mesh: composición jerárquica DFS del nodo que referencia el mesh.
- Renderer skinned: `u_Model = rootTransform` (sin nodeWorld de la malla). Renderer static: `u_Model = rootTransform * nodeWorld`.
- Por tanto la paleta skin debe incluir el transform bind del mesh owner (ya lo incluye vía InvBind).

## 4. Fórmula final de skinning

- **Bind pose (por binding, por mesh):** `M_bind = G_bone_bind * InvBind == G_meshOwnerNode_bind`.
- **Pose animada:** `M = G_bone_current * InvBind = G_bone_current * inv(G_bone_bind) * G_meshOwnerNode_bind`.
- **Shader:** `worldPos = u_Model_root * M * v_local` (skinned). Equivalente en bind a static: `u_Model_root * G_meshOwnerNode_bind * v_local`.
- **Métrica de verificación (scale-invariant, general):** `maxAbs(inv(G_meshOwnerNode_bind) * M_bind - I) <= 1e-4` (se reduce a identidad cuando owner es Identity).

## 5. Archivos modificados

- `Tests/bind_pose_verification_test.cpp` — reescrito para usar la convención correcta (per-mesh owner global), métrica normalizada scale-invariant, y casos sintéticos requeridos.
- `Tests/CMakeLists.txt` — registro del test `KomaEngineBindPoseVerificationTests` (ya presente).
- `Docs/Diagnostics/BindPose_SkinningSpace_Correction_Report.md` — este informe.

**No se modificó código de engine/importer/renderer/skinning**: la fórmula del engine ya era `GB * InvBind` (`Engine/Renderer/OpenGL/SkinningMatrices.cpp`) y el renderer ya aplicaba la convención correcta (`u_Model=rootTransform` para skinned).

## 6. Cambios de estructuras

Ninguno. `BoneBinding` no necesitó extensión: `inverseBindMatrix` ya codifica la relación con el mesh owner bind space (`inv(G_bone_bind)*G_meshOwner_bind`), y el runtime no requiere almacenar el mesh owner global por separado.

## 7. Resultados Yanagi (6300 bindings)

| Métrica | Valor |
|---|---:|
| Huesos | 225 |
| Nodos | 251 |
| Meshes skinned | 28 |
| Bindings verificados | 6300 |
| Bindings con owner node faltante | 0 |
| Bindings con nodo de hueso inválido | 0 |
| Bindings que pasan (norm <= 1e-4) | **6300 / 6300** |
| Worst normalized maxAbs (`inv(owner)*GB*InvBind - I`) | **3.21198e-05** |
| Worst bone | `Ctr_Knife_03` (idx 56, mesh 0) |
| Raw worst (scale-dependent) | 0.00321198 |

## 8. Error máximo antes / después

| Caso | Antes (08-168, ref Identity) | Después (ref per-mesh owner, normalizado) |
|---|---:|---:|
| Worst maxAbs | 100.000237 | 3.21198e-05 |
| Bindings pass <=1e-4 | 0 / 6300 | 6300 / 6300 |

## 9. Pruebas sintéticas

- **D. Raíz compartida** (mesh owner = root/Identity, skeleton bajo misma raíz): `GB*InvBind == ownerGlobal == Identity` (maxErr 0). PASS.
- **E. Raíces separadas** (mesh node con scale 100 + rotación eje, skeleton en rama separada, estilo Yanagi): `GB*InvBind == meshOwnerGlobal` (maxErr 7.63e-6) y != Identity (err 100) — confirma convención. Skinned bind path == static node path. PASS.
- **F. Transformaciones**: traslación/rotación/escala no-uniforme/conversión de ejes/jerarquía profunda; dos meshes con distinto owner node resuelven cada uno a su propio global. PASS.
- **B. Jerarquía**: composición `parent*local` verificada; cadenas incluyen nodos intermedios; no doble aplicación. PASS.
- **C. Multi-mesh**: huesos en múltiples meshes verificados contra el owner global de cada mesh. PASS.

## 10. Integridad de datos originales

Verificado por snapshots antes/después (Yanagi): inverse bind matrices, bind locals, jerarquía/parent, número/orden de huesos, correspondencia hueso/nodo, globals — **sin cambios**.

## 11. Detección de errores

Prueba negativa H: inverse bind corrompida (+0.5/-0.25) detectada (error > 1e-4), original no mutada, binding real sigue válido. PASS.

## 12. Resultados Debug / Release

- Build `windows-debug`: OK.
- Build `windows-release`: OK.
- `KomaEngineBindPoseVerificationTests` Debug: **PASS** (32 checks, 0 fail). 6300/6300 bindings.
- `KomaEngineBindPoseVerificationTests` Release: **PASS** (32 checks, 0 fail). 6300/6300 bindings.
- CTest completo Debug: **34/34 PASS**.
- CTest completo Release: **34/34 PASS**.

## 13. Limitaciones / validación pendiente

- No se modificó `Yanagi.fbx` ni inverse bind/bind pose originales.
- No se introdujo hardcode para Yanagi.
- La validación es **matemática** (convención y paleta en bind). No se afirma validación visual de deformación en runtime; se recomienda validación visual posterior (bind pose / animación) como confirmación adicional.
- Limitación de diseño existente (no cambiada): el renderer skinned ignora la jerarquía de nodos de malla en draw y depende de que la InvBind codifique el mesh-owner bind global; esto asume meshes skinned no animados por transform de nodo de malla independiente (convención Assimp típica). Casos con mesh-node animado requerirían revisión explícita.
- No se tocó MotionIO/SemanticPose/IK/CorrectiveBoneDrivers/Application.cpp.

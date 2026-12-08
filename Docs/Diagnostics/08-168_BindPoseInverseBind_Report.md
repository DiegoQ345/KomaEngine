# 08-168 — Auditoría y verificación de Bind Pose / Inverse Bind (Yanagi)

**Fecha:** 2026-12-07  
**Tipo:** Auditoría + diagnóstico matemático (sin correcciones)  
**Asset:** `Assets/Models/Yanagi/Yanagi.fbx`  
**Resultado:** **FALLA** (las 225 matrices no cumplen la identidad dentro de tolerancia) — detenido en diagnóstico, sin correcciones.

## 1. Auditoría (Fase 1, sin modificaciones)

### 1.1 Asociación hueso ↔ nodo jerárquico
- `ModelImporter.cpp` (`Load`): durante la construcción de nodos (`TraverseNodeBuild`) se recorre la jerarquía Assimp en DFS pre-order, se asigna `thisModelIndex` por nodo, se guarda `aiNode* -> modelNodeIndex` y se almacena `LocalTransform = ToGLM(node->mTransformation)`.
- Para cada `aiBone` de cada `aiMesh` se crea/recupera un `PendingBoneInfo` por nombre. Se toma `pb.node = bone->mNode` (puntero directo de Assimp, requiere `aiProcess_PopulateArmatureData`). Si falta, queda warning y `modelNodeIndex = invalid`.
- Resolución: `pb.modelNodeIndex = aiNodeToModelIndex[pb.node]` (identidad de puntero de nodo). No se busca por nombre salvo el mapeo por nombre de hueso a índice de skeleton.
- Se construye `Skeleton::bones[i]` con `name`, `modelNodeIndex`, `localBindTransform = ToGLM(node->mTransformation)` (local del nodo, no la inverse bind).
- `parentBoneIndex` se resuelve subiendo por `aiNode::mParent` hasta encontrar un nodo cuyo nombre exista en `skeleton->nameToIndex`.
- Asociación por mesh binding: cada `BoneBinding` guarda `skeletonBoneIndex` (por nombre) y `inverseBindMatrix = ToGLM(ab->mOffsetMatrix)` **por mesh** (cada malla guarda su propio offset; si difiere entre mallas se avisa y se conserva el primero solo en el pending, pero el binding usa el de la malla).

### 1.2 Global bind transform
- `SkinningMatrices.cpp::BuildSkinningDataInternal`: DFS sobre `model.RootNode` en pre-order, `g = parentGlobal * localBind` (parentGlobal inicial = Identity). El índice DFS coincide con `NodeTable`.
- `globalBoneMatrices[bi] = globalNodeMatrices[bone.modelNodeIndex]`.
- `DeformableRigPose::BuildFromReferencePose` / `ReferencePose::CaptureBindPose` confirman la misma convención de jerarquía/locales (NodeTable DFS, parentIndices).

### 1.3 Inverse bind matrix (almacenamiento)
- Fuente: `aiBone::mOffsetMatrix` (Assimp).
- Conversión: `ToGLM = glm::transpose(glm::make_mat4(&matrix.a1))` (`ModelImporter.cpp`).
- Almacenada en `ModelMesh::BoneBindings[i].inverseBindMatrix` (por malla, por binding). `Skeleton::Bone` **no** almacena inverse bind; almacena `localBindTransform` del nodo.
- Verificación de consistencia en import: si el mismo nombre de hueso aparece en varias mallas con offset distinto (>1e-5), se loguea warning y el binding por malla conserva su propio offset.

### 1.4 Espacios
- Locales de nodo: espacio local del nodo Assimp (transform del nodo).
- Global bind: composición jerárquica de locales desde la raíz del `RootNode` del modelo => espacio del árbol de escena importado (modelo/scene space del árbol).
- `mOffsetMatrix` (Assimp): "transforms from mesh space to bone space in bind pose".
- Ambas convertidas con la misma `ToGLM`.

### 1.5 Orden de multiplicación GLM
- GLM column-major. `g = parentGlobal * local` (columna-vector a la derecha, convención estándar GLM/OpenGL). Confirmado en `SkinningMatrices.cpp` y `DeformableRigPose::TryGetGlobalTransform`.

### 1.6 Root transform adicional
- `SkinningMatrices` usa `glm::mat4(1.0f)` como padre de la raíz (sin rootTransform externo). `ModelRenderer` aplica `rootTransform` al model matrix de render, **no** a la paleta de skinning.
- La raíz del modelo importado (`RootNode`) sí se incluye (su local se multiplica). En Yanagi: `RootNode` local = Identity; `Yanagi_Body_1` (node[1], hijo de RootNode, rama de malla) = Scale(100) * RotX(-90°) (conversión de unidades/ejes FBX). Los huesos Bip001 están en otra rama (`Avatar_Female_Size03_Yanagi`, node[9]) bajo RootNode.

### 1.7 Conteo/correspondencia (Yanagi)
- 225 huesos, 251 nodos, 28 mallas con skin, 6300 bindings totales. 0 nombres ambiguos, 0 offsets inconsistentes entre mallas. 225/225 con `modelNodeIndex` válido y único. (confirmado por diagnóstico).

## 2. Diagnóstico matemático (Fase 2)

Herramienta: `Tests/bind_pose_verification_test.cpp` (CTest: `KomaEngineBindPoseVerificationTests`).
- Independiente del renderer/GPU (no OpenGL). Usa Assimp directamente con **los mismos flags que `ModelImporter`** (`Triangulate|GenNormals|JoinIdenticalVertices|CalcTangentSpace|ValidateDataStructure|PopulateArmatureData`) y la misma conversión `ToGLM`/misma lógica de jerarquía/bindings, para aislar la verificación matemática sin requerir contexto GL (el `ModelImporter` actual instancia `Mesh` GL).
- Por cada binding: `M = GlobalBind(nodeBone) * InverseBind(binding)`, compara contra `Identity`. Reporta `max(abs(M-I))`, peor hueso/elemento.

### Fórmula verificada
`SkinningMatrix_bind = GlobalBindMatrix(boneNode) * InverseBindMatrix(bindingOffset) == Identity` (tolerancia 1e-4)

## 3. Resultados (Yanagi, 225 huesos)

| Métrica | Valor |
|---|---:|
| Huesos (skeleton) | 225 |
| Nodos (NodeTable DFS) | 251 |
| Mallas con skin | 28 |
| Bindings verificados | 6300 |
| Bindings con nodo inválido | 0 |
| Huesos con binding | 225/225 |
| Huesos que pasan (<=1e-4) | **0 / 225** |
| Bindings que pasan (<=1e-4) | **0 / 6300** |
| Worst maxAbs(GB*InvBind - I) | **100.000237** |
| Worst bone | [86] `Ctr_R_Sleeve_03` (node=96, parentBone=82) |
| Worst element | (col=2,row=1) actual=100.000237 expected=0 |
| Inconsistencia de inverse bind entre mallas (mismo hueso) | 0 (max 0) |

Observación: el error es sistemático (~100) y corresponde a la escala/conversión del nodo `Yanagi_Body_1` (node[1], `localBind` = Scale(100) * RotX(-90°), conversión FBX unidades/ejes). El producto `GB*InvBind` resulta ≈ `Node1Global` (no Identity).

## 4. Diagnóstico de causa (sin corrección)

Se probó quitar la contribución del nodo 1: `M' = inv(Node1Global) * (GB * InvBind)`.

| Métrica | Valor |
|---|---:|
| Worst original | 100.000237 |
| Worst tras `inv(Node1Global)*M` | **3.21198e-05** (bone `Ctr_Knife_03`) |
| Ejemplos (stripped) | Bip001 1.65e-07, Bip001 Pelvis 3.47e-07, Bip001 R Thigh 3.35e-07 (≈ Identity) |

**Conclusión de causa:** las inverse bind matrices (`aiBone::mOffsetMatrix`) son coherentes con el bind global de los huesos **en un espacio que excluye** el transform del nodo `Yanagi_Body_1` (node[1], Scale 100 + axis conversion). Pero los globals calculados por el engine incluyen la jerarquía completa desde `RootNode` (y la cadena de huesos Bip001 cuelga de `Avatar_Female_Size03_Yanagi`, node[9], no de node1). El producto observado es `GB_bone * InvBind = Node1Global` (no Identity), lo que indica que `InvBind = inv(GB_bone) * Node1Global`: el offset incorpora el transform global del nodo de malla/conversión (node1) mientras que el global del hueso no lo incluye.

Esto es un **mismatch de espacio/convención de raíz** entre el global jerárquico usado para skinning y el espacio en que Assimp exportó el offset matrix para este FBX (nodo de conversión de unidades/ejes/mesh node transform fuera de la cadena ósea pero presente en la escena). No se aplicó corrección (fuera de alcance y prohibido por la tarea).

## 5. Integridad de datos (Fase 3)

La prueba captura snapshots antes del diagnóstico y verifica después:
- Inverse bind matrices (por binding): **sin cambios**.
- Bind local transforms (nodos): **sin cambios**.
- Jerarquía/ParentIndices (reconstrucción DeformableRigPose-equivalente): **sin cambios**.
- Número y orden de huesos: **sin cambios**.
- Correspondencia hueso/nodo: **sin cambios**.
- Global bind transforms: **sin cambios**.

Prueba sintética negativa: se corrompe una copia local de una inverse bind ( +0.5 / -0.25 ) y se verifica que `maxAbs` excede tolerancia; la matriz original del binding **no** se muta y el valor real sigue evaluando igual. **PASS**.

## 6. Pruebas automatizadas (Fase 4)

- `Tests/bind_pose_verification_test.cpp` registrado como `KomaEngineBindPoseVerificationTests` (`Tests/CMakeLists.txt`, label `runtime;assets;rig`).
- Cubre: 225 huesos, error máximo por matriz/binding, identificación de huesos con error, correspondencia jerárquica, consistencia de offsets entre mallas, no mutación, determinismo.
- Incluye prueba sintética de inverse bind incorrecta detectada.

## 7. Validación (Fase 5)

- Build `windows-debug`: OK.
- Build `windows-release`: OK.
- `KomaEngineBindPoseVerificationTests` Debug: **FAIL** (29 PASS / 3 FAIL) — los 3 FAIL son los criterios de identidad (esperado por el defecto real del asset/pipeline).
- `KomaEngineBindPoseVerificationTests` Release: **FAIL** (30 PASS / 3 FAIL) — mismo resultado.
- CTest completo Debug: **33/34 PASS**, 1 FAIL (`KomaEngineBindPoseVerificationTests`).
- CTest completo Release: **33/34 PASS**, 1 FAIL (`KomaEngineBindPoseVerificationTests`).

## 8. Limitaciones / notas

- El diagnóstico usa Assimp directamente (misma conversión/flags/receta que el importer) porque `ModelImporter::Load` instancia `Mesh` GL y requiere contexto OpenGL; la tarea exige independencia del renderer y no modificar renderer/importer. La matemática evaluada es la misma (`ToGLM`, DFS globals, `GB*InvBind`).
- No se modificaron assets, bind pose, inverse bind matrices, renderer, GPU skinning, ni dependencias.
- No se aplicó corrección automática. La causa probable (mismatch de espacio por transform de nodo de malla/conversión FBX `Yanagi_Body_1` scale 100 + axis conversion) queda documentada para una tarea de corrección explícita.

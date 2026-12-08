# 08-174 - Sockets en SkeletonProfile

**Fecha:** 2026-12-08  
**Tipo:** Implementación (Rig + Serialization + tests)  
**Estado:** **COMPLETADA**

## 1. Resumen

Se implementó un sistema de sockets en `Engine/Rig` asociado a `SkeletonProfile`. Un socket es un punto de anclaje local (TRS) referenciado a un hueso o a un rol semántico; su transform global se evalúa bajo demanda contra la pose actual (`boneGlobal * socketLocal`), sin cache global persistente.

No se implementaron attachments, armas, equipamiento ni gameplay. No se modificó `Application.cpp`, renderer, shaders, FBX ni assets.

## 2. Auditoría (Fase 1)

- `SkeletonProfile` (`Engine/Rig/SkeletonProfile.hpp`): contenedor puro de datos (BoneRefs, SemanticAssociations, BodyGroups, clasificaciones, chains, auxiliares, correctives, secondary motion groups). Patrón: `Add/Update/Remove/Find/Has/Get` + validación en `IsValidConfig`/métodos.
- Referencias: `BoneRef` (identidad por `PathSegments`, jerárquico root->leaf) y `SemanticRoleKey` (Role+Laterality+Index). `AuxiliaryBoneReference = std::variant<BoneRef, SemanticRoleKey>` ya existía.
- Resolución role->bone: `SkeletonProfile::GetSemanticBoneRef(...)` / `FindSemanticAssociation(...)`.
- Global transforms: `BuildSkinningData` (Renderer/OpenGL/SkinningMatrices.cpp) calcula `global = parentGlobal * local` por DFS (orden NodeTable). Paleta skin = `globalBone * inverseBindMatrix`. No se acopló Rig a esto.
- Resolución BoneRef->node index (patrón existente en Animation): match exacto de path por nombres+padres DFS (ver `SecondaryMotionSolver::ResolveSecondaryMotionBoneRef` / `SemanticPoseApplier`).
- Serialización: `SkeletonProfileSerializer` (nlohmann ordered_json, aislado en `KomaEngineRigSerialization`). Campos opcionales backward-compat con `HasKey`.
- Validación: `SkeletonProfileValidator` con códigos/diagnósticos.
- 08-131: no se encontró referencia/convención previa en repo/docs/git; se siguieron las convenciones reales existentes (08-171 secondary motion groups, AuxiliaryBoneReference, patrón serializer/validator).

## 3. Estructura `SkeletonSocket` (`Engine/Rig/SkeletonSocket.hpp`)

```cpp
struct SkeletonSocket {
    std::string Id;                          // único dentro del perfil
    AuxiliaryBoneReference Reference;         // BoneRef | SemanticRoleKey (variant, mutuamente excluyente)
    glm::vec3 LocalPosition{0,0,0};
    glm::quat LocalRotation{1,0,0,0};        // w,x,y,z (glm)
    glm::vec3 LocalScale{1,1,1};
};
```

Helpers: `HasValidId/HasFiniteLocalOffset/HasValidLocalRotation/HasValidLocalScale/HasValidReference/IsValid()`, `LocalTransform()` (TRS = `T * R * S`, normaliza quat).

Tipos auxiliares:
- `SocketEvaluationContext { NodeNames*, NodeParentIndices*, NodeGlobalMatrices* }` (DFS order, datos puros).
- `ResolveSocketBoneRefNodeIndex(names, parents, boneRef)` (puro, sin Model).
- `EvaluateSocketGlobalTransform(socket, resolvedBoneRef, ctx)`.

## 4. API en `SkeletonProfile`

- `FindSocket(id)` (const/no-const), `HasSocket(id)`, `GetSockets()`
- `AddSocket(socket)` (rechaza inválido/duplicado)
- `UpdateSocket(socket)` (solo existente válido)
- `RemoveSocket(id)`
- `ResolveSocketBoneRef(socket)` -> `std::optional<BoneRef>` (BoneRef: directo; SemanticRoleKey: vía asociación semántica del perfil)
- `EvaluateSocketGlobalTransform(socket, ctx)` / `(socketId, ctx)` -> `std::optional<glm::mat4>`

`CollectKnownUniqueBoneRefs()` incluye BoneRefs referenciados por sockets.

## 5. Convención de referencia y resolución

- Referencia = exactamente una variante: `BoneRef` o `SemanticRoleKey`.
- **BoneRef**: se usa directamente (identidad jerárquica estable por path). Prioridad/ambigüedad: no aplica (es explícito).
- **SemanticRoleKey**: se resuelve con `SkeletonProfile::GetSemanticBoneRef(Role, Laterality, Index)`. Si no existe asociación -> falla (nullopt/error de validación).
- La evaluación de nodo usa path-match exacto root->leaf sobre `NodeNames/NodeParentIndices` (único match; ambiguo/no encontrado -> fallo).

## 6. Convención de transforms

- Local socket: TRS (posición vec3, rotación quat wxyz, escala vec3). Composición: `T * R * S` (misma convención que el motor/solver).
- Global: `socketGlobal = boneGlobal * socketLocal` (misma convención de composición de jerarquía `parentGlobal * local`).
- Unidades: mismas unidades del modelo/skeleton (Yanagi: unidades del asset FBX, consistentes con cm en diagnósticos previos). Espacio local del socket = espacio local del hueso referenciado.
- Sin cache global; se recalcula por consulta.

## 7. Serialización (`KomaEngineRigSerialization`)

- Campo root nuevo: `sockets` (array). Siempre emitido por la versión actual (consistente con `secondaryMotionGroups`).
- Cada socket: `id`, `reference` (mismo formato `AuxReference` existente: `type` + `boneRef`/`semanticRoleKey`), `localPosition` [x,y,z], `localRotation` [w,x,y,z], `localScale` [x,y,z].
- Compatibilidad: perfiles antiguos sin `sockets` cargan correctamente (campo opcional). No se renombraron claves existentes.
- Errores: ids vacíos/duplicados, ref inválida, arrays tamaño incorrecto, NaN/Inf, quat no normalizable, escala cero/no finita.
- `ValidateAgainstRig`: verifica BoneRef de socket contra rig resolver y SemanticRoleKey contra asociaciones del perfil.

## 8. Validación

Códigos añadidos: `DuplicateSocketId`, `InvalidSocket`, `UnresolvableSocketReference` (en `SkeletonProfileValidator`). Se valida: id no vacío/único, referencia válida, offset finito, rotación normalizable, escala no-cero finita, resolubilidad de referencia (BoneRef conocido / rol existente).

## 9. Sockets de ejemplo (Yanagi)

Definidos con nombres reales confirmados (Application.cpp / Tests/yanagi_visual_deformation_diag.cpp / tests rig existentes):

| Id | Referencia | Path/Role real | Offset local |
|---|---|---|---|
| `hip` | SemanticRoleKey | `RootPelvis`, Center -> `RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis` | pos (0,0,0), rot identidad, scale 1 |
| `back` | BoneRef | `RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis/Bip001 Spine/Bip001 Spine1/Bip001 Spine2` (Spine2) | pos (0,0,-5) (offset hacia atrás, unidades modelo) |
| `hand.right` | BoneRef | `RootNode/Avatar_Female_Size03_Yanagi/Bip001/Bip001 Pelvis/Bip001 Spine/Bip001 Spine1/Bip001 Spine2/Bip001 Neck/Bip001 R Clavicle/Bip001 R UpperArm/Bip001 R Forearm/Bip001 R Hand` | pos (0,0,0), rot identidad, scale 1 |

Nota: los nombres de segmentos son reales/confirmados. El full path de `hand.right` sigue la cadena real usada por los tests de Yanagi (`Bip001 R Hand` existe). Offsets iniciales conservadores (origen/pequeño offset back), documentados en unidades del modelo.

## 10. Tests (`Tests/Pure/Rig/skeleton_socket_test.cpp`)

Cobertura:
1. Creación de sockets. 2. IDs únicos. 3. Referencias válidas/inválidas (BoneRef + role). 4. Offsets de posición. 5. Offset de rotación. 6. Composición local/global (`socketGlobal == boneGlobal * socketLocal`, pos+rot). 7. Actualización al cambiar pose (posición y orientación cambian). 8. Consulta inexistente / ref no resoluble. 9. Serialización/deserialización round-trip. 10. Compatibilidad perfil antiguo sin `sockets`. 11. NaN/Inf/quat cero/escala cero rechazados. 12. 3 sockets Yanagi (creación, validación, evaluación, cambio de pose, round-trip).

Resultado: **PASS** (suite nueva).

## 11. Regresión

- `cmake --build --preset windows-debug` — OK.
- `cmake --build --preset windows-release` — OK.
- `ctest --test-dir build/debug --output-on-failure` — **39/39 PASS**.
- `ctest --test-dir build/release --output-on-failure` — **39/39 PASS**.
- `KomaEngineRigIsolationCheck` PASS (Rig sigue puro: sin Animation/Renderer/Assets/Editor/Assimp/GLFW/GLAD/OpenGL).
- JSON aislado en `KomaEngineRigSerialization`. Sin dependencias nuevas.

## 12. Limitaciones

- No se validó `hand.right` contra carga FBX en runtime dentro de este test (test Rig puro, sin Assets). La cadena de segmentos es la real confirmada por tests/código existentes.
- La evaluación toma globals ya calculados (caller los obtiene de la pose actual); no calcula globals desde locals (mantiene Rig independiente de Model/SkinningMatrices).
- No hay API de "adjuntar objeto" ni actualización de escena; solo consulta de transform.
- No se añadió demo en `Application.cpp`.

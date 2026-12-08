# 08-171 - Secondary Motion: grupos y configuracion

**Fecha:** 2026-12-07  
**Tipo:** Implementacion + persistencia + tests (configuracion, sin solver)  
**Ambito:** `Engine/Rig/SecondaryMotionGroup.hpp`, `Engine/Rig/SkeletonProfile.hpp`, `Engine/Rig/Serialization/SkeletonProfileSerializer.cpp`, `Engine/Rig/SkeletonProfileValidator.hpp`, `Tests/Pure/Rig/skeleton_profile_serialization_test.cpp`

## 1. Auditoria de sistemas existentes

- `SkeletonProfile` (`Engine/Rig/SkeletonProfile.hpp`): contenedor puro de BoneRefs, asociaciones semanticas, BodyGroups, clasificaciones de tipo, cadenas de deformacion, clasificaciones auxiliares y drivers correctivos. Persistencia versionada (schema major/minor, format `KomaEngine.SkeletonProfile`).
- `AuxiliaryBoneClassification` (`Engine/Rig/AuxiliaryBone.hpp`): identidad por `BoneRef`; tipo auxiliar (`Twist/Corrective/Hair/Clothing/Cape/Tail/Accessory`); referencia opcional (`BoneRef` o `SemanticRoleKey`, exclusiva); `SecondaryGroupId` opcional (string, referencia estable a `BodyGroup.Id`, independiente). No se auto-resuelve ni se auto-crea.
- `AuxiliaryBoneType`: incluye los tipos secundarios `Hair`, `Clothing`, `Cape`, `Tail`, `Accessory`.
- `SecondaryGroupId` (existente): referencia a `BodyGroup` por id estable; usado por clasificaciones auxiliares. Es un concepto distinto al nuevo `SecondaryMotionGroup` de configuracion de simulacion secundaria.
- `DeformationChain` / `Segment` / `AuxiliaryBoneWeight`: modelan cadenas de deformacion (twist/corrective) con pesos; no se reutilizaron para simulacion secundaria (dominio distinto).
- `SkeletonProfileSerializer`: JSON (`nlohmann::ordered_json`), strict unknown-keys, validacion estructural + opcional contra rig, versionado, `secondaryMotionGroups` ausente tratado como compatibilidad (como `correctiveBoneDrivers`).
- `SkeletonProfileValidator`: diagnosticos por codigo/severidad; se extendio para grupos secundarios.
- UI (`Tools/Rig/...`): no se modifico (fuera de alcance).

## 2. Modelo implementado

Nuevo header puro: `Engine/Rig/SecondaryMotionGroup.hpp`.

- `SecondaryMotionGroupType` enum: `Hair, Clothing, Cape, Tail, Accessory` (+ `ToString/Parse/IsValid`).
- `SecondaryMotionGroupTypeMatchesAuxiliary(...)`: valida compatibilidad con `AuxiliaryBoneType` secundario.
- `SecondaryMotionJointLimit`: `MaxAngleDegrees` (cono/angulo, [0,180], 0 = bloqueado, 180 = sin restriccion por este limite).
- `SecondaryMotionChain`: `Id` (estable dentro del grupo) + `Bones` (`std::vector<BoneRef>` ordenadas root->tip).
- `SecondaryMotionGroup`: `Id` estable unico, `Type`, `Enabled`, `Stiffness` [0,1], `Damping` [0,1], `GravityX/Y/Z` (finitos), `Limits`, `Chains`.
- `IsValidConfig()`: valida id no vacio, tipo valido, parametros finitos/en rango, al menos 1 cadena, cadenas con id y al menos 1 bone valido, sin bones duplicados en cadena, sin ids de cadena duplicados, sin bone compartido entre cadenas del mismo grupo.

Decisiones:
- Parametros por grupo (no por cadena) en 08-171 (minimo util; extensible).
- Limite angular simple (`MaxAngleDegrees`) como configuracion; sin solver/colision.
- Sin referencia a frame/world runtime; gravedad es vector de configuracion (agnostico).

## 3. Integracion en SkeletonProfile

`SkeletonProfile`:
- Campo `std::vector<SecondaryMotionGroup> SecondaryMotionGroups;` (default vacio; perfiles viejos compatibles).
- API: `FindSecondaryMotionGroup`, `HasSecondaryMotionGroup`, `GetAllSecondaryMotionGroups`, `GetSecondaryMotionGroupsByType`, `AddSecondaryMotionGroup`, `UpdateSecondaryMotionGroup` (reemplazo por Id estable), `RemoveSecondaryMotionGroup`, `SetSecondaryMotionGroupEnabled`/`GetSecondaryMotionGroupEnabled`.
- Validaciones de API: config valida, id unico, compatibilidad de tipo con clasificacion auxiliar existente (si el bone ya esta clasificado como aux secundario de otro tipo, o como Twist/Corrective, rechaza), sin conflicto de bone compartido entre grupos.
- `CollectKnownUniqueBoneRefs()` incluye bones de `SecondaryMotionGroups` (para validacion/unclassified tracking).
- No modifica `AuxiliaryBoneClassification.SecondaryGroupId` ni auto-crea BodyGroups ni auto-clasifica bones.

## 4. Persistencia (JSON)

`SkeletonProfileSerializer`:
- Serializa `secondaryMotionGroups` siempre (array, puede estar vacio) con: `id,type,enabled,stiffness,damping,gravity[3],limits{maxAngleDegrees},chains[{id,bones:[BoneRef...]}]`.
- Deserializa `secondaryMotionGroups` como clave opcional (compatibilidad hacia atras). Si existe: strict unknown-keys por objeto, campos requeridos, tipos/rangos validados, ids de grupo unicos, sin bone compartido entre grupos, compatibilidad con clasificaciones auxiliares existentes.
- `ValidateAgainstRig(...)` valida que los bones de grupos secundarios existan en el rig cuando se provee resolver.
- Clave top-level `secondaryMotionGroups` anadida a whitelist de unknown-keys.

No se cambia schema major/minor (campo aditivo opcional, mismo patron que `correctiveBoneDrivers`).

## 5. Validacion

`SkeletonProfileValidator`:
- Nuevos codigos: `InvalidSecondaryMotionGroup`, `DuplicateSecondaryMotionGroupId`.
- `ValidateSecondaryMotionGroups(...)`: detecta config invalida, ids duplicados, incompatibilidad de tipo auxiliar, y bone compartido entre grupos.

## 6. Pruebas

`Tests/Pure/Rig/skeleton_profile_serialization_test.cpp` (`TestSecondaryMotionGroupsSerialization`):
- Round-trip con 2 grupos (Hair + Accessory), campos completos preservados (tipo, enabled, stiffness, damping, gravity, limite, cadenas, BoneRefs jerarquicos).
- Estado `Enabled=false` preservado.
- Modificacion de campos (stiffness/limit/enabled) preservada en round-trip.
- Serializacion determinista.
- Compatibilidad hacia atras: JSON sin clave `secondaryMotionGroups` deserializa OK y carga lista vacia.
- Rechazos: id vacio, tipo desconocido, stiffness/damping fuera de rango, limite fuera de rango, tipo de `enabled` invalido, chains vacio, boneRef invalido/vacio en cadena, id de grupo duplicado (API), id de cadena duplicado dentro de grupo (API), bone compartido entre grupos (API), tipo de grupo incompatible con clasificacion auxiliar existente (API).
- Perfil Yanagi realista minimo (nombres jerarquicos observados en FBX: `Ctr_HairF_01/02/03`, `Ctr_HairbandA_01/02`) con 2 grupos (hair.front + accessory.hairbandA), clasificaciones auxiliares coherentes, round-trip JSON + save/load a archivo.

Evidencia JSON: `Docs/Diagnostics/08-171_Yanagi_SecondaryMotion_Profile.json` (generado por test de serializacion).

## 7. Build / tests

- `cmake --build --preset windows-debug` — OK.
- `cmake --build --preset windows-release` — OK.
- `KomaEngineRigSerializationTests` (Debug): **288 PASS, 0 FAIL**.
- `KomaEnginePosePipelineTests` (Debug): **96 PASS, 0 FAIL**.
- `ctest --test-dir build/debug --output-on-failure`: **35/35 PASS** (100%).
- `ctest --test-dir build/release --output-on-failure`: **35/35 PASS** (100%).

## 8. Limitaciones / fuera de alcance

- No hay solver ni simulacion runtime de Secondary Motion (solo configuracion/persistencia).
- No hay colision, inercia runtime, ni integracion en `PosePipeline` como etapa activa (PosePipeline ya tiene slot `Secondary Motion` en pass-through por 08-170).
- No se auto-resuelven bones ni se auto-crean grupos a partir del asset; la configuracion es explicita.
- Parametros son por grupo (no override por cadena/hueso).
- UI de edicion no incluida.
- No se modificaron renderer/shaders/assets de Yanagi; solo se genero JSON de perfil de prueba.

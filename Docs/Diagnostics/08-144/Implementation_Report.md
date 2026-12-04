# 08-144 — Adaptador .glb

## Estado

**08-144 cumple su criterio de aceptación**: un GLB animado se importa como `MotionClip` reutilizando `ModelImporter`/Assimp existente, se conservan rotaciones locales, y las capacidades declaradas corresponden a los datos realmente disponibles. Validado en Debug/Release CTest con el GLB real.

## Auditoría del importador existente

- `ModelImporter::Load` usa Assimp (`ReadFile` con Triangulate/GenNormals/JoinIdenticalVertices/CalcTangentSpace/ValidateDataStructure/PopulateArmatureData) y produce `Model` con `NodeTable`, `SkeletonData`, `Animations`.
- `KomaEngine::AnimationClip` (`Assets/Animation.hpp`): Name, Duration, TicksPerSecond, Tracks.
- `AnimationTrack`: NodeIndex, NodeName, PositionKeys/RotationKeys/ScaleKeys; tiempos en ticks Assimp; rotaciones como `glm::quat` normalizado al importar; claves no finitas se descartan.
- Jerarquía/nodos: `ModelNode` con LocalTransform, Children, MeshIndices; NodeTable estable en orden DFS.
- Skeleton: bones con modelNodeIndex/localBindTransform/parentBoneIndex; no modificado por la conversión MotionIO.

## Arquitectura de integración

- Flujo: `GLB -> ModelImporter (Assimp) -> Model/Skeleton/AnimationClips -> GlbMotionAdapter -> MotionClip`.
- Adapter en `Engine/MotionIO/GlbMotionAdapter.hpp/.cpp`, namespace `KomaEngine::MotionIO`.
- Reutiliza `KomaEngine::AnimationClip` ya importado; **no** hace I/O ni Assimp. No duplica ModelImporter.
- Dependencias: `GlbMotionAdapter.cpp` compilado en `Engine` (que ya depende de Assimp/Assets) y `Engine` enlaza `KomaEngineMotionIO` PUBLIC. `Assets` no incluye MotionIO. `KomaEngineMotionIO` no depende de Engine.
- API: `ImportGlbAnimationClip(const KomaEngine::AnimationClip&, const GlbMotionImportOptions&) -> MotionIOResult<GlbMotionImportResult>`.

## Conversión de transformaciones locales

- Posición local: `PositionKey.Value` -> `MotionJointSample.Position`/`MotionRootSample.Position` cuando existe clave en el tiempo de muestra.
- Rotación local: `RotationKey.Value` (`glm::quat`) -> `MotionJointSample.Rotation`/`MotionRootSample.Rotation`. No se convierten a globales.
- Escala: presente en Asset clips pero `MotionClip` no tiene campo escala; se reporta warning, no se importa. Limitación documentada.
- No se modifica Skeleton/Model original.
- No se aplica doble transformación de root; root solo se extrae si se configura explícitamente.

## Tiempo y muestreo

- Tiempos en segundos: `ticks / TicksPerSecond` (si TPS>0 finito; fallback ticks-como-segundos con warning si TPS inválido).
- Timeline canónica: unión de tiempos de claves de tracks relevantes (root/mapeados), ordenada, deduplicada con epsilon, estrictamente creciente.
- No remuestreo/interpolación: solo se emiten samples cuando existe clave exacta (dentro de epsilon) para ese track/canal. Ausencia por frame no cambia capacidad global.
- Timestamps finitos y estrictamente crecientes validados por `MotionValidation`.

## Mapping semántico

- Explícito por `NodeNameToJointId` y/o `NodeIndexToJointId`. Sin inferencia automática por nombres ambiguos.
- Root explícito por `RootNodeName` o `RootNodeIndex`; no se asume primer nodo.
- Nodos animados sin mapping/root se reportan en `UnmappedNodes/Warnings`; no se descartan silenciosamente.

## Root motion

- Separado en `MotionClip.Root` (MotionRootSample). Solo si se configura explícitamente. No se confunde con transformación de escena ni con joint semántico arbitrario.

## Capacidades

- Declaradas según datos realmente presentes: `HasTimestamps`, `HasJointPositions`, `HasJointRotations`, `HasRootPosition`, `HasRootRotation`. `HasConfidence=false` (GLB no proporciona confianza equivalente). Coordenadas/unidades no asumidas.

## Resultados del GLB real

Archivo: `Assets/Models/bake3d-person-animated.glb` (auditoría ejecutada en test).

- 5 clips: "Standing Jump" (4666.67, tps 1000, 27 tracks), "Running" (2000), "Windmill Floss" (1166.67), "Look around" (5000), "Intro" (4000).
- 27 tracks por clip; nodos incluyen motion_root, hips, spine0, chest, neck, head, jaw, ears, arms, legs, fingers/toes.
- Clip 0 importado: 121 frames de unión temporal, 7 rotaciones por frame en proyección mapeada (6 joints mapeados + root), 20 nodos animados no mapeados reportados, warnings por escala y unmapped.
- Rotaciones locales conservadas como cuaterniones finitos/normalizados. Timestamps finitos estrictamente crecientes. Skeleton no modificado.

## Pruebas y resultados

- `Tests/Pure/MotionIO/glb_motion_io_test.cpp` (`KomaEngineGlbMotionIOTests`, labels `motionio;glb;assets`).
- Sintético: union timeline, preservación pos/rot local, root explícito, unmapped reportado, escala warning, empty tracks rechazado.
- GLB real: carga via ModelImporter, 5 clips/27 tracks/tps, import clip 0 a MotionClip, capacidades, 121 frames, timestamps estrictos, quats normalizados, mapping explícito, unmapped, skeleton no modificado.
- **Debug build**: OK. **Debug CTest**: 11/11 PASS.
- **Release build**: OK. **Release CTest**: 11/11 PASS.

## Limitaciones

- Escala no representada en `MotionClip` (warning, no importada).
- Sin interpolación de keys faltantes en union timeline: sample ausente si no hay key exacta; evita remuestreo pero puede producir frames con joints parciales.
- Mapping por nombre/índice explícito; nombres duplicados requieren NodeIndex.
- El test GLB real requiere contexto GL (ModelImporter crea meshes GPU); usa `TestGlContext` oculto.
- No retargeting, IK, editor visual, segundo Assimp parser.

## Conclusión

**08-144 cumple su criterio de aceptación.** GLB animado importado como `MotionClip` reutilizando ModelImporter existente, rotaciones locales conservadas, capacidades declaradas según datos disponibles.

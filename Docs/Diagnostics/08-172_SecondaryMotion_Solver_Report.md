# 08-172 - Secondary Motion: solver simple de cadenas

**Fecha:** 2026-12-07  
**Tipo:** Implementacion + tests (solver puro, sin renderer)  
**Ambito:** `Engine/Animation/SecondaryMotionSolver.hpp`, `Engine/Animation/SecondaryMotionPosePipelineAdapter.hpp`, `Tests/Pure/Animation/secondary_motion_solver_test.cpp`, `Tests/CMakeLists.txt`

## 1. Auditoria arquitectonica

- **Config 08-171 (`Engine/Rig/SecondaryMotionGroup.hpp`, `SkeletonProfile`)**: grupos con `Id/Type/Enabled/Stiffness/Damping/Gravity/Limits/Chains` (cadenas root->tip de `BoneRef`). Config-only; sin solver. Persistencia JSON ya implementada.
- **PosePipeline 08-170 (`Engine/Animation/PosePipeline.hpp`)**: orden fijo con slot `SecondaryMotion` (pass-through si no conectado). `PosePipelineFrame` transporta `semanticPose` + pose de nodos (`nodeLocalTransforms`, `referenceNodeLocalTransforms`, `nodeNames`, `nodeParentIndices`, `hasNodePose`) sin Assets/GL. `Execute()` copia input (no muta original); etapa falla => no debe mutar frame.
- **`DeformableRigPose` / `ReferencePose`**: convencion de nodos indexados por NodeTable DFS pre-order; locals TRS; global = composicion root->node por `ParentIndices`. `ComposeTRSLocal` = `T * R * S` (convencion existente en `SemanticPoseApplier`).
- **`SemanticPoseApplier`**: resuelve `BoneRef` por match exacto de path jerarquico contra DFS de `Model::RootNode` (requiere `Model`/Assets). Para mantener pureza, el solver resuelve `BoneRef` contra `nodeNames/nodeParentIndices` del frame (misma semantica de path root->target).
- **Convencion de composicion**: rotacion local se compone como `T * R * S`; delta/rotacion dinamica se aplica como rotacion local resultante (reemplazo de R dinamica sobre la TRS primaria), no acumulacion multiplicativa sobre resultado previo.
- **Sin sistemas existentes** de secondary motion/attachments/cloth/rigid body en Engine.

Conclusion: `PosePipelineFrame` ya contiene informacion suficiente (locals + nombres + padres). No se amplio contrato de frame. No se necesitó acceso a Model/Renderer.

## 2. Modelo matematico y representacion angular

- Estado por hueso: `DynamicLocalRotation` (quat) + `AngularVelocity` (vec3, rad/s, vector eje*angulo en espacio local) + `Initialized`.
- Objetivo por evaluacion: rotacion local primaria (`targetR`) extraida de la TRS local primaria del nodo.
- Error angular: `errQ = inverse(currentR) * targetR` (shortest path, normalizado con `w>=0`), convertido a vector rotacion `errVec = axis*angle` (radianes) via `QuatToRotationVector` (log map estable, small-angle fallback).
- Aceleracion (spring-damper angular): `alpha = k * errVec - c * omega + gravityBias`.
- Parametros mapeados desde config [0,1]:
  - `k = stiffness * 120.0`
  - `c = damping * 2 * sqrt(max(k, 0.0001))` (ratio cercano a critico cuando damping=1)
- Integracion (semi-implicit Euler, fixed step `h`):
  - `omega += alpha * h`
  - `delta = RotationVectorToQuat(omega * h)`
  - `newR = normalize(currentR * delta)`
- Sin resta de componentes de quaternion. Shortest path garantizado por normalizacion de signo. Manejo de angulos pequenos.
- Gravedad (aproximacion documentada, no fisica completa): `gravityBias = cross(localUp, gravityLocalDir) * gLen * GravityInfluence * (1-stiffness)`, donde `gravityLocalDir = inverse(targetR) * normalize(GravityWorld)`. Se aplica solo si `GravityInfluence > 0` y gravedad no nula. Por defecto `GravityInfluence=0.25` (configurable); tests deterministas usan gravedad 0.

## 3. Integrador y fixed timestep

- `FixedTimeStepSeconds` (default `1/60s`, configurable en settings).
- `AccumulatorSeconds` en estado (persiste entre updates).
- Update: acumula `deltaTimeSeconds`; ejecuta `while (accumulator + eps >= h && steps < MaxSubStepsPerUpdate)` pasos fijos; decrementa acumulador por paso.
- **No** usa dt variable como paso de simulacion.
- Limite anti spiral-of-death: `MaxSubStepsPerUpdate` (default 8). Si se alcanza y queda exceso, el resto se recorta con `fmod(remainder, h)` (documentado) y se emite diagnostico no-fatal.

## 4. Cadenas y resolucion

- Procesa grupos y cadenas de 08-171 en orden de configuracion; huesos en orden root->tip (orden de cadena).
- Resolucion por `BoneRef` path jerarquico contra `nodeNames/nodeParentIndices` (`ResolveSecondaryMotionBoneRef`), sin indices hardcodeados.
- Si un bone no resuelve: diagnostico de error y resultado `Ok=false` (no crash); no se inventa mapeo.
- Estado dinamico independiente por grupo/cadena/hueso (`SecondaryMotionState`), separado de `SkeletonProfile`.

## 5. Limites articulares

- Limite `MaxAngleDegrees` de config (cono angular respecto a pose primaria/target).
- Tras integrar: `delta = inverse(targetR)*newR`, si `|delta| > maxRad` se clampa a `maxRad` sobre el mismo eje y se elimina la componente de velocidad que empuja hacia afuera (`vAlong > 0 => v -= axis*vAlong`).

## 6. Estado, reset y teletransporte

- Estado separado de `SkeletonProfile`: `SecondaryMotionState` (acumulador + grupos/cadenas/bones con rotacion dinamica/velocidad/inicializado).
- APIs: `EnsureState`, `ResetAll`, `ResetGroup`, `ResetChain`, `SetGroupEnabled`/`GetGroupEnabled` (runtime override), `Update`.
- Reset (total/grupo/cadena): reinicia velocidades a 0, inicializa rotacion dinamica = rotacion primaria actual, limpia acumulador (ResetAll) / mantiene acumulador global salvo reinicio total.
- Desactivacion (config.Enabled=false o EnabledOverride runtime=false): no aplica rotacion secundaria; salida = pose primaria; velocidades se ponen a 0 y rotacion dinamica se resincroniza a primaria en `ApplyToPose` (politica determinista: al reactivar parte desde pose primaria actual, sin velocidad antigua).
- Teletransporte: mecanismo explicito `ResetAll/ResetGroup/ResetChain` (recomendado). Deteccion automatica opcional por salto angular (`AutoResetAngleThresholdRadians`, default 0 = off) para no inventar heuristicas no fiables; si se activa y detecta salto, resetea el grupo y emite diagnostico.

## 7. Integracion con PosePipeline

- Adaptador real (no pass-through falso): `Engine/Animation/SecondaryMotionPosePipelineAdapter.hpp` (`SecondaryMotionPosePipelineStage`).
- Consume `PosePipelineFrame` node pose como primaria; requiere `hasNodePose` y arrays consistentes (si no, error sin mutar frame).
- Llama `SecondaryMotionSolver::Update(...)` con dt explicito (`SetDeltaTimeSeconds`) y estado externo; escribe `frame.nodeLocalTransforms` con resultado. No muta frame en fallo.
- Respeta enabled de grupo (config + runtime override) y enabled de etapa via `PosePipeline`.
- No duplica orquestacion del pipeline; el solver solo avanza su propio acumulador de simulacion cuando la etapa se ejecuta.
- Slot fijo `SecondaryMotion` (entre `Deformation` y `Attachments`) validado por test.

## 8. Resultados de tests (172-A..172-I)

`Tests/Pure/Animation/secondary_motion_solver_test.cpp` — **47 PASS / 0 FAIL** (Debug y Release).

- **172-A Oscilacion/estabilizacion (<2s):** cadena 3 huesos, perturbacion inicial 30 deg (eje X) sobre bone1. Se observa desplazamiento no trivial, disminucion de amplitud y cruce de signo (oscilacion). Error final < 2 deg tras 2s simulados (120 frames @ 60fps).
- **172-B Timestep variable (60fps vs 15fps):** misma simulacion total 2s (120 frames @1/60 y 30 frames @1/15, fixed step interno 1/60, maxSubSteps 10). Ambos finitos/OK, sin explosion (acotado), limites respetados. Diferencia final 60fps vs 15fps < 8 deg.
- **172-C Pose primaria cambia:** converge a primaria inicial, cambia target (+35 deg), converge al nuevo target (<2 deg), luego se mantiene sin crecimiento de error (no acumulacion).
- **172-D Desactivacion:** durante movimiento, al desactivar resultado vuelve exactamente a primaria (error ~0), se mantiene en primaria; al reactivar no recupera velocidad antigua (arranca desde primaria).
- **172-E Teletransporte/reset:** tras discontinuidad grande de primaria + `ResetAll`: acumulador=0, velocidad=0, rotacion dinamica = nueva primaria, siguiente update sin explosion (<2 deg).
- **172-F Limites articulares:** perturbacion inicial 60 deg con limite 20 deg, 240 frames: nunca supera limite (+0.5 deg margen numerico).
- **172-G Independencia de grupos:** dos grupos (bones distintos). Desactivar/resetear grupo 1 no modifica grupo 2.
- **172-H Determinismo:** misma entrada/config/pasos => resultado identico (bitwise dentro de tolerancia 1e-6).
- **172-I Integracion PosePipeline:** etapa ejecutada en slot fijo (tras Deformation, antes de Attachments), aplica secondary motion, input no mutado, etapa deshabilitada = pass-through sin cambios.

## 9. Parametros usados para estabilizacion < 2s (172-A)

- `Stiffness = 0.60` -> `k = 72`
- `Damping = 0.45` -> `c = 0.45 * 2 * sqrt(72) = 7.64` (damping ratio ~0.45, subamortiguado)
- `FixedTimeStepSeconds = 1/60`
- `MaxSubStepsPerUpdate = 8`
- `GravityInfluence = 0` (test aislado)
- `MaxAngleDegrees = 45`
- Perturbacion inicial: 30 deg. Resultado: error final < 2 deg antes de 2s.

## 10. Build / regresion

- `cmake --build --preset windows-debug` — OK.
- `cmake --build --preset windows-release` — OK.
- `KomaEngineSecondaryMotionSolverTests` (Debug): **47 PASS, 0 FAIL**.
- `KomaEngineSecondaryMotionSolverTests` (Release): **47 PASS, 0 FAIL**.
- `ctest --test-dir build/debug --output-on-failure`: **36/36 PASS**.
- `ctest --test-dir build/release --output-on-failure`: **36/36 PASS**.

## 11. Limitaciones

- No colisiones, no cloth, no rigid bodies, no self-collision.
- Modelo angular simplificado (spring-damper sobre rotacion local); no inercia tensorial ni masa distribuida real.
- Gravedad es aproximacion angular local (bias), no dinamica fisica completa.
- Resolucion de BoneRef depende de coincidencia exacta de path en frame; si path no coincide, la cadena reporta error.
- Deteccion automatica de teletransporte desactivada por defecto (opt-in por umbral); se recomienda reset explicito.
- Sin integracion directa en Application/renderer (no requerida); adapter de pipeline disponible para uso por capa superior.
- Sin UI de edicion/runtime.

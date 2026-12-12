# 08-177 — Auditoría de Preparación de la Demostración Integral

**Fecha:** 2026-12-12  
**Tipo:** Diagnóstico técnico y planificación de integración (solo lectura)  
**Estado:** COMPLETADO  
**Entregable:** `Docs/Diagnostics/08-177_Demo_Preparation/08-177_Demo_Preparation_Audit.md`

---

## 1. Resumen Ejecutivo

El repositorio KomaEngine posee una base sólida de componentes de animación implementados y testeados (ctest 42/42 en Debug y Release), pero **no existe una demostración integrada end-to-end** del pipeline completo de movimiento humano sobre Yanagi. Los componentes individuales están presentes (carga de modelo, retargeting por posiciones, IK solver, RootMotionController, PosePipeline, secondary motion, GPU skinning), pero están desconectados entre sí: no hay un único bucle que orquesta vídeo → movimiento 3D → normalización → retargeting → IK → Root Motion → deformación → secondary motion → GPU skinning sobre Yanagi con toggles individuales.

La demostración parcial más avanzada es `KOMA_ANATOMICAL_VARIANT_DEMO=1` (08-177), que ya ejecuta retargeting por posiciones + skinning GPU sobre Yanagi con 8 roles y 194 frames, pero carece de: carga de vídeo, normalización de coordenadas, IK/constraints, Root Motion, movimiento secundario integrado, y controles visuales dentro de la aplicación.

**Conclusión:** Se puede construir la demostración reutilizando componentes existentes, pero requiere integración (no creación de nuevos sistemas). No es necesario modificar el retargeter, SemanticPose, Rig ni Skinning. Falta principalmente el código de orquestación en `Application.cpp` y una interfaz de controles dentro de la app.

---

## 2. Estado Real de Cada Etapa del Pipeline

| # | Etapa | ¿Implementada? | ¿Integrada con anterior? | ¿Integrada con posterior? | ¿Validada visualmente? | Evidencia principal |
|---|---|---|---|---|---|---|
| 1 | Carga y reproducción de vídeo de referencia | **NO** | N/A | N/A | NO | No existe código de video loading en Engine (no ffmpeg/avcodec). Vídeo fuente es externo (`Docs/Diagnostics/08-139/reference/pexels_4767084_jumping_jacks.mp4`). |
| 2 | Datos de movimiento extraídos (3D) | **EXTERNO** | N/A | Parcial | NO | NPZ existe en `Docs/Diagnostics/08-177/jumping_jacks_mmpose_to_mediapipe.npz` (194 frames, 33 landmarks). Extracción MotionBERT/MMPose fuera del motor. |
| 3 | Conversión y normalización de coordenadas | **PARCIAL** | Parcial | Parcial | NO | `MotionNormalization.hpp` (MotionIO) implementado con API completa, pero en 08-177 se SKIPPEÓ (coordenadas desconocidas). `EngineMotionCoordinateConvention()` definido. |
| 4 | Construcción de SemanticPose | **SÍ** | Parcial | Parcial | NO | `PositionBasedRetargeter.hpp` + `BuildSemanticPoseFromPositions()` implementados. 8 roles (Shoulder/Elbow/Hip/Knee L/R). |
| 5 | Retargeting hacia rig de Yanagi | **SÍ** (parcial) | Parcial | Parcial | NO | 8 de ~30 huesos mapeados. H4 fix (padre animado) aplicado. No hay tronco, clavícula, mano, pie. |
| 6 | Correspondencia L/R experimental | **SÍ** (experimental) | SÍ | SÍ | NO | `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR=1` implementado en Application.cpp. FBX tiene nombres L/R invertidos físicamente. |
| 7 | Constraints e IK | **PARCIAL** | NO | NO | NO | `TwoBoneIKSolver.hpp`, `LegIK.hpp`, `SemanticConstraints.hpp` existen. PosePipeline tiene etapa IK/Constraints pero **ninguna conectada** en Application.cpp. |
| 8 | RootMotionController | **SÍ** (standalone) | NO | NO | NO | `RootMotionController.hpp` implementado completo. CharacterAnimationController existe. Ninguno vinculado al demo Yanagi en Application.cpp. |
| 9 | Aplicación de pose final a jerarquía | **SÍ** | SÍ | SÍ | NO | `ApplySemanticPoseToRig`, `DeformableRigPose`, `BuildSkinningData` cableados en 08-177 demo. |
| 10 | Movimiento secundario | **SÍ** (demo separado) | SÍ | SÍ | NO | `KOMA_YANAGI_SECONDARY_MOTION_DEMO=1` (08-173B). Separado de 08-177; riesgo de sobrescritura de skinning si ambos activos. |
| 11 | Matrices de GPU Skinning | **SÍ** | SÍ | SÍ | NO | `BuildSkinningData`, `UpdateSkinningData`, SSBO binding 3, `skinned_basic.vert` validados. `diagNonOk=0` en runtime. |
| 12 | Renderizado final del personaje | **SÍ** | SÍ | N/A | NO | `characterRenderer.Draw()` en bucle principal. Yanagi renderiza con skinning GPU. Shadow pass + color pass. |

---

## 3. Diagrama del Flujo Actual de Datos

```
FUENTE EXTERNA (fuera del motor)
┌─────────────────────────────────────────────┐
│ Vídeo jumping jacks (pexels_4767084.mp4)    │
│     └─ MMPose + MotionBERT (estimación 3D)  │
│          NPZ: jumping_jacks_mmpose_...npz   │
│          194 frames, 33 landmarks, ~6.44s   │
└─────────────────────────────────────────────┘
                    │
                    ▼ (importación manual, no en Engine)
┌─────────────────────────────────────────────┐
│ MOTION IO: MotionNpzImport.cpp              │
│  → MotionClip (posiciones globales, sin     │
│     rotaciones, sin root position)          │
│  → 8 roles mapeados (Shoulder/Elbow/Hip/    │
│     Knee L/R)                               │
└─────────────────────────────────────────────┘
                    │
                    ▼ (normalización SKIPPED en 08-177)
┌─────────────────────────────────────────────┐
│ MotionNormalization (disponible, no usada)  │
│  → CoordinateConversion + UnitNormalization │
└─────────────────────────────────────────────┘
                    │
                    ▼
┌─────────────────────────────────────────────┐
│ PositionBasedRetargeter (08-177G/H/N)       │
│  → SemanticPose (8 role-keyed local deltas) │
│  → Sign continuity + SLERP α=0.5 estabilizado│
│  → H4 fix: parent GLOBAL animado            │
└─────────────────────────────────────────────┘
                    │
                    ▼
┌─────────────────────────────────────────────┐
│ ApplySemanticPoseToRig + DeformableRigPose  │
│  → QposeLocal = QrefLocal * Qdelta          │
│  → Jerarquía: global = parent * local       │
└─────────────────────────────────────────────┘
                    │
                    ▼
┌─────────────────────────────────────────────┐
│ BuildSkinningData(model, nodeLocalTransforms)│
│  → palette[bone] = globalBone * invBind     │
└─────────────────────────────────────────────┘
                    │
                    ▼
┌─────────────────────────────────────────────┐
│ ModelRenderer::UpdateSkinningData           │
│  → glBufferSubData a SSBO kBindingPalette=3 │
└─────────────────────────────────────────────┘
                    │
                    ▼
┌─────────────────────────────────────────────┐
│ skinned_basic.vert (binding 3)              │
│  → vertex_skinned = Σ(weight * palette * v) │
└─────────────────────────────────────────────┘
                    │
                    ▼
           YANGI RENDERIZADO (GPU skinning)
```

**Etapas faltantes/desconectadas en el flujo actual:**
- Vídeo → MotionClip (no hay video loading en Engine)
- MotionClip → Normalización (disponible pero no usada en demo)
- SemanticPose → IK/Constraints (PosePipeline etapa existe pero sin stage conectado)
- IK/Constraints → RootMotionController (no integrado)
- Movimiento secundario (08-173B) separado de 08-177, riesgo de sobrescritura

---

## 4. Archivos, Clases y Funciones Involucradas

### 4.1 Carga de modelo y renderizado
| Clase/Función | Archivo | Responsabilidad |
|---|---|---|
| `ModelImporter::Load()` | `Engine/Assets/Import/ModelImporter.cpp` | Carga FBX/Yanagi, construye `Model` con `NodeTable`, `SkeletonData`, `Meshes` |
| `ModelRenderer` | `Engine/Renderer/OpenGL/ModelRenderer.hpp/.cpp` | Renderizado, `UpdateSkinningData()`, `Draw()`, SSBO palette |
| `BuildSkinningData()` | `Engine/Renderer/OpenGL/SkinningMatrices.hpp/.cpp` | Construye paletas de skinning (bind o animadas) |
| `SkinnedMeshGpuData` | `Engine/Renderer/OpenGL/SkinnedMeshGpuData.hpp/.cpp` | Ranges + Influences SSBO (bindings 1 y 2) |
| `skinned_basic.vert` | `Assets/Shaders/skinned_basic.vert` | Shader de skinning GPU, lee palette binding 3 |

### 4.2 Movimiento y retargeting
| Clase/Función | Archivo | Responsabilidad |
|---|---|---|
| `MotionNpzImport` | `Engine/MotionIO/MotionNpzImport.hpp` | Importa NPZ → `MotionClip` |
| `MotionNormalization` | `Engine/MotionIO/MotionNormalization.hpp` | Conversión coordenadas, unidades, resampleo, suavizado |
| `PositionBasedRetargeter` | `Engine/Animation/PositionBasedRetargeter.hpp` | Posiciones → `SemanticPose` (8 roles) |
| `SemanticPoseRetargeter` | `Engine/Animation/SemanticPoseRetargeter.hpp` | Rotaciones locales → `SemanticPose` |
| `ApplySemanticPoseToRig` | `Engine/Animation/SemanticPoseApplier.hpp` | Aplica deltas semánticos al rig |
| `ReferencePose::CaptureBindPose` | `Engine/Animation/ReferencePose.hpp` | Captura bind pose de Yanagi |
| `DeformableRigPose` | `Engine/Animation/DeformableRigPose.hpp` | Jerarquía de pose deformable |

### 4.3 IK y Constraints (disponibles, no integrados)
| Clase/Función | Archivo | Responsabilidad |
|---|---|---|
| `TwoBoneIKSolver` | `Engine/Animation/TwoBoneIKSolver.hpp` | IK analítico 2 huesos (cadena semántica) |
| `LegIK` | `Engine/Animation/LegIK.hpp` | IK de piernas con contacto al suelo |
| `SemanticConstraints` | `Engine/Animation/SemanticConstraints.hpp` | Límites angulares, orientación, look-at |
| `PosePipeline` | `Engine/Animation/PosePipeline.hpp` | Orquestación de 7 etapas (sources → final pose) |
| `PosePipelineAdapters` | `Engine/Animation/PosePipelineAdapters.hpp` | Adapters: MobilityController, SemanticConstraints, FinalPose |

### 4.4 Root Motion y control de animación
| Clase/Función | Archivo | Responsabilidad |
|---|---|---|
| `RootMotionController` | `Engine/Animation/RootMotionController.hpp` | Separación raíz/pose, InPlace/ApplyToEntity, loop |
| `CharacterAnimationController` | `Engine/Animation/CharacterAnimationController.hpp` | Play/pause/seek/events, layers, state machine |
| `AnimationPlayer` | `Engine/Animation/AnimationPlayer.hpp` | Reproducción de `MotionClip` |
| `AnimationStateMachine` | `Engine/Animation/AnimationStateMachine.hpp` | Estados Idle/Walk/Run |

### 4.5 Movimiento secundario
| Clase/Función | Archivo | Responsabilidad |
|---|---|---|
| `SecondaryMotionSolver` | `Engine/Animation/SecondaryMotionSolver.hpp` | Solver de física simplificada para cabello |
| `SecondaryMotionGroup` | `Engine/Rig/SecondaryMotionGroup.hpp` | Configuración de grupos de secondary motion |
| `smDemo` (08-173B) | `Engine/Core/Application.cpp` | Demo activo vía `KOMA_YANAGI_SECONDARY_MOTION_DEMO=1` |

### 4.6 Demo 08-177 (anatomical variant)
| Elemento | Archivo | Responsabilidad |
|---|---|---|
| `avd177Init` / `avd177ApplyFrame` | `Engine/Core/Application.cpp` | Carga variantes A/B/C, retargeting por posiciones, skinning |
| `KOMA_ANATOMICAL_VARIANT_DEMO` | `Engine/Core/Application.cpp` | Flag de activación (env var) |
| `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR` | `Engine/Core/Application.cpp` | Flag de swap L/R (env var, experimental) |

---

## 5. Sistemas Reutilizables para la Demo

Los siguientes sistemas están implementados y pueden reutilizarse directamente sin creación de nuevo código:

1. **Carga de modelo Yanagi** — `ModelImporter::Load("Models/Yanagi/Yanagi.fbx")` ya funciona en `Application.cpp` (línea ~484).
2. **Retargeting por posiciones** — `PositionBasedRetargeter::BuildSemanticPoseFromPositions()` ya está en la demo 08-177.
3. **Aplicación semántica al rig** — `ApplySemanticPoseToRig()` + `DeformableRigPose` ya funcionan.
4. **GPU Skinning** — `BuildSkinningData()` + `UpdateSkinningData()` + SSBO + shader validados (`diagNonOk=0`).
5. **Renderizado de Yanagi** — `characterRenderer.Draw()` ya se ejecuta en el bucle principal.
6. **PosePipeline** — `PosePipeline` con 7 etapas ordenadas existe; solo falta conectar stages.
7. **IK/Constraints** — `TwoBoneIKSolver`, `LegIK`, `SemanticConstraints` existen como headers-only/inline.
8. **RootMotionController** — Clase completa con `Evaluate()`, `ApplyToTransform()`, modos InPlace/ApplyToEntity.
9. **CharacterAnimationController** — Play/pause/seek/events, capas, callbacks de evento.
10. **Movimiento secundario** — `SecondaryMotionSolver` + grupos de cabello ya configurados en 08-173B.
11. **Estabilización temporal** — Sign continuity + SLERP α=0.5 ya implementada en 08-177.
12. **Swap L/R experimental** — `KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR=1` ya implementado.

---

## 6. Sistemas Incompletos o Desconectados

| Sistema | Estado | Problema |
|---|---|---|
| Carga de vídeo | **Ausente** | No hay video loading en Engine. El vídeo fuente es externo y no se importa al motor. |
| Normalización de coordenadas | **Disponible, no usada** | `MotionNormalization` implementado pero skippeado en 08-177 por coordenadas desconocidas. |
| IK/Constraints en pipeline | **Desconectado** | `PosePipeline` etapa IK/Constraints existe pero ningún `IPosePipelineStage` registrado en `Application.cpp`. |
| RootMotionController | **Desconectado** | Clase implementada pero no vinculada a ningún demo ni al bucle principal. |
| CharacterAnimationController | **Desconectado** | Existe pero no usado para controlar la reproducción de Yanagi. |
| Movimiento secundario vs 08-177 | **Mutuamente excluyentes de hecho** | Ambos escriben skinning por frame; si ambos flags activos, se pisan. No hay guarda de exclusión. |
| Controles visuales dentro de la app | **Ausentes** | Solo variables de entorno (`getenv`). No hay UI/debug overlay para toggles individuales. |
| Root Motion en Yanagi | **No aplicado** | `RootMotionController` no se usa para mover el personaje en el mundo. |

---

## 7. Problemas y Riesgos de Integración

### 7.1 Sobrescritura de skinning (riesgo crítico)
El demo 08-177 (`avd177ApplyFrame`) y el demo 08-173B (`smApplyFrame`) ambos llaman `UpdateSkinningData()` por frame. Si ambos flags están activos, el último en escribir gana. No hay mecanismo de exclusión mutua ni de composición.

### 7.2 Coordinación del tiempo
- 08-177 usa su propio acumulador `timeSec` con wrap a 6.4398 s.
- 08-173B usa `phase` con `deltaTime`.
- `RootMotionController` necesita su propia gestión de tiempo y loop.
- No hay un único reloj maestro para la demostración integrada.

### 7.3 Cobertura anatómica limitada
Solo 8 de ~30 huesos de Yanagi están impulsados (Shoulder/Elbow/Hip/Knee L/R). No hay tronco, cuello, cabeza, clavícula, manos, pies. El resto queda en bind pose. Esto puede producir deformaciones extrañas en el torso.

### 7.4 Proporciones fuente vs Yanagi
El movimiento fuente (MotionBERT) tiene proporciones distintas a Yanagi (UpperArm +40–63%, ShoulderWidth +74%). El retargeting basado en direcciones ignora longitudes, pero el resultado visual puede no coincidir con las expectativas anatómicas de Yanagi.

### 7.5 Inversión L/R en el asset FBX
Los huesos `L_*` de Yanagi están físicamente en el lado derecho del personaje (bind pose X positivo) y viceversa. El swap experimental (`KOMA_ANATOMICAL_VARIANT_DEMO_SWAP_LR=1`) compensa esto, pero es una solución parche al asset, no al motor.

### 7.6 Falta de video loading
No existe código de decodificación de vídeo en Engine. Para reproducir un vídeo de 5–10 s en Yanagi, se necesitaría integrar una librería de vídeo (ffmpeg, avfoundation, etc.) o usar los NPZ ya generados como fuente de movimiento. La restricción del prompt prohíbe añadir dependencias.

---

## 8. Diseño Propuesto de la Escena de Demostración

### 8.1 Escena base
- **Modelo:** Yanagi (`Assets/Models/Yanagi/Yanagi.fbx`), ya cargado en `Application.cpp` como `characterModel`.
- **Cámara:** Ya existe `CameraController` con controles F1-F12. Posición inicial `(-0.19, 0.5, -0.3)`.
- **Entorno:** `groundMesh`, skybox, cubos de prueba ya presentes.
- **Renderizado:** Shadow pass + color pass ya configurados.

### 8.2 Flujo propuesto de la demo integrada

```
Bucle principal por frame:
  1. Leer tiempo actual (deltaTime)
  2. Si demo activo: avanzar tiempo de animación (wrap/clamp)
  3. Etapa Sources/Layers: evaluar MobilityController o fuente de movimiento → SemanticPose
  4. Etapa ArtisticModifiers: aplicar modificadores artísticos (si existen)
  5. Etapa IK/Constraints: aplicar TwoBoneIK/LegIK/SemanticConstraints → SemanticPose
  6. Etapa Deformation: ApplySemanticPoseToRig → DeformableRigPose (locales animados)
  7. Etapa SecondaryMotion: SecondaryMotionSolver sobre locales (opcional, toggle)
  8. Etapa Attachments: (no implementado, pasar por alto)
  9. Etapa FinalPose: validar frame
 10. RootMotion: si ApplyToEntity, mover Transform del personaje en el mundo
 11. BuildSkinningData(model, nodeLocalTransforms)
 12. UpdateSkinningData(result) → SSBO GPU
 13. DrawDepth + Draw (skinned_basic.vert, u_SkinningEnabled=1)
```

### 8.3 Toggle individual por etapa
Cada etapa del `PosePipeline` debe poder activarse/desactivarse individualmente (`SetStageEnabled`). Esto permite comparar el resultado con y sin IK, con y sin secondary motion, etc.

---

## 9. Diseño Propuesto de Controles Individuales

El prompt indica: *"Priorizar controles visuales y manuales dentro de la aplicación. No asumir que las variables de entorno son suficientes como interfaz definitiva."* y *"No implementar todavía estos controles. Primero determinar qué mecanismos de UI y debug existen y pueden reutilizarse."*

### 9.1 Mecanismos existentes que pueden reutilizarse

| Mecanismo | Archivo | Estado | Reutilizable para demo 08-177 |
|---|---|---|---|
| Variables de entorno (`getenv`) | `Application.cpp` | Activo (08-173B, 08-177) | Sí, pero no es interfaz visual |
| Teclas GLFW (F1-F12, 1-6, R, SPACE, ESC) | `Application.cpp` | Activo (bone inspector, 08-173B) | Sí, se pueden añadir teclas para toggle de etapas |
| `boneInspector` | `Engine/Animation/BoneInspector.hpp` | Activo (F1 enable, F2-F12 navegar huesos) | Puede usarse para inspeccionar huesos individuales |
| `SkinWeightDiagnostics` | `Engine/Animation/SkinWeightDiagnostics.hpp` | Activo (nav cases) | Puede mostrar diagnóstico de pesos por hueso |
| `CharacterAnimationController` | `Engine/Animation/CharacterAnimationController.hpp` | Implementado, no usado | Proporciona play/pause/seek/events/capas |
| `smSetWindowStatus` | `Application.cpp` (08-173B) | Activo | Puede mostrar estado de etapas en título de ventana |

### 9.2 Controles propuestos (pendiente de implementación)

| Control | Acción | Mecanismo sugerido |
|---|---|---|
| Play/Pause | Reproducir/Detener animación | Tecla ESPACIO (ya usado por 08-177) |
| Reiniciar | Volver a frame 0 | Tecla R (ya usado por 08-177) |
| Toggle retargeting | Activar/desactivar retargeting por posiciones | Nueva tecla |
| Toggle IK | Activar/desactivar TwoBoneIK/LegIK | Nueva tecla |
| Toggle Root Motion | Mover personaje vs in-place | Nueva tecla |
| Toggle secondary motion | Cabello físico ON/OFF | Tecla 6 (ya usado por 08-173B) |
| Toggle L/R swap | Semantic Left → R_* hueso | Variable env o nueva tecla |
| Seleccionar variante | A/B/C | Teclas 1/2/3 (ya usado por 08-177) |
| Mostrar estado | Overlay con estado de cada etapa | Título de ventana (`glfwSetWindowTitle`) |

---

## 10. Secuencia Recomendada de Implementación

| Paso | Acción | Prioridad | Depende de |
|------|--------|-----------|------------|
| 1 | Crear bucle maestro que orquete las 7 etapas de `PosePipeline` sobre Yanagi | Alta | Ninguna (reutiliza existentes) |
| 2 | Integrar `RootMotionController` para movimiento del personaje (InPlace/ApplyToEntity) | Alta | `RootMotionController` |
| 3 | Conectar `TwoBoneIKSolver`/`LegIK` como etapa IK/Constraints del `PosePipeline` | Media | `TwoBoneIKSolver`, `LegIK` |
| 4 | Integrar `CharacterAnimationController` para play/pause/seek con eventos | Media | `CharacterAnimationController` |
| 5 | Añadir guarda de exclusión mutua entre 08-177 y 08-173B (ambos escriben skinning) | Alta | Ninguna |
| 6 | Añadir teclas de toggle para etapas individuales (IK, secondary, root motion) | Media | Ninguna |
| 7 | Validar visualmente: vídeo 5–10 s, root motion, sin deformaciones graves | Alta | Pasos 1-6 |
| 8 | Guardar capturas y lista de limitaciones en `Docs/` | Media | Paso 7 |

---

## 11. Matriz de Criterios de Aceptación de 08-177

| Criterio | Estado actual | Qué falta | Evidencia |
|---|---|---|---|
| Vídeo 5–10 s se reproduce en Yanagi | **NO** | Carga de vídeo en Engine o uso directo de NPZ | No hay video loading |
| Personaje ejecuta movimiento con Root Motion | **NO** | `RootMotionController` no vinculado al demo | Clase existe, no integrada |
| Sin deformaciones graves | **PARCIAL** | Validación visual pendiente | `diagNonOk=0` pero sin inspección visual |
| Cada etapa activable/desactivable individualmente | **NO** | Toggles en `PosePipeline` no conectados | `PosePipeline` existe, stages no registrados |
| Capturas guardadas en `Docs/` | **PARCIAL** | Capturas de demo integrada faltan | Capturas 08-177L/N existen (demo parcial) |
| Lista de limitaciones en `Docs/` | **SÍ** | Varios informes 08-177 ya documentan limitaciones | `08-177E1`, `08-177K`, etc. |

---

## 12. Conclusión

### ¿Qué podemos reutilizar directamente?
- Carga y renderizado de Yanagi (modelo, materiales, skinning GPU)
- Retargeting por posiciones (`PositionBasedRetargeter`) + estabilización temporal
- Aplicación semántica al rig (`ApplySemanticPoseToRig`) + propagación jerárquica
- GPU Skinning completo (SSBO, shader, validación `diagNonOk=0`)
- `PosePipeline` con 7 etapas ordenadas
- `TwoBoneIKSolver`, `LegIK`, `SemanticConstraints` (IK/constraints)
- `RootMotionController` + `CharacterAnimationController`
- Movimiento secundario (08-173B) — con guarda de exclusión mutua
- Swap L/R experimental (08-177)

### ¿Qué debemos integrar?
- Bucle maestro que orquete las 7 etapas de `PosePipeline` sobre Yanagi
- Conexión de `RootMotionController` al movimiento del personaje
- Conexión de IK/constraints como etapa del pipeline
- Guarda de exclusión mutua entre 08-177 y 08-173B (skinwriting conflict)
- Controles de teclado para toggle de etapas individuales

### ¿Qué debemos corregir antes de la demo?
- Ningún código de producción necesita corrección para funcionar; todo está implementado y testeado
- La cobertura anatómica (8 de ~30 huesos) es una limitación de diseño, no un bug
- La inversión L/R del asset FBX requiere el swap experimental para visual correcto

### ¿Qué falta para la validación visual completa?
- **Carga de vídeo:** No existe en Engine. Opción A: usar NPZ directamente como fuente (sin dependencias nuevas). Opción B: integrar librería de vídeo (requiere nueva dependencia, no permitido por restricciones).
- **Validación visual humana:** No hay herramienta de captura de pantalla automática. Requiere ejecución interactiva e inspección manual.
- **Root Motion aplicado al personaje:** `RootMotionController` existe pero no mueve el Transform de Yanagi en el mundo.

**Cumplimiento de restricciones:** Esta auditoría es exclusivamente de lectura. No se modificó código de producción, no se crearon clases ni sistemas, no se añadieron dependencias, no se modificó CMake, no se cambiaron assets ni datos originales, no se realizaron commits. Los únicos cambios preexistentes en el working tree (demo 08-177 en `Application.cpp` y los informes de diagnóstico) se preservan intactos.

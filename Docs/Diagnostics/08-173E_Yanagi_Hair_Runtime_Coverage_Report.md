# 08-173E - Diagnóstico de cobertura capilar mediante entorno de tests existente

**Fecha:** 2026-12-08  
**Tipo:** Auditoría / diagnóstico (sin correcciones)  
**Estado:** **Incompleto por bloqueo técnico de extracción runtime** (documentado)

## 1. Causa del fallo del diagnóstico anterior (y del actual)

### 1.1 Hallazgo de Fase 1 (confirmado)

Se inspeccionó `Tests/Pure/Animation/secondary_motion_integration_test.cpp` (`KomaEngineSecondaryMotionIntegrationTests`) tal como pide el prompt.

- **Confirmado:** ese test **NO carga Yanagi**. Construye un rig sintético en memoria (`MakeSimpleRig()`, nodos `Root/Bone1/Bone2/Tip`, malla sintética) y ejecuta checks 173-A..H sobre ese rig. No usa `ModelImporter::Load`, no referencia `Yanagi.fbx`, no construye NodeTable desde FBX real.
- **Confirmado:** no hay ningún test en `Tests/Pure/**/*.cpp` que cargue `Yanagi.fbx` (búsqueda en árbol de tests).
- Por tanto, la premisa del prompt ("reutilizar el entorno de tests existente que carga correctamente Yanagi") no se cumple en el estado actual del repositorio: no existe tal test.

### 1.2 Fallo del diagnóstico independiente (confirmado)

Se reprodujo el fallo:
- Se creó un diag temporal aislado (mismo estilo de target CMake que `KomaEngineSecondaryMotionIntegrationTests`: `add_executable`, `target_link_libraries(... glm::glm KomaEngineRig Engine)`, includes Engine/Tests/GLAD).
- Compiló en Debug.
- Al ejecutar: crash `exit -1073741819` (access violation) durante `ModelImporter::Load(AssetPath("Models/Yanagi/Yanagi.fbx"))`.
- El mismo binario (mismo target) compilado con el source verbatim del integration test (sin carga Yanagi) ejecuta OK (exit 0). El mismo modelo se carga correctamente en la aplicación (`Engine/Core/Application.cpp` usa el mismo patrón de carga).
- Con el diag mínimo (solo carga + print), el crash ocurre dentro de `ModelImporter::Load` (se observó `START/LOADING` antes del crash). 

**Causa demostrable:** crash en/tras `ModelImporter::Load` al cargar `Yanagi.fbx` desde un exe de diagnóstico mínimo en este contexto. **Causa raíz interna no aislada** (podría ser dependencia de inicialización/orden/estado global/layout; no se modificó Engine para investigarlo porque está fuera de alcance y el prompt prohíbe tocar runtime/motor). No se asumió una causa específica sin evidencia.

### 1.3 Qué se intentó (aislado, todo limpiado)
- Diag standalone en target propio (estilo integration test) -> crash en Load.
- Diag basado en copia verbatim del integration test source (mismo target) con main reemplazado por carga simple -> crash en Load.
- Diag con main original intacto -> OK (pero no cargaba Yanagi). 
- CMakeLists restaurado; archivos temporales eliminados.

## 2. Entorno de test reutilizado

- `KomaEngineSecondaryMotionIntegrationTests` (`Tests/Pure/Animation/secondary_motion_integration_test.cpp`): ejecuta y pasa (37/37 CTest suite verde en estado previo), pero **no carga Yanagi** (rig sintético). No fue modificado.

## 3. Inventario de cadenas y rutas

Fuente confirmada: strings del FBX `Assets/Models/Yanagi/Yanagi.fbx` (08-173D) + jerarquía HairF_01-03 confirmada por 08-173.

| Cadena | Huesos (FBX) | Ruta/parenting | Índice nodo / BoneBinding / mesh | Estado |
|---|---|---|---|---|
| HairA | `Ctr_HairA` | No concluyente (no dumpeado) | No concluyente | Nombre confirmado |
| HairB | `Ctr_HairB_01..04` | Inferido por naming | No concluyente | Nombre confirmado |
| HairB_String | `Ctr_HairB_String_01..06` | Inferido | No concluyente | Nombre confirmado |
| HairB_StringA | `Ctr_HairB_StringA_01..02` | Inferido | No concluyente | Nombre confirmado |
| HairB_StringB | `Ctr_HairB_StringB_01..02` | Inferido | No concluyente | Nombre confirmado |
| HairC | `Ctr_HairC_01..03` | Inferido | No concluyente | Nombre confirmado |
| HairD | `Ctr_HairD_01..03` | Inferido | No concluyente | Nombre confirmado |
| HairE | `Ctr_HairE_01..03` | Inferido | No concluyente | Nombre confirmado |
| HairF | `Ctr_HairF_01..05` | **F_01->F_02->F_03 confirmado (08-173)** bajo `.../Bip001 Head/`. F_04/F_05 inferido | F_01 node=213 skel=203; F_02 node=214 skel=204; F_03 node=218 skel=208. Mesh exacto no registrado | Parcial confirmado |
| HairG | `Ctr_HairG_01..03` | Inferido | No concluyente | Nombre confirmado |
| HairbandA | `Ctr_HairbandA_01..02` | Inferido | No concluyente | Nombre confirmado |
| HairbandB | `Ctr_HairbandB_01..02` | Inferido | No concluyente | Nombre confirmado |

## 4. Estadísticas por mesh y hueso (skin weights)

**No concluyente (bloqueado).** No se pudo extraer. 

Únicos datos reales disponibles (08-173, HairF_01-03):

| Hueso | Vértices influidos | Suma pesos | Peso medio | Max / p50/p90/p95 | Dominante / compartidos hair/non-hair | Mesh |
|---|---:|---:|---:|---|---|---|
| Ctr_HairF_01 | 538 | 200.091 | 0.372 | No disponible | No disponible | No registrado |
| Ctr_HairF_02 | 913 | 339.271 | 0.372 | No disponible | No disponible | No registrado |
| Ctr_HairF_03 | 699 | 189.274 | 0.271 | No disponible | No disponible | No registrado |

## 5. Vértices únicos por cadena

- HairF_01-03: 538/913/699 por hueso (solape entre huesos no calculado) -> único de cadena **no concluyente**.
- Resto: **no concluyente**.

## 6. Distribución de skin weights

**No concluyente** (requiere dump runtime). No se inventan valores.

## 7. Desplazamientos medidos (10° / 20° / 35°)

**No concluyente** (bloqueado). No se obtuvieron mediciones geométricas por cadena.

Evidencia relacionada disponible (08-173, no es lo mismo que 10/20/35° controlado por cadena): delta local secundaria pequeña (0.009-0.078) y palette diff primaria grande (101.41) para HairF_01.

## 8. Clasificación de cobertura

| Cadena | Clasificación | Base |
|---|---|---|
| HairF_01-03 | Baja/Media (efecto actual bajo, confirmada influencia real) | 08-173 real |
| HairF_04-05 | No concluyente | naming |
| HairA | No concluyente | naming |
| HairB / B_String* | No concluyente | naming |
| HairC/D/E/G | No concluyente | naming |
| HairbandA/B | No concluyente | naming |
| HairShadow | Sin influencia útil como cadena dinámica | asset |

## 9. Solapamientos y conflictos

- **Confirmado (riesgo):** HairB y HairB_String* probable anidamiento/solape por naming; no asignar dinámicas independientes sin validar.
- **Confirmado:** no asignar un mismo hueso a dos cadenas dinámicas.
- Solape real de vértices: **no concluyente**.

## 10. Candidatas para Secondary Motion

- Extensión natural (bajo riesgo): `HairF_04-05` (primero).
- Candidatas estructurales a medir: `HairB_01..04`, `HairC/D/E/G_01..03`.
- Requieren datos antes: `HairA` (muy corta), `HairB_String*`, `HairbandA/B`.

## 11. Limitaciones y datos no concluyentes

- El test indicado por prompt no carga Yanagi (rig sintético). No existe test existente que cargue Yanagi.
- Diag runtime independiente crashea en `ModelImporter::Load` (access violation) en este entorno; causa raíz no aislada sin tocar Engine.
- Faltan: pesos por mesh/hueso para todas las cadenas, vértices únicos por cadena, distribución/percentiles, compartidos hair/non-hair, desplazamientos 10/20/35° por hueso/cadena, mesh exacto por influencia.
- No se modificó código/asset/shaders/solver/perfil. No se usaron estimaciones como datos.

## 12. Recomendación práctica para desbloquear (sin implementar aquí)

1. Ejecutar la extracción dentro de un proceso que ya carga modelos reales con éxito (p.ej. integrar un bloque de dump temporal en `Application.cpp` bajo flag de entorno, escribir a archivo y salir) — esto respeta "entorno que carga correctamente" (la app) y evita el crash del exe mínimo. (Requiere permiso explícito porque toca Application.cpp temporalmente; 08-173B ya lo usa como patrón.)
2. Alternativamente, depurar el crash de `ModelImporter::Load` en el exe de test mínimo (posible UB sensible a layout/init) como tarea separada.
3. Una vez obtenido el dump: completar tabla mesh/hueso, uniques por cadena, y deformación 10/20/35°.

## 13. Limpieza / integridad

- No se modificó `Application.cpp`, demo 08-173B, solver, perfiles/grupos, FBX, pesos, inverse binds, shaders, renderer, tests existentes.
- CMakeLists restaurado. Diag temporal eliminado. Sin cambios permanentes de código.
- No commits. No se tocaron archivos dirty preexistentes.

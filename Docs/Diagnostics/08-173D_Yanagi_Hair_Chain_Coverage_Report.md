# 08-173D - Mapeo de cadenas de cabello y cobertura de skinning en Yanagi

**Fecha:** 2026-12-08  
**Tipo:** Auditoría / diagnóstico (solo lectura; sin correcciones)  
**Asset:** `Assets/Models/Yanagi/Yanagi.fbx` (no modificado)

## 1. Resumen ejecutivo

- **Confirmado (asset):** el rig de Yanagi contiene un sistema de cabello grande: `Ctr_HairA`, `Ctr_HairB_01..04` + strings (`HairB_String_01..06`, `HairB_StringA_01..02`, `HairB_StringB_01..02`), `Ctr_HairC_01..03`, `Ctr_HairD_01..03`, `Ctr_HairE_01..03`, `Ctr_HairF_01..05`, `Ctr_HairG_01..03`, más accesorios `Ctr_HairbandA_01..02`, `Ctr_HairbandB_01..02`. (Fuente: escaneo de strings del FBX; ver §3.)
- **Confirmado (08-173):** solo `Ctr_HairF_01/02/03` está configurado en Secondary Motion hoy. Esa cadena tiene skinning real (influenced vertices 538/913/699; totalWeight 200.091/339.271/189.274) y la deformación llega a palette, pero la delta secundaria es pequeña frente al primario.
- **Confirmado (asset):** no hay mesh nombrado "Hair" (solo `Yanagi_HairShadow`, mesh 6) ni material de pelo aparte de `MAT_HairShadow`; la geometría de pelo visible está probablemente embebida en meshes `Body_*` (inferencia por convención de naming/material, no re-confirmada por binding runtime en esta sesión).
- **No concluyente (bloqueo runtime):** no se pudo extraer en esta sesión el mapeo runtime completo de pesos por malla/hueso para todas las cadenas (un diagnóstico temporal aislado compiló pero crasheó en `ModelImporter::Load` al ejecutarlo como exe de diagnóstico; el mismo modelo carga bien en los tests existentes). Por tanto: no hay tabla runtime nueva de "vértices únicos afectados por cadena" para todas las cadenas, ni desplazamiento geométrico medido por cadena (10°/20°/35°) más allá de la evidencia ya registrada para HairF en 08-173.
- **Implicación práctica:** la cobertura actual de Secondary Motion es claramente insuficiente (1 cadena parcial de 7+ cadenas). Pero la selección de cadenas candidatas para una futura ampliación debe basarse en un dump runtime de pesos/desplazamiento por cadena (ver §10/§12).

## 2. Metodología y herramientas

### Realizado (evidencia real)
- **Inspección de asset (FBX):** `assimp info Assets/Models/Yanagi/Yanagi.fbx` (inventario de meshes/materiales/conteos) + escaneo de strings ASCII del FBX para nombres de nodos/huesos/materiales relacionados con "Hair/hair/MAT_".
- **Inspección de código (pipeline real):** `ModelImporter`/`ModelNode`/`ModelMesh`/`BoneBinding`/`SkinWeights`, `BuildSkinningData` (`SkinningMatrices.cpp`), `SkinnedMeshGpuData.cpp`, `ModelRenderer.cpp`, `skinned_basic.vert`, `SecondaryMotionSolver.hpp`, demo 08-173B en `Application.cpp`.
- **Evidencia previa real:** `Docs/Diagnostics/08-173_SecondaryMotion_Yanagi_Integration_Report.md` (diag runtime 08-173 ya ejecutado y registrado; contiene influenced vertices / totalWeight / palette diffs para HairF_01-03).

### Intentado y bloqueado (runtime)
- Se creó un diagnóstico temporal aislado (`Tests/Pure/Animation/yanagi_hair_audit_diag.cpp` + entrada temporal en `Tests/CMakeLists.txt`) para dumpear jerarquía/pesos/desplazamientos por cadena usando el importador real de KomaEngine. Compiló, pero crasheó al ejecutar (`ModelImporter::Load`) en este contexto de exe (exit -1073741819) antes de emitir datos. El mismo FBX carga correctamente en `KomaEngineSecondaryMotionIntegrationTests`. Diagnóstico y cambio de CMake eliminados/restaurados. **No se dejó ningún cambio temporal.**

### No realizado (por restricción / falta de dato runtime)
- No se modificó código/asset. No se ejecutaron builds innecesarios al final (solo hubo builds temporales del diag aislado durante la investigación; luego se limpió).
- No se calcularon desplazamientos geométricos por cadena (10°/20°/35°) porque el dump runtime no emitió datos.

## 3. Estructura completa de cadenas capilares encontradas (asset)

Fuente: strings del FBX (confirmado como nombres presentes en el asset). Jerarquía padre-hijo detallada más allá de naming: **parcialmente confirmada** (HairF_01->02->03 confirmada por 08-173; el resto inferido por convención de nombre, no re-dumpeado en runtime en esta sesión).

| Familia | Huesos presentes en FBX (strings) | Longitud cadena (nombres) | Estado evidencia |
|---|---|---:|---|
| HairA | `Ctr_HairA` | 1 | Nombre confirmado (FBX). Jerarquía/influencia: no concluyente. |
| HairB | `Ctr_HairB_01..04` | 4 | Nombre confirmado. Parenting por nombre inferido. |
| HairB_String | `Ctr_HairB_String_01..06` | 6 | Nombre confirmado. Subcadena/accesorio: inferido. |
| HairB_StringA | `Ctr_HairB_StringA_01..02` | 2 | Nombre confirmado. |
| HairB_StringB | `Ctr_HairB_StringB_01..02` | 2 | Nombre confirmado. |
| HairC | `Ctr_HairC_01..03` | 3 | Nombre confirmado. |
| HairD | `Ctr_HairD_01..03` | 3 | Nombre confirmado. |
| HairE | `Ctr_HairE_01..03` | 3 | Nombre confirmado. |
| HairF | `Ctr_HairF_01..05` | 5 | Nombres confirmados. **HairF_01->02->03 parenting confirmado por 08-173**. F_04/F_05 presencia confirmada, parenting/influencia runtime no re-dumpeada. |
| HairG | `Ctr_HairG_01..03` | 3 | Nombre confirmado. |
| HairbandA | `Ctr_HairbandA_01..02` | 2 | Nombre confirmado (accesorio). |
| HairbandB | `Ctr_HairbandB_01..02` | 2 | Nombre confirmado (accesorio). |
| HairShadow | mesh/material `Yanagi_HairShadow` / `MAT_HairShadow` (no huesos "Ctr_" vistos en strings) | n/a | Confirmado como mesh/material. |

Notas:
- **Confirmado:** "Hair" aparece también como `Yanagi_HairShadow` (mesh/material), no como mesh de pelo principal.
- **No concluyente:** cuáles de estos nodos son deformadores con influencia de skinning vs auxiliares/intermedios (excepto HairF_01-03 confirmados con influencia en 08-173). Se requiere dump runtime de BoneBindings/SkinWeights por hueso.

## 4. Inventario de meshes y materiales (confirmado por assimp info)

- Totales: 251 nodos, 28 meshes, 7 materiales, 6300 entradas hueso-mesh, 155568 vértices, 97680 caras, sin animaciones.
- Bounds: min (-89.21, -2.09, -25.44), max (51.12, 179.54, 14.84).

| Mesh | Nombre | Verts | Bones/mesh | Caras | Material (inferido por nombre) | Clasificación preliminar |
|---:|---|---:|---:|---:|---|---|
| 0 | Yanagi_Body_1 | 10462 | 225 | 11153 | MAT_Yanagi_Body_1 | Cuerpo/ropa (+ posible pelo embebido) — no concluyente |
| 1 | Yanagi_Body_2 | 10285 | 225 | 9859 | MAT_Yanagi_Body_2 | Cuerpo/ropa (+ posible pelo embebido) — no concluyente |
| 2 | Yanagi_Body_3 | 284 | 225 | 280 | MAT_Yanagi_Body_1/2? | Cuerpo — no concluyente |
| 3 | Yanagi_Body_T | 136 | 225 | 124 | MAT_Yanagi_Body_T | Cuerpo — no concluyente |
| 4 | Yanagi_Face | 2247 | 225 | 2872 | MAT_Yanagi_Face | Cara |
| 5 | Yanagi_Face | 420 | 225 | 350 | MAT_Yanagi_Face | Cara |
| 6 | Yanagi_HairShadow | 3184 | 225 | 1097 | MAT_HairShadow | Sombra de pelo (confirmado por nombre/material) |
| 7 | Yanagi_Weapon01 | 3062 | 225 | 2520 | MAT_Yanagi_Weapon | Arma |
| 8 | Yanagi_Weapon02 | 850 | 225 | 676 | MAT_Yanagi_Weapon | Arma |
| 9-17 | Body/Face .002/.003/.004 | (varios) | 225 | (varios) | Body/Face | Variantes/LODs o partes — no concluyente |
| 18-23 | Face .002-.004 | (varios) | 225 | (varios) | Face | Cara |
| 24-27 | Weapon .002-.003 | (varios) | 225 | (varios) | Weapon | Arma |

Materiales confirmados (strings FBX): `MAT_Yanagi_Body_1`, `MAT_Yanagi_Body_2`, `MAT_Yanagi_Body_T`, `MAT_Yanagi_Face`, `MAT_Yanagi_Eye`, `MAT_HairShadow`, `MAT_Yanagi_Weapon`.

**No concluyente:** qué mesh contiene la geometría de pelo visible principal. No hay mesh "Hair"; sospecha razonable = parte de Body_1/Body_2, pero requiere verificación runtime por pesos/material/posición.

## 5. Skin weights por cadena y mesh

### 5.1 Confirmado (08-173, runtime real)

| Cadena/hueso | Mesh | Vértices influidos | Peso total | Peso medio | Max/percentiles | Dominante/compartido | Nota |
|---|---|---:|---:|---:|---|---|---|
| Ctr_HairF_01 | (no registrado en 08-173) | 538 | 200.091 | 0.372 | no re-dumpeado | no concluyente | Confirmado influencia real |
| Ctr_HairF_02 | (no registrado) | 913 | 339.271 | 0.372 | no re-dumpeado | no concluyente | Confirmado |
| Ctr_HairF_03 | (no registrado) | 699 | 189.274 | 0.271 | no re-dumpeado | no concluyente | Confirmado |

### 5.2 No concluyente (resto de cadenas)

Para `HairA, HairB*, HairC, HairD, HairE, HairF_04/05, HairG, HairbandA/B` **no hay dump runtime de pesos en esta sesión** (bloqueo del diag). No se inventan números.

Qué falta para completarlo:
- Ejecutar un dump runtime (importador real de KomaEngine) que recorra `model.Meshes[*].SkinWeights` y acumule por `skeletonBoneIndex` para todos los huesos con nombre Hair/band.
- Registrar por mesh/material: influenced, sumW, avg/max/percentiles, dominant-vs-others, overlap con otros huesos hair y con no-hair.
- Calcular vértices únicos por cadena (union de vértices influidos por huesos de la cadena, sin doble conteo).

## 6. Estadísticas de vértices únicos afectados

- **HairF_01-03 (confirmado 08-173):** 538 / 913 / 699 influencias por hueso. Vértices únicos de la cadena: **no concluyente** (puede haber solape entre F_01/F_02/F_03; 08-173 no lo calculó).
- **Resto de cadenas:** no concluyente.

## 7. Resultados de deformación geométrica

### 7.1 Confirmado (08-173, HairF_01-03, cadena configurada)

Medición real (palette/local diffs; misma config que demo):
- `maxAbsDiff(lagVsPrimary)` local = 0.00908105 (6 frames)
- `maxAbsDiff(midVsPrimary)` local = 0.0780186 (26 frames)
- `maxAbsDiff(settledVsRefPrimary)` local = 0.0544188 (settle)
- `maxAbsDiff(disabledVsPrimary)` = 0
- `paletteDiff(ref, primaryNoSecondary)` HairF_01 = 101.41 (primario mueve mucho la cadena)
- `paletteDiff(ref, lagWithSecondary)` HairF_01 = 101.443
- `paletteDiff(disabledWithSecondary, primaryNoSecondary)` = 0

**Interpretación confirmada:** la cadena se deforma (palette cambia) pero la delta secundaria es pequeña respecto al primario.

### 7.2 No realizado (todas las cadenas, 10°/20°/35°)

No se pudo medir desplazamiento medio/máx/p50/p90/p95 por vértice para cada cadena debido al bloqueo del diag runtime. La medición pedida por prompt (rotación controlada por hueso/cadena, con ejes locales reales, usando fórmula real de skinning) queda **pendiente**.

## 8. Clasificación de cobertura

| Cadena | Cobertura geométrica | Magnitud deformación | Continuidad cadena | Relación con cabeza | Potencial Secondary Motion | Clasificación |
|---|---|---|---|---|---|---|
| HairF_01-03 | Baja-media (538-913 vértices; fracción pequeña del modelo) — **parcialmente confirmado** | Delta secundaria pequeña; primario grande — **confirmado** | Confirmada (01->02->03) | Bajo cabeza/neck (confirmado) | Ya integrada; efecto visual limitado | **Baja/Media (efecto actual bajo)** |
| HairF_04-05 | No concluyente | No concluyente | Inferido por naming (continuación de F) | Inferido | Candidato de extensión natural de F | **No concluyente** |
| HairA | No concluyente | No concluyente | 1 hueso (nombre) | No concluyente | Riesgo: cadena muy corta | **No concluyente** |
| HairB_01-04 | No concluyente | No concluyente | Inferido (4 huesos) | No concluyente | Candidato potencial (cadena larga) | **No concluyente** |
| HairB_String_* / A/B | No concluyente | No concluyente | Inferido | No concluyente | Posible accesorio/string; riesgo de doble influencia con HairB | **No concluyente** |
| HairC_01-03 | No concluyente | No concluyente | Inferido | No concluyente | Candidato potencial | **No concluyente** |
| HairD_01-03 | No concluyente | No concluyente | Inferido | No concluyente | Candidato potencial | **No concluyente** |
| HairE_01-03 | No concluyente | No concluyente | Inferido | No concluyente | Candidato potencial | **No concluyente** |
| HairG_01-03 | No concluyente | No concluyente | Inferido | No concluyente | Candidato potencial | **No concluyente** |
| HairbandA/B | No concluyente | No concluyente | Inferido (2 huesos) | Accesorio (inferido) | Puede requerir rigidez alta / otro grupo | **No concluyente** |
| HairShadow (mesh) | Sombra, no pelo deformable principal | n/a | n/a | sigue cabeza | No candidato | **Sin influencia útil (como cadena dinámica)** |

## 9. Candidatas para Secondary Motion (futuro, NO implementar)

**Confirmado útil ya:** HairF_01-03 (integrada; base de evidencia).

**Candidatas a evaluar con datos runtime (prioridad por tamaño de cadena/nombre):**
1. `HairF_04-05` (extensión natural de cadena ya probada; menor riesgo de conflicto). 
2. `HairB_01..04` (cadena larga, probablemente volumen trasero/lateral) + evaluar strings por separado.
3. `HairC/D/E/G_01..03` (cadenas medias).
4. `HairA` (solo 1 hueso: bajo valor como cadena).
5. `HairbandA/B` (accesorio rígido/semi-rígido; tratar con parámetros distintos o excluir).

Para cada candidata se necesita antes: ruta completa real, parent/child real, vertices únicos influidos, mesh/material afectado, desplazamiento bajo 10/20/35°, y verificación de no solape con otra cadena dinámica.

## 10. Conflictos y riesgos de doble aplicación

- **Confirmado (riesgo estructural):** las cadenas `HairB_*` y `HairB_String*` comparten prefijo/jerarquía probable; riesgo de anidamiento/solape. No asignar la misma cadena a dos grupos dinámicos.
- **Confirmado (riesgo):** extender HairF a 01-05 sin revisar si 04/05 dependen de 03 ya es seguro solo si se mantiene una única cadena root->tip (sin ramas duplicadas).
- **No concluyente:** solape real de vértices entre cadenas (requiere dump runtime).
- **Regla recomendada:** un hueso solo puede pertenecer a una cadena dinámica activa; validar con `ValidateSecondaryMotionGroupNoOverlaps`/validadores existentes.

## 11. Limitaciones

- No se obtuvo dump runtime nuevo de pesos/desplazamiento por cadena (crash del diag temporal en `ModelImporter::Load`; se limpió todo). Este es el bloqueo principal.
- Stats de HairF_01-03 provienen de 08-173 (real), pero sin desglose por mesh/material ni percentiles por vértice.
- Parenting detallado confirmado solo para HairF_01-03 (08-173); resto inferido por naming.
- No se midió deformación geométrica 10°/20°/35° por cadena.
- No se determinó visualmente (imagen) qué región del pelo corresponde a cada cadena.
- No se modificó código/asset.

## 12. Recomendación para futura tarea de implementación (no ejecutar ahora)

1. **Desbloquear el dump runtime**: resolver por qué un exe diagnóstico mínimo crashea en `ModelImporter::Load` en este contexto (mismo modelo carga en tests). Una vez resuelto, extraer tabla completa por hueso/mesh (pesos, vertices únicos, dominancia, solape).
2. **Medir desplazamiento real** por cadena (10/20/35°, ejes locales reales, fórmula `BuildSkinningData`/CPU skinning) y clasificar cobertura con datos.
3. **Ampliar cobertura por etapas** (solo después de datos):
   - Etapa A: extender `HairF` a `01..05` (misma cadena, bajo riesgo).
   - Etapa B: añadir 1-2 cadenas de mayor cobertura geométrica confirmada (probablemente HairB/HairC/D/E/G según datos).
   - Etapa C: evaluar bands/strings con parámetros conservadores.
4. **Mantener** solver/shader/skinning/inverse binds/FBX sin cambios; solo configurar grupos en perfil + validación visual humana.
5. **No** asignar un hueso a dos cadenas dinámicas.

## 13. Integridad y limpieza

- `Assets/Models/Yanagi/Yanagi.fbx`: no modificado.
- `Engine/Core/Application.cpp`: no modificado (demo 08-173B intacta).
- Solver/SecondaryMotionGroup/SkeletonProfile/weights/inverse binds/shaders/renderer: no modificados.
- Diagnóstico temporal creado durante la sesión: eliminado. Cambio temporal de CMake: restaurado.
- No commits. No archivos dirty preexistentes tocados.

## 14. Respuestas directas (criterio de aceptación)

1. **¿Qué cadenas controlan realmente el cabello visible?** No concluyente de forma completa. Confirmado: HairF_01-03 controla un subconjunto real (538/913/699 influencias). Las otras cadenas existen en el asset pero su influencia runtime no fue dumpeada en esta sesión.
2. **¿Qué meshes contienen esa geometría?** Confirmado: no hay mesh "Hair" salvo `Yanagi_HairShadow` (mesh 6). El pelo visible probable está en meshes Body_*; asignación exacta por cadena: no concluyente.
3. **¿Cuántos vértices únicos afecta cada cadena?** HairF_01-03: 538/913/699 por hueso (solape no calculado). Resto: no concluyente.
4. **¿Qué desplazamiento produce cada cadena?** HairF_01-03: delta local/palette pequeño pero real (08-173). Resto y medición 10/20/35°: no concluyente.
5. **¿Qué cadenas ofrecen mayor cobertura y deformación útil?** No concluyente por falta de dump runtime; candidatas por estructura: HairB (4) y C/D/E/G/F (3-5).
6. **¿Qué cadenas son candidatas para Secondary Motion?** Extensión segura primero: HairF_04-05. Luego HairB/C/D/E/G según datos runtime.
7. **¿Qué combinaciones producirían conflictos o doble aplicación?** HairB + HairB_String* (posible anidamiento/solape) y cualquier reasignación duplicada de un mismo hueso.

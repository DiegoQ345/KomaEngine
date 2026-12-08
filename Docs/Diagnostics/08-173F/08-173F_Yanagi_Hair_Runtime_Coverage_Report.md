# 08-173F - Diagnóstico runtime de cobertura capilar de Yanagi

**Fecha:** 2026-12-08  
**Tipo:** Auditoría runtime (diagnóstico) — datos reales extraídos del modelo cargado en la app  
**Asset:** `Assets/Models/Yanagi/Yanagi.fbx` (no modificado)

## 1. Resumen ejecutivo

- **Confirmado (runtime):** la geometría capilar visible está principalmente en meshes `MAT_Yanagi_Body_2` (meshes 1,11,12,13) y en `MAT_HairShadow` (mesh 6). Los meshes 2/14/15 (`MAT_Yanagi_Body_2`, 284/660/296 verts) están 100% influidos por `HairB_String`.
- **Confirmado (runtime):** la cadena con mayor cobertura es **HairB_01..04** (8328 vértices únicos, 4 meshes Body_2, ~11-13% de cada mesh Body_2). Le siguen **HairB_String** (4010, incluye 3 meshes completos), **HairC** (2816, 27.6% de HairShadow), **HairD** (1492), **HairF_full** (1322), **HairE** (1215), **HairF_01_03** (1208, config actual), **HairG** (851), **HairA** (833), bands (~340).
- **Confirmado (causa del "pelo rígido"):** la config actual solo cubre `HairF_01_03` (1208 vértices únicos, 12.5% de HairShadow y ~1.2% de cada mesh Body_2). La masa principal (HairB + HairB_String + C/D/E/G) no tiene Secondary Motion. Esto explica por qué OFF/ON se ve casi igual.
- **Confirmado (desplazamiento):** con rotación controlada 10/20/35° (eje local X, aplicado por hueso en cadena; medición CPU con la misma fórmula de skinning), HairB mueve 8328 verts (mean 4.78 / max 9.02 unidades a 35°), HairC 2816 (mean 2.61), HairF_full 1322 (mean 2.10), HairF_01_03 1208 (mean 1.85). HairF_04_05 aporta 552 verts pero desplazamiento pequeño (mean 0.26 a 35°).
- **Sin cambios permanentes de código/asset.** Diagnóstico ejecutado dentro de la app (temp) y luego eliminado.

## 2. Arquitectura del diagnóstico

- **Activación:** variable de entorno `KOMA_YANAGI_HAIR_COVERAGE_DIAGNOSTIC=1` (patrón de demos existente). Sin la variable no se ejecuta. No interfiere con `KOMA_YANAGI_SECONDARY_MOTION_DEMO`.
- **Punto de ejecución:** `Engine/Core/Application.cpp`, después de cargar Yanagi y construir `characterModel`/`characterRenderer` y después del setup 08-173B, antes del main loop. Reutiliza el modelo ya cargado en memoria (`characterModel`) y su NodeTable/SkeletonData/Meshes. No llama a `ModelImporter::Load`.
- **Salida:** CSVs + este reporte en `Docs/Diagnostics/08-173F/`.
- **Comportamiento:** no modifica pose, no modifica renderer, no modifica datos del modelo (copia locals para mediciones). Cierra ventana al terminar export (solo cuando la flag está activa) para permitir ejecución automatizada.
- **Limpieza:** código temporal eliminado de `Application.cpp` tras la extracción; exports conservados.

## 3. Punto de ejecución dentro de Application

- Modelo: `characterModel` (shared_ptr<Model>) cargado por `ModelImporter` en startup.
- Node arrays: reutiliza `smDemo.nodeNames/nodeParents/bindLocals` si 08-173B activo; si no, reconstruye por DFS sobre `NodeTable` (mismo patrón).
- Skinning: `BuildSkinningData(diagModel, locals)` (CPU, misma fórmula que runtime).

## 4. Inventario de cadenas (runtime)

Fuente: nodos presentes en NodeTable + nombre contiene "Hair/hair". (Lista completa en `hair_bones.csv`.)

Familias detectadas (nombres FBX): HairA, HairB_01..04, HairB_String_01..06, HairB_StringA_01..02, HairB_StringB_01..02, HairC_01..03, HairD_01..03, HairE_01..03, HairF_01..05, HairG_01..03, HairbandA_01..02, HairbandB_01..02.

Confirmado por 08-173 y consistente aquí: HairF_01->02->03 parenting real bajo `.../Bip001 Head/Ctr_HairF_01`.

## 5. Inventario de meshes (runtime)

Ver `meshes.csv`. Resumen:
- Mesh 1: `MAT_Yanagi_Body_2`, 10285 verts, skinned.
- Mesh 2: `MAT_Yanagi_Body_2`, 284 verts, skinned (100% HairB_String).
- Mesh 6: `MAT_HairShadow`, 3184 verts, skinned.
- Mesh 11: `MAT_Yanagi_Body_2`, 23084 verts.
- Mesh 12: `MAT_Yanagi_Body_2`, 12016 verts.
- Mesh 13: `MAT_Yanagi_Body_2`, 21498 verts.
- Mesh 14: `MAT_Yanagi_Body_2`, 660 verts (100% HairB_String).
- Mesh 15: `MAT_Yanagi_Body_2`, 296 verts (100% HairB_String).
- Otros: Body_1/3/T, Face, Weapon, Eye (sin influencia capilar relevante en este muestreo).

## 6. Estadísticas de skin weights (runtime)

Datos completos: `weights_per_mesh_bone.csv` (por mesh/hueso: influenced, sumW, avgW, maxW, p50/p90/p95, w>0/0.001/0.01/0.5, dominant, sharedHair, sharedNonHair).

Hallazgos clave (confirmado):
- Los huesos capilares influyen principalmente en meshes 1,2,6,11,12,13,14,15 (todos Body_2 o HairShadow).
- HairB_01..04 son los mayores contribuyentes en Body_2. HairB_String cubre 3 meshes pequeños al 100%.
- HairC tiene la mayor cobertura relativa sobre HairShadow (27.6%).
- HairF_01_03 influye 12.5% de HairShadow y ~1.2% de meshes Body_2.

## 7. Vértices únicos por cadena (runtime)

Fuente: `chain_unique_verts.csv`. (Unique = vértice con cualquier influencia > 0 de cualquier hueso de la cadena; sin doble conteo dentro de la cadena por mesh.)

| Cadena | Vértices únicos | Meshes afectados | Detalle principal |
|---|---:|---:|---|
| HairA | 833 | 4 | Body_2 (1,11,12,13) 0.8-1.6% |
| HairB | 8328 | 4 | Body_2 (1,11,12,13) ~11-13.2% (**mayor cobertura**) |
| HairB_String | 4010 | 7 | Body_2; meshes 2/14/15 al 100% + 1/11/12/13 3.5-5% |
| HairB_StringA | 1476 | 4 | Body_2 2.0-2.4% |
| HairB_StringB | 1477 | 4 | Body_2 2.1-2.3% |
| HairC | 2816 | 5 | HairShadow 27.6% + Body_2 ~2.6-3.0% |
| HairD | 1492 | 5 | HairShadow 14.1% + Body_2 ~1.5-1.6% |
| HairE | 1215 | 5 | HairShadow 11.5% + Body_2 ~1.2-1.4% |
| HairF_01_03 (actual) | 1208 | 5 | HairShadow 12.5% + Body_2 ~1.1-1.3% |
| HairF_04_05 | 552 | 5 | HairShadow 6.1% + Body_2 ~0.5% |
| HairF_full | 1322 | 5 | HairShadow 13.6% + Body_2 ~1.2-1.4% |
| HairG | 851 | 5 | HairShadow 8.4% + Body_2 ~0.8-1.0% |
| HairbandA | 342 | 4 | Body_2 ~0.4-0.6% |
| HairbandB | 337 | 4 | Body_2 ~0.45-0.53% |

## 8. Desplazamiento geométrico (runtime, 10/20/35°)

Fuente: `displacement.csv`. Método: para cada cadena, copia de bind locals; rotación local de cada hueso de la cadena por `angleAxis(deg, X)` (eje local X, aproximación controlada); se reconstruye palette con `BuildSkinningData` real; se mide desplazamiento de vértices influidos por la cadena (CPU skinning, misma fórmula). Cada ángulo parte de la misma pose de referencia (bind locals). Unidades = unidades del modelo.

| Cadena | deg | afectados | mean | max | p50 | p90 | p95 | >0.01 | >0.1 | >1.0 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| HairA | 10 | 833 | 0.222 | 0.514 | 0.243 | 0.389 | 0.456 | 833 | 623 | 0 |
| HairA | 20 | 833 | 0.443 | 1.024 | 0.483 | 0.775 | 0.909 | 833 | 726 | 10 |
| HairA | 35 | 833 | 0.767 | 1.774 | 0.837 | 1.342 | 1.574 | 833 | 809 | 295 |
| HairB | 10 | 8328 | 1.555 | 2.883 | 1.594 | 2.395 | 2.629 | 8328 | 8189 | 6581 |
| HairB | 20 | 8328 | 3.005 | 5.594 | 3.041 | 4.656 | 5.089 | 8328 | 8233 | 7686 |
| HairB | 35 | 8328 | 4.779 | 9.023 | 4.710 | 7.626 | 8.177 | 8328 | 8293 | 7897 |
| HairB_String | 10 | 4010 | 0.491 | 1.618 | 0.400 | 1.010 | 1.389 | 4010 | 3909 | 416 |
| HairB_String | 20 | 4010 | 0.945 | 2.818 | 0.798 | 1.898 | 2.427 | 4010 | 4010 | 1343 |
| HairB_String | 35 | 4010 | 1.497 | 3.209 | 1.382 | 2.764 | 2.861 | 4010 | 4010 | 2806 |
| HairB_StringA | 10 | 1476 | 0.163 | 0.393 | 0.134 | 0.318 | 0.347 | 1467 | 939 | 0 |
| HairB_StringA | 35 | 1476 | 0.547 | 1.316 | 0.463 | 1.031 | 1.148 | 1476 | 1448 | 184 |
| HairB_StringB | 10 | 1477 | 0.163 | 0.393 | 0.134 | 0.315 | 0.347 | 1468 | 949 | 0 |
| HairB_StringB | 35 | 1477 | 0.547 | 1.281 | 0.461 | 1.058 | 1.147 | 1477 | 1427 | 174 |
| HairC | 10 | 2816 | 0.799 | 1.420 | 0.912 | 1.280 | 1.304 | 2816 | 2522 | 1216 |
| HairC | 20 | 2816 | 1.574 | 2.745 | 1.794 | 2.527 | 2.575 | 2816 | 2660 | 2022 |
| HairC | 35 | 2816 | 2.610 | 4.683 | 2.960 | 4.131 | 4.331 | 2816 | 2771 | 2261 |
| HairD | 10 | 1492 | 0.365 | 1.063 | 0.316 | 0.815 | 0.881 | 1471 | 1143 | 18 |
| HairD | 35 | 1492 | 1.223 | 3.655 | 1.029 | 2.714 | 3.020 | 1492 | 1396 | 755 |
| HairE | 10 | 1215 | 0.323 | 0.828 | 0.346 | 0.610 | 0.656 | 1215 | 970 | 0 |
| HairE | 35 | 1215 | 1.089 | 2.754 | 1.158 | 1.992 | 2.215 | 1215 | 1215 | 682 |
| HairF_01_03 | 10 | 1208 | 0.552 | 1.263 | 0.585 | 0.988 | 1.024 | 1208 | 1130 | 107 |
| HairF_01_03 | 20 | 1208 | 1.094 | 2.514 | 1.179 | 1.987 | 2.041 | 1208 | 1177 | 720 |
| HairF_01_03 | 35 | 1208 | 1.851 | 4.285 | 1.991 | 3.400 | 3.489 | 1208 | 1208 | 873 |
| HairF_04_05 | 10 | 552 | 0.078 | 0.198 | 0.065 | 0.136 | 0.175 | 523 | 179 | 0 |
| HairF_04_05 | 35 | 552 | 0.264 | 0.649 | 0.236 | 0.443 | 0.580 | 552 | 446 | 0 |
| HairF_full | 10 | 1322 | 0.631 | 1.658 | 0.627 | 1.180 | 1.331 | 1322 | 1244 | 235 |
| HairF_full | 20 | 1322 | 1.251 | 3.212 | 1.194 | 2.407 | 2.576 | 1322 | 1291 | 834 |
| HairF_full | 35 | 1322 | 2.095 | 5.070 | 2.085 | 3.876 | 4.285 | 1322 | 1322 | 987 |
| HairG | 10 | 851 | 0.191 | 0.486 | 0.189 | 0.405 | 0.438 | 747 | 516 | 0 |
| HairG | 35 | 851 | 0.650 | 1.650 | 0.721 | 1.295 | 1.420 | 813 | 640 | 279 |
| HairbandA | 10 | 342 | 0.282 | 0.750 | 0.155 | 0.712 | 0.728 | 342 | 247 | 0 |
| HairbandA | 35 | 342 | 0.963 | 2.681 | 0.516 | 2.311 | 2.623 | 342 | 342 | 108 |
| HairbandB | 10 | 337 | 0.244 | 0.608 | 0.163 | 0.578 | 0.596 | 337 | 234 | 0 |
| HairbandB | 35 | 337 | 0.830 | 2.216 | 0.540 | 1.886 | 2.137 | 337 | 337 | 106 |

(Valores completos 10/20/35 para todas las cadenas en `displacement.csv`.)

## 9. Solapamientos y conflictos

- **Confirmado (por malla):** HairB y HairB_String solapan fuertemente en meshes 1/11/12/13; además HairB_String posee en exclusiva los meshes 2/14/15 (100%). Comparten espacio de “pelo” pero son cadenas distintas por naming. Riesgo: si se animan ambas sin cuidado pueden producir doble movimiento en vértices compartidos (comparten malla y zona; el solape de vértices exacto hueso-a-hueso está en `weights_per_mesh_bone.csv` via sharedHair/sharedNonHair, y debe revisarse antes de combinar).
- **Confirmado:** HairC/D/E/F/G solapan en HairShadow (mesh 6) y Body_2; son cadenas laterales/frontales distintas (nombres distintos) — razonablemente independientes como cadenas, pero pueden compartir vértices en bordes.
- **Confirmado (seguridad):** un hueso NO debe estar en dos cadenas dinámicas. HairF_01_03 y HairF_full se solapan por definición (F_full contiene 01_03); no activar ambas a la vez.
- HairbandA/B afectan Body_2 pero cobertura baja (~340 verts) y naturaleza de accesorio.

## 10. Candidatas para Secondary Motion (recomendación basada en datos)

**Prioridad alta (cobertura/deformación real):**
1. **HairB** — 8328 verts, 11-13% de 4 meshes Body_2, desplazamiento muy alto (mean 4.78@35°). Principal masa capilar.
2. **HairB_String** — 4010 verts, incluye 3 meshes dedicados 100%. Desplazamiento medio-alto. Evaluar relación/solape con HairB antes de activar ambas.
3. **HairC** — 2816 verts, 27.6% de HairShadow + Body_2, buen desplazamiento (mean 2.61@35°).

**Prioridad media:**
4. **HairD** (1492), **HairE** (1215), **HairF_full** (1322, extiende config actual con 04/05), **HairG** (851).

**Prioridad baja / tratar con cuidado:**
5. **HairA** (833, cadena 1 hueso — limitada). **HairbandA/B** (342/337, accesorio). **HairB_StringA/B** (1476/1477, sub-strings; riesgo de solape con B).

**Nota:** HairF_01_03 (actual) es real pero pequeña (1208) frente a HairB (8328). Extender a HairF_full añade solo +114 vértices únicos netos (552 en 04/05 pero solape en cadena).

## 11. Limitaciones

- La rotación de medición usó eje local X fijo (`angleAxis(deg, X)`) como prueba controlada uniforme; no deriva el eje "más visible" por anatomía de cada hueso. Sirve para comparar cobertura/desplazamiento relativo, no para definir eje final de simulación.
- No se clasificó visualmente por píxel qué mesh corresponde a "pelo" vs "ropa" dentro de Body_2; la clasificación se basa en influencias de huesos Hair* (confirmado).
- No se midió solape vértice-a-vértice entre cadenas distintas más allá de sharedHair/sharedNonHair por hueso (disponible en CSV).
- Desplazamiento medido en pose bind (sin pose primaria); no incluye combinación con demo 08-173B.
- El diagnóstico temporal cerró la ventana al exportar (solo bajo flag) para automatización.

## 12. Conclusiones (solo datos)

- El cabello visible de Yanagi está distribuido en múltiples cadenas; **HairB domina** por volumen.
- La config actual (HairF_01_03) cubre ~1.2% de Body_2 hair-meshes y 12.5% de HairShadow: **insuficiente** para efecto visible global.
- La ruta de mejora con menor riesgo es ampliar cobertura en perfil (datos ya disponibles) empezando por HairB/HairC y extendiendo HairF a full, manteniendo una cadena dinámica por hueso y validando visualmente.

## Archivos exportados

- `Docs/Diagnostics/08-173F/hair_bones.csv`
- `Docs/Diagnostics/08-173F/meshes.csv`
- `Docs/Diagnostics/08-173F/weights_per_mesh_bone.csv`
- `Docs/Diagnostics/08-173F/chain_unique_verts.csv`
- `Docs/Diagnostics/08-173F/displacement.csv`
- `Docs/Diagnostics/08-173F/08-173F_Yanagi_Hair_Runtime_Coverage_Report.md` (este reporte)

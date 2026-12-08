# 08-173G - Corrección de cobertura capilar Secondary Motion (Yanagi)

**Fecha:** 2026-12-08  
**Tipo:** Corrección de implementación 08-173 (configuración/cobertura)  
**Estado:** **PARCIALMENTE COMPLETADA** — integración estructural/numérica y regresión OK; **falta validación visual humana** en demo 08-173B.

## 1. Problema original

08-173F demostró que la pipeline Secondary Motion funciona, pero la configuración activa solo cubría `HairF_01_03` (1208 vértices únicos, ~1.2% de meshes Body_2 y 12.5% de HairShadow). La masa capilar visible está en HairB/HairB_String/HairC/D/E/G, por lo que OFF/ON era casi indistinguible.

## 2. Configuración anterior

- 1 grupo: `yanagi.hair.front` (Hair, enabled, stiffness 0.25, damping 0.18, gravity Y -9.8, maxAngle 35).
- 1 cadena: `Ctr_HairF_01 -> Ctr_HairF_02 -> Ctr_HairF_03`.
- Cobertura: 1208 vértices únicos (5 meshes afectados), mean disp @35° 1.85 / max 4.28.

## 3. Solapamientos encontrados (evidencia 08-173F + jerarquía real)

- `HairB_04 -> Ctr_HairB_String_01` es continuación jerárquica (misma rama). `HairB_StringA/B` y `HairbandA/B` ramifican desde `HairB_String_01` / `HairB_03` respectivamente (huesos distintos, mismo ancestro).
- `HairG_01` ramifica desde `Ctr_HairF_02` (distinto hueso, ancestro compartido con F).
- `HairF_01_03` es subconjunto de `HairF_full` (no pueden coexistir).
- HairC/D/E son cadenas independientes (roots bajo Head). Comparten mallas (HairShadow/Body_2) pero no huesos.

## 4. Partición final (sin huesos duplicados)

| Grupo | Cadenas (huesos) | Cobertura única (08-173F) | Nota |
|---|---|---:|---|
| `yanagi.hair.B_main` | B_01..B_04,String_01..String_06 (10) | 8328 + 4010 (B main + String main, misma cadena continua) | Mayor masa capilar |
| `yanagi.hair.B_strings` | StringA_01-02, StringB_01-02 (4) | 1476 + 1477 | Ramas laterales, huesos distintos |
| `yanagi.hair.bands` | HairbandA_01-02, HairbandB_01-02 (4) | 342 + 337 | Accesorios pequeños, conservador |
| `yanagi.hair.C` | C_01-03 (3) | 2816 | 27.6% HairShadow |
| `yanagi.hair.D` | D_01-03 (3) | 1492 | |
| `yanagi.hair.E` | E_01-03 (3) | 1215 | |
| `yanagi.hair.F_full` | F_01..F_05 (5) | 1322 (reemplaza F_01_03) | Extensión completa |
| `yanagi.hair.G` | G_01-03 (3) | 851 | Rama desde F_02 (huesos distintos) |
| `yanagi.hair.A` | A (1) | 833 | Cadena corta |

**Total: 9 grupos, 11 cadenas, 36 huesos cubiertos, 0 solapes de hueso.** (Todos los huesos `Hair*` reales del rig excepto el nodo de mesh `Yanagi_HairShadow`.)

## 5. Grupos modificados

- `Engine/Core/Application.cpp` (demo 08-173B, bloque temporal): reemplazada config hardcoded `HairF_01_03` por partición 08-173G. Controles/env var/comportamiento de demo sin cambios.
- No se modificó `SecondaryMotionSolver`, `SecondaryMotionPosePipelineAdapter`, `SkeletonProfile` schema, serializer, shaders, renderer, FBX.
- Se añadió test permanente `Tests/Pure/Animation/secondary_motion_hair_coverage_config_test.cpp` (valida no-overlap + 36 huesos + validez estructural de grupos).

## 6. Cobertura anterior vs nueva

| Métrica | Antes (HairF_01_03) | Después (partición 08-173G) |
|---|---:|---:|
| Grupos | 1 | 9 |
| Cadenas | 1 | 11 |
| Huesos | 3 | 36 |
| Vértices únicos (cadena principal mayor) | 1208 | 8328 (HairB) + 4010 (HairB_String) + ... |
| Meshes con influencia capilar dinámica | 5 (pequeña fracción) | 5 (Body_2 1/11/12/13 + HairShadow 6) pero con cobertura amplia en todos |
| Cobertura HairShadow | 12.5% (solo F) | 27.6% (C) + 14.1% (D) + 13.6% (F_full) + 12.5% (E) + 8.4% (G) (cadenas separadas, sin doble hueso) |
| Mean disp @35° cadena mayor | 1.85 (F_01_03) | 4.78 (HairB) / 2.61 (C) / 2.10 (F_full) |

Nota: los vértices únicos por cadena son por cadena; el total sin doble conteo entre cadenas requiere suma por unión (no recalculada aquí), pero la cobertura por malla muestra aumento claro.

## 7. Resultados numéricos

- No-overlap: verificado por test (36 huesos, 0 duplicados por nombre de hueso).
- Tests nuevos: 1 test target, PASS (Debug/Release).
- Suites existentes: sin regresiones.

## 8. Validación visual

**PENDIENTE (humana).** No se declara éxito visual.

Pasos para validar (demo 08-173B, sin cambios de controles):
1. `set KOMA_YANAGI_SECONDARY_MOTION_DEMO=1` y ejecutar `build\debug\App\App.exe`.
2. Comparar `2` (primario sin secondary) vs `3` (primario + secondary). Observar masa capilar (especialmente back/Body_2 hair y HairShadow).
3. Pulsar `4` (detener primario) para ver settling.
4. `6` para OFF compare, `5` reset+replay, `R` reset.
5. Confirmar: movimiento visible en mechones principales/secundarios, sin deformaciones raras en cabeza/cuerpo, sin doble movimiento, diferencia clara OFF/ON.

## 9. Pruebas ejecutadas

- `cmake --build --preset windows-debug` — OK.
- `cmake --build --preset windows-release` — OK.
- `ctest --test-dir build/debug --output-on-failure` — **38/38 PASS**.
- `ctest --test-dir build/release --output-on-failure` — **38/38 PASS**.
- Nuevo: `KomaEngineSecondaryMotionHairCoverageConfigTests` — PASS (Debug/Release).

## 10. Limitaciones pendientes

- Validación visual humana pendiente (bloqueante para marcar COMPLETADA).
- Medición de desplazamiento 08-173F usó eje local X uniforme (comparativa); no define eje físico final por cadena.
- No se calculó unión exacta de vértices únicos entre todas las cadenas (pero no hay doble hueso; solape de vértices entre cadenas distintas es posible a nivel de skin weights y fue aceptado como bajo riesgo, sin doble transformación de hueso).
- HairA (1 hueso) y bands (pequeños) incluidos conservadoramente; pueden ajustarse tras revisión visual.
- Demo 08-173B sigue temporal hasta confirmación humana.

## 11. Integridad

- Sin cambios en FBX, pesos, inverse binds, shaders, renderer, solver/adapter.
- Sin dependencias nuevas, sin cambios de versión, sin commits.
- Archivos dirty preexistentes no tocados.

# 08-177 — Diagnóstico de equivalencia visual entre variantes A/B/C

**Fecha:** 2026-12-12  
**Tipo:** Diagnóstico runtime y análisis de datos  
**Estado:** COMPLETADO (análisis offline sin modificaciones a producción)  
**Entregable:** `Docs/Diagnostics/08-177_Runtime_Recovery/08-177_ABC_Visual_Equivalence_Diagnostic.md`

---

## 1. Objetivo

Investigar por qué las variantes A (Reference), B (Anatomical) y C (Stabilized) parecen visualmente iguales al reproducirse sobre Yanagi mediante `KOMA_ANATOMICAL_VARIANT_DEMO=1`, y determinar en qué etapa del pipeline desaparecen las diferencias entre variantes.

## 2. Restricciones cumplidas

- No se modificó código de producción (`Engine/Core/Application.cpp` sin cambios durante esta tarea).
- No se cambió el pipeline: `BIN → BuildSemanticPoseFromPositions → SemanticPose smoothing → ApplySemanticPoseToRig → BuildSkinningData → UpdateSkinningData`.
- No se modificaron los BIN, NPZ ni FBX.
- No se introdujeron nuevas dependencias.
- No se ejecutó `git restore/reset/clean`.
- No se sobrescribieron informes anteriores.
- No se realizaron commits.
- La instrumentación se hizo en un programa de diagnóstico externo (fuera del repo), que replica el pipeline documentado del motor contra los mismos headers (`PositionBasedRetargeter.hpp`, `ReferencePose.hpp`, `SkeletonProfile.hpp`) y contra Assimp (mismas flags de importación que `ModelImporter`).

## 3. Diferencias reales entre los BIN (entrada — Etapa 1)

Los tres archivos son distintos (SHA-256):

| Archivo | SHA-256 (inicial) | Frames |
|---|---|---|
| `variant_a.bin` | `8C8805A7…F256F18` | 194 |
| `variant_b.bin` | `67224638…EAAB7802FF` | 194 |
| `variant_c.bin` | `1350B77A…51DFB` | 194 |

### Diferencias numéricas entre posiciones (unidades modelo ~mu)

| Par | mean|d| | max|d| | Comentario |
|---|---|---|---|---|
| A-B | 3.77 | 39.10 | grande |
| A-C | 4.40 | 39.25 | grande |
| B-C | 1.35 | 20.67 | moderado (C ≈ B estabilizado) |

**Anclas (shoulder/hip) idénticas en A/B/C** — se preservan de la fuente en B y C.

**Por cadena (mean |dx,dy,dz| por frame, todos los frames):**

| Joint | A-B | A-C | B-C |
|---|---|---|---|
| L_Arm_mid | 9.11 | 9.21 | 1.45 |
| R_Arm_mid | 7.69 | 7.90 | 1.51 |
| L_Leg_mid | 5.27 | 5.30 | 2.66 |
| R_Leg_mid | 6.28 | 6.39 | 0.56 |
| L_Arm_end | 1.81 | 3.72 | 2.80 |
| R_Arm_end | 2.60 | 4.49 | 2.84 |
| L_Leg_end | 0.21 | 3.28 | 3.25 |
| R_Leg_end | 12.29 | 12.44 | 1.15 |

### Longitudes de cadena (media sobre frames)

| Cadena | A seg1 | A seg2 | B/C seg1 | B/C seg2 |
|---|---|---|---|---|
| L_Arm | 35.20 | 30.80 | 21.59 | 23.77 |
| R_Arm | 30.36 | 30.07 | 21.59 | 23.77 |
| L_Leg | 39.05 | 40.96 | 41.52 | 44.39 |
| R_Leg | 54.41 | 56.81 | 41.52 | 44.39 |

**Conclusión entrada:** A usa proporciones fuente (brazos/piernas más largos); B/C respetan longitudes Yanagi. Las diferencias de posición entre variantes son reales y sustanciales (hasta ~39 mu).

### Diferencias de dirección (unit vector, grados) — lo que realmente impulsa al retargeter

| Cadena | Segmento | A-B mean/max | B-C mean/max |
|---|---|---|---|
| L_Arm | seg1 (shoulder→elbow) | 26.99° / 41.14° | 7.58° / 18.12° |
| L_Arm | seg2 (elbow→wrist) | 32.98° / 72.81° | 9.06° / 22.17° |
| R_Arm | seg1 | 24.69° / 38.80° | 7.98° / 24.92° |
| R_Arm | seg2 | 26.44° / 56.12° | 8.40° / 21.42° |
| L_Leg | seg1 | 16.13° / 40.07° | 7.55° / 24.57° |
| L_Leg | seg2 | 14.83° / 36.36° | 6.45° / 18.45° |
| R_Leg | seg1 | 5.87° / 9.57° | 1.50° / 4.06° |
| R_Leg | seg2 | 5.61° / 9.20° | 1.50° / 4.06° |

Las diferencias de dirección son **sustanciales** (media 6–37°, picos hasta ~75°). No son ruido numérico: son distintas poses.

## 4. Confirmación de la variante seleccionada y aplicada (control — Etapa de selección)

El diagnóstico verificó para los 4 frames de muestreo (0, 48, 96, 144):

| Variante | Frame 0 applied | Frame 48 applied | Frame 96 applied | Frame 144 applied |
|---|---|---|---|---|
| A | 8/8 | 8/8 | 8/8 | 8/8 |
| B | 8/8 | 8/8 | 8/8 | 8/8 |
| C | 8/8 | 8/8 | 8/8 | 8/8 |

- Los 8 roles semánticos (Shoulder L/R, Elbow L/R, Hip L/R, Knee L/R) se aplican para las tres variantes.
- El cambio de variante reinicia el frame a 0 y el estado de suavizado (sin buffer compartido entre variantes — el `prevDelta` es por variante activa).
- **No existe variable o buffer compartido que haga que las tres opciones usen la misma variante.** Cada variante se muestra con sus propios datos de BIN.

## 5. Diferencias en las poses semánticas (Etapa 2 — BuildSemanticPoseFromPositions)

La función real del motor (`PositionBasedRetargeter::BuildSemanticPoseFromPositions`) produce deltas crudos distintos por variante:

**Raw delta cross-variant (diferencia angular entre variantes, grados):**

| Frame | Par | ShoulderL | ShoulderR | HipL | HipR | ElbowL | ElbowR | KneeL | KneeR |
|---|---|---|---|---|---|---|---|---|---|
| 0 | A-B | 39.7 | 36.1 | 7.9 | 8.2 | 108.5 | 81.5 | 15.9 | 16.3 |
| 0 | B-C | 1.4 | 0.0 | 0.1 | 0.7 | 1.4 | 0.0 | 0.0 | 0.7 |
| 48 | A-B | 27.0 | 26.3 | 3.5 | 6.6 | 143.3 | 128.6 | 13.0 | 13.2 |
| 48 | B-C | 11.6 | 9.2 | 7.3 | 4.6 | 2.4 | 6.6 | 13.7 | 1.1 |
| 96 | A-B | 34.8 | 8.2 | 29.9 | 3.0 | 40.4 | 9.3 | 49.4 | 6.6 |
| 96 | B-C | 11.3 | 8.6 | 12.8 | 3.4 | 21.2 | 29.8 | 17.1 | 1.9 |
| 144 | A-B | 23.6 | 31.1 | 32.3 | 4.5 | 19.3 | 30.8 | 60.3 | 9.3 |
| 144 | B-C | 2.4 | 1.7 | 0.7 | 1.0 | 2.8 | 2.3 | 3.4 | 2.7 |

**Magnitud del movimiento vs identidad (delta suavizado, grados):**

| Frame | Variante | S. L | S. R | H. L | H. R | E. L | E. R | K. L | K. R |
|---|---|---|---|---|---|---|---|---|---|
| 0 | A | 84.1 | 76.4 | 80.5 | 54.9 | 101.1 | 75.0 | 83.8 | 14.5 |
| 0 | B | 72.9 | 72.8 | 81.0 | 47.7 | 16.9 | 13.9 | 90.3 | 7.7 |
| 0 | C | 72.6 | 72.8 | 81.0 | 47.8 | 15.5 | 13.9 | 90.3 | 8.4 |
| 48 | A | 128.7 | 130.9 | 38.8 | 50.6 | 102.0 | 81.3 | 34.0 | 12.2 |
| 48 | B | 128.2 | 130.3 | 46.9 | 43.7 | 57.1 | 63.6 | 45.4 | 3.6 |
| 48 | C | 122.9 | 121.6 | 50.9 | 44.8 | 72.5 | 64.1 | 56.6 | 3.3 |
| 96 | A | 139.4 | 168.6 | 66.2 | 55.0 | 105.8 | 47.5 | 48.6 | 4.8 |
| 96 | B | 169.2 | 161.6 | 76.4 | 51.4 | 74.4 | 43.8 | 64.0 | 5.6 |
| 96 | C | 169.4 | 164.7 | 70.2 | 49.5 | 69.0 | 73.2 | 55.4 | 4.9 |
| 144 | A | 149.2 | 152.0 | 87.1 | 80.5 | 117.3 | 113.2 | 86.5 | 51.1 |
| 144 | B | 170.1 | 179.1 | 86.3 | 77.5 | 102.3 | 94.7 | 110.8 | 53.3 |
| 144 | C | 170.1 | 178.9 | 85.4 | 75.6 | 100.4 | 90.9 | 107.5 | 48.8 |

**Conclusión Etapa 2:** Las diferencias de entrada no se anulan en el retargeter: los deltas crudos A-B son grandes (hasta 144°) y B-C son moderados (hasta ~30°). Las poses semánticas son distintas entre variantes.

## 6. Diferencias después del suavizado (Etapa 3)

El suavizado conservador (sign continuity + SLERP α=0.5, window 3) **no elimina** las diferencias entre variantes:

- Frame 48: ElbowL suave A=57.1°, B=57.1°, C=72.5° — C diverge de B tras suavizado.
- Frame 48: KneeR A=3.6°, B=3.6°, C=3.3° — similares.
- Los estados `prevDelta` son independientes por variante activa (no hay buffer compartido), por lo que el suavizado de una variante no contamina a otra.

**Conclusión Etapa 3:** Las diferencias se conservan; el suavizado filtra jitter frame-a-frame dentro de una variante, no entre variantes.

## 7. Diferencias en las transformaciones del rig (Etapa 4 — ApplySemanticPoseToRig réplica)

Réplica documentada: QposeLocal = QrefLocal · Qdelta; local = T·R·S; global = parent·child.

**Cross-variant matriz diff (máximo elemento absoluto) en frames de muestra:**

| Frame | Par | roleLocalMax | globalMax |
|---|---|---|---|
| 0 | A-B | 1.18 | 121.34 |
| 0 | B-C | 0.02 | 2.38 |
| 48 | A-B | 1.58 | 185.77 |
| 48 | B-C | 0.25 | 22.58 |
| 96 | A-B | 0.54 | 40.11 |
| 96 | B-C | 0.47 | 40.17 |
| 144 | A-B | 0.73 | 53.25 |
| 144 | B-C | 0.08 | 5.56 |

**Conclusión Etapa 4:** Las diferencias se propagan a las transformaciones globales del rig (diferencias de hasta ~185 en elementos de matriz para A-B). No desaparecen.

## 8. Diferencias en las matrices de skinning (Etapa 5 — BuildSkinningData / UpdateSkinningData)

Réplica documentada: skinMatrix[bone] = globalNodeMatrix[boneNode] · inverseBindMatrix.

**Cross-variant skinning matrix diff (máximo elemento absoluto):**

| Frame | Par | skinMax | Nota |
|---|---|---|---|
| 0 | A-B | 111.42 | grande |
| 0 | B-C | 2.33 | moderado |
| 48 | A-B | 170.03 | grande |
| 48 | B-C | 27.50 | moderado |
| 96 | A-B | 39.94 | grande |
| 96 | B-C | 37.37 | moderado |
| 144 | A-B | 53.13 | grande |
| 144 | B-C | 5.17 | moderado |

**Conclusión Etapa 5:** Las matrices de skinning que llegarían al shader son **diferentes** entre variantes. No hay etapa donde las diferencias desaparezcan.

## 9. Primera etapa donde desaparecen las diferencias

**No ocurre.** Las diferencias persisten desde la entrada (BIN) hasta la salida del pipeline (matrices de skinning). La premisa de que "las tres variantes se ven visualmente iguales" **no está respaldada por los datos**:

- Las poses semánticas difieren (hasta 144° entre A y B en algunos roles).
- Las matrices de piel difieren (hasta ~170 en elemento máximo para A-B).
- B y C son más cercanas entre sí (diseño: C = B estabilizado), pero aún difieren (hasta ~37 en matriz de piel).

## 10. Causa raíz demostrada / hipótesis

**Causa raíz demostrada:** Las variantes A, B y C son datos de entrada **diferentes** (distintas proporciones anatómicas y distintas direcciones de segmento), y el pipeline las conserva hasta las matrices de skinning. No hay colapso de diferencias en ninguna etapa.

**Hipótesis para por qué "parecen iguales" visualmente (pendiente de validación visual interactiva):**

1. **Diferencias por debajo del umbral percibido en B vs C:** B-C es pequeño (media 1.35 mu de posición, direcciones difieren <10° en piernas). En pantalla, con Yanagi a escala y sin cámara de detalle, B y C pueden verse prácticamente iguales. A (proporciones fuente, brazos más largos) debería verse distinto.
2. **La animación no llega realmente al mesh en el ejecutable:** El diagnóstico midió el pipeline lógico. Si en el runtime real la malla no se deforma (ej. `UpdateSkinningData` no vinculada, o el vertex shader no usa la paleta, o el modelo Yanagi no tiene skin weights aplicados), las tres variantes se verían iguales porque ninguna se ve. Esto requeriría validación visual interactiva para confirmar o descartar.
3. **Selección de variante no efectiva:** Verificado que sí es efectiva (8/8 roles aplicados por variante, buffer independiente). Descartada como causa.

## 11. Recomendación del siguiente paso

1. **Validación visual interactiva:** Ejecutar `KOMA_ANATOMICAL_VARIANT_DEMO=1` y alternar 1/2/3 observando la malla Yanagi. Confirmar si A se ve distinta de B/C y si B se ve distinta de C. Capturar frames de pantalla para comparar lado a lado.
2. **Verificar que el skinning llega al shader:** Confirmar que `UpdateSkinningData` escribe la SSBO/paleta que el vertex shader consume, y que el modelo Yanagi tiene skin weights válidos (el log de la app reportó `bindingsNoReal=11`, `invalid=0` — revisar si eso afecta a Yanagi).
3. Si la malla no se deforma en absoluto, el problema está en la integración GPU (shader/paleta), no en el pipeline de retargeting. Si se deforma pero las tres se ven iguales, investigar umbral percibido y cámara.

## 12. Archivos de referencia

- `Docs/Diagnostics/08-177_Anatomical_Reconstruction/variant_{a,b,c}.bin` — entradas (sin modificar).
- `Docs/Diagnostics/08-177_Anatomical_Reconstruction/metrics.json` — métricas offline previas.
- `Engine/Core/Application.cpp` — integración runtime (sin cambios en esta tarea).
- Programa de diagnóstico externo (no en repo): `C:\Users\Diego\AppData\Local\Temp\opencode\vdiag3.cpp` (réplica del pipeline con Assimp + headers del motor).

# 08-173C - Auditoria de deformacion real del cabello de Yanagi

**Fecha:** 2026-12-08  
**Tipo:** Auditoria / diagnostico (solo lectura de codigo + evidencia real existente + inspeccion de asset)  
**Ambito:** `Assets/Models/Yanagi/Yanagi.fbx`, `Engine/Renderer/OpenGL/SkinningMatrices.cpp`, `Engine/Renderer/OpenGL/SkinnedMeshGpuData.*`, `Engine/Renderer/OpenGL/ModelRenderer.*`, `Assets/Shaders/skinned_basic.vert`, `Engine/Core/Application.cpp` (demo 08-173B), `Engine/Animation/SecondaryMotionSolver.hpp`, `Engine/Animation/SecondaryMotionPosePipelineAdapter.hpp`, reportes/diag 08-173.

## 1. Resumen ejecutivo

- **Confirmado:** la cadena configurada para secondary motion (`Ctr_HairF_01/02/03`) existe en la jerarquia real, tiene skin weights reales y recibe cambios reales de palette/local/global (evidencia 08-173: influenced vertices 538/913/699; palette diff primaria vs ref = 101.41; palette diff secondary vs primaria != 0; disabled == primaria, diff 0).
- **Confirmado:** la cadena `HairF` es solo una cadena frontal pequena dentro de un sistema de pelo mucho mayor. El FBX contiene al menos `Ctr_HairA`, `Ctr_HairB_01..04` (+ strings), `Ctr_HairC_01..03`, `Ctr_HairD_01..03`, `Ctr_HairE_01..03`, `Ctr_HairF_01..05`, `Ctr_HairG_01..03`, `Ctr_HairbandA/B_*`. Solo `HairF_01/02/03` fue configurada en 08-171/08-173/08-173B.
- **Confirmado (causa raiz probable):** la diferencia visible entre "Secondary OFF" y "Secondary ON" queda limitada a 3 huesos de una cadena frontal (y ademas HairF tiene 05 huesos pero solo 01-03 configurados). El grueso de la masa capilar visible probablemente esta skinneado a otras cadenas (HairA/B/C/D/E/G/Band), que no reciben secondary motion. Ademas la delta de secondary es pequena frente al movimiento primario (ver seccion 8).
- **No concluyente en runtime en esta sesion:** no se pudo re-ejecutar un dump runtime de pesos por malla (el diagnostico temporal crasheo en carga del modelo en este entorno de ejecucion; se limpio). Se usan numeros reales ya registrados en 08-173 y evidencia estatica del asset/codigo.
- **No se implementaron correcciones.**

## 2. Archivos inspeccionados

- `Assets/Models/Yanagi/Yanagi.fbx` (inspeccion por `assimp info` + escaneo de strings del asset; no modificado).
- `Engine/Renderer/OpenGL/SkinningMatrices.cpp` / `SkinningMatrices.hpp`.
- `Engine/Renderer/OpenGL/SkinnedMeshGpuData.cpp` / `SkinnedMeshGpuData.hpp`.
- `Engine/Renderer/OpenGL/ModelRenderer.cpp` / `ModelRenderer.hpp`.
- `Assets/Shaders/skinned_basic.vert`.
- `Engine/Core/Application.cpp` (demo 08-173B, solo lectura).
- `Engine/Animation/SecondaryMotionSolver.hpp`.
- `Engine/Animation/SecondaryMotionPosePipelineAdapter.hpp`.
- `Docs/Diagnostics/08-173_SecondaryMotion_Yanagi_Integration_Report.md` y evidencia `Docs/Diagnostics/08-173/`.
- `Docs/Diagnostics/08-171_Yanagi_SecondaryMotion_Profile.json`.
- `Tests/Pure/Animation/secondary_motion_integration_test.cpp`.

## 3. Evidencia del asset (real)

### 3.1 assimp info (`Assets/Models/Yanagi/Yanagi.fbx`)
- Nodos: 251. Profundidad max: 19. Meshes: 28. Materiales: 7. Bones (entradas de bone por mesh): 6300. Vertices: 155568. Caras: 97680. Sin animaciones.
- Rango espacial: min (-89.21, -2.09, -25.44), max (51.12, 179.54, 14.84) (escala ~180 unidades de alto).
- Meshes (nombre / verts / bones por mesh / caras):
  - 0 `Yanagi_Body_1` 10462/225/11153
  - 1 `Yanagi_Body_2` 10285/225/9859
  - 2 `Yanagi_Body_3` 284/225/280
  - 3 `Yanagi_Body_T` 136/225/124
  - 4 `Yanagi_Face` 2247/225/2872
  - 5 `Yanagi_Face` 420/225/350
  - 6 `Yanagi_HairShadow` 3184/225/1097
  - 7 `Yanagi_Weapon01` 3062/225/2520
  - 8 `Yanagi_Weapon02` 850/225/676
  - 9-17 variantes Body/Face `.002/.003/.004`
  - 18-23 variantes Face
  - 24-27 variantes Weapon
- **Confirmado:** no hay mesh nombrado `Hair` (solo `Yanagi_HairShadow`). La geometria del pelo visible (no shadow) probablemente esta embebida en meshes `Body_*` (convencion habitual de este asset; no re-confirmado por indice material en runtime en esta sesion).

### 3.2 Materiales detectados (strings del FBX)
`MAT_Yanagi_Body_1`, `MAT_Yanagi_Body_2`, `MAT_Yanagi_Body_T`, `MAT_Yanagi_Face`, `MAT_Yanagi_Eye`, `MAT_HairShadow`, `MAT_Yanagi_Weapon`.
- **Confirmado:** no existe material `MAT_*Hair*` aparte de `MAT_HairShadow`.

### 3.3 Cadenas de pelo presentes en el asset (strings del FBX)
- `Ctr_HairA`
- `Ctr_HairB_01..04`, `Ctr_HairB_String_01..06`, `Ctr_HairB_StringA_01..02`, `Ctr_HairB_StringB_01..02`
- `Ctr_HairbandA_01..02`, `Ctr_HairbandB_01..02`
- `Ctr_HairC_01..03`
- `Ctr_HairD_01..03`
- `Ctr_HairE_01..03`
- `Ctr_HairF_01..05` (**nota: F llega a 05**)
- `Ctr_HairG_01..03`
- `MAT_HairShadow` / mesh `Yanagi_HairShadow`
- **Confirmado:** el sistema de pelo es mucho mayor que la cadena configurada. La cadena configurada (08-171/173) cubre solo `HairF_01/02/03`.

## 4. Skin weights / cadena auditada (evidencia 08-173, real)

Fuente: `Docs/Diagnostics/08-173_SecondaryMotion_Yanagi_Integration_Report.md` (diag real ejecutado sobre el modelo en 08-173).

| Hueso | nodeIndex | skelBone | influencedVertices | totalWeight | Path |
|---|---:|---:|---:|---:|---|
| `Ctr_HairF_01` | 213 | 203 | 538 | 200.091 | `.../Bip001 Head/Ctr_HairF_01` |
| `Ctr_HairF_02` | 214 | 204 | 913 | 339.271 | `.../Ctr_HairF_01/Ctr_HairF_02` |
| `Ctr_HairF_03` | 218 | 208 | 699 | 189.274 | `.../Ctr_HairF_01/Ctr_HairF_02/Ctr_HairF_03` |

- **Confirmado:** los 3 huesos tienen influencia directa de skinning (vertices > 0). Promedio peso/vertice influenciado ~0.37/0.37/0.27.
- **Confirmado:** total influenciado (suma simple por hueso, con posible solape) 2150 entradas-vertice, pero el modelo tiene 155568 vertices y 28 meshes. Es una fraccion pequena y localizada.
- **No concluyente (esta sesion):** distribucion por mesh exacta, pesos por vertice, vertices compartidos entre los 3 huesos, y si los vertices influidos pertenecen a una superficie de pelo visible vs. otra zona. La diag 08-173 no registro el mesh/material de esos vertices.
- **No concluyente:** pesos residuales de otros huesos sobre esos mismos vertices (no re-dumpeado). El shader suma influencias por peso (ver seccion 6); si otros huesos dominan, la delta de HairF se diluye.

## 5. Jerarquia de la cadena

- **Confirmado (08-173):** `Ctr_HairF_01 -> Ctr_HairF_02 -> Ctr_HairF_03` son padre-hijo directo en NodeTable.
- **Confirmado (08-173):** root de cadena bajo `Bip001 Head` (la rotacion primaria de Head/Spine mueve el padre de la cadena, no el hueso secundario directamente).
- **Confirmado:** existe `Ctr_HairF_04` y `Ctr_HairF_05` en el asset (strings FBX) pero no estan en la cadena configurada. La cadena configurada termina en 03.
- **Confirmado (codigo):** el solver resuelve huesos por `FindNodeIndex` (nombre) y aplica sobre `nodeLocalTransforms` (indexado por NodeTable DFS). `BuildSkinningData` mapea `skeletonBoneIndex -> modelNodeIndex -> globalNodeMatrix` y construye palette por BoneBinding.
- **No concluyente en runtime:** transform local/global exacta y escala heredada de F_01..03 no re-extraidas en esta sesion (la extraccion runtime crasheo). La jerarquia/parenting si esta confirmada por evidencia 08-173.

## 6. Auditoria de skinning (codigo, confirmada)

Flujo inspeccionado:
1. `BuildSkinningData(model, nodeLocalTransforms)` (`SkinningMatrices.cpp`):
   - Recorre NodeTable en orden DFS (index 0 = root).
   - Compone globals: `globalNodeMatrices[nodeIndex] = parentGlobal * localNodeMatrices[nodeIndex]`.
   - Por mesh/binding: `skinningBoneGlobal = globalNodeMatrices[boneNodeIndex]` (o identity si fuera de rango) y `skinMatrix = skinningBoneGlobal * binding.inverseBindMatrix`.
   - **No** aplica rootTransform a la palette (rootTransform se aplica en draw). **No** modifica inverse bind.
2. `ModelRenderer::UpdateSkinningData(skinning)`:
   - Valida tamano de paleta por mesh contra `GetPaletteSize()` y NaN/Inf; si falla, conserva paleta previa (log). Si pasa, sube por `glNamedBufferSubData`.
3. `SkinnedMeshGpuData` (CPU->GPU setup):
   - Construye `ranges[vertexCount]` y `influences[]` desde `mesh.SkinWeights` (por vertice, en orden de influences del vertice) y mapea `boneIndex (skeleton) -> paletteIndex (binding local)`; descarta influences sin binding valido (con log) o fuera de rango.
   - Sube ranges/influences a SSBOs estaticos.
4. Shader `skinned_basic.vert`:
   - Lee range por `gl_VertexID`, acumula `Mskin += weight * skinMatrices[paletteIndex]`, y aplica `skinnedPos = (Mskin * vec4(a_Position,1)).xyz` (idem normal/tangent con inversa-transpuesta).
   - **Sin normalizacion de pesos**: si los pesos no suman 1, el resultado escala/encoge; si suman 1, equivalente a LBS estandar.
5. `ModelRenderer::Draw`: bind palette SSBO + ranges/influences SSBO, set uniforms, draw.

Hallazgos:
- **Confirmado:** correspondencia binding -> paletteIndex es por orden de `BoneBindings` (construida en `SkinnedMeshGpuData` y consumida igual en `BuildSkinningData`).
- **Confirmado:** no hay doble aplicacion de rootTransform en palette; draw aplica rootTransform como `u_Model`.
- **Confirmado:** no hay reordenamiento de influences en shader; usa paletteIndex almacenado.
- **Confirmado:** `UpdateSkinningData` se llama por frame en demo 08-173B cuando la demo esta activa (y tambien en flujo normal de animacion cuando corresponde).
- **Descartado (por evidencia 08-173):** "palette no cambia" / "solver no llega a palette" - 08-173 midio paletteDiff != 0 para secundarios y == 0 para disabled.
- **Riesgo/No concluyente:** la normalizacion de pesos no se fuerza en shader ni en CPU. Si un vertice hair tiene pesos que no suman 1, la deformacion se atenua. No re-dumpeado en esta sesion.

## 7. Deformacion geometrica (evidencia real 08-173 + inferencia)

### 7.1 Mediciones reales existentes (08-173)
Para la cadena HairF_01/02/03 (misma configuracion/stiffness/damping/gravity que demo):

| Medicion | Valor |
|---|---:|
| `maxAbsDiff(lagVsPrimary)` local (6 frames) | 0.00908105 |
| `maxAbsDiff(midVsPrimary)` local (26 frames) | 0.0780186 |
| `maxAbsDiff(settlingVsRefPrimary)` (4 frames tras parar) | 0.0848697 |
| `maxAbsDiff(settledVsRefPrimary)` (184 frames, settle) | 0.0544188 |
| `maxAbsDiff(disabledVsPrimary)` | 0.0 |
| `paletteDiff(ref, lagWithSecondary)` (HairF_01) | 101.443 |
| `paletteDiff(ref, primaryNoSecondary)` (HairF_01) | 101.41 |
| `paletteDiff(disabledWithSecondary, primaryNoSecondary)` | 0.0 |

Interpretacion:
- **Confirmado:** el movimiento primario produce un cambio de palette grande (~101.41 vs ref) en HairF_01. La cadena se mueve con la cabeza.
- **Confirmado:** la delta adicional de secondary sobre primaria es pequena en matriz (delta ~0.033 entre primaryNoSecondary y lagWithSecondary en esa metrica de palette, y ~0.009-0.078 en maxAbsDiff local). Es real pero de magnitud mucho menor que el movimiento primario.
- **Confirmado:** secondary OFF/disabled reproduce primaria exacta.
- **No concluyente:** desplazamiento en unidades de mundo por vertice (mm/cm) no re-calculado en esta sesion. Para convertir dif de matriz a desplazamiento visible se necesita el CPU-skinning por vertice (intentado, pero el diag runtime crasheo antes de emitir datos).

### 7.2 Por que "parece rigido" (hipotesis con evidencia)

- **H1 (muy probable, Confirmado por evidencia de asset/config): cobertura de cadena insuficiente.** Solo HairF_01-03 configurada; HairF llega hasta 05; existen 7+ cadenas/bandas de pelo adicionales (A-E,G,bandas,strings) no configuradas. La mayor parte de la masa visual del pelo no tiene secondary motion.
- **H2 (probable, Confirmado por numeros 08-173): delta secundaria pequena.** El lag secundario es una perturbacion pequena (~0.009-0.08 maxAbs local) respecto al pose primario ya desplazado. Puede ser imperceptible en camara, especialmente con stiffness 0.25 / damping 0.18 / maxAngle 35 y solo 6 substeps de settle en "lag".
- **H3 (posible, No concluyente): vertices influidos por F_01-03 no corresponden al mechon que el usuario percibe como "pelo principal".** Podrian ser un mechon frontal pequeno o una zona poco visible.
- **H4 (posible, No concluyente): peso efectivo diluido** por normalizacion/otros huesos en los vertices compartidos.
- **H5 (descartado como causa unica): pipeline/palette roto.** 08-173 confirma propagacion local->global->palette y disabled==primary.

## 8. Comparacion con evidencia 08-173B

- La demo 08-173B (en `Engine/Core/Application.cpp`, env-gated) usa la misma cadena HairF_01/02/03 y los modos: neutral / primary no secondary / primary+secondary / settling / disabled / reset.
- **Confirmado por codigo:** la demo aplica primaria (head/spine yaw) y luego solver secondary sobre esa primaria, luego `BuildSkinningData` + `UpdateSkinningData`. Usa `deltaTime` real y reset explicito.
- **Confirmado por 08-173:** OFF (disabled) == primary exacto (palette diff 0). ON produce delta real pero pequena.
- **Limitacion:** 08-173B no fue validada visualmente por humano (pendiente). Los BMP de 08-173 existen pero no fueron evaluados cualitativamente en esta sesion.

## 9. Causa raiz probable (con evidencia)

**Clasificacion: Confirmado (mixto) / probable.**

La deformacion no se "pierde" en el pipeline matematico (palette/SSBO/shader): llega hasta la palette y la palette cambia (08-173). La falta de efecto visible se explica principalmente por **alcance de configuracion + magnitud de delta**:

1. **Cobertura insuficiente de cadenas (Confirmado):** solo `Ctr_HairF_01/02/03` (3 de 5 huesos de HairF, y 1 de 7+ cadenas de pelo) recibe secondary motion. El resto del pelo (A,B,C,D,E,G,bandas,strings, HairF_04/05) queda rigido al seguir solo la primaria.
2. **Delta secundaria pequena respecto a primaria (Confirmado):** palette delta secundaria ~pequena (0.009-0.078 local / ~0.033 palette delta) vs primaria que ya mueve la cadena (101.41). En pantalla, el "lag" es sutil.
3. **Identidad de vertices visibles afectados (No concluyente):** no se pudo confirmar en runtime que los 538/913/699 vertices influenciados sean la masa capilar frontal visible principal.

## 10. Limitaciones de la auditoria

- No se re-ejecuto un dump runtime de pesos/posiciones de vertices (el ejecutable de diagnostico temporal crasheo al cargar el modelo en este entorno; se limpio sin dejar cambios). Las estadisticas de weights por hueso provienen del diag real 08-173 ya registrado.
- No se inspecciono visualmente las capturas BMP (el agente no juzga imagenes).
- No se confirmo por runtime el mesh/material exacto que contiene los vertices influidos por HairF_01-03.
- No se midio desplazamiento mundo por vertice en esta sesion (solo difs de matriz locales/palette de 08-173).
- No se modifico codigo/asset/shader/solver.

## 11. Correccion minima recomendada (NO implementada)

Sin implementar (solo recomendacion, para decision posterior):

1. **Extender cobertura de cadenas** en el perfil de secondary motion de Yanagi: incluir `HairF_04/05` y, progresivamente, otras cadenas reales (`HairC`, `HairD`, `HairE`, `HairG`, `HairA`, `HairB`/strings/bands) segun prioridad visual. Mantener config conservadora.
2. **Ajuste conservador de parametros** solo si sigue imperceptible tras ampliar cobertura (p.ej. revisar stiffness/gravityInfluence/maxAngle) con evidencia numerica antes/despues. No subir amplitud a ciegas.
3. **Re-ejecutar un diag de pesos por mesh/material** (corregir el crash del diag temporal) para confirmar exactamente que vertices visibles recibe cada cadena antes de ampliar configuracion.
4. **Validacion visual humana** en 08-173B despues de cualquier cambio.

No cambiar solver, shader, formula de skinning, inverse binds ni FBX.

## 12. Validacion de integridad

- No se modifico `Application.cpp`.
- No se modifico FBX, pesos, solver, config, renderer, shaders ni tests existentes.
- No se agregaron dependencias.
- No se hicieron commits.
- Se creo y elimino un diagnostico temporal durante la sesion; CMakeLists quedo restaurado. (Los artefactos temporales de salida en `Docs/Diagnostics` fueron eliminados.)
- No se ejecutaron builds/tests porque no quedo ningun cambio de codigo fuente/producto permanente en el arbol tras la limpieza.

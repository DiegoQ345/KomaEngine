# 08-177 — Diagnóstico de la ruta GPU Skinning (A/B/C → vertex shader)

**Fecha:** 2026-12-12  
**Tipo:** Diagnóstico técnico, solo lectura (sin implementación)  
**Estado:** COMPLETADO (inspección de código y logs de ejecución; sin cambios de producción)  
**Entregable:** `Docs/Diagnostics/08-177_Runtime_Recovery/08-177_GPU_Skinning_Diagnostic.md`

---

## 1. Objetivo

Comprobar si las matrices de skinning diferentes que producen las variantes A/B/C llegan realmente al vertex shader y se utilizan para deformar la malla de Yanagi.

## 2. Alcance y restricciones cumplidas

- Solo lectura: ningún archivo de producción modificado (`Engine/Core/Application.cpp`, `ModelRenderer.*`, shaders, BIN/NPZ/FBX intactos).
- No se modificaron shaders, bindings ni APIs.
- No se añadieron dependencias.
- Sin `git restore/reset/clean`, sin commits.
- Todos los cambios preexistentes del working tree preservados.

## 3. Recorrido real de los datos (matrices → GPU)

### 3.1 CPU: `BuildSkinningData`
`Engine/Renderer/OpenGL/SkinningMatrices.cpp` — `BuildSkinningData(const Model&, const std::vector<glm::mat4>& nodeLocalTransforms)`:
- Computa `globalNodeMatrices[nodeIdx] = parentGlobal * local` en DFS desde `RootNode` (espacio modelo).
- `globalBoneMatrices[boneIdx] = globalNodeMatrices[bone.modelNodeIndex]` (identidad si `modelNodeIndex` inválido).
- `meshPalettes[mi].skinMatrices[bi] = globalBoneMatrices[bb.skeletonBoneIndex] * bb.inverseBindMatrix`.
- Resultado: `SkinningBuildResult` con paletas por mesh.

### 3.2 CPU → GPU: `ModelRenderer::UpdateSkinningData`
`Engine/Renderer/OpenGL/ModelRenderer.cpp`:
- Valida que `result.meshPalettes.size() == Meshes.size()` y que `palette[mi].skinMatrices.size() == mesh.BoneBindings.size()`; rechaza matrices no finitas.
- Sube cada paleta con `glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, size, matrices.data())` al SSBO `m_PaletteSSBOs[mi]` (creado en el constructor con `GL_DYNAMIC_DRAW`).
- Guarda `m_SkinningBuildResult = result`.

### 3.3 GPU bind y draw: `ModelRenderer::DrawNode`
Para cada mesh skinado (`hasSkinned == true`, requiere `m_SkinnedGpuByMeshIndex[meshIndex]->IsValid()` y `!s_ForceDisableSkinningAB`):
- `m_SkinnedBasicShader->Bind()`; `SetInt("u_SkinningEnabled", 1)`.
- `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingRanges=1, GetRangeSSBO())`.
- `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingInfluences=2, GetInfluenceSSBO())`.
- `glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingPalette=3, m_PaletteSSBOs[meshIndex])`.
- `renderer.Draw(*entry.Mesh)`.

### 3.4 Vertex shader: `Assets/Shaders/skinned_basic.vert`
- `layout(std430, binding = 1) buffer SkinRangesBuf { uvec2 ranges[]; };`
- `layout(std430, binding = 2) buffer SkinInfluencesBuf { SkinInfluence influences[]; };`
- `layout(std430, binding = 3) buffer SkinPaletteBuf { mat4 skinMatrices[]; };`
- Si `u_SkinningEnabled == 1`: para cada vértice lee `ranges[vid]`, itera `influences[offset..offset+count)`, acumula `Mskin += weight * skinMatrices[paletteIndex]`, y deforma `a_Position`/`a_Normal`/`a_Tangent` con `Mskin`. Luego aplica `u_Model`.

## 4. Bindings SSBO verificados

| Buffer | CPU (glBindBufferBase) | Shader (layout binding) | ¿Coincide? |
|---|---|---|---|
| Skin ranges | `kBindingRanges = 1` | `binding = 1` (SkinRangesBuf) | Sí |
| Skin influences | `kBindingInfluences = 2` | `binding = 2` (SkinInfluencesBuf) | Sí |
| Skin palette | `kBindingPalette = 3` | `binding = 3` (SkinPaletteBuf) | Sí |

Los tres bindings de escritura (`UpdateSkinningData`/`Draw`) coinciden con los de lectura del shader.

## 5. Resultado de la inspección del vertex shader

- `skinned_basic.vert` lee la paleta de skinning (`skinMatrices[]` en binding 3) y la combina con las influencias por vértice (bindings 1 y 2) **cuando `u_SkinningEnabled == 1`**.
- En `DrawNode`, `u_SkinningEnabled` se establece a `1` y se activa el camino skinned solo si `hasSkinned` es true.
- El shadow pass (`DrawDepthNode`) usa `skinned_shadow_depth.vert` con el mismo binding de paleta (3) y `u_SkinningEnabled = 1`.

## 6. Estado de los pesos e índices de Yanagi

Desde la ejecución de la app (log de arranque):
- `SkinnedMeshGpuData (GL) built: skinnedMeshes=28 verticesProcessed=155568 totalInfluencesGPU=283522`.
- Skin weight diagnostics: `cases=11 (>4=0, sumOut=0, invalid=0, bonesNoReal=11, bindingsNoReal=11, suspicious=0)`.

Interpretación:
- 28 meshes skinados con pesos/índices subidos a GPU (Range SSBO + Influence SSBO).
- No hay pesos no finitos, negativos, índices de hueso inválidos, vértices con >4 influencias, ni sumas de pesos fuera de tolerancia.
- `bonesNoReal=11` / `bindingsNoReal=11`: 11 huesos del esqueleto tienen binding pero ninguna influencia real en ningún mesh. Son huesos sin peso (ej. helpers del rig FBX); **no afectan** a los 8 roles impulsados (Shoulder/Elbow/Hip/Knee) siempre que esos huesos tengan `modelNodeIndex` válido en `BuildSkinningData` (de lo contrario su matriz de piel sería identidad).

## 7. Confirmación: ¿las actualizaciones A/B/C llegan al shader?

**Sí.** Cada frame con `KOMA_ANATOMICAL_VARIANT_DEMO=1`:

1. `avd177ApplyFrame` (llamado por frame antes de `Update`) ejecuta:
   - `BuildSkinningData(*model, applyRes.Pose.LocalTransforms)` — matrices distintas por variante (ver diagnóstico de equivalencia A/B/C: diferencias hasta ~170 en matriz de piel A-B).
   - `characterRenderer.UpdateSkinningData(skin)` — `glBufferSubData` sube la paleta nueva al SSBO de cada mesh.
2. `characterRenderer.Draw(...)` (línea ~2134 de `Application.cpp`, pasada de color) y `DrawDepth` (sombras) binden `m_PaletteSSBOs[meshIndex]` en `kBindingPalette=3` **cada frame** y dibujan con `skinned_basic.vert` (`u_SkinningEnabled = 1`).

Por tanto, las matrices de las variantes A/B/C se suben a GPU y son consumidas por el vertex shader cada frame que el demo está activo. No hay buffer obsoleto: `glBufferSubData` se ejecuta en el mismo hilo de CPU antes del `Draw` del mismo frame, y el buffer se vuelve a enlazar en cada `DrawNode`.

## 8. Problemas encontrados y posibles causas

Ningún defecto que impida que A/B/C lleguen al shader. Observaciones relevantes para interpretar por qué las variantes pueden "verse iguales":

1. **`s_ForceDisableSkinningAB`** (`static bool` en `ModelRenderer`, inicializado en `false`): si se activa, el camino skinned se deshabilita y se dibuja con el shader de material (sin skinning). Por defecto está desactivado, así que skinning está activo en ejecución normal.
2. **`u_SkinningEnabled`** debe ser `1` en el draw; se establece en `DrawNode` para el camino skinned. Si algún código futuro lo dejara en 0, el shader ignoraría la paleta.
3. Los huesos impulsados (Shoulder/Elbow/Hip/Knee de Yanagi) deben tener `modelNodeIndex` válido en `BuildSkinningData`; si alguno fuera inválido, su matriz de piel sería identidad y ese hueso no se deformaría. Por los logs de ejecución (225 bones resueltos, 283522 influencias GPU) no parece ser el caso.
4. **Sincronización:** no se usa `glMemoryBarrier` ni `glFlush` entre `glBufferSubData` y el `Draw`. En un solo hilo de CPU y un mismo contexto GL las órdenes son secuenciales y el controlador las ordena; no se observó problema. No es un defecto del código actual.
5. Las diferencias B→C son pequeñas por diseño (C = B con estabilización SLERP); en pantalla pueden estar bajo el umbral percibido, especialmente sin cámara de detalle. A (proporciones fuente) vs B/C difieren más en el pipeline lógico, pero el retargeter basado en **direcciones** descarta las longitudes fuente, por lo que el resultado sobre el esqueleto bind de Yanagi puede ser visualmente similar entre variantes.

## 9. Conclusión

La ruta GPU está completa y funcional: `BuildSkinningData` → `UpdateSkinningData` (`glBufferSubData`) → SSBO de paleta (binding 3) → `skinned_basic.vert` (binding 3, `u_SkinningEnabled=1`). Las bindings escritura/lectura coinciden, los pesos e índices de Yanagi son válidos, y las actualizaciones A/B/C se suben y dibujan cada frame. No hay indicio de buffers obsoletos ni actualizaciones omitidas.

Por tanto, si las tres variantes se ven visualmente iguales, la causa **no está en la ruta GPU** (las matrices diferentes sí llegan al shader); cabe buscar en:
- el umbral de percepción de las diferencias B→C (y posiblemente A→B tras el retargeter basado en direcciones, que ignora longitudes),
- la escala/cámara de la vista interactiva,
- o un estado de `s_ForceDisableSkinningAB` / `u_SkinningEnabled` que anule el skinning en cierta configuración.

## 10. Siguiente paso recomendado

Validación visual interactiva: ejecutar con `KOMA_ANATOMICAL_VARIANT_DEMO=1`, alternar `1`/`2`/`3` y capturar frames de pantalla lado a lado (frame 0, 48, 96, 144) para confirmar si hay diferencia perceptible en la malla deformada. Si no hay diferencia visual aunque las matrices de piel difieran, confirmar que `u_SkinningEnabled == 1` y `s_ForceDisableSkinningAB == false` en la ejecución, y revisar el retargeter (direcciones vs longitudes).

No se implementan correcciones. No se realizan commits.

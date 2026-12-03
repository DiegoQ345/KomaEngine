# 08-125 - Diagnostico de deformacion incorrecta de Yanagi

## A. Resumen

- **Modelo inspeccionado**: `Assets/Models/Yanagi/Yanagi.fbx`
- **Conteo**: 225 huesos, 28 mallas con skin, 251 nodos en NodeTable/jerarquia, 283522 influencias importadas, 0 descartadas, 0 vertices sin influencias en import (log ModelImporter).
- **Objetivo**: reproducir offsets locales que producen deformaciones problematicas en Yanagi, identificar causas tecnicas y registrar reglas requeridas para futuros `SkeletonProfile` y `Deformation`.
- **Alcance**: diagnostico controlado por harness de C++ (temp) enlazado contra `Engine` debug; no se modifico codigo de motor, assets, ni se implementaron sistemas futuros. No se ejecuto `App.exe`.
- **Limitaciones**: no hay evidencia visual de captura de pantalla en este informe; la deformacion se cuantifica por desplazamiento de vertices skinneados en CPU (`BuildSkinningData` + evaluacion de paletas) antes/despues del offset. Los nombres de mallas no estan expuestos por `ModelMesh`; se identifican por indice, vertices, material y conteo de skin.

## B. Estado de referencia

### Bind pose y convenciones observadas
- Bind pose usada: `ReferencePose::CaptureBindPose(model)`, fuente = `ModelNode::LocalTransform` del NodeTable DFS.
- Estructura validada por `BoneInspector`: `IsValid=true`, `RootNodeCountMatchesNodeTable=true`, `DfsOrderMatchesNodeTable=true`, `invalidBind=0`, `invalidBoneBinding=0`, `nonFiniteInv=0`.
- Convenciones de rig observadas en huesos inspeccionados (Bip001 + Skn_* + Ctr_*): presencia de huesos anatomicos Bip001, huesos de soporte/twist `Skn_*`, controladores/auxiliares `Ctr_*`. Nombres sugieren twist/gusset/sleeve/brest, pero la clasificacion por nombre se trata como **hipotesis** salvo evidencia de pesos/jerarquia.
- `parentBoneIndex` representa el ancestro hueso mas cercano, no necesariamente el padre inmediato de nodo (confirmado por definicion en `Skeleton.hpp` y por inspeccion: Skn_* son hijos de nodo/bone en cadenas donde el padre de nodo puede ser bone).

### Estructura relevante (cadenas brazo izquierdo)
| Bone idx | Nombre | parentBoneIndex | modelNodeIndex | Node name | Hijos nodo | Obs |
|---:|---|---:|---:|---|---:|---|
| 133 | Bip001 L Clavicle | 45 | 143 | Bip001 L Clavicle | 1 | Bone anatomico; comparte pesos con Spine2/Neck/Twist |
| 134 | Bip001 L UpperArm | 133 | 144 | Bip001 L UpperArm | 3 | Bone anatomico; 0 verts influenciados directamente |
| 135 | Bip001 L Forearm | 134 | 145 | Bip001 L Forearm | 3 | Bone anatomico; 0 verts influenciados directamente |
| 155 | Skn_L_ForeArm_Adv | 135 | 165 | Skn_L_ForeArm_Adv | 1 | Aux/twist support; 588 verts influenciados |
| 156 | Skn_L_ForeArm_Twist | 155 | 166 | Skn_L_ForeArm_Twist | 5 | Twist/aux; 2055 verts influenciados |
| 162 | Skn_L_UpArm_Twist01 | 134 | 172 | Skn_L_UpArm_Twist01 | 0 | Twist upper arm; 1699 verts influenciados |

### Metodo de reproduccion
1. Cargar `Assets/Models/Yanagi/Yanagi.fbx` con `ModelImporter` en contexto GL de test (`TestGlContext`).
2. Capturar estado inicial con `ReferencePose::CaptureBindPose(model)`.
3. Calcular baseline de skinning: `BuildSkinningData(model)`.
4. Para cada caso, seleccionar hueso por indice/nombre exacto, descomponer TRS local del nodo con `ReferencePose::DecomposeLocalTransformTRS`.
5. Aplicar rotacion local absoluta = `normalize(delta * R_bind_local)` donde delta es `angleAxis(radians, eje local X/Y/Z)`. Registrar como delta respecto a bind pose local.
6. Reconstruir skinning con `BuildSkinningData(model, pose.GetNodeLocalTransforms())`.
7. Medir desplazamiento por vertice skinneado: `|P_mod - P_base|`, con `P = (sum(w_i * M_skin_i * p) / sum(w_i))`. Se reportan vertices influenciados directamente por el hueso y/o desplazamiento total indirecto segun caso.
8. Restaurar con `pose.RestoreOriginalPose()` y/o descartar pose. Verificar integridad por hash determinista FNV-1a de NodeTable, RootNode, Skeleton (bones + nameToIndex), BoneBindings/inverseBindMatrix y SkinWeights.
9. No se modifican assets ni datos originales; no se usan commits.

## C. Casos reproducibles

### Caso 1 - Hueso anatomico principal sin pesos directos (cadena twist)
- **Identificador**: C1-UPPERARM-NO-DIRECT-WEIGHTS
- **Hueso**: `Bip001 L UpperArm`
- **Indice hueso / nodo**: bone 134 / modelNodeIndex 144 (`Bip001 L UpperArm`)
- **Padre hueso**: 133 (`Bip001 L Clavicle`)
- **Estado inicial**: bind pose capturada por `ReferencePose::CaptureBindPose`. Local bind (fila-columna como impreso por glm): translation local en nodo (0.089440,0,0), rotacion/escala segun matriz local bind. Global pos aprox (10.540895, 137.376282, -4.351034).
- **Offset local exacto**: rotacion local **delta +30° alrededor de eje X local** respecto a bind pose. Aplicado como `SetBoneRotation` con `normalize(angleAxis(radians(30), X_local) * R_bind_local)`. Espacio: local del nodo del hueso. Tambien se probaron Y/Z para evidencia comparativa.
- **Resultado observado**:
  - Vertices directamente influenciados por bone 134: **0** (influencedVerts=0, totalWeight=0, coBones=0).
  - Desplazamiento total indirecto en modelo (todos los vertices skinned afectados por el cambio jerarquico): X +30° -> totalMoved=14440, maxDisp=49.2151, avg=14.5113; Y +30° -> 14440, 63.6603, 29.359; Z +30° -> 14440, 49.4094, 25.6104.
  - Interpretacion: rotar el UpperArm anatomico mueve la cadena completa a traves de hijos, pero el hueso no deforma malla directamente; la deformacion real recae en huesos twist/aux (p.ej. Skn_L_UpArm_Twist01 tiene 1699 verts, Skn_L_ForeArm_Twist 2055). Un offset ingenuo sobre el hueso principal asume que es deformer directo, lo cual es incorrecto para este rig.
- **Mallas/regiones afectadas**: desplazamiento indirecto amplio en mallas de brazo/ropa/mano (14440 vertices movidos en total). Medicion directa del hueso: ninguna malla.
- **Huesos relacionados**: hijos/nodos relacionados: Skn_L_UpArm_Twist01 (162), Skn_L_UpArm_Twist02 (163, hijo de nodo segun jerarquia), Bip001 L Forearm (135). Pesos reales de upper arm estan en twist/aux: Skn_L_UpArm_Twist01 coBones incluyen Spine2, Clavicle, Gussets.
- **Evidencia de pesos compartidos**: no aplica directamente al bone 134 (sin influencias). Evidencia clave es la ausencia de pesos directos y presencia en twist children.
- **Causa identificada**: cadena de deformacion con huesos auxiliares/twist; el hueso anatomico principal no es deformer directo en esta region. La deformacion visible al rotarlo proviene de propagacion jerarquica a hijos deformadores.
- **Nivel de confianza**: **Confirmado**.
- **Reproduccion/restauracion**:
  1. Cargar Yanagi, capturar bind pose.
  2. Inspeccionar bone 134: confirmar influencedVerts=0.
  3. Aplicar delta +30° X local a bone 134; medir desplazamiento directo (0) e indirecto total (14440).
  4. `RestoreOriginalPose()` o descartar pose temporal; recalcular hash del modelo = igual al inicial.

### Caso 2 - Twist de antebrazo rotado en aislamiento
- **Identificador**: C2-FOREARM-TWIST-ISOLATED
- **Hueso**: `Skn_L_ForeArm_Twist`
- **Indice hueso / nodo**: bone 156 / modelNodeIndex 166 (`Skn_L_ForeArm_Twist`)
- **Padre hueso**: 155 (`Skn_L_ForeArm_Adv`), padre anatomico de cadena: Forearm (135)
- **Estado inicial**: bind pose. Local bind casi identidad con pequena rotacion Z (~0.000336 rad en matriz). Global pos aprox (24.608555, 121.019539, -5.265844). Tiene 5 hijos de nodo.
- **Offset local exacto**: rotacion local **delta +30° alrededor de eje Y local** respecto a bind pose. Tambien medidos X/Z (+30°). Espacio local, delta respecto bind.
- **Resultado observado**:
  - Directos (vertices con influencia de bone 156): 2055 verts influenciados. X: moved 2055, max 2.75885, avg 1.16554. Y: moved 2055, max 13.7591, avg 7.69962. Z: moved 2055, max 13.7844, avg 7.67994.
  - Mallas con movimiento directo (Y): mesh 0 moved 314 max 13.7591; mesh 1 moved 56 max 9.79941; mesh 9 moved 853 max 13.7591; mesh 10 moved 387 max 13.7591; mesh 11 moved 217 max 9.79941; mesh 12 moved 66 max 9.79941; mesh 13 moved 162 max 9.79941.
  - Total indirecto (todos los vertices del modelo): Y totalMoved 2399, max 13.7591, avg 6.69486. Esto indica efecto mayormente localizado pero no aislado a la semantica de "twist" completo.
  - Interpretacion: rotar solo el twist produce deformacion localizada fuerte en antebrazo/manga/mano. En un rig con twist, la rotacion deberia distribuirse entre twist/aux/main; aplicar offset absoluto solo a este hueso genera deformacion no representativa del comportamiento esperado del antebrazo.
- **Mallas/regiones afectadas**: meshes 0,1,9,10,11,12,13 (antebrazo, ropa/manga/mano segun patron de conteos; nombres no expuestos).
- **Huesos relacionados**: coBones por suma de pesos en vertices influenciados por 156: Bip001 L Hand (136) sumW 267.99, Ctr_L_Gusset_03 (157) 142.47, Skn_L_ForeArm_Adv (155) 113.57, Ctr_L_Sleeve_01 (158) 55.52, Ctr_L_Sleeve_02 (159) 52.95, etc.
- **Evidencia de pesos compartidos**: 2055 verts con influencia del twist; co-influencias con hand/gussets/sleeves/adv confirman region compartida.
- **Causa identificada**: hueso auxiliar/twist con pesos compartidos; rotacion aislada rompe la distribucion prevista de twist. Clasificacion de twist apoyada por nombre y rol estructural/pesos, pero la regla final de "twist" debe ser declarada por SkeletonProfile; aqui se marca como **confirmado como hueso auxiliar de cadena de antebrazo** y **probable twist semantico** por nombre.
- **Nivel de confianza**: **Confirmado** para deformacion localizada por rotacion aislada y pesos compartidos; **Probable** para etiqueta semantica exacta "twist" mas alla de la evidencia estructural/nombre.
- **Reproduccion/restauracion**:
  1. Capturar bind pose.
  2. Confirmar influencedVerts/coBones de bone 156.
  3. Aplicar delta +30° Y local; medir desplazamientos directos e indirectos.
  4. Restaurar pose; verificar hash modelo.

### Caso 3 - Clavicula con pesos compartidos torso/hombro/cuello
- **Identificador**: C3-CLAVICLE-SHARED-WEIGHTS
- **Hueso**: `Bip001 L Clavicle`
- **Indice hueso / nodo**: bone 133 / modelNodeIndex 143 (`Bip001 L Clavicle`)
- **Padre hueso**: 45 (`Bip001 Spine2`)
- **Estado inicial**: bind pose. Global pos aprox (1.886882, 139.600525, -4.744950).
- **Offset local exacto**: rotacion local **delta +30° alrededor de eje X local** respecto a bind pose. Tambien medidos Y/Z (+30°). Espacio local.
- **Resultado observado**:
  - Directos: 2484 verts influenciados. X: moved 2484, max 6.68944, avg 1.69051. Y: moved 2484, max 6.61192, avg 1.64275. Z: moved 2484, max 3.84243, avg 0.968803.
  - Mallas con movimiento directo (X): mesh 0 moved 561 max 6.68944; mesh 9 moved 1299 max 6.68944; mesh 10 moved 624 max 6.68944.
  - Interpretacion: la rotacion local de clavicula desplaza una region compartida hombro/torso/parte superior. Por pesos compartidos con Spine2/Neck/UpArm_Twist01/Brest, el offset puede introducir deformacion no deseada en transicion torso-cuello-hombro si se aplica sin considerar la distribucion de influencias.
- **Mallas/regiones afectadas**: meshes 0,9,10 (contadores altos, region cuerpo/superior). Nombres no expuestos.
- **Huesos relacionados**: coBones: Bip001 Spine2 (45) sumW 1336.03, Skn_L_UpArm_Twist01 (162) 295.79, Bip001 Neck (165) 180.26, Skn_L_Twist_BrestU (127) 17.40, Bip001 Spine1 (43) 2.74, etc.
- **Evidencia de pesos compartidos**: fuerte solapamiento con Spine2 y Neck; evidencia cuantitativa por co-influencias.
- **Causa identificada**: pesos compartidos entre clavicula y cadena torso/cuello, mas propagacion jerarquica a brazo. El eje local aplicado puede no corresponder a la intuicion anatomica del usuario sin un mapa de convenciones de ejes.
- **Nivel de confianza**: **Confirmado**.
- **Reproduccion/restauracion**:
  1. Capturar bind pose.
  2. Confirmar influencedVerts/coBones de bone 133.
  3. Aplicar delta +30° X/Y/Z local; registrar desplazamientos.
  4. Restaurar; verificar hash modelo.

## D. Analisis transversal

- **Huesos anatomicos vs deformadores reales**: en brazo, Bip001 UpperArm/Forearm tienen 0 pesos directos; la deformacion esta en Skn_* twist/adv/gusset/sleeve. Tratar huesos anatomicos como controles de deformacion directa es incorrecto sin perfil.
- **Twist/auxiliares**: huesos con nombre Skn_* y Ctr_* participan en deformacion; rotarlos aisladamente produce efectos localizados o distribuciones no naturales. La semantica no debe inferirse solo por nombre.
- **Pesos compartidos**: clavicula comparte con Spine2/Neck/twist/brest; offsets locales afectan regiones adyacentes. Esto requiere reglas de influencia y limites/expectativas.
- **Ejes locales**: los ejes locales de huesos Bip001/Skn no son necesariamente intuitivos para el usuario; el mismo angulo en X/Y/Z produce magnitudes y direcciones muy distintas. Un sistema de manipulacion necesita espacio/eje explicito y/o convencion por rig.
- **Jerarquia nodo vs hueso**: `parentBoneIndex` no equivale a padre inmediato de nodo; hay nodos intermedios/auxiliares. Skinning usa `modelNodeIndex -> globalNodeMatrices`.

## E. Reglas para SkeletonProfile

1. **Identificar huesos deformadores directos vs no deformadores**. *Problema*: bones anatomicos sin pesos directos (C1). *Info*: mapa bone->vertex influence count/weights por malla. *Inferencia*: automatica desde skin weights. *Evidencia*: UpperArm/Forearm L = 0 verts.
2. **Clasificar huesos auxiliares/twist/soporte**. *Problema*: rotacion aislada causa deformacion incorrecta (C2). *Info*: nombre, jerarquia, patron de pesos, cadena. *Inferencia*: semi-automatica + confirmacion manual. *Evidencia*: Skn_L_ForeArm_Twist/Adv, Ctr_* gussets/sleeves.
3. **Declarar cadena twist y su estrategia de distribucion**. *Problema*: twist aislado no representa rotacion de antebrazo. *Info*: hueso principal, huesos twist, rango/ratio, eje de twist. *Inferencia*: manual o heuristica con validacion. *Evidencia*: Forearm 0 verts, ForeArm_Twist/Adv con pesos.
4. **Mapear convenciones de ejes locales por hueso/rol**. *Problema*: eje local != intuicion anatomica (C1-C3). *Info*: base local, eje de flexion/twist, convencion del rig. *Inferencia*: parcial por heuristica, requiere validacion. *Evidencia*: diferencias X/Y/Z en desplazamientos.
5. **Registrar relacion nodo-hueso y ancestro de hueso**. *Problema*: parentBoneIndex != padre de nodo. *Info*: modelNodeIndex, parentBoneIndex, padre nodo inmediato. *Inferencia*: automatica desde datos importados. *Evidencia*: Skeleton.hpp, BoneInspector.
6. **Definir regiones de influencia compartida criticas**. *Problema*: offsets en clavicula afectan torso/cuello (C3). *Info*: co-influencias por vertice, grupos anatomicos. *Inferencia*: automatica desde weights. *Evidencia*: Clavicle coBones Spine2/Neck/Twist/Brest.
7. **Alias y convenciones de nombre**. *Problema*: nombres Bip001/Skn/Ctr no son semantica universal. *Info*: tabla alias/rol. *Inferencia*: heuristica + manual. *Evidencia*: presencia de prefijos mixtos.
8. **Marcar huesos no seguros para manipulacion directa**. *Problema*: mover twist/aux o bone sin pesos confunde al usuario. *Info*: rol, deformador directo, dependencia. *Inferencia*: automatica + reglas. *Evidencia*: C1,C2.

## F. Reglas para Deformation

1. **Aplicar offsets en espacio local de nodo/bone explicitamente**. *Problema*: ambiguedad local/global. *Info*: matriz local actual, eje, delta/absoluto. *Evidencia*: todos los casos.
2. **Separar pose de referencia y pose editada**. *Problema*: necesidad de restauracion segura. *Info*: snapshot inmutable + editable. *Evidencia*: ReferencePose ya lo hace; usado en diagnostico.
3. **No asumir que todo hueso anatomico deforma directamente**. *Problema*: C1. *Info*: perfil de deformadores/pesos. *Evidencia*: UpperArm/Forearm 0 pesos directos.
4. **Distribuir rotacion de twist en cadena, no en hueso aislado**. *Problema*: C2. *Info*: cadena twist, pesos/ratios, eje. *Evidencia*: ForeArm_Twist aislado maxDisp 13.76.
5. **Detectar y advertir influencias compartidas cross-region**. *Problema*: C3. *Info*: co-influencias, umbral. *Evidencia*: Clavicle comparte con Spine2/Neck.
6. **Validar matrices/TRS antes de aplicar**. *Problema*: deformaciones numericas/shear. *Info*: finitud, ortogonalidad, det, round-trip. *Evidencia*: ReferencePose ya rechaza TRS invalidos.
7. **Calcular y exponer impacto de desplazamiento**. *Problema*: offset "pequeno" puede mover muchas regiones. *Info*: metricas de vertices movidos/max/avg. *Evidencia*: diag2/diag3.
8. **Proveer restauracion y verificacion de integridad**. *Problema*: evitar corrupcion de estado. *Info*: hashes/comparacion de datos originales. *Evidencia*: hash igual antes/despues.

## G. Limitaciones y cuestiones pendientes

- No se ejecuto `App.exe` (diagnostico por harness controlado). No hay capturas visuales; evidencia geometrica es numerica.
- No se mapearon nombres de mallas a partes anatomicas visibles; solo indices/contadores.
- No se probaron todos los ejes/angulos ni todos los huesos; casos seleccionados son representativos.
- Clasificacion semantica exacta de "twist" se basa en nombre+estructura+pesos; requiere confirmacion de perfil.
- No se evaluo comportamiento con animaciones activas, blending, o edicion en runtime de App.
- No se investigaron correcciones; solo diagnostico.

## H. Conclusion

- **Atribuibles a convenciones/configuracion del rig**: huesos anatomicos principales sin pesos directos (C1) y necesidad de distinguir deformadores/twist/auxiliares; ejes locales no intuitivos.
- **Atribuibles a distribucion de pesos/influencias compartidas**: deformacion localizada fuerte al rotar twist aislado (C2) y propagacion a torso/cuello desde clavicula (C3).
- **Requieren mas investigacion**: clasificacion automatica fiable de twist/aux, mapeo de ejes anatomicos por hueso, politica de distribucion de twist, y validacion visual en App para UX de manipulacion.

## Integridad

- Verificacion por hash determinista FNV-1a (NodeTable, RootNode, Skeleton+nameToIndex, BoneBindings/inverseBindMatrix, SkinWeights): antes `18372691230635225102`, despues de offset+build skinning+restore `18372691230635225102`, **iguales**.
- No se modificaron assets originales ni datos persistidos. No se implementaron SkeletonProfile/Deformation/retargeting/correcciones automaticas. No se altero comportamiento del motor.

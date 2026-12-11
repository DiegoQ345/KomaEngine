# 08-175AK — Auditoría de jerarquía y espacios de transformación (Yanagi)

## Trabajo realizado

- Revisados: `Docs/Diagnostics/08-175AJ_Runtime_Transform_Audit.md`, `Docs/Diagnostics/08-175AI_Yanagi_SkeletonProfile_Runtime_Audit.md`, `Engine/Assets/Import/ModelImporter.cpp` (ToGLM + flags Assimp + construcción de nodos), `Engine/Core/Application.cpp` (construcción de arrays DFS/globals de la demo 08-175Y).
- Inspección FBX con Assimp (mismos flags que el importer: `Triangulate|GenNormals|JoinIdenticalVertices|CalcTangentSpace|ValidateDataStructure|PopulateArmatureData`) mediante herramienta temporal local (`_tmp_diag_175ak.cpp`, compilada y eliminada). Modelo: `Assets/Models/Yanagi/Yanagi.fbx`.
- Verificación runtime (temporal, eliminada) en demo `KOMA_RIGID_ATTACHMENT_DEMO=1` para volcar `raY.globals` (DFS desde `characterModel->RootNode`, bind locals) de los nodos 11/55/59 y sus cadenas.

## Hallazgos

### Jerarquía / globals FBX (Assimp) — coherentes

Cadena compartida:
`RootNode -> Avatar_Female_Size03_Yanagi -> Bip001 -> Bip001 Pelvis -> Bip001 Spine -> Bip001 Spine1 -> Bip001 Spine2 -> Bip001 R Clavicle -> Bip001 R UpperArm -> Bip001 R Forearm -> Bip001 R Hand`

| Nodo | Global FBX (T / S) | Nota |
|---|---|---|
| `Avatar_Female_Size03_Yanagi` | `T=(0,0,0) S=(100,100,100)` rot X -90° | origen de la escala 100 |
| `Bip001` | `T=(0,96.0787,-1.12378) S=(100,100,100)` | coloca el esqueleto en altura ~96 (cm modelo) |
| `Bip001 Pelvis` (idx cadena 3) | `T=(0,96.0787,-1.12378) S=(100,100,100)` | coherente con Bip001 |
| `Bip001 Spine2` | `T=(0.000043,122.307,1.48246) S=(100,100,100)` | sobre pelvis, cerca del torso |
| `Bip001 R Hand` | `T=(-40.1077,102.996,-4.98275) S=(100,100,100)` | cerca del cuerpo, coherente |

No hay duplicados de nombres (`Bip001 Pelvis/Spine2/R Hand/Bip001/Avatar...` = 1). Las globals acumuladas son coherentes entre sí (misma rama).

### Globals engine (DFS bind locals, demo 08-175Y) — coinciden con FBX

Dump runtime de `raY.globals` (calculados de `node.LocalTransform` en DFS del `RootNode` importado):

| Nodo | idx (DFS demo) | globalPos (engine) | vs FBX |
|---|---:|---|---|
| `Bip001 Pelvis` | 11 | `(0.000000,96.078682,-1.123785)` | **coincide** |
| `Bip001 Spine2` | 55 | `(0.000043,122.307434,1.482455)` | **coincide** |
| `Bip001 R Hand` | 59 | `(-40.107750,102.996262,-4.982749)` | **coincide** |

Cadena de padres (índices) confirmada igual a FBX: `59<-58<-57<-56<-55(Spine2)<-53<-46<-11(Pelvis)<-10<-9<-0`.

### Contraste con 08-175AJ (runtime, síntoma)

En 08-175AJ, `EvaluateSocketGlobalTransform` (mismo contexto `nodeNames/nodeParents/nodeGlobalMatrices=&raY.globals`) devolvió para:
- hand.right (node 59): `socketGlobal T=(-40.108,102.996,-4.983)` (correcto)
- back (node 55): `socketGlobal T=(-1200.001,295.922,986.295)` (incorrecto, lejos)
- hip (node 11): `socketGlobal T=(-1000.001,104.649,-501.048)` (incorrecto, lejos)
`expectedWorld == actualWorld` (diff 0) y escala final 0.01 en los 3: la matemática de `RigidAttachment` aplicó fielmente esos globals.

## Diagnóstico

- **Hecho demostrado:** los datos de origen (FBX) y la jerarquía/globals bind-pose importadas por el engine son coherentes y correctos para Pelvis/Spine2/R Hand. El importer copia estructura/locales Assimp (ToGLM) y la acumulación DFS produce los mismos globals que FBX.
- **Hecho demostrado:** el síntoma visual de 08-175AJ proviene de globals incorrectos usados en la evaluación de sockets para Pelvis/Spine2 (posiciones a ~10-12 m), mientras R Hand fue correcto; `RigidAttachment` no introduce el error (diff 0).
- **Discrepancia abierta (no demostrada en causa):** esos globals incorrectos no están presentes en los bind-locals/globals calculados del modelo (que sí son correctos). No se reprodujo el estado incorrecto en la verificación posterior; por tanto **no está demostrada** la fuente exacta de la mutación/selección errónea de globals en el escenario de 08-175AJ (p. ej. contexto/globals no correspondientes al estado esperado en el momento de evaluación, o diferencia de ruta de ejecución). Se descarta como origen: FBX, importación Assimp, estructura de nodos, o cálculo de bind-pose.

## Estado

- Archivos modificados: ninguno (instrumentación temporal añadida/eliminada; fuente final sin cambio funcional).
- Archivos creados: `Docs/Diagnostics/08-175AK_Yanagi_Transform_Hierarchy_Audit.md` (este informe).
- Archivos temporales creados y eliminados: `_tmp_diag_175ak*`, `_demo_ak*`, `_patch*.py`, `_revert2.py`.
- Build/CTest: `cmake --build --preset windows-debug` OK; `ctest --test-dir build/debug --output-on-failure` **100% (41/41)**.
- Datos originales de Yanagi: **intactos** (FBX no modificado; sin cambios de importer/rig/huesos/pesos/bind pose).
- Commits: **ninguno**.

## Siguiente paso sugerido (diagnóstico, no corrección)

Instrumentar en la ruta real de cambio de socket (teclas 1/2/3 en runtime, no solo init) el puntero/contenido de `NodeGlobalMatrices` usado y los globals de idx 11/55/59 en el momento exacto de la evaluación, para confirmar si el contexto apunta a un buffer distinto o si los valores fueron sobreescritos. No implementar corrección hasta aislarlo.
# 08-139 — Evaluación y elección de backend externo de estimación de pose

## 1. Hardware

### Especificaciones verificadas (medido)

| Campo | Valor | Fuente |
|---|---|---|
| Sistema operativo | Microsoft Windows 10 Pro 10.0.19045 | `Get-CimInstance Win32_OperatingSystem` |
| RAM física | 17,098,547,200 bytes (~15.93 GiB) | `Get-CimInstance Win32_ComputerSystem` |
| GPU | NVIDIA GeForce RTX 2060, 6144 MiB VRAM | `nvidia-smi` |
| Driver NVIDIA | 595.79 | `nvidia-smi` |
| CUDA (driver) | 13.2 | `nvidia-smi` |
| VRAM en uso al inicio | ~1253 MiB / 6144 MiB (estado del sistema) | `nvidia-smi` |

### Entorno Python (no modificado globalmente)

| Componente | Valor observado | Nota |
|---|---|---|
| Python launcher | `py -0p` muestra 3.14, 3.12, 3.11, 3.10 | Instalaciones existentes, no modificadas |
| Python MediaPipe | 3.12 (venv aislado temp) | `...\koma-08139\venvs\mediapipe` |
| Python MMPose | 3.10 (venv aislado temp) | `...\koma-08139\venvs\mmpose` |
| ffmpeg/ffprobe global | No encontrado en PATH | Metadata con OpenCV |

### Restricciones respetadas

- No se alteraron drivers NVIDIA ni instalaciones globales de Python.
- No se instalaron dependencias en MSYS2 UCRT64 ni en dependencias C++ del motor.
- Entornos externos en `C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\...`
- No se usaron servicios de pago ni GPUs externas. No se usó Colab para declarar compatibilidad local.

## 2. Vídeo de referencia

Ver `Test_Video_Metadata.md`. Mismo archivo para todas las ejecuciones.

| Campo | Valor |
|---|---|
| Archivo | `pexels_4767084_jumping_jacks.mp4` |
| Procedencia | Pexels, Gustavo Fring — https://www.pexels.com/video/woman-doing-jumping-jacks-outdoors-4767084/ |
| Licencia | Pexels License (verificable) |
| Duración | 6.473 s |
| Resolución | 3840x2160 |
| FPS | 29.97002997002997 |
| Códec | h264 |
| Frames | 194 |
| Tamaño | 17,221,957 bytes |

## 3. Herramientas evaluadas

### 3.1 MediaPipe Pose Landmarker (ejecutado)

| Campo | Valor | Tipo |
|---|---|---|
| Versión paquete | `mediapipe==1.2.3` | Medido |
| Repo oficial | https://github.com/google-ai-edge/mediapipe | Documentado |
| Licencia código | Apache 2.0 | Documentado |
| Licencia modelos | Términos MediaPipe Models/Google; verificar antes de redistribuir | Documentado |
| Modelos probados | lite/full/heavy `.task` (5.5/9.0/29.2 MiB) | Medido |
| Dependencias | mediapipe, opencv, numpy, flatbuffers, absl-py, etc. | Medido |
| Instalación | pip en venv Windows, simple | Medido |
| Estado | **Ejecutado sobre vídeo de referencia** | Medido |

### 3.2 MMPose + MotionBERT (human3d) (ejecutado)

| Campo | Valor | Tipo |
|---|---|---|
| Versión mmpose | `1.3.2` | Medido |
| Repo oficial | https://github.com/open-mmlab/mmpose | Documentado |
| Licencia código | Apache-2.0 (OpenMMLab) | Documentado |
| Licencia checkpoints | OpenMMLab/upstream; verificar antes de redistribuir | Documentado |
| Pipeline alias `human3d` | Detector RTMDet-m + 2D RTMPose-m + 3D lifter MotionBERT (PoseLifter, H36M, 17 kps) | Medido/Documentado |
| Config 3D | `motionbert_dstformer-ft-243frm_8xb32-120e_h36m.py` | Medido |
| Checkpoints | `motionbert_ft_h36m-d80af323_20230531.pth`, `rtmpose-m_simcc-body7_pt-body7_420e-256x192-e48f03d0_20230504.pth`, `rtmdet_m_8xb32-100e_coco-obj365-person-235e8209.pth` | Medido |
| Dependencias clave | torch 2.1.2+cu121, mmengine 0.10.7, mmcv 2.1.0, mmdet 3.3.0, numpy 1.26.4, opencv-python 4.10.0.84 | Medido |
| Instalación | Compleja en Windows; mmcv requirió wheel compatible con torch; conflictos numpy/opencv; chumpy `--no-build-isolation` | Medido |
| Estado | **Ejecutado sobre vídeo de referencia** (CPU y GPU) | Medido |

### 3.3 4D-Humans / HMR2 (no ejecutado)

| Campo | Valor | Tipo |
|---|---|---|
| Repo | https://github.com/shubham-goel/4D-Humans | Documentado |
| Licencia código | MIT | Documentado |
| Licencia modelos/SMPL | SMPL requiere registro; checkpoints HMR2 verificar términos | Documentado |
| Estado | No ejecutado; bloqueado por SMPL + deps (Detectron2/PHALP) | Medido |

### 3.4 WHAM (no ejecutado)

| Campo | Valor | Tipo |
|---|---|---|
| Repo | https://github.com/yohanshin/WHAM | Documentado |
| Licencia código | MIT | Documentado |
| Licencia modelos/SMPL | SMPL/SMPLify registro obligatorio | Documentado |
| Estado | No ejecutado; bloqueado por SMPL + deps (DPVO/DROID-SLAM/ViTPose) | Medido |

## 4. Resultados experimentales

### 4.1 MediaPipe Pose Landmarker (real)

Entorno: Python 3.12, mediapipe 1.2.3, Windows 10, RTX 2060 6GB. GPU delegate no disponible en wheel probado. CPU execution.

| Modelo | Frames proc. | Detectados | Sin det. | Errores | Init s | Infer s | Total s | s/frame | FPS eff | Pico RSS | VRAM pico (nvidia-smi global) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Lite CPU | 194 | 194 | 0 | 0 | 0.1660 | 12.0548 | 12.6903 | 0.06214 | 16.0932 | ~584 MiB | ~1.23 GiB |
| Full CPU | 194 | 194 | 0 | 0 | 0.1751 | 14.0802 | 14.9139 | 0.07258 | 13.7783 | ~604 MiB | ~1.04 GiB |
| Heavy CPU | 194 | 194 | 0 | 0 | 0.2287 | 33.4931 | 34.3116 | 0.17264 | 5.7922 | ~662 MiB | ~1.20 GiB |
| Lite GPU attempt | 0 | 0 | 0 | 1 | 0.0461 | 0.0 | 0.0461 | - | - | ~83 MiB | ~1.04 GiB |

Error GPU: `GPU processing is disabled in build flags / Request the CPU accelerator instead`.

Calidad observada: 33 landmarks, normalized + world landmarks, visibility/presence, timestamps. 3D monocular estimada, sin rotaciones articulares.

### 4.2 MMPose + MotionBERT human3d (real)

Entorno: Python 3.10 venv aislado, torch 2.1.2+cu121, mmcv 2.1.0, mmdet 3.3.0, mmpose 1.3.2, RTX 2060. Mismo vídeo 194 frames.

| Modo | Frames proc. | Detectados | Sin det. | Errores | Init s | Infer s | Total s | s/frame | FPS eff | Pico RSS | VRAM pico (nvidia-smi global) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| CPU | 194 | 194 | 0 | 0 | 2.8490 | 286.3075 | 298.3801 | 1.47581 | 0.67759 | ~1.54 GiB | ~3.87 GiB* |
| CUDA GPU | 194 | 194 | 0 | 0 | 3.5611 | 33.8656 | 46.9203 | 0.17456 | 5.7285 | ~1.81 GiB | ~5.08 GiB* |

\* VRAM global muestreada por nvidia-smi; no aislada por proceso. GPU CPU-run VRAM no implica uso GPU del modelo. GPU run usó CUDA y cupo en 6GB con margen limitado.

Salida observada: 17 keypoints H36M por frame, `keypoints` (17,3), `keypoint_scores` (17). Root observado con x=0,y=0,z variable. Sin rotaciones articulares. Sin timestamps explícitos en JSON (derivables por frame index/FPS). keypoint_scores observados como 1.0 en muestra.

### 4.3 4D-Humans / WHAM

No ejecutados. Bloqueos: registro/licencia SMPL/SMPLify, dependencias complejas (Detectron2/PHALP/DPVO/DROID-SLAM), viabilidad Windows no verificada. Sin resultados inventados.

## 5. Tabla comparativa

Leyenda: **M**=medido, **D**=documentado, **E**=estimación/inferencia, **N/V**=no verificado.

| Criterio | MediaPipe Pose Landmarker | MMPose human3d (MotionBERT) | 4D-Humans / HMR2 | WHAM |
|---|---|---|---|---|
| Salida 3D | M: 33 landmarks; world + normalized | M: 17 joints H36M 3D; keypoint_scores | D: SMPL mesh/pose/shape, tracklets | D: SMPL motion local/world-grounded |
| Topología | D/M: 33 BlazePose | M: 17 H36M (root, hips,knees,feet,spine,thorax,neck_base,head,shoulders,elbows,wrists) | D: SMPL 24 joints + mesh | D: SMPL |
| Coordenadas | D/M: normalized image; world en metros, origen caderas | M: x,y,z float; root x=y=0 observado; convención root-relative probable; unidades no explícitas en salida | D: SMPL/cámara; requiere conversión | D: local/world; SLAM posible |
| Temporalidad | M: timestamps por frame; 194/194 detectados | M: secuencia procesada frame a frame por inferencer; 194/194 detectados; timestamps no explícitos en JSON (derivables) | D: tracking temporal PHALP | D: secuencial, world-grounded |
| Formato | M: API -> JSON/JSONL; preview mp4 | M: predicciones JSONL (keypoints,keypoint_scores); preview mp4 | D: pkl, renders | D: pkl/npz, renders |
| Licencia código | D: Apache-2.0 | D: Apache-2.0 | D: MIT | D: MIT |
| Licencia modelos | D: MediaPipe terms; verificar | D: OpenMMLab/upstream checkpoints; verificar | D: SMPL registro + checkpoints | D: SMPL/SMPLify registro + checkpoints |
| Instalación | M: simple pip en Windows | M: compleja (mmcv/torch ABI, numpy/opencv conflicts, chumpy) | D: compleja, Linux-friendly | D: compleja, deps SLAM |
| Hardware medido | M: CPU OK; GPU delegate no disponible en build | M: CPU OK (0.68 fps); GPU CUDA OK (5.73 fps, ~5.08 GiB VRAM global) | N/V | N/V |
| Rendimiento (194 frames,4K) | M: Full CPU 13.78 fps eff | M: GPU 5.73 fps eff; CPU 0.68 fps eff | N/V | N/V |
| Estabilidad | M: 0 errores, 0 pérdidas | M: 0 errores, 0 pérdidas | N/V | N/V |
| Integración MotionIO | E: alta para MVP posiciones+timestamps+confianza; mapping 33->SemanticRole necesario; sin rotaciones | E: viable para posiciones 3D H36M->SemanticRole; requiere definir unidades/ejes/root; sin rotaciones; pipeline pesado | E: rica pero bloqueada por SMPL/deps | E: rica world/local pero bloqueada |
| Limitaciones | M/D: 3D monocular estimada; sin rotaciones; oclusiones/profundidad | M/D: root-relative/convención no explícita en salida; CPU lento; instalación frágil; sin rotaciones; VRAM ajustada en GPU | D/N/V: SMPL, deps, Windows | D/N/V: SMPL, SLAM, deps |

## 6. Compatibilidad con MotionIO

Referencia: `Engine/Animation/MotionClip.hpp`, `MotionValidation.hpp`, `Engine/MotionIO/IMotionSourceAdapter.hpp`, `IMotionExtractionBackend.hpp`, `MotionAdapterRegistry.hpp`. No se modificó código de producción.

### 6.1 MediaPipe

| Aspecto | Evaluación |
|---|---|
| Backend | `IMotionExtractionBackend` ejecuta MediaPipe sobre vídeo; produce JSONL intermedio. |
| Intermedio | JSONL por frame: timestamp_ms, landmarks normalizados, world_landmarks, visibility/presence, metadata modelo/coordenadas. |
| Adapter | `IMotionSourceAdapter` mapea landmarks seleccionados a `SemanticRole` y construye `MotionClip`. |
| Convertible directo | Timestamps, posiciones 3D (world landmarks, metros, origen caderas según doc MediaPipe), confianza (visibility/presence), metadata coordenadas/unidades declarable con cuidado. |
| Pérdida | Landmarks 2D si no se guardan, faciales/manos no usados, sin rotaciones óseas. |
| Pendiente | Mapeo 33->SemanticRole, convención ejes/handedness, filtrado temporal, política de confianza, root motion. |

### 6.2 MMPose human3d

| Aspecto | Evaluación |
|---|---|
| Backend | `IMotionExtractionBackend` ejecuta MMPoseInferencer pose3d=human3d en proceso Python aislado. |
| Intermedio | JSONL/NPZ: frame index, timestamp derivado, 17 keypoints 3D, keypoint_scores, metadata modelo/config/unidades/ejes (con unknown donde aplique). |
| Adapter | `IMotionSourceAdapter` mapea H36M 17 joints a `SemanticRole` KomaEngine. |
| Convertible directo | Posiciones 3D por joint, timestamps derivados, confianza (si se valida semántica de score). |
| Pérdida | 2D intermedio, bbox detección, detalles pipeline, sin rotaciones. |
| Pendiente | Confirmar/normalizar unidades y ejes (root-relative x,y observado), mapping H36M->SemanticRole, manejo root/z, esquema intermedio seguro, coste de runtime pesado. |

## 7. Decisión

### Backend elegido

**MediaPipe Pose Landmarker (Full CPU como default recomendado; Lite para bajo coste, Heavy solo si se justifica)** como backend principal para la primera integración real en MotionIO.

### Justificación

1. **Ejecución real en hardware objetivo**: ambos ejecutados sobre el mismo vídeo. MediaPipe CPU Full 13.78 fps eff, 0 errores, 194/194; MMPose GPU 5.73 fps eff, 0 errores, 194/194, pero CPU 0.68 fps y setup complejo.
2. **Instalación/mantenimiento**: MediaPipe pip simple en Windows; MMPose requirió resolver incompatibilidades mmcv/torch/numpy/opencv y es frágil.
3. **Salida utilizable para MotionIO MVP**: MediaPipe entrega world landmarks en metros con origen caderas documentado por proveedor, timestamps y visibilidad/presence, mapeables a `MotionClip` con posiciones/confianza. MMPose entrega 17 joints útiles pero convención de unidades/ejes/root no explícita en la salida observada; requiere normalización adicional antes de adapter.
4. **Recursos**: MediaPipe CPU bajo RSS (~604 MiB). MMPose GPU usable en 6GB pero con margen ajustado (~5.08 GiB global muestreado) y CPU muy lento.
5. **Licencia**: ambos código Apache-2.0; checkpoints/modelos requieren verificación de términos antes de redistribución/integración.

### Alternativa secundaria

**MMPose human3d (MotionBERT)** como alternativa secundaria para casos donde la topología H36M 17 joints y el lifting 3D temporal sean preferibles, ejecutado preferentemente en GPU, tras fijar convención de unidades/ejes/root y empaquetado de entorno aislado.

### Candidatos no ejecutados

4D-Humans y WHAM: investigados, no ejecutados por bloqueo SMPL/SMPLify y dependencias complejas. No descartados por calidad teórica, pero **no compatibles verificados** en este hardware/flujo actual.

## 8. Archivos de ejemplo

### MediaPipe
- `MediaPipe/preview.mp4`
- `MediaPipe/sample_output.json`
- `MediaPipe/metrics_full_cpu.json`, `metrics_lite_cpu.json`, `metrics_heavy_cpu.json`, `metrics_lite_gpu_attempt.json`
- `MediaPipe/run_full_cpu/{metrics.json,sample_output.json}`
- `MediaPipe/run_lite_cpu/{metrics.json,sample_output.json}`
- `MediaPipe/run_heavy_cpu/{metrics.json,sample_output.json}`
- `MediaPipe/run_lite_gpu/{metrics.json,sample_output.json}`

### MMPose
- `MMPose/notes.md`
- `MMPose/metrics.json` (CPU), `MMPose/metrics_cpu.json`, `MMPose/metrics_gpu.json`
- `MMPose/sample_output.json`
- `MMPose/preview.mp4`
- `MMPose/run/raw_output.jsonl`
- `MMPose/run/execution_log_cpu.txt`, `MMPose/run/execution_log_gpu.txt`

### 4D-Humans / WHAM
- `4D-Humans/{notes.md,metrics.json}`
- `WHAM/{notes.md,metrics.json}`

## 9. Limitaciones

- 4D-Humans y WHAM no ejecutados (SMPL/deps). La comparación experimental directa con ellos queda pendiente.
- MediaPipe GPU delegate no disponible en el wheel Windows probado.
- MMPose CPU muy lento (0.68 fps); GPU viable pero VRAM ajustada en 6GB (medición global).
- MMPose unidades/ejes/root no explícitos en salida observada; no asumir coordenadas de mundo.
- keypoint_scores MMPose observados como 1.0 en muestra; semántica real debe confirmarse.
- Mediciones VRAM por `nvidia-smi` global, no aisladas por proceso.
- No se implementaron adapters reales, conversión MotionClip, retargeting ni integración en KomaEngine.
- Checkpoints/modelos externos no incluidos en repo.

## 10. Estado

**COMPLETADA**

Se ejecutaron al menos dos herramientas sobre el mismo vídeo de referencia: MediaPipe Pose Landmarker (CPU Lite/Full/Heavy, intento GPU documentado) y MMPose human3d/MotionBERT (CPU y GPU). Resultados, métricas, muestras y previews guardados. Se actualizó la comparación y la decisión con evidencia medida/documentada.

**Sin commits.**

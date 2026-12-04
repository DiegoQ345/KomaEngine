# MMPose + MotionBERT (human3d) — Evaluación 08-139.1

## Estado

**Ejecutado sobre el vídeo de referencia** (CPU y GPU). Ejecución completa 194/194 frames, 0 errores.

## Auditoría / instalación

- **Repo oficial**: https://github.com/open-mmlab/mmpose
- **Docs**: https://mmpose.readthedocs.io/en/latest/user_guides/inference.html
- **Entorno aislado**: `C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\venvs\mmpose` (Python 3.10, fuera del repo). No se modificó MSYS2 UCRT64, Python global, ni deps de KomaEngine.
- **Instalación (separada de inferencia)**: torch/torchvision cu121, openmim, mmengine, mmcv 2.1.0 (wheel index torch2.1/cu121), mmdet 3.3.0, mmpose 1.3.2. Se encontró incompatibilidad mmcv 2.1.0+torch 2.4.1 (DLL load failed); se resolvió usando torch 2.1.2+cu121. chumpy 0.70 requirió `--no-build-isolation`. mmpose reinstaló numpy/opencv; se fijó `numpy==1.26.4` y `opencv-python==4.10.0.84` por compatibilidad con torch 2.1.2/mmcv.
- **Incidencia de visualización**: MMPose visualizer 3D falló con matplotlib 3.10.9 (`FigureCanvasAgg.tostring_rgb` removido). No se modificó repo; se generó preview custom con matplotlib Agg (`buffer_rgba`) desde `raw_output.jsonl`.

## Versiones exactas (medido, pip freeze)

| Paquete | Versión |
|---|---|
| Python | 3.10 (venv) |
| torch | 2.1.2+cu121 |
| torchvision | 0.16.2+cu121 |
| mmengine | 0.10.7 |
| mmcv | 2.1.0 |
| mmdet | 3.3.0 |
| mmpose | 1.3.2 |
| numpy | 1.26.4 |
| opencv-python | 4.10.0.84 |
| scipy | 1.15.3 |
| xtcocotools | 1.14.3 |
| chumpy | 0.70 |

## Licencias (documentado; verificar antes de redistribución)

| Componente | Licencia | Nota |
|---|---|---|
| MMPose código | Apache-2.0 (OpenMMLab) | Verificar archivo LICENSE del repo/paquete usado |
| MMEngine/MMCV/MMDet | Apache-2.0 (OpenMMLab, típico) | Verificar por paquete |
| MotionBERT checkpoint (`motionbert_ft_h36m-d80af323_20230531.pth`) | Verificar términos OpenMMLab/modelo upstream | No redistribuido en repo |
| RTMPose-m checkpoint (`rtmpose-m_simcc-body7_pt-body7_420e-256x192-e48f03d0_20230504.pth`) | Verificar términos OpenMMLab | No redistribuido |
| RTMDet-m checkpoint (`rtmdet_m_8xb32-100e_coco-obj365-person-235e8209.pth`) | Verificar términos OpenMMLab | No redistribuido |
| Datasets upstream (H36M/COCO/body7) | Licencias/condiciones propias | No usados directamente; checkpoints preentrenados |

## Pipeline ejecutado

Alias `human3d` (MMPoseInferencer, pose3d="human3d", confirmado por docs y ejecución):

- **Detector**: RTMDet-m (`rtmdet_m_8xb32-100e_coco-obj365-person-235e8209.pth`)
- **2D pose**: RTMPose-m (`rtmpose-m_simcc-body7_pt-body7_420e-256x192-e48f03d0_20230504.pth`, TopdownPoseEstimator)
- **3D lifter**: MotionBERT PoseLifter (`motionbert_dstformer-ft-243frm_8xb32-120e_h36m.py`, `motionbert_ft_h36m-d80af323_20230531.pth`)

## Comando / ejecución

Vídeo: `Docs/Diagnostics/08-139/reference/pexels_4767084_jumping_jacks.mp4` (mismo hash/archivo, 194 frames, 3840x2160, 29.97fps, h264).

Script de ejecución: `C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\runs\run_mmpose.py` (fuera del repo). Lógica: `MMPoseInferencer(pose3d="human3d", device=cpu|cuda)`, iteración sobre generador, guardado de `raw_output.jsonl`, métricas y muestreo RSS/nvidia-smi.

- CPU: `python run_mmpose.py --video <same.mp4> --out Docs/Diagnostics/08-139/MMPose --device cpu`
- GPU: `python run_mmpose.py --video <same.mp4> --out <temp> --device cuda` (métricas copiadas a `metrics_gpu.json`)

## Métricas

### CPU (medido)

| Métrica | Valor |
|---|---:|
| frames_processed | 194 |
| frames_detected | 194 |
| frames_without_detection | 0 |
| errors_count | 0 |
| init_seconds | 2.8490 |
| inference_seconds | 286.3075 |
| total_seconds | 298.3801 |
| avg_seconds_per_frame | 1.47581 |
| effective_fps | 0.67759 |
| peak_rss_bytes | 1,654,370,304 (~1.54 GiB) |
| peak_vram_bytes | 4,159,700,992 (~3.87 GiB, **muestra global nvidia-smi**, no aislada; ejecución CPU) |

### GPU CUDA RTX 2060 (medido)

| Métrica | Valor |
|---|---:|
| frames_processed | 194 |
| frames_detected | 194 |
| frames_without_detection | 0 |
| errors_count | 0 |
| init_seconds | 3.5611 |
| inference_seconds | 33.8656 |
| total_seconds | 46.9203 |
| avg_seconds_per_frame | 0.17456 |
| effective_fps | 5.7285 |
| peak_rss_bytes | 1,945,411,584 (~1.81 GiB) |
| peak_vram_bytes | 5,455,740,928 (~5.08 GiB, **muestra global nvidia-smi**, no aislada) |

**Nota VRAM**: muestreo global del sistema con `nvidia-smi`; incluye uso de escritorio/otros procesos. No es aislamiento estricto por proceso. GPU run cabió en RTX 2060 6GB en esta prueba, pero el margen es limitado.

## Estructura de salida 3D (observado)

- Por frame: `frame_index`, `detected`, `num_persons`, `persons[]`.
- Por persona: `keypoints` shape (17,3), `keypoint_scores` shape (17,).
- **17 keypoints H36M**: `root, right_hip, right_knee, right_foot, left_hip, left_knee, left_foot, spine, thorax, neck_base, head, left_shoulder, left_elbow, left_wrist, right_shoulder, right_elbow, right_wrist`.
- **Coordenadas**: observadas como x,y,z float. Root en muestras tiene `x=0, y=0, z variable` (p.ej. frame 0: `[0,0,0.721...]`, frame 100: `[0,0,0.645...]`), lo que sugiere salida root-relative en x/y con componente z relativa/profundidad según convención del modelo. **No asumir unidades absolutas ni coordenadas de mundo** sin verificación adicional de la convención MotionBERT/H36M.
- **Unidades**: no documentadas explícitamente en salida; no inferidas.
- **Rotaciones articulares**: no presentes (solo posiciones 3D de keypoints).
- **Timestamps**: no incluidos explícitamente en el JSON por frame; se pueden derivar del índice de frame y FPS del vídeo fuente.
- **Confianza**: `keypoint_scores` presentes; en muestra observada todos 1.0 (documentar como observado, no generalizar).
- **Continuidad temporal**: 194/194 frames detectados, sin huecos en esta ejecución.

## Compatibilidad MotionIO (futuro, no implementado)

- **Backend**: `IMotionExtractionBackend` ejecutaría MMPose human3d (proceso Python aislado) sobre vídeo y produciría archivo intermedio (JSONL/NPZ) con keypoints 3D, scores, frame index/timestamp, metadata de modelo/coords.
- **Adapter**: `IMotionSourceAdapter` leería intermedio y mapearía 17 H36M keypoints a `SemanticRole`/`MotionClip`.
- **Directamente representable**: posiciones articulares 3D (`HasJointPositions`), timestamps derivados, confianza si se considera fiable, metadata de coordenadas con estado unknown/parcial donde no esté documentado.
- **Se perdería**: salida 2D intermedia, detecciones bbox, params internos, visualización.
- **Pendiente**: mapeo H36M->SemanticRoles Koma, convención de ejes/unidades/root, decisión sobre root-relative vs world, normalización de confianza, esquema intermedio seguro (evitar pickle).

## Limitaciones

- Solo 1 persona evaluada; vídeo 4K; rendimiento CPU bajo (0.68 fps).
- VRAM global muestreada, no aislada por proceso.
- Unidades/ejes no confirmados formalmente desde metadata de salida; no asumir world coords.
- No rotaciones articulares.
- Preview custom (no visualizer oficial MMPose) por incompatibilidad matplotlib API en temp env.
- No se comparó ground truth.
- Checkpoints/modelos no incluidos en repo; descargados a cache fuera del repo.

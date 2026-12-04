# 08-139 — Evaluación de backend externo de estimación de pose

## Estado

**COMPLETADA** — Se ejecutaron dos herramientas sobre el mismo vídeo de referencia: MediaPipe Pose Landmarker y MMPose human3d (MotionBERT). 4D-Humans/HMR2 y WHAM permanecen investigados pero no ejecutados por bloqueos de licencia SMPL/SMPLify y dependencias.

## Contenido

- `Decision_Report.md` — informe principal, comparación y decisión.
- `Test_Video_Metadata.md` — metadata del vídeo de referencia.
- `reference/pexels_4767084_jumping_jacks.mp4` — vídeo de referencia (Pexels, licencia verificable).
- `MediaPipe/` — salidas reales, métricas y preview.
- `MMPose/` — salidas reales, métricas, preview, raw JSONL y logs.
- `4D-Humans/` — notas/estado bloqueado.
- `WHAM/` — notas/estado bloqueado.

## Resumen

| Herramienta | Ejecutada sobre vídeo de referencia | Estado |
|---|---:|---|
| MediaPipe Pose Landmarker | Sí (CPU Lite/Full/Heavy; GPU delegate no disponible en wheel) | OK |
| MMPose human3d (MotionBERT) | Sí (CPU y CUDA GPU) | OK |
| 4D-Humans / HMR2 | No (SMPL + deps) | Bloqueado |
| WHAM | No (SMPL/SMPLify + deps) | Bloqueado |

**Decisión**: MediaPipe Pose Landmarker como backend principal provisional para primer adapter MotionIO (posiciones/timestamps/confianza, instalación simple). MMPose human3d como alternativa secundaria (3D lifting H36M, mejor en GPU, requiere normalización de ejes/unidades/root).

# 4D-Humans / HMR2 — Evaluación 08-139

## Estado

**No ejecutado sobre el vídeo de referencia.**

## Investigación realizada

- Repositorio oficial: https://github.com/shubham-goel/4D-Humans
- Paper: Goel et al., "Humans in 4D: Reconstructing and Tracking Humans with Transformers", ICCV 2023.
- Licencia código: MIT (UC Regents, Shubham Goel) — `LICENSE.md` en repo.
- Clone superficial realizado en temp: `C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\repos\4D-Humans` (2026-12-03).

## Requisitos/dependencias (documentados)

- Python 3.10 recomendado.
- PyTorch.
- `pip install -e .[all]` o environment conda.
- Tracking vídeo: PHALP (`pip install git+https://github.com/brjathu/PHALP.git`).
- Modelo SMPL neutral requerido manualmente: `basicModel_neutral_lbs_10_207_0_v1.0.0.pkl` tras registro en SMPLify/SMPL.
- Checkpoints HMR2 descargados a `~/.cache/4DHumans` en primera ejecución.
- Detectron2/ViTDet usados en pipeline.

## Intento real en este equipo

- Se creó venv Python 3.10 aislado en temp: `C:\Users\Diego\AppData\Local\Temp\opencode\koma-08139\venvs\4dhumans`.
- No se completó instalación de dependencias pesadas (torch/detectron2/PHALP) por coste/tiempo y por bloqueo SMPL.
- Búsqueda de SMPL neutral en `C:\Users\Diego` y `G:\`: **no encontrado**.
- No se ejecutó `track.py` sobre el vídeo de referencia.

## Bloqueos

1. **SMPL**: requiere registro y aceptación de licencia; no redistribuible automáticamente. Sin este archivo, el demo no es ejecutable end-to-end.
2. **Windows**: Detectron2 y PHALP suelen ser más fiables en Linux; en Windows pueden requerir toolchain MSVC/CUDA específica.
3. **VRAM**: no medido; la viabilidad en RTX 2060 6GB queda **no verificada**.

## Compatibilidad MotionIO (estimación, no medida)

- Entrada: vídeo -> backend 4D-Humans/PHALP.
- Intermedio: tracklets `.pkl` (definir esquema seguro; evitar pickle sin confianza) o export JSON/NPZ.
- Adapter: extraer joints/pose SMPL a `MotionClip`; mapear a `SemanticRole`.
- Convertible: timestamps, posiciones 3D de joints, posible root; rotaciones SMPL requieren conversión cuidadosa.
- Pérdida: mesh, shape, renders.
- Pendiente: licencia SMPL, export seguro, conversión ejes/unidades, validación temporal.

"""
MAHDI BOARD DIAG - Off-Device SMD Component Detector Training Pipeline
Trains YOLOv8 on labeled macro smartphone PCB microscope tiles (640x640)
and exports FP16/FP32 ONNX weights with SHA-256 verification manifest.
Classes:
  0: CAPACITOR, 1: RESISTOR, 2: INDUCTOR, 3: DIODE, 4: IC_PMIC, 5: CONNECTOR, 6: TEST_POINT
"""
import argparse
import hashlib
import json
from pathlib import Path


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description="Train & export YOLOv8 SMD detector to ONNX")
    parser.add_argument("--data", required=True, help="Path to YOLO data.yaml")
    parser.add_argument("--epochs", type=int, default=80)
    parser.add_argument("--imgsz", type=int, default=640)
    parser.add_argument("--weights", default="yolov8m.pt")
    parser.add_argument("--out-dir", default="exported_models")
    args = parser.parse_args()

    from ultralytics import YOLO

    model = YOLO(args.weights)
    model.train(data=args.data, epochs=args.epochs, imgsz=args.imgsz, mosaic=1.0, fliplr=0.5, flipud=0.5)
    onnx_path = Path(model.export(format="onnx", imgsz=args.imgsz, opset=17, simplify=True))

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    target_onnx = out_dir / "pcb_smd_det_v1.onnx"
    target_onnx.write_bytes(onnx_path.read_bytes())

    manifest = {
        "model_id": "pcb_smd_det_v1",
        "input_size": [1, 3, args.imgsz, args.imgsz],
        "sha256": sha256_file(target_onnx),
        "classes": ["CAPACITOR", "RESISTOR", "INDUCTOR", "DIODE", "IC_PMIC", "CONNECTOR", "TEST_POINT"],
    }
    (out_dir / "model_manifest.json").write_text(json.dumps(manifest, indent=2))
    print(f"Exported {target_onnx} (SHA256: {manifest['sha256']})")


if __name__ == "__main__":
    main()

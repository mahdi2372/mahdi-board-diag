"""
Converts CSV boardview / netlist exports into verified MAHDI BOARD DIAG JSON packs
ready for import in DeviceDatabaseView -> 'Import Verified Board Pack JSON'.
"""
import argparse
import csv
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description="Convert CSV components/rails into MAHDI JSON pack")
    parser.add_argument("--components-csv", required=True)
    parser.add_argument("--rails-csv", default="")
    parser.add_argument("--source-ref", required=True, help="Verified schematic/boardview citation")
    parser.add_argument("--output", required=True)
    args = parser.parse_args()

    pack = {
        "source_doc_ref": args.source_ref,
        "power_rails": [],
        "nets": [],
        "components": [],
        "reference_measurements": [],
        "known_faults": [],
    }

    if args.rails_csv:
        with open(args.rails_csv, newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                pack["power_rails"].append({
                    "rail_name": row["rail_name"],
                    "rail_category": row.get("category", "UNKNOWN"),
                    "nominal_v": float(row["nominal_v"]) if row.get("nominal_v") else None,
                    "min_v": float(row.get("min_v", 0.0)),
                    "max_v": float(row.get("max_v", 0.0)),
                    "source_ic": row.get("source_ic", ""),
                    "epistemic_tier": "VERIFIED",
                    "source_doc_ref": args.source_ref,
                })

    seen_nets = set()
    with open(args.components_csv, newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            comp = {
                "designator": row["designator"],
                "comp_type": row.get("comp_type", "UNKNOWN"),
                "package_code": row.get("package_code", ""),
                "nominal_value": row.get("nominal_value", ""),
                "side": row.get("side", "TOP"),
                "bbox_x": float(row.get("norm_x", 0.0)),
                "bbox_y": float(row.get("norm_y", 0.0)),
                "bbox_w": float(row.get("norm_w", 0.02)),
                "bbox_h": float(row.get("norm_h", 0.02)),
                "epistemic_tier": "VERIFIED",
                "source_doc_ref": args.source_ref,
                "pins": [],
            }
            for pin_col in ("pin1_net", "pin2_net"):
                net = row.get(pin_col, "").strip()
                if net:
                    if net not in seen_nets:
                        seen_nets.add(net)
                        pack["nets"].append({"net_name": net, "epistemic_tier": "VERIFIED", "source_doc_ref": args.source_ref})
                    comp["pins"].append({
                        "pin_number": "1" if pin_col == "pin1_net" else "2",
                        "net_name": net,
                        "norm_x": comp["bbox_x"],
                        "norm_y": comp["bbox_y"],
                        "epistemic_tier": "VERIFIED",
                    })
            pack["components"].append(comp)

    Path(args.output).write_text(json.dumps(pack, indent=2), encoding="utf-8")
    print(f"Generated {args.output}: {len(pack['components'])} components, {len(pack['nets'])} nets")


if __name__ == "__main__":
    main()

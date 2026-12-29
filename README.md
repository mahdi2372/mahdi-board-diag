# MAHDI BOARD DIAG

**AI-Powered Mobile Motherboard Diagnostic & Analysis Workstation (Windows 10/11 x64)**

## Architectural Principle
`MAHDI BOARD DIAG` strictly separates **MEASURED** (calibrated hardware telemetry), **VERIFIED** (official/golden reference board data), **INFERRED** (AI vision & Bayesian fault hypotheses), and **UNKNOWN** (unmeasured or undocumented nodes). The application never simulates hardware readings or fabricates schematics.

## Key Subsystems
- **Desktop Host (`MAHDI_BOARD_DIAG.exe`)**: C++17, Win32, DirectX 11, Dear ImGui (Docking), ImPlot.
- **Hardware Interfaces**:
  - `MahdiPodV1Driver`: COBS + CRC-32C binary protocol over USB Serial / WinUSB (`STM32G474RET6` firmware in `firmware/stm32_diag_pod/`).
  - `ScpiPowerSupply`: Programmable SCPI bench PSU over COM/Serial (`config/scpi_profiles.json`).
  - `MfMicroscopeCapture`: Windows MediaFoundation live UVC trinocular microscope streaming.
  - `ThermalFrameCapture`: Radiometric UVC thermal camera decoder + thermal colormap overlay.
- **Database**: Embedded SQLite3 (WAL + FTS5) with provenance tracking across Samsung, Xiaomi, Redmi, POCO, Vivo, OPPO, Realme, OnePlus, and custom boards.
- **Vision & AI**: 4-Point DLT & FAST/BRIEF RANSAC Homography registration, dual-camera thermal alignment, and ONNX Runtime (`DirectML` + `CPU`) SMD inference loader.
- **Reporting**: Compressed PDF 1.4 diagnostic reports with embedded waveforms, board/thermal images, and SHA-256 verification digest.

## Building (Windows 10/11 + MSVC 2022)
Automated CI builds and publishes portable ZIP + installer artifacts via `.github/workflows/windows-release.yml`.
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64 -DORT_ROOT=third_party/onnxruntime
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

#include "report/PdfReportGenerator.hpp"
#include <zlib.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace mahdi::report {

namespace {
std::string EscapePdfText(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        if (c == '\\' || c == '(' || c == ')') {
            out.push_back('\\');
            out.push_back(static_cast<char>(c));
        } else if (c >= 32 && c <= 126) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back(' ');
        }
    }
    return out;
}

bool CompressZlib(const void* src, size_t len, std::vector<uint8_t>& dst) {
    uLongf bound = compressBound(static_cast<uLong>(len));
    dst.resize(bound);
    if (compress2(dst.data(), &bound, reinterpret_cast<const Bytef*>(src),
                  static_cast<uLong>(len), Z_BEST_COMPRESSION) != Z_OK) {
        return false;
    }
    dst.resize(bound);
    return true;
}

void DrawPixel(vision::ImageBuffer& img, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || x >= img.width || y < 0 || y >= img.height) return;
    const size_t i = (static_cast<size_t>(y) * img.width + x) * 4;
    img.rgba[i + 0] = r;
    img.rgba[i + 1] = g;
    img.rgba[i + 2] = b;
    img.rgba[i + 3] = 255;
}

void DrawLine(vision::ImageBuffer& img, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        DrawPixel(img, x0, y0, r, g, b);
        DrawPixel(img, x0, y0 + 1, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

struct PdfObject {
    int id = 0;
    std::string header;
    std::vector<uint8_t> stream;
};
} // namespace

vision::ImageBuffer PdfReportGenerator::RenderTelemetryChartImage(
    const std::vector<engines::TelemetryPoint>& timeline,
    int width,
    int height) {

    vision::ImageBuffer img;
    img.width = width;
    img.height = height;
    img.rgba.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 255);

    // Dark lab chart background (#0E141C)
    for (size_t i = 0; i < img.rgba.size(); i += 4) {
        img.rgba[i + 0] = 14;
        img.rgba[i + 1] = 20;
        img.rgba[i + 2] = 28;
        img.rgba[i + 3] = 255;
    }

    const int pad_l = 45, pad_r = 20, pad_t = 20, pad_b = 25;
    const int plot_w = width - pad_l - pad_r;
    const int plot_h = height - pad_t - pad_b;

    // Gridlines
    for (int g = 0; g <= 4; ++g) {
        const int gy = pad_t + (plot_h * g) / 4;
        DrawLine(img, pad_l, gy, pad_l + plot_w, gy, 36, 48, 64);
    }
    DrawLine(img, pad_l, pad_t, pad_l, pad_t + plot_h, 90, 110, 135);
    DrawLine(img, pad_l, pad_t + plot_h, pad_l + plot_w, pad_t + plot_h, 90, 110, 135);

    if (timeline.size() < 2) return img;

    double max_v = 5.0, max_i = 2.0;
    for (const auto& pt : timeline) {
        max_v = std::max(max_v, pt.voltage_v * 1.1);
        max_i = std::max(max_i, pt.current_a * 1.1);
    }

    const size_t n = timeline.size();
    for (size_t k = 0; k + 1 < n; ++k) {
        const int x0 = pad_l + static_cast<int>((k * plot_w) / (n - 1));
        const int x1 = pad_l + static_cast<int>(((k + 1) * plot_w) / (n - 1));

        const int vy0 = pad_t + plot_h - static_cast<int>(std::clamp(timeline[k].voltage_v / max_v, 0.0, 1.0) * plot_h);
        const int vy1 = pad_t + plot_h - static_cast<int>(std::clamp(timeline[k + 1].voltage_v / max_v, 0.0, 1.0) * plot_h);
        DrawLine(img, x0, vy0, x1, vy1, 0, 210, 160); // Teal Voltage

        const int iy0 = pad_t + plot_h - static_cast<int>(std::clamp(timeline[k].current_a / max_i, 0.0, 1.0) * plot_h);
        const int iy1 = pad_t + plot_h - static_cast<int>(std::clamp(timeline[k + 1].current_a / max_i, 0.0, 1.0) * plot_h);
        DrawLine(img, x0, iy0, x1, iy1, 245, 158, 11); // Amber Current
    }
    return img;
}

bool PdfReportGenerator::ExportPdf(const std::filesystem::path& output_pdf,
                                   const DiagnosticReportRequest& req,
                                   std::string& out_sha256_hex,
                                   std::string& out_err) {
    if (output_pdf.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(output_pdf.parent_path(), ec);
    }

    std::vector<PdfObject> objs;
    auto alloc_obj = [&](const std::string& header, std::vector<uint8_t> stream = {}) -> int {
        int id = static_cast<int>(objs.size()) + 1;
        objs.push_back({id, header, std::move(stream)});
        return id;
    };

    // Reserve Catalog(1), Pages(2), FontRegular(3), FontBold(4)
    const int catalog_id = alloc_obj("");
    const int pages_id = alloc_obj("");
    const int font_reg_id = alloc_obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");
    const int font_bold_id = alloc_obj("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>");

    auto add_rgb_image_xobj = [&](const vision::ImageBuffer& img) -> int {
        if (!img.Valid()) return 0;
        std::vector<uint8_t> rgb(static_cast<size_t>(img.width) * img.height * 3);
        for (size_t p = 0; p < static_cast<size_t>(img.width) * img.height; ++p) {
            rgb[p * 3 + 0] = img.rgba[p * 4 + 0];
            rgb[p * 3 + 1] = img.rgba[p * 4 + 1];
            rgb[p * 3 + 2] = img.rgba[p * 4 + 2];
        }
        std::vector<uint8_t> zbuf;
        if (!CompressZlib(rgb.data(), rgb.size(), zbuf)) return 0;
        std::ostringstream hdr;
        hdr << "<< /Type /XObject /Subtype /Image /Width " << img.width
            << " /Height " << img.height
            << " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /Length "
            << zbuf.size() << " >>";
        return alloc_obj(hdr.str(), std::move(zbuf));
    };

    int chart_xobj = 0;
    if (req.include_waveform_chart && !req.timeline.empty()) {
        auto chart_img = RenderTelemetryChartImage(req.timeline);
        chart_xobj = add_rgb_image_xobj(chart_img);
    }
    int thermal_xobj = 0;
    if (req.include_thermal_image && req.optional_thermal_img.Valid()) {
        thermal_xobj = add_rgb_image_xobj(req.optional_thermal_img);
    }

    // Build A4 Page 1 content stream (595 x 842 pt)
    std::vector<int> page_ids;
    std::ostringstream p1;
    p1 << "0.043 0.059 0.078 rg 0 770 595 72 re f\n";
    p1 << "BT /F2 18 Tf 0.90 0.93 0.95 rg 40 810 Td (MAHDI BOARD DIAG - DIAGNOSTIC REPORT) Tj ET\n";
    p1 << "BT /F1 9 Tf 0.00 0.82 0.63 rg 40 790 Td (EPISTEMIC INTEGRITY: MEASURED / VERIFIED / INFERRED / UNKNOWN SEGREGATED) Tj ET\n";

    float y = 745.0f;
    auto write_line = [&](const std::string& font, int sz, float r, float g, float b, const std::string& txt) {
        if (y < 60.0f) return;
        p1 << "BT /" << font << " " << sz << " Tf " << r << " " << g << " " << b << " rg 40 " << y
           << " Td (" << EscapePdfText(txt) << ") Tj ET\n";
        y -= (sz + 5.0f);
    };

    write_line("F2", 12, 0.1f, 0.1f, 0.15f, "1. Device & Session Identification");
    write_line("F1", 10, 0.15f, 0.15f, 0.2f,
               "Device: " + req.device_manufacturer + " " + req.device_model + " | Rev: " + req.board_revision);
    write_line("F1", 10, 0.15f, 0.15f, 0.2f,
               "Technician: " + req.technician_name + " | Ref: " + req.customer_ref);
    write_line("F1", 10, 0.15f, 0.15f, 0.2f, "Reported Symptom: " + req.reported_symptom);
    write_line("F1", 10, 0.1f, 0.4f, 0.35f, "Calibration Status: " + req.calibration_summary);
    y -= 6.0f;

    if (req.include_findings) {
        write_line("F2", 12, 0.75f, 0.1f, 0.1f, "2. Confirmed Electrical Abnormalities (MEASURED vs VERIFIED)");
        int confirmed_cnt = 0;
        for (const auto& f : req.findings) {
            if (f.finding_class != core::FindingClass::ConfirmedAbnormality) continue;
            ++confirmed_cnt;
            write_line("F2", 10, 0.7f, 0.1f, 0.1f, "[CONFIRMED] " + f.title);
            write_line("F1", 9, 0.2f, 0.2f, 0.25f, "  " + f.evidence_summary.substr(0, 105));
        }
        if (confirmed_cnt == 0) {
            write_line("F1", 10, 0.3f, 0.3f, 0.35f, "No confirmed electrical abnormalities recorded against verified references.");
        }
        y -= 6.0f;

        write_line("F2", 12, 0.75f, 0.45f, 0.05f, "3. Suspected Root Causes & Confirmation Steps (INFERRED)");
        int susp_cnt = 0;
        for (const auto& f : req.findings) {
            if (f.finding_class != core::FindingClass::SuspectedFault) continue;
            ++susp_cnt;
            char conf_buf[32]{};
            snprintf(conf_buf, sizeof(conf_buf), " (%.0f%% INFERRED)", f.confidence_pct);
            write_line("F2", 10, 0.65f, 0.35f, 0.05f, f.title + conf_buf);
            write_line("F1", 9, 0.2f, 0.2f, 0.25f, "  " + f.evidence_summary.substr(0, 105));
            for (const auto& st : f.confirmation_steps) {
                write_line("F1", 8, 0.25f, 0.25f, 0.3f, "    [ ] Confirm: " + st.substr(0, 95));
            }
        }
        if (susp_cnt == 0) {
            write_line("F1", 10, 0.3f, 0.3f, 0.35f, "No suspected fault hypotheses generated.");
        }
        y -= 6.0f;
    }

    if (req.include_measurements) {
        write_line("F2", 12, 0.1f, 0.1f, 0.15f, "4. Hardware Measurement Log (Latest Samples)");
        const size_t lim = std::min<size_t>(req.samples.size(), 10);
        for (size_t i = 0; i < lim; ++i) {
            const auto& s = req.samples[i];
            char line[160]{};
            snprintf(line, sizeof(line), "%s: %.4f (+/-%.4f) %s | Range %s | UID %s | Cal %s",
                     s.quantity_type.c_str(), s.measured_value, s.uncertainty_abs,
                     s.unit.c_str(), s.range_used.c_str(), s.instrument_uid.c_str(),
                     s.cal_valid ? "OK" : "INVALID");
            write_line("F1", 8, 0.1f, 0.2f, 0.25f, line);
        }
        if (req.samples.empty()) {
            write_line("F1", 9, 0.35f, 0.35f, 0.4f, "No calibrated hardware measurement samples captured in this session.");
        }
    }

    if (chart_xobj > 0 && y > 180.0f) {
        const float ch_h = 130.0f;
        const float ch_w = 515.0f;
        y -= 10.0f;
        write_line("F2", 10, 0.1f, 0.1f, 0.15f, "5. Live Voltage (Teal) & Current (Amber) Telemetry Chart");
        p1 << "q " << ch_w << " 0 0 " << ch_h << " 40 " << (y - ch_h) << " cm /ImChart Do Q\n";
        y -= (ch_h + 15.0f);
    }

    if (thermal_xobj > 0 && y > 140.0f) {
        const float th_h = 110.0f;
        const float th_w = 180.0f;
        p1 << "q " << th_w << " 0 0 " << th_h << " 40 " << (y - th_h) << " cm /ImTherm Do Q\n";
    }

    if (!req.ai_summary_note.empty() && y > 65.0f) {
        write_line("F1", 8, 0.3f, 0.3f, 0.35f, "Assistant Note: " + req.ai_summary_note.substr(0, 100));
    }

    p1 << "BT /F1 8 Tf 0.45 0.45 0.50 rg 40 24 Td (Generated by MAHDI BOARD DIAG Windows Workstation) Tj ET\n";

    const std::string p1_str = p1.str();
    std::vector<uint8_t> p1_z;
    if (!CompressZlib(p1_str.data(), p1_str.size(), p1_z)) {
        out_err = "zlib stream compression failed.";
        return false;
    }

    std::ostringstream c1_hdr;
    c1_hdr << "<< /Filter /FlateDecode /Length " << p1_z.size() << " >>";
    const int content1_id = alloc_obj(c1_hdr.str(), std::move(p1_z));

    std::ostringstream res1;
    res1 << "<< /Font << /F1 " << font_reg_id << " 0 R /F2 " << font_bold_id << " 0 R >>";
    if (chart_xobj > 0 || thermal_xobj > 0) {
        res1 << " /XObject <<";
        if (chart_xobj > 0) res1 << " /ImChart " << chart_xobj << " 0 R";
        if (thermal_xobj > 0) res1 << " /ImTherm " << thermal_xobj << " 0 R";
        res1 << " >>";
    }
    res1 << " >>";

    std::ostringstream page1_hdr;
    page1_hdr << "<< /Type /Page /Parent " << pages_id << " 0 R /MediaBox [0 0 595 842] "
              << "/Resources " << res1.str() << " /Contents " << content1_id << " 0 R >>";
    const int page1_id = alloc_obj(page1_hdr.str());
    page_ids.push_back(page1_id);

    // Patch Catalog & Pages
    objs[catalog_id - 1].header = "<< /Type /Catalog /Pages " + std::to_string(pages_id) + " 0 R >>";
    std::ostringstream kids;
    kids << "<< /Type /Pages /Kids [";
    for (int pid : page_ids) kids << pid << " 0 R ";
    kids << "] /Count " << page_ids.size() << " >>";
    objs[pages_id - 1].header = kids.str();

    // Serialize PDF 1.4 binary bytes
    std::vector<uint8_t> pdf_bytes;
    auto append_str = [&](const std::string& s) {
        pdf_bytes.insert(pdf_bytes.end(), s.begin(), s.end());
    };
    append_str("%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");

    std::vector<size_t> offsets(objs.size() + 1, 0);
    for (const auto& obj : objs) {
        offsets[obj.id] = pdf_bytes.size();
        append_str(std::to_string(obj.id) + " 0 obj\n" + obj.header + "\n");
        if (!obj.stream.empty()) {
            append_str("stream\n");
            pdf_bytes.insert(pdf_bytes.end(), obj.stream.begin(), obj.stream.end());
            append_str("\nendstream\n");
        }
        append_str("endobj\n");
    }

    const size_t xref_offset = pdf_bytes.size();
    char xbuf[64]{};
    append_str("xref\n0 " + std::to_string(objs.size() + 1) + "\n0000000000 65535 f \n");
    for (size_t id = 1; id <= objs.size(); ++id) {
        snprintf(xbuf, sizeof(xbuf), "%010zu 00000 n \n", offsets[id]);
        append_str(xbuf);
    }
    append_str("trailer\n<< /Size " + std::to_string(objs.size() + 1) + " /Root " +
               std::to_string(catalog_id) + " 0 R >>\nstartxref\n" +
               std::to_string(xref_offset) + "\n%%EOF\n");

    std::ofstream out(output_pdf, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        out_err = "Failed opening destination PDF path for write.";
        return false;
    }
    out.write(reinterpret_cast<const char*>(pdf_bytes.data()), static_cast<std::streamsize>(pdf_bytes.size()));
    if (!out.good()) {
        out_err = "Failed writing PDF bytes to disk.";
        return false;
    }

    out_sha256_hex = vision::ImageIo::ComputeSha256Hex(pdf_bytes.data(), pdf_bytes.size());
    return true;
}

} // namespace mahdi::report

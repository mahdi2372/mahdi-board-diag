#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "report/PdfReportGenerator.hpp"
#include "vision/BoardRegistration.hpp"
#include "vision/ComponentDetector.hpp"
#include "vision/OnnxEngine.hpp"
#include <array>
#include <filesystem>
#include <fstream>

using namespace mahdi::vision;
using namespace mahdi::report;

TEST_CASE("BoardRegistration 4-point homography achieves exact projective transform", "[vision]") {
    std::array<Point2D, 4> src = {{{0, 0}, {100, 0}, {100, 50}, {0, 50}}};
    std::array<Point2D, 4> dst = {{{10, 20}, {210, 30}, {220, 130}, {15, 120}}};

    const auto H = BoardRegistration::SolveFourPointHomography(src, dst);
    REQUIRE(H.valid);
    for (int i = 0; i < 4; ++i) {
        const auto p = BoardRegistration::ApplyHomography(H, src[i]);
        REQUIRE(p.x == Catch::Approx(dst[i].x).margin(1e-5));
        REQUIRE(p.y == Catch::Approx(dst[i].y).margin(1e-5));
    }

    const auto inv = BoardRegistration::InvertHomography(H);
    REQUIRE(inv.valid);
    const auto back = BoardRegistration::ApplyHomography(inv, dst[2]);
    REQUIRE(back.x == Catch::Approx(src[2].x).margin(1e-5));
    REQUIRE(back.y == Catch::Approx(src[2].y).margin(1e-5));
}

TEST_CASE("OnnxEngine never fabricates detections when no model file is loaded", "[vision]") {
    OnnxEngine ort;
    ImageBuffer img;
    img.width = 640;
    img.height = 640;
    img.rgba.assign(640 * 640 * 4, 128);

    std::vector<DetectedSmdComponent> dets;
    std::string err;
    REQUIRE_FALSE(ComponentDetector::DetectOnImage(ort, img, 0.5f, dets, err));
    REQUIRE(dets.empty());
}

TEST_CASE("PdfReportGenerator produces valid compressed PDF 1.4 with SHA256 digest", "[report]") {
    DiagnosticReportRequest req;
    req.device_manufacturer = "Xiaomi";
    req.device_model = "Redmi Test";
    req.board_revision = "REV 1.1";
    req.technician_name = "Mahdi";
    req.customer_ref = "ORD-42";
    req.reported_symptom = "Short on VPH_PWR";
    req.calibration_summary = "CAL_VALID";
    req.timeline = {{0.0, 3.8, 0.05, 0.19, 26.0, true, false, true},
                    {1.0, 3.8, 1.45, 5.51, 58.0, true, false, true}};

    const auto out_pdf = std::filesystem::temp_directory_path() / "mahdi_test_report.pdf";
    std::string sha, err;
    REQUIRE(PdfReportGenerator::ExportPdf(out_pdf, req, sha, err));
    REQUIRE(sha.size() == 64);
    REQUIRE(std::filesystem::exists(out_pdf));

    std::ifstream in(out_pdf, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(content.rfind("%PDF-1.4", 0) == 0);
    REQUIRE(content.find("%%EOF") != std::string::npos);

    std::error_code ec;
    std::filesystem::remove(out_pdf, ec);
}

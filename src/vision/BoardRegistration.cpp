#include "vision/BoardRegistration.hpp"
#include <algorithm>
#include <cmath>

namespace mahdi::vision {

namespace {
bool SolveLinearSystem8x8(double A[8][8], double b[8], double x[8]) {
    for (int col = 0; col < 8; ++col) {
        int pivot = col;
        double max_val = std::abs(A[col][col]);
        for (int row = col + 1; row < 8; ++row) {
            if (std::abs(A[row][col]) > max_val) {
                max_val = std::abs(A[row][col]);
                pivot = row;
            }
        }
        if (max_val < 1e-12) return false;
        if (pivot != col) {
            for (int k = col; k < 8; ++k) std::swap(A[col][k], A[pivot][k]);
            std::swap(b[col], b[pivot]);
        }
        const double diag = A[col][col];
        for (int row = col + 1; row < 8; ++row) {
            const double factor = A[row][col] / diag;
            for (int k = col; k < 8; ++k) A[row][k] -= factor * A[col][k];
            b[row] -= factor * b[col];
        }
    }
    for (int row = 7; row >= 0; --row) {
        double sum = b[row];
        for (int k = row + 1; k < 8; ++k) sum -= A[row][k] * x[k];
        x[row] = sum / A[row][row];
    }
    return true;
}
} // namespace

HomographyMatrix BoardRegistration::SolveFourPointHomography(
    const std::array<Point2D, 4>& src,
    const std::array<Point2D, 4>& dst) {

    double A[8][8]{};
    double b[8]{};
    for (int i = 0; i < 4; ++i) {
        const double xs = src[i].x;
        const double ys = src[i].y;
        const double xd = dst[i].x;
        const double yd = dst[i].y;

        const int r0 = i * 2;
        A[r0][0] = xs; A[r0][1] = ys; A[r0][2] = 1.0;
        A[r0][3] = 0.0; A[r0][4] = 0.0; A[r0][5] = 0.0;
        A[r0][6] = -xd * xs; A[r0][7] = -xd * ys;
        b[r0] = xd;

        const int r1 = r0 + 1;
        A[r1][0] = 0.0; A[r1][1] = 0.0; A[r1][2] = 0.0;
        A[r1][3] = xs; A[r1][4] = ys; A[r1][5] = 1.0;
        A[r1][6] = -yd * xs; A[r1][7] = -yd * ys;
        b[r1] = yd;
    }

    double x[8]{};
    HomographyMatrix out;
    if (!SolveLinearSystem8x8(A, b, x)) {
        out.valid = false;
        return out;
    }
    for (int i = 0; i < 8; ++i) out.h[i] = x[i];
    out.h[8] = 1.0;
    out.valid = true;
    return out;
}

Point2D BoardRegistration::ApplyHomography(const HomographyMatrix& H, Point2D p) {
    const double w = H.h[6] * p.x + H.h[7] * p.y + H.h[8];
    if (std::abs(w) < 1e-12) return {0.0, 0.0};
    return {
        (H.h[0] * p.x + H.h[1] * p.y + H.h[2]) / w,
        (H.h[3] * p.x + H.h[4] * p.y + H.h[5]) / w
    };
}

HomographyMatrix BoardRegistration::InvertHomography(const HomographyMatrix& M) {
    HomographyMatrix inv;
    if (!M.valid) return inv;
    const auto& m = M.h;
    const double c00 = m[4] * m[8] - m[5] * m[7];
    const double c01 = m[5] * m[6] - m[3] * m[8];
    const double c02 = m[3] * m[7] - m[4] * m[6];
    const double det = m[0] * c00 + m[1] * c01 + m[2] * c02;
    if (std::abs(det) < 1e-14) return inv;
    const double idet = 1.0 / det;
    inv.h[0] = c00 * idet;
    inv.h[1] = (m[2] * m[7] - m[1] * m[8]) * idet;
    inv.h[2] = (m[1] * m[5] - m[2] * m[4]) * idet;
    inv.h[3] = c01 * idet;
    inv.h[4] = (m[0] * m[8] - m[2] * m[6]) * idet;
    inv.h[5] = (m[2] * m[3] - m[0] * m[5]) * idet;
    inv.h[6] = c02 * idet;
    inv.h[7] = (m[1] * m[6] - m[0] * m[7]) * idet;
    inv.h[8] = (m[0] * m[4] - m[1] * m[3]) * idet;
    inv.valid = true;
    return inv;
}

ImageBuffer BoardRegistration::WarpRgba(const ImageBuffer& src, const HomographyMatrix& src_to_dst, int dst_w, int dst_h) {
    ImageBuffer dst;
    if (!src.Valid() || !src_to_dst.valid || dst_w <= 0 || dst_h <= 0) return dst;
    const HomographyMatrix inv = InvertHomography(src_to_dst);
    if (!inv.valid) return dst;

    dst.width = dst_w;
    dst.height = dst_h;
    dst.rgba.assign(static_cast<size_t>(dst_w) * static_cast<size_t>(dst_h) * 4, 0);

    for (int y = 0; y < dst_h; ++y) {
        for (int x = 0; x < dst_w; ++x) {
            const Point2D sp = ApplyHomography(inv, {static_cast<double>(x), static_cast<double>(y)});
            if (sp.x >= 0.0 && sp.x < src.width - 1 && sp.y >= 0.0 && sp.y < src.height - 1) {
                const int x0 = static_cast<int>(sp.x);
                const int y0 = static_cast<int>(sp.y);
                const double fx = sp.x - x0;
                const double fy = sp.y - y0;
                const size_t i00 = (static_cast<size_t>(y0) * src.width + x0) * 4;
                const size_t i10 = i00 + 4;
                const size_t i01 = i00 + static_cast<size_t>(src.width) * 4;
                const size_t i11 = i01 + 4;
                const size_t di = (static_cast<size_t>(y) * dst_w + x) * 4;
                for (int c = 0; c < 4; ++c) {
                    const double v =
                        src.rgba[i00 + c] * (1.0 - fx) * (1.0 - fy) +
                        src.rgba[i10 + c] * fx * (1.0 - fy) +
                        src.rgba[i01 + c] * (1.0 - fx) * fy +
                        src.rgba[i11 + c] * fx * fy;
                    dst.rgba[di + c] = static_cast<uint8_t>(std::clamp(v, 0.0, 255.0));
                }
            }
        }
    }
    return dst;
}

double BoardRegistration::ComputePxPerMm(Point2D p1, Point2D p2, double known_mm) {
    if (known_mm <= 0.0) return 0.0;
    const double dx = p2.x - p1.x;
    const double dy = p2.y - p1.y;
    return std::hypot(dx, dy) / known_mm;
}

} // namespace mahdi::vision

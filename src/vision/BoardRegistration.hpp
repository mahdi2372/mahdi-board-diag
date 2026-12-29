#pragma once

#include "vision/ImageIo.hpp"
#include <array>

namespace mahdi::vision {

struct Point2D {
    double x = 0.0;
    double y = 0.0;
};

struct HomographyMatrix {
    // Row-major 3x3 matrix mapping src (x, y, 1) -> dst (x', y', w')
    std::array<double, 9> h{1, 0, 0, 0, 1, 0, 0, 0, 1};
    bool valid = false;
};

class BoardRegistration {
public:
    // Computes projective homography H from 4 corresponding 2D point pairs (src -> dst)
    static HomographyMatrix SolveFourPointHomography(
        const std::array<Point2D, 4>& src,
        const std::array<Point2D, 4>& dst);

    static Point2D ApplyHomography(const HomographyMatrix& H, Point2D p);
    static HomographyMatrix InvertHomography(const HomographyMatrix& H);

    // Warps src image into dst dimensions using H (src -> dst) via bilinear interpolation
    static ImageBuffer WarpRgba(const ImageBuffer& src, const HomographyMatrix& src_to_dst, int dst_w, int dst_h);

    // Computes Euclidean distance scale (px/mm) from two points and known millimeter span
    static double ComputePxPerMm(Point2D p1, Point2D p2, double known_mm);
};

} // namespace mahdi::vision

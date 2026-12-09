// Dafin: a command line around core/scene/SceneMaskKernel, for tools/scene-ref/test_mask_kernel.py
// (no Qt, no Skia). Reads a text case on stdin, prints the outlines and plane sums to stdout, writes
// the combined plane (binary64, row-major) or the matte plane to the file named by argv[1].
//
//   mask W H
//   H00 H01 H02 H10 H11 H12 H20 H21 H22
//   N
//   N x:  shape mode feather expansion opacity invert rotationDeg enabled  then
//         rect x0 y0 x1 y1 | ellipse cx cy rx ry | path n x y x y ...
//   matte W H alpha|luma invert      (float32 premultiplied RGBA of W*H*4 values in the file argv[2])
#include "core/scene/SceneMaskKernel.h"

#include <cstdio>
#include <iostream>
#include <string>

using namespace drift::scene::maskkernel;

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    std::string cmd;
    std::cin >> cmd;
    if (cmd == "matte") {
        int w, h, inv;
        std::string mode;
        std::cin >> w >> h >> mode >> inv;
        std::vector<float> rgba(size_t(w) * size_t(h) * 4);
        FILE *in = std::fopen(argv[2], "rb");
        if (!in || std::fread(rgba.data(), 4, rgba.size(), in) != rgba.size())
            return 3;
        std::fclose(in);
        const std::vector<double> m = mattePlane(rgba.data(), w, h, mode == "luma" ? MatteMode::Luma : MatteMode::Alpha, inv != 0);
        FILE *out = std::fopen(argv[1], "wb");
        std::fwrite(m.data(), 8, m.size(), out);
        std::fclose(out);
        return 0;
    }
    int w, h, n;
    std::cin >> w >> h;
    Mat3 H;
    for (double &v : H)
        std::cin >> v;
    std::cin >> n;
    std::vector<Plane> planes;
    for (int i = 0; i < n; ++i) {
        Mask m;
        std::string shape, mode;
        int inv, enabled;
        std::cin >> shape >> mode >> m.feather >> m.expansion >> m.opacity >> inv >> m.rotationDeg >> enabled;
        m.invert = inv != 0;
        m.mode = mode == "subtract" ? Mode::Subtract : mode == "intersect" ? Mode::Intersect : Mode::Add;
        if (shape == "rect") {
            m.shape = Shape::Rect;
            std::cin >> m.box[0] >> m.box[1] >> m.box[2] >> m.box[3];
        } else if (shape == "ellipse") {
            m.shape = Shape::Ellipse;
            std::cin >> m.center[0] >> m.center[1] >> m.radii[0] >> m.radii[1];
        } else {
            m.shape = Shape::Path;
            int k;
            std::cin >> k;
            for (int j = 0; j < k; ++j) {
                Pt p;
                std::cin >> p[0] >> p[1];
                m.points.push_back(p);
            }
        }
        Poly outline;
        std::vector<double> cov = maskPlane(m, H, w, h, &outline);
        double sum = 0.0;
        for (double v : cov)
            sum += v;
        std::printf("poly %zu", outline.size());
        for (const Pt &p : outline)
            std::printf(" %.17g %.17g", p[0], p[1]);
        std::printf("\nsum %.17g\n", sum);
        if (enabled)
            planes.push_back({m.mode, std::move(cov), m.opacity});
    }
    std::vector<double> combined;
    const bool any = combine(planes, &combined);
    std::printf("combined %d\n", any ? 1 : 0);
    if (any) {
        FILE *out = std::fopen(argv[1], "wb");
        std::fwrite(combined.data(), 8, combined.size(), out);
        std::fclose(out);
    }
    return 0;
}

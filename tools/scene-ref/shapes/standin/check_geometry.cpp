// Compiles core/scene/SceneShapes.cpp against the test-only Qt stand-in and compares its geometry with
// tools/scene-ref/shapes/golden/geometry.json to 1e-9 relative (tier A). Progress and opacity are read
// from the golden entry here (the real test, tests/tst_sceneshapes.cpp, takes them from the native
// loader and channels()).
#include "core/scene/SceneShapes.h"
#include "qtmini.h"

#include <cstdio>

using namespace drift::scene;

static int failures = 0, compared = 0;

static void cmp(const QJsonValue &a, const QJsonValue &b, const std::string &path)
{
    if (failures > 8)
        return;
    if (a.isDouble() && b.isDouble()) {
        if (std::abs(a.d - b.d) > 1e-9 * std::max(1.0, std::abs(a.d))) {
            std::printf("FAIL %s: %.17g vs %.17g\n", path.c_str(), a.d, b.d);
            ++failures;
        }
        return;
    }
    if (a.k != b.k) {
        std::printf("FAIL %s: kind %d vs %d\n", path.c_str(), a.k, b.k);
        ++failures;
        return;
    }
    if (a.isArray()) {
        if (a.arr.size() != b.arr.size()) {
            std::printf("FAIL %s: %zu vs %zu items\n", path.c_str(), a.arr.size(), b.arr.size());
            ++failures;
            return;
        }
        for (size_t i = 0; i < a.arr.size(); ++i)
            cmp(a.arr[i], b.arr[i], path + "[" + std::to_string(i) + "]");
    } else if (a.isObject()) {
        for (auto &kv : a.obj)
            if (!b.obj.count(kv.first)) {
                std::printf("FAIL %s: missing key %s in native\n", path.c_str(), kv.first.s.c_str());
                ++failures;
            }
        for (auto &kv : b.obj) {
            auto it = a.obj.find(kv.first);
            if (it == a.obj.end()) {
                std::printf("FAIL %s: extra key %s in native\n", path.c_str(), kv.first.s.c_str());
                ++failures;
            } else {
                cmp(it->second, kv.second, path + "." + kv.first.s);
            }
        }
    } else if (a.k == QJsonValue::Bool && a.b != b.b) {
        std::printf("FAIL %s: bool differs\n", path.c_str());
        ++failures;
    }
}

int main(int argc, char **argv)
{
    const std::string root = argc > 1 ? argv[1] : ".";
    const QJsonObject golden = readJsonFile(root + "/tools/scene-ref/shapes/golden/geometry.json").toObject();
    for (auto &sc : golden.m) {
        const QJsonObject doc = readJsonFile(root + "/tools/scene-ref/shapes/scenes/" + sc.first.s + ".scene.json").toObject();
        for (auto &tm : sc.second.obj) {
            const double t = std::stod(tm.first.s);
            for (auto &ac : tm.second.obj) {
                QJsonObject actor;
                for (const QJsonValue &v : doc.value(QStringLiteral("actors")).toArray())
                    if (v.toObject().value(QStringLiteral("id")).toString() == ac.first)
                        actor = v.toObject();
                QString err;
                const auto spec = shapes::parsePath(actor, 2, &err);
                if (!spec) {
                    std::printf("FAIL %s/%s: %s\n", sc.first.s.c_str(), ac.first.s.c_str(), err.s.c_str());
                    ++failures;
                    continue;
                }
                const double progress = ac.second.obj.at("progress").d, opacity = ac.second.obj.at("opacity").d;
                QJsonObject got = shapes::dumpGeometry(*spec, t, progress, opacity);
                if (ac.second.obj.at("merged").b) { /* Merge Paths outlines are tier B: copies only */ }
                cmp(ac.second, QJsonValue(got), sc.first.s + "@" + tm.first.s + "/" + ac.first.s);
                ++compared;
            }
        }
    }
    std::printf("%d actor-times compared, %d failures\n", compared, failures);
    return failures ? 1 : 0;
}

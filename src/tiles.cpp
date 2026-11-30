#include "gs/tiles.h"
#include <algorithm>
#include <cmath>

namespace gs {

TileGrid binSplats(const std::vector<Splat2D>& splats, int width, int height) {
    TileGrid grid;
    grid.tilesX = (width + kTileSize - 1) / kTileSize;
    grid.tilesY = (height + kTileSize - 1) / kTileSize;
    grid.bins.resize(static_cast<size_t>(grid.tilesX) * grid.tilesY);

    for (size_t i = 0; i < splats.size(); ++i) {
        const Splat2D& s = splats[i];
        if (!s.visible) continue;

        const int txMin = std::max(0, static_cast<int>(std::floor((s.center.x - s.radius) / kTileSize)));
        const int txMax = std::min(grid.tilesX - 1, static_cast<int>(std::floor((s.center.x + s.radius) / kTileSize)));
        const int tyMin = std::max(0, static_cast<int>(std::floor((s.center.y - s.radius) / kTileSize)));
        const int tyMax = std::min(grid.tilesY - 1, static_cast<int>(std::floor((s.center.y + s.radius) / kTileSize)));

        for (int ty = tyMin; ty <= tyMax; ++ty) {
            for (int tx = txMin; tx <= txMax; ++tx) {
                grid.bins[static_cast<size_t>(ty) * grid.tilesX + tx].push_back(static_cast<int>(i));
            }
        }
    }

    #pragma omp parallel for schedule(dynamic, 8)
    for (long b = 0; b < static_cast<long>(grid.bins.size()); ++b) {
        std::sort(grid.bins[b].begin(), grid.bins[b].end(), [&splats](int a, int c) {
            if (splats[a].depth != splats[c].depth) return splats[a].depth < splats[c].depth;
            return a < c;
        });
    }

    return grid;
}

}
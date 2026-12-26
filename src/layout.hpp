#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace strata
{
using Id = uint64_t;
using Ids = std::vector<Id>;
enum Mode { Floating, Dwindle, Scrolling, Master, Grid, Monocle, Columns, Rows, Centered };
inline const std::vector<std::string> modes{"floating", "dwindle", "scrolling", "master",  "grid",
                                            "monocle",  "columns", "rows",      "centered"};
enum class Direction { Left, Right, Up, Down };
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool operator==(const Rect &) const = default;
    bool contains(Rect b) const
    {
        return b.x >= x && b.y >= y && b.x + b.w <= x + w && b.y + b.h <= y + h;
    }
    bool overlaps(Rect b) const
    {
        return x < b.x + b.w && b.x < x + w && y < b.y + b.h && b.y < y + h;
    }
};
struct Placement {
    Id id;
    Rect rect;
};
struct Options {
    int inner = 8, outer = 8, ratio = 55, column = 47;
    bool smart = true;
    bool peek = false, center = false, wrap = true;
};
struct Column {
    Ids ids;
    int width = 0;
};
struct Node {
    Id id = 0;
    std::vector<Node> children;
    int axis = 0, percent = 50;
    bool has(Id target) const;
    void prune(const Ids &live);
    Node *parentOf(Id target);
    bool split(Id target, Id next);
    void render(Rect r, int gap, std::vector<Placement> &out) const;
};
struct Layout {
    Mode mode = Floating;
    Id focus = 0;
    Ids order;
    Node tree;
    std::vector<Column> columns;
    int master = 0;
    int masterAxis = 0;
    // Scroll positions are expressed in logical pixels of the horizontal strip.
    int scrollOffset = 0;
    std::vector<Placement> last;

    size_t first = 0;
    void sync(const Ids &live, Id active);
    size_t col() const;
    Id adjacent(int step, bool horizontal, bool wrap = true) const;
    Id directional(Direction dir, bool wrap = true) const;
    bool swap(Id a, Id b);
    bool resize(Id id, Rect before, Rect after, const Options &opts);

    bool act(const std::string &action, const Options &opts);
    std::vector<Placement> arrange(Rect area, Options opts);
};
} // namespace strata

#include "layout.hpp"
#include <chrono>
#include <iostream>
#include <random>
#include <set>
#include <numeric>
#include <cstdlib>
using namespace strata;
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::cerr << __LINE__ << " failed " << #x << "\n";                                               \
            std::abort();                                                                                    \
        }                                                                                                    \
    } while (false)
static void verify(Layout &l, Rect r, Options opts)
{
    auto out = l.arrange(r, opts);
    if (l.mode == Floating || l.order.empty()) {
        CHECK(out.empty());
        return;
    }
    if (l.mode != Scrolling && l.mode != Monocle)
        CHECK(out.size() == l.order.size());
    if (l.mode == Monocle)
        CHECK(out.size() == 1);
    std::set<Id> shown, all;
    for (auto &c : l.columns)
        for (Id id : c.ids)
            CHECK(all.insert(id).second);
    CHECK(all == std::set<Id>(l.order.begin(), l.order.end()));
    for (auto &p : out) {
        CHECK(shown.insert(p.id).second);
        CHECK(all.contains(p.id) && p.rect.w > 0 && p.rect.h > 0 && r.contains(p.rect));
        for (auto &other : out)
            if (p.id != other.id)
                CHECK(!p.rect.overlaps(other.rect));
    }
    CHECK(shown.contains(l.focus));
}
int main()
{
    Layout l;
    Rect area{-1920, -30, 1920, 1040};
    l.sync({1, 2, 3, 4, 5}, 1);
    for (int mode = 0; mode < int(modes.size()); ++mode) {
        l.mode = Mode(mode);
        verify(l, area, {});
    }
    l.mode = Scrolling;
    CHECK(l.arrange(area, {}).size() == 2);
    l.sync(l.order, 5);
    verify(l, area, {});
    CHECK(l.first == 3);
    CHECK(l.act("join", {}));
    CHECK(l.col() == 3 && l.columns.size() == 4);
    CHECK(l.adjacent(-1, false) == 4);
    CHECK(l.act("detach", {}));
    CHECK(l.columns.size() == 5);
    CHECK(l.act("grow", {}));
    CHECK(l.columns.back().width == 52);
    l.sync({2, 3, 4, 5}, 2);
    CHECK(l.order.size() == 4);
    l.mode = Dwindle;
    CHECK(l.act("rotate", {}));
    CHECK(l.act("shrink", {}));
    verify(l, area, {});
    l.sync({2}, 2);
    CHECK(l.arrange(area, {}).at(0).rect == area);
    l.sync({2, 5}, 5);
    auto pair = l.arrange(area, {});
    CHECK(pair.size() == 2 && pair[0].rect.w == 948);
    CHECK(l.act("promote", {}));
    CHECK(l.order.front() == 5);
    l.sync({}, 0);
    CHECK(l.first == 0 && !l.focus && l.columns.empty());
    // A temporary projection must not discard stable tree and column membership.
    {
        Layout stable;
        stable.mode = Scrolling;
        stable.sync({11, 12, 13, 14}, 13);
        CHECK(stable.act("join", {}));
        const auto original = stable.columns;
        Layout projected = stable;
        projected.sync({11, 12, 14}, 12);
        verify(projected, area, {});
        CHECK(stable.order.size() == 4 && stable.columns.size() == original.size());
        CHECK(stable.columns[1].ids == original[1].ids);
        projected = stable;
        verify(projected, area, {});
        CHECK(projected.order.size() == 4);
    }
    {
        Layout spatial;
        spatial.sync({1, 2, 3}, 2);
        spatial.mode = Columns;
        verify(spatial, area, {});
        CHECK(spatial.directional(Direction::Left) == 1);
        CHECK(spatial.directional(Direction::Right) == 3);
        CHECK(spatial.directional(Direction::Down) == 0);
        CHECK(spatial.swap(2, 3));
        verify(spatial, area, {});
        CHECK(spatial.directional(Direction::Right) == 0);
        spatial.mode = Rows;
        verify(spatial, area, {});
        CHECK(spatial.directional(Direction::Up) == 3);
        spatial.mode = Master;
        for (int i = 0; i < 4; ++i) {
            verify(spatial, area, {});
            CHECK(spatial.act("rotate", {}));
        }
        spatial.mode = Scrolling;
        CHECK(spatial.act("width-next", {}));
        CHECK(spatial.columns[spatial.col()].width == 50);
        CHECK(spatial.act("width-prev", {}));
        CHECK(spatial.columns[spatial.col()].width == 33);
        CHECK(spatial.act("column-left", {}));
        CHECK(spatial.resize(spatial.focus, {0, 0, 100, 100}, {0, 0, 150, 100}, {}));
        CHECK(spatial.columns[spatial.col()].width == 50);
        verify(spatial, area, {});
    }
    {
        Layout strip;
        strip.mode = Scrolling;
        strip.sync({1, 2, 3, 4, 5}, 3);
        Options opt;
        opt.peek = true;
        opt.center = true;
        auto result = strip.arrange(area, opt);
        bool partial = false;
        for (const auto &p : result) {
            CHECK(p.rect.overlaps(area));
            if (p.id == strip.focus)
                CHECK(area.contains(p.rect));
            partial |= !area.contains(p.rect);
        }
        CHECK(partial);
        strip.sync(strip.order, 5);
        result = strip.arrange(area, opt);
        CHECK(std::ranges::any_of(result, [&](const auto &p) { return p.id == 5 && area.contains(p.rect); }));
        opt.peek = false;
        verify(strip, area, opt);
        CHECK(strip.directional(Direction::Right, false) == 0);
    }
    std::mt19937 rand(42);
    Ids live;
    Id next = 1;
    std::vector<std::string> ops = {"join",        "detach",       "grow",       "shrink",
                                    "swap-next",   "swap-prev",    "rotate",     "promote",
                                    "column-left", "column-right", "width-next", "width-prev"};
    for (int i = 0; i < 100000; i++) {
        int op = rand() % 10;
        if (op < 2 && live.size() < 24)
            live.push_back(next++);
        if (op == 2 && !live.empty())
            live.erase(live.begin() + rand() % live.size());
        if (op == 3)
            l.mode = Mode(rand() % modes.size());
        l.sync(live, live.empty() ? 0 : live[rand() % live.size()]);
        if (op >= 4)
            l.act(ops[rand() % ops.size()], {});
        verify(l, {-1280, 50, 800 + int(rand() % 1700), 600 + int(rand() % 900)},
               {int(rand() % 16), int(rand() % 24), 55, 20 + int(rand() % 81), true});
    }
    // Randomized experimental geometry: focused column remains fully visible
    // while other rectangles may extend beyond the screen horizontally.
    for (int i = 0; i < 20000; ++i) {
        Layout viewport;
        viewport.mode = Scrolling;
        Ids ids(2 + rand() % 12);
        std::iota(ids.begin(), ids.end(), 1);
        viewport.sync(ids, ids[rand() % ids.size()]);
        Options opt{int(rand() % 20), int(rand() % 20), 55, 20 + int(rand() % 81), true};
        opt.peek = true;
        opt.center = bool(rand() % 2);
        for (int j = 0; j < 4; ++j) {
            viewport.sync(ids, ids[rand() % ids.size()]);
            viewport.act(ops[rand() % ops.size()], opt);
            auto result = viewport.arrange(area, opt);
            std::set<Id> unique;
            CHECK(!result.empty());
            for (const auto &p : result) {
                CHECK(unique.insert(p.id).second && p.rect.overlaps(area));
                CHECK(p.rect.y >= area.y && p.rect.y + p.rect.h <= area.y + area.h);
                if (p.id == viewport.focus)
                    CHECK(area.contains(p.rect));
                for (const auto &q : result)
                    if (p.id != q.id)
                        CHECK(!p.rect.overlaps(q.rect));
            }
            CHECK(unique.contains(viewport.focus));
        }
    }
    for (int w = 1; w <= 16; ++w) {
        Layout tiny;
        tiny.sync({1, 2, 3, 4, 5, 6, 7, 8}, 4);
        for (auto mode = 1; mode < int(modes.size()); ++mode) {
            tiny.mode = Mode(mode);
            for (auto p : tiny.arrange({-5, 4, w, w}, {64, 64, 55, 47, true}))
                CHECK(p.rect.w > 0 && p.rect.h > 0 && (Rect{-5, 4, w, w}).contains(p.rect));
        }
    }
    std::cout << "100000 random operations and 80000 peek viewport passes completed\n";
    for (int count : {20, 100, 500}) {
        Ids sample(count);
        std::iota(sample.begin(), sample.end(), 1);
        Layout bench;
        bench.mode = Dwindle;
        bench.sync(sample, 1);
        std::vector<double> durations;
        for (int i = 0; i < (count == 500 ? 100 : 1000); ++i) {
            auto start = std::chrono::steady_clock::now();
            bench.sync(sample, sample[i % count]);
            auto frames = bench.arrange({0, 0, 3840, 2160}, {});
            auto stop = std::chrono::steady_clock::now();
            CHECK(frames.size() == sample.size());
            durations.push_back(std::chrono::duration<double, std::micro>(stop - start).count());
        }
        std::sort(durations.begin(), durations.end());
        std::cout << count << " windows, sync + arrange p95 in microseconds: "
                  << durations[durations.size() * 95 / 100] << "\n";
    }
}

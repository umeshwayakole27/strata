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
    for (int mode = 0; mode < 6; ++mode) {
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
    std::mt19937 rand(42);
    Ids live;
    Id next = 1;
    std::vector<std::string> ops = {"join",      "detach",    "grow",   "shrink",
                                    "swap-next", "swap-prev", "rotate", "promote"};
    for (int i = 0; i < 100000; i++) {
        int op = rand() % 10;
        if (op < 2 && live.size() < 24)
            live.push_back(next++);
        if (op == 2 && !live.empty())
            live.erase(live.begin() + rand() % live.size());
        if (op == 3)
            l.mode = Mode(rand() % 6);
        l.sync(live, live.empty() ? 0 : live[rand() % live.size()]);
        if (op >= 4)
            l.act(ops[rand() % ops.size()], {});
        verify(l, {-1280, 50, 800 + int(rand() % 1700), 600 + int(rand() % 900)},
               {int(rand() % 16), int(rand() % 24), 55, 20 + int(rand() % 81), true});
    }
    std::cout << "100000 random operations passed\n";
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

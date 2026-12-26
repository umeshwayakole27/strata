#include "layout.hpp"
#include <bit>
#include <unordered_set>
#include <limits>
#include <tuple>
namespace strata
{
static bool hasId(const Ids &ids, Id id)
{
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}
static int spacing(int extent, int n, int gap)
{
    return n <= 1 ? 0 : std::clamp(gap, 0, std::max(0, (extent - n) / (n - 1)));
}
static Rect part(Rect r, int i, int n, int gap, bool vertical)
{
    int &origin = vertical ? r.y : r.x, &length = vertical ? r.h : r.w;
    gap = spacing(length, n, gap);
    const int room = length - (n - 1) * gap;
    origin += room * i / n + gap * i;
    length = room * (i + 1) / n - room * i / n;
    return r;
}
static void stack(const Ids &ids, Rect r, int gap, std::vector<Placement> &out)
{
    for (size_t i = 0; i < ids.size(); ++i)
        out.push_back({ids[i], part(r, i, ids.size(), gap, true)});
}
bool Node::has(Id target) const
{
    return children.empty() ? id == target : children[0].has(target) || children[1].has(target);
}
void Node::prune(const Ids &live)
{
    if (children.empty()) {
        if (!hasId(live, id))
            id = 0;
        return;
    }
    for (auto &n : children)
        n.prune(live);
    for (int i : {0, 1})
        if (!children[i].id && children[i].children.empty()) {
            Node survivor = std::move(children[1 - i]);
            *this = std::move(survivor);
            return;
        }
}
Node *Node::parentOf(Id target)
{
    if (children.empty())
        return nullptr;
    if (children[0].id == target || children[1].id == target)
        return this;
    if (auto *n = children[0].parentOf(target))
        return n;
    return children[1].parentOf(target);
}
bool Node::split(Id target, Id next)
{
    if (children.empty()) {
        if (id != target)
            return false;
        children = {{id, {}}, {next, {}}};
        id = 0;
        return true;
    }
    return children[0].split(target, next) || children[1].split(target, next);
}
static std::pair<Rect, Rect> divide(Rect r, bool vertical, int gap, int ratio)
{
    Rect a = r, b = r;
    int extent = vertical ? r.h : r.w;
    gap = spacing(extent, 2, gap);
    int size = extent < 2 ? 0 : std::clamp((extent - gap) * ratio / 100, 1, extent - gap - 1);
    if (vertical) {
        a.h = size;
        b.y += size + gap;
        b.h -= size + gap;
    } else {
        a.w = size;
        b.x += size + gap;
        b.w -= size + gap;
    }
    return {a, b};
}
void Node::render(Rect r, int gap, std::vector<Placement> &out) const
{
    if (children.empty()) {
        if (id)
            out.push_back({id, r});
        return;
    }
    auto [a, b] = divide(r, axis == 2 || (!axis && r.h > r.w), gap, percent);
    children[0].render(a, gap, out);
    children[1].render(b, gap, out);
}
void Layout::sync(const Ids &live, Id active)
{
    std::unordered_set<Id> membership(live.begin(), live.end());
    auto gone = [&](Id id) { return !membership.contains(id); };
    if (std::ranges::any_of(order, gone)) {
        std::erase_if(order, gone);
        tree.prune(live);
        for (auto &c : columns)
            std::erase_if(c.ids, gone);
        std::erase_if(columns, [](auto &c) { return c.ids.empty(); });
    }
    if (!hasId(order, focus))
        focus = order.empty() ? 0 : order.back();
    bool batch = live.size() > order.size() + 1;
    std::unordered_set<Id> known(order.begin(), order.end());
    // Honor the current client on each insertion; use breadth-first indices
    // for batches. Bound the worst-case depth when opening many windows.
    if (!batch && known.contains(active))
        focus = active;
    for (Id id : live) {
        if (!id || !known.insert(id).second)
            continue;
        if (!order.empty()) {
            Id target = focus;
            if (batch || order.size() >= 32)
                target = order[order.size() - (size_t(1) << (std::bit_width(order.size()) - 1))];
            tree.split(target, id);
        } else
            tree = Node{id, {}};
        order.push_back(id);
        auto at = columns.empty() ? 0 : std::min(col() + 1, columns.size());
        columns.insert(columns.begin() + at, Column{{id}, 0});
        focus = id;
    }
    if (hasId(order, active))
        focus = active;
    first = std::min(first, columns.empty() ? size_t(0) : columns.size() - 1);
}
size_t Layout::col() const
{
    for (size_t i = 0; i < columns.size(); ++i)
        if (hasId(columns[i].ids, focus))
            return i;
    return 0;
}
Id Layout::adjacent(int step, bool horizontal, bool wrap) const
{
    if (order.empty() || !focus)
        return 0;
    auto stepIndex = [&](int at, int count) {
        if (!count)
            return -1;
        if (!wrap && (at + step < 0 || at + step >= count))
            return -1;
        return (at + count + step) % count;
    };
    if (mode == Scrolling && horizontal) {
        auto index = stepIndex(int(col()), int(columns.size()));
        return index < 0 ? 0 : columns[index].ids.front();
    }
    auto &ids = mode == Scrolling ? columns[col()].ids : order;
    auto index = stepIndex(int(std::find(ids.begin(), ids.end(), focus) - ids.begin()), int(ids.size()));
    return index < 0 ? 0 : ids[index];
}
Id Layout::directional(Direction dir, bool wrap) const
{
    const bool horizontal = dir == Direction::Left || dir == Direction::Right;
    const int sign = dir == Direction::Left || dir == Direction::Up ? -1 : 1;
    if (mode == Scrolling || mode == Monocle)
        return adjacent(sign, horizontal, wrap);
    auto current = std::ranges::find(last, focus, &Placement::id);
    if (current == last.end())
        return 0;
    const auto r = current->rect;
    auto score = std::tuple{2, std::numeric_limits<double>::infinity(),
                            std::numeric_limits<double>::infinity(), Id(0)};
    Id selected = 0;
    for (const auto &p : last) {
        if (p.id == focus)
            continue;
        auto t = p.rect;
        const double dx = (t.x + t.w / 2.0) - (r.x + r.w / 2.0);
        const double dy = (t.y + t.h / 2.0) - (r.y + r.h / 2.0);
        double primary = sign * (horizontal ? dx : dy);
        if (primary <= 0)
            continue;
        const int overlap = horizontal ? std::min(r.y + r.h, t.y + t.h) - std::max(r.y, t.y)
                                       : std::min(r.x + r.w, t.x + t.w) - std::max(r.x, t.x);
        double cross = std::abs(horizontal ? dy : dx);
        auto candidate = std::tuple{overlap > 0 ? 0 : 1, primary + cross, cross, p.id};
        if (candidate < score) {
            score = candidate;
            selected = p.id;
        }
    }
    return selected;
}
static void exchange(Id &id, Id a, Id b)
{
    if (id == a)
        id = b;
    else if (id == b)
        id = a;
}
static void swapNode(Node &node, Id a, Id b)
{
    exchange(node.id, a, b);
    for (auto &child : node.children)
        swapNode(child, a, b);
}
bool Layout::swap(Id a, Id b)
{
    if (a == b || !hasId(order, a) || !hasId(order, b))
        return false;
    for (auto &id : order)
        exchange(id, a, b);
    for (auto &column : columns)
        for (auto &id : column.ids)
            exchange(id, a, b);
    swapNode(tree, a, b);
    return true;
}
bool Layout::resize(Id id, Rect before, Rect after, const Options &o)
{
    if (!hasId(order, id) || before.w <= 0 || before.h <= 0)
        return false;
    if (mode == Scrolling) {
        for (auto &c : columns)
            if (hasId(c.ids, id)) {
                int old = c.width ? c.width : o.column;
                c.width = std::clamp(int(std::lround(double(old) * after.w / before.w)), 20, 100);
                return c.width != old;
            }
    }
    if (mode == Dwindle) {
        auto *n = tree.parentOf(id);
        if (!n)
            return false;
        int parentRatio = n->percent;
        bool first = n->children[0].id == id;
        bool horizontal =
            n->axis == 1 || (n->axis == 0 && std::abs(after.w - before.w) >= std::abs(after.h - before.h));
        int prev = horizontal ? before.w : before.h, next = horizontal ? after.w : after.h;
        int fraction = first ? parentRatio : 100 - parentRatio;
        int newFraction = std::clamp(int(std::lround(double(fraction) * next / std::max(prev, 1))), 15, 85);
        n->percent = first ? newFraction : 100 - newFraction;
        return n->percent != parentRatio;
    }
    if ((mode == Master || mode == Centered) && id == order.front()) {
        int old = master ? master : o.ratio;
        int prev = (mode == Master && masterAxis % 2) ? before.h : before.w;
        int next = (mode == Master && masterAxis % 2) ? after.h : after.w;
        master = std::clamp(int(std::lround(double(old) * next / std::max(prev, 1))), 20, 80);
        return master != old;
    }
    return false;
}
bool Layout::act(const std::string &a, const Options &o)
{
    if (!focus)
        return false;
    size_t index = col();
    auto &c = columns[index];
    if (a == "join" && index) {
        columns[index - 1].ids.push_back(focus);
        std::erase(c.ids, focus);
        if (c.ids.empty())
            columns.erase(columns.begin() + index);
    } else if (a == "detach" && c.ids.size() > 1) {
        std::erase(c.ids, focus);
        columns.insert(columns.begin() + index + 1, Column{{focus}, c.width});
    } else if (a == "swap-next" || a == "swap-prev" || a == "promote") {
        Id target = a == "promote" ? order.front() : adjacent(a == "swap-next" ? 1 : -1, true);
        return swap(focus, target);
    } else if (a == "column-left" || a == "column-right") {
        if (mode != Scrolling)
            return false;
        int other = int(index) + (a == "column-left" ? -1 : 1);
        if (other < 0 || other >= int(columns.size()))
            return false;
        std::swap(columns[index], columns[other]);
    } else if (a == "width-next" || a == "width-prev") {
        if (mode != Scrolling)
            return false;
        std::vector<int> presets{33, 50, 67, 100};
        int width = c.width ? c.width : o.column;
        if (a == "width-next") {
            auto next = std::upper_bound(presets.begin(), presets.end(), width);
            c.width = next == presets.end() ? presets.front() : *next;
        } else {
            auto prev = std::lower_bound(presets.begin(), presets.end(), width);
            c.width = prev == presets.begin() ? presets.back() : *std::prev(prev);
        }
    } else if (a == "rotate") {
        if (mode == Master)
            masterAxis = (masterAxis + 1) % 4;
        else if (auto *n = tree.parentOf(focus))
            n->axis = (n->axis + 1) % 3;
        else
            return false;
    } else if (a == "grow" || a == "shrink") {
        int delta = a == "grow" ? 5 : -5;
        if (mode == Scrolling)
            c.width = std::clamp((c.width ? c.width : o.column) + delta, 20, 100);
        else if (mode == Master || mode == Centered)
            master = std::clamp((master ? master : o.ratio) + delta, 20, 80);
        else if (mode == Dwindle) {
            if (auto *n = tree.parentOf(focus))
                n->percent = std::clamp(n->percent + (n->children[0].id == focus ? delta : -delta), 15, 85);
            else
                return false;
        } else
            return false;
    } else
        return false;
    return true;
}
std::vector<Placement> Layout::arrange(Rect r, Options o)
{
    std::vector<Placement> out;
    last.clear();
    if (order.empty() || mode == Floating || r.w < 1 || r.h < 1)
        return out;
    if (!focus || !hasId(order, focus))
        focus = order.front();
    int n = order.size(), g = std::clamp(o.inner, 0, 100);
    int pad = o.smart && n == 1 ? 0 : std::clamp(o.outer, 0, (std::min(r.w, r.h) - 1) / 2);
    const Rect screen = r;
    r = {r.x + pad, r.y + pad, r.w - 2 * pad, r.h - 2 * pad};
    if (n == 1 || mode == Monocle) {
        last = {{focus, r}};
        return last;
    }
    if (mode == Dwindle)
        tree.render(r, g, out);
    if (mode == Master) {
        const bool vertical = masterAxis % 2;
        const int ratio = master ? master : o.ratio;
        auto [a, b] = divide(r, vertical, g, masterAxis < 2 ? ratio : 100 - ratio);
        if (masterAxis >= 2)
            std::swap(a, b);
        out.push_back({order.front(), a});
        Ids rest(order.begin() + 1, order.end());
        if (!vertical)
            stack(rest, b, g, out);
        else
            for (size_t i = 0; i < rest.size(); ++i)
                out.push_back({rest[i], part(b, i, rest.size(), g, false)});
    }
    if (mode == Columns || mode == Rows) {
        for (int i = 0; i < n; ++i)
            out.push_back({order[i], part(r, i, n, g, mode == Rows)});
    }
    if (mode == Centered) {
        if (n == 2) {
            auto [a, b] = divide(r, false, g, master ? master : o.ratio);
            out = {{order[0], a}, {order[1], b}};
        } else {
            int gap = spacing(r.w, 3, g), available = r.w - gap * 2;
            int center = available >= 3
                             ? std::clamp(available * (master ? master : o.ratio) / 100, 1, available - 2)
                             : 0;
            int left = (available - center) / 2;
            Rect a{r.x, r.y, left, r.h}, b{r.x + left + gap, r.y, center, r.h},
                c{b.x + b.w + gap, r.y, available - center - left, r.h};
            out.push_back({order.front(), b});
            Ids leftIds, rightIds;
            for (int i = 1; i < n; ++i)
                (i % 2 ? leftIds : rightIds).push_back(order[i]);
            stack(leftIds, a, g, out);
            stack(rightIds, c, g, out);
        }
    }
    if (mode == Grid || (mode == Dwindle &&
                         std::ranges::any_of(out, [](auto p) { return p.rect.w < 64 || p.rect.h < 48; }))) {
        out.clear();
        int cols = std::ceil(std::sqrt(n)), rows = (n + cols - 1) / cols;
        for (int i = 0; i < n; ++i)
            out.push_back({order[i], part(part(r, i / cols, rows, g, true), i % cols,
                                          std::min(cols, n - i / cols * cols), g, false)});
    }
    if (mode == Scrolling) {
        // Peek mode is allowed by the adapter only with a single full-width
        // output. Frame widths stay constant as the viewport moves.
        if (o.peek) {
            r.x = screen.x;
            r.w = screen.w;
            std::vector<int> xs, widths;
            int strip = pad;
            for (auto &c : columns) {
                int w = std::clamp((screen.w - 2 * pad) * (c.width ? c.width : o.column) / 100, 1, screen.w);
                xs.push_back(strip);
                widths.push_back(w);
                strip += w + g;
            }
            int limit = std::max(0, strip - g + pad - screen.w);
            auto current = col();
            if (o.center)
                scrollOffset = xs[current] + widths[current] / 2 - screen.w / 2;
            else {
                if (xs[current] - pad < scrollOffset)
                    scrollOffset = xs[current] - pad;
                if (xs[current] + widths[current] + pad > scrollOffset + screen.w)
                    scrollOffset = xs[current] + widths[current] + pad - screen.w;
            }
            scrollOffset = std::clamp(scrollOffset, 0, limit);
            if (strip - g + pad < screen.w)
                scrollOffset = -(screen.w - (strip - g + pad)) / 2;
            first = current;
            for (size_t i = 0; i < columns.size(); ++i) {
                int x = xs[i] - scrollOffset;
                int visible = std::min(x + widths[i], screen.w) - std::max(x, 0);
                if (visible <= 0 || (visible < 16 && i != current))
                    continue;
                first = std::min(first, i);
                stack(columns[i].ids, {screen.x + x, r.y, widths[i], r.h}, g, out);
            }
        } else {
            // Whole-column mode never extends a frame into another output.
            auto width = [&](size_t i) {
                auto w = columns[i].width;
                return std::clamp(r.w * (w ? w : o.column) / 100, 1, r.w);
            };
            auto current = col();
            first = std::min(first, current);
            int used = width(current);
            for (auto i = current; i > first; --i) {
                if (used + g + width(i - 1) > r.w) {
                    first = i;
                    break;
                }
                used += g + width(i - 1);
            }
            size_t last = first;
            used = 0;
            while (last < columns.size() && used + width(last) + (used ? g : 0) <= r.w) {
                used += width(last++) + (used ? g : 0);
            }
            while (first && used + g + width(first - 1) <= r.w) {
                used += g + width(--first);
            }
            int x = r.x + (r.w - used) / 2;
            for (size_t i = first; i < last; ++i) {
                stack(columns[i].ids, {x, r.y, width(i), r.h}, g, out);
                x += width(i) + g;
            }
        }
    }
    std::erase_if(out, [](auto p) { return p.rect.w < 1 || p.rect.h < 1; });
    last = out;
    return out;
}
} // namespace strata

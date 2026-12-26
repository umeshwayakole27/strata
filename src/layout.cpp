#include "layout.hpp"
#include <bit>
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
    auto gone = [&](Id id) { return !hasId(live, id); };
    std::erase_if(order, gone);
    tree.prune(live);
    for (auto &c : columns)
        std::erase_if(c.ids, gone);
    std::erase_if(columns, [](auto &c) { return c.ids.empty(); });
    if (!hasId(order, focus))
        focus = order.empty() ? 0 : order.back();
    bool batch = live.size() > order.size() + 1;
    for (Id id : live) {
        if (!id || hasId(order, id))
            continue;
        if (!order.empty()) {
            // Spread a batch of existing windows over the tree. Single opens split focus.
            Id target = focus;
            if (batch || order.size() >= 32)
                target = order[order.size() - (1u << (std::bit_width(order.size()) - 1))];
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
Id Layout::adjacent(int step, bool horizontal) const
{
    if (order.empty())
        return 0;
    auto stepIndex = [&](int at, int count) { return (at + count + step) % count; };
    if (mode == Scrolling && horizontal)
        return columns[stepIndex(col(), columns.size())].ids[0];
    auto &ids = mode == Scrolling ? columns[col()].ids : order;
    return ids[stepIndex(std::find(ids.begin(), ids.end(), focus) - ids.begin(), ids.size())];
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
        for (auto &id : order)
            exchange(id, focus, target);
        for (auto &column : columns)
            for (auto &id : column.ids)
                exchange(id, focus, target);
        swapNode(tree, focus, target);
    } else if (a == "rotate") {
        if (auto *n = tree.parentOf(focus))
            n->axis = (n->axis + 1) % 3;
        else
            return false;
    } else if (a == "grow" || a == "shrink") {
        int delta = a == "grow" ? 5 : -5;
        if (mode == Scrolling)
            c.width = std::clamp((c.width ? c.width : o.column) + delta, 20, 100);
        else if (mode == Master)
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
    if (order.empty() || mode == Floating || r.w < 1 || r.h < 1)
        return out;
    int n = order.size(), g = std::clamp(o.inner, 0, 100);
    int pad = o.smart && n == 1 ? 0 : std::clamp(o.outer, 0, (std::min(r.w, r.h) - 1) / 2);
    r = {r.x + pad, r.y + pad, r.w - 2 * pad, r.h - 2 * pad};
    if (n == 1 || mode == Monocle)
        return {{focus, r}};
    if (mode == Dwindle)
        tree.render(r, g, out);
    if (mode == Master) {
        auto [a, b] = divide(r, false, g, master ? master : o.ratio);
        out.push_back({order.front(), a});
        stack(Ids(order.begin() + 1, order.end()), b, g, out);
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
        // Display whole columns. Never park clients on another output.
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
    return out;
}
} // namespace strata

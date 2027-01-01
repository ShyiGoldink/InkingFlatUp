#include <render/InkingGlyphAtlas.h>

#include <algorithm>

namespace {

// 一个 UTF-8 续字节
bool IsContinuation(char ch) noexcept {
    return (static_cast<unsigned char>(ch) & 0xC0u) == 0x80u;
}

// 下一个码点边界：先吸附到边界，再前进一个码点（按字节切会劈开汉字）
std::size_t NextCodePoint(std::string_view text, std::size_t pos) noexcept {
    if (pos >= text.size()) {
        return text.size();
    }
    while (pos > 0 && IsContinuation(text[pos])) {
        --pos;
    }
    ++pos;
    while (pos < text.size() && IsContinuation(text[pos])) {
        ++pos;
    }
    return pos;
}

}  // namespace

InkingGlyphAtlas::InkingGlyphAtlas(int size) : size_(size > 0 ? size : 1) {}

InkingGlyphAtlas::Slot InkingGlyphAtlas::Insert(int width, int height) {
    Slot slot;
    if (width <= 0 || height <= 0 || width > size_ || height > size_) {
        return slot;
    }

    const int needWidth = width + kPadding;
    const int needHeight = height + kPadding;

    // 先找一层放得下的：货架式不回收已用空间
    for (Shelf& shelf : shelves_) {
        if (height > shelf.height) {
            continue;
        }
        if (shelf.nextX + needWidth > size_) {
            continue;
        }
        slot.x = shelf.nextX;
        slot.y = shelf.y;
        slot.width = width;
        slot.height = height;
        slot.valid = true;
        shelf.nextX += needWidth;
        slots_.push_back(slot);
        return slot;
    }

    // 开新层：顶边接在最后一层的下面
    const int nextY = shelves_.empty()
                          ? 0
                          : shelves_.back().y + shelves_.back().height + kPadding;
    if (nextY + needHeight > size_) {
        return slot;
    }
    Shelf shelf;
    shelf.y = nextY;
    shelf.height = height;
    shelf.nextX = width + kPadding;
    shelves_.push_back(shelf);

    slot.x = 0;
    slot.y = nextY;
    slot.width = width;
    slot.height = height;
    slot.valid = true;
    slots_.push_back(slot);
    return slot;
}

int InkingGlyphAtlas::UsedHeight() const noexcept {
    if (shelves_.empty()) {
        return 0;
    }
    const Shelf& last = shelves_.back();
    return last.y + last.height;
}

double InkingGlyphAtlas::Occupancy() const noexcept {
    if (size_ <= 0) {
        return 0.0;
    }
    std::int64_t used = 0;
    for (const Slot& slot : slots_) {
        used += static_cast<std::int64_t>(slot.width) * slot.height;
    }
    const double total = static_cast<double>(size_) * size_;
    return static_cast<double>(used) / total;
}

bool InkingGlyphAtlas::OverlapsAny(const Slot& slot) const noexcept {
    if (!slot.valid) {
        return false;
    }
    for (const Slot& other : slots_) {
        if (!other.valid) {
            continue;
        }
        const bool apart = slot.x + slot.width <= other.x
                        || other.x + other.width <= slot.x
                        || slot.y + slot.height <= other.y
                        || other.y + other.height <= slot.y;
        if (!apart) {
            return true;
        }
    }
    return false;
}

void InkingGlyphAtlas::Reset() {
    shelves_.clear();
    slots_.clear();
}

std::vector<InkingGlyphPlacement> InkingLayOutGlyphs(
    std::string_view text, float startX, const InkingGlyphMeasure& measure) {
    std::vector<InkingGlyphPlacement> placements;
    if (text.empty()) {
        return placements;
    }
    placements.reserve(text.size() / 2 + 1);

    float pen = startX;
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t next = NextCodePoint(text, pos);
        const std::string_view glyph = text.substr(pos, next - pos);

        InkingGlyphPlacement placement;
        placement.offset = pos;
        placement.length = next - pos;
        placement.x = pen;
        placement.advance = measure
            ? measure(glyph)
            : static_cast<float>(glyph.empty() ? 1 : glyph.size());
        pen += placement.advance;
        placements.push_back(placement);
        pos = next;
    }
    return placements;
}

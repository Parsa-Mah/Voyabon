#include "voyabon/render2d/draw_list.hpp"

namespace voyabon::render2d {

void DrawList::clear() {
    items_.clear();
    lights_.clear();
}

void DrawList::reserve(std::size_t count) {
    items_.reserve(count);
    lights_.reserve(count / 8 + 1);
}

void DrawList::addSprite(SpriteDraw sprite) {
    items_.emplace_back(std::move(sprite));
}

void DrawList::addQuad(QuadDraw quad) {
    items_.emplace_back(std::move(quad));
}

void DrawList::addText(TextDraw text) {
    items_.emplace_back(std::move(text));
}

void DrawList::addLight(LightDraw light) {
    lights_.push_back(light);
}

}  // namespace voyabon::render2d

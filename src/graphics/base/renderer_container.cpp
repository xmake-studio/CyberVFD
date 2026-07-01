// renderer_container.cpp
#include "renderer_container.h"
#include <algorithm>

RendererContainer::RendererContainer(RendererManager& manager)
    : manager_(manager) {}

RendererContainer::~RendererContainer() {
    clear(); // automatically unregister all
}

std::shared_ptr<Renderer> RendererContainer::addRenderer(std::shared_ptr<Renderer> renderer) {
    if (!renderer) return renderer;
    // Avoid duplicates
    if (std::find(renderers_.begin(), renderers_.end(), renderer) != renderers_.end()) {
        return renderer;
    }
    renderers_.push_back(renderer);
    if(enabled)
        manager_.addRenderer(renderer);
    return renderer;
}

std::shared_ptr<Renderer> RendererContainer::removeRenderer(std::shared_ptr<Renderer> renderer) {
    if (!renderer) return renderer;
    auto it = std::find(renderers_.begin(), renderers_.end(), renderer);
    if (it != renderers_.end()) {
        if(enabled)
            manager_.removeRenderer(renderer);
        renderers_.erase(it);
    }
    return renderer;
}

void RendererContainer::clear() {
    // Unregister all from manager
    for (auto& r : renderers_) {
        if(enabled)
            manager_.removeRenderer(r);
    }
    renderers_.clear();
}

void RendererContainer::enable()
{
    enabled = true;
    for (auto& r : renderers_) {
        manager_.addRenderer(r);
    }
}

void RendererContainer::disable()
{
    enabled = false;
    for (auto& r : renderers_) {
        manager_.removeRenderer(r);
    }
}

bool RendererContainer::hasRenderer(const std::shared_ptr<Renderer>& renderer) const {
    return std::find(renderers_.begin(), renderers_.end(), renderer) != renderers_.end();
}
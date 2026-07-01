// renderer_container.h
#ifndef RENDERER_CONTAINER_H
#define RENDERER_CONTAINER_H

#include <vector>
#include <memory>
#include "renderer_manager.h" // must define Renderer and RendererManager

class RendererContainer {
public:
    explicit RendererContainer(RendererManager& manager);
    ~RendererContainer();

    // Add a renderer to this container (auto-registered with manager)
    std::shared_ptr<Renderer> addRenderer(std::shared_ptr<Renderer> renderer);

    // Remove a specific renderer from this container (auto-unregistered)
    std::shared_ptr<Renderer> removeRenderer(std::shared_ptr<Renderer> renderer);

    // Remove ALL renderers from manager and clear container
    void clear();

    void enable();
    void disable();

    // Check if container holds this renderer
    bool hasRenderer(const std::shared_ptr<Renderer>& renderer) const;

private:
    RendererManager& manager_;
    std::vector<std::shared_ptr<Renderer>> renderers_;
    bool enabled = true;
};

#endif // RENDERER_CONTAINER_H

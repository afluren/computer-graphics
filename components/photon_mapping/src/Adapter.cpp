#include "component/RenderComponent.hpp"
#include "server/Server.hpp"

#include "PhotonMappingRenderer.hpp"

#include <iostream>
#include <tuple>

namespace PhotonMapping
{
    using namespace NRenderer;

    class Adapter : public RenderComponent
    {
        void render(SharedScene spScene) override
        {
            PhotonMappingRenderer renderer{spScene};
            auto result = renderer.render();
            auto [pixels, width, height] = result;
            double imgSum = 0.0;
            for (size_t i = 0; i < width * height; ++i)
                imgSum += pixels[i].r + pixels[i].g + pixels[i].b; // 这里是 gamma 后的值，仅用于相对比较
            std::cout << "Image sum (gamma'ed): " << imgSum << std::endl;
            getServer().screen.set(std::get<0>(result), std::get<1>(result), std::get<2>(result));
            renderer.release(result);
        }
    };
}

REGISTER_RENDERER(PhotonMapping, "Two-pass photon mapping (CPU)", PhotonMapping::Adapter);

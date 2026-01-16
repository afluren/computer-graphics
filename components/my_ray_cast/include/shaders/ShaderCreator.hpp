#pragma once
#ifndef __SHADER_CREATOR_HPP__
#define __SHADER_CREATOR_HPP__

#include "Shader.hpp"
#include "Lambertian.hpp"
#include "Phong.hpp"
#include "CookTorrance.hpp"

namespace MyRayCast
{
    class ShaderCreator
    {
    public:
        ShaderCreator() = default;

        SharedShader create(Material &material, vector<Texture> &textures)
        {
            switch (material.type)
            {
            case 0:
                return make_shared<Lambertian>(material, textures);
            case 1:
                return make_shared<Phong>(material, textures);
            case 2:
                return make_shared<Phong>(material, textures);
            default:
                return make_shared<Phong>(material, textures);
            }
        }
    };
}

#endif

#pragma once
#ifndef __COOK_TORRANCE_HPP__
#define __COOK_TORRANCE_HPP__

#include "Shader.hpp"

namespace MyRayCast
{
    class CookTorrance : public Shader
    {
    private:
        static float clamp01(float v);
        static float smithG(float ndotX, float k);
        static float ggxDistribution(float ndotH, float alpha);
        static Vec3 fresnelSchlick(float vdotH, const Vec3& F0);
        static Vec3 dielectricF0(float ior);
        static Vec3 conductorF0(float ior, const Vec3& absorption);

        Vec3 baseColor_;
        float roughness_;
        float ior_;
        Vec3 absorption_;

    public:
        CookTorrance(Material& material, vector<Texture>& textures);

        virtual RGB shade(const Vec3& in, const Vec3& out, const Vec3& normal) const override;

        virtual RGB baseColor() const override { return baseColor_; }
    };
}

#endif

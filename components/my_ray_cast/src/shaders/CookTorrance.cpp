#include "shaders/CookTorrance.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

namespace MyRayCast
{
    namespace
    {
        constexpr float EPS = 1e-4f;
    }

    float CookTorrance::clamp01(float v)
    {
        return glm::clamp(v, 0.0f, 1.0f);
    }

    float CookTorrance::smithG(float ndotX, float k)
    {
        return ndotX / (ndotX * (1.0f - k) + k + EPS);
    }

    float CookTorrance::ggxDistribution(float ndotH, float alpha)
    {
        float ndh2 = ndotH * ndotH;
        float denom = ndh2 * (alpha * alpha - 1.0f) + 1.0f;
        return (alpha * alpha) / (glm::pi<float>() * denom * denom + EPS);
    }

    Vec3 CookTorrance::fresnelSchlick(float vdotH, const Vec3& F0)
    {
        float base = clamp01(1.0f - vdotH);
        float factor = glm::pow(base, 5.0f);
        Vec3 one(1.0f);
        return F0 + (one - F0) * factor;
    }

    Vec3 CookTorrance::dielectricF0(float ior)
    {
        float base = (ior - 1.0f) / (ior + 1.0f);
        float base2 = base * base;
        return Vec3(base2);
    }

    Vec3 CookTorrance::conductorF0(float ior, const Vec3& absorption)
    {
        Vec3 eta(ior);
        Vec3 eta2 = eta * eta;
        Vec3 k2 = absorption * absorption;
        Vec3 one(1.0f);
        Vec3 num = (eta2 - one) + k2;
        Vec3 denom = (eta2 + one) + k2 + Vec3(EPS);
        return num / denom;
    }

    CookTorrance::CookTorrance(Material& material, vector<Texture>& textures)
        : Shader(material, textures)
    {
        using PW = Property::Wrapper;

        Vec3 baseColor = Vec3(0.15f, 0.15f, 0.15f);
        float roughness = 0.60f;
        float ior = 2.70f;
        Vec3 absorption = Vec3(0.0f);

        if (auto optAlbedo = material.getProperty<PW::RGBType>("albedo"))
            baseColor = optAlbedo->value;
        if (auto optRoughness = material.getProperty<PW::FloatType>("roughness"))
            roughness = glm::clamp(optRoughness->value, 0.02f, 1.0f);
        if (auto optIor = material.getProperty<PW::FloatType>("ior"))
            ior = glm::max(optIor->value, 1.0f);
        if (auto optAbsorption = material.getProperty<PW::Vec3Type>("absorption"))
            absorption = optAbsorption->value;

        baseColor_ = baseColor;
        roughness_ = roughness;
        ior_ = ior;
        absorption_ = absorption;
    }

    RGB CookTorrance::shade(const Vec3& in, const Vec3& out, const Vec3& normal) const
    {
        bool isMetal = glm::length(absorption_) > EPS;
        Vec3 dielectric = dielectricF0(ior_);
        Vec3 conductor = conductorF0(ior_, absorption_);
        Vec3 F0 = isMetal ? glm::clamp(conductor * baseColor_, Vec3(0.0f), Vec3(1.0f))
                          : dielectric;
        float metallic = isMetal ? 1.0f : 0.0f;

        Vec3 N = glm::normalize(normal);
        Vec3 V = glm::normalize(in);
        Vec3 L = glm::normalize(out);
        Vec3 H = glm::normalize(V + L);
        if (glm::dot(N, V) < 0.0f)
            N = -N;
        float NdotL = clamp01(glm::dot(N, L));
        float NdotV = clamp01(glm::dot(N, V));
        float NdotH = clamp01(glm::dot(N, H));
        float VdotH = clamp01(glm::dot(V, H));

        if (NdotL <= EPS || NdotV <= EPS)
        {
            return baseColor_ * 0.05f;
        }

        float alpha = roughness_ * roughness_;
        float D = ggxDistribution(NdotH, alpha);

        float k = (roughness_ + 1.0f);
        k = (k * k) / 8.0f;
        float G = smithG(NdotV, k) * smithG(NdotL, k);

        Vec3 F = fresnelSchlick(VdotH, F0);

        Vec3 numerator = F * (D * G);
        float denom = 4.0f * NdotV * NdotL + EPS;
        Vec3 specular = numerator / denom;
        Vec3 specTint = glm::mix(Vec3(1.0f), baseColor_, metallic);
        specular *= specTint;

        Vec3 kd = (Vec3(1.0f) - F) * (1.0f - metallic);
        Vec3 diffuse = kd * (baseColor_ / glm::pi<float>());

        Vec3 color = (diffuse + specular) * NdotL;
        color += baseColor_ * 0.05f;
        return glm::clamp(color, Vec3(0.0f), Vec3(1.0f));
    }
}

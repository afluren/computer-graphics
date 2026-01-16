#include "PhotonMappingRenderer.hpp"

#include "VertexTransformer.hpp"
#include "server/Server.hpp"

#include <algorithm>
#include <thread>
#include <cmath>
#include <iostream>
#include "glm/glm.hpp"
#include "glm/gtx/norm.hpp"

namespace PhotonMapping
{
    using namespace std;
    namespace
    {
        constexpr float RAY_EPS = 1e-4f;
        constexpr float PI = 3.1415926535898f;
    }

    PhotonMappingRenderer::PhotonMappingRenderer(SharedScene spScene)
        : spScene(spScene), scene(*spScene), camera(spScene->camera)
    {
        width = scene.renderOption.width;
        height = scene.renderOption.height;
        maxDepth = scene.renderOption.depth;
        samples = scene.renderOption.samplesPerPixel;

        // photonsPerLight = max(64u, samples * 200u);
        photonsPerLight = 1000u;
        gatherRadius = 40.f;
    }

    RGB PhotonMappingRenderer::gamma(const RGB &rgb)
    {
        return glm::sqrt(rgb);
    }

    void PhotonMappingRenderer::buildAcceleration()
    {
        if (!useKDTree || scene.triangleBuffer.empty())
        {
            kdTree.reset();
            return;
        }
        kdTree = std::make_unique<SPT::KDTree>(scene.triangleBuffer);
    }

    Vec3 PhotonMappingRenderer::fetchAlbedo(const Handle materialHandle)
    {
        Vec3 albedo{1.f, 1.f, 1.f};
        if (materialHandle.index() < scene.materials.size())
        {
            auto &mat = scene.materials[materialHandle.index()];
            auto diffuse = mat.getProperty<Property::Wrapper::RGBType>("diffuseColor");
            if (diffuse)
                albedo = diffuse->value;
        }
        return albedo;
    }

    DielectricInfo PhotonMappingRenderer::fetchDielectric(const Handle materialHandle)
    {
        DielectricInfo info{};
        if (materialHandle.index() >= scene.materials.size())
            return info;
        auto &mat = scene.materials[materialHandle.index()];
        auto iorProp = mat.getProperty<Property::Wrapper::FloatType>("ior");
        if (iorProp)
        {
            info.isDielectric = true;
            info.ior = iorProp->value;
        }
        return info;
    }

    void PhotonMappingRenderer::tracePhoton(const SPT::Ray &ray, const Vec3 &power, int depth)
    {
        if (depth >= static_cast<int>(maxDepth))
            return;

        auto hit = closestHitObject(ray);
        if (!hit)
            return;

        const auto &hr = *hit;
        auto normal = glm::normalize(hr.normal);

        auto diel = fetchDielectric(hr.material);
        bool isSpec = diel.isDielectric;

        // 只在漫反射表面存光子
        if (!isSpec)
        {
            photonMap.push_back(Photon{hr.hitPoint, ray.direction, power});
        }

        if (isSpec)
        {
            Vec3 dir = ray.direction;
            float eta = diel.ior;
            Vec3 n = normal;
            float cosi = glm::dot(-dir, n);
            if (cosi < 0.f)
            {
                // 光线在介质内，翻转法线并倒置折射率
                cosi = -cosi;
                n = -n;
                eta = 1.f / eta;
            }
            float sin2t = (1.f - cosi * cosi) / (eta * eta);
            Vec3 reflectDir = glm::reflect(dir, n);
            Vec3 refractDir{};
            float reflectProb;
            bool tir = sin2t > 1.f;
            if (tir)
            {
                reflectProb = 1.f;
            }
            else
            {
                refractDir = glm::refract(dir, n, 1.f / eta);
                float r0 = (eta - 1.f) / (eta + 1.f);
                r0 = r0 * r0;
                reflectProb = r0 + (1.f - r0) * powf(1.f - cosi, 5.f);
            }
            if (SPT::defaultSamplerInstance<SPT::UniformSampler>().sample1d() < reflectProb)
            {
                SPT::Ray refl{hr.hitPoint + n * RAY_EPS, glm::normalize(reflectDir)};
                tracePhoton(refl, power, depth + 1);
            }
            else if (!tir)
            {
                SPT::Ray refr{hr.hitPoint - n * RAY_EPS, glm::normalize(refractDir)};
                tracePhoton(refr, power, depth + 1);
            }
            return;
        }
        else
        {
            Vec3 albedo = fetchAlbedo(hr.material);
            float continueProb = glm::clamp(glm::max(albedo.r, glm::max(albedo.g, albedo.b)), 0.05f, 0.95f);
            if (SPT::defaultSamplerInstance<SPT::UniformSampler>().sample1d() > continueProb)
                return;

            Vec3 sample = SPT::defaultSamplerInstance<SPT::HemiSphere>().sample3d();
            SPT::Onb onb{normal};
            Vec3 newDir = glm::normalize(onb.local(sample));
            Vec3 newPower = power * albedo / continueProb;

            SPT::Ray scattered{hr.hitPoint + normal * RAY_EPS, newDir};
            tracePhoton(scattered, newPower, depth + 1);
        }
    }

    void PhotonMappingRenderer::emitPhotons()
    {
        double totalLight = 0.0;
        double totalEmit = 0.0;
        photonMap.clear();
        if (scene.areaLightBuffer.empty())
            return;

        for (auto &a : scene.areaLightBuffer)
        {
            Vec3 normal = glm::normalize(glm::cross(a.u, a.v));
            float area = glm::length(glm::cross(a.u, a.v));
            /*Vec3 powerPerPhoton = a.radiance * area / static_cast<float>(photonsPerLight);*/
            Vec3 powerPerPhoton = a.radiance * area * PI / static_cast<float>(photonsPerLight);
            totalLight += (a.radiance.x + a.radiance.y + a.radiance.z) * area * PI; // 如需乘 PI，保持一致

            for (unsigned int i = 0; i < photonsPerLight; ++i)
            {
                auto uv = SPT::defaultSamplerInstance<SPT::UniformInSquare>().sample2d();
                Vec3 origin = a.position + uv.x * a.u + uv.y * a.v;

                Vec3 dirLocal = SPT::defaultSamplerInstance<SPT::HemiSphere>().sample3d();
                SPT::Onb onb{normal};
                Vec3 direction = glm::normalize(onb.local(dirLocal));

                SPT::Ray photonRay{origin + normal * RAY_EPS, direction};
                tracePhoton(photonRay, powerPerPhoton, 0);
            }
            totalEmit += (powerPerPhoton.x + powerPerPhoton.y + powerPerPhoton.z) * static_cast<float>(photonsPerLight);
        }

        if (!scene.areaLightBuffer.empty())
        {
            float avgEdge = (glm::length(scene.areaLightBuffer[0].u) + glm::length(scene.areaLightBuffer[0].v)) * 0.5f;
            gatherRadius = glm::max(0.05f, avgEdge * 0.5f);
            // gatherRadius = glm::max(0.05f, 60.f);
        }
        // double totalEmit = photonMap.empty() ? 0.0 : 0.0; // 或在循环里累加 powerPerPhoton * photonsPerLight
        std::cout << "Light power sum: " << totalLight << std::endl;
        std::cout << "Emitted power sum: " << totalEmit << std::endl;
        double stored = 0.0;
        for (auto &p : photonMap)
            stored += p.power.x + p.power.y + p.power.z;
        std::cout << "Stored photon power sum: " << stored << " count: " << photonMap.size() << std::endl;
        // 构建光子查询KDTree
        photonTree = std::make_unique<PhotonKDTree>(photonMap);
    }

    auto PhotonMappingRenderer::closestHitObject(const SPT::Ray &r) -> SPT::HitRecord
    {
        if (!(useKDTree && kdTree && !kdTree->empty()))
        {
            return closestHitLinear(r);
        }

        float closest = FLOAT_INF;
        auto best = kdTree->intersect(r, RAY_EPS, closest);
        if (best)
        {
            closest = best->t;
        }

        auto tryUpdate = [&](const SPT::HitRecord &hit)
        {
            if (hit && hit->t < closest)
            {
                closest = hit->t;
                best = hit;
            }
        };

        for (auto &s : scene.sphereBuffer)
        {
            auto hitRecord = SPT::Intersection::xSphere(r, s, RAY_EPS, closest);
            tryUpdate(hitRecord);
        }
        for (auto &p : scene.planeBuffer)
        {
            auto hitRecord = SPT::Intersection::xPlane(r, p, RAY_EPS, closest);
            tryUpdate(hitRecord);
        }
        return best;
    }

    auto PhotonMappingRenderer::closestHitLinear(const SPT::Ray &r) -> SPT::HitRecord
    {
        SPT::HitRecord closestHit = nullopt;
        float closest = FLOAT_INF;

        for (auto &s : scene.sphereBuffer)
        {
            auto hitRecord = SPT::Intersection::xSphere(r, s, RAY_EPS, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        for (auto &t : scene.triangleBuffer)
        {
            auto hitRecord = SPT::Intersection::xTriangle(r, t, RAY_EPS, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        for (auto &p : scene.planeBuffer)
        {
            auto hitRecord = SPT::Intersection::xPlane(r, p, RAY_EPS, closest);
            if (hitRecord && hitRecord->t < closest)
            {
                closest = hitRecord->t;
                closestHit = hitRecord;
            }
        }
        return closestHit;
    }

    auto PhotonMappingRenderer::closestHitLight(const SPT::Ray &r) -> tuple<float, Vec3>
    {
        Vec3 v = {};
        auto closest = SPT::getHitRecord(FLOAT_INF, {}, {}, {});

        for (auto &a : scene.areaLightBuffer)
        {
            auto hitRecord = SPT::Intersection::xAreaLight(r, a, RAY_EPS, closest->t);
            if (hitRecord && closest->t > hitRecord->t)
            {
                closest = hitRecord;
                v = a.radiance;
            }
        }
        return {closest->t, v};
    }

    RGB PhotonMappingRenderer::estimateRadiance(const SPT::HitRecord &hit)
    {
        const auto &hr = *hit;
        auto normal = glm::normalize(hr.normal);
        Vec3 albedo = fetchAlbedo(hr.material);
        float radius2 = gatherRadius * gatherRadius;

        // 介质/镜面不做光子密度估计
        if (fetchDielectric(hr.material).isDielectric)
        {
            return Vec3{0};
        }

        Vec3 flux{0};
        if (photonTree && !photonTree->empty())
        {
            photonTree->radiusSearch(hr.hitPoint, gatherRadius,
                                     [&](const Photon &p)
                                     {
                                         float cosTheta = glm::dot(normal, -p.direction);
                                         if (cosTheta <= 0)
                                             return;
                                         /*flux += p.power * (albedo / PI) * cosTheta;*/
                                         flux += p.power * (albedo / PI);
                                     });
        }

        if (radius2 < 1e-8f)
            return Vec3{0};
        return flux / (PI * radius2);
    }

    RGB PhotonMappingRenderer::traceEye(const SPT::Ray &ray, int depth)
    {
        if (depth >= static_cast<int>(maxDepth))
        {
            return scene.ambient.constant;
        }

        auto hitObject = closestHitObject(ray);
        auto [tLight, emitted] = closestHitLight(ray);

        if (hitObject && hitObject->t < tLight)
        {
            auto diel = fetchDielectric(hitObject->material);
            if (diel.isDielectric)
            {
                Vec3 n = glm::normalize(hitObject->normal);
                Vec3 dir = ray.direction;
                float eta = diel.ior;
                float cosi = glm::dot(-dir, n);
                if (cosi < 0.f)
                {
                    cosi = -cosi;
                    n = -n;
                    eta = 1.f / eta;
                }
                float sin2t = (1.f - cosi * cosi) / (eta * eta);
                Vec3 reflectDir = glm::reflect(dir, n);
                Vec3 refractDir{};
                float reflectProb;
                bool tir = sin2t > 1.f;
                if (tir)
                {
                    reflectProb = 1.f;
                }
                else
                {
                    refractDir = glm::refract(dir, n, 1.f / eta);
                    float r0 = (eta - 1.f) / (eta + 1.f);
                    r0 = r0 * r0;
                    reflectProb = r0 + (1.f - r0) * powf(1.f - cosi, 5.f);
                }

                Vec3 reflCol{0}, refrCol{0};
                if (reflectProb > 0.f)
                {
                    SPT::Ray rRefl{hitObject->hitPoint + n * RAY_EPS, glm::normalize(reflectDir)};
                    reflCol = traceEye(rRefl, depth + 1);
                }
                if (!tir && reflectProb < 1.f)
                {
                    SPT::Ray rRefr{hitObject->hitPoint - n * RAY_EPS, glm::normalize(refractDir)};
                    refrCol = traceEye(rRefr, depth + 1);
                }
                return reflectProb * reflCol + (1.f - reflectProb) * refrCol;
            }
            else
            {
                return estimateRadiance(hitObject);
            }
        }
        else if (tLight != FLOAT_INF)
        {
            return emitted;
        }
        else
        {
            return scene.ambient.constant;
        }
    }

    void PhotonMappingRenderer::renderTask(RGBA *pixels, int width, int height, int off, int step)
    {
        for (int i = off; i < height; i += step)
        {
            for (int j = 0; j < width; j++)
            {
                Vec3 color{0, 0, 0};
                for (int k = 0; k < static_cast<int>(samples); k++)
                {
                    auto r = SPT::defaultSamplerInstance<SPT::UniformInSquare>().sample2d();
                    float x = (float(j) + r.x) / float(width);
                    float y = (float(i) + r.y) / float(height);

                    auto ray = camera.shoot(x, y);
                    color += traceEye(ray, 0);
                }
                color /= static_cast<float>(samples);
                color = gamma(color);
                pixels[(height - i - 1) * width + j] = {color, 1};
            }
        }
    }

    auto PhotonMappingRenderer::render() -> RenderResult
    {
        SPT::VertexTransformer transformer{};
        transformer.exec(spScene);

        buildAcceleration();
        emitPhotons();

        RGBA *pixels = new RGBA[width * height]{};

        const auto taskNums = 8;
        thread t[taskNums];
        for (int i = 0; i < taskNums; i++)
        {
            t[i] = thread(&PhotonMappingRenderer::renderTask, this,
                          pixels, width, height, i, taskNums);
        }
        for (int i = 0; i < taskNums; i++)
        {
            t[i].join();
        }

        getServer().logger.log("Photon mapping done...");
        return {pixels, width, height};
    }

    void PhotonMappingRenderer::release(const RenderResult &r)
    {
        auto [p, w, h] = r;
        delete[] p;
    }
}

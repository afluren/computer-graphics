#pragma once
#ifndef __PHOTON_MAPPING_RENDERER_HPP__
#define __PHOTON_MAPPING_RENDERER_HPP__

#include "geometry/vec.hpp"
#include "scene/Scene.hpp"

// 复用 simple_path_tracing 基础设施
#include "Ray.hpp"
#include "Camera.hpp"
#include "Onb.hpp"
#include "intersections/intersections.hpp"
#include "intersections/HitRecord.hpp"
#include "acceleration/KDTree.hpp"
#include "samplers/SamplerInstance.hpp"

#include <tuple>
#include <vector>

#include "PhotonKDTree.hpp"

namespace PhotonMapping
{
    namespace SPT = SimplePathTracer;
    using namespace NRenderer;

    struct Photon
    {
        Vec3 position{};  // 命中点世界坐标
        Vec3 direction{}; // 入射方向（从光源出发的方向）
        Vec3 power{};     // 光子携带的功率（累积衰减后）
    };

    struct DielectricInfo
    {
        bool isDielectric = false;
        float ior = 1.f;
    };

    class PhotonMappingRenderer
    {
    public:
        explicit PhotonMappingRenderer(SharedScene spScene);
        ~PhotonMappingRenderer() = default;

        using RenderResult = std::tuple<RGBA *, unsigned int, unsigned int>;

        RenderResult render();
        void release(const RenderResult &r);

    private:
        SharedScene spScene;
        Scene &scene;

        unsigned int width{};
        unsigned int height{};
        unsigned int maxDepth{};
        unsigned int samples{};

        unsigned int photonsPerLight{};
        float gatherRadius{};

        SPT::Camera camera;

        std::unique_ptr<SPT::KDTree> kdTree;
        bool useKDTree = true;

        std::vector<Photon> photonMap;
        std::unique_ptr<PhotonKDTree> photonTree;

        void buildAcceleration();
        void renderTask(RGBA *pixels, int width, int height, int off, int step);
        RGB gamma(const RGB &rgb);
        RGB traceEye(const SPT::Ray &ray, int depth);
        RGB estimateRadiance(const SPT::HitRecord &hit);

        Vec3 fetchAlbedo(const Handle materialHandle);
        DielectricInfo fetchDielectric(const Handle materialHandle);

        void emitPhotons();
        void tracePhoton(const SPT::Ray &ray, const Vec3 &power, int depth);

        SPT::HitRecord closestHitObject(const SPT::Ray &r);
        SPT::HitRecord closestHitLinear(const SPT::Ray &r);
        std::tuple<float, Vec3> closestHitLight(const SPT::Ray &r);
    };
}

#endif

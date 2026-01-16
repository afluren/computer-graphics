#pragma once
#ifndef __SIMPLE_PATH_TRACER_HPP__
#define __SIMPLE_PATH_TRACER_HPP__

#include "scene/Scene.hpp"
#include "Ray.hpp"
#include "Camera.hpp"
#include "intersections/HitRecord.hpp"
#include "acceleration/KDTree.hpp"

#include "shaders/ShaderCreator.hpp"

#include <tuple>
#include <memory>

namespace SimplePathTracer
{
    using namespace NRenderer;
    using namespace std;

    class SimplePathTracerRenderer
    {
    private:
        SharedScene spScene;
        Scene &scene;

        unsigned int width;
        unsigned int height;
        unsigned int depth;
        unsigned int samples;

        using SCam = SimplePathTracer::Camera;
        SCam camera;

        vector<SharedShader> shaderPrograms;
        std::unique_ptr<KDTree> kdTree;
        bool useKDTree = true;

    public:
        SimplePathTracerRenderer(SharedScene spScene)
            : spScene(spScene), scene(*spScene), camera(spScene->camera)
        {
            width = scene.renderOption.width;
            height = scene.renderOption.height;
            depth = scene.renderOption.depth;
            samples = scene.renderOption.samplesPerPixel;
        }
        ~SimplePathTracerRenderer() = default;

        using RenderResult = tuple<RGBA *, unsigned int, unsigned int>;

        RenderResult render();
        void release(const RenderResult &r);

    private:
        void renderTask(RGBA *pixels, int width, int height, int off, int step);
        RGB gamma(const RGB &rgb);
        RGB trace(const Ray &ray, int currDepth);

        HitRecord closestHitObject(const Ray &r);
        HitRecord closestHitLinear(const Ray &r);
        void buildAcceleration();
        void setUseKDTree(bool enable) { useKDTree = enable; }

        tuple<float, Vec3> closestHitLight(const Ray &r);
    };
}

#endif

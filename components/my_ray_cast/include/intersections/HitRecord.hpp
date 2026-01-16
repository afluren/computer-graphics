#pragma once
#ifndef __HIT_RECORD_HPP__
#define __HIT_RECORD_HPP__

#include <optional>

#include "geometry/vec.hpp"
#include "scene/Model.hpp"

namespace MyRayCast
{
    using namespace NRenderer;
    using namespace std;

    struct HitRecordBase
    {
        float t;
        Vec3 hitPoint;
        Vec3 normal;
        Handle material;
        Vec3 barycentric = Vec3(0.0f);
        const Triangle* triangle = nullptr;
    };

    using HitRecord = optional<HitRecordBase>;

    inline HitRecord getMissRecord()
    {
        return nullopt;
    }

    inline HitRecord getHitRecord(float t,
                                  const Vec3& hitPoint,
                                  const Vec3& normal,
                                  Handle material,
                                  const Vec3& barycentric = Vec3(0.0f),
                                  const Triangle* triangle = nullptr)
    {
        return HitRecordBase{t, hitPoint, normal, material, barycentric, triangle};
    }
}

#endif
